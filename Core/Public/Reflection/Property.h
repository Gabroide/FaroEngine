// Property.h — FProperty, la descripción de una variable miembro reflejada.
//
// Una FProperty no guarda valores: sabe CÓMO llegar a la variable dentro de un objeto (una
// función de acceso generada por plantilla) y de qué tipo es. Con eso puede leer y escribir
// la variable de cualquier instancia de su clase a través de FValue.
#pragma once

#include "CoreTypes.h"
#include "Reflection/PropertyMeta.h"
#include "Reflection/Value.h"
#include "String/Name.h"
#include "String/Text.h"

namespace Faro
{
    class UStruct;
    class UEnum;

    // Resultado de una operación de reflexión. GetResultDescription da la frase para anunciarlo.
    enum class EReflectionResult : uint8
    {
        Ok,
        Clamped,            // Se escribió, pero ajustado a Min o Max.
        NotFound,           // No hay propiedad o función con ese nombre.
        TypeMismatch,       // El valor no es del tipo esperado (o no es un valor válido de la enumeración).
        WrongArgumentCount, // La función espera otro número de argumentos.
        ReadOnly,           // La propiedad es de solo lectura.
    };

    [[nodiscard]] FText GetResultDescription(EReflectionResult Result);
    // Ok y Clamped cuentan como éxito.
    [[nodiscard]] constexpr bool Succeeded(EReflectionResult Result) noexcept
    {
        return Result == EReflectionResult::Ok || Result == EReflectionResult::Clamped;
    }

    // Convierte un identificador de código en un nombre legible: "MaxHealth" → "Max Health",
    // "bIsVisible" → "Is Visible" (sin la b de los booleanos, como en Unreal).
    [[nodiscard]] FString MakeDisplayNameFromIdentifier(std::string_view Identifier, bool bIsBool);

    class FProperty
    {
    public:
        // Recibe un puntero a una instancia de la clase dueña y devuelve el de la variable.
        using FAccessFunction = void* (*)(void* Container);

        FProperty(FName InName, FName InCategory, EPropertyType InType, FAccessFunction InAccess, FPropertyMeta InMeta,
                  const UStruct* InStructType, const UEnum* InEnumType, uint8 InEnumSize, bool bInEnumSigned);

        [[nodiscard]] FName GetName() const noexcept { return Name; }
        [[nodiscard]] FName GetCategory() const noexcept { return Category; }
        [[nodiscard]] EPropertyType GetType() const noexcept { return Type; }
        // Clase o struct que declara la propiedad (no las derivadas).
        [[nodiscard]] const UStruct* GetOwner() const noexcept { return Owner; }
        [[nodiscard]] const UStruct* GetStructType() const noexcept { return StructType; }
        [[nodiscard]] const UEnum* GetEnumType() const noexcept { return EnumType; }
        [[nodiscard]] const FPropertyMeta& GetMeta() const noexcept { return Meta; }
        [[nodiscard]] bool IsReadOnly() const noexcept { return Meta.bReadOnly; }

        [[nodiscard]] FText GetDisplayName() const;
        [[nodiscard]] FText GetCategoryDisplayName() const;
        [[nodiscard]] const FText& GetTooltip() const noexcept { return Meta.TooltipText; }

        // Container apunta a una instancia de GetOwner() (FObjectRef hace ese ajuste por ti).
        [[nodiscard]] void* GetValuePtr(void* Container) const { return Access(Container); }
        [[nodiscard]] const void* GetValuePtr(const void* Container) const { return Access(const_cast<void*>(Container)); }

        // Structs devuelven monostate: se navega a ellos con GetValuePtr + GetStructType.
        [[nodiscard]] FValue GetValue(const void* Container) const;
        // Comprueba el tipo, respeta ReadOnly y ajusta los números a Min/Max.
        EReflectionResult SetValue(void* Container, const FValue& Value) const;

    private:
        friend class UStruct;

        FName Name;
        FName Category;
        EPropertyType Type;
        FAccessFunction Access;
        FPropertyMeta Meta;
        const UStruct* Owner = nullptr;
        const UStruct* StructType = nullptr;
        const UEnum* EnumType = nullptr;
        uint8 EnumSize = 0; // sizeof del tipo base de la enumeración (1, 2, 4 u 8).
        bool bEnumSigned = false;
    };
}
