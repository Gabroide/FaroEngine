// TextTests.cpp — pruebas de FText y de las tablas de localización.
#include <algorithm>

#include "Paths.h"
#include "String/Text.h"
#include "String/TextLocalization.h"
#include "TestFramework.h"

using namespace Faro;

namespace
{
    // Deja el idioma como estaba aunque la prueba falle a mitad.
    struct FCultureGuard
    {
        FString Previous = FTextLocalization::GetCurrentCulture();
        ~FCultureGuard() { FTextLocalization::SetCurrentCulture(Previous); }
    };
}

FARO_TEST(Text, TranslationAndFallback)
{
    FCultureGuard Guard;
    FARO_EXPECT(FTextLocalization::LoadCultureFromJson("prueba-es", R"({ "Pruebas": { "Saludo": "Hola" } })"));
    FARO_EXPECT(FTextLocalization::LoadCultureFromJson("prueba-en", R"({ "Pruebas": { "Saludo": "Hello" } })"));

    const FText Greeting = FARO_TEXT("Pruebas", "Saludo", "Hola (fuente)");
    const FText Missing = FARO_TEXT("Pruebas", "NoTraducido", "Solo en el código");
    const FText Invariant = FText::AsCultureInvariant("Faro");

    FTextLocalization::SetCurrentCulture("prueba-es");
    FARO_EXPECT(Greeting.ToString() == "Hola");
    FTextLocalization::SetCurrentCulture("PRUEBA-EN"); // El código de idioma no distingue mayúsculas.
    FARO_EXPECT(Greeting.ToString() == "Hello");       // El mismo FText cambia con el idioma.
    FARO_EXPECT(Missing.ToString() == "Solo en el código");
    FARO_EXPECT(Invariant.ToString() == "Faro");
    FARO_EXPECT(Invariant.IsCultureInvariant() && !Greeting.IsCultureInvariant());
    FARO_EXPECT(FText().IsEmpty() && !Greeting.IsEmpty());
    FARO_EXPECT(std::format("{}", Greeting) == "Hello");

    FTextLocalization::SetCurrentCulture("idioma-sin-tabla");
    FARO_EXPECT(Greeting.ToString() == "Hola (fuente)");
}

FARO_TEST(Text, RevisionChangesWithCulture)
{
    FCultureGuard Guard;
    const uint64 Before = FTextLocalization::GetRevision();
    FTextLocalization::SetCurrentCulture("en");
    FARO_EXPECT(FTextLocalization::GetRevision() > Before);
}

FARO_TEST(Text, InvalidTablesAreRejected)
{
    FCultureGuard Guard;
    FARO_EXPECT(FTextLocalization::LoadCultureFromJson("prueba-mala", R"({ "Pruebas": { "Saludo": "Viejo" } })"));
    FString Error;
    // Un valor que no es texto: se rechaza y la tabla anterior sigue intacta.
    FARO_EXPECT(!FTextLocalization::LoadCultureFromJson("prueba-mala", R"({ "Pruebas": { "Saludo": 5 } })", &Error));
    FARO_EXPECT(Error.Contains("Saludo"));
    FARO_EXPECT(!FTextLocalization::LoadCultureFromJson("prueba-mala", "{ roto", &Error));
    FARO_EXPECT(Error.Contains("línea 1"));
    FTextLocalization::SetCurrentCulture("prueba-mala");
    FARO_EXPECT(FARO_TEXT("Pruebas", "Saludo", "").ToString() == "Viejo");
}

FARO_TEST(Text, EngineTablesFromContent)
{
    FCultureGuard Guard;
    const std::filesystem::path Content = FPaths::FindEngineContentDir();
    FARO_EXPECT(!Content.empty());
    FARO_EXPECT(FTextLocalization::LoadCulturesFromDirectory(Content / L"Localization") >= 2);

    const std::vector<FString> Cultures = FTextLocalization::GetAvailableCultures();
    FARO_EXPECT(std::find(Cultures.begin(), Cultures.end(), FString("es")) != Cultures.end());
    FARO_EXPECT(std::find(Cultures.begin(), Cultures.end(), FString("en")) != Cultures.end());

    const FText Category = FARO_TEXT("Categorias", "Estadisticas", "Estadisticas");
    FTextLocalization::SetCurrentCulture("es");
    FARO_EXPECT(Category.ToString() == FString(u8"Estadísticas"));
    FTextLocalization::SetCurrentCulture("en");
    FARO_EXPECT(Category.ToString() == "Stats");
}
