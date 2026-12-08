// Property.cpp — lectura y escritura genérica de propiedades (ver Property.h).
#include "Reflection/Property.h"

#include <algorithm>
#include <cstring>

#include "Reflection/Enum.h"
#include "Reflection/Struct.h"

namespace Faro
{
    FText GetResultDescription(EReflectionResult Result)
    {
        switch (Result)
        {
        case EReflectionResult::Ok:
            return FARO_TEXT("Reflexion", "ResultadoOk", "Hecho.");
        case EReflectionResult::Clamped:
            return FARO_TEXT("Reflexion", "ResultadoAjustado",
                             "El valor estaba fuera del rango permitido y se ha ajustado al límite.");
        case EReflectionResult::NotFound:
            return FARO_TEXT("Reflexion", "ResultadoNoEncontrado", "No existe ninguna propiedad ni función con ese nombre.");
        case EReflectionResult::TypeMismatch:
            return FARO_TEXT("Reflexion", "ResultadoTipo", "El valor no es del tipo que se esperaba.");
        case EReflectionResult::WrongArgumentCount:
            return FARO_TEXT("Reflexion", "ResultadoArgumentos", "El número de argumentos no es el que espera la función.");
        case EReflectionResult::ReadOnly:
            return FARO_TEXT("Reflexion", "ResultadoSoloLectura", "La propiedad es de solo lectura.");
        }
        return {};
    }

    FString MakeDisplayNameFromIdentifier(std::string_view Identifier, bool bIsBool)
    {
        // Prefijo b de los booleanos (bIsVisible): solo si le sigue una mayúscula.
        if (bIsBool && Identifier.size() > 1 && Identifier[0] == 'b' && Identifier[1] >= 'A' && Identifier[1] <= 'Z')
        {
            Identifier.remove_prefix(1);
        }
        std::string Result;
        Result.reserve(Identifier.size() + 4);
        for (size_t Index = 0; Index < Identifier.size(); ++Index)
        {
            const char Character = Identifier[Index];
            if (Character == '_')
            {
                Result.push_back(' ');
                continue;
            }
            const bool bUpper = Character >= 'A' && Character <= 'Z';
            const bool bDigit = Character >= '0' && Character <= '9';
            if (Index > 0 && !Result.empty() && Result.back() != ' ')
            {
                const char Previous = Identifier[Index - 1];
                const bool bPreviousLower = Previous >= 'a' && Previous <= 'z';
                const bool bPreviousUpper = Previous >= 'A' && Previous <= 'Z';
                const bool bPreviousDigit = Previous >= '0' && Previous <= '9';
                const bool bNextLower = Index + 1 < Identifier.size() && Identifier[Index + 1] >= 'a' && Identifier[Index + 1] <= 'z';
                // "MaxHealth" → "Max Health"; "HTTPServer" → "HTTP Server"; "Slot2" → "Slot 2".
                if ((bUpper && (bPreviousLower || bPreviousDigit)) || (bUpper && bPreviousUpper && bNextLower) ||
                    (bDigit && !bPreviousDigit))
                {
                    Result.push_back(' ');
                }
            }
            Result.push_back(Character);
        }
        return FString(std::move(Result));
    }

    FProperty::FProperty(FName InName, FName InCategory, EPropertyType InType, FAccessFunction InAccess, FPropertyMeta InMeta,
                         const UStruct* InStructType, const UEnum* InEnumType, uint8 InEnumSize, bool bInEnumSigned,
                         FArrayOps InArrayOps, std::shared_ptr<const FProperty> InInner)
        : Name(InName)
        , Category(InCategory)
        , Type(InType)
        , Access(InAccess)
        , Meta(std::move(InMeta))
        , StructType(InStructType)
        , EnumType(InEnumType)
        , EnumSize(InEnumSize)
        , bEnumSigned(bInEnumSigned)
        , ArrayOps(InArrayOps)
        , Inner(std::move(InInner))
    {
    }

    FText FProperty::GetDisplayName() const
    {
        if (!Meta.DisplayNameText.IsEmpty())
        {
            return Meta.DisplayNameText;
        }
        // Traducible sin tocar el código: espacio de nombres = clase, clave = propiedad.
        const FString Namespace = Owner != nullptr ? Owner->GetName().ToString() : FString();
        return FText::FromKey(Namespace, Name.ToString(),
                              MakeDisplayNameFromIdentifier(Name.ToString().View(), Type == EPropertyType::Bool));
    }

    FText FProperty::GetCategoryDisplayName() const
    {
        // La categoría es a la vez clave y texto fuente: "Salud" se traduce en Categorias/Salud.
        return FText::FromKey("Categorias", Category.ToString(), Category.ToString());
    }

    namespace
    {
        // Las enumeraciones pueden ocupar 1, 2, 4 u 8 bytes con o sin signo: se leen y escriben
        // como int64 copiando solo los bytes que ocupan (x64 es little-endian).
        int64 ReadEnumValue(const void* Address, uint8 Size, bool bSigned)
        {
            switch (Size)
            {
            case 1:
                return bSigned ? static_cast<int64>(*static_cast<const int8*>(Address))
                               : static_cast<int64>(*static_cast<const uint8*>(Address));
            case 2:
                return bSigned ? static_cast<int64>(*static_cast<const int16*>(Address))
                               : static_cast<int64>(*static_cast<const uint16*>(Address));
            case 4:
                return bSigned ? static_cast<int64>(*static_cast<const int32*>(Address))
                               : static_cast<int64>(*static_cast<const uint32*>(Address));
            default:
                return *static_cast<const int64*>(Address);
            }
        }

        void WriteEnumValue(void* Address, uint8 Size, int64 Value)
        {
            std::memcpy(Address, &Value, Size);
        }

        template <typename T>
        EReflectionResult WriteNumber(void* Address, const FValue& Value, const FPropertyMeta& Meta)
        {
            T Converted{};
            if (!Reflection::TryGetFromValue(Value, Converted))
            {
                return EReflectionResult::TypeMismatch;
            }
            // El rango se aplica aquí y no solo en el editor: así lo respetan también el
            // scripting y cualquier otra herramienta que escriba por reflexión.
            const double Original = static_cast<double>(Converted);
            double Clamped = Original;
            if (Meta.MinValue.has_value())
            {
                Clamped = std::max(Clamped, *Meta.MinValue);
            }
            if (Meta.MaxValue.has_value())
            {
                Clamped = std::min(Clamped, *Meta.MaxValue);
            }
            if (Clamped != Original)
            {
                *static_cast<T*>(Address) = static_cast<T>(Clamped);
                return EReflectionResult::Clamped;
            }
            *static_cast<T*>(Address) = Converted;
            return EReflectionResult::Ok;
        }

        template <typename T>
        EReflectionResult WriteExact(void* Address, const FValue& Value)
        {
            T Converted{};
            if (!Reflection::TryGetFromValue(Value, Converted))
            {
                return EReflectionResult::TypeMismatch;
            }
            *static_cast<T*>(Address) = std::move(Converted);
            return EReflectionResult::Ok;
        }
    }

    FValue FProperty::GetValue(const void* Container) const
    {
        const void* const Address = GetValuePtr(Container);
        switch (Type)
        {
        case EPropertyType::Bool:
            return FValue(*static_cast<const bool*>(Address));
        case EPropertyType::Int32:
            return FValue(*static_cast<const int32*>(Address));
        case EPropertyType::Int64:
            return FValue(*static_cast<const int64*>(Address));
        case EPropertyType::Float:
            return FValue(*static_cast<const float*>(Address));
        case EPropertyType::Double:
            return FValue(*static_cast<const double*>(Address));
        case EPropertyType::String:
            return FValue(*static_cast<const FString*>(Address));
        case EPropertyType::Name:
            return FValue(*static_cast<const FName*>(Address));
        case EPropertyType::Text:
            return FValue(*static_cast<const FText*>(Address));
        case EPropertyType::Vector3:
            return FValue(*static_cast<const FVector3*>(Address));
        case EPropertyType::Rotator:
            return FValue(*static_cast<const FRotator*>(Address));
        case EPropertyType::LinearColor:
            return FValue(*static_cast<const FLinearColor*>(Address));
        case EPropertyType::Enum:
            return FValue(ReadEnumValue(Address, EnumSize, bEnumSigned));
        case EPropertyType::Struct:
        case EPropertyType::Array:
            return FValue();
        }
        return FValue();
    }

    EReflectionResult FProperty::SetValue(void* Container, const FValue& Value) const
    {
        if (Meta.bReadOnly)
        {
            return EReflectionResult::ReadOnly;
        }
        return WriteValue(Container, Value);
    }

    EReflectionResult FProperty::LoadValue(void* Container, const FValue& Value) const
    {
        return WriteValue(Container, Value);
    }

    EReflectionResult FProperty::WriteValue(void* Container, const FValue& Value) const
    {
        void* const Address = GetValuePtr(Container);
        switch (Type)
        {
        case EPropertyType::Bool:
            return WriteExact<bool>(Address, Value);
        case EPropertyType::Int32:
            return WriteNumber<int32>(Address, Value, Meta);
        case EPropertyType::Int64:
            return WriteNumber<int64>(Address, Value, Meta);
        case EPropertyType::Float:
            return WriteNumber<float>(Address, Value, Meta);
        case EPropertyType::Double:
            return WriteNumber<double>(Address, Value, Meta);
        case EPropertyType::String:
            return WriteExact<FString>(Address, Value);
        case EPropertyType::Name:
            return WriteExact<FName>(Address, Value);
        case EPropertyType::Text:
            return WriteExact<FText>(Address, Value);
        case EPropertyType::Vector3:
            return WriteExact<FVector3>(Address, Value);
        case EPropertyType::Rotator:
            return WriteExact<FRotator>(Address, Value);
        case EPropertyType::LinearColor:
            return WriteExact<FLinearColor>(Address, Value);
        case EPropertyType::Enum:
        {
            int64 Integer = 0;
            // Solo valores que existen en la enumeración: un 7 en una lista de 3 opciones dejaría
            // al editor (y al lector de pantalla) sin nada que mostrar.
            if (!Reflection::TryGetInteger(Value, Integer) || EnumType == nullptr || !EnumType->IsValidValue(Integer))
            {
                return EReflectionResult::TypeMismatch;
            }
            WriteEnumValue(Address, EnumSize, Integer);
            return EReflectionResult::Ok;
        }
        case EPropertyType::Struct:
        case EPropertyType::Array:
            return EReflectionResult::TypeMismatch;
        }
        return EReflectionResult::TypeMismatch;
    }
}
