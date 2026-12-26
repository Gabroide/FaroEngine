// GraphTypes.h — tipos y valores que circulan por los pines de un grafo.
//
// Por qué no se usa FValue directamente: la reflexión no admite punteros a objeto, y un grafo los
// necesita ("¿quién ha entrado en el trigger?"). FGraphValue añade esa posibilidad con un puntero
// débil: un grafo nunca mantiene vivo a un actor destruido ni se queda con un puntero colgando.
//
// Los tipos numéricos se reducen a dos (entero y decimal). Quien conecta pines piensa en "un
// número", no en int32 frente a int64; la conversión al tipo exacto de C++, con su comprobación de
// rango, la hace la reflexión al llamar a la función.
#pragma once

#include "Object/Object.h"
#include "Object/WeakObjectPtr.h"
#include "Reflection/Value.h"
#include "String/Name.h"
#include "String/Text.h"

FARO_DECLARE_ENGINE_LOG_CATEGORY(LogGraph);

namespace Faro::Scripting
{
    enum class EGraphType : uint8
    {
        Exec, // No lleva datos: marca el orden de ejecución.
        Bool,
        Integer, // int64. También las enumeraciones.
        Number,  // double.
        String,
        Name,
        Text,
        Vector,
        Rotator,
        Color,
        Object,
    };

    struct FGraphType
    {
        EGraphType Kind = EGraphType::Exec;
        // Solo para Object. Se guarda el nombre y no el UClass*: al recargar el módulo de juego (11A)
        // las clases se destruyen y se crean otras con el mismo nombre.
        FName ClassName;

        FGraphType() = default;
        FGraphType(EGraphType InKind) : Kind(InKind), ClassName(InKind == EGraphType::Object ? FName("UObject") : FName()) {}
        [[nodiscard]] static FGraphType Object(FName InClassName);

        [[nodiscard]] bool IsExec() const noexcept { return Kind == EGraphType::Exec; }
        // "número decimal", "objeto de tipo puerta"...
        [[nodiscard]] FString Describe() const;
        friend bool operator==(const FGraphType& A, const FGraphType& B) noexcept = default;
    };

    // ¿Se puede llevar un valor de tipo From a un pin de tipo To? Además de los iguales, valen un entero
    // donde se pide un decimal y un objeto donde se pide una de sus clases base.
    [[nodiscard]] bool CanAssign(const FGraphType& From, const FGraphType& To);
    // Falso para structs y listas, que un grafo no puede manejar.
    [[nodiscard]] bool ToGraphType(EPropertyType Type, FGraphType& OutType);

    class FGraphValue
    {
    public:
        FGraphValue() = default;
        // Los enteros se guardan como int64 y los decimales como double.
        FGraphValue(const FValue& Value);
        [[nodiscard]] static FGraphValue FromObject(UObject* Object);
        // Falso, 0, texto vacío, ningún objeto...
        [[nodiscard]] static FGraphValue MakeDefault(EGraphType Type);

        // Exec si no hay valor.
        [[nodiscard]] EGraphType GetType() const noexcept;
        [[nodiscard]] const FValue& GetValue() const noexcept { return Value; }
        // nullptr si no es un objeto o si ya se destruyó.
        [[nodiscard]] UObject* AsObject() const { return Object.Get(); }

        // Para Bool, Integer y Number; con otro tipo devuelven falso o cero.
        [[nodiscard]] bool AsBool() const noexcept;
        [[nodiscard]] int64 AsInteger() const noexcept;
        [[nodiscard]] double AsNumber() const noexcept;

        // Deja el valor en el tipo pedido (entero a decimal). Falso si no es compatible.
        [[nodiscard]] bool ConvertTo(EGraphType Type);
        [[nodiscard]] FString ToString() const;

    private:
        FValue Value;
        TWeakObjectPtr<UObject> Object;
        bool bIsObject = false;
    };
}
