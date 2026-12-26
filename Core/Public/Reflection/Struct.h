// Struct.h — UStruct y UClass: la descripción en tiempo de ejecución de un tipo reflejado.
//
// Hay un único UStruct (o UClass) por tipo, creado la primera vez que se pide StaticStruct()
// (o StaticClass()) y registrado en FReflectionRegistry. Contiene sus propiedades y funciones
// propias y apunta al de su clase base: la herencia se recorre siguiendo esa cadena.
//
// Diferencia entre ambos: UClass describe clases con identidad (tienen GetClass() virtual, así
// que desde un puntero a la base se llega a la clase real); UStruct describe structs de valor.
#pragma once

#include <cstddef>
#include <vector>

#include "CoreTypes.h"
#include "Reflection/Function.h"
#include "Reflection/Property.h"
#include "String/Name.h"
#include "String/Text.h"

namespace Faro
{
    class UStruct
    {
    public:
        // Convierte un puntero a este tipo en un puntero a su base. No es una simple copia: con
        // herencia múltiple o tablas virtuales, la base puede no empezar en la misma dirección.
        using FCastToSuperFunction = void* (*)(void* Instance);
        // Lo genera FARO_CLASS/FARO_STRUCT: llama a AddProperty/AddFunction por cada miembro.
        using FRegisterMembersFunction = void (*)(UStruct& Struct);

        UStruct(const char* InName, const UStruct* InSuperStruct, FCastToSuperFunction InCastToSuper, size_t InSize,
                FRegisterMembersFunction InRegisterMembers, const char* InIdentity = "");
        virtual ~UStruct(); // lo quita del catálogo
        UStruct(const UStruct&) = delete;
        UStruct& operator=(const UStruct&) = delete;

        [[nodiscard]] FName GetName() const noexcept { return Name; }
        // Nombre decorado por el compilador: único y el mismo en el editor y en la DLL de un juego.
        [[nodiscard]] const char* GetIdentity() const noexcept { return Identity; }
        // Nombre legible y traducible. Si el tipo declaró FARO_ACCESSIBILITY, el de ahí; si no,
        // espacio de nombres "Tipos", clave = nombre del tipo (fuente: el propio identificador).
        [[nodiscard]] FText GetDisplayName() const;
        // Descripción breve para lectores de pantalla, ayuda contextual y el editor ("Qué es esto").
        // Vacía si el tipo no declaró FARO_ACCESSIBILITY (las bases no se heredan: describir a un
        // hijo con el texto del padre sería engañoso).
        [[nodiscard]] const FText& GetDescription() const noexcept { return Description; }
        [[nodiscard]] bool HasAccessibilityMetadata() const noexcept { return !Description.IsEmpty(); }
        [[nodiscard]] const UStruct* GetSuperStruct() const noexcept { return SuperStruct; }
        [[nodiscard]] size_t GetSize() const noexcept { return Size; }
        [[nodiscard]] bool IsClass() const noexcept { return bIsClass; }
        // ¿Es este tipo Other o deriva de él? (Un tipo es hijo de sí mismo.)
        [[nodiscard]] bool IsChildOf(const UStruct& Other) const noexcept;

        // Solo los miembros declarados en este tipo, en orden de declaración.
        [[nodiscard]] const std::vector<FProperty>& GetOwnProperties() const noexcept { return Properties; }
        [[nodiscard]] const std::vector<FFunction>& GetOwnFunctions() const noexcept { return Functions; }
        // Todos, incluidos los heredados: primero los de la base más lejana.
        [[nodiscard]] std::vector<const FProperty*> GetProperties() const;
        [[nodiscard]] std::vector<const FFunction*> GetFunctions() const;

        // Buscan en este tipo y después en sus bases. Una función redefinida en la derivada
        // oculta a la de la base. nullptr si no existe.
        [[nodiscard]] const FProperty* FindProperty(FName PropertyName) const;
        [[nodiscard]] const FFunction* FindFunction(FName FunctionName) const;

        // Convierte un puntero a una instancia de ESTE tipo en un puntero a la parte Ancestor.
        // nullptr si Ancestor no es este tipo ni una de sus bases.
        [[nodiscard]] void* CastToAncestor(void* Instance, const UStruct& Ancestor) const;

        // Solo durante el registro de miembros (desde FRegisterMembersFunction).
        void AddProperty(FProperty Property);
        void AddFunction(FFunction Function);
        // Lo llama FARO_ACCESSIBILITY durante el registro de miembros.
        void SetAccessibilityMetadata(FText InDisplayName, FText InDescription);

    protected:
        // Para UClass: el registro necesita saber ya en el constructor si es una clase.
        UStruct(const char* InName, const UStruct* InSuperStruct, FCastToSuperFunction InCastToSuper, size_t InSize,
                FRegisterMembersFunction InRegisterMembers, const char* InIdentity, bool bInIsClass);

    private:
        bool bIsClass = false;
        FName Name;
        const char* Identity;
        const UStruct* SuperStruct;
        FCastToSuperFunction CastToSuper;
        size_t Size;
        std::vector<FProperty> Properties;
        std::vector<FFunction> Functions;
        FText DisplayNameOverride;
        FText Description;
    };

    class UClass final : public UStruct
    {
    public:
        // Crea con `new` una instancia por defecto de la clase y devuelve su dirección (la del
        // objeto completo, tipo exacto de esta clase). Lo genera FARO_CLASS solo si la clase no es
        // abstracta y tiene constructor por defecto; si no, es nullptr. Existe para poder crear un
        // objeto a partir del NOMBRE de su clase (cargar un nivel desde JSON, menú "Añadir actor").
        using FConstructFunction = void* (*)();

        UClass(const char* InName, const UClass* InSuperClass, FCastToSuperFunction InCastToSuper, size_t InSize,
               FRegisterMembersFunction InRegisterMembers, FConstructFunction InConstruct = nullptr, const char* InIdentity = "");

        [[nodiscard]] const UClass* GetSuperClass() const noexcept { return static_cast<const UClass*>(GetSuperStruct()); }

        [[nodiscard]] bool CanConstruct() const noexcept { return Construct != nullptr; }
        // nullptr si la clase no se puede construir por defecto. Quien la recibe es su dueño y
        // debe destruirla con el tipo correcto (en la práctica, por un destructor virtual de la base).
        [[nodiscard]] void* ConstructInstance() const { return Construct != nullptr ? Construct() : nullptr; }

    private:
        FConstructFunction Construct = nullptr;
    };
}
