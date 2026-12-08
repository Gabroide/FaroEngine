// SerializationTests.cpp — ida y vuelta JSON y binaria de objetos reflejados (structs anidados,
// listas, enumeraciones, herencia), errores legibles y sistema de archivos virtual.
#include <filesystem>

#include "FileSystem/VirtualFileSystem.h"
#include "Reflection/Reflection.h"
#include "Serialization/Serialization.h"
#include "TestFramework.h"

using namespace Faro;

namespace SerializationTestTypes
{
    // Base int16 con un valor negativo: comprueba tamaño y signo de la enumeración.
    FARO_ENUM(ESerElement, int16, Fire = -1, Water, Earth = 10);

    struct FSerItem
    {
        FARO_STRUCT(FSerItem)
        FARO_PROPERTY("Objeto", FString, Name);
        FARO_PROPERTY("Objeto", int32, Count) = 1;
        FARO_PROPERTY("Objeto", ESerElement, Element) = ESerElement::Water;
        FARO_PROPERTY("Objeto", TArray<float>, Weights);

        bool operator==(const FSerItem&) const = default;
    };

    struct FSerStats
    {
        FARO_STRUCT(FSerStats)
        FARO_PROPERTY("Estadisticas", int32, Level) = 1;
        FARO_PROPERTY("Estadisticas", FVector3, Home);
        FARO_PROPERTY("Estadisticas", FSerItem, BestItem); // struct dentro de struct dentro de clase

        bool operator==(const FSerStats&) const = default;
    };

    class USerBase
    {
        FARO_CLASS(USerBase)
    public:
        virtual ~USerBase() = default;
        FARO_PROPERTY("General", int32, Id, .ReadOnly()) = 0; // solo lectura: debe cargarse igual
        FARO_PROPERTY("General", float, Health, .Range(0.0, 100.0)) = 100.0f;

        bool operator==(const USerBase&) const = default;
    };

    class USerCharacter : public USerBase
    {
        FARO_CLASS(USerCharacter, USerBase)
    public:
        FARO_PROPERTY("General", bool, bIsHero) = false;
        FARO_PROPERTY("General", int64, BigNumber) = 0;
        FARO_PROPERTY("General", double, Precise) = 0.0;
        FARO_PROPERTY("General", FString, Title);
        FARO_PROPERTY("General", FName, Tag);
        FARO_PROPERTY("General", FText, LocalizedName);
        FARO_PROPERTY("General", FText, Note);
        FARO_PROPERTY("Transformacion", FRotator, Facing);
        FARO_PROPERTY("Aspecto", FLinearColor, Tint);
        FARO_PROPERTY("General", ESerElement, Affinity) = ESerElement::Water;
        FARO_PROPERTY("Estadisticas", FSerStats, Stats);
        FARO_PROPERTY("Inventario", TArray<FSerItem>, Items);
        FARO_PROPERTY("Inventario", TArray<ESerElement>, Resistances);
        FARO_PROPERTY("Inventario", TArray<FString>, Labels);
        FARO_PROPERTY("Inventario", TArray<TArray<int32>>, Grid);

        bool operator==(const USerCharacter&) const = default;
    };

    USerCharacter MakeFilledCharacter()
    {
        USerCharacter Character;
        Character.Id = 42;
        Character.Health = 73.25f;
        Character.bIsHero = true;
        Character.BigNumber = (int64{1} << 60) + 1; // no cabe exacto en un double
        Character.Precise = 0.1 + 0.2;
        Character.Title = "Caballero «Ñandú» con \"comillas\", barra \\ y\nsalto de línea";
        Character.Tag = "Jugador";
        Character.LocalizedName = FText::FromKey("Personajes", "Heroe", "Héroe");
        Character.Note = FText::AsCultureInvariant("Nota sin traducir");
        Character.Facing = FRotator(10.0f, -90.5f, 0.125f);
        Character.Tint = FLinearColor(0.1f, 0.2f, 0.3f, 0.4f);
        Character.Affinity = ESerElement::Fire;
        Character.Stats.Level = 7;
        Character.Stats.Home = FVector3(1.5f, -2.0f, 1.0e-7f);
        Character.Stats.BestItem.Name = "Espada";
        Character.Stats.BestItem.Count = 1;
        Character.Stats.BestItem.Element = ESerElement::Earth;
        Character.Stats.BestItem.Weights = {3.14159f, 2.0f};

        FSerItem Potion;
        Potion.Name = "Poción";
        Potion.Count = 5;
        Potion.Element = ESerElement::Water;
        FSerItem Rock;
        Rock.Name = "Piedra";
        Rock.Count = -3;
        Rock.Element = ESerElement::Earth;
        Rock.Weights = {1.0f, 0.333333f, 1.0e10f};
        Character.Items = {Potion, Rock};
        Character.Resistances = {ESerElement::Fire, ESerElement::Earth, ESerElement::Fire};
        Character.Labels = {"uno", "", "tres"};
        Character.Grid = {{1, 2, 3}, {}, {-4}};
        return Character;
    }
}

using namespace SerializationTestTypes;

FARO_IMPLEMENT_CLASS(USerBase);
FARO_IMPLEMENT_CLASS(USerCharacter);
FARO_IMPLEMENT_STRUCT(FSerStats);
FARO_IMPLEMENT_STRUCT(FSerItem);
FARO_IMPLEMENT_ENUM(ESerElement);

FARO_TEST(Serialization, ArrayReflection)
{
    const FProperty* const Items = USerCharacter::StaticClass().FindProperty("Items");
    FARO_EXPECT(Items != nullptr);
    FARO_EXPECT(Items->GetType() == EPropertyType::Array);
    FARO_EXPECT(Items->GetInner() != nullptr && Items->GetInner()->GetType() == EPropertyType::Struct);
    FARO_EXPECT(Items->GetInner()->GetStructType() == &FSerItem::StaticStruct());

    USerCharacter Character = MakeFilledCharacter();
    void* const ArrayPtr = Items->GetValuePtr(&Character);
    FARO_EXPECT(Items->GetArrayNum(ArrayPtr) == 2);
    Items->ResizeArray(ArrayPtr, 3);
    FARO_EXPECT(Character.Items.size() == 3);

    // Los elementos se leen y escriben con la propiedad interior, como una variable suelta.
    const FProperty* const Resistances = USerCharacter::StaticClass().FindProperty("Resistances");
    void* const Element = Resistances->GetArrayElementPtr(Resistances->GetValuePtr(&Character), 1);
    FARO_EXPECT(Succeeded(Resistances->GetInner()->SetValue(Element, FValue(int64{-1}))));
    FARO_EXPECT(Character.Resistances[1] == ESerElement::Fire);
    FARO_EXPECT(Resistances->GetInner()->SetValue(Element, FValue(int64{3})) == EReflectionResult::TypeMismatch);

    const FProperty* const Grid = USerCharacter::StaticClass().FindProperty("Grid");
    FARO_EXPECT(Grid->GetInner()->GetType() == EPropertyType::Array);
    FARO_EXPECT(Grid->GetInner()->GetInner()->GetType() == EPropertyType::Int32);
}

FARO_TEST(Serialization, JsonRoundTrip)
{
    const USerCharacter Original = MakeFilledCharacter();
    const FString Json = FJsonSerializer::ToString(Original);

    // Legible: enumeraciones por nombre, tipo en la raíz, sangría de 4 espacios.
    FARO_EXPECT(Json.View().find("\"$Type\": \"USerCharacter\"") != std::string_view::npos);
    FARO_EXPECT(Json.View().find("\"Affinity\": \"Fire\"") != std::string_view::npos);
    FARO_EXPECT(Json.View().find("\n    \"Health\": 73.25") != std::string_view::npos);
    FARO_EXPECT(Json.View().find("\"BigNumber\": \"1152921504606846977\"") != std::string_view::npos);

    USerCharacter Loaded;
    FString Error;
    FARO_EXPECT(FJsonSerializer::FromString(Json.View(), Loaded, &Error));
    FARO_EXPECT(Error.IsEmpty());
    FARO_EXPECT(Loaded == Original);

    // También en una sola línea.
    USerCharacter Compact;
    FARO_EXPECT(FJsonSerializer::FromString(FJsonSerializer::ToString(Original, false).View(), Compact));
    FARO_EXPECT(Compact == Original);
}

FARO_TEST(Serialization, JsonTolerantAndErrors)
{
    // Campos que faltan: conservan su valor. Campos que sobran: se ignoran.
    USerCharacter Partial;
    FARO_EXPECT(FJsonSerializer::FromString(R"({"Health": 50, "Desconocido": [1, 2], "Stats": {"Level": 3}})", Partial));
    FARO_EXPECT(Partial.Health == 50.0f);
    FARO_EXPECT(Partial.Stats.Level == 3);
    FARO_EXPECT(Partial.Stats.BestItem.Count == 1);

    // Error con la ruta completa de la propiedad.
    USerCharacter Bad;
    FString Error;
    FARO_EXPECT(!FJsonSerializer::FromString(R"({"Items": [{"Count": 2}, {"Count": "dos"}]})", Bad, &Error));
    FARO_EXPECT(Error.View().find("Items[1].Count") != std::string_view::npos);

    FARO_EXPECT(!FJsonSerializer::FromString(R"({"Affinity": "Aire"})", Bad, &Error));
    FARO_EXPECT(Error.View().find("Aire") != std::string_view::npos);

    FARO_EXPECT(!FJsonSerializer::FromString(R"({"Count": 1.5})", Bad.Stats.BestItem, &Error));

    FARO_EXPECT(!FJsonSerializer::FromString(R"({"$Type": "FSerItem"})", Bad, &Error));
    FARO_EXPECT(Error.View().find("FSerItem") != std::string_view::npos);
}

FARO_TEST(Serialization, BinaryRoundTrip)
{
    const USerCharacter Original = MakeFilledCharacter();
    const std::vector<uint8> Data = FBinarySerializer::Save(Original, 3);
    FARO_EXPECT(Data.size() > 16);
    FARO_EXPECT(Data[0] == 'F' && Data[1] == 'A' && Data[2] == 'R' && Data[3] == 'B');

    USerCharacter Loaded;
    uint32 ContentVersion = 0;
    FString Error;
    FARO_EXPECT(FBinarySerializer::Load(Data, Loaded, &ContentVersion, &Error));
    FARO_EXPECT(Error.IsEmpty());
    FARO_EXPECT(ContentVersion == 3);
    FARO_EXPECT(Loaded == Original);

    // Binario y JSON dan el mismo objeto.
    USerCharacter FromJson;
    FARO_EXPECT(FJsonSerializer::FromString(FJsonSerializer::ToString(Loaded).View(), FromJson));
    FARO_EXPECT(FromJson == Original);
}

FARO_TEST(Serialization, BinaryErrors)
{
    const std::vector<uint8> Data = FBinarySerializer::Save(MakeFilledCharacter());
    USerCharacter Target;
    FString Error;

    // Truncado en cualquier punto: falla sin colgarse ni leer fuera del búfer.
    for (size_t Size = 0; Size < Data.size(); Size += 7)
    {
        FARO_EXPECT(!FBinarySerializer::Load(std::span(Data.data(), Size), Target, nullptr, &Error));
    }

    std::vector<uint8> WrongMagic = Data;
    WrongMagic[0] = 'X';
    FARO_EXPECT(!FBinarySerializer::Load(WrongMagic, Target, nullptr, &Error));
    FARO_EXPECT(Error.View().find("Faro") != std::string_view::npos);

    std::vector<uint8> Future = Data;
    Future[4] = 99; // FormatVersion
    FARO_EXPECT(!FBinarySerializer::Load(Future, Target, nullptr, &Error));

    FSerItem WrongType;
    FARO_EXPECT(!FBinarySerializer::Load(Data, WrongType, nullptr, &Error));
}

FARO_TEST(Serialization, VirtualFileSystem)
{
    const std::filesystem::path Root = std::filesystem::temp_directory_path() / "FaroVfsTest";
    std::error_code Ignored;
    std::filesystem::remove_all(Root, Ignored);

    FVirtualFileSystem FileSystem;
    FARO_EXPECT(FileSystem.Mount("/Game", Root));
    FARO_EXPECT(FileSystem.IsMounted("/game"));
    FARO_EXPECT(!FileSystem.Mount("/Dos Palabras", Root));

    // Resolución: sin distinguir mayúsculas en el montaje, "\" aceptada, ".." y unidades rechazadas.
    FARO_EXPECT(FileSystem.Resolve("/Game/Personajes/Heroe.json") == Root / "Personajes" / "Heroe.json");
    FARO_EXPECT(FileSystem.Resolve("/GAME\\Personajes\\Heroe.json") == Root / "Personajes" / "Heroe.json");
    FARO_EXPECT(!FileSystem.Resolve("/Game/../secreto.txt").has_value());
    FARO_EXPECT(!FileSystem.Resolve("/Game/C:/Windows").has_value());
    FARO_EXPECT(!FileSystem.Resolve("/Otro/archivo.txt").has_value());
    FARO_EXPECT(!FileSystem.Resolve("Game/sin_barra.txt").has_value());

    // Escritura (crea carpetas) y lectura, en JSON y binario.
    const USerCharacter Original = MakeFilledCharacter();
    FARO_EXPECT(!FileSystem.Exists("/Game/Guardado/Heroe.json"));
    FARO_EXPECT(FileSystem.WriteTextFile("/Game/Guardado/Heroe.json", FJsonSerializer::ToString(Original).View()));
    FARO_EXPECT(FileSystem.WriteFile("/Game/Guardado/Heroe.bin", FBinarySerializer::Save(Original)));
    FARO_EXPECT(FileSystem.Exists("/Game/Guardado/Heroe.json"));

    FString Text;
    USerCharacter FromJson;
    FARO_EXPECT(FileSystem.ReadTextFile("/Game/Guardado/Heroe.json", Text));
    FARO_EXPECT(FJsonSerializer::FromString(Text.View(), FromJson));
    FARO_EXPECT(FromJson == Original);

    std::vector<uint8> Bytes;
    USerCharacter FromBinary;
    FARO_EXPECT(FileSystem.ReadFile("/Game/Guardado/Heroe.bin", Bytes));
    FARO_EXPECT(FBinarySerializer::Load(Bytes, FromBinary));
    FARO_EXPECT(FromBinary == Original);

    FARO_EXPECT(FileSystem.Unmount("/Game"));
    FARO_EXPECT(!FileSystem.Exists("/Game/Guardado/Heroe.json"));
    std::filesystem::remove_all(Root, Ignored);

    // La instancia global monta /Engine en Content (donde están las tablas de localización).
    FARO_EXPECT(FVirtualFileSystem::Get().Exists("/Engine/Localization/es.json"));
}
