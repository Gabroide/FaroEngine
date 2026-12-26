// GraphAsset.cpp — lectura y escritura de grafos (ver GraphAsset.h).
#include "Graph/GraphAsset.h"

#include <algorithm>
#include <cmath>

#include "Serialization/MemoryArchive.h"

namespace Faro::Scripting
{
    namespace
    {
        constexpr uint32 PayloadVersion = 1;

        void WriteName(FMemoryWriter& Writer, FName Name) { Writer.WriteString(Name.IsNone() ? FString().View() : Name.ToString().View()); }

        FName ReadName(FMemoryReader& Reader)
        {
            const FString Text = Reader.ReadString();
            return Text.IsEmpty() ? FName() : FName(Text);
        }

        void WriteVector(FMemoryWriter& Writer, const FVector2& Vector)
        {
            Writer.WriteValue(Vector.X);
            Writer.WriteValue(Vector.Y);
        }

        FVector2 ReadVector(FMemoryReader& Reader)
        {
            const float X = Reader.ReadValue<float>();
            const float Y = Reader.ReadValue<float>();
            return {X, Y};
        }

        void WriteType(FMemoryWriter& Writer, const FGraphType& Type)
        {
            Writer.WriteValue(static_cast<uint8>(Type.Kind));
            WriteName(Writer, Type.ClassName);
        }

        bool ReadType(FMemoryReader& Reader, FGraphType& Out)
        {
            const uint8 Kind = Reader.ReadValue<uint8>();
            Out.ClassName = ReadName(Reader);
            Out.Kind = static_cast<EGraphType>(Kind);
            return Kind <= static_cast<uint8>(EGraphType::Object);
        }

        // El tipo lo dice el pin o la variable: aquí solo van los datos.
        void WriteGraphValue(FMemoryWriter& Writer, const FGraphValue& Value, EGraphType Type)
        {
            const FValue& Data = Value.GetValue();
            switch (Type)
            {
            case EGraphType::Bool: Writer.WriteValue(static_cast<uint8>(Value.AsBool())); break;
            case EGraphType::Integer: Writer.WriteValue(Value.AsInteger()); break;
            case EGraphType::Number: Writer.WriteValue(Value.AsNumber()); break;
            case EGraphType::String:
            {
                const FString* const Text = std::get_if<FString>(&Data);
                Writer.WriteString(Text != nullptr ? Text->View() : std::string_view());
                break;
            }
            case EGraphType::Name:
            {
                const FName* const Name = std::get_if<FName>(&Data);
                WriteName(Writer, Name != nullptr ? *Name : FName());
                break;
            }
            case EGraphType::Text:
            {
                const FText* const Text = std::get_if<FText>(&Data);
                Writer.WriteString((Text != nullptr ? Text->ToString() : FString()).View());
                break;
            }
            case EGraphType::Vector:
            {
                const FVector3* const Stored = std::get_if<FVector3>(&Data);
                const FVector3 Vector = Stored != nullptr ? *Stored : FVector3::Zero;
                for (const float Component : {Vector.X, Vector.Y, Vector.Z})
                {
                    Writer.WriteValue(Component);
                }
                break;
            }
            case EGraphType::Rotator:
            {
                const FRotator* const Stored = std::get_if<FRotator>(&Data);
                const FRotator Rotator = Stored != nullptr ? *Stored : FRotator::Zero;
                for (const float Component : {Rotator.Pitch, Rotator.Yaw, Rotator.Roll})
                {
                    Writer.WriteValue(Component);
                }
                break;
            }
            case EGraphType::Color:
            {
                const FLinearColor* const Stored = std::get_if<FLinearColor>(&Data);
                const FLinearColor Color = Stored != nullptr ? *Stored : FLinearColor();
                for (const float Component : {Color.R, Color.G, Color.B, Color.A})
                {
                    Writer.WriteValue(Component);
                }
                break;
            }
            case EGraphType::Exec:
            case EGraphType::Object: break; // No tienen valor propio: solo se conectan.
            }
        }

        FGraphValue ReadGraphValue(FMemoryReader& Reader, EGraphType Type)
        {
            const auto Float = [&Reader] { return Reader.ReadValue<float>(); };
            switch (Type)
            {
            case EGraphType::Bool: return FGraphValue(FValue(Reader.ReadValue<uint8>() != 0));
            case EGraphType::Integer: return FGraphValue(FValue(Reader.ReadValue<int64>()));
            case EGraphType::Number: return FGraphValue(FValue(Reader.ReadValue<double>()));
            case EGraphType::String: return FGraphValue(FValue(Reader.ReadString()));
            case EGraphType::Name: return FGraphValue(FValue(ReadName(Reader)));
            case EGraphType::Text: return FGraphValue(FValue(FText::AsCultureInvariant(Reader.ReadString())));
            // Entre llaves los argumentos se evalúan en orden; entre paréntesis, no está garantizado.
            case EGraphType::Vector: return FGraphValue(FValue(FVector3{Float(), Float(), Float()}));
            case EGraphType::Rotator: return FGraphValue(FValue(FRotator{Float(), Float(), Float()}));
            case EGraphType::Color: return FGraphValue(FValue(FLinearColor{Float(), Float(), Float(), Float()}));
            case EGraphType::Exec:
            case EGraphType::Object: break;
            }
            return FGraphValue::MakeDefault(Type);
        }

        void WritePins(FMemoryWriter& Writer, const TArray<FGraphPin>& Pins)
        {
            Writer.WriteValue(static_cast<uint32>(Pins.size()));
            for (const FGraphPin& Pin : Pins)
            {
                WriteName(Writer, Pin.Name);
                WriteType(Writer, Pin.Type);
                Writer.WriteString(Pin.DisplayName.ToString().View());
                WriteGraphValue(Writer, Pin.Default, Pin.Type.Kind);
            }
        }

        bool ReadPins(FMemoryReader& Reader, TArray<FGraphPin>& Out)
        {
            const uint32 Count = Reader.ReadValue<uint32>();
            for (uint32 Index = 0; Index < Count && !Reader.HasError(); ++Index)
            {
                FGraphPin Pin;
                Pin.Name = ReadName(Reader);
                if (!ReadType(Reader, Pin.Type) || Pin.Name.IsNone() || std::ranges::find(Out, Pin.Name, &FGraphPin::Name) != Out.end())
                {
                    return false;
                }
                Pin.DisplayName = FText::AsCultureInvariant(Reader.ReadString());
                Pin.Default = ReadGraphValue(Reader, Pin.Type.Kind);
                Out.push_back(std::move(Pin));
            }
            return !Reader.HasError();
        }

        bool IsFinite(const FVector2& Vector) { return std::isfinite(Vector.X) && std::isfinite(Vector.Y); }
    }

    void FGraph::Write(FMemoryWriter& Writer) const
    {
        WriteName(Writer, ParentClassName);
        Writer.WriteValue(LastNodeId);
        Writer.WriteValue(static_cast<uint32>(Variables.size()));
        for (const FGraphVariable& Variable : Variables)
        {
            WriteName(Writer, Variable.Name);
            WriteType(Writer, Variable.Type);
            WriteGraphValue(Writer, Variable.Default, Variable.Type.Kind);
        }
        Writer.WriteValue(static_cast<uint32>(Nodes.size()));
        for (const FGraphNode& Node : Nodes)
        {
            Writer.WriteValue(Node.Id);
            Writer.WriteValue(static_cast<uint8>(Node.Kind));
            WriteName(Writer, Node.Member);
            WriteName(Writer, Node.ClassName);
            WritePins(Writer, Node.Inputs);
            WritePins(Writer, Node.Outputs);
        }
        Writer.WriteValue(static_cast<uint32>(Connections.size()));
        for (const FGraphConnection& Connection : Connections)
        {
            for (const FGraphPinRef& End : {Connection.From, Connection.To})
            {
                Writer.WriteValue(End.Node);
                WriteName(Writer, End.Pin);
            }
        }
    }

    bool FGraph::Read(FMemoryReader& Reader)
    {
        ParentClassName = ReadName(Reader);
        LastNodeId = Reader.ReadValue<int32>();
        const uint32 VariableCount = Reader.ReadValue<uint32>();
        for (uint32 Index = 0; Index < VariableCount && !Reader.HasError(); ++Index)
        {
            FGraphVariable Variable;
            Variable.Name = ReadName(Reader);
            if (!ReadType(Reader, Variable.Type) || Variable.Type.IsExec() || Variable.Name.IsNone() || FindVariable(Variable.Name) != nullptr)
            {
                return false;
            }
            Variable.Default = ReadGraphValue(Reader, Variable.Type.Kind);
            Variables.push_back(std::move(Variable));
        }
        const uint32 NodeCount = Reader.ReadValue<uint32>();
        for (uint32 Index = 0; Index < NodeCount && !Reader.HasError(); ++Index)
        {
            FGraphNode Node;
            Node.Id = Reader.ReadValue<int32>();
            const uint8 Kind = Reader.ReadValue<uint8>();
            Node.Kind = static_cast<EGraphNodeKind>(Kind);
            Node.Member = ReadName(Reader);
            Node.ClassName = ReadName(Reader);
            if (Kind > static_cast<uint8>(EGraphNodeKind::Delay) || Node.Id <= 0 || Node.Id > LastNodeId || FindNode(Node.Id) != nullptr ||
                !ReadPins(Reader, Node.Inputs) || !ReadPins(Reader, Node.Outputs) || !IsWellFormed(Node))
            {
                return false;
            }
            Nodes.push_back(std::move(Node));
        }
        const uint32 ConnectionCount = Reader.ReadValue<uint32>();
        for (uint32 Index = 0; Index < ConnectionCount && !Reader.HasError(); ++Index)
        {
            FGraphConnection Connection;
            for (FGraphPinRef* const End : {&Connection.From, &Connection.To})
            {
                End->Node = Reader.ReadValue<int32>();
                End->Pin = ReadName(Reader);
            }
            const FGraphNode* const From = FindNode(Connection.From.Node);
            const FGraphNode* const To = FindNode(Connection.To.Node);
            const FGraphPin* const Output = From != nullptr ? From->FindOutput(Connection.From.Pin) : nullptr;
            const FGraphPin* const Input = To != nullptr ? To->FindInput(Connection.To.Pin) : nullptr;
            // No se usa CanConnect: compara clases, y las del juego pueden no estar compiladas todavía.
            // Sí se impide un ciclo de datos, que haría recorrer el grafo sin fin.
            if (Output == nullptr || Input == nullptr || From == To || Output->Type.IsExec() != Input->Type.IsExec() ||
                (Output->Type.IsExec() ? FindConnectionFrom(Connection.From) : FindConnectionTo(Connection.To)) != nullptr ||
                (!Output->Type.IsExec() && To->IsPure() && DependsOn(From->Id, To->Id)))
            {
                return false;
            }
            Connections.push_back(std::move(Connection));
        }
        RefreshPinNames();
        return !Reader.HasError();
    }

    std::vector<uint8> WriteGraphPayload(const FGraphDocument& Document)
    {
        FMemoryWriter Writer;
        Writer.WriteValue(PayloadVersion);
        Document.Graph.Write(Writer);
        // Solo las de nodos que existen: quitar un nodo no obliga a nadie a limpiar aquí.
        for (const FGraphNode& Node : Document.Graph.GetNodes())
        {
            const auto Position = Document.Positions.find(Node.Id);
            WriteVector(Writer, Position != Document.Positions.end() ? Position->second : FVector2());
        }
        Writer.WriteValue(Document.LastCommentId);
        Writer.WriteValue(static_cast<uint32>(Document.Comments.size()));
        for (const FGraphComment& Comment : Document.Comments)
        {
            Writer.WriteValue(Comment.Id);
            Writer.WriteString(Comment.Text.View());
            WriteVector(Writer, Comment.Position);
            WriteVector(Writer, Comment.Size);
        }
        return Writer.TakeBuffer();
    }

    bool ReadGraphPayload(std::span<const uint8> Bytes, FGraphDocument& Out, FString& OutError)
    {
        FMemoryReader Reader(Bytes);
        FGraphDocument Result;
        const uint32 Version = Reader.ReadValue<uint32>();
        bool bValid = Version == PayloadVersion && Result.Graph.Read(Reader);
        if (bValid)
        {
            for (const FGraphNode& Node : Result.Graph.GetNodes())
            {
                const FVector2 Position = ReadVector(Reader);
                bValid = bValid && IsFinite(Position);
                Result.Positions[Node.Id] = Position;
            }
            Result.LastCommentId = Reader.ReadValue<int32>();
            const uint32 Count = Reader.ReadValue<uint32>();
            for (uint32 Index = 0; Index < Count && bValid && !Reader.HasError(); ++Index)
            {
                FGraphComment Comment;
                Comment.Id = Reader.ReadValue<int32>();
                Comment.Text = Reader.ReadString();
                Comment.Position = ReadVector(Reader);
                Comment.Size = ReadVector(Reader);
                bValid = Comment.Id > 0 && Comment.Id <= Result.LastCommentId && IsFinite(Comment.Position) && IsFinite(Comment.Size) &&
                         std::ranges::find(Result.Comments, Comment.Id, &FGraphComment::Id) == Result.Comments.end();
                Result.Comments.push_back(std::move(Comment));
            }
        }
        if (!bValid || Reader.HasError() || Reader.Remaining() != 0)
        {
            OutError = FARO_TEXT("Assets", "DatosAsset", "los datos del asset están incompletos o dañados.").ToString();
            return false;
        }
        Out = std::move(Result);
        return true;
    }
}
