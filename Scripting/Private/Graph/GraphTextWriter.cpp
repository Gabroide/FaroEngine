// GraphTextWriter.cpp — de grafo a texto (ver GraphText.h).
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>

#include "Graph/GraphText.h"
#include "GraphTextSyntax.h"
#include "Reflection/Registry.h"

namespace Faro::Scripting
{
    namespace GraphText
    {
        namespace
        {
            constexpr std::array<std::string_view, 27> ReservedWords{
                "grafo",  "variable", "evento",  "fin",   "valor", "suelto", "comentario", "si",       "sino",       "no",  "entonces", "secuencia", "paso", "repetir",
                "desde",  "hasta",    "esperar", "ir",    "lanzar", "en",    "ninguno",    "vector",   "rotacion",   "color", "infinito", "indefinido", "objeto"};

            struct FTypeWord
            {
                EGraphType Type;
                const char* Word;
            };
            constexpr std::array<FTypeWord, 10> TypeWords{{
                {EGraphType::Bool, "lógico"},
                {EGraphType::Integer, "entero"},
                {EGraphType::Number, "decimal"},
                {EGraphType::String, "texto"},
                {EGraphType::Name, "nombre"},
                {EGraphType::Text, "texto_traducible"},
                {EGraphType::Vector, "vector"},
                {EGraphType::Rotator, "rotación"},
                {EGraphType::Color, "color"},
                {EGraphType::Object, "objeto"},
            }};

            template <typename T>
            FString WriteNumber(T Number)
            {
                if (std::isnan(Number))
                {
                    return "indefinido";
                }
                if (std::isinf(Number))
                {
                    return Number < 0 ? "-infinito" : "infinito";
                }
                return FString::Printf("{}", Number); // La forma más corta que al leerla da el mismo número.
            }
        }

        std::string Fold(std::string_view Word)
        {
            std::string Result;
            for (size_t Index = 0; Index < Word.size(); ++Index)
            {
                const char Character = Word[Index];
                if (Character == '\xC3' && Index + 1 < Word.size()) // Vocales con tilde en UTF-8.
                {
                    const auto Low = static_cast<unsigned char>(static_cast<unsigned char>(Word[Index + 1]) | 0x20u); // a minúscula
                    const char Plain = Low == 0xA1 ? 'a' : Low == 0xA9 ? 'e' : Low == 0xAD ? 'i' : Low == 0xB3 ? 'o' : Low == 0xBA ? 'u' : '\0';
                    if (Plain != '\0')
                    {
                        Result += Plain;
                        ++Index;
                        continue;
                    }
                }
                Result += Character >= 'A' && Character <= 'Z' ? static_cast<char>(Character - 'A' + 'a') : Character;
            }
            return Result;
        }

        bool IsReserved(std::string_view FoldedWord)
        {
            return std::ranges::find(ReservedWords, FoldedWord) != ReservedWords.end();
        }

        bool IsNameStart(char Character)
        {
            return (Character >= 'a' && Character <= 'z') || (Character >= 'A' && Character <= 'Z') || Character == '_' || static_cast<unsigned char>(Character) >= 0x80;
        }

        bool IsNameCharacter(char Character)
        {
            return IsNameStart(Character) || (Character >= '0' && Character <= '9');
        }

        FString WriteName(FName Name, bool bAnyWord)
        {
            const std::string_view Text = Name.ToString().View();
            const bool bSimple = !Text.empty() && IsNameStart(Text.front()) && std::ranges::all_of(Text, IsNameCharacter);
            return bSimple && (bAnyWord || !IsReserved(Fold(Text))) ? Name.ToString() : WriteString(Text, '\'');
        }

        FString WriteString(std::string_view Text, char Quote)
        {
            std::string Result(1, Quote);
            for (const char Character : Text)
            {
                switch (Character)
                {
                case '\n': Result += "\\n"; break;
                case '\r': Result += "\\r"; break;
                case '\t': Result += "\\t"; break;
                case '\\': Result += "\\\\"; break;
                default:
                    if (Character == Quote)
                    {
                        Result += '\\';
                        Result += Character;
                    }
                    else if (static_cast<unsigned char>(Character) < 0x20)
                    {
                        Result += std::format("\\x{:02X}", static_cast<int>(Character));
                    }
                    else
                    {
                        Result += Character;
                    }
                }
            }
            Result += Quote;
            return Result;
        }

        FString WriteType(const FGraphType& Type)
        {
            const auto Found = std::ranges::find(TypeWords, Type.Kind, &FTypeWord::Type);
            const FString Word = Found != TypeWords.end() ? Found->Word : "";
            return Type.Kind == EGraphType::Object ? FString::Printf("{} {}", Word, WriteName(Type.ClassName, true)) : Word;
        }

        bool ReadType(std::string_view FoldedWord, EGraphType& Out)
        {
            const auto Found = std::ranges::find_if(TypeWords, [FoldedWord](const FTypeWord& Item) { return Fold(Item.Word) == FoldedWord; });
            if (Found == TypeWords.end())
            {
                return false;
            }
            Out = Found->Type;
            return true;
        }

        FString WriteValue(const FGraphValue& Value, EGraphType Type)
        {
            const FValue& Data = Value.GetValue();
            switch (Type)
            {
            case EGraphType::Bool: return Value.AsBool() ? "sí" : "no";
            case EGraphType::Integer: return FString::Printf("{}", Value.AsInteger());
            case EGraphType::Number: return WriteNumber(Value.AsNumber());
            case EGraphType::String:
            {
                const FString* const Text = std::get_if<FString>(&Data);
                return WriteString(Text != nullptr ? Text->View() : std::string_view());
            }
            case EGraphType::Name:
            {
                const FName* const Name = std::get_if<FName>(&Data);
                return WriteString(Name != nullptr && !Name->IsNone() ? Name->ToString().View() : std::string_view());
            }
            case EGraphType::Text:
            {
                const FText* const Text = std::get_if<FText>(&Data);
                return WriteString((Text != nullptr ? Text->ToString() : FString()).View());
            }
            case EGraphType::Vector:
            {
                const FVector3* const Stored = std::get_if<FVector3>(&Data);
                const FVector3 Vector = Stored != nullptr ? *Stored : FVector3::Zero;
                return FString::Printf("vector({}, {}, {})", WriteNumber(Vector.X), WriteNumber(Vector.Y), WriteNumber(Vector.Z));
            }
            case EGraphType::Rotator:
            {
                const FRotator* const Stored = std::get_if<FRotator>(&Data);
                const FRotator Rotator = Stored != nullptr ? *Stored : FRotator::Zero;
                return FString::Printf("rotación({}, {}, {})", WriteNumber(Rotator.Pitch), WriteNumber(Rotator.Yaw), WriteNumber(Rotator.Roll));
            }
            case EGraphType::Color:
            {
                const FLinearColor* const Stored = std::get_if<FLinearColor>(&Data);
                const FLinearColor Color = Stored != nullptr ? *Stored : FLinearColor();
                return FString::Printf("color({}, {}, {}, {})", WriteNumber(Color.R), WriteNumber(Color.G), WriteNumber(Color.B), WriteNumber(Color.A));
            }
            case EGraphType::Exec:
            case EGraphType::Object: break;
            }
            return "ninguno";
        }

        FName FindDeclaringClass(FName ClassName, FName FunctionName)
        {
            for (const UStruct* Class = FReflectionRegistry::FindClass(ClassName); Class != nullptr; Class = Class->GetSuperStruct())
            {
                for (const FFunction& Function : Class->GetOwnFunctions())
                {
                    if (Function.GetName() == FunctionName)
                    {
                        return Class->GetName();
                    }
                }
            }
            return {};
        }
    }

    namespace
    {
        using namespace GraphText;

        class FGraphTextWriter
        {
        public:
            explicit FGraphTextWriter(const FGraphDocument& InDocument) : Document(InDocument), Graph(InDocument.Graph)
            {
                for (const FGraphConnection& Connection : Graph.GetConnections())
                {
                    ++Uses[Connection.From.Node];
                    const FGraphNode* const To = Graph.FindNode(Connection.To.Node);
                    if (To != nullptr && To->FindInput(Connection.To.Pin)->Type.IsExec())
                    {
                        HasPrevious.insert(To->Id);
                    }
                }
            }

            FGraphText Write()
            {
                // Una etiqueta solo se pone si alguien la usa, y eso se sabe al terminar: se escribe dos veces.
                WriteAll();
                WriteAll();
                return {FString(std::move(Out)), std::move(Spans)};
            }

        private:
            void WriteAll()
            {
                Out.clear();
                Spans.clear();
                Written.clear();
                Line(0, FString::Printf("grafo de {}", GraphText::WriteName(Graph.GetParentClassName(), true)));
                if (!Graph.GetVariables().empty())
                {
                    Out += '\n';
                }
                for (const FGraphVariable& Variable : Graph.GetVariables())
                {
                    const FString Value = Variable.Type.Kind == EGraphType::Object ? FString() : FString::Printf(" = {}", WriteValue(Variable.Default, Variable.Type.Kind));
                    Line(0, FString::Printf("variable {}: {}{}", GraphText::WriteName(Variable.Name), GraphText::WriteType(Variable.Type), Value));
                }
                bool bFirst = true;
                for (const FGraphNode& Node : Graph.GetNodes())
                {
                    if (Node.IsPure() && IsShared(Node))
                    {
                        if (std::exchange(bFirst, false))
                        {
                            Out += '\n';
                        }
                        Out += std::format("valor {} = ", Label(Node.Id));
                        WriteNodeValue(Node);
                        Out += '\n';
                    }
                }
                for (const FGraphNode& Node : Graph.GetNodes())
                {
                    if (Node.IsEvent())
                    {
                        WriteEvent(Node);
                    }
                }
                // Lo que no cuelga de ningún evento: primero desde donde empieza y luego los bucles cerrados.
                for (const bool bHeads : {true, false})
                {
                    for (const FGraphNode& Node : Graph.GetNodes())
                    {
                        if (!Node.IsEvent() && !Node.IsPure() && !Written.contains(Node.Id) && !(bHeads && HasPrevious.contains(Node.Id)))
                        {
                            Out += '\n';
                            Line(0, "suelto");
                            WriteChain(Node.Id, 1);
                            Line(0, "fin");
                        }
                    }
                }
                if (!Document.Comments.empty())
                {
                    Out += '\n';
                }
                for (const FGraphComment& Comment : Document.Comments)
                {
                    Line(0, FString::Printf("comentario {}", WriteString(Comment.Text.View())));
                }
            }

            void Indent(int32 Depth) { Out.append(static_cast<size_t>(Depth) * 4, ' '); }
            void Line(int32 Depth, const FString& Text)
            {
                Indent(Depth);
                Out += Text.View();
                Out += '\n';
            }
            void Mark(int32 Node) { Spans.push_back({Node, static_cast<int64>(Out.size())}); }

            // Un valor que usa un solo nodo se escribe donde se usa; los demás, aparte y con etiqueta.
            [[nodiscard]] bool IsShared(const FGraphNode& Node) const
            {
                const auto Found = Uses.find(Node.Id);
                return Found == Uses.end() || Found->second != 1 || Node.Outputs.size() != 1;
            }

            [[nodiscard]] static std::string Label(int32 Node) { return std::format("@nodo{}", Node); }

            void WriteEvent(const FGraphNode& Node)
            {
                Out += '\n';
                Out += "evento ";
                Mark(Node.Id);
                Out += GraphText::WriteName(Node.Member).View();
                if (Node.Kind == EGraphNodeKind::CustomEvent && Node.Outputs.size() > 1)
                {
                    const char* Separator = "(";
                    for (const FGraphPin& Pin : Node.Outputs)
                    {
                        if (!Pin.Type.IsExec())
                        {
                            Out += std::format("{}{}: {}", std::exchange(Separator, ", "), GraphText::WriteName(Pin.Name, true), GraphText::WriteType(Pin.Type));
                        }
                    }
                    Out += ')';
                }
                Out += '\n';
                Follow({Node.Id, "Then"}, 1);
                Line(0, "fin");
            }

            void Follow(const FGraphPinRef& Output, int32 Depth)
            {
                if (const FGraphConnection* const Next = Graph.FindConnectionFrom(Output))
                {
                    WriteChain(Next->To.Node, Depth);
                }
            }

            void WriteChain(int32 Id, int32 Depth)
            {
                while (true)
                {
                    if (!Written.insert(Id).second)
                    {
                        Labelled.insert(Id);
                        Line(Depth, FString::Printf("ir a {}", Label(Id)));
                        return;
                    }
                    const FGraphNode& Node = *Graph.FindNode(Id);
                    Indent(Depth);
                    if (Labelled.contains(Id))
                    {
                        Out += Label(Id) + ' ';
                    }
                    Mark(Id);
                    FName Next = "Then";
                    switch (Node.Kind)
                    {
                    case EGraphNodeKind::Branch:
                        Out += "si ";
                        WriteInput(Node, "Condition");
                        Out += " entonces\n";
                        Follow({Id, "True"}, Depth + 1);
                        if (Graph.FindConnectionFrom({Id, "False"}) != nullptr)
                        {
                            Line(Depth, "si no");
                            Follow({Id, "False"}, Depth + 1);
                        }
                        Line(Depth, "fin");
                        return;
                    case EGraphNodeKind::Sequence:
                        Out += "secuencia\n";
                        for (const FGraphPin& Pin : Node.Outputs)
                        {
                            Line(Depth, "paso");
                            Follow({Id, Pin.Name}, Depth + 1);
                        }
                        Line(Depth, "fin");
                        return;
                    case EGraphNodeKind::ForLoop:
                        Out += "repetir desde ";
                        WriteInput(Node, "First");
                        Out += " hasta ";
                        WriteInput(Node, "Last");
                        Out += '\n';
                        Follow({Id, "Body"}, Depth + 1);
                        Line(Depth, "fin");
                        Next = "Completed";
                        break;
                    case EGraphNodeKind::Delay:
                        Out += "esperar ";
                        WriteInput(Node, "Seconds");
                        Out += '\n';
                        break;
                    case EGraphNodeKind::SetVariable:
                        Out += std::format("{} = ", GraphText::WriteName(Node.Member));
                        WriteInput(Node, "Value");
                        Out += '\n';
                        break;
                    case EGraphNodeKind::CallEvent:
                        Out += "lanzar ";
                        WriteCall(Node);
                        Out += '\n';
                        break;
                    case EGraphNodeKind::CallFunction:
                        WriteCall(Node);
                        Out += '\n';
                        break;
                    case EGraphNodeKind::Event:
                    case EGraphNodeKind::CustomEvent:
                    case EGraphNodeKind::GetVariable: break; // No tienen entrada de ejecución.
                    }
                    const FGraphConnection* const Connection = Graph.FindConnectionFrom({Id, Next});
                    if (Connection == nullptr)
                    {
                        return;
                    }
                    Id = Connection->To.Node;
                }
            }

            void WriteCall(const FGraphNode& Node)
            {
                const bool bFunction = Node.Kind == EGraphNodeKind::CallFunction;
                if (bFunction && FindDeclaringClass(Graph.GetParentClassName(), Node.Member) != Node.ClassName)
                {
                    Out += std::format("{}::", GraphText::WriteName(Node.ClassName));
                }
                Out += GraphText::WriteName(Node.Member).View();
                Out += '(';
                const char* Separator = "";
                for (const FGraphPin& Pin : Node.Inputs)
                {
                    const bool bEmptyObject = Pin.Type.Kind == EGraphType::Object && Graph.FindConnectionTo({Node.Id, Pin.Name}) == nullptr;
                    if (!Pin.Type.IsExec() && !bEmptyObject && !(bFunction && Pin.Name == FName("Target")))
                    {
                        Out += std::format("{}{}: ", std::exchange(Separator, ", "), GraphText::WriteName(Pin.Name, true));
                        WriteInput(Node, Pin.Name);
                    }
                }
                Out += ')';
                if (bFunction && Graph.FindConnectionTo({Node.Id, "Target"}) != nullptr)
                {
                    Out += " en ";
                    WriteInput(Node, "Target");
                }
            }

            // Lo que da un nodo sin ejecución.
            void WriteNodeValue(const FGraphNode& Node)
            {
                Mark(Node.Id);
                if (Node.Kind == EGraphNodeKind::GetVariable)
                {
                    Out += GraphText::WriteName(Node.Member).View();
                }
                else
                {
                    WriteCall(Node);
                }
            }

            void WriteInput(const FGraphNode& Node, FName PinName)
            {
                const FGraphPin& Pin = *Node.FindInput(PinName);
                const FGraphConnection* const Connection = Graph.FindConnectionTo({Node.Id, PinName});
                if (Connection == nullptr)
                {
                    Out += WriteValue(Pin.Default, Pin.Type.Kind).View();
                    return;
                }
                const FGraphNode& From = *Graph.FindNode(Connection->From.Node);
                if (From.IsPure() && !IsShared(From))
                {
                    WriteNodeValue(From);
                    return;
                }
                const FString Pinned = FString::Printf(".{}", GraphText::WriteName(Connection->From.Pin, true));
                if (From.IsEvent())
                {
                    Out += GraphText::WriteName(From.Member).View();
                    Out += Pinned.View();
                    return;
                }
                Labelled.insert(From.Id);
                Out += Label(From.Id);
                if (!From.IsPure() || From.Outputs.size() != 1)
                {
                    Out += Pinned.View();
                }
            }

            const FGraphDocument& Document;
            const FGraph& Graph;
            std::map<int32, int32> Uses; // Cuántos cables salen de cada nodo.
            std::set<int32> HasPrevious; // Le llega la ejecución desde otro nodo.
            std::set<int32> Labelled;
            std::set<int32> Written;
            std::string Out;
            TArray<FGraphTextSpan> Spans;
        };
    }

    FGraphText WriteGraphText(const FGraphDocument& Document)
    {
        return FGraphTextWriter(Document).Write();
    }

    int32 FindNodeInText(std::string_view Text, const TArray<FGraphTextSpan>& Spans, int64 Offset)
    {
        const size_t Caret = std::min(Text.size(), static_cast<size_t>(std::max<int64>(Offset, 0)));
        const size_t Break = Caret == 0 ? std::string_view::npos : Text.rfind('\n', Caret - 1);
        const int64 LineStart = Break == std::string_view::npos ? 0 : static_cast<int64>(Break) + 1;
        const int64 LineEnd = static_cast<int64>(std::min(Text.find('\n', Caret), Text.size()));
        int32 Previous = 0;
        for (const FGraphTextSpan& Span : Spans)
        {
            if (Span.Offset <= static_cast<int64>(Caret))
            {
                Previous = Span.Node;
            }
            else
            {
                // Al principio de la línea, antes del nodo: es el de esa línea y no el de la anterior.
                const bool bNoneBefore = std::ranges::none_of(Spans, [&](const FGraphTextSpan& Other)
                                                              { return Other.Offset >= LineStart && Other.Offset <= static_cast<int64>(Caret); });
                return Span.Offset <= LineEnd && bNoneBefore ? Span.Node : Previous;
            }
        }
        return Previous;
    }
}
