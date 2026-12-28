// DocsTests.cpp — etapa 15C: que la documentación siga diciendo la verdad.
//
// Quien aprende con un lector de pantalla no puede mirar la pantalla para corregir un atajo mal escrito: se queda parado. Por
// eso se comprueba lo que se puede comprobar solo: la tabla de atajos, las cabeceras, los enlaces y los ejemplos de código.
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "Components/ShapeComponents.h"
#include "GameFramework/Actor.h"
#include "GameFramework/World.h"
#include "Graph/GraphCompiler.h"
#include "Graph/GraphText.h"
#include "Object/GarbageCollector.h"
#include "Paths.h"
#include "ProjectPlay.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Tests;

// El ejemplo de docs/API.md, sin FARO_ACCESSIBILITY: Details.EngineNamesAreTranslated toma por clase del motor a la que lo lleva,
// y le pediría una traducción en las tablas.
namespace DocsTestTypes
{
    class AEstrella : public AActor
    {
        FARO_CLASS(AEstrella, AActor)
    public:
        AEstrella();

        FARO_PROPERTY("Estrella", int32, Points, .DisplayName(FARO_TEXT("AEstrella", "Points", "Puntos"))) = 10;

    protected:
        void BeginPlay() override;

    private:
        USphereComponent* Zone = nullptr; // lo mantiene vivo la lista de componentes del actor
    };

    FARO_IMPLEMENT_CLASS(AEstrella);

    AEstrella::AEstrella()
    {
        Zone = CreateDefaultSubobject<USphereComponent>("Zona");
        Zone->CollisionProfile = Physics::ECollisionProfile::Trigger; // se entra en ella sin chocar
        SetRootComponent(Zone);
    }

    void AEstrella::BeginPlay()
    {
        Super::BeginPlay();
        Zone->OnBeginOverlap.Add([this](UPrimitiveComponent*, UPrimitiveComponent*)
        {
            AnnounceToPlayer(FString::Printf("Estrella: {} puntos.", Points), false);
            Destroy();
        });
    }
}

namespace
{
    std::filesystem::path GetRoot() { return FPaths::FindEngineContentDir().parent_path(); }

    std::string ReadFile(const std::filesystem::path& File)
    {
        std::ifstream Stream(File, std::ios::binary);
        std::string Text((std::istreambuf_iterator<char>(Stream)), std::istreambuf_iterator<char>());
        std::erase(Text, '\r'); // git puede cambiar los finales de línea
        return Text;
    }

    void Report(const std::string& Problem)
    {
        std::printf("%s\n", Problem.c_str());
        FARO_EXPECT(Problem.empty());
    }
}

FARO_TEST(Docs, ShortcutTableIsUpToDate)
{
    const std::filesystem::path Editor = FPaths::GetExecutableDir() / L"Editor.exe";
    if (!std::filesystem::exists(Editor))
    {
        std::printf("Docs.ShortcutTableIsUpToDate: sin Editor.exe no se puede comprobar.\n");
        return;
    }
    const FTempFolder Folder(L"FaroDocsAtajos");
    const std::filesystem::path Table = Folder.Path / L"atajos.md";
    std::wstring Command = L"\"" + Editor.wstring() + L"\" --exportar-atajos \"" + Table.wstring() + L"\"";
    STARTUPINFOW Startup{.cb = sizeof(Startup)};
    PROCESS_INFORMATION Process{};
    const bool bStarted = CreateProcessW(nullptr, Command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &Startup, &Process) != 0;
    FARO_EXPECT(bStarted);
    if (!bStarted)
    {
        return;
    }
    const bool bFinished = WaitForSingleObject(Process.hProcess, 30000) == WAIT_OBJECT_0;
    if (!bFinished)
    {
        TerminateProcess(Process.hProcess, 1);
    }
    CloseHandle(Process.hThread);
    CloseHandle(Process.hProcess);
    std::string Expected = ReadFile(Table);
    Expected.erase(Expected.find_last_not_of('\n') + 1);
    FARO_EXPECT(bFinished && !Expected.empty());
    // Si falla: python tools/generar_docs.py
    FARO_EXPECT(ReadFile(GetRoot() / L"docs" / L"ATAJOS.md").find(Expected) != std::string::npos);
}

FARO_TEST(Docs, EveryPublicHeaderIsInTheReference)
{
    const std::string Reference = ReadFile(GetRoot() / L"docs" / L"API.md");
    int32 Count = 0;
    for (const wchar_t* const Module : {L"Core", L"Platform", L"Renderer", L"Audio", L"Physics", L"Engine", L"Scripting", L"AccessibilityKit"})
    {
        const std::filesystem::path Public = GetRoot() / Module / L"Public";
        for (const auto& Entry : std::filesystem::recursive_directory_iterator(Public))
        {
            if (Entry.path().extension() != L".h")
            {
                continue;
            }
            ++Count;
            const std::string Name = FString::FromWide(Entry.path().lexically_relative(Public).generic_wstring()).ToStdString();
            if (Reference.find("| `" + Name + "` |") == std::string::npos)
            {
                Report("API.md no menciona " + Name + ": python tools/generar_docs.py");
            }
        }
    }
    FARO_EXPECT(Count > 150);
}

FARO_TEST(Docs, LinksLeadSomewhere)
{
    for (const wchar_t* const Name : {L"README.md", L"docs/MANUAL.md", L"docs/ATAJOS.md", L"docs/API.md", L"docs/GUIA-GRAFOS.md", L"docs/GRAFOS-TEXTO.md", L"docs/TUTORIAL.md"})
    {
        const std::filesystem::path File = GetRoot() / Name;
        std::string Text = ReadFile(File);
        FARO_EXPECT(!Text.empty());
        // En un bloque de código, «](» puede ser una lambda.
        for (size_t Begin = Text.find("```"); Begin != std::string::npos; Begin = Text.find("```", Begin))
        {
            const size_t End = Text.find("```", Begin + 3);
            FARO_EXPECT(End != std::string::npos);
            Text.erase(Begin, End == std::string::npos ? End : End + 3 - Begin);
        }
        for (size_t At = Text.find("]("); At != std::string::npos; At = Text.find("](", At + 1))
        {
            const std::string Link = Text.substr(At + 2, Text.find(')', At) - At - 2);
            const std::string Target = Link.substr(0, Link.find('#'));
            if (!Target.empty() && !Link.starts_with("http") && !std::filesystem::exists(File.parent_path() / FString(Target).ToWide()))
            {
                Report("Enlace roto en " + File.filename().string() + ": " + Link);
            }
        }
    }
}

FARO_TEST(Docs, GraphExamplesCompile)
{
    const std::string Guide = ReadFile(GetRoot() / L"docs" / L"GUIA-GRAFOS.md");
    constexpr std::string_view Mark = "```grafo\n";
    int32 Count = 0;
    for (size_t At = Guide.find(Mark); At != std::string::npos; At = Guide.find(Mark, At + 1))
    {
        ++Count;
        const size_t Begin = At + Mark.size();
        const std::string Example = Guide.substr(Begin, Guide.find("```", Begin) - Begin);
        const Scripting::FGraphTextResult Result = Scripting::ReadGraphText(Example, Scripting::FGraphDocument());
        for (const Scripting::FGraphTextError& Error : Result.Errors)
        {
            Report(FString::Printf("Ejemplo {}, línea {}: {}", Count, Error.Line, Error.Text).ToStdString());
        }
        FARO_EXPECT(Result.Succeeded() && Scripting::CompileGraph(Result.Document.Graph).Succeeded());
    }
    FARO_EXPECT(Count >= 3);
}

FARO_TEST(Docs, ReferenceExampleWorks)
{
    using DocsTestTypes::AEstrella;
    const std::string Reference = ReadFile(GetRoot() / L"docs" / L"API.md");
    for (const char* const Line : {"FARO_CLASS(AEstrella, AActor)", "Zone->CollisionProfile = Physics::ECollisionProfile::Trigger;",
                                   "AnnounceToPlayer(FString::Printf(\"Estrella: {} puntos.\", Points), false);"})
    {
        FARO_EXPECT(Reference.find(Line) != std::string::npos);
    }
    UWorld* const World = UWorld::CreateWorld("MundoDelEjemplo");
    TWeakObjectPtr<AEstrella> Star = World->SpawnActor<AEstrella>(FVector3::Zero, FRotator::Zero);
    AActor* const Walker = World->SpawnActorDeferred(AActor::StaticClass(), {500.0f, 0.0f, 0.0f}, FRotator::Zero, {});
    auto* const Body = Walker->CreateDefaultSubobject<UBoxComponent>("Cuerpo");
    Body->CollisionProfile = Physics::ECollisionProfile::Pawn;
    Body->BodyType = Physics::EBodyType::Kinematic;
    Walker->SetRootComponent(Body);
    World->FinishSpawning(Walker);
    World->BeginPlay();
    World->Tick(Frame);
    FARO_EXPECT(Star.IsValid());
    Body->SetWorldLocation(FVector3::Zero);
    for (int32 Step = 0; Step < 3; ++Step)
    {
        World->Tick(Frame);
    }
    FARO_EXPECT(!Star.IsValid() || Star->IsBeingDestroyed());
    World->DestroyWorld();
    FGarbageCollector::Collect();
}
