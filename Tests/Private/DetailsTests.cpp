// DetailsTests.cpp — panel Detalles (07A): filas generadas por reflexión, nombres accesibles,
// edición con unidades y límites, valores de serie, búsqueda, listas y textos de color.
#include <filesystem>
#include <set>
#include <string>

#include "Components/CharacterMovementComponent.h"
#include "Components/LightComponent.h"
#include "Components/SpringArmComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Details/ColorText.h"
#include "Details/DetailsModel.h"
#include "GameFramework/Character.h"
#include "GameFramework/World.h"
#include "GameplayTags/GameplayTags.h"
#include "Object/GarbageCollector.h"
#include "Paths.h"
#include "String/TextLocalization.h"
#include "TestFramework.h"
#include "UI/ControlWidgets.h"

using namespace Faro;
using namespace Faro::Editor;

namespace DetailsTestTypes
{
    // Un actor con todo lo que las clases del motor aún no usan: estructuras, listas, texto
    // traducible, enteros de 64 bits y solo lectura.
    class ADetailsTestActor : public AActor
    {
        FARO_CLASS(ADetailsTestActor, AActor)
    public:
        FARO_PROPERTY("Prueba", FGameplayTagContainer, Tags);
        FARO_PROPERTY("Prueba", TArray<int32>, Numbers) = {1, 2};
        FARO_PROPERTY("Prueba", FText, Caption);
        FARO_PROPERTY("Prueba", FName, Alias);
        FARO_PROPERTY("Prueba", int64, Big) = 0;
        FARO_PROPERTY("Prueba", int32, Level, .Range(1, 10).Step(2)) = 3;
        FARO_PROPERTY("Prueba", double, Precise) = 0.5;
        FARO_PROPERTY("Prueba", FString, Serial, .ReadOnly()) = "A1";
    };
    FARO_IMPLEMENT_CLASS(ADetailsTestActor);

    struct FScene
    {
        FScene()
        {
            FTextLocalization::LoadCulturesFromDirectory(FPaths::FindEngineContentDir() / L"Localization");
            FTextLocalization::SetCurrentCulture("es");
            World = UWorld::CreateWorld("MundoDetalles");
        }
        ~FScene()
        {
            World->DestroyWorld();
            CollectGarbage();
        }
        UWorld* World = nullptr;
    };

    const FDetailsRow* FindRow(const FDetailsModel& Model, std::string_view Name, std::string_view CategoryPart = {})
    {
        for (const FDetailsRow& Row : Model.GetRows())
        {
            if (Row.Name.View() == Name && Model.GetCategories()[static_cast<size_t>(Row.Category)].Title.Contains(CategoryPart))
            {
                return &Row;
            }
        }
        return nullptr;
    }
}

using namespace DetailsTestTypes;

// Criterio de la etapa: todas las propiedades de los actores de 05 son editables y ninguna se
// queda sin nombre accesible.
FARO_TEST(Details, EveryPropertyOfEveryActorIsEditableAndNamed)
{
    FScene Scene;
    int32 ClassesChecked = 0;
    for (const UClass* Class : FReflectionRegistry::GetDerivedClasses(AActor::StaticClass()))
    {
        if (!Class->CanConstruct())
        {
            continue;
        }
        AActor* Actor = Cast<AActor>(Scene.World->SpawnActor(*Class));
        FARO_EXPECT(Actor != nullptr);
        if (Actor == nullptr)
        {
            continue;
        }
        // Además de los suyos, todos los tipos de componente del motor.
        for (const UClass* ComponentClass : FReflectionRegistry::GetDerivedClasses(UActorComponent::StaticClass()))
        {
            if (ComponentClass->CanConstruct() && ComponentClass->HasAccessibilityMetadata())
            {
                Actor->AddComponent(*ComponentClass);
            }
        }
        FDetailsModel Model;
        Model.SetActor(Actor);
        std::set<const FProperty*> Covered;
        for (const FDetailsRow& Row : Model.GetRows())
        {
            Covered.insert(Row.Path.front().Property);
            FARO_EXPECT(!Row.Name.TrimStartAndEnd().IsEmpty());
            FARO_EXPECT(!Model.GetCategories()[static_cast<size_t>(Row.Category)].Title.IsEmpty());
            FARO_EXPECT(Model.DescribeRow(Row).StartsWith(Row.Name.View()));
            // Escribir lo mismo que se lee funciona y no cambia nada: la fila llega de verdad al dato.
            FDetailsEditResult Result;
            switch (Row.Editor)
            {
            case EDetailsEditor::Checkbox: Result = Model.SetBool(Row, Model.GetBool(Row)); break;
            case EDetailsEditor::Choice: Result = Model.SetChoice(Row, Model.GetChoice(Row)); break;
            case EDetailsEditor::List: Result.bSuccess = true; break;
            default: Result = Model.SetFromText(Row, Model.GetValueText(Row)); break;
            }
            FARO_EXPECT(Result.bSuccess != Row.bReadOnly);
            FARO_EXPECT(!Result.bChanged);
        }
        const auto CheckCovered = [&Covered](const UObject& Object) {
            for (const FProperty* Property : Object.GetClass().GetProperties())
            {
                // Las de organización (nombre, carpeta…) se editan en el World Outliner.
                FARO_EXPECT(Covered.contains(Property) != Property->GetMeta().bHiddenInDetails);
            }
        };
        CheckCovered(*Actor);
        for (const UActorComponent* Component : Actor->GetComponents())
        {
            CheckCovered(*Component);
        }
        ++ClassesChecked;
    }
    FARO_EXPECT(ClassesChecked >= 8);
}

FARO_TEST(Details, EngineNamesAreTranslated)
{
    FScene Scene;
    const auto HasKey = [](const FString& Namespace, const FString& Key) {
        return FText::FromKey(Namespace, Key, "?").ToString() != "?";
    };
    for (const char* Culture : {"es", "en"})
    {
        FTextLocalization::SetCurrentCulture(Culture);
        for (const UClass* Class : FReflectionRegistry::GetAllClasses())
        {
            const bool bRelevant = Class->IsChildOf(AActor::StaticClass()) || Class->IsChildOf(UActorComponent::StaticClass()) ||
                                   Class->IsChildOf(UWidget::StaticClass());
            if (!bRelevant || !Class->HasAccessibilityMetadata())
            {
                continue; // clases de las pruebas
            }
            for (const FProperty& Property : Class->GetOwnProperties())
            {
                const bool bNamed = HasKey(Class->GetName().ToString(), Property.GetName().ToString());
                if (!bNamed)
                {
                    Tests::ReportFailure(__FILE__, __LINE__,
                                         std::format("Falta el nombre de {}.{} en la tabla {}", Class->GetName().ToString().View(),
                                                     Property.GetName().ToString().View(), Culture));
                }
                if (const UEnum* Enum = Property.GetEnumType())
                {
                    for (const UEnum::FEntry& Entry : Enum->GetEntries())
                    {
                        FARO_EXPECT(HasKey(Enum->GetName().ToString(), Entry.Name.ToString()));
                    }
                }
            }
        }
    }
    FTextLocalization::SetCurrentCulture("es");
}

FARO_TEST(Details, AnnouncesNameValueUnitAndRole)
{
    FScene Scene;
    AActor* Actor = Scene.World->SpawnActor<AActor>(FVector3(150.0f, 0.0f, 2.5f));
    FDetailsModel Model;
    Model.SetActor(Actor);
    const FDetailsRow* X = FindRow(Model, "Ubicación X");
    const FDetailsRow* Z = FindRow(Model, "Ubicación Z");
    FARO_EXPECT(X != nullptr && Z != nullptr);
    if (X == nullptr || Z == nullptr)
    {
        return;
    }
    FARO_EXPECT(Model.DescribeRow(*X) == "Ubicación X, 150 centímetros, cuadro de edición");
    FARO_EXPECT(Model.GetValueText(*Z) == "2,5 centímetros");
    FARO_EXPECT(Model.GetHelp(*X).Contains("Posición en centímetros."));
    FARO_EXPECT(Model.GetHelp(*X).Contains("0 centímetros")); // su valor de serie
    const FDetailsRow* Pitch = FindRow(Model, "Rotación, cabeceo");
    FARO_EXPECT(Pitch != nullptr && Model.GetValueText(*Pitch) == "0 grados");
}

FARO_TEST(Details, EditingLocationMovesTheActor)
{
    FScene Scene;
    AActor* Actor = Scene.World->SpawnActor<AActor>();
    Actor->AddComponent(UStaticMeshComponent::StaticClass(), "Malla");
    FDetailsModel Model;
    Model.SetActor(Actor);
    const FDetailsRow& Y = *FindRow(Model, "Ubicación Y");
    FDetailsEditResult Result = Model.SetFromText(Y, "200 cm");
    FARO_EXPECT(Result.bSuccess && Result.bChanged && !Result.bAdjusted);
    FARO_EXPECT(Result.Message == "Ubicación Y: 200 centímetros.");
    // No basta con la variable: la raíz, que es la que se dibuja, se ha movido.
    FARO_EXPECT(Actor->GetRootComponent()->GetComponentLocation().Equals(FVector3(0.0f, 200.0f, 0.0f)));
    // Y al revés: mover el componente raíz cambia la ubicación del actor.
    const FDetailsRow& RelativeX = *FindRow(Model, "Ubicación relativa X");
    FARO_EXPECT(Model.SetFromText(RelativeX, "-30").bSuccess);
    FARO_EXPECT(Actor->Location.Equals(FVector3(-30.0f, 200.0f, 0.0f)));

    FARO_EXPECT(Model.StepNumber(Y, 1.0).bSuccess && Model.GetValueText(Y) == "210 centímetros");
    FARO_EXPECT(Model.StepNumber(Y, -0.1).bSuccess && Model.GetValueText(Y) == "209 centímetros");

    // Guiñada por el diálogo de texto: pasa por cuaterniones y vuelve igual.
    const FDetailsRow& Yaw = *FindRow(Model, "Rotación, guiñada", "Transformación");
    FARO_EXPECT(Model.SetFromText(Yaw, "45°").bSuccess && Model.GetValueText(Yaw) == "45 grados");
}

FARO_TEST(Details, RejectsAndAdjustsValues)
{
    FScene Scene;
    AActor* Actor = Scene.World->SpawnActor<AActor>();
    ULightComponent* Light = Cast<ULightComponent>(Actor->AddComponent(ULightComponent::StaticClass(), "Sol"));
    FDetailsModel Model;
    Model.SetActor(Actor);
    const FDetailsRow& X = *FindRow(Model, "Ubicación X");
    FDetailsEditResult Result = Model.SetFromText(X, "abc");
    FARO_EXPECT(!Result.bSuccess && Result.Message.Contains("abc") && Result.Message.Contains("Ubicación X"));
    FARO_EXPECT(!Model.SetFromText(X, "").bSuccess);
    FARO_EXPECT(!Model.SetFromText(X, "3 m").bSuccess); // otra unidad: mejor avisar que interpretar 3 cm
    FARO_EXPECT(!Model.SetFromText(X, "inf").bSuccess);

    Result = Model.SetFromText(*FindRow(Model, "Escala X"), "-2");
    FARO_EXPECT(Result.bSuccess && Result.bAdjusted && Result.Message.Contains("0,01"));
    const FDetailsRow& Cone = *FindRow(Model, "Ángulo del cono interior");
    Result = Model.SetFromText(Cone, "200");
    FARO_EXPECT(Result.bSuccess && Result.bAdjusted);
    FARO_EXPECT_NEAR(Light->InnerConeAngle, 89.0f);

    const FDetailsRow& Type = *FindRow(Model, "Tipo de luz");
    FARO_EXPECT(Model.GetChoiceNames(Type).size() == 3 && Model.GetValueText(Type) == "puntual");
    FARO_EXPECT(Model.SetChoice(Type, 2).bSuccess && Light->LightType == ELightType::Spot);
    FARO_EXPECT(!Model.SetChoice(Type, 7).bSuccess);

    const FDetailsRow& Color = *FindRow(Model, "Color de la luz");
    Result = Model.SetFromText(Color, "ff8000");
    FARO_EXPECT(Result.bSuccess && Result.Message == "Color de la luz: naranja, #FF8000.");
    FARO_EXPECT(Model.DescribeRow(Color) == "Color de la luz, naranja, #FF8000, cuadro de edición");
    FARO_EXPECT(!Model.SetFromText(Color, "#12").bSuccess);
}

FARO_TEST(Details, DefaultsModifiedAndSearch)
{
    FScene Scene;
    ACharacter* Character = Scene.World->SpawnActor<ACharacter>();
    FDetailsModel Model;
    Model.SetActor(Character);
    // Los componentes que coloca el constructor de la clase no cuentan como modificados.
    FARO_EXPECT(Model.Filter("", true).empty());
    const FDetailsRow& Speed = *FindRow(Model, "Velocidad máxima andando");
    FARO_EXPECT(Model.SetFromText(Speed, "600").bChanged);
    FARO_EXPECT(Model.IsModified(Speed));
    FARO_EXPECT(Model.Filter("", true).size() == 1);
    FARO_EXPECT(Model.GetHelp(Speed).Contains("450 centímetros por segundo"));
    FDetailsEditResult Result = Model.ResetToDefault(Speed);
    FARO_EXPECT(Result.bSuccess && !Model.IsModified(Speed) && Result.Message.Contains("450"));
    FARO_EXPECT(!Model.ResetToDefault(Speed).bSuccess); // ya estaba: se dice, no se finge un cambio

    // Sin tildes ni mayúsculas, varias palabras y también por categoría o nombre en el código.
    FARO_EXPECT(Model.Filter("UBICACION x", false).size() >= 1);
    FARO_EXPECT(Model.Filter("MaxWalkSpeed", false).size() == 2); // andando y agachado
    FARO_EXPECT(Model.Filter("no existe", false).empty());
    // Una letra suelta es el principio de una palabra: el eje Z, no la "z" de otra palabra.
    for (const int32 Index : Model.Filter("escala z", false))
    {
        FARO_EXPECT(Model.GetRows()[static_cast<size_t>(Index)].Name.EndsWith("Z"));
    }
    FARO_EXPECT(Model.Filter("", false).size() == Model.GetRows().size());
}

FARO_TEST(Details, StructsListsAndSpecialTypes)
{
    FScene Scene;
    ADetailsTestActor* Actor = Scene.World->SpawnActor<ADetailsTestActor>();
    FDetailsModel Model;
    Model.SetActor(Actor);
    const FDetailsRow* Numbers = FindRow(Model, "Numbers");
    FARO_EXPECT(Numbers != nullptr && Model.GetValueText(*Numbers) == "2 elementos");
    FARO_EXPECT(Model.SetFromText(*FindRow(Model, "Numbers 2"), "7").bSuccess && Actor->Numbers[1] == 7);
    FARO_EXPECT(Model.IsModified(*Numbers));
    FARO_EXPECT(Model.ResetToDefault(*Numbers).bSuccess && Actor->Numbers[1] == 2);

    // Añadir cambia las filas: el modelo lo detecta y, al rehacerse, aparece el elemento nuevo.
    FARO_EXPECT(Model.IsCurrent());
    FARO_EXPECT(Model.AddListElement(*Numbers).bSuccess && !Model.IsCurrent());
    const FString OldSignature = Model.GetSignature();
    Model.SetActor(Actor);
    FARO_EXPECT(Model.IsCurrent() && Model.GetSignature() != OldSignature);
    const FDetailsRow* Third = FindRow(Model, "Numbers 3");
    FARO_EXPECT(Third != nullptr && Model.IsModified(*Third) && !Model.ResetToDefault(*Third).bSuccess);
    // Una fila cuyo elemento desapareció falla con un mensaje, no lee fuera de la lista.
    const FDetailsRow Stale = *Third;
    Actor->Numbers.resize(1);
    FARO_EXPECT(!Model.SetFromText(Stale, "5").bSuccess && Model.GetValueText(Stale).IsEmpty());

    // Lista de estructuras dentro de una estructura.
    Model.SetActor(Actor);
    for (const FDetailsRow& Row : Model.GetRows())
    {
        if (Row.Editor == EDetailsEditor::List && Row.Path.front().Property->GetName() == FName("Tags"))
        {
            FARO_EXPECT(Model.AddListElement(Row).bSuccess);
            break;
        }
    }
    Model.SetActor(Actor);
    bool bFoundTag = false;
    for (const FDetailsRow& Row : Model.GetRows())
    {
        if (Row.Path.size() == 3)
        {
            bFoundTag = true;
            FARO_EXPECT(Model.SetFromText(Row, "Estado.Aturdido").bSuccess);
        }
    }
    FARO_EXPECT(bFoundTag && Actor->Tags.Tags.size() == 1 && Actor->Tags.Tags[0].TagName == FName("Estado.Aturdido"));

    const FDetailsRow& Big = *FindRow(Model, "Big");
    FARO_EXPECT(Model.SetFromText(Big, "9007199254740993").bSuccess && Actor->Big == 9007199254740993LL);
    FARO_EXPECT(Model.GetValueText(Big) == "9007199254740993");
    const FDetailsRow& Level = *FindRow(Model, "Level");
    FARO_EXPECT(!Model.SetFromText(Level, "2,5").bSuccess);
    FARO_EXPECT(!Model.SetFromText(Level, "99999999999").bSuccess);
    FARO_EXPECT(Model.StepNumber(Level, 1.0).bSuccess && Actor->Level == 5);
    FARO_EXPECT(Model.StepNumber(Level, 10.0).bAdjusted && Actor->Level == 10);
    FARO_EXPECT(Model.SetFromText(*FindRow(Model, "Caption"), "Hola").bSuccess && Actor->Caption.ToString() == "Hola");
    FARO_EXPECT(Model.SetFromText(*FindRow(Model, "Alias"), "").bSuccess && Actor->Alias.IsNone());
    const FDetailsRow& Serial = *FindRow(Model, "Serial");
    FARO_EXPECT(Serial.bReadOnly && !Model.SetFromText(Serial, "B2").bSuccess && Actor->Serial == "A1");

    // El actor se destruye con el panel abierto.
    const FDetailsRow Orphan = Level;
    Actor->Destroy();
    CollectGarbage();
    FARO_EXPECT(Model.GetActor() == nullptr && !Model.SetFromText(Orphan, "4").bSuccess);
}

FARO_TEST(Details, NumbersAndColors)
{
    FTextLocalization::SetCurrentCulture("es");
    FARO_EXPECT(FormatPropertyNumber(0.01) == "0,01");
    FARO_EXPECT(FormatPropertyNumber(-0.00001) == "0");
    FARO_EXPECT(FormatPropertyNumber(10000.0) == "10000");
    const FText Unit = FARO_TEXT("Unidades", "Centimetros", "centímetros");
    double Value = 0.0;
    FARO_EXPECT(TryParsePropertyNumber(" +2,5 centimetros ", Unit, Value) && Value == 2.5);
    FARO_EXPECT(TryParsePropertyNumber("3cm", Unit, Value) && Value == 3.0);
    FARO_EXPECT(!TryParsePropertyNumber("3 grados", Unit, Value));
    FARO_EXPECT(!TryParsePropertyNumber("1,2,3", Unit, Value));
    FARO_EXPECT(!TryParsePropertyNumber("5 cm", FText(), Value));
    FARO_EXPECT(FoldForSearch("GUIÑADA Rotación") == "guinada rotacion");

    FLinearColor Color(0.0f, 0.0f, 0.0f, 0.5f);
    FARO_EXPECT(TryParseHexColor(" #F00 ", Color) && Color.Equals(FLinearColor(1.0f, 0.0f, 0.0f, 0.5f)));
    FARO_EXPECT(!TryParseHexColor("#GG0000", Color));
    for (const FNamedColor& Named : GetNamedColors())
    {
        // Cada color de la lista se describe con su propio nombre y sobrevive a ir y volver.
        const FLinearColor Linear = Named.Color.ToLinear();
        FARO_EXPECT(DescribeColor(Linear) == Named.Name.ToString());
        FARO_EXPECT(HsvToLinear(LinearToHsv(Linear), 1.0f).ToFColor() == Named.Color);
        FLinearColor Parsed;
        FARO_EXPECT(TryParseHexColor(FormatHexColor(Linear), Parsed) && Parsed.ToFColor() == Named.Color);
    }
    FARO_EXPECT(DescribeColor(FColor(0, 0, 100).ToLinear()) == "azul oscuro");
    FARO_EXPECT(DescribeColor(FColor(180, 255, 180).ToLinear()) == "verde claro");
}

// 12C: Detalles también edita un widget del diseñador, y solo con las filas de colocación que mira su panel.
FARO_TEST(Details, EditsAWidget)
{
    UTextBlock* const Widget = NewObject<UTextBlock>(nullptr, "Titulo");
    Widget->AddToRoot();
    FDetailsModel Model;
    Model.SetObject(Widget, [](const TArray<FPropertyStep>& Path) { return Path.size() < 2 || Path[1].Property->GetName() != FName("Padding"); });
    FARO_EXPECT(Model.GetTarget() == Widget && Model.GetActor() == nullptr && Model.IsCurrent());
    FARO_EXPECT(FindRow(Model, "Margen") == nullptr);
    FARO_EXPECT(FindRow(Model, "Posición, X") != nullptr || FindRow(Model, "Posición X") != nullptr); // sin «Colocación» delante
    const FDetailsRow* const Size = FindRow(Model, "Tamaño de la letra");
    FARO_EXPECT(Size != nullptr);
    if (Size != nullptr)
    {
        FARO_EXPECT(Model.SetFromText(*Size, "40").bSuccess);
        FARO_EXPECT(Widget->TextSize == 40.0f);
    }
    Model.SetActors({});
    FARO_EXPECT(Model.GetTarget() == nullptr && Model.GetRows().empty());
    Widget->RemoveFromRoot();
    Widget->MarkPendingKill();
}
