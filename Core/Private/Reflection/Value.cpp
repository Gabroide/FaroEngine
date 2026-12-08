// Value.cpp — conversiones de FValue y nombres de tipos (ver Value.h).
#include "Reflection/Value.h"

#include <cmath>
#include <format>

namespace Faro
{
    FText GetPropertyTypeDisplayName(EPropertyType Type)
    {
        switch (Type)
        {
        case EPropertyType::Bool:
            return FARO_TEXT("Reflexion", "TipoBool", "sí o no");
        case EPropertyType::Int32:
        case EPropertyType::Int64:
            return FARO_TEXT("Reflexion", "TipoEntero", "número entero");
        case EPropertyType::Float:
        case EPropertyType::Double:
            return FARO_TEXT("Reflexion", "TipoDecimal", "número decimal");
        case EPropertyType::String:
            return FARO_TEXT("Reflexion", "TipoCadena", "texto");
        case EPropertyType::Name:
            return FARO_TEXT("Reflexion", "TipoNombre", "nombre");
        case EPropertyType::Text:
            return FARO_TEXT("Reflexion", "TipoTexto", "texto traducible");
        case EPropertyType::Vector3:
            return FARO_TEXT("Reflexion", "TipoVector", "vector");
        case EPropertyType::Rotator:
            return FARO_TEXT("Reflexion", "TipoRotacion", "rotación");
        case EPropertyType::LinearColor:
            return FARO_TEXT("Reflexion", "TipoColor", "color");
        case EPropertyType::Enum:
            return FARO_TEXT("Reflexion", "TipoEnumeracion", "lista de opciones");
        case EPropertyType::Struct:
            return FARO_TEXT("Reflexion", "TipoEstructura", "grupo de valores");
        case EPropertyType::Array:
            return FARO_TEXT("Reflexion", "TipoLista", "lista");
        }
        return {};
    }

    FString ValueToString(const FValue& Value)
    {
        return std::visit(
            [](const auto& Stored) -> FString
            {
                using T = std::decay_t<decltype(Stored)>;
                if constexpr (std::is_same_v<T, std::monostate>)
                {
                    return FString("sin valor");
                }
                else if constexpr (std::is_same_v<T, bool>)
                {
                    return FString(Stored ? "true" : "false");
                }
                else if constexpr (std::is_same_v<T, int32> || std::is_same_v<T, int64>)
                {
                    return FString::Printf("{}", Stored);
                }
                else if constexpr (std::is_same_v<T, float> || std::is_same_v<T, double>)
                {
                    return FString::Printf("{:g}", Stored);
                }
                else if constexpr (std::is_same_v<T, FString>)
                {
                    return Stored;
                }
                else if constexpr (std::is_same_v<T, FName>)
                {
                    return Stored.ToString();
                }
                else if constexpr (std::is_same_v<T, FText>)
                {
                    return Stored.ToString();
                }
                else if constexpr (std::is_same_v<T, FVector3>)
                {
                    return FString::Printf("X {:g}, Y {:g}, Z {:g}", Stored.X, Stored.Y, Stored.Z);
                }
                else if constexpr (std::is_same_v<T, FRotator>)
                {
                    return FString::Printf("Pitch {:g}, Yaw {:g}, Roll {:g}", Stored.Pitch, Stored.Yaw, Stored.Roll);
                }
                else
                {
                    static_assert(std::is_same_v<T, FLinearColor>);
                    return FString::Printf("R {:g}, G {:g}, B {:g}, A {:g}", Stored.R, Stored.G, Stored.B, Stored.A);
                }
            },
            Value);
    }

    namespace Reflection
    {
        bool TryGetInteger(const FValue& Value, int64& OutValue) noexcept
        {
            if (const int32* Int32Value = std::get_if<int32>(&Value))
            {
                OutValue = *Int32Value;
                return true;
            }
            if (const int64* Int64Value = std::get_if<int64>(&Value))
            {
                OutValue = *Int64Value;
                return true;
            }
            double Number = 0.0;
            if (const float* FloatValue = std::get_if<float>(&Value))
            {
                Number = *FloatValue;
            }
            else if (const double* DoubleValue = std::get_if<double>(&Value))
            {
                Number = *DoubleValue;
            }
            else
            {
                return false;
            }
            // 2,5 no es un entero: mejor rechazarlo que truncarlo a 2 sin avisar.
            // ±9,2e18 es el límite aproximado de int64 que un double representa con seguridad.
            if (!std::isfinite(Number) || std::trunc(Number) != Number || Number < -9.2e18 || Number > 9.2e18)
            {
                return false;
            }
            OutValue = static_cast<int64>(Number);
            return true;
        }

        bool TryGetDouble(const FValue& Value, double& OutValue) noexcept
        {
            if (const float* FloatValue = std::get_if<float>(&Value))
            {
                OutValue = *FloatValue;
                return true;
            }
            if (const double* DoubleValue = std::get_if<double>(&Value))
            {
                OutValue = *DoubleValue;
                return true;
            }
            if (const int32* Int32Value = std::get_if<int32>(&Value))
            {
                OutValue = *Int32Value;
                return true;
            }
            if (const int64* Int64Value = std::get_if<int64>(&Value))
            {
                OutValue = static_cast<double>(*Int64Value);
                return true;
            }
            return false;
        }
    }
}
