// StringTests.cpp — pruebas de FString, FName y del lector JSON.
#include "Json/Json.h"
#include "String/FaroString.h"
#include "String/Name.h"
#include "TestFramework.h"

using namespace Faro;

FARO_TEST(String, BasicOperations)
{
    FString Text = "Hola";
    Text += FString(", mundo");
    FARO_EXPECT(Text == "Hola, mundo");
    FARO_EXPECT(Text.Len() == 11);
    FARO_EXPECT(Text.Find("mundo") == 6);
    FARO_EXPECT(Text.Find("adiós") == INDEX_NONE);
    FARO_EXPECT(Text.StartsWith("Hola") && Text.EndsWith("mundo"));
    FARO_EXPECT(Text.Left(4) == "Hola");
    FARO_EXPECT(Text.Right(5) == "mundo");
    FARO_EXPECT(Text.Mid(6, 3) == "mun");
    FARO_EXPECT(FString("  espacios \t\n").TrimStartAndEnd() == "espacios");
    FARO_EXPECT(FString("a-b-c").Replace("-", "+") == "a+b+c");
    FARO_EXPECT(FString("uno,dos,,tres").Split(",").size() == 4);
    FARO_EXPECT(FString("uno,dos,,tres").Split(",", true).size() == 3);
    FARO_EXPECT(FString::Join({"a", "b", "c"}, ", ") == "a, b, c");
    FARO_EXPECT(FString::Printf("{} vidas, {:.1f} %", 3, 99.5) == "3 vidas, 99.5 %");
    FARO_EXPECT(std::format("[{}]", FString("dentro")) == "[dentro]");
    FARO_EXPECT(FString("abc") < FString("abd"));
}

FARO_TEST(String, Utf8AndUtf16)
{
    // "año" + un emoji fuera del plano básico (necesita par sustituto en UTF-16).
    const FString Text(u8"año 😀");
    FARO_EXPECT(Text.Len() == 9);       // a(1) ñ(2) o(1) espacio(1) emoji(4)
    FARO_EXPECT(Text.CharCount() == 5); // a ñ o espacio emoji
    const std::wstring Wide = Text.ToWide();
    FARO_EXPECT(Wide.size() == 6);      // el emoji ocupa dos unidades UTF-16
    FARO_EXPECT(Wide[1] == L'ñ');
    FARO_EXPECT(FString::FromWide(Wide) == Text);

    // UTF-8 inválido: se sustituye por U+FFFD en vez de fallar.
    const FString Broken("a\xFF" "b");
    FARO_EXPECT(Broken.ToWide() == L"a�b");
}

FARO_TEST(String, UnicodeCase)
{
    FARO_EXPECT(FString(u8"ÁRBOL Ñandú").ToLower() == FString(u8"árbol ñandú"));
    FARO_EXPECT(FString(u8"canción").ToUpper() == FString(u8"CANCIÓN"));
    FARO_EXPECT(FString(u8"Árbol").EqualsIgnoreCase(FString(u8"áRBOL")));
    FARO_EXPECT(FString("Health").EqualsIgnoreCase("HEALTH"));
    FARO_EXPECT(!FString("Health").EqualsIgnoreCase("Healt"));
}

FARO_TEST(String, NumberParsing)
{
    int64 Integer = 0;
    double Number = 0.0;
    FARO_EXPECT(FString(" 42 ").ToInt64(Integer) && Integer == 42);
    FARO_EXPECT(FString("-7").ToInt64(Integer) && Integer == -7);
    FARO_EXPECT(!FString("12abc").ToInt64(Integer));
    FARO_EXPECT(!FString("").ToInt64(Integer));
    FARO_EXPECT(FString("2.5").ToDouble(Number) && Number == 2.5);
    FARO_EXPECT(!FString("2,5").ToDouble(Number)); // Formato invariante: punto decimal.
}

FARO_TEST(Name, InterningAndCase)
{
    const FName A("PruebaNombreUnico");
    const FName B("pruebanombreunico");
    const FName C(FString("OtroNombre"));
    FARO_EXPECT(A == B);                         // No distingue mayúsculas.
    FARO_EXPECT(A.GetIndex() == B.GetIndex());
    FARO_EXPECT(A != C);
    FARO_EXPECT(A.ToString() == "PruebaNombreUnico"); // Se conserva la primera forma vista.
    FARO_EXPECT(FName().IsNone());
    FARO_EXPECT(FName("").IsNone());
    FARO_EXPECT(FName("None").IsNone());
    FARO_EXPECT(FName::Find("NombreQueNadieHaCreadoNunca").IsNone());
    FARO_EXPECT(FName::Find("PRUEBANOMBREUNICO") == A);
    FARO_EXPECT(std::format("{}", A) == "PruebaNombreUnico");
}

FARO_TEST(Json, ParseValidDocument)
{
    FJsonValue Root;
    FString Error;
    const bool bParsed = FJsonValue::Parse(
        R"({ "texto": "a\"bñ😀", "numero": -1.5e2, "lista": [1, true, null], "vacio": {} })", Root, &Error);
    FARO_EXPECT(bParsed);
    FARO_EXPECT(Error.IsEmpty());
    FARO_EXPECT(Root.IsObject() && Root.Num() == 4);
    const FJsonValue* Text = Root.Find("texto");
    FARO_EXPECT(Text != nullptr && Text->AsString() == FString(u8"a\"bñ😀"));
    const FJsonValue* Number = Root.Find("numero");
    FARO_EXPECT(Number != nullptr && Number->AsNumber() == -150.0);
    const FJsonValue* List = Root.Find("lista");
    FARO_EXPECT(List != nullptr && List->IsArray() && List->Num() == 3);
    if (List != nullptr && List->Num() == 3)
    {
        FARO_EXPECT(List->GetChild(1).AsBool());
        FARO_EXPECT(List->GetChild(2).IsNull());
    }
    FARO_EXPECT(Root.Find("noexiste") == nullptr);
}

FARO_TEST(Json, ReadableErrors)
{
    FJsonValue Root;
    FString Error;
    FARO_EXPECT(!FJsonValue::Parse("{\n  \"a\": 1\n  \"b\": 2\n}", Root, &Error));
    // La frase dice dónde está el fallo en palabras, para leerla con un lector de pantalla.
    FARO_EXPECT(Error.Contains("línea 3"));
    FARO_EXPECT(Error.Contains("se esperaba una coma"));

    FARO_EXPECT(!FJsonValue::Parse("[1, 2", Root, &Error));
    FARO_EXPECT(!FJsonValue::Parse("\"sin cerrar", Root, &Error));
    FARO_EXPECT(Error.Contains("comilla de cierre"));
    FARO_EXPECT(!FJsonValue::Parse("{} basura", Root, &Error));
}
