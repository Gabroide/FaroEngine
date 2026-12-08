// JsonSerializer.cpp — recorrido de la reflexión hacia y desde FJsonValue (ver JsonSerializer.h).
#include "Serialization/JsonSerializer.h"

#include <charconv>
#include <cmath>
#include <string>

#include "Log.h"
#include "Reflection/Enum.h"
#include "Reflection/Property.h"
#include "Serialization/Serialization.h"

FARO_DEFINE_LOG_CATEGORY(LogSerialization, Log);

namespace Faro
{
    namespace
    {
        // Mayor entero que un double representa sin perder unidades (2^53).
        constexpr double MaxExactInteger = 9007199254740992.0;

        FJsonValue MakeFloatList(std::initializer_list<float> Values)
        {
            FJsonValue List = FJsonValue::MakeArray();
            for (const float Value : Values)
            {
                List.Add(FJsonValue::MakeNumber(static_cast<double>(Value)));
            }
            return List;
        }

        FJsonValue PropertyToJson(const FProperty& Property, const void* Container);

        FJsonValue StructBodyToJson(const UStruct& Type, const void* Instance)
        {
            FJsonValue Object = FJsonValue::MakeObject();
            for (const FProperty* Property : Type.GetProperties())
            {
                const void* const Container = Serialization::GetPropertyContainer(Type, Instance, *Property);
                Object.Add(Property->GetName().ToString(), PropertyToJson(*Property, Container));
            }
            return Object;
        }

        FJsonValue PropertyToJson(const FProperty& Property, const void* Container)
        {
            const void* const Address = Property.GetValuePtr(Container);
            switch (Property.GetType())
            {
            case EPropertyType::Bool:
                return FJsonValue::MakeBool(*static_cast<const bool*>(Address));
            case EPropertyType::Int32:
                return FJsonValue::MakeNumber(*static_cast<const int32*>(Address));
            case EPropertyType::Int64:
            {
                const int64 Value = *static_cast<const int64*>(Address);
                if (std::abs(static_cast<double>(Value)) <= MaxExactInteger)
                {
                    return FJsonValue::MakeNumber(static_cast<double>(Value));
                }
                return FJsonValue::MakeString(FString(std::to_string(Value)));
            }
            case EPropertyType::Float:
                return FJsonValue::MakeNumber(*static_cast<const float*>(Address));
            case EPropertyType::Double:
                return FJsonValue::MakeNumber(*static_cast<const double*>(Address));
            case EPropertyType::String:
                return FJsonValue::MakeString(*static_cast<const FString*>(Address));
            case EPropertyType::Name:
                return FJsonValue::MakeString(static_cast<const FName*>(Address)->ToString());
            case EPropertyType::Text:
            {
                const FText& Text = *static_cast<const FText*>(Address);
                if (Text.IsCultureInvariant())
                {
                    return FJsonValue::MakeString(Text.GetSource());
                }
                FJsonValue Object = FJsonValue::MakeObject();
                Object.Add("Namespace", FJsonValue::MakeString(Text.GetNamespace()));
                Object.Add("Key", FJsonValue::MakeString(Text.GetKey()));
                Object.Add("Source", FJsonValue::MakeString(Text.GetSource()));
                return Object;
            }
            case EPropertyType::Vector3:
            {
                const FVector3& Vector = *static_cast<const FVector3*>(Address);
                return MakeFloatList({Vector.X, Vector.Y, Vector.Z});
            }
            case EPropertyType::Rotator:
            {
                const FRotator& Rotator = *static_cast<const FRotator*>(Address);
                return MakeFloatList({Rotator.Pitch, Rotator.Yaw, Rotator.Roll});
            }
            case EPropertyType::LinearColor:
            {
                const FLinearColor& Color = *static_cast<const FLinearColor*>(Address);
                return MakeFloatList({Color.R, Color.G, Color.B, Color.A});
            }
            case EPropertyType::Enum:
            {
                int64 Value = 0;
                static_cast<void>(Reflection::TryGetInteger(Property.GetValue(Container), Value));
                const FName EntryName = Property.GetEnumType()->GetNameByValue(Value);
                // Un valor sin nombre (no debería pasar) se guarda como número para no perderlo.
                return EntryName.IsNone() ? FJsonValue::MakeNumber(static_cast<double>(Value))
                                          : FJsonValue::MakeString(EntryName.ToString());
            }
            case EPropertyType::Struct:
                return StructBodyToJson(*Property.GetStructType(), Address);
            case EPropertyType::Array:
            {
                FJsonValue List = FJsonValue::MakeArray();
                const FProperty& Inner = *Property.GetInner();
                const int32 Num = Property.GetArrayNum(Address);
                for (int32 Index = 0; Index < Num; ++Index)
                {
                    List.Add(PropertyToJson(Inner, Property.GetArrayElementPtr(Address, Index)));
                }
                return List;
            }
            }
            return FJsonValue::MakeNull();
        }

        class FJsonStructReader
        {
        public:
            explicit FJsonStructReader(FString* InOutError) : OutError(InOutError) {}

            bool ReadStruct(const FJsonValue& Json, const UStruct& Type, void* Instance, const FString& Path)
            {
                if (!Json.IsObject())
                {
                    return Fail(Path.IsEmpty() ? FString("El documento debe ser un objeto JSON.")
                                               : FString::Printf("La propiedad {} esperaba un objeto JSON.", Path));
                }
                for (int32 Index = 0; Index < Json.Num(); ++Index)
                {
                    const FString& Key = Json.GetKey(Index);
                    if (Key.StartsWith("$"))
                    {
                        continue; // Campos del formato, como $Type.
                    }
                    const FProperty* const Property = Type.FindProperty(FName(Key));
                    const FString ChildPath = Path.IsEmpty() ? Key : FString::Printf("{}.{}", Path, Key);
                    if (Property == nullptr)
                    {
                        FARO_LOG(LogSerialization, Warning, "Se ignora el campo {}: {} no tiene ninguna propiedad con ese nombre.",
                                 ChildPath, Type.GetName());
                        continue;
                    }
                    void* const Container = Serialization::GetPropertyContainer(Type, Instance, *Property);
                    if (!ReadProperty(Json.GetChild(Index), *Property, Container, ChildPath))
                    {
                        return false;
                    }
                }
                return true;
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
                return Succeeded(Property.LoadValue(Container, Value)) || FailType(Property, Path);
            }

            template <typename TVector, size_t Count>
            bool ReadFloatList(const FJsonValue& Json, const FProperty& Property, void* Container, const FString& Path,
                               float TVector::*const (&Members)[Count])
            {
                if (!Json.IsArray() || Json.Num() != static_cast<int32>(Count))
                {
                    return FailType(Property, Path);
                }
                TVector Result{};
                for (size_t Index = 0; Index < Count; ++Index)
                {
                    const FJsonValue& Child = Json.GetChild(static_cast<int32>(Index));
                    if (Child.GetType() != EJsonType::Number)
                    {
                        return FailType(Property, Path);
                    }
                    Result.*Members[Index] = static_cast<float>(Child.AsNumber());
                }
                return Store(Property, Container, FValue(Result), Path);
            }

            bool ReadProperty(const FJsonValue& Json, const FProperty& Property, void* Container, const FString& Path)
            {
                switch (Property.GetType())
                {
                case EPropertyType::Bool:
                    if (Json.GetType() != EJsonType::Bool)
                    {
                        return FailType(Property, Path);
                    }
                    return Store(Property, Container, FValue(Json.AsBool()), Path);
                case EPropertyType::Int64:
                    if (Json.IsString())
                    {
                        // Enteros grandes guardados como cadena (ver StructToJson).
                        const std::string_view Digits = Json.AsString().View();
                        int64 Value = 0;
                        const auto Result = std::from_chars(Digits.data(), Digits.data() + Digits.size(), Value);
                        if (Result.ec != std::errc() || Result.ptr != Digits.data() + Digits.size())
                        {
                            return FailType(Property, Path);
                        }
                        return Store(Property, Container, FValue(Value), Path);
                    }
                    [[fallthrough]];
                case EPropertyType::Int32:
                case EPropertyType::Float:
                case EPropertyType::Double:
                    if (Json.GetType() != EJsonType::Number)
                    {
                        return FailType(Property, Path);
                    }
                    return Store(Property, Container, FValue(Json.AsNumber()), Path);
                case EPropertyType::String:
                    if (!Json.IsString())
                    {
                        return FailType(Property, Path);
                    }
                    return Store(Property, Container, FValue(Json.AsString()), Path);
                case EPropertyType::Name:
                    if (!Json.IsString())
                    {
                        return FailType(Property, Path);
                    }
                    return Store(Property, Container, FValue(FName(Json.AsString())), Path);
                case EPropertyType::Text:
                {
                    if (Json.IsString())
                    {
                        return Store(Property, Container, FValue(FText::AsCultureInvariant(Json.AsString())), Path);
                    }
                    const FJsonValue* const Namespace = Json.Find("Namespace");
                    const FJsonValue* const Key = Json.Find("Key");
                    const FJsonValue* const Source = Json.Find("Source");
                    if (Namespace == nullptr || Key == nullptr || Source == nullptr || !Namespace->IsString() ||
                        !Key->IsString() || !Source->IsString())
                    {
                        return FailType(Property, Path);
                    }
                    return Store(Property, Container,
                                 FValue(FText::FromKey(Namespace->AsString(), Key->AsString(), Source->AsString())), Path);
                }
                case EPropertyType::Vector3:
                {
                    static constexpr float FVector3::*Members[] = {&FVector3::X, &FVector3::Y, &FVector3::Z};
                    return ReadFloatList(Json, Property, Container, Path, Members);
                }
                case EPropertyType::Rotator:
                {
                    static constexpr float FRotator::*Members[] = {&FRotator::Pitch, &FRotator::Yaw, &FRotator::Roll};
                    return ReadFloatList(Json, Property, Container, Path, Members);
                }
                case EPropertyType::LinearColor:
                {
                    static constexpr float FLinearColor::*Members[] = {&FLinearColor::R, &FLinearColor::G, &FLinearColor::B,
                                                                       &FLinearColor::A};
                    return ReadFloatList(Json, Property, Container, Path, Members);
                }
                case EPropertyType::Enum:
                {
                    if (Json.GetType() == EJsonType::Number)
                    {
                        return Store(Property, Container, FValue(Json.AsNumber()), Path);
                    }
                    if (!Json.IsString())
                    {
                        return FailType(Property, Path);
                    }
                    const UEnum& Enum = *Property.GetEnumType();
                    const int32 EntryIndex = Enum.FindIndexByName(FName(Json.AsString()));
                    if (EntryIndex < 0)
                    {
                        return Fail(FString::Printf("La propiedad {} no tiene la opción «{}».", Path, Json.AsString()));
                    }
                    return Store(Property, Container, FValue(Enum.GetEntries()[static_cast<size_t>(EntryIndex)].Value), Path);
                }
                case EPropertyType::Struct:
                    return ReadStruct(Json, *Property.GetStructType(), Property.GetValuePtr(Container), Path);
                case EPropertyType::Array:
                {
                    if (!Json.IsArray())
                    {
                        return FailType(Property, Path);
                    }
                    void* const Address = Property.GetValuePtr(Container);
                    const FProperty& Inner = *Property.GetInner();
                    Property.ResizeArray(Address, Json.Num());
                    for (int32 Index = 0; Index < Json.Num(); ++Index)
                    {
                        if (!ReadProperty(Json.GetChild(Index), Inner, Property.GetArrayElementPtr(Address, Index),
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

            FString* OutError = nullptr;
        };
    }

    FJsonValue FJsonSerializer::StructToJson(const UStruct& Type, const void* Instance, bool bWriteTypeName)
    {
        FJsonValue Body = StructBodyToJson(Type, Instance);
        if (!bWriteTypeName)
        {
            return Body;
        }
        // $Type va primero: es lo primero que se lee al abrir el archivo.
        FJsonValue Root = FJsonValue::MakeObject();
        Root.Add("$Type", FJsonValue::MakeString(Type.GetName().ToString()));
        for (int32 Index = 0; Index < Body.Num(); ++Index)
        {
            Root.Add(Body.GetKey(Index), Body.GetChild(Index));
        }
        return Root;
    }

    bool FJsonSerializer::JsonToStruct(const FJsonValue& Json, const UStruct& Type, void* Instance, FString* OutError)
    {
        const FJsonValue* const TypeName = Json.Find("$Type");
        if (TypeName != nullptr && TypeName->IsString() && FName(TypeName->AsString()) != Type.GetName())
        {
            if (OutError != nullptr)
            {
                *OutError = FString::Printf("El archivo contiene un {} pero se esperaba un {}.", TypeName->AsString(),
                                            Type.GetName());
            }
            return false;
        }
        FJsonStructReader Reader(OutError);
        return Reader.ReadStruct(Json, Type, Instance, FString());
    }
}
