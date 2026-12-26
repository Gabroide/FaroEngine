// GraphTextReader.cpp — de texto a grafo (ver GraphText.h).
//
// Tres pasos:
//  1. FParser recorre las líneas y apunta qué nodos, valores y caminos pide el texto. Cada instrucción ocupa
//     una línea: tras un error se sigue en la siguiente y no se arrastra.
//  2. MatchNodes empareja lo pedido con los nodos que ya había.
//  3. FBuilder cambia el grafo anterior solo en lo que es distinto.
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <set>

#include "Graph/GraphText.h"
#include "Assert.h"
#include "GraphTextSyntax.h"
#include "Reflection/Registry.h"

namespace Faro::Scripting
{
    namespace
    {
        using namespace GraphText;

        struct FSource
        {
            int64 Offset = 0;
            int64 Length = 0;
        };

        // --- Lo que pide el texto -------------------------------------------------------------------

        struct FLiteral
        {
            enum class EKind : uint8
            {
                None,
                Bool,
                Number,
                String,
                Vector,
                Rotator,
                Color,
            };
            EKind Kind = EKind::None;
            bool bValue = false;
            std::string Text;                 // Number: tal como está escrito, sin perder cifras. String: ya sin comillas.
            std::array<std::string, 4> Parts; // Vector, Rotator, Color.
        };

        struct FWantedValue
        {
            enum class EKind : uint8
            {
                Literal,
                Node,  // lo que da un nodo escrito ahí mismo
                Label, // @etiqueta o @etiqueta.Salida
                Event, // Evento.Salida
            };
            EKind Kind = EKind::Literal;
            FLiteral Literal;
            size_t Node = 0;
            std::string Name;
            FName Pin;
            FSource Source;
        };

        struct FWantedArgument
        {
            FName Name; // None: por su posición.
            FWantedValue Value;
            FSource Source;
        };

        struct FWantedNode
        {
            EGraphNodeKind Kind = EGraphNodeKind::Branch;
            FName Member;
            FName ClassName;
            bool bStatement = false;
            int32 NumOutputs = 0; // Sequence
            TArray<FGraphParameter> Parameters;
            TArray<FWantedArgument> Arguments;
            std::string Label;
            FSource Source;
        };

        struct FWantedLink
        {
            size_t From = 0;
            FName Output;
            size_t To = 0;
            std::string Label; // Si no está vacía, el destino.
            FSource Source;
        };

        struct FWantedVariable
        {
            FName Name;
            FGraphType Type;
            std::optional<FLiteral> Default;
            FSource Source;
        };

        struct FWantedComment
        {
            FString Text;
        };

        struct FWanted
        {
            FName ParentClass;
            FSource ParentSource;
            TArray<FWantedVariable> Variables;
            TArray<FWantedNode> Nodes; // En el orden en que aparecen, como los da WriteGraphText.
            TArray<FWantedLink> Links;
            TArray<FWantedComment> Comments;
            std::set<std::string> Unsure; // Nombres de declaraciones con errores: no se protesta además por no encontrarlos.
        };

        class FErrorList
        {
        public:
            void Add(const FSource& Source, const FString& Text) { Errors.push_back({Source.Offset, Source.Length, 1, 1, Text}); }
            [[nodiscard]] bool IsEmpty() const noexcept { return Errors.empty(); }
            [[nodiscard]] TArray<FGraphTextError> Take(std::string_view Text)
            {
                std::ranges::stable_sort(Errors, {}, &FGraphTextError::Offset);
                int32 Line = 1;
                int32 Column = 1;
                size_t Position = 0;
                for (FGraphTextError& Error : Errors)
                {
                    for (; Position < Text.size() && static_cast<int64>(Position) < Error.Offset; ++Position)
                    {
                        if (Text[Position] == '\n')
                        {
                            ++Line;
                            Column = 1;
                        }
                        else if ((static_cast<unsigned char>(Text[Position]) & 0xC0) != 0x80) // Los bytes de continuación no son otra letra.
                        {
                            ++Column;
                        }
                    }
                    Error.Line = Line;
                    Error.Column = Column;
                }
                return std::move(Errors);
            }

        private:
            TArray<FGraphTextError> Errors;
        };

        [[nodiscard]] bool IsStandardEvent(FName Name, EGraphEvent* OutEvent = nullptr)
        {
            for (const EGraphEvent Event : {EGraphEvent::BeginPlay, EGraphEvent::Tick, EGraphEvent::EndPlay, EGraphEvent::BeginOverlap, EGraphEvent::EndOverlap,
                                            EGraphEvent::Hit})
            {
                if (GetEventName(Event) == Name)
                {
                    if (OutEvent != nullptr)
                    {
                        *OutEvent = Event;
                    }
                    return true;
                }
            }
            return false;
        }

        // --- 1. Leer --------------------------------------------------------------------------------

        struct FToken
        {
            enum class EKind : uint8
            {
                End,
                Name,
                Quoted, // 'nombre con espacios': nunca es una palabra reservada
                Label,
                String,
                Number,
                Symbol,
            };
            EKind Kind = EKind::End;
            std::string Text;
            std::string Word; // Name: sin tildes y en minúsculas.
            FSource Source;
        };

        class FParser
        {
        public:
            FParser(std::string_view InText, const FGraph& InBase, FErrorList& InErrors) : Text(InText), Base(InBase), Errors(InErrors) {}

            FWanted Parse()
            {
                size_t Start = 0;
                while (Start <= Text.size())
                {
                    const size_t End = std::min(Text.find('\n', Start), Text.size());
                    ParseLine(Start, End);
                    Start = End + 1;
                }
                CloseBlocks({static_cast<int64>(Text.size()), 0});
                return std::move(Wanted);
            }

        private:
            // Un tramo con principio y final, y por dónde sigue la ejecución en él.
            struct FBlock
            {
                enum class EKind : uint8
                {
                    Event,
                    Loose,
                    If,
                    Else,
                    Sequence,
                    Step,
                    Loop,
                };
                enum class EClosed : uint8
                {
                    No,
                    Jump,
                    Branch,
                    Sequence,
                };
                EKind Kind = EKind::Event;
                FSource Source;
                size_t Node = 0;
                std::optional<std::pair<size_t, FName>> Flow; // Salida a la que se conecta lo siguiente.
                EClosed Closed = EClosed::No;
            };

            // Solo el primero de cada línea: los demás suelen ser consecuencia suya.
            bool Fail(const FSource& Source, const FString& Message)
            {
                if (!bFailed)
                {
                    Errors.Add(Source, Message);
                }
                bFailed = true;
                return false;
            }
            bool Expected(const char* Key, const char* What)
            {
                const FToken& Token = Peek();
                const FString Needed = FARO_TEXT("Grafo", FString("Texto.Falta.") + Key, What).ToString();
                return Fail(Token.Source, Token.Kind == FToken::EKind::End
                                              ? FormatText(FARO_TEXT("Grafo", "Texto.FaltaFinal", "Al final de la línea falta {}."), Needed)
                                              : FormatText(FARO_TEXT("Grafo", "Texto.FaltaAntes", "Antes de {} falta {}."), Shown(Token), Needed));
            }
            [[nodiscard]] FString Shown(const FToken& Token) const
            {
                return FString::Printf("«{}»", Text.substr(static_cast<size_t>(Token.Source.Offset), static_cast<size_t>(Token.Source.Length)));
            }

            // --- Palabras ---
            bool Tokenize(size_t Start, size_t End)
            {
                Tokens.clear();
                Cursor = 0;
                size_t Position = Start;
                const auto At = [&](size_t Index) { return Index < End ? Text[Index] : '\0'; };
                const auto IsDigit = [&](size_t Index) { return At(Index) >= '0' && At(Index) <= '9'; };
                const auto Push = [&](FToken::EKind Kind, size_t Stop, std::string Content)
                {
                    FToken Token{Kind, std::move(Content), {}, {static_cast<int64>(Position), static_cast<int64>(Stop - Position)}};
                    if (Kind == FToken::EKind::Name)
                    {
                        Token.Word = Fold(Token.Text);
                    }
                    Tokens.push_back(std::move(Token));
                    Position = Stop;
                };
                const auto NameEnd = [&](size_t Index)
                {
                    while (Index < End && IsNameCharacter(Text[Index]))
                    {
                        ++Index;
                    }
                    return Index;
                };
                bool bValid = true;
                while (bValid)
                {
                    while (At(Position) == ' ' || At(Position) == '\t' || At(Position) == '\r')
                    {
                        ++Position;
                    }
                    if (Position >= End)
                    {
                        break;
                    }
                    const char Character = Text[Position];
                    if (Character == '/' && At(Position + 1) == '/')
                    {
                        bValid = Fail({static_cast<int64>(Position), static_cast<int64>(End - Position)},
                                      FARO_TEXT("Grafo", "Texto.Barras", "Las notas con dos barras se perderían al volver al lienzo. Escribe en una línea aparte, fuera de los eventos: "
                                                                         "comentario \"tu nota\".")
                                          .ToString());
                    }
                    else if (IsNameStart(Character))
                    {
                        const size_t Stop = NameEnd(Position);
                        Push(FToken::EKind::Name, Stop, std::string(Text.substr(Position, Stop - Position)));
                    }
                    else if (Character == '@' && IsNameStart(At(Position + 1)))
                    {
                        const size_t Stop = NameEnd(Position + 1);
                        Push(FToken::EKind::Label, Stop, Fold(Text.substr(Position + 1, Stop - Position - 1)));
                    }
                    else if (IsDigit(Position) || (Character == '-' && IsDigit(Position + 1)))
                    {
                        size_t Stop = Position + 1;
                        const auto Digits = [&]
                        {
                            while (IsDigit(Stop))
                            {
                                ++Stop;
                            }
                        };
                        Digits();
                        if (At(Stop) == '.' && IsDigit(Stop + 1))
                        {
                            ++Stop;
                            Digits();
                        }
                        const size_t Sign = At(Stop + 1) == '+' || At(Stop + 1) == '-' ? 1u : 0u;
                        if ((At(Stop) == 'e' || At(Stop) == 'E') && IsDigit(Stop + 1 + Sign))
                        {
                            Stop += 1 + Sign;
                            Digits();
                        }
                        const size_t Rest = NameEnd(Stop);
                        if (Rest != Stop)
                        {
                            bValid = Fail({static_cast<int64>(Position), static_cast<int64>(Rest - Position)},
                                          FormatText(FARO_TEXT("Grafo", "Texto.Numero", "«{}» no es un número ni un nombre: un nombre no empieza por una cifra."),
                                                     Text.substr(Position, Rest - Position)));
                            break;
                        }
                        Push(FToken::EKind::Number, Stop, std::string(Text.substr(Position, Stop - Position)));
                    }
                    else if (Character == '-' && Fold(Text.substr(Position + 1, NameEnd(Position + 1) - Position - 1)) == "infinito")
                    {
                        Push(FToken::EKind::Number, NameEnd(Position + 1), "-inf");
                    }
                    else if (Character == '"' || Character == '\'')
                    {
                        bValid = TokenizeString(Position, End, Character);
                    }
                    else if (Character == ':' && At(Position + 1) == ':')
                    {
                        Push(FToken::EKind::Symbol, Position + 2, "::");
                    }
                    else if (std::string_view("(),:=.").find(Character) != std::string_view::npos)
                    {
                        Push(FToken::EKind::Symbol, Position + 1, std::string(1, Character));
                    }
                    else
                    {
                        bValid = Fail({static_cast<int64>(Position), 1}, FormatText(FARO_TEXT("Grafo", "Texto.Signo", "El signo «{}» no se usa aquí."), std::string_view(&Character, 1)));
                    }
                }
                FToken Last;
                Last.Source = {static_cast<int64>(std::max(Position, Start)), 0};
                Tokens.push_back(std::move(Last));
                return bValid;
            }

            bool TokenizeString(size_t& Position, size_t End, char Quote)
            {
                std::string Content;
                size_t Index = Position + 1;
                for (; Index < End && Text[Index] != Quote; ++Index)
                {
                    if (Text[Index] != '\\')
                    {
                        Content += Text[Index];
                        continue;
                    }
                    ++Index;
                    const char Escape = Index < End ? Text[Index] : '\0';
                    unsigned int Code = 0;
                    if (Escape == 'n' || Escape == 'r' || Escape == 't')
                    {
                        Content += Escape == 'n' ? '\n' : Escape == 'r' ? '\r' : '\t';
                    }
                    else if (Escape == '\\' || Escape == '"' || Escape == '\'')
                    {
                        Content += Escape;
                    }
                    else if (Escape == 'x' && Index + 2 < End && std::from_chars(&Text[Index + 1], &Text[Index + 1] + 2, Code, 16).ptr == &Text[Index + 1] + 2)
                    {
                        Content += static_cast<char>(Code);
                        Index += 2;
                    }
                    else
                    {
                        return Fail({static_cast<int64>(Index - 1), Index < End ? 2 : 1},
                                    FARO_TEXT("Grafo", "Texto.Escape", "Tras una barra invertida solo puede ir n, r, t, x con dos cifras, unas comillas u otra barra.").ToString());
                    }
                }
                if (Index >= End)
                {
                    return Fail({static_cast<int64>(Position), static_cast<int64>(End - Position)}, FARO_TEXT("Grafo", "Texto.Comillas", "Faltan las comillas de cierre.").ToString());
                }
                const FSource Source{static_cast<int64>(Position), static_cast<int64>(Index + 1 - Position)};
                Tokens.push_back({Quote == '"' ? FToken::EKind::String : FToken::EKind::Quoted, std::move(Content), {}, Source});
                Position = Index + 1;
                return true;
            }

            [[nodiscard]] const FToken& Peek(size_t Ahead = 0) const { return Tokens[std::min(Cursor + Ahead, Tokens.size() - 1)]; }
            FToken Take()
            {
                FToken Token = Peek();
                Cursor = std::min(Cursor + 1, Tokens.size() - 1);
                return Token;
            }
            [[nodiscard]] bool IsSymbol(std::string_view Symbol, size_t Ahead = 0) const { return Peek(Ahead).Kind == FToken::EKind::Symbol && Peek(Ahead).Text == Symbol; }
            [[nodiscard]] bool IsWord(std::string_view Word, size_t Ahead = 0) const { return Peek(Ahead).Kind == FToken::EKind::Name && Peek(Ahead).Word == Word; }
            [[nodiscard]] bool IsAnyName(size_t Ahead = 0) const { return Peek(Ahead).Kind == FToken::EKind::Name || Peek(Ahead).Kind == FToken::EKind::Quoted; }
            bool TakeSymbol(std::string_view Symbol)
            {
                const bool bFound = IsSymbol(Symbol);
                if (bFound)
                {
                    Take();
                }
                return bFound;
            }
            bool TakeWord(std::string_view Word)
            {
                const bool bFound = IsWord(Word);
                if (bFound)
                {
                    Take();
                }
                return bFound;
            }
            // Un nombre propio. bAnyWord: aquí no se confunde con una palabra reservada.
            bool TakeName(FName& Out, bool bAnyWord = false)
            {
                if (!IsAnyName())
                {
                    return Expected("Nombre", "un nombre");
                }
                if (!bAnyWord && Peek().Kind == FToken::EKind::Name && IsReserved(Peek().Word))
                {
                    return Fail(Peek().Source, FormatText(FARO_TEXT("Grafo", "Texto.Reservada", "{} es una palabra de la sintaxis. Si es un nombre, escríbelo entre comillas simples."),
                                                          Shown(Peek())));
                }
                Out = FName(FString(Take().Text));
                return true;
            }

            // --- Líneas ---
            void ParseLine(size_t Start, size_t End)
            {
                bFailed = false;
                const bool bTokens = Tokenize(Start, End);
                if (Peek().Kind == FToken::EKind::End)
                {
                    return;
                }
                // Aunque la línea tenga un error, abre o cierra su bloque: si no, todo lo que sigue parecería mal.
                (void)bTokens;
                if (!ParseDeclaration() && !ParseStructure())
                {
                    ParseStatement();
                }
                if (!bFailed && Peek().Kind != FToken::EKind::End)
                {
                    Fail(Peek().Source, FormatText(FARO_TEXT("Grafo", "Texto.Sobra", "En esta línea sobra lo que va desde {}."), Shown(Peek())));
                }
            }

            // ¿Empieza la línea por esta palabra, y no es el nombre de algo a lo que se da valor o se llama?
            [[nodiscard]] bool StartsWith(std::string_view Word) const { return IsWord(Word) && !IsSymbol("=", 1) && !IsSymbol("(", 1) && !IsSymbol("::", 1); }

            bool ParseDeclaration()
            {
                const bool bBlock = StartsWith("evento") || StartsWith("suelto");
                if (!bBlock && !StartsWith("grafo") && !StartsWith("variable") && !StartsWith("valor") && !StartsWith("comentario"))
                {
                    return false;
                }
                CloseBlocks(Peek().Source);
                const FToken Word = Take();
                if (Word.Word == "grafo")
                {
                    Wanted.ParentSource = Peek(1).Source;
                    (void)((TakeWord("de") || Expected("De", "«de»")) && TakeName(Wanted.ParentClass, true));
                }
                else if (Word.Word == "variable")
                {
                    ParseVariable();
                }
                else if (Word.Word == "valor")
                {
                    ParseSharedValue();
                }
                else if (Word.Word == "comentario")
                {
                    if (Peek().Kind != FToken::EKind::String)
                    {
                        Expected("Texto", "un texto entre comillas dobles");
                        return true;
                    }
                    Wanted.Comments.push_back({FString(Take().Text)});
                }
                else if (Word.Word == "suelto")
                {
                    Blocks.push_back({.Kind = FBlock::EKind::Loose, .Source = Word.Source});
                }
                else
                {
                    const size_t Event = AddNode(EGraphNodeKind::Event, Peek().Source);
                    Blocks.push_back({.Kind = FBlock::EKind::Event, .Source = Word.Source, .Node = Event, .Flow = std::pair{Event, FName("Then")}});
                    if (!ParseEvent(Event))
                    {
                        Doubt(Wanted.Nodes[Event].Member.ToString().View());
                    }
                }
                return true;
            }

            void Doubt(std::string_view Name) { Wanted.Unsure.insert(Fold(Name)); }

            bool ParseType(FGraphType& Out)
            {
                EGraphType Kind = EGraphType::Exec;
                if (Peek().Kind != FToken::EKind::Name || !ReadType(Peek().Word, Kind))
                {
                    return Expected("Tipo", "un tipo: lógico, entero, decimal, texto, nombre, texto_traducible, vector, rotación, color u objeto y su clase");
                }
                Take();
                Out = Kind;
                return Kind != EGraphType::Object || TakeName(Out.ClassName, true);
            }

            void ParseVariable()
            {
                FWantedVariable Variable;
                Variable.Source = Peek().Source;
                if (!TakeName(Variable.Name))
                {
                    return;
                }
                bool bValid = (TakeSymbol(":") || Expected("DosPuntos", "«:» y el tipo")) && ParseType(Variable.Type);
                if (bValid && TakeSymbol("="))
                {
                    const FSource Source = Peek().Source;
                    FLiteral Literal;
                    bool bFound = false;
                    bValid = ParseLiteral(Literal, bFound) && (bFound || Fail(Source, FARO_TEXT("Grafo", "Texto.ValorFijo", "El valor inicial de una variable tiene que ser un valor fijo, no algo que se calcule.").ToString()));
                    Variable.Default = std::move(Literal);
                }
                if (bValid)
                {
                    Wanted.Variables.push_back(std::move(Variable));
                }
                else
                {
                    Doubt(Variable.Name.ToString().View());
                }
            }

            void ParseSharedValue()
            {
                if (Peek().Kind != FToken::EKind::Label)
                {
                    Expected("Etiqueta", "una etiqueta, como @puerta");
                    return;
                }
                const FToken Label = Take();
                FWantedValue Value;
                const bool bValid = (TakeSymbol("=") || Expected("Igual", "«=»")) && ParseValue(Value) &&
                                    (Value.Kind == FWantedValue::EKind::Node ||
                                     Fail(Value.Source, FARO_TEXT("Grafo", "Texto.ValorSolo", "Aquí va una variable o una consulta. Un valor fijo se escribe donde se usa.").ToString()));
                bValid ? SetLabel(Value.Node, Label) : Doubt("@" + Label.Text);
            }

            void SetLabel(size_t Node, const FToken& Label)
            {
                if (!Labels.insert(Label.Text).second)
                {
                    Fail(Label.Source, FormatText(FARO_TEXT("Grafo", "Texto.EtiquetaRepetida", "La etiqueta @{} ya está en otra línea."), Label.Text));
                    return;
                }
                Wanted.Nodes[Node].Label = Label.Text;
            }

            bool ParseEvent(size_t Index)
            {
                FName Name;
                if (!TakeName(Name))
                {
                    return false;
                }
                Wanted.Nodes[Index].Member = Name;
                Wanted.Nodes[Index].Kind = IsStandardEvent(Name) ? EGraphNodeKind::Event : EGraphNodeKind::CustomEvent;
                if (Peek().Kind == FToken::EKind::End)
                {
                    return true;
                }
                if (IsSymbol("(") && Wanted.Nodes[Index].Kind == EGraphNodeKind::Event)
                {
                    return Fail(Peek().Source, FormatText(FARO_TEXT("Grafo", "Texto.EventoFijo", "El evento {} lo lanza el motor y sus datos no se cambian: no lleva paréntesis."), Name));
                }
                if (!TakeSymbol("("))
                {
                    return true; // Lo que sobra lo dice ParseLine.
                }
                while (!TakeSymbol(")"))
                {
                    FGraphParameter Parameter;
                    if ((!Wanted.Nodes[Index].Parameters.empty() && !TakeSymbol(",") && !Expected("ComaOCierre", "una coma o el paréntesis de cierre")) ||
                        !TakeName(Parameter.Name, true) || (!TakeSymbol(":") && !Expected("DosPuntos", "«:» y el tipo")) || !ParseType(Parameter.Type))
                    {
                        return false;
                    }
                    Wanted.Nodes[Index].Parameters.push_back(std::move(Parameter));
                }
                return true;
            }

            // fin, si no, paso.
            bool ParseStructure()
            {
                const FSource Source = Peek().Source;
                if (StartsWith("fin"))
                {
                    Take();
                    if (!Blocks.empty() && Blocks.back().Kind == FBlock::EKind::Step)
                    {
                        Blocks.pop_back();
                    }
                    if (Blocks.empty())
                    {
                        Fail(Source, FARO_TEXT("Grafo", "Texto.FinSobra", "Este «fin» no cierra nada.").ToString());
                        return true;
                    }
                    Blocks.pop_back();
                    return true;
                }
                if (StartsWith("sino") || (IsWord("si") && IsWord("no", 1) && Peek(2).Kind == FToken::EKind::End))
                {
                    if (Take().Word == "si")
                    {
                        Take();
                    }
                    if (Blocks.empty() || Blocks.back().Kind != FBlock::EKind::If)
                    {
                        Fail(Source, FARO_TEXT("Grafo", "Texto.SiNo", "Este «si no» no sigue a ningún «si».").ToString());
                        return true;
                    }
                    FBlock& Block = Blocks.back();
                    Block.Kind = FBlock::EKind::Else;
                    Block.Flow = std::pair{Block.Node, FName("False")};
                    Block.Closed = FBlock::EClosed::No;
                    return true;
                }
                if (StartsWith("paso"))
                {
                    Take();
                    if (!Blocks.empty() && Blocks.back().Kind == FBlock::EKind::Step)
                    {
                        Blocks.pop_back();
                    }
                    if (Blocks.empty() || Blocks.back().Kind != FBlock::EKind::Sequence)
                    {
                        Fail(Source, FARO_TEXT("Grafo", "Texto.Paso", "Un «paso» solo puede ir en una «secuencia».").ToString());
                        return true;
                    }
                    const size_t Node = Blocks.back().Node;
                    const FName Output(FString::Printf("Then{}", Wanted.Nodes[Node].NumOutputs++));
                    Blocks.push_back({.Kind = FBlock::EKind::Step, .Source = Source, .Node = Node, .Flow = std::pair{Node, Output}});
                    return true;
                }
                return false;
            }

            void CloseBlocks(const FSource&)
            {
                // Se señala dónde se abrió: es lo que hay que cerrar. Un solo aviso por bloque exterior.
                if (!Blocks.empty())
                {
                    const FBlock& Block = Blocks.back().Kind == FBlock::EKind::Step ? Blocks[Blocks.size() - 2] : Blocks.back();
                    Errors.Add(Block.Source, FARO_TEXT("Grafo", "Texto.FaltaFin", "Falta el «fin» de lo que empieza aquí.").ToString());
                }
                Blocks.clear();
            }

            size_t AddNode(EGraphNodeKind Kind, const FSource& Source, bool bStatement = false)
            {
                FWantedNode Node;
                Node.Kind = Kind;
                Node.Source = Source;
                Node.bStatement = bStatement;
                Wanted.Nodes.push_back(std::move(Node));
                return Wanted.Nodes.size() - 1;
            }

            // Sitúa una instrucción a continuación de la anterior. Falso si ahí no se ejecutaría nunca.
            bool Follow(const FSource& Source, std::optional<size_t> Node, const std::string& Label)
            {
                if (Blocks.empty())
                {
                    return Fail(Source, FARO_TEXT("Grafo", "Texto.FueraDeEvento", "Esta instrucción está fuera de un evento. Ponla entre «evento» y «fin», o entre «suelto» y «fin» si aún no la usa ninguno.").ToString());
                }
                FBlock& Block = Blocks.back();
                if (Block.Kind == FBlock::EKind::Sequence)
                {
                    return Fail(Source, FARO_TEXT("Grafo", "Texto.SinPaso", "Dentro de una «secuencia», cada parte empieza con «paso».").ToString());
                }
                switch (Block.Closed)
                {
                case FBlock::EClosed::No: break;
                case FBlock::EClosed::Jump:
                    return Fail(Source, FARO_TEXT("Grafo", "Texto.TrasIr", "Lo que va detrás de «ir a» no se ejecutaría nunca.").ToString());
                case FBlock::EClosed::Branch:
                    return Fail(Source, FARO_TEXT("Grafo", "Texto.TrasSi", "Lo que va detrás de un «si» no se ejecutaría. Ponlo dentro, en cada camino, o usa una «secuencia» con el «si» en el primer paso.").ToString());
                case FBlock::EClosed::Sequence:
                    return Fail(Source, FARO_TEXT("Grafo", "Texto.TrasSecuencia", "Lo que va detrás de una «secuencia» no se ejecutaría. Ponlo en otro «paso».").ToString());
                }
                if (Block.Flow)
                {
                    Wanted.Links.push_back({Block.Flow->first, Block.Flow->second, Node.value_or(0), Label, Source});
                }
                Block.Flow.reset();
                return true;
            }

            void ParseStatement()
            {
                std::optional<FToken> Label;
                if (Peek().Kind == FToken::EKind::Label)
                {
                    Label = Take();
                }
                const FToken First = Peek();
                const size_t NodesBefore = Wanted.Nodes.size();
                if (StartsWith("ir"))
                {
                    Take();
                    if ((TakeWord("a") || Expected("A", "«a» y una etiqueta")) && (Peek().Kind == FToken::EKind::Label || Expected("Etiqueta", "una etiqueta, como @puerta")))
                    {
                        const FToken Target = Take();
                        if (Label)
                        {
                            Fail(Label->Source, FARO_TEXT("Grafo", "Texto.EtiquetaIr", "«ir a» no es un nodo y no puede llevar etiqueta delante.").ToString());
                        }
                        Follow(Target.Source, std::nullopt, Target.Text);
                    }
                    if (!Blocks.empty())
                    {
                        Blocks.back().Closed = FBlock::EClosed::Jump;
                    }
                }
                else if (StartsWith("esperar"))
                {
                    const size_t Node = Begin(EGraphNodeKind::Delay);
                    ParseFixed(Node, "Seconds");
                    Continue(Node, "Then");
                }
                else if (IsWord("si"))
                {
                    const size_t Node = Begin(EGraphNodeKind::Branch);
                    Open(FBlock::EKind::If, Node, "True", FBlock::EClosed::Branch, First.Source);
                    (void)(ParseFixed(Node, "Condition") && (TakeWord("entonces") || Expected("Entonces", "«entonces»")));
                }
                else if (StartsWith("secuencia"))
                {
                    const size_t Node = Begin(EGraphNodeKind::Sequence);
                    Open(FBlock::EKind::Sequence, Node, {}, FBlock::EClosed::Sequence, First.Source);
                }
                else if (StartsWith("repetir"))
                {
                    const size_t Node = Begin(EGraphNodeKind::ForLoop);
                    Continue(Node, "Completed");
                    Open(FBlock::EKind::Loop, Node, "Body", FBlock::EClosed::No, First.Source);
                    (void)((TakeWord("desde") || Expected("Desde", "«desde»")) && ParseFixed(Node, "First") && (TakeWord("hasta") || Expected("Hasta", "«hasta»")) &&
                           ParseFixed(Node, "Last"));
                }
                else if (StartsWith("lanzar"))
                {
                    Take();
                    const size_t Node = AddNode(EGraphNodeKind::CallEvent, Peek().Source, true);
                    Follow(First.Source, Node, {});
                    Continue(Node, "Then");
                    FName Name;
                    if (TakeName(Name))
                    {
                        Wanted.Nodes[Node].Member = Name;
                        ParseArguments(Node);
                    }
                }
                else if (IsAnyName() && IsSymbol("=", 1))
                {
                    const size_t Node = AddNode(EGraphNodeKind::SetVariable, First.Source, true);
                    Follow(First.Source, Node, {});
                    Continue(Node, "Then");
                    FName Name;
                    if (TakeName(Name))
                    {
                        Wanted.Nodes[Node].Member = Name;
                        Take();
                        ParseFixed(Node, "Value");
                    }
                }
                else if (IsAnyName() && (IsSymbol("(", 1) || IsSymbol("::", 1)))
                {
                    const size_t Node = AddNode(EGraphNodeKind::CallFunction, First.Source, true);
                    Follow(First.Source, Node, {});
                    Continue(Node, "Then");
                    ParseCall(Node);
                }
                else
                {
                    Fail(First.Source, FARO_TEXT("Grafo", "Texto.NoEntiendo", "No se reconoce esta instrucción. Puede ser una llamada con paréntesis, una variable con «=», o empezar por: esperar, si, "
                                                                              "secuencia, repetir, lanzar o ir a.")
                                           .ToString());
                }
                if (Label && NodesBefore < Wanted.Nodes.size())
                {
                    SetLabel(NodesBefore, *Label);
                }
                else if (Label)
                {
                    Doubt("@" + Label->Text);
                }
                if (bFailed)
                {
                    // Un nodo a medias no se crea: solo daría más errores. Lo que se conecte a él se pasa por alto.
                    for (size_t Index = NodesBefore; Index < Wanted.Nodes.size(); ++Index)
                    {
                        Broken.insert(Index);
                    }
                }
            }

            size_t Begin(EGraphNodeKind Kind)
            {
                const FSource Source = Take().Source;
                const size_t Node = AddNode(Kind, Source, true);
                Follow(Source, Node, {});
                return Node;
            }
            void Continue(size_t Node, FName Output)
            {
                if (!Blocks.empty() && Blocks.back().Closed == FBlock::EClosed::No && Blocks.back().Kind != FBlock::EKind::Sequence)
                {
                    Blocks.back().Flow = std::pair{Node, Output};
                }
            }
            void Open(FBlock::EKind Kind, size_t Node, FName Output, FBlock::EClosed After, const FSource& Source)
            {
                if (!Blocks.empty() && After != FBlock::EClosed::No && Blocks.back().Closed == FBlock::EClosed::No)
                {
                    Blocks.back().Closed = After;
                }
                FBlock Block{.Kind = Kind, .Source = Source, .Node = Node};
                if (!Output.IsNone())
                {
                    Block.Flow = std::pair{Node, Output};
                }
                Blocks.push_back(std::move(Block));
            }

            // --- Valores ---
            bool ParseFixed(size_t Node, FName Pin)
            {
                FWantedArgument Argument;
                Argument.Name = Pin;
                Argument.Source = Peek().Source;
                if (!ParseValue(Argument.Value))
                {
                    return false;
                }
                Wanted.Nodes[Node].Arguments.push_back(std::move(Argument));
                return true;
            }

            // Falso si está mal escrito. bOutFound dice si había un valor fijo.
            bool ParseLiteral(FLiteral& Out, bool& bOutFound)
            {
                bOutFound = true;
                const FToken& Token = Peek();
                if (Token.Kind == FToken::EKind::String || Token.Kind == FToken::EKind::Number)
                {
                    Out.Kind = Token.Kind == FToken::EKind::String ? FLiteral::EKind::String : FLiteral::EKind::Number;
                    Out.Text = Take().Text;
                    return true;
                }
                if (Token.Kind == FToken::EKind::Name && !IsSymbol(".", 1) && !IsSymbol("::", 1))
                {
                    if (Token.Word == "si" || Token.Word == "no")
                    {
                        Out.Kind = FLiteral::EKind::Bool;
                        Out.bValue = Take().Word == "si";
                        return true;
                    }
                    if (Token.Word == "ninguno")
                    {
                        Take();
                        return true;
                    }
                    if (Token.Word == "infinito" || Token.Word == "indefinido")
                    {
                        Out.Kind = FLiteral::EKind::Number;
                        Out.Text = Take().Word == "infinito" ? "inf" : "nan";
                        return true;
                    }
                    if (Token.Word == "vector" || Token.Word == "rotacion" || Token.Word == "color")
                    {
                        Out.Kind = Token.Word == "vector" ? FLiteral::EKind::Vector : Token.Word == "color" ? FLiteral::EKind::Color : FLiteral::EKind::Rotator;
                        Take();
                        return ParseParts(Out);
                    }
                }
                bOutFound = false;
                return true;
            }

            bool ParseParts(FLiteral& Out)
            {
                const size_t Count = Out.Kind == FLiteral::EKind::Color ? 4 : 3;
                if (!TakeSymbol("(") && !Expected("Apertura", "un paréntesis"))
                {
                    return false;
                }
                for (size_t Index = 0; Index < Count; ++Index)
                {
                    FLiteral Part;
                    bool bFound = false;
                    if ((Index > 0 && !TakeSymbol(",") && !Expected("Coma", "una coma y otro número")) || !ParseLiteral(Part, bFound))
                    {
                        return false;
                    }
                    if (!bFound || Part.Kind != FLiteral::EKind::Number)
                    {
                        return Expected("Numero", "un número");
                    }
                    Out.Parts[Index] = std::move(Part.Text);
                }
                return TakeSymbol(")") || Expected("Cierre", "el paréntesis de cierre");
            }

            bool ParseValue(FWantedValue& Out)
            {
                Out.Source = Peek().Source;
                bool bLiteral = false;
                if (!ParseLiteral(Out.Literal, bLiteral) || bLiteral)
                {
                    return !bFailed;
                }
                if (Peek().Kind == FToken::EKind::Label)
                {
                    Out.Kind = FWantedValue::EKind::Label;
                    Out.Name = Take().Text;
                    return !TakeSymbol(".") || TakeName(Out.Pin, true);
                }
                if (!IsAnyName())
                {
                    return Expected("Valor", "un valor");
                }
                if (IsSymbol(".", 1))
                {
                    FName Event;
                    if (!TakeName(Event))
                    {
                        return false;
                    }
                    Take();
                    Out.Kind = FWantedValue::EKind::Event;
                    Out.Name = Event.ToString().ToStdString();
                    return TakeName(Out.Pin, true);
                }
                Out.Kind = FWantedValue::EKind::Node;
                const bool bCall = IsSymbol("(", 1) || IsSymbol("::", 1);
                Out.Node = AddNode(bCall ? EGraphNodeKind::CallFunction : EGraphNodeKind::GetVariable, Out.Source);
                if (bCall)
                {
                    return ParseCall(Out.Node);
                }
                FName Name;
                const bool bValid = TakeName(Name);
                Wanted.Nodes[Out.Node].Member = Name;
                return bValid;
            }

            // [Clase::]Función(argumentos) [en objeto]
            bool ParseCall(size_t Node)
            {
                FName ClassName;
                FName Name;
                const bool bQualified = IsSymbol("::", 1);
                if ((bQualified && (!TakeName(ClassName) || !TakeSymbol("::"))) || !TakeName(Name))
                {
                    return false;
                }
                Wanted.Nodes[Node].Member = Name;
                Wanted.Nodes[Node].ClassName = bQualified ? ClassName : FindDeclaringClass(Base.GetParentClassName(), Name);
                return ParseArguments(Node) && (!TakeWord("en") || ParseFixed(Node, "Target"));
            }

            bool ParseArguments(size_t Node)
            {
                if (!TakeSymbol("(") && !Expected("Apertura", "un paréntesis"))
                {
                    return false;
                }
                bool bFirst = true;
                while (!TakeSymbol(")"))
                {
                    if (!std::exchange(bFirst, false) && !TakeSymbol(",") && !Expected("ComaOCierre", "una coma o el paréntesis de cierre"))
                    {
                        return false;
                    }
                    FWantedArgument Argument;
                    Argument.Source = Peek().Source;
                    if (IsAnyName() && IsSymbol(":", 1))
                    {
                        TakeName(Argument.Name, true);
                        Take();
                    }
                    if (!ParseValue(Argument.Value))
                    {
                        return false;
                    }
                    Wanted.Nodes[Node].Arguments.push_back(std::move(Argument));
                }
                return true;
            }

            std::string_view Text;
            const FGraph& Base;
            FErrorList& Errors;
            FWanted Wanted;
            TArray<FToken> Tokens;
            size_t Cursor = 0;
            bool bFailed = false;
            TArray<FBlock> Blocks;
            std::set<std::string> Labels;

        public:
            std::set<size_t> Broken;
        };

        // --- Valores fijos --------------------------------------------------------------------------

        template <typename T>
        bool ParseNumber(const std::string& Text, T& Out)
        {
            const auto [Last, Error] = std::from_chars(Text.data(), Text.data() + Text.size(), Out);
            return Error == std::errc() && Last == Text.data() + Text.size();
        }

        // Falso si no vale para ese tipo.
        bool MakeValue(const FLiteral& Literal, EGraphType Type, FGraphValue& Out)
        {
            std::array<float, 4> Parts{};
            const auto ReadParts = [&](size_t Count)
            {
                for (size_t Index = 0; Index < Count; ++Index)
                {
                    if (!ParseNumber(Literal.Parts[Index], Parts[Index]))
                    {
                        return false;
                    }
                }
                return true;
            };
            using EKind = FLiteral::EKind;
            switch (Type)
            {
            case EGraphType::Bool: Out = FGraphValue(FValue(Literal.bValue)); return Literal.Kind == EKind::Bool;
            case EGraphType::Integer:
            {
                int64 Number = 0;
                const bool bValid = Literal.Kind == EKind::Number && ParseNumber(Literal.Text, Number);
                Out = FGraphValue(FValue(Number));
                return bValid;
            }
            case EGraphType::Number:
            {
                double Number = 0.0;
                const bool bValid = Literal.Kind == EKind::Number && ParseNumber(Literal.Text, Number);
                Out = FGraphValue(FValue(Number));
                return bValid;
            }
            case EGraphType::String: Out = FGraphValue(FValue(FString(Literal.Text))); return Literal.Kind == EKind::String;
            case EGraphType::Name: Out = FGraphValue(FValue(Literal.Text.empty() ? FName() : FName(FString(Literal.Text)))); return Literal.Kind == EKind::String;
            case EGraphType::Text: Out = FGraphValue(FValue(FText::AsCultureInvariant(FString(Literal.Text)))); return Literal.Kind == EKind::String;
            case EGraphType::Vector:
                if (Literal.Kind != EKind::Vector || !ReadParts(3))
                {
                    return false;
                }
                Out = FGraphValue(FValue(FVector3{Parts[0], Parts[1], Parts[2]}));
                return true;
            case EGraphType::Rotator:
                if (Literal.Kind != EKind::Rotator || !ReadParts(3))
                {
                    return false;
                }
                Out = FGraphValue(FValue(FRotator{Parts[0], Parts[1], Parts[2]}));
                return true;
            case EGraphType::Color:
                if (Literal.Kind != EKind::Color || !ReadParts(4))
                {
                    return false;
                }
                Out = FGraphValue(FValue(FLinearColor{Parts[0], Parts[1], Parts[2], Parts[3]}));
                return true;
            case EGraphType::Object: Out = FGraphValue::MakeDefault(Type); return Literal.Kind == EKind::None;
            case EGraphType::Exec: break;
            }
            return false;
        }

        // Las entradas a las que se puede dar valor por posición.
        TArray<const FGraphPin*> GetDataInputs(const FGraphNode& Node)
        {
            TArray<const FGraphPin*> Result;
            for (const FGraphPin& Pin : Node.Inputs)
            {
                if (!Pin.Type.IsExec() && !(Node.Kind == EGraphNodeKind::CallFunction && Pin.Name == FName("Target")))
                {
                    Result.push_back(&Pin);
                }
            }
            return Result;
        }

        // El pin de cada argumento, o nullptr si no existe.
        TArray<const FGraphPin*> ResolveArguments(const FWantedNode& Wanted, const FGraphNode& Node)
        {
            const TArray<const FGraphPin*> Inputs = GetDataInputs(Node);
            TArray<const FGraphPin*> Result;
            size_t Position = 0;
            for (const FWantedArgument& Argument : Wanted.Arguments)
            {
                const FGraphPin* Pin = nullptr;
                if (Argument.Name.IsNone())
                {
                    Pin = Position < Inputs.size() ? Inputs[Position] : nullptr;
                    ++Position;
                }
                else
                {
                    Pin = Node.FindInput(Argument.Name);
                    Pin = Pin != nullptr && Pin->Type.IsExec() ? nullptr : Pin;
                }
                Result.push_back(Pin);
            }
            return Result;
        }

        // --- 2. Emparejar ---------------------------------------------------------------------------

        bool IsSameKey(const FWantedNode& Wanted, const FGraphNode& Node)
        {
            return Wanted.Kind == Node.Kind && Wanted.Member == Node.Member && Wanted.ClassName == Node.ClassName;
        }

        // ¿Recibe además los mismos valores? Distingue tres «Mostrar» seguidos con textos distintos.
        bool HasSameValues(const FWantedNode& Wanted, const FGraphNode& Node, const FGraph& Graph)
        {
            const TArray<const FGraphPin*> Pins = ResolveArguments(Wanted, Node);
            for (size_t Index = 0; Index < Pins.size(); ++Index)
            {
                const FWantedValue& Value = Wanted.Arguments[Index].Value;
                const FGraphPin* const Pin = Pins[Index];
                const bool bConnected = Pin != nullptr && Graph.FindConnectionTo({Node.Id, Pin->Name}) != nullptr;
                FGraphValue Fixed;
                if (Pin == nullptr || bConnected != (Value.Kind != FWantedValue::EKind::Literal) ||
                    (!bConnected && (!MakeValue(Value.Literal, Pin->Type.Kind, Fixed) || WriteValue(Fixed, Pin->Type.Kind) != WriteValue(Pin->Default, Pin->Type.Kind))))
                {
                    return false;
                }
            }
            return true;
        }

        // Para cada nodo pedido, el Id del que ya había, o 0.
        TArray<int32> MatchNodes(const FWanted& Wanted, const FGraphDocument& Base)
        {
            const FGraph& Graph = Base.Graph;
            TArray<int32> Result(Wanted.Nodes.size(), 0);
            std::set<int32> Used;
            const auto Pair = [&](size_t Index, int32 Node)
            {
                Result[Index] = Node;
                Used.insert(Node);
            };
            // Las etiquetas que puso WriteGraphText dicen cuál es. Los eventos no se repiten.
            for (size_t Index = 0; Index < Wanted.Nodes.size(); ++Index)
            {
                const FWantedNode& Node = Wanted.Nodes[Index];
                int32 Id = 0;
                const FGraphNode* Found = nullptr;
                if (Node.Label.starts_with("nodo") && ParseNumber(Node.Label.substr(4), Id))
                {
                    Found = Graph.FindNode(Id);
                }
                else if (Node.Kind == EGraphNodeKind::Event || Node.Kind == EGraphNodeKind::CustomEvent)
                {
                    Found = Graph.FindEvent(Node.Member);
                }
                if (Found != nullptr && IsSameKey(Node, *Found) && !Used.contains(Found->Id))
                {
                    Pair(Index, Found->Id);
                }
            }
            // El resto, por orden: la correspondencia que más nodos conserva sin cruzarse, como al comparar dos
            // versiones de un archivo. Prefiere los que además tienen los mismos valores.
            TArray<size_t> New;
            TArray<const FGraphNode*> Old;
            for (size_t Index = 0; Index < Wanted.Nodes.size(); ++Index)
            {
                if (Result[Index] == 0)
                {
                    New.push_back(Index);
                }
            }
            for (const FGraphTextSpan& Span : WriteGraphText(Base).Spans)
            {
                if (!Used.contains(Span.Node))
                {
                    Old.push_back(Graph.FindNode(Span.Node));
                }
            }
            const auto Score = [&](size_t A, size_t B) -> int32
            {
                const FWantedNode& Node = Wanted.Nodes[New[A]];
                return !IsSameKey(Node, *Old[B]) ? 0 : HasSameValues(Node, *Old[B], Graph) ? 3 : 1;
            };
            size_t Start = 0;
            while (Start < New.size() && Start < Old.size() && Score(Start, Start) == 3)
            {
                Pair(New[Start], Old[Start]->Id);
                ++Start;
            }
            size_t NewEnd = New.size();
            size_t OldEnd = Old.size();
            while (NewEnd > Start && OldEnd > Start && Score(NewEnd - 1, OldEnd - 1) == 3)
            {
                Pair(New[--NewEnd], Old[--OldEnd]->Id);
            }
            const size_t Rows = NewEnd - Start;
            const size_t Columns = OldEnd - Start;
            constexpr size_t MaxCells = 250'000; // Con más cambios de golpe basta el reparto de después.
            if (Rows > 0 && Columns > 0 && Rows <= MaxCells / Columns)
            {
                TArray<int32> Best((Rows + 1) * (Columns + 1), 0);
                TArray<int32> Scores(Rows * Columns, 0);
                const auto At = [Columns](size_t Row, size_t Column) { return Row * (Columns + 1) + Column; };
                for (size_t Row = Rows; Row-- > 0;)
                {
                    for (size_t Column = Columns; Column-- > 0;)
                    {
                        const int32 Value = Scores[Row * Columns + Column] = Score(Start + Row, Start + Column);
                        Best[At(Row, Column)] = std::max({Best[At(Row + 1, Column)], Best[At(Row, Column + 1)], Value > 0 ? Best[At(Row + 1, Column + 1)] + Value : 0});
                    }
                }
                for (size_t Row = 0, Column = 0; Row < Rows && Column < Columns;)
                {
                    const int32 Value = Scores[Row * Columns + Column];
                    if (Value > 0 && Best[At(Row, Column)] == Best[At(Row + 1, Column + 1)] + Value)
                    {
                        Pair(New[Start + Row], Old[Start + Column]->Id);
                        ++Row;
                        ++Column;
                    }
                    else
                    {
                        Best[At(Row, Column)] == Best[At(Row + 1, Column)] ? ++Row : ++Column;
                    }
                }
            }
            // Los que han cambiado de sitio. En la última vuelta, los que hacen otra cosa del mismo tipo (se ha
            // cambiado el nombre de la función o de la variable): se crean de nuevo, pero donde estaba el otro.
            for (const int32 Needed : {3, 1, 0})
            {
                for (size_t A = 0; A < New.size(); ++A)
                {
                    for (size_t B = 0; Result[New[A]] == 0 && B < Old.size(); ++B)
                    {
                        if (!Used.contains(Old[B]->Id) && Wanted.Nodes[New[A]].Kind == Old[B]->Kind && Score(A, B) >= Needed)
                        {
                            Pair(New[A], Old[B]->Id);
                        }
                    }
                }
            }
            return Result;
        }

        // --- 3. Cambiar el grafo --------------------------------------------------------------------

        class FBuilder
        {
        public:
            FBuilder(const FWanted& InWanted, const std::set<size_t>& InBroken, const FGraphDocument& InBase, FErrorList& InErrors)
                : Wanted(InWanted), Broken(InBroken), Base(InBase), Errors(InErrors), Document(InBase), Graph(Document.Graph)
            {
            }

            FGraphDocument Build(TArray<FGraphTextSpan>& OutSpans)
            {
                if (!Wanted.ParentClass.IsNone() && Wanted.ParentClass != Base.Graph.GetParentClassName())
                {
                    Errors.Add(Wanted.ParentSource, FormatText(FARO_TEXT("Grafo", "Texto.OtraClase", "Este grafo es de la clase {} y aquí no se puede cambiar. Para otra clase, crea un grafo nuevo."),
                                                               Base.Graph.GetParentClassName()));
                }
                ApplyVariables();
                ApplyNodes();
                ApplyValues();
                ApplyConnections();
                ApplyComments();
                PlaceNewNodes();
                for (size_t Index = 0; Index < Ids.size(); ++Index)
                {
                    if (Ids[Index] != 0)
                    {
                        OutSpans.push_back({Ids[Index], Wanted.Nodes[Index].Source.Offset});
                    }
                }
                return std::move(Document);
            }

        private:
            [[nodiscard]] bool IsUnsure(std::string_view Name) const { return Wanted.Unsure.contains(Fold(Name)); }

            void ApplyVariables()
            {
                TArray<FGraphVariable> Variables;
                for (const FWantedVariable& Item : Wanted.Variables)
                {
                    const FGraphVariable* const Old = Base.Graph.FindVariable(Item.Name);
                    FGraphVariable Variable{Item.Name, Item.Type, FGraphValue::MakeDefault(Item.Type.Kind)};
                    if (Item.Default && !MakeValue(*Item.Default, Item.Type.Kind, Variable.Default))
                    {
                        Errors.Add(Item.Source, FormatText(FARO_TEXT("Grafo", "ValorInicial", "El valor inicial de {} debe ser: {}."), Item.Name, Item.Type.Describe()));
                    }
                    const bool bSameType = Old != nullptr && Old->Type == Item.Type;
                    if (!bSameType && Item.Type.Kind == EGraphType::Object)
                    {
                        CheckClass(Item.Type.ClassName, Item.Source);
                    }
                    if (bSameType && WriteValue(Old->Default, Item.Type.Kind) == WriteValue(Variable.Default, Item.Type.Kind))
                    {
                        Variable = *Old;
                    }
                    Variables.push_back(std::move(Variable));
                }
                const auto IsSame = [](const FGraphVariable& A, const FGraphVariable& B)
                { return A.Name == B.Name && A.Type == B.Type && WriteValue(A.Default, A.Type.Kind) == WriteValue(B.Default, B.Type.Kind); };
                if (std::ranges::equal(Variables, Graph.GetVariables(), IsSame))
                {
                    return;
                }
                for (const FGraphVariable& Variable : Base.Graph.GetVariables())
                {
                    Graph.RemoveVariable(Variable.Name);
                }
                for (size_t Index = 0; Index < Variables.size(); ++Index)
                {
                    FString Error;
                    if (!Graph.AddVariable(Variables[Index].Name, Variables[Index].Type, Variables[Index].Default, &Error))
                    {
                        Errors.Add(Wanted.Variables[Index].Source, Error);
                    }
                }
            }

            void CheckClass(FName ClassName, const FSource& Source)
            {
                if (FReflectionRegistry::FindClass(ClassName) == nullptr)
                {
                    Errors.Add(Source, FormatText(FARO_TEXT("Grafo", "Texto.SinClase", "No existe la clase {}."), ClassName));
                }
            }

            void ApplyNodes()
            {
                const TArray<int32> Matches = MatchNodes(Wanted, Base);
                Ids.assign(Wanted.Nodes.size(), 0);
                const std::set<int32> Kept(Matches.begin(), Matches.end());
                for (const FGraphNode& Node : Base.Graph.GetNodes())
                {
                    if (!Kept.contains(Node.Id))
                    {
                        Graph.RemoveNode(Node.Id);
                        Document.Positions.erase(Node.Id);
                    }
                }
                // Antes los eventos: los nodos que los lanzan copian sus datos.
                for (const bool bEvents : {true, false})
                {
                    for (size_t Index = 0; Index < Wanted.Nodes.size(); ++Index)
                    {
                        const FWantedNode& Node = Wanted.Nodes[Index];
                        if ((Node.Kind == EGraphNodeKind::Event || Node.Kind == EGraphNodeKind::CustomEvent) == bEvents)
                        {
                            const FGraphNode* const Old = Graph.FindNode(Matches[Index]);
                            if (Old != nullptr && CanKeep(Node, *Old))
                            {
                                Ids[Index] = Old->Id;
                            }
                            else
                            {
                                Ids[Index] = Replace(Index, Matches[Index]);
                            }
                            CheckUse(Index);
                        }
                    }
                }
            }

            [[nodiscard]] bool CanKeep(const FWantedNode& Node, const FGraphNode& Old) const
            {
                if (!IsSameKey(Node, Old))
                {
                    return false;
                }
                if (Node.Kind == EGraphNodeKind::Sequence)
                {
                    return static_cast<size_t>(Node.NumOutputs) == Old.Outputs.size();
                }
                if (Node.Kind == EGraphNodeKind::CustomEvent)
                {
                    return std::ranges::equal(Node.Parameters, std::ranges::subrange(Old.Outputs.begin() + 1, Old.Outputs.end()),
                                              [](const FGraphParameter& A, const FGraphPin& B) { return A.Name == B.Name && A.Type == B.Type; });
                }
                // Lo que ya estaba anticuado (una función de C++ que cambió) se queda como estaba, salvo que el texto
                // ya no encaje con ello: entonces es que se está poniendo al día.
                const FGraphNode* const Before = Base.Graph.FindNode(Old.Id);
                return Graph.IsNodeUpToDate(Old) || (!Base.Graph.IsNodeUpToDate(*Before) && std::ranges::count(ResolveArguments(Node, Old), nullptr) == 0);
            }

            int32 Replace(size_t Index, int32 OldId)
            {
                std::optional<FGraphNode> Old;
                if (const FGraphNode* const Found = Graph.FindNode(OldId))
                {
                    Old = *Found;
                    Graph.RemoveNode(OldId);
                }
                std::optional<FVector2> Position;
                if (const auto Found = Document.Positions.find(OldId); Found != Document.Positions.end())
                {
                    Position = Found->second;
                    Document.Positions.erase(Found);
                }
                const int32 Id = Broken.contains(Index) ? 0 : Create(Wanted.Nodes[Index]);
                if (Id != 0 && Position)
                {
                    Document.Positions[Id] = *Position;
                }
                if (Id != 0 && Old)
                {
                    for (const FGraphPin& Pin : Old->Inputs)
                    {
                        const FGraphPin* const New = Graph.FindNode(Id)->FindInput(Pin.Name);
                        if (New != nullptr && New->Type == Pin.Type)
                        {
                            (void)Graph.SetPinDefault({Id, Pin.Name}, Pin.Default);
                        }
                    }
                }
                return Id;
            }

            int32 Create(const FWantedNode& Node)
            {
                FString Error;
                int32 Id = 0;
                switch (Node.Kind)
                {
                case EGraphNodeKind::Event:
                {
                    EGraphEvent Event = EGraphEvent::BeginPlay;
                    if (!IsStandardEvent(Node.Member, &Event))
                    {
                        return 0; // Sin nombre: ya se ha dicho al leerlo.
                    }
                    Id = Graph.AddEvent(Event, &Error);
                    break;
                }
                case EGraphNodeKind::CustomEvent:
                    for (const FGraphParameter& Parameter : Node.Parameters)
                    {
                        if (Parameter.Type.Kind == EGraphType::Object)
                        {
                            CheckClass(Parameter.Type.ClassName, Node.Source);
                        }
                    }
                    Id = Graph.AddCustomEvent(Node.Member, Node.Parameters, &Error);
                    break;
                case EGraphNodeKind::CallFunction:
                    if (Node.ClassName.IsNone())
                    {
                        Error = FormatText(FARO_TEXT("Grafo", "Texto.SinFuncion", "La clase del grafo no tiene una función llamada {}. Si es de otra clase, escribe Clase::{}."), Node.Member, Node.Member);
                        break;
                    }
                    Id = Graph.AddFunctionCall(Node.ClassName, Node.Member, &Error);
                    break;
                case EGraphNodeKind::CallEvent: Id = Graph.AddEventCall(Node.Member, &Error); break;
                case EGraphNodeKind::GetVariable: Id = Graph.AddGetVariable(Node.Member, &Error); break;
                case EGraphNodeKind::SetVariable: Id = Graph.AddSetVariable(Node.Member, &Error); break;
                case EGraphNodeKind::Branch: Id = Graph.AddBranch(); break;
                case EGraphNodeKind::Sequence:
                    if (Node.NumOutputs < 2 || Node.NumOutputs > FGraph::MaxSequenceOutputs)
                    {
                        Error = FormatText(FARO_TEXT("Grafo", "Texto.NumeroDePasos", "Una «secuencia» lleva entre 2 y {} pasos, y esta tiene {}."), FGraph::MaxSequenceOutputs, Node.NumOutputs);
                        break;
                    }
                    Id = Graph.AddSequence(Node.NumOutputs);
                    break;
                case EGraphNodeKind::ForLoop: Id = Graph.AddForLoop(); break;
                case EGraphNodeKind::Delay: Id = Graph.AddDelay(); break;
                }
                if (Id == 0 && !IsUnsure(Node.Member.ToString().View()))
                {
                    Errors.Add(Node.Source, Error);
                }
                return Id;
            }

            // Una orden no da un valor en medio de una expresión, ni una consulta sirve de instrucción.
            void CheckUse(size_t Index)
            {
                const FWantedNode& Item = Wanted.Nodes[Index];
                const FGraphNode* const Node = Graph.FindNode(Ids[Index]);
                if (Node == nullptr || Node->IsEvent())
                {
                    return;
                }
                if (Item.bStatement && Node->FindInput("Exec") == nullptr)
                {
                    Errors.Add(Item.Source, FormatText(FARO_TEXT("Grafo", "Texto.SoloConsulta", "{} solo consulta un valor y no es una instrucción: escríbelo donde se use ese valor."), Item.Member));
                }
                else if (!Item.bStatement && !Node->IsPure())
                {
                    Errors.Add(Item.Source, FormatText(FARO_TEXT("Grafo", "Texto.SoloOrden", "{} es una acción. Ponla antes en su propia línea con una etiqueta, como @paso, y usa aquí @paso.Result."),
                                                       Item.Member));
                }
                else
                {
                    return;
                }
                Ids[Index] = 0;
            }

            void ApplyValues()
            {
                for (size_t Index = 0; Index < Wanted.Nodes.size(); ++Index)
                {
                    if (Ids[Index] == 0)
                    {
                        continue;
                    }
                    const FWantedNode& Item = Wanted.Nodes[Index];
                    const FGraphNode Node = *Graph.FindNode(Ids[Index]); // Copia: SetPinDefault cambia el del grafo.
                    const TArray<const FGraphPin*> Pins = ResolveArguments(Item, Node);
                    std::set<FName> Given;
                    for (size_t Argument = 0; Argument < Pins.size(); ++Argument)
                    {
                        ApplyValue(Node, Item.Arguments[Argument], Pins[Argument], Given);
                    }
                    // Lo que no se escribe vale lo de serie.
                    for (const FGraphPin& Pin : Node.Inputs)
                    {
                        if (!Pin.Type.IsExec() && Pin.Type.Kind != EGraphType::Object && !Given.contains(Pin.Name))
                        {
                            SetDefault(Node.Id, Pin, FGraphValue::MakeDefault(Pin.Type.Kind));
                        }
                    }
                }
            }

            void SetDefault(int32 Node, const FGraphPin& Pin, const FGraphValue& Value)
            {
                if (WriteValue(Value, Pin.Type.Kind) != WriteValue(Pin.Default, Pin.Type.Kind))
                {
                    verify(Graph.SetPinDefault({Node, Pin.Name}, Value));
                }
            }

            void ApplyValue(const FGraphNode& Node, const FWantedArgument& Argument, const FGraphPin* Pin, std::set<FName>& Given)
            {
                if (Pin == nullptr)
                {
                    FString Names;
                    for (const FGraphPin* const Input : GetDataInputs(Node))
                    {
                        Names = Names.IsEmpty() ? Input->Name.ToString() : FString::Printf("{}, {}", Names, Input->Name);
                    }
                    Errors.Add(Argument.Source, Names.IsEmpty() ? FormatText(FARO_TEXT("Grafo", "Texto.SinDatos", "{} no recibe datos entre los paréntesis."), Node.Member)
                                                : Argument.Name.IsNone()
                                                    ? FormatText(FARO_TEXT("Grafo", "Texto.DatoDeMas", "{} no recibe tantos datos. Los que admite son: {}."), Node.Member, Names)
                                                    : FormatText(FARO_TEXT("Grafo", "Texto.SinDato", "{} no tiene un dato llamado {}. Los que admite son: {}."), Node.Member, Argument.Name, Names));
                    return;
                }
                if (!Given.insert(Pin->Name).second)
                {
                    Errors.Add(Argument.Source, FormatText(FARO_TEXT("Grafo", "Texto.DatoRepetido", "El dato {} está dos veces."), Pin->Name));
                    return;
                }
                const FWantedValue& Value = Argument.Value;
                if (Value.Kind == FWantedValue::EKind::Literal)
                {
                    FGraphValue Fixed;
                    if (!MakeValue(Value.Literal, Pin->Type.Kind, Fixed))
                    {
                        Errors.Add(Value.Source, FormatText(FARO_TEXT("Grafo", "ValorNoValido", "{} no admite ese valor. Su tipo es: {}."), Pin->DisplayName, Pin->Type.Describe()));
                    }
                    else if (Pin->Type.Kind != EGraphType::Object)
                    {
                        SetDefault(Node.Id, *Pin, Fixed);
                    }
                    return;
                }
                FGraphPinRef From;
                if (ResolveOutput(Value, From))
                {
                    Connections.push_back({{From, {Node.Id, Pin->Name}}, Value.Source});
                }
            }

            // Falso si no se encuentra; si hacía falta decirlo, ya se ha dicho.
            bool ResolveOutput(const FWantedValue& Value, FGraphPinRef& Out)
            {
                size_t Index = Value.Node;
                if (Value.Kind != FWantedValue::EKind::Node)
                {
                    const bool bLabel = Value.Kind == FWantedValue::EKind::Label;
                    const auto Found = std::ranges::find_if(Wanted.Nodes,
                                                            [&](const FWantedNode& Node)
                                                            {
                                                                return bLabel ? Node.Label == Value.Name
                                                                              : (Node.Kind == EGraphNodeKind::Event || Node.Kind == EGraphNodeKind::CustomEvent) &&
                                                                                    Node.Member == FName(FString(Value.Name));
                                                            });
                    if (Found == Wanted.Nodes.end())
                    {
                        if (!IsUnsure(bLabel ? "@" + Value.Name : Value.Name))
                        {
                            Errors.Add(Value.Source, bLabel ? MissingLabel(Value.Name)
                                                            : FormatText(FARO_TEXT("Grafo", "Texto.SinEvento", "En el texto no hay ningún evento llamado {}."), Value.Name));
                        }
                        return false;
                    }
                    Index = static_cast<size_t>(Found - Wanted.Nodes.begin());
                }
                const FGraphNode* const Node = Graph.FindNode(Ids[Index]);
                if (Node == nullptr)
                {
                    return false;
                }
                TArray<FName> Outputs;
                FString Names;
                for (const FGraphPin& Pin : Node->Outputs)
                {
                    if (!Pin.Type.IsExec())
                    {
                        Outputs.push_back(Pin.Name);
                        Names = Names.IsEmpty() ? Pin.Name.ToString() : FString::Printf("{}, {}", Names, Pin.Name);
                    }
                }
                if (Outputs.empty())
                {
                    Errors.Add(Value.Source, FormatText(FARO_TEXT("Grafo", "Texto.SinResultado", "{} no da ningún valor."), Graph.DescribeNode(Node->Id)));
                    return false;
                }
                if (Value.Pin.IsNone() ? Outputs.size() != 1 : std::ranges::find(Outputs, Value.Pin) == Outputs.end())
                {
                    Errors.Add(Value.Source, FormatText(FARO_TEXT("Grafo", "Texto.CualResultado", "Tras un punto, indica qué valor de {} quieres: {}."), Graph.DescribeNode(Node->Id), Names));
                    return false;
                }
                Out = {Node->Id, Value.Pin.IsNone() ? Outputs.front() : Value.Pin};
                return true;
            }

            [[nodiscard]] static FString MissingLabel(const std::string& Label)
            {
                return FormatText(FARO_TEXT("Grafo", "Texto.SinEtiqueta", "Ninguna línea lleva la etiqueta @{}."), Label);
            }

            void ApplyConnections()
            {
                for (const FWantedLink& Link : Wanted.Links)
                {
                    size_t To = Link.To;
                    if (!Link.Label.empty())
                    {
                        const auto Found = std::ranges::find(Wanted.Nodes, Link.Label, &FWantedNode::Label);
                        if (Found == Wanted.Nodes.end())
                        {
                            if (!IsUnsure("@" + Link.Label))
                            {
                                Errors.Add(Link.Source, MissingLabel(Link.Label));
                            }
                            continue;
                        }
                        To = static_cast<size_t>(Found - Wanted.Nodes.begin());
                        if (!Found->bStatement)
                        {
                            Errors.Add(Link.Source, FormatText(FARO_TEXT("Grafo", "Texto.IrAValor", "@{} es un valor, no una instrucción: no se puede ir a él."), Link.Label));
                            continue;
                        }
                    }
                    if (Ids[Link.From] != 0 && Ids[To] != 0)
                    {
                        Connections.push_back({{{Ids[Link.From], Link.Output}, {Ids[To], "Exec"}}, Link.Source});
                    }
                }
                const TArray<FGraphConnection> Existing = Graph.GetConnections();
                for (const FGraphConnection& Connection : Existing)
                {
                    if (std::ranges::find(Connections, Connection, &FWantedConnection::Connection) == Connections.end())
                    {
                        Graph.Disconnect(Connection.From, Connection.To);
                    }
                }
                for (const FWantedConnection& Item : Connections)
                {
                    // Las que ya estaban no se vuelven a comprobar: la clase del juego puede no estar compilada.
                    FString Error;
                    if (std::ranges::find(Graph.GetConnections(), Item.Connection) == Graph.GetConnections().end() &&
                        !Graph.Connect(Item.Connection.From, Item.Connection.To, &Error))
                    {
                        Errors.Add(Item.Source, Error);
                    }
                }
            }

            void ApplyComments()
            {
                TArray<const FGraphComment*> Matches(Wanted.Comments.size(), nullptr);
                std::set<int32> Used;
                for (const bool bSameText : {true, false})
                {
                    for (size_t Index = 0; Index < Matches.size(); ++Index)
                    {
                        for (const FGraphComment& Comment : Base.Comments)
                        {
                            if (Matches[Index] == nullptr && !Used.contains(Comment.Id) && (!bSameText || Comment.Text == Wanted.Comments[Index].Text))
                            {
                                Matches[Index] = &Comment;
                                Used.insert(Comment.Id);
                            }
                        }
                    }
                }
                Document.Comments.clear();
                for (size_t Index = 0; Index < Matches.size(); ++Index)
                {
                    FGraphComment Comment;
                    if (Matches[Index] != nullptr)
                    {
                        Comment = *Matches[Index];
                    }
                    else
                    {
                        Comment.Id = ++Document.LastCommentId;
                        Comment.Size = {260.0f, 120.0f};
                        Comment.Position = GetBottom();
                    }
                    Comment.Text = Wanted.Comments[Index].Text;
                    Document.Comments.push_back(std::move(Comment));
                }
            }

            // --- Sitio para los nodos nuevos ---

            // El tamaño exacto depende de la letra y solo lo sabe el lienzo: aquí basta uno aproximado.
            static constexpr float NodeWidth = 220.0f;
            static constexpr float Gap = 60.0f;
            [[nodiscard]] static float GetHeight(const FGraphNode& Node) { return 34.0f + 24.0f * static_cast<float>(std::max(Node.Inputs.size(), Node.Outputs.size())); }

            // Debajo de todo.
            [[nodiscard]] FVector2 GetBottom() const
            {
                FVector2 Result;
                bool bAny = false;
                const auto Include = [&](const FVector2& Position, float Height)
                {
                    Result.X = bAny ? std::min(Result.X, Position.X) : Position.X;
                    Result.Y = bAny ? std::max(Result.Y, Position.Y + Height + Gap) : Position.Y + Height + Gap;
                    bAny = true;
                };
                for (const FGraphNode& Node : Graph.GetNodes())
                {
                    if (const auto Found = Document.Positions.find(Node.Id); Found != Document.Positions.end())
                    {
                        Include(Found->second, GetHeight(Node));
                    }
                }
                for (const FGraphComment& Comment : Document.Comments)
                {
                    Include(Comment.Position, Comment.Size.Y);
                }
                return Result;
            }

            // El sitio pedido o, si está ocupado, el primero libre hacia abajo.
            void Place(const FGraphNode& Node, FVector2 Position)
            {
                bool bMoved = true;
                while (bMoved)
                {
                    bMoved = false;
                    for (const FGraphNode& Other : Graph.GetNodes())
                    {
                        const auto Found = Document.Positions.find(Other.Id);
                        if (Found != Document.Positions.end() && std::abs(Found->second.X - Position.X) < NodeWidth && Position.Y < Found->second.Y + GetHeight(Other) &&
                            Found->second.Y < Position.Y + GetHeight(Node))
                        {
                            Position.Y = std::ceil((Found->second.Y + GetHeight(Other)) / 10.0f) * 10.0f + 20.0f; // Siempre baja: termina.
                            bMoved = true;
                        }
                    }
                }
                Document.Positions[Node.Id] = Position;
            }

            void PlaceNewNodes()
            {
                TArray<const FGraphNode*> Pending;
                for (const int32 Id : Ids)
                {
                    const FGraphNode* const Node = Graph.FindNode(Id);
                    if (Node != nullptr && !Document.Positions.contains(Id))
                    {
                        Pending.push_back(Node);
                    }
                }
                // Cada uno junto a uno ya colocado: a la derecha del que lo ejecuta, o a la izquierda del que usa su valor.
                const auto TryPlace = [this](const FGraphNode* Node)
                {
                    const bool bPure = Node->IsPure();
                    for (const FGraphConnection& Connection : Graph.GetConnections())
                    {
                        const bool bNext = !bPure && Connection.To.Node == Node->Id && Connection.To.Pin == FName("Exec");
                        const bool bSource = bPure && Connection.From.Node == Node->Id;
                        const auto Anchor = Document.Positions.find(bNext ? Connection.From.Node : Connection.To.Node);
                        if ((bNext || bSource) && Anchor != Document.Positions.end())
                        {
                            Place(*Node, Anchor->second + FVector2(bNext ? NodeWidth + Gap : -NodeWidth - Gap, bNext ? 0.0f : 60.0f));
                            return true;
                        }
                    }
                    return false;
                };
                while (!Pending.empty())
                {
                    if (std::erase_if(Pending, TryPlace) == 0)
                    {
                        Place(*Pending.front(), GetBottom());
                        Pending.erase(Pending.begin());
                    }
                }
            }

            struct FWantedConnection
            {
                FGraphConnection Connection;
                FSource Source;
            };

            const FWanted& Wanted;
            const std::set<size_t>& Broken;
            const FGraphDocument& Base;
            FErrorList& Errors;
            FGraphDocument Document;
            FGraph& Graph;
            TArray<int32> Ids; // El nodo del grafo de cada nodo pedido; 0 si no se ha podido.
            TArray<FWantedConnection> Connections;
        };
    }

    FGraphTextResult ReadGraphText(std::string_view Text, const FGraphDocument& Base)
    {
        FErrorList Errors;
        FParser Parser(Text, Base.Graph, Errors);
        const FWanted Wanted = Parser.Parse();
        FGraphTextResult Result;
        Result.Document = FBuilder(Wanted, Parser.Broken, Base, Errors).Build(Result.Spans);
        Result.Errors = Errors.Take(Text);
        return Result;
    }
}
