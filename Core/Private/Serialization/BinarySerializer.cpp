// BinarySerializer.cpp — formato binario etiquetado (ver BinarySerializer.h).
#include "Serialization/BinarySerializer.h"

#include "Reflection/Enum.h"
#include "Reflection/Property.h"
#include "Serialization/MemoryArchive.h"
#include "Serialization/Serialization.h"

namespace Faro
{
    namespace
    {
        void WriteStructBody(FMemoryWriter& Writer, const UStruct& Type, const void* Instance);

        void WriteFloats(FMemoryWriter& Writer, std::initializer_list<float> Values)
        {
            for (const float Value : Values)
            {
                Writer.WriteValue(Value);
            }
        }

        // Escribe solo el valor (sin nombre ni tipo). Container es lo que espera GetValuePtr: el
        // objeto dueño, o la dirección del propio elemento si es la propiedad interior de una lista.
        void WritePayload(FMemoryWriter& Writer, const FProperty& Property, const void* Container)
        {
            const void* const Address = Property.GetValuePtr(Container);
            switch (Property.GetType())
            {
            case EPropertyType::Bool:
                Writer.WriteValue(static_cast<uint8>(*static_cast<const bool*>(Address) ? 1 : 0));
                break;
            case EPropertyType::Int32:
                Writer.WriteValue(*static_cast<const int32*>(Address));
                break;
            case EPropertyType::Int64:
                Writer.WriteValue(*static_cast<const int64*>(Address));
                break;
            case EPropertyType::Float:
                Writer.WriteValue(*static_cast<const float*>(Address));
                break;
            case EPropertyType::Double:
                Writer.WriteValue(*static_cast<const double*>(Address));
                break;
            case EPropertyType::String:
                Writer.WriteString(static_cast<const FString*>(Address)->View());
                break;
            case EPropertyType::Name:
                Writer.WriteString(static_cast<const FName*>(Address)->ToString().View());
                break;
            case EPropertyType::Text:
            {
                const FText& Text = *static_cast<const FText*>(Address);
                Writer.WriteString(Text.GetNamespace().View());
                Writer.WriteString(Text.GetKey().View());
                Writer.WriteString(Text.GetSource().View());
                break;
            }
            case EPropertyType::Vector3:
            {
                const FVector3& Vector = *static_cast<const FVector3*>(Address);
                WriteFloats(Writer, {Vector.X, Vector.Y, Vector.Z});
                break;
            }
            case EPropertyType::Rotator:
            {
                const FRotator& Rotator = *static_cast<const FRotator*>(Address);
                WriteFloats(Writer, {Rotator.Pitch, Rotator.Yaw, Rotator.Roll});
                break;
            }
            case EPropertyType::LinearColor:
            {
                const FLinearColor& Color = *static_cast<const FLinearColor*>(Address);
                WriteFloats(Writer, {Color.R, Color.G, Color.B, Color.A});
                break;
            }
            case EPropertyType::Enum:
            {
                // GetValue ya sabe el tamaño y el signo reales de la enumeración.
                int64 Value = 0;
                static_cast<void>(Reflection::TryGetInteger(Property.GetValue(Container), Value));
                Writer.WriteString(Property.GetEnumType()->GetNameByValue(Value).ToString().View());
                break;
            }
            case EPropertyType::Struct:
                WriteStructBody(Writer, *Property.GetStructType(), Address);
                break;
            case EPropertyType::Array:
            {
                const FProperty& Inner = *Property.GetInner();
                const int32 Num = Property.GetArrayNum(Address);
                Writer.WriteValue(static_cast<uint8>(Inner.GetType()));
                Writer.WriteValue(static_cast<uint32>(Num));
                for (int32 Index = 0; Index < Num; ++Index)
                {
                    WritePayload(Writer, Inner, Property.GetArrayElementPtr(Address, Index));
                }
                break;
            }
            }
        }

        void WriteStructBody(FMemoryWriter& Writer, const UStruct& Type, const void* Instance)
        {
            const std::vector<const FProperty*> Properties = Type.GetProperties();
            Writer.WriteValue(static_cast<uint32>(Properties.size()));
            for (const FProperty* Property : Properties)
            {
                const void* const Container = Serialization::GetPropertyContainer(Type, Instance, *Property);
                Writer.WriteString(Property->GetName().ToString().View());
                Writer.WriteValue(static_cast<uint8>(Property->GetType()));
                // El tamaño se conoce al terminar: se reserva y se rellena después.
                const size_t SizeOffset = Writer.ReserveUInt32();
                const size_t Start = Writer.Tell();
                WritePayload(Writer, *Property, Container);
                Writer.PatchUInt32(SizeOffset, static_cast<uint32>(Writer.Tell() - Start));
            }
        }

        class FBinaryStructReader
        {
        public:
            FBinaryStructReader(FMemoryReader& InReader, FString* InOutError) : Reader(InReader), OutError(InOutError) {}

            bool ReadStructBody(const UStruct& Type, void* Instance, const FString& Path)
            {
                const uint32 NumFields = Reader.ReadValue<uint32>();
                for (uint32 FieldIndex = 0; FieldIndex < NumFields && !Reader.HasError(); ++FieldIndex)
                {
                    const FString Name = Reader.ReadString();
                    const auto Tag = static_cast<EPropertyType>(Reader.ReadValue<uint8>());
                    const uint32 Size = Reader.ReadValue<uint32>();
                    if (Reader.HasError())
                    {
                        break;
                    }
                    const FString ChildPath = Path.IsEmpty() ? Name : FString::Printf("{}.{}", Path, Name);
                    const FProperty* const Property = Type.FindProperty(FName(Name));
                    if (Property == nullptr)
                    {
                        FARO_LOG(LogSerialization, Warning, "Se ignora el campo {}: {} no tiene ninguna propiedad con ese nombre.",
                                 ChildPath, Type.GetName());
                        Reader.Skip(Size);
                        continue;
                    }
                    if (Tag != Property->GetType())
                    {
                        return FailType(*Property, ChildPath);
                    }
                    const size_t Start = Reader.Tell();
                    void* const Container = Serialization::GetPropertyContainer(Type, Instance, *Property);
                    if (!ReadPayload(*Property, Container, ChildPath))
                    {
                        return false;
                    }
                    if (Reader.Tell() - Start != Size)
                    {
                        return Fail(FString::Printf("El archivo está dañado: el tamaño del campo {} no coincide.", ChildPath));
                    }
                }
                return !Reader.HasError() || Fail(FString("El archivo está dañado o incompleto: se acabó antes de tiempo."));
            }

        private:
            bool Fail(FString Message)
            {
                if (OutError != nullptr)
                {
                    *OutError = std::move(Message);
                }
                return false;
            }

            bool FailType(const FProperty& Property, const FString& Path)
            {
                return Fail(FString::Printf("La propiedad {} esperaba un valor de tipo {}.", Path,
                                            GetPropertyTypeDisplayName(Property.GetType()).ToString()));
            }

            bool Store(const FProperty& Property, void* Container, const FValue& Value, const FString& Path)
            {
                if (Reader.HasError())
                {
                    return Fail(FString("El archivo está dañado o incompleto: se acabó antes de tiempo."));
                }
                return Succeeded(Property.LoadValue(Container, Value)) || FailType(Property, Path);
            }

            bool ReadPayload(const FProperty& Property, void* Container, const FString& Path)
            {
                switch (Property.GetType())
                {
                case EPropertyType::Bool:
                    return Store(Property, Container, FValue(Reader.ReadValue<uint8>() != 0), Path);
                case EPropertyType::Int32:
                    return Store(Property, Container, FValue(Reader.ReadValue<int32>()), Path);
                case EPropertyType::Int64:
                    return Store(Property, Container, FValue(Reader.ReadValue<int64>()), Path);
                case EPropertyType::Float:
                    return Store(Property, Container, FValue(Reader.ReadValue<float>()), Path);
                case EPropertyType::Double:
                    return Store(Property, Container, FValue(Reader.ReadValue<double>()), Path);
                case EPropertyType::String:
                    return Store(Property, Container, FValue(Reader.ReadString()), Path);
                case EPropertyType::Name:
                    return Store(Property, Container, FValue(FName(Reader.ReadString())), Path);
                case EPropertyType::Text:
                {
                    FString Namespace = Reader.ReadString();
                    FString Key = Reader.ReadString();
                    FString Source = Reader.ReadString();
                    const FText Text = Key.IsEmpty() ? FText::AsCultureInvariant(std::move(Source))
                                                     : FText::FromKey(std::move(Namespace), std::move(Key), std::move(Source));
                    return Store(Property, Container, FValue(Text), Path);
                }
                case EPropertyType::Vector3:
                {
                    FVector3 Vector;
                    Vector.X = Reader.ReadValue<float>();
                    Vector.Y = Reader.ReadValue<float>();
                    Vector.Z = Reader.ReadValue<float>();
                    return Store(Property, Container, FValue(Vector), Path);
                }
                case EPropertyType::Rotator:
                {
                    FRotator Rotator;
                    Rotator.Pitch = Reader.ReadValue<float>();
                    Rotator.Yaw = Reader.ReadValue<float>();
                    Rotator.Roll = Reader.ReadValue<float>();
                    return Store(Property, Container, FValue(Rotator), Path);
                }
                case EPropertyType::LinearColor:
                {
                    FLinearColor Color;
                    Color.R = Reader.ReadValue<float>();
                    Color.G = Reader.ReadValue<float>();
                    Color.B = Reader.ReadValue<float>();
                    Color.A = Reader.ReadValue<float>();
                    return Store(Property, Container, FValue(Color), Path);
                }
                case EPropertyType::Enum:
                {
                    const FString EntryName = Reader.ReadString();
                    const UEnum& Enum = *Property.GetEnumType();
                    const int32 EntryIndex = Enum.FindIndexByName(FName(EntryName));
                    if (EntryIndex < 0)
                    {
                        return Fail(FString::Printf("La propiedad {} no tiene la opción «{}».", Path, EntryName));
                    }
                    return Store(Property, Container, FValue(Enum.GetEntries()[static_cast<size_t>(EntryIndex)].Value), Path);
                }
                case EPropertyType::Struct:
                    return ReadStructBody(*Property.GetStructType(), Property.GetValuePtr(Container), Path);
                case EPropertyType::Array:
                {
                    const FProperty& Inner = *Property.GetInner();
                    const auto InnerTag = static_cast<EPropertyType>(Reader.ReadValue<uint8>());
                    const uint32 Num = Reader.ReadValue<uint32>();
                    if (Reader.HasError())
                    {
                        return Fail(FString("El archivo está dañado o incompleto: se acabó antes de tiempo."));
                    }
                    if (InnerTag != Inner.GetType())
                    {
                        return FailType(Property, Path);
                    }
                    // Cada elemento ocupa al menos un byte: un número mayor que lo que queda es
                    // un archivo dañado, y así no se reserva memoria absurda.
                    if (Num > Reader.Remaining())
                    {
                        return Fail(FString::Printf("El archivo está dañado: la lista {} dice tener {} elementos.", Path, Num));
                    }
                    void* const Address = Property.GetValuePtr(Container);
                    Property.ResizeArray(Address, static_cast<int32>(Num));
                    for (uint32 Index = 0; Index < Num; ++Index)
                    {
                        if (!ReadPayload(Inner, Property.GetArrayElementPtr(Address, static_cast<int32>(Index)),
                                         FString::Printf("{}[{}]", Path, Index)))
                        {
                            return false;
                        }
                    }
                    return true;
                }
                }
                return FailType(Property, Path);
            }

            FMemoryReader& Reader;
            FString* OutError = nullptr;
        };
    }

    std::vector<uint8> FBinarySerializer::Save(const UStruct& Type, const void* Instance, uint32 ContentVersion)
    {
        FMemoryWriter Writer;
        Writer.WriteValue(Magic);
        Writer.WriteValue(FormatVersion);
        Writer.WriteValue(ContentVersion);
        Writer.WriteString(Type.GetName().ToString().View());
        WriteStructBody(Writer, Type, Instance);
        return Writer.TakeBuffer();
    }

    bool FBinarySerializer::Load(std::span<const uint8> Data, const UStruct& Type, void* Instance, uint32* OutContentVersion,
                                 FString* OutError)
    {
        auto Fail = [OutError](FString Message)
        {
            if (OutError != nullptr)
            {
                *OutError = std::move(Message);
            }
            return false;
        };

        FMemoryReader Reader(Data);
        const uint32 FileMagic = Reader.ReadValue<uint32>();
        const uint32 FileVersion = Reader.ReadValue<uint32>();
        const uint32 ContentVersion = Reader.ReadValue<uint32>();
        const FString TypeName = Reader.ReadString();
        if (Reader.HasError() || FileMagic != Magic)
        {
            return Fail(FString("El archivo no es un asset binario de Faro."));
        }
        if (FileVersion > FormatVersion)
        {
            return Fail(FString::Printf("El archivo usa la versión {} del formato binario y este motor solo entiende hasta la {}.",
                                        FileVersion, FormatVersion));
        }
        if (FName(TypeName) != Type.GetName())
        {
            return Fail(FString::Printf("El archivo contiene un {} pero se esperaba un {}.", TypeName, Type.GetName()));
        }
        if (OutContentVersion != nullptr)
        {
            *OutContentVersion = ContentVersion;
        }
        FBinaryStructReader StructReader(Reader, OutError);
        return StructReader.ReadStructBody(Type, Instance, FString());
    }
}
