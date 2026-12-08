// Property.h — FProperty, la descripción de una variable miembro reflejada.
//
// Una FProperty no guarda valores: sabe CÓMO llegar a la variable dentro de un objeto (una
// función de acceso generada por plantilla) y de qué tipo es. Con eso puede leer y escribir
// la variable de cualquier instancia de su clase a través de FValue.
#pragma once

#include <memory>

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

    // Operaciones de una lista (TArray) vistas sin conocer el tipo de sus elementos. Las rellena
    // la plantilla de FARO_PROPERTY; para cualquier otro tipo quedan a nullptr.
    struct FArrayOps
    {
        int32 (*Num)(const void* Array) = nullptr;
        void (*Resize)(void* Array, int32 NewNum) = nullptr;
        void* (*GetElement)(void* Array, int32 Index) = nullptr;
    };

    class FProperty
    {
    public:
        // Recibe un puntero a una instancia de la clase dueña y devuelve el de la variable.
        using FAccessFunction = void* (*)(void* Container);

        FProperty(FName InName, FName InCategory, EPropertyType InType, FAccessFunction InAccess, FPropertyMeta InMeta,
                  const UStruct* InStructType, const UEnum* InEnumType, uint8 InEnumSize, bool bInEnumSigned,
                  FArrayOps InArrayOps = {}, std::shared_ptr<const FProperty> InInner = nullptr);

        [[nodiscard]] FName GetName() const noexcept { return Name; }
        [[nodiscard]] FName GetCategory() const noexcept { return Category; }
        [[nodiscard]] EPropertyType GetType() const noexcept { return Type; }
        // Clase o struct que declara la propiedad (no las derivadas).
        [[nodiscard]] const UStruct* GetOwner() const noexcept { return Owner; }
        [[nodiscard]] const UStruct* GetStructType() const noexcept { return StructType; }
        [[nodiscard]] const UEnum* GetEnumType() const noexcept { return EnumType; }
        [[nodiscard]] const FPropertyMeta& GetMeta() const noexcept { return Meta; }
        [[nodiscard]] bool IsReadOnly() const noexcept { return Meta.bReadOnly; }

        // --- Listas (solo si GetType() == Array) -------------------------------------------
        // Propiedad de los elementos: su "contenedor" es la dirección del propio elemento, así
        // que se usa con GetArrayElementPtr: Inner->GetValue(GetArrayElementPtr(Lista, 2)).
        [[nodiscard]] const FProperty* GetInner() const noexcept { return Inner.get(); }
        // ArrayPtr es la dirección de la lista (GetValuePtr del objeto dueño).
        [[nodiscard]] int32 GetArrayNum(const void* ArrayPtr) const { return ArrayOps.Num(ArrayPtr); }
        void ResizeArray(void* ArrayPtr, int32 NewNum) const { ArrayOps.Resize(ArrayPtr, NewNum); }
        [[nodiscard]] void* GetArrayElementPtr(void* ArrayPtr, int32 Index) const { return ArrayOps.GetElement(ArrayPtr, Index); }
        [[nodiscard]] const void* GetArrayElementPtr(const void* ArrayPtr, int32 Index) const
        {
            return ArrayOps.GetElement(const_cast<void*>(ArrayPtr), Index);
        }

        [[nodiscard]] FText GetDisplayName() const;
        [[nodiscard]] FText GetCategoryDisplayName() const;
        [[nodiscard]] const FText& GetTooltip() const noexcept { return Meta.TooltipText; }

        // Container apunta a una instancia de GetOwner() (FObjectRef hace ese ajuste por ti).
        [[nodiscard]] void* GetValuePtr(void* Container) const { return Access(Container); }
        [[nodiscard]] const void* GetValuePtr(const void* Container) const { return Access(const_cast<void*>(Container)); }

        // Structs y listas devuelven monostate: se navega a ellos con GetValuePtr + GetStructType.
        [[nodiscard]] FValue GetValue(const void* Container) const;
        // Comprueba el tipo, respeta ReadOnly y ajusta los números a Min/Max.
        EReflectionResult SetValue(void* Container, const FValue& Value) const;
        // Igual que SetValue pero sin mirar ReadOnly: lo usa la serialización, porque "solo
        // lectura" significa "no editable a mano", no "imposible de cargar desde disco".
        EReflectionResult LoadValue(void* Container, const FValue& Value) const;

    private:
        friend class UStruct;

        EReflectionResult WriteValue(void* Container, const FValue& Value) const;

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
        FArrayOps ArrayOps;
        // shared_ptr y no unique_ptr: UStruct guarda las FProperty por valor y las copia.
        std::shared_ptr<const FProperty> Inner;
    };
}
