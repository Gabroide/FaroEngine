// ReflectionTests.cpp — pruebas del sistema de reflexión: clases con herencia, propiedades,
// metadatos, lectura/escritura genérica, enumeraciones, structs anidados e invocación de funciones.
#include <algorithm>

#include "Paths.h"
#include "Reflection/Reflection.h"
#include "String/TextLocalization.h"
#include "TestFramework.h"

using namespace Faro;

namespace ReflectionTestTypes
{
    FARO_ENUM(ETestDifficulty, uint8, Easy, Normal, Hard = 5, Nightmare);

    struct FTestStats
    {
        FARO_STRUCT(FTestStats)
        FARO_PROPERTY("Estadisticas", int32, Strength) = 10;
        FARO_PROPERTY("Estadisticas", float, Agility, .Range(0.0, 1.0)) = 0.5f;
    };

    class UTestBase
    {
        FARO_CLASS(UTestBase)
    public:
        virtual ~UTestBase() = default;

        FARO_PROPERTY("Salud", float, Health,
                      .DisplayName(FARO_TEXT("Pruebas", "Vida", "Vida"))
                          .Tooltip(FARO_TEXT("Pruebas", "VidaAyuda", "Puntos de vida actuales."))
                          .Units(FARO_TEXT("Unidades", "Puntos", "puntos"))
                          .Range(0.0, 100.0)
                          .Step(1.0)) = 100.0f;
        FARO_PROPERTY("General", FString, Label) = "Base";
        FARO_PROPERTY("General", bool, bIsVisible) = true;
        FARO_PROPERTY("General", int32, Id, .ReadOnly()) = 7;

        FARO_FUNCTION("Salud", TakeDamage, .Params({"Amount"}))
        float TakeDamage(float Amount)
        {
            Health = std::max(0.0f, Health - Amount);
            return Health;
        }

        FARO_FUNCTION("General", Describe)
        virtual FString Describe() const { return "Base"; }
    };

    class UTestDerived : public UTestBase
    {
        FARO_CLASS(UTestDerived, UTestBase)
    public:
        FARO_PROPERTY("Movimiento", FVector3, Velocity);
        FARO_PROPERTY("Movimiento", ETestDifficulty, Difficulty) = ETestDifficulty::Normal;
        FARO_PROPERTY("Estadisticas", FTestStats, Stats);
        FARO_PROPERTY("General", FName, Tag) = "Jugador";
        int32 NotReflected = 0; // Las variables sin FARO_PROPERTY no aparecen.

        FARO_FUNCTION("General", Describe)
        FString Describe() const override { return "Derivada"; }

        FARO_FUNCTION("General", SetTag)
        void SetTag(const FName& NewTag) { Tag = NewTag; }

        FARO_FUNCTION("General", Sum)
        int64 Sum(int32 A, int64 B) const noexcept { return A + B; }
    };

    // Sin miembros propios: no debe "heredar" como suyas las propiedades de la base.
    class UTestEmptyDerived : public UTestDerived
    {
        FARO_CLASS(UTestEmptyDerived, UTestDerived)
    };

    // Herencia múltiple: la parte UTestBase NO empieza en la dirección del objeto, así que la
    // reflexión debe ajustar el puntero para llegar a Health.
    struct FUnrelatedBase
    {
        virtual ~FUnrelatedBase() = default;
        double Padding[4] = {1.0, 2.0, 3.0, 4.0};
    };

    class UTestMixed : public FUnrelatedBase, public UTestBase
    {
        FARO_CLASS(UTestMixed, UTestBase)
    public:
        FARO_PROPERTY("General", int32, Extra) = 3;
    };
}

using namespace ReflectionTestTypes;

FARO_IMPLEMENT_CLASS(UTestBase);
FARO_IMPLEMENT_CLASS(UTestDerived);
FARO_IMPLEMENT_CLASS(UTestEmptyDerived);
FARO_IMPLEMENT_CLASS(UTestMixed);
FARO_IMPLEMENT_STRUCT(FTestStats);
FARO_IMPLEMENT_ENUM(ETestDifficulty);

namespace
{
    std::vector<FString> GetPropertyNames(const UStruct& Struct)
    {
        std::vector<FString> Names;
        for (const FProperty* Property : Struct.GetProperties())
        {
            Names.push_back(Property->GetName().ToString());
        }
        return Names;
    }

    template <typename T>
    bool HoldsValue(const FValue& Value, const T& Expected)
    {
        const T* Stored = std::get_if<T>(&Value);
        return Stored != nullptr && *Stored == Expected;
    }
}

FARO_TEST(Reflection, ListClassesAndInheritance)
{
    const UClass* Derived = FReflectionRegistry::FindClass("UTestDerived");
    FARO_EXPECT(Derived == &UTestDerived::StaticClass());
    FARO_EXPECT(FReflectionRegistry::FindClass("utestderived") == Derived); // FName no distingue mayúsculas.
    FARO_EXPECT(FReflectionRegistry::FindClass("ClaseInexistente") == nullptr);
    FARO_EXPECT(FReflectionRegistry::FindStruct("FTestStats") == &FTestStats::StaticStruct());
    FARO_EXPECT(FReflectionRegistry::FindEnum("ETestDifficulty") == &StaticEnum<ETestDifficulty>());

    FARO_EXPECT(UTestDerived::StaticClass().GetSuperClass() == &UTestBase::StaticClass());
    FARO_EXPECT(UTestBase::StaticClass().GetSuperClass() == nullptr);
    FARO_EXPECT(UTestEmptyDerived::StaticClass().IsChildOf(UTestBase::StaticClass()));
    FARO_EXPECT(!UTestBase::StaticClass().IsChildOf(UTestDerived::StaticClass()));
    FARO_EXPECT(UTestDerived::StaticClass().IsClass() && !FTestStats::StaticStruct().IsClass());

    const std::vector<const UClass*> All = FReflectionRegistry::GetAllClasses();
    FARO_EXPECT(std::is_sorted(All.begin(), All.end(), [](const UClass* A, const UClass* B)
                               { return A->GetName().ToString() < B->GetName().ToString(); }));
    FARO_EXPECT(std::find(All.begin(), All.end(), &UTestMixed::StaticClass()) != All.end());

    const std::vector<const UClass*> Children = FReflectionRegistry::GetDerivedClasses(UTestBase::StaticClass());
    FARO_EXPECT(Children.size() == 3); // Derived, EmptyDerived y Mixed.
    const std::vector<const UClass*> Direct = FReflectionRegistry::GetDerivedClasses(UTestBase::StaticClass(), false);
    FARO_EXPECT(Direct.size() == 2); // Derived y Mixed.

    // Desde un puntero a la base se llega a la clase real del objeto.
    UTestDerived Object;
    const UTestBase& AsBase = Object;
    FARO_EXPECT(&AsBase.GetClass() == &UTestDerived::StaticClass());
}

FARO_TEST(Reflection, EnumerateInheritedProperties)
{
    const std::vector<FString> Expected = {"Health", "Label", "bIsVisible", "Id", "Velocity", "Difficulty", "Stats", "Tag"};
    FARO_EXPECT(GetPropertyNames(UTestDerived::StaticClass()) == Expected);
    FARO_EXPECT(UTestDerived::StaticClass().GetOwnProperties().size() == 4);
    FARO_EXPECT(UTestBase::StaticClass().GetOwnProperties().size() == 4);
    FARO_EXPECT(UTestEmptyDerived::StaticClass().GetOwnProperties().empty());
    FARO_EXPECT(GetPropertyNames(UTestEmptyDerived::StaticClass()) == Expected);
    FARO_EXPECT(UTestDerived::StaticClass().FindProperty("NotReflected") == nullptr);

    const FProperty* Health = UTestEmptyDerived::StaticClass().FindProperty("Health");
    FARO_EXPECT(Health != nullptr && Health->GetOwner() == &UTestBase::StaticClass());
    FARO_EXPECT(Health != nullptr && Health->GetType() == EPropertyType::Float);

    const FProperty* Stats = UTestDerived::StaticClass().FindProperty("Stats");
    FARO_EXPECT(Stats != nullptr && Stats->GetType() == EPropertyType::Struct);
    FARO_EXPECT(Stats != nullptr && Stats->GetStructType() == &FTestStats::StaticStruct());

    const FProperty* Difficulty = UTestDerived::StaticClass().FindProperty("Difficulty");
    FARO_EXPECT(Difficulty != nullptr && Difficulty->GetEnumType() == &StaticEnum<ETestDifficulty>());

    // Funciones: Describe de la derivada oculta a la de la base en el listado.
    const std::vector<const FFunction*> Functions = UTestDerived::StaticClass().GetFunctions();
    FARO_EXPECT(Functions.size() == 4); // TakeDamage, Describe (derivada), SetTag, Sum.
    const FFunction* Describe = UTestDerived::StaticClass().FindFunction("Describe");
    FARO_EXPECT(Describe != nullptr && Describe->GetOwner() == &UTestDerived::StaticClass());
    const FFunction* Sum = UTestDerived::StaticClass().FindFunction("Sum");
    FARO_EXPECT(Sum != nullptr && Sum->IsConst() && Sum->HasReturnValue() && Sum->GetParameterCount() == 2);
    FARO_EXPECT(Sum != nullptr && Sum->GetParameterTypes()[1] == EPropertyType::Int64);
}

FARO_TEST(Reflection, AccessibilityMetadata)
{
    FTextLocalization::SetCurrentCulture("es");
    const FProperty* Health = UTestBase::StaticClass().FindProperty("Health");
    FARO_EXPECT(Health != nullptr);
    if (Health == nullptr)
    {
        return;
    }
    const FPropertyMeta& Meta = Health->GetMeta();
    FARO_EXPECT(Health->GetDisplayName().ToString() == "Vida");
    FARO_EXPECT(Health->GetTooltip().ToString() == "Puntos de vida actuales.");
    FARO_EXPECT(Meta.UnitsText.ToString() == "puntos");
    FARO_EXPECT(Meta.MinValue == 0.0 && Meta.MaxValue == 100.0 && Meta.StepValue == 1.0);
    FARO_EXPECT(Health->GetCategory() == FName("Salud"));
    FARO_EXPECT(!Health->IsReadOnly());

    // Sin DisplayName: se deriva del identificador (y se quita la b de los booleanos).
    const FProperty* Visible = UTestBase::StaticClass().FindProperty("bIsVisible");
    FARO_EXPECT(Visible != nullptr && Visible->GetDisplayName().ToString() == "Is Visible");
    FARO_EXPECT(UTestBase::StaticClass().FindProperty("Id")->IsReadOnly());
    FARO_EXPECT(MakeDisplayNameFromIdentifier("MaxWalkSpeed", false) == "Max Walk Speed");
    FARO_EXPECT(MakeDisplayNameFromIdentifier("HTTPServer2", false) == "HTTP Server 2");

    const FFunction* TakeDamage = UTestBase::StaticClass().FindFunction("TakeDamage");
    FARO_EXPECT(TakeDamage != nullptr && TakeDamage->GetParameterDisplayName(0).ToString() == "Amount");
    FARO_EXPECT(TakeDamage != nullptr && TakeDamage->GetDisplayName().ToString() == "Take Damage");

    // Enumeraciones: valores implícitos y explícitos como en C++, con nombre legible.
    const UEnum& Difficulty = StaticEnum<ETestDifficulty>();
    FARO_EXPECT(Difficulty.Num() == 4);
    FARO_EXPECT(Difficulty.GetEntries()[2].Value == 5 && Difficulty.GetEntries()[3].Value == 6);
    FARO_EXPECT(Difficulty.GetNameByValue(5) == FName("Hard"));
    FARO_EXPECT(Difficulty.GetNameByValue(2).IsNone());
    FARO_EXPECT(Difficulty.FindIndexByName("Nightmare") == 3);
    FARO_EXPECT(Difficulty.GetEntryDisplayName(3).ToString() == "Nightmare");

    // Con las tablas del motor, la categoría y los mensajes se traducen.
    const std::filesystem::path Content = FPaths::FindEngineContentDir();
    FARO_EXPECT(FTextLocalization::LoadCulturesFromDirectory(Content / L"Localization") >= 2);
    FTextLocalization::SetCurrentCulture("en");
    FARO_EXPECT(Health->GetCategoryDisplayName().ToString() == "Health");
    FARO_EXPECT(GetResultDescription(EReflectionResult::ReadOnly).ToString() == "The property is read-only.");
    FARO_EXPECT(GetPropertyTypeDisplayName(EPropertyType::Float).ToString() == "decimal number");
    FTextLocalization::SetCurrentCulture("es");
    FARO_EXPECT(Health->GetCategoryDisplayName().ToString() == "Salud");
}

FARO_TEST(Reflection, ReadAndWriteValues)
{
    UTestDerived Object;
    // Se trabaja a través de una referencia a la base: la reflexión ve la clase real.
    const FObjectRef Ref = FObjectRef::From(static_cast<UTestBase&>(Object));
    FARO_EXPECT(Ref.GetType() == &UTestDerived::StaticClass());

    FValue Value;
    FARO_EXPECT(Ref.GetPropertyValue("Health", Value) == EReflectionResult::Ok);
    FARO_EXPECT(HoldsValue(Value, 100.0f));

    FARO_EXPECT(Ref.SetPropertyValue("Health", FValue(50.0f)) == EReflectionResult::Ok);
    FARO_EXPECT(Object.Health == 50.0f);
    FARO_EXPECT(Ref.SetPropertyValue("Health", FValue(int32(25))) == EReflectionResult::Ok); // Entero → float.
    FARO_EXPECT(Object.Health == 25.0f);
    FARO_EXPECT(Ref.SetPropertyValue("Health", FValue(150.0)) == EReflectionResult::Clamped);
    FARO_EXPECT(Object.Health == 100.0f);
    FARO_EXPECT(Ref.SetPropertyValue("Health", FValue(FString("mucho"))) == EReflectionResult::TypeMismatch);
    FARO_EXPECT(Ref.SetPropertyValue("Id", FValue(int32(1))) == EReflectionResult::ReadOnly);
    FARO_EXPECT(Object.Id == 7);
    FARO_EXPECT(Ref.SetPropertyValue("NoExiste", FValue(true)) == EReflectionResult::NotFound);

    FARO_EXPECT(Ref.SetPropertyValue("Label", FValue(FString(u8"Héroe"))) == EReflectionResult::Ok);
    FARO_EXPECT(Object.Label == FString(u8"Héroe"));
    FARO_EXPECT(Ref.SetPropertyValue("bIsVisible", FValue(false)) == EReflectionResult::Ok);
    FARO_EXPECT(!Object.bIsVisible);
    FARO_EXPECT(Ref.SetPropertyValue("Velocity", FValue(FVector3(1.0f, 2.0f, 3.0f))) == EReflectionResult::Ok);
    FARO_EXPECT(Object.Velocity == FVector3(1.0f, 2.0f, 3.0f));
    FARO_EXPECT(Ref.SetPropertyValue("Tag", FValue(FName("Enemigo"))) == EReflectionResult::Ok);
    FARO_EXPECT(Object.Tag == FName("Enemigo"));

    // Enumeraciones: viajan como int64 y solo se aceptan valores existentes.
    FARO_EXPECT(Ref.GetPropertyValue("Difficulty", Value) == EReflectionResult::Ok);
    FARO_EXPECT(HoldsValue(Value, int64(1)));
    FARO_EXPECT(Ref.SetPropertyValue("Difficulty", FValue(int64(5))) == EReflectionResult::Ok);
    FARO_EXPECT(Object.Difficulty == ETestDifficulty::Hard);
    FARO_EXPECT(Ref.SetPropertyValue("Difficulty", FValue(int64(3))) == EReflectionResult::TypeMismatch);
    FARO_EXPECT(Object.Difficulty == ETestDifficulty::Hard);

    // Struct anidado: se navega con GetStructProperty.
    const FObjectRef Stats = Ref.GetStructProperty("Stats");
    FARO_EXPECT(Stats.IsValid() && Stats.GetType() == &FTestStats::StaticStruct());
    FARO_EXPECT(Stats.SetPropertyValue("Strength", FValue(int32(42))) == EReflectionResult::Ok);
    FARO_EXPECT(Object.Stats.Strength == 42);
    FARO_EXPECT(Stats.SetPropertyValue("Agility", FValue(-1.0f)) == EReflectionResult::Clamped);
    FARO_EXPECT(Object.Stats.Agility == 0.0f);
    FARO_EXPECT(!Ref.GetStructProperty("Health").IsValid());

    FARO_EXPECT(ValueToString(FValue(FVector3(1.0f, 2.5f, 0.0f))) == "X 1, Y 2.5, Z 0");
}

FARO_TEST(Reflection, InvokeFunctions)
{
    UTestDerived Object;
    const FObjectRef Ref = FObjectRef::From(Object);

    FValue Result;
    FARO_EXPECT(Ref.Invoke("TakeDamage", {FValue(30.0f)}, &Result) == EReflectionResult::Ok);
    FARO_EXPECT(HoldsValue(Result, 70.0f));
    FARO_EXPECT(Object.Health == 70.0f);

    // La función virtual se resuelve en la clase real.
    FARO_EXPECT(Ref.Invoke("Describe", {}, &Result) == EReflectionResult::Ok);
    FARO_EXPECT(HoldsValue(Result, FString("Derivada")));
    UTestBase Base;
    FARO_EXPECT(FObjectRef::From(Base).Invoke("Describe", {}, &Result) == EReflectionResult::Ok);
    FARO_EXPECT(HoldsValue(Result, FString("Base")));

    FARO_EXPECT(Ref.Invoke("Sum", {FValue(int32(2)), FValue(int64(40))}, &Result) == EReflectionResult::Ok);
    FARO_EXPECT(HoldsValue(Result, int64(42)));

    FARO_EXPECT(Ref.Invoke("SetTag", {FValue(FName("Jefe"))}, &Result) == EReflectionResult::Ok);
    FARO_EXPECT(Object.Tag == FName("Jefe"));
    FARO_EXPECT(std::holds_alternative<std::monostate>(Result)); // Función void.

    FARO_EXPECT(Ref.Invoke("Sum", {FValue(int32(2))}) == EReflectionResult::WrongArgumentCount);
    FARO_EXPECT(Ref.Invoke("TakeDamage", {FValue(FString("mucho"))}) == EReflectionResult::TypeMismatch);
    FARO_EXPECT(Ref.Invoke("Sum", {FValue(int32(1)), FValue(2.5)}) == EReflectionResult::TypeMismatch); // 2,5 no es entero.
    FARO_EXPECT(Ref.Invoke("NoExiste") == EReflectionResult::NotFound);
    FARO_EXPECT(Object.Health == 70.0f);
}

FARO_TEST(Reflection, MultipleInheritancePointerAdjustment)
{
    UTestMixed Object;
    UTestBase& AsBase = Object;
    // La parte UTestBase está desplazada respecto al inicio del objeto.
    FARO_EXPECT(static_cast<void*>(&AsBase) != static_cast<void*>(&Object));

    const FObjectRef Ref = FObjectRef::From(AsBase);
    FARO_EXPECT(Ref.GetInstance() == static_cast<void*>(&Object));
    FARO_EXPECT(Ref.SetPropertyValue("Health", FValue(12.0f)) == EReflectionResult::Ok);
    FARO_EXPECT(Object.Health == 12.0f);
    FARO_EXPECT(Ref.SetPropertyValue("Extra", FValue(int32(9))) == EReflectionResult::Ok);
    FARO_EXPECT(Object.Extra == 9);
    FARO_EXPECT(Object.Padding[0] == 1.0 && Object.Padding[3] == 4.0); // Nada se escribió fuera de sitio.
    FARO_EXPECT(Ref.Invoke("TakeDamage", {FValue(2.0f)}) == EReflectionResult::Ok);
    FARO_EXPECT(Object.Health == 10.0f);
}
