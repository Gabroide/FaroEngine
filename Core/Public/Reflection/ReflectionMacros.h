// ReflectionMacros.h — macros FARO_CLASS, FARO_STRUCT, FARO_ENUM, FARO_PROPERTY y FARO_FUNCTION.
//
// Reflexión SIN generador de código: Unreal usa una herramienta (UHT) que lee las cabeceras y
// escribe código; aquí lo hacen el preprocesador y las plantillas. Uso:
//
//   // Cabecera
//   class UPlayer : public UPawn
//   {
//       FARO_CLASS(UPlayer, UPawn)          // Sin segundo argumento si no hay clase base.
//   public:
//       FARO_PROPERTY("Salud", float, Health, .Range(0, 100).Step(1)) = 100.0f;
//
//       FARO_FUNCTION("Salud", Heal, .Params({"Amount"}))
//       void Heal(float Amount);
//   };
//
//   // Un .cpp (registra la clase al arrancar, para que aparezca en los listados)
//   FARO_IMPLEMENT_CLASS(UPlayer);
//
// CÓMO FUNCIONA (la parte docente):
//  1. FARO_CLASS guarda el valor de __COUNTER__ (un contador del preprocesador que aumenta en
//     cada uso) en FaroCounterBase.
//  2. Cada FARO_PROPERTY/FARO_FUNCTION declara una función estática FaroMember sobrecargada con
//     un tipo distinto, TMemberIndex<__COUNTER__ - FaroCounterBase>: 0, 1, 2...
//  3. Al construir el UClass, TStructBuilder prueba TMemberIndex<0>, <1>... <Max-1> con
//     `if constexpr (requires ...)`: si existe una FaroMember con ese índice, la llama, y esa
//     función añade su propiedad o función al UClass. Los huecos se saltan.
//  Todo ocurre al compilar salvo las llamadas finales: sin tablas a mano ni herramientas externas.
//
// METADATOS DE ACCESIBILIDAD: dentro del cuerpo, tras FARO_CLASS/FARO_STRUCT,
//   FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UPlayer", "jugador"),
//                      FARO_TEXT("Tipos", "UPlayer.Description", "El personaje que controlas."))
// da al tipo un nombre legible y una descripción breve (UStruct::GetDisplayName/GetDescription).
// Es lo que el editor y los lectores de pantalla dicen al elegir una clase en un menú.
//
// Limitaciones (documentadas en ARQUITECTURA.md):
//  - Máximo Reflection::MaxReflectedMembers miembros reflejados por clase.
//  - FARO_FUNCTION no admite funciones sobrecargadas ni parámetros por referencia no constante.
//  - FARO_ENUM solo en ámbito de espacio de nombres, con valores literales.
//  - El tipo de FARO_PROPERTY no puede contener comas (usa un alias con `using`).
//  - FARO_IMPLEMENT_* en una .lib solo se ejecuta si el enlazador incluye ese .obj.
#pragma once

#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "Reflection/Enum.h"
#include "Reflection/Function.h"
#include "Reflection/Property.h"
#include "Reflection/Struct.h"
#include "Reflection/Value.h"

namespace Faro::Reflection
{
    inline constexpr int32 MaxReflectedMembers = 256;

    // Tipo distinto por cada índice: permite sobrecargar FaroMember por posición.
    template <int32 Index>
    struct TMemberIndex
    {
    };

    // FARO_CLASS declara FaroMember(FHideInheritedMembers) para que el nombre FaroMember de la
    // clase OCULTE los de la base. Sin esto, una derivada sin propiedades "vería" las FaroMember
    // de su base y registraría como suyas las propiedades heredadas.
    struct FHideInheritedMembers
    {
    };

    // FARO_CLASS(Tipo) → base void; FARO_CLASS(Tipo, Base) → base Base.
    template <typename... T>
    struct TSuperOf
    {
        using FType = void;
    };
    template <typename T>
    struct TSuperOf<T>
    {
        using FType = T;
    };

    // --- Rasgos de punteros a miembro ---------------------------------------------------------
    template <typename T>
    struct TMemberPointerTraits;
    template <typename TClass, typename TValue>
    struct TMemberPointerTraits<TValue TClass::*>
    {
        using Class = TClass;
        using Value = TValue;
    };

    template <typename T>
    struct TMemberFunctionTraits;
    template <typename TClass, typename TReturn, typename... TArgs>
    struct TMemberFunctionTraits<TReturn (TClass::*)(TArgs...)>
    {
        using Class = TClass;
        using Return = TReturn;
        using Arguments = std::tuple<TArgs...>;
        static constexpr bool bIsConst = false;
    };
    template <typename TClass, typename TReturn, typename... TArgs>
    struct TMemberFunctionTraits<TReturn (TClass::*)(TArgs...) const>
        : TMemberFunctionTraits<TReturn (TClass::*)(TArgs...)>
    {
        static constexpr bool bIsConst = true;
    };
    template <typename TClass, typename TReturn, typename... TArgs>
    struct TMemberFunctionTraits<TReturn (TClass::*)(TArgs...) noexcept> : TMemberFunctionTraits<TReturn (TClass::*)(TArgs...)>
    {
    };
    template <typename TClass, typename TReturn, typename... TArgs>
    struct TMemberFunctionTraits<TReturn (TClass::*)(TArgs...) const noexcept>
        : TMemberFunctionTraits<TReturn (TClass::*)(TArgs...) const>
    {
    };

    // Un parámetro se puede rellenar desde un FValue si es por valor o por referencia constante.
    template <typename T>
    inline constexpr bool bIsSupportedParameter =
        (!std::is_reference_v<T> || std::is_const_v<std::remove_reference_t<T>>) &&
        GetPropertyType<std::remove_cvref_t<T>>() != EPropertyType::Struct &&
        GetPropertyType<std::remove_cvref_t<T>>() != EPropertyType::Array;

    // --- Propiedades --------------------------------------------------------------------------

    // Una instancia de esta función por propiedad: el compilador la convierte en "suma el
    // desplazamiento de la variable al puntero del objeto".
    template <auto Member>
    void* AccessMember(void* Container)
    {
        using FClass = typename TMemberPointerTraits<decltype(Member)>::Class;
        return &(static_cast<FClass*>(Container)->*Member);
    }

    // Acceso de los elementos de una lista: el "contenedor" que recibe ya es el elemento.
    inline void* AccessSelf(void* Container) { return Container; }

    // Operaciones de lista para un TArray concreto, vistas a través de void*.
    template <typename TArrayType>
    int32 ArrayNum(const void* Array)
    {
        return static_cast<int32>(static_cast<const TArrayType*>(Array)->size());
    }
    template <typename TArrayType>
    void ArrayResize(void* Array, int32 NewNum)
    {
        static_cast<TArrayType*>(Array)->resize(static_cast<size_t>(NewNum));
    }
    template <typename TArrayType>
    void* ArrayElement(void* Array, int32 Index)
    {
        return static_cast<TArrayType*>(Array)->data() + Index;
    }

    // Construye la FProperty de un tipo cualquiera. Las listas se describen con una propiedad
    // "interior" (la de sus elementos) cuyo acceso es la identidad: así leer, escribir o
    // serializar un elemento usa exactamente el mismo código que una variable suelta, y las
    // listas de listas funcionan por recursión.
    template <typename FValueType>
    [[nodiscard]] FProperty MakePropertyOfType(const char* Name, const char* Category, FProperty::FAccessFunction Access,
                                               FPropertyMeta Meta)
    {
        constexpr EPropertyType Type = GetPropertyType<FValueType>();

        if constexpr (Type == EPropertyType::Array)
        {
            using FElement = typename TIsTArray<FValueType>::ElementType;
            static_assert(!std::is_same_v<FElement, bool>,
                          "TArray<bool> no se puede reflejar (std::vector<bool> no tiene direcciones de elementos).");
            static_assert(!std::is_const_v<FElement>, "FARO_PROPERTY no admite elementos const.");
            auto Inner = std::make_shared<const FProperty>(MakePropertyOfType<FElement>(Name, Category, &AccessSelf, Meta));
            const FArrayOps Ops{&ArrayNum<FValueType>, &ArrayResize<FValueType>, &ArrayElement<FValueType>};
            return FProperty(Name, Category, Type, Access, std::move(Meta), nullptr, nullptr, 0, false, Ops,
                             std::move(Inner));
        }
        else
        {
            const UStruct* StructType = nullptr;
            const UEnum* EnumType = nullptr;
            uint8 EnumSize = 0;
            bool bEnumSigned = false;
            if constexpr (Type == EPropertyType::Struct)
            {
                StructType = &FValueType::StaticStruct();
            }
            else if constexpr (Type == EPropertyType::Enum)
            {
                EnumType = &FaroStaticEnum(FValueType{});
                EnumSize = static_cast<uint8>(sizeof(FValueType));
                bEnumSigned = std::is_signed_v<std::underlying_type_t<FValueType>>;
            }
            return FProperty(Name, Category, Type, Access, std::move(Meta), StructType, EnumType, EnumSize, bEnumSigned);
        }
    }

    template <auto Member>
    [[nodiscard]] FProperty MakeProperty(const char* Name, const char* Category, FPropertyMeta Meta)
    {
        using FValueType = typename TMemberPointerTraits<decltype(Member)>::Value;
        static_assert(!std::is_const_v<FValueType>, "FARO_PROPERTY no admite variables const.");
        return MakePropertyOfType<FValueType>(Name, Category, &AccessMember<Member>, std::move(Meta));
    }

    // --- Funciones ----------------------------------------------------------------------------

    template <auto Function, size_t... Index>
    EReflectionResult InvokeWithIndices(void* Container, std::span<const FValue> Arguments, FValue* OutResult,
                                        std::index_sequence<Index...>)
    {
        using FTraits = TMemberFunctionTraits<decltype(Function)>;
        using FArguments = typename FTraits::Arguments;

        if (Arguments.size() != sizeof...(Index))
        {
            return EReflectionResult::WrongArgumentCount;
        }
        // Copias de los argumentos ya convertidos a los tipos reales de la función.
        std::tuple<std::remove_cvref_t<std::tuple_element_t<Index, FArguments>>...> Converted;
        const bool bAllConverted = (TryGetFromValue(Arguments[Index], std::get<Index>(Converted)) && ...);
        if (!bAllConverted)
        {
            return EReflectionResult::TypeMismatch;
        }

        auto* const Object = static_cast<typename FTraits::Class*>(Container);
        if constexpr (std::is_void_v<typename FTraits::Return>)
        {
            (Object->*Function)(std::get<Index>(Converted)...);
            if (OutResult != nullptr)
            {
                *OutResult = FValue();
            }
        }
        else
        {
            auto Result = (Object->*Function)(std::get<Index>(Converted)...);
            if (OutResult != nullptr)
            {
                *OutResult = MakeValue(Result);
            }
        }
        static_cast<void>(Converted); // Sin parámetros, la tupla queda vacía y sin usar.
        return EReflectionResult::Ok;
    }

    template <auto Function>
    EReflectionResult InvokeThunk(void* Container, std::span<const FValue> Arguments, FValue* OutResult)
    {
        using FArguments = typename TMemberFunctionTraits<decltype(Function)>::Arguments;
        return InvokeWithIndices<Function>(Container, Arguments, OutResult,
                                           std::make_index_sequence<std::tuple_size_v<FArguments>>{});
    }

    template <typename TTuple>
    struct TParameterTypes;
    template <typename... TArgs>
    struct TParameterTypes<std::tuple<TArgs...>>
    {
        static_assert((bIsSupportedParameter<TArgs> && ...),
                      "FARO_FUNCTION: los parámetros deben ser de un tipo reflejable (no struct), por valor o por referencia const.");
        static std::vector<EPropertyType> Get() { return {GetPropertyType<std::remove_cvref_t<TArgs>>()...}; }
    };

    template <auto Function>
    [[nodiscard]] FFunction MakeFunction(const char* Name, const char* Category, FFunctionMeta Meta)
    {
        using FTraits = TMemberFunctionTraits<decltype(Function)>;
        using FReturn = std::remove_cvref_t<typename FTraits::Return>;
        constexpr bool bHasReturn = !std::is_void_v<FReturn>;
        EPropertyType ReturnType = EPropertyType::Bool; // Irrelevante si no devuelve nada.
        if constexpr (bHasReturn)
        {
            static_assert(GetPropertyType<FReturn>() != EPropertyType::Struct,
                          "FARO_FUNCTION: una función reflejada no puede devolver un struct.");
            ReturnType = GetPropertyType<FReturn>();
        }
        return FFunction(Name, Category, &InvokeThunk<Function>, bHasReturn, ReturnType,
                         TParameterTypes<typename FTraits::Arguments>::Get(), FTraits::bIsConst, std::move(Meta));
    }

    // --- Construcción del UStruct/UClass ------------------------------------------------------

    // Etiqueta de la sobrecarga de FaroMember que declara FARO_ACCESSIBILITY.
    struct FAccessibilityTag
    {
    };

    // Amigo de cada tipo reflejado (FARO_CLASS lo declara), para ver sus FaroMember privadas.
    template <typename T>
    struct TStructBuilder
    {
        using FSuper = typename T::Super;

        template <int32 Index>
        static void TryRegisterMember(UStruct& Struct)
        {
            if constexpr (requires { T::FaroMember(TMemberIndex<Index>{}, std::declval<UStruct&>()); })
            {
                T::FaroMember(TMemberIndex<Index>{}, Struct);
            }
        }

        static void RegisterMembers(UStruct& Struct)
        {
            // Como FaroMember se oculta en cada tipo (FHideInheritedMembers), esto solo encuentra
            // los metadatos declarados en T, nunca los de su base.
            if constexpr (requires { T::FaroMember(FAccessibilityTag{}, std::declval<UStruct&>()); })
            {
                T::FaroMember(FAccessibilityTag{}, Struct);
            }
            [&Struct]<int32... Index>(std::integer_sequence<int32, Index...>)
            {
                (TryRegisterMember<Index>(Struct), ...);
            }(std::make_integer_sequence<int32, MaxReflectedMembers>{});
        }

        // Fábrica para UClass::ConstructInstance. El requires se evalúa aquí dentro, donde
        // TStructBuilder es amigo de T, así que también vale un constructor por defecto privado.
        static UClass::FConstructFunction GetConstructFunction()
        {
            if constexpr (!std::is_abstract_v<T> && requires { ::new T(); })
            {
                return []() -> void* { return new T(); };
            }
            else
            {
                return nullptr;
            }
        }

        static void* CastToSuper(void* Instance)
        {
            if constexpr (std::is_void_v<FSuper>)
            {
                return Instance; // Nunca se llama: un tipo raíz no tiene base.
            }
            else
            {
                return static_cast<FSuper*>(static_cast<T*>(Instance));
            }
        }

        static const UStruct* GetSuperStruct()
        {
            if constexpr (std::is_void_v<FSuper>)
            {
                return nullptr;
            }
            else
            {
                static_assert(std::is_base_of_v<FSuper, T>, "La base indicada en FARO_CLASS/FARO_STRUCT no es base del tipo.");
                return &FSuper::StaticStruct();
            }
        }

        static const UClass* GetSuperClass()
        {
            if constexpr (std::is_void_v<FSuper>)
            {
                return nullptr;
            }
            else
            {
                static_assert(std::is_base_of_v<FSuper, T>, "La base indicada en FARO_CLASS no es base de la clase.");
                return &FSuper::StaticClass();
            }
        }
    };
}

#define FARO_REFLECTION_CONCAT_INNER(A, B) A##B
#define FARO_REFLECTION_CONCAT(A, B) FARO_REFLECTION_CONCAT_INNER(A, B)

// La DLL de un juego compila las cabeceras del motor, y con ellas StaticClass(): sin esto tendría
// su propia copia de AActor::StaticClass() y ninguna clase del juego sería "hija" del AActor del
// editor. Así que, antes de crear un tipo, busca si el programa que la carga ya lo tiene. Solo se
// hace en los módulos de juego (FARO_GAME_MODULE lo define su .vcxproj); en el motor no cuesta nada.
#if defined(FARO_GAME_MODULE)
#include "Reflection/Registry.h"
#define FARO_REFLECTION_RETURN_SHARED(FindFunction)                                                      \
        static const auto* const FaroShared = ::Faro::FReflectionRegistry::FindFunction(__FUNCDNAME__);  \
        if (FaroShared != nullptr)                                                                       \
        {                                                                                                \
            return *FaroShared;                                                                          \
        }
#else
#define FARO_REFLECTION_RETURN_SHARED(FindFunction)
#endif

// Parte común de FARO_CLASS y FARO_STRUCT. Los nombres llevan el prefijo Faro para no chocar
// con los miembros del usuario.
#define FARO_REFLECTION_COMMON_BODY(Type, ...)                                                   \
public:                                                                                          \
    using ThisClass = Type;                                                                      \
    using Super = typename ::Faro::Reflection::TSuperOf<__VA_ARGS__>::FType;                     \
                                                                                                 \
private:                                                                                         \
    template <typename>                                                                          \
    friend struct ::Faro::Reflection::TStructBuilder;                                            \
    static constexpr ::int32 FaroCounterBase = __COUNTER__ + 1;                                  \
    static void FaroMember(::Faro::Reflection::FHideInheritedMembers);

// Va al principio del cuerpo de la clase. Deja el acceso en private (el de una clase).
#define FARO_CLASS(Type, ...)                                                                           \
    FARO_REFLECTION_COMMON_BODY(Type __VA_OPT__(, ) __VA_ARGS__)                                        \
public:                                                                                                 \
    static const ::Faro::UClass& StaticClass()                                                          \
    {                                                                                                   \
        FARO_REFLECTION_RETURN_SHARED(FindSharedClass)                                                  \
        using FaroBuilder = ::Faro::Reflection::TStructBuilder<Type>;                                   \
        static const ::Faro::UClass FaroStaticClassInstance(#Type, FaroBuilder::GetSuperClass(),        \
                                                            &FaroBuilder::CastToSuper, sizeof(Type),    \
                                                            &FaroBuilder::RegisterMembers,              \
                                                            FaroBuilder::GetConstructFunction(),        \
                                                            __FUNCDNAME__);                             \
        return FaroStaticClassInstance;                                                                 \
    }                                                                                                   \
    static const ::Faro::UStruct& StaticStruct() { return StaticClass(); }                              \
    virtual const ::Faro::UClass& GetClass() const { return StaticClass(); }                            \
                                                                                                        \
private:

// Va al principio del cuerpo del struct. Deja el acceso en public (el de un struct).
#define FARO_STRUCT(Type, ...)                                                                          \
    FARO_REFLECTION_COMMON_BODY(Type __VA_OPT__(, ) __VA_ARGS__)                                        \
public:                                                                                                 \
    static const ::Faro::UStruct& StaticStruct()                                                        \
    {                                                                                                   \
        FARO_REFLECTION_RETURN_SHARED(FindSharedStruct)                                                 \
        using FaroBuilder = ::Faro::Reflection::TStructBuilder<Type>;                                   \
        static const ::Faro::UStruct FaroStaticStructInstance(#Type, FaroBuilder::GetSuperStruct(),     \
                                                              &FaroBuilder::CastToSuper, sizeof(Type),  \
                                                              &FaroBuilder::RegisterMembers, __FUNCDNAME__); \
        return FaroStaticStructInstance;                                                                \
    }

// Declara la variable miembro y su registro. Se puede añadir un inicializador detrás:
//   FARO_PROPERTY("Movimiento", float, Speed, .Units(...).Min(0)) = 600.0f;
#define FARO_PROPERTY(Category, Type, Name, ...)                                                          \
    static constexpr ::int32 FaroMemberIndex_##Name = __COUNTER__ - FaroCounterBase;                      \
    static_assert(FaroMemberIndex_##Name < ::Faro::Reflection::MaxReflectedMembers,                       \
                  "Demasiados miembros reflejados en esta clase.");                                       \
    static void FaroMember(::Faro::Reflection::TMemberIndex<FaroMemberIndex_##Name>, ::Faro::UStruct& FaroOwner) \
    {                                                                                                     \
        FaroOwner.AddProperty(                                                                            \
            ::Faro::Reflection::MakeProperty<&ThisClass::Name>(#Name, Category, ::Faro::FPropertyMeta{} __VA_ARGS__)); \
    }                                                                                                     \
    Type Name

// Va justo antes de la declaración de la función miembro.
#define FARO_FUNCTION(Category, Name, ...)                                                                \
    static constexpr ::int32 FaroMemberIndex_##Name = __COUNTER__ - FaroCounterBase;                      \
    static_assert(FaroMemberIndex_##Name < ::Faro::Reflection::MaxReflectedMembers,                       \
                  "Demasiados miembros reflejados en esta clase.");                                       \
    static void FaroMember(::Faro::Reflection::TMemberIndex<FaroMemberIndex_##Name>, ::Faro::UStruct& FaroOwner) \
    {                                                                                                     \
        FaroOwner.AddFunction(                                                                            \
            ::Faro::Reflection::MakeFunction<&ThisClass::Name>(#Name, Category, ::Faro::FFunctionMeta{} __VA_ARGS__)); \
    }

// Nombre legible y descripción del tipo (ver la cabecera). Deja el acceso en private.
#define FARO_ACCESSIBILITY(DisplayNameText, DescriptionText)                                              \
private:                                                                                                  \
    static void FaroMember(::Faro::Reflection::FAccessibilityTag, ::Faro::UStruct& FaroOwner)             \
    {                                                                                                     \
        FaroOwner.SetAccessibilityMetadata(DisplayNameText, DescriptionText);                             \
    }

// Declara una enumeración reflejada (en ámbito de espacio de nombres):
//   FARO_ENUM(EDifficulty, uint8, Easy, Normal, Hard = 5);
#define FARO_ENUM(Type, Underlying, ...)                                                                  \
    enum class Type : Underlying                                                                          \
    {                                                                                                     \
        __VA_ARGS__                                                                                       \
    };                                                                                                    \
    inline const ::Faro::UEnum& FaroStaticEnum(Type)                                                      \
    {                                                                                                     \
        FARO_REFLECTION_RETURN_SHARED(FindSharedEnum)                                                     \
        static const ::Faro::UEnum FaroStaticEnumInstance(#Type, #__VA_ARGS__, std::is_signed_v<Underlying>, \
                                                          static_cast<::uint8>(sizeof(Underlying)), __FUNCDNAME__); \
        return FaroStaticEnumInstance;                                                                    \
    }

// En un .cpp: construyen y registran el tipo al arrancar (para que aparezca en los listados).
#define FARO_IMPLEMENT_CLASS(Type)                                                                        \
    [[maybe_unused]] static const bool FARO_REFLECTION_CONCAT(FaroClassRegistered_, __COUNTER__) =        \
        (static_cast<void>(Type::StaticClass()), true)
#define FARO_IMPLEMENT_STRUCT(Type)                                                                       \
    [[maybe_unused]] static const bool FARO_REFLECTION_CONCAT(FaroStructRegistered_, __COUNTER__) =       \
        (static_cast<void>(Type::StaticStruct()), true)
#define FARO_IMPLEMENT_ENUM(Type)                                                                         \
    [[maybe_unused]] static const bool FARO_REFLECTION_CONCAT(FaroEnumRegistered_, __COUNTER__) =         \
        (static_cast<void>(FaroStaticEnum(Type{})), true)
