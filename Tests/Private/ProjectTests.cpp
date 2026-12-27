// ProjectTests.cpp — etapa 14A: crear y abrir proyectos, y jugar el nivel de cada plantilla de principio a fin con teclas
// simuladas. El de plataformas lo juega alguien que solo atiende a lo que se dice: si llega a la meta, se puede jugar sin ver.
#include <fstream>

#include "Components/AudioComponent.h"
#include "Components/ShapeComponents.h"
#include "Components/StaticMeshComponent.h"
#include "FileSystem/VirtualFileSystem.h"
#include "GameFramework/Character.h"
#include "GameFramework/World.h"
#include "Input/InputConfig.h"
#include "Object/GarbageCollector.h"
#include "Project/ProjectFile.h"
#include "Project/ProjectGame.h"
#include "Project/ProjectTemplates.h"
#include "TestFramework.h"
#include "Viewport/EditorWorld.h"

using namespace Faro;

namespace
{
    constexpr float Frame = 1.0f / 60.0f;

    struct FTempFolder
    {
        std::filesystem::path Path;
        explicit FTempFolder(const wchar_t* Name) : Path(std::filesystem::temp_directory_path() / Name)
        {
            std::error_code Ignored;
            std::filesystem::remove_all(Path, Ignored);
            std::filesystem::create_directories(Path);
        }
        ~FTempFolder()
        {
            std::error_code Ignored;
            std::filesystem::remove_all(Path, Ignored);
        }
    };

    // Una partida con el teclado de serie del motor.
    struct FPlay
    {
        FInputConfig Config;
        std::vector<std::unique_ptr<FInputMappingContext>> Contexts;
        FInputMapper Mapper;
        FInputState State;
        FProjectGame Game; // antes de Mapper en el cierre
        TArray<FString> Messages;
        double Now = 0.0;
        bool bStarted = false;

        explicit FPlay(EProjectTemplate Template)
        {
            FJsonValue Level;
            FString Error;
            const FTempFolder Folder(L"FaroPartidaPrueba");
            FVirtualFileSystem& Files = FVirtualFileSystem::Get();
            Files.Mount("/PartidaPrueba", Folder.Path);
            bStarted = LoadInputConfig(GetInputConfigFile(), Config, Error) && BuildTemplateLevel(Template, Level) &&
                       Files.WriteTextFile("/PartidaPrueba/Nivel.json", Level.ToString(true).View());
            if (bStarted)
            {
                Config.Apply(Mapper, Contexts);
                bStarted = Game.Start("/PartidaPrueba/Nivel.json", Mapper, [this](const FString& Text, EGameCue, const char*) { Messages.push_back(Text); }, Error);
            }
            Files.Unmount("/PartidaPrueba");
        }
        void Step()
        {
            Mapper.Update(State, Now);
            Game.Tick(Frame);
            State.EndFrame();
            Now += Frame;
        }
        void Hold(FKey Key, bool bDown) { State.SetButton(Key, bDown, Now); }
        void Wait(float Seconds)
        {
            for (float Time = 0.0f; Time < Seconds; Time += Frame)
            {
                Step();
            }
        }
        [[nodiscard]] FVector3 Feet() const { return Game.GetCharacter()->GetActorLocation(); }
        [[nodiscard]] bool Said(std::string_view Text) const
        {
            return std::ranges::any_of(Messages, [Text](const FString& Message) { return Message.Contains(Text); });
        }
        // Mira hacia cada punto y anda con W. Falso si se queda por el camino.
        bool Follow(std::initializer_list<FVector2> Points)
        {
            Hold(EKeys::Letter('W'), true);
            bool bArrived = true;
            for (const FVector2& Point : Points)
            {
                const auto Distance = [&] { return std::hypot(Point.X - Feet().X, Point.Y - Feet().Y); };
                for (int32 Count = 0; Count < 60 * 12 && Distance() > 40.0f; ++Count)
                {
                    const float Yaw = FMath::RadiansToDegrees(std::atan2(Point.Y - Feet().Y, Point.X - Feet().X));
                    Game.GetPlayer()->SetControlRotation(FRotator(0.0f, Yaw, 0.0f));
                    Step();
                }
                bArrived = bArrived && Distance() <= 40.0f;
            }
            Hold(EKeys::Letter('W'), false);
            Wait(0.5f);
            return bArrived;
        }
    };
}

FARO_TEST(Project, NamesAreChecked)
{
    for (const char* Good : {"MiJuego", "El faro del fin del mundo", "Niño y ñu", "Juego 2.1", "Console"})
    {
        FARO_EXPECT(CheckProjectName(Good).IsEmpty());
    }
    for (const char* Bad : {"", " Juego", "Juego ", "Juego.", "a/b", "a\\b", "a:b", "¿Qué?", "con", "NUL.txt", "Com1", "a\tb", ".."})
    {
        FARO_EXPECT(!CheckProjectName(Bad).IsEmpty());
    }
    FARO_EXPECT(!CheckProjectName(FString(std::string(61, 'a'))).IsEmpty());
}

FARO_TEST(Project, EveryTemplateCreatesOpensAndLoads)
{
    const FTempFolder Folder(L"FaroProyectosPrueba");
    for (int32 Index = 0; Index < ProjectTemplateCount; ++Index)
    {
        const auto Template = static_cast<EProjectTemplate>(Index);
        FARO_EXPECT(!GetProjectTemplateName(Template).ToString().IsEmpty() && !GetProjectTemplateDescription(Template).ToString().IsEmpty());
        FProjectFile Created;
        FString Error;
        const FString Name = FString::Printf("Ñandú {}", Index); // con tildes y espacios: así son las carpetas de verdad
        FARO_EXPECT(CreateProject({Name, Folder.Path / L"Mis juegos", Template}, Created, Error));
        FProjectFile Opened;
        FARO_EXPECT(LoadProject(Created.File, Opened, Error));
        FARO_EXPECT(Opened.Name == Name && Opened.Template == Template && Opened.File == Created.File);

        FVirtualFileSystem Files;
        Opened.Mount(Files);
        FARO_EXPECT(Files.Exists(Opened.StartLevel.View()));
        // Repetir el nombre no toca lo que ya hay.
        const auto Written = std::filesystem::last_write_time(Created.File);
        FARO_EXPECT(!CreateProject({Name, Folder.Path / L"Mis juegos", EProjectTemplate::Empty}, Created, Error) && !Error.IsEmpty());
        FARO_EXPECT(std::filesystem::last_write_time(Opened.File) == Written);

        FPlay Play(Template);
        FARO_EXPECT(Play.bStarted);
        if (Play.bStarted)
        {
            Play.Wait(0.5f);
            FARO_EXPECT(!Play.Game.GetCharacter()->IsFalling());
            FARO_EXPECT(!Play.Game.BuildStatusText(true).IsEmpty() && !Play.Game.DescribeSurroundings().IsEmpty());
            FARO_EXPECT((Template == EProjectTemplate::Empty) == (Play.Game.GetGoalCount() == 0));
        }
    }
}

FARO_TEST(Project, BadFilesAndFoldersExplainThemselves)
{
    const FTempFolder Folder(L"FaroProyectosMalos");
    FProjectFile Project;
    FString Error;
    FARO_EXPECT(!LoadProject(Folder.Path / L"NoExiste.faroproject", Project, Error) && !Error.IsEmpty());
    const auto Write = [&](const char* Text)
    {
        std::ofstream(Folder.Path / L"Malo.faroproject", std::ios::binary) << Text;
        Error = FString();
        return LoadProject(Folder.Path / L"Malo.faroproject", Project, Error);
    };
    FARO_EXPECT(!Write("{ roto") && !Error.IsEmpty());
    FARO_EXPECT(!Write(R"({"Version": 99, "Name": "Futuro"})") && !Error.IsEmpty());
    FARO_EXPECT(!Write(R"({"Version": 1, "Name": "Hueco"})") && Error.Contains("Content"));
    std::filesystem::create_directories(Folder.Path / L"Content");
    FARO_EXPECT(Write(R"({"Version": 1})") && Project.Name == "Malo");
    FARO_EXPECT(!CreateProject({"Juego", L"relativa", EProjectTemplate::Empty}, Project, Error) && !Error.IsEmpty());
    // Un archivo donde tendría que ir la carpeta: no se crea nada.
    FARO_EXPECT(!CreateProject({"Juego", Folder.Path / L"Malo.faroproject", EProjectTemplate::Empty}, Project, Error) && !Error.IsEmpty());
}

FARO_TEST(Project, RecentProjectsKeepTheLastTen)
{
    const FTempFolder Folder(L"FaroRecientesPrueba");
    FVirtualFileSystem::Get().Mount("/RecientesPrueba", Folder.Path);
    FARO_EXPECT(LoadRecentProjects("/RecientesPrueba/Lista.json").Files.empty());
    FRecentProjects Recent;
    for (int32 Index = 0; Index < 12; ++Index)
    {
        Recent.Add(FString::Printf("C:\\Juegos\\{}.faroproject", Index).ToWide());
    }
    Recent.Add(L"c:\\juegos\\5.FAROPROJECT"); // Windows no distingue mayúsculas
    FARO_EXPECT(Recent.Files.size() == 10 && Recent.Files[1] == "C:\\Juegos\\11.faroproject");
    FARO_EXPECT(SaveRecentProjects(Recent, "/RecientesPrueba/Lista.json"));
    FARO_EXPECT(LoadRecentProjects("/RecientesPrueba/Lista.json").Files == Recent.Files);
    FVirtualFileSystem::Get().Unmount("/RecientesPrueba");
}

FARO_TEST(Project, LevelKeepsAddedComponentsAndAttachments)
{
    UWorld* const Source = UWorld::CreateWorld("OrigenJerarquia");
    AActor* const Table = Source->SpawnActorDeferred(AActor::StaticClass(), {100, 0, 0}, FRotator(0, 90, 0), {.Name = "Mesa"});
    Table->SetRootComponent(Table->CreateDefaultSubobject<UStaticMeshComponent>("Malla"));
    Source->FinishSpawning(Table);
    AActor* const Lamp = Source->SpawnActor(AActor::StaticClass(), {100, 50, 80}, FRotator::Zero, {.Name = "Lampara"});
    Lamp->SetRootComponent(Lamp->CreateDefaultSubobject<UStaticMeshComponent>("Malla"));
    // Lo que hace el editor con Actores, Colisión, Añadir.
    auto* const Box = Cast<UBoxComponent>(Table->AddComponent(UBoxComponent::StaticClass(), "Colision"));
    Box->SetRelativeLocation({0, 0, 25});
    Box->BoxExtent = {60, 40, 25};
    Lamp->AttachToActor(Table, EAttachmentRule::KeepWorld);
    const FJsonValue Json = UWorld::SaveLevelToJson(*Source->GetPersistentLevel());

    UWorld* const Target = UWorld::CreateWorld("DestinoJerarquia");
    FString Error;
    FARO_EXPECT(Target->LoadLevelFromJson(*Target->GetPersistentLevel(), Json, &Error));
    const AActor* const Loaded = Target->FindActor("Mesa");
    const auto* const LoadedBox = Loaded != nullptr ? Loaded->FindComponentByClass<UBoxComponent>() : nullptr;
    FARO_EXPECT(LoadedBox != nullptr && LoadedBox->BoxExtent == FVector3(60, 40, 25) && LoadedBox->GetAttachParent() == Loaded->GetRootComponent());
    FARO_EXPECT(LoadedBox != nullptr && FVector3::Distance(LoadedBox->GetComponentLocation(), {100, 0, 25}) < 0.01f);
    const AActor* const LoadedLamp = Target->FindActor("Lampara");
    FARO_EXPECT(LoadedLamp != nullptr && LoadedLamp->GetAttachParentActor() == Loaded);
    FARO_EXPECT(LoadedLamp != nullptr && FVector3::Distance(LoadedLamp->GetActorLocation(), {100, 50, 80}) < 0.01f);
    Source->DestroyWorld();
    Target->DestroyWorld();
    FGarbageCollector::Collect();
}

// Lo que hace Ctrl+S y volver a abrir: grupos y carpetas incluidos. Un actor de una clase que aún no se ha cargado, como los
// del código del juego antes de compilarlo, tiene que seguir en el archivo tal como estaba.
FARO_TEST(Project, EditorLevelRoundTripKeepsEverything)
{
    Editor::FEditorWorld World;
    FARO_EXPECT(World.Initialize(300.0f, 3));
    const TArray<AActor*> Actors = World.GetAllActors();
    FARO_EXPECT(World.GroupActors({Actors[0], Actors[2]}) == 2);
    World.SetFolders({"Puerto", "Puerto/Muelle"});
    FString Text = World.SaveLevel().ToString(true);

    // Un cuarto actor, de una clase desconocida, y el segundo colgando de él.
    const auto InsertAfter = [&Text](std::string_view Mark, std::string_view Added)
    {
        std::string Raw = Text.ToStdString();
        const size_t At = Raw.find(Mark);
        FARO_EXPECT(At != std::string::npos);
        Raw.insert(At + Mark.size(), Added);
        Text = FString(Raw);
    };
    InsertAfter("\"Actors\": [", R"({"Class": "AClasePorCargar", "Name": "Puerta_1", "Properties": {"Fuerza": 7}},)");
    InsertAfter(FString::Printf("\"Name\": \"{}\",", Actors[1]->GetName()).View(), R"("AttachActor": "Puerta_1",)");
    FJsonValue Json;
    FString Error;
    FARO_EXPECT(FJsonValue::Parse(Text.View(), Json, &Error));

    for (int32 Pass = 0; Pass < 2; ++Pass) // la segunda, con lo que guardó la primera
    {
        Editor::FEditorWorld Loaded;
        FARO_EXPECT(Loaded.LoadLevel(Json, Error));
        FARO_EXPECT(Loaded.GetActorCount() == 3 && Loaded.GetUnresolvedCount() == 1 && Loaded.LoadUnresolved() == 0);
        FARO_EXPECT(Loaded.GetGroupCount() == 1 && Loaded.GetGroupMembers(0).size() == 2);
        FARO_EXPECT(Loaded.GetFolders().size() == 2 && Loaded.GetFolders()[1] == "Puerto/Muelle");
        Json = Loaded.SaveLevel();
        const FString Saved = Json.ToString(false);
        FARO_EXPECT(Saved.Contains("AClasePorCargar") && Saved.Contains("Fuerza") && Saved.Contains("\"Parent\""));
    }
    Editor::FEditorWorld Bad;
    FARO_EXPECT(!Bad.LoadLevel(FJsonValue::MakeArray(), Error) && !Error.IsEmpty());
}

FARO_TEST(Project, ThirdPersonIsPlayable)
{
    FPlay Play(EProjectTemplate::ThirdPerson);
    FARO_EXPECT(Play.bStarted);
    FARO_EXPECT(Play.Follow({{900, -300}}) && Play.Game.GetReachedCount() == 1);
    FARO_EXPECT(Play.Follow({{1150, -200}, {1150, 500}, {600, 500}}) && Play.Game.GetReachedCount() == 2);
    FARO_EXPECT_NEAR(Play.Feet().Z, 100.0f, 1.0f); // por la rampa, a la plataforma
    FARO_EXPECT(Play.Follow({{200, 500}, {-500, 200}, {-900, 100}, {-900, -300}}) && Play.Game.IsComplete());
}

FARO_TEST(Project, FirstPersonIsPlayable)
{
    FPlay Play(EProjectTemplate::FirstPerson);
    FARO_EXPECT(Play.bStarted);
    // La pared cierra el paso y se dice con qué se ha chocado.
    Play.Follow({{250, 350}, {460, 350}, {600, 350}});
    FARO_EXPECT(Play.Game.GetReachedCount() == 1 && Play.Feet().X < 480.0f && Play.Said("Choque"));
    FARO_EXPECT(Play.Follow({{300, 0}, {700, 0}, {800, -350}, {1200, -350}, {1350, 0}}) && Play.Game.IsComplete());
}

FARO_TEST(Project, AudioGameIsPlayable)
{
    FPlay Play(EProjectTemplate::AudioGame);
    FARO_EXPECT(Play.bStarted);
    Play.Wait(0.1f);
    FARO_EXPECT(!Play.Messages.empty() && Play.Messages.front().Contains("F8"));
    // Solo pita la baliza que toca.
    const auto CountSounding = [&]
    {
        int32 Count = 0;
        for (AActor* const Actor : Play.Game.GetWorld()->GetAllActors())
        {
            const auto* const Goal = Cast<AGoalPoint>(Actor);
            Count += Goal != nullptr && Goal->GetBeacon()->IsPlaying() ? 1 : 0;
        }
        return Count;
    };
    FARO_EXPECT(CountSounding() == 1);
    FARO_EXPECT(Play.Game.BuildStatusText(true).Contains("9 metros") && Play.Game.DescribeSurroundings().Contains("pared"));
    FARO_EXPECT(Play.Follow({{300, 0}, {300, 400}, {700, 400}, {900, 0}}) && Play.Game.GetReachedCount() == 1 && CountSounding() == 1);
    FARO_EXPECT(Play.Follow({{650, -300}, {650, -800}, {900, -900}}) && Play.Game.GetReachedCount() == 2);
    FARO_EXPECT(Play.Follow({{300, -650}, {-300, -650}, {-900, -900}}) && Play.Game.GetReachedCount() == 3);
    FARO_EXPECT(Play.Follow({{-500, -400}, {-500, 400}, {-900, 900}}) && Play.Game.IsComplete() && CountSounding() == 0);
}

// Mantiene D y salta solo cuando oye «Foso» o «Choque»: no mira nada más.
FARO_TEST(Project, PlatformerIsPlayableByEar)
{
    FPlay Play(EProjectTemplate::Platformer2D);
    FARO_EXPECT(Play.bStarted);
    size_t Heard = 0;
    Play.Hold(EKeys::Letter('D'), true);
    for (int32 Count = 0; Count < 60 * 60 && !Play.Game.IsComplete(); ++Count)
    {
        for (; Heard < Play.Messages.size(); ++Heard)
        {
            if (Play.Messages[Heard].StartsWith("Foso") || Play.Messages[Heard].StartsWith("Choque"))
            {
                Play.Wait(1.0f); // lo que se tarda en oírlo y reaccionar
                Play.Hold(EKeys::SpaceBar, true);
                Play.Wait(0.1f);
                Play.Hold(EKeys::SpaceBar, false);
            }
        }
        Play.Step();
    }
    FARO_EXPECT(Play.Game.IsComplete());
    FARO_EXPECT(!Play.Said("Te has caído"));
    FARO_EXPECT_NEAR(Play.Feet().X, 0.0f, 0.01f);
}

// Quedarse parado en el borde se dice una vez por intento, no en cada fotograma.
FARO_TEST(Project, StoppingAtAGapIsSaidOncePerTry)
{
    FPlay Play(EProjectTemplate::Platformer2D);
    FARO_EXPECT(Play.bStarted && !Play.Game.GetIntroText().IsEmpty());
    const auto Count = [&] { return std::ranges::count_if(Play.Messages, [](const FString& Message) { return Message.StartsWith("Parado"); }); };
    Play.Hold(EKeys::Letter('D'), true);
    Play.Wait(4.0f);
    FARO_EXPECT(Count() == 1);
    Play.Hold(EKeys::Letter('D'), false);
    Play.Wait(0.5f);
    Play.Hold(EKeys::Letter('D'), true);
    Play.Wait(1.0f);
    FARO_EXPECT(Count() == 2);
}

FARO_TEST(Project, PlatformerFallsReturnAndMouseAlonePlays)
{
    FPlay Play(EProjectTemplate::Platformer2D);
    FARO_EXPECT(Play.bStarted);
    // Botón izquierdo: anda hacia donde se mira. Un gesto a la izquierda da la vuelta, y se dice.
    Play.Hold(EKeys::MouseLeft, true);
    Play.Wait(0.5f);
    FARO_EXPECT(Play.Feet().Y > 50.0f);
    Play.State.AddRelative(EKeys::MouseX, -60.0f);
    Play.Step();
    FARO_EXPECT(Play.Said("Hacia la izquierda"));
    const float Turned = Play.Feet().Y;
    Play.Wait(0.5f);
    FARO_EXPECT(Play.Feet().Y < Turned);
    Play.Hold(EKeys::MouseLeft, false);
    // Un salto corto cae en el foso, y se vuelve al principio.
    Play.Game.GetCharacter()->SetActorLocation({0.0f, 675.0f, 180.0f});
    Play.Wait(2.0f);
    FARO_EXPECT(Play.Said("Te has caído") && Play.Feet().Y < 10.0f && Play.Feet().Z > 150.0f);
}
