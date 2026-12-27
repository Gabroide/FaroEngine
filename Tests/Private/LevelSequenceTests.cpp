// LevelSequenceTests.cpp — cinemáticas: datos, cálculo, comprobación y reproducción en un mundo (etapa 13D).
#include <algorithm>

#include "Accessibility/GameAnnouncer.h"
#include "Cinematics/LevelSequence.h"
#include "Components/SequenceComponent.h"
#include "GameFramework/CameraActor.h"
#include "GameFramework/World.h"
#include "TestFramework.h"

using namespace Faro;

namespace
{
    // Un actor que cuenta cuántas veces se le llama.
    class ASequenceTestActor : public AActor
    {
        FARO_CLASS(ASequenceTestActor, AActor)
    public:
        ASequenceTestActor() { SetRootComponent(CreateDefaultSubobject<USceneComponent>("Raiz")); }
        FARO_FUNCTION("Prueba", Open)
        void Open()
        {
            ++Count;
            if (Player != nullptr)
            {
                Player->StopSequence();
            }
        }
        int32 Count = 0;
        USequenceComponent* Player = nullptr; // si se pone, abrir detiene la cinemática
    };
    FARO_IMPLEMENT_CLASS(ASequenceTestActor);

    FSequenceKey MakeKey(int32 Id, int32 Frame, const FVector3& Location = FVector3::Zero, ESequenceEasing Easing = ESequenceEasing::Linear)
    {
        FSequenceKey Key;
        Key.Id = Id;
        Key.Frame = Frame;
        Key.Location = Location;
        Key.Easing = Easing;
        return Key;
    }
    FSequenceTrack MakeTrack(int32 Id, ESequenceTrackType Type, const char* Actor, TArray<FSequenceKey> Keys)
    {
        FSequenceTrack Track;
        Track.Id = Id;
        Track.Type = Type;
        Track.Actor = FString(Actor);
        Track.Keys = std::move(Keys);
        return Track;
    }

    // Un mundo con un actor «Puerta», una cámara «Camara» y quien reproduce.
    struct FStage
    {
        UWorld* World = UWorld::CreateWorld("Cinematica");
        ASequenceTestActor* Door = World->SpawnActor<ASequenceTestActor>(FVector3(5, 5, 5), FRotator::Zero, {.Name = "Puerta"});
        ACameraActor* Camera = World->SpawnActor<ACameraActor>(FVector3::Zero, FRotator::Zero, {.Name = "Camara"});
        USequenceComponent* Player = nullptr;

        explicit FStage(FLevelSequence Sequence)
        {
            AActor* const Owner = World->SpawnActor<ASequenceTestActor>();
            Player = Cast<USequenceComponent>(Owner->AddComponent(USequenceComponent::StaticClass()));
            Player->SetSequence(std::make_shared<const FLevelSequence>(std::move(Sequence)));
            World->BeginPlay();
        }
        ~FStage()
        {
            USequenceComponent::SetReduceMotion(false);
            World->DestroyWorld();
        }
    };

    FLevelSequence MakeMove()
    {
        FLevelSequence Sequence;
        Sequence.Duration = 30;
        Sequence.Tracks.push_back(MakeTrack(1, ESequenceTrackType::Transform, "Puerta", {MakeKey(2, 0), MakeKey(3, 30, FVector3(100, 0, 0))}));
        FSequenceKey Early = MakeKey(5, 0);
        Early.Event = FString("Open");
        FSequenceKey Late = MakeKey(6, 20);
        Late.Event = FString("Open");
        Sequence.Tracks.push_back(MakeTrack(4, ESequenceTrackType::Event, "Puerta", {Early, Late}));
        return Sequence;
    }
}

FARO_TEST(LevelSequence, InterpolatesAndHoldsTheEnds)
{
    const FSequenceTrack Track = MakeTrack(1, ESequenceTrackType::Transform, "A",
                                           {MakeKey(2, 10), MakeKey(3, 20, FVector3(100, 0, 0), ESequenceEasing::Hold), MakeKey(4, 30, FVector3(200, 0, 0), ESequenceEasing::Smooth),
                                            MakeKey(5, 40, FVector3(300, 0, 0))});
    const auto At = [&Track](float Frame, bool bStepped = false)
    {
        FTransform Out;
        EvaluateSequenceTransform(Track, Frame, Out, bStepped);
        return Out.Translation.X;
    };
    FARO_EXPECT_NEAR(At(0), 0.0f, 0.001f);
    FARO_EXPECT_NEAR(At(15), 50.0f, 0.001f);
    FARO_EXPECT_NEAR(At(15, true), 0.0f, 0.001f); // sin nada intermedio
    FARO_EXPECT_NEAR(At(35, true), 0.0f, 0.001f); // ni más de un salto por segundo
    FARO_EXPECT_NEAR(At(45, true), 300.0f, 0.001f);
    FARO_EXPECT_NEAR(At(29.9f), 100.0f, 0.001f);  // de golpe
    FARO_EXPECT_NEAR(At(35), 250.0f, 0.001f);
    FARO_EXPECT(At(32) < 220.0f); // arranca despacio
    FARO_EXPECT_NEAR(At(99), 300.0f, 0.001f);
    FTransform Out;
    FARO_EXPECT(!EvaluateSequenceTransform(FSequenceTrack{}, 0, Out));
}

FARO_TEST(LevelSequence, KeysBetweenAreCountedOnce)
{
    const FSequenceTrack Track = MakeTrack(1, ESequenceTrackType::Event, "A", {MakeKey(2, 0), MakeKey(3, 10), MakeKey(4, 11)});
    FARO_EXPECT(FindSequenceKeysBetween(Track, -1, 0).size() == 1);
    FARO_EXPECT(FindSequenceKeysBetween(Track, 0, 9.5f).empty());
    FARO_EXPECT(FindSequenceKeysBetween(Track, 9.5f, 10).size() == 1);
    FARO_EXPECT(FindSequenceKeysBetween(Track, 10, 12).size() == 1);
    FARO_EXPECT(FindSequenceKeysBetween(Track, -1, 99).size() == 3);
}

FARO_TEST(LevelSequence, PayloadRoundTripsAndRejectsDamage)
{
    FLevelSequence Sequence = MakeMove();
    Sequence.Tracks[0].Keys[0].Rotation = FRotator(0, 45, 0);
    const std::vector<uint8> Bytes = WriteSequencePayload(Sequence);
    FLevelSequence Read;
    FString Error;
    FARO_EXPECT(ReadSequencePayload(Bytes, Read, Error));
    FARO_EXPECT(WriteSequencePayload(Read) == Bytes);
    FARO_EXPECT(Read.Tracks[1].Keys[1].Event == "Open" && Read.Tracks[0].Type == ESequenceTrackType::Transform);
    const std::string_view Broken = "{\"Version\":1,\"Duration\":10}";
    FARO_EXPECT(!ReadSequencePayload({reinterpret_cast<const uint8*>(Broken.data()), Broken.size()}, Read, Error) && !Error.IsEmpty());
    const std::string_view Newer = "{\"Version\":99,\"Duration\":10,\"Tracks\":[]}";
    FARO_EXPECT(!ReadSequencePayload({reinterpret_cast<const uint8*>(Newer.data()), Newer.size()}, Read, Error));
    FARO_EXPECT(Read.Tracks.size() == 2); // lo de antes sigue
}

FARO_TEST(LevelSequence, SanitizeSortsAndRepairs)
{
    FLevelSequence Sequence;
    Sequence.Duration = 50;
    Sequence.Tracks.push_back(MakeTrack(1, ESequenceTrackType::Transform, "A", {MakeKey(1, 40), MakeKey(1, 10), MakeKey(7, 10), MakeKey(8, 900)}));
    Sequence.Sanitize();
    const TArray<FSequenceKey>& Keys = Sequence.Tracks[0].Keys;
    FARO_EXPECT(Keys.size() == 3 && Keys[0].Frame == 10 && Keys[1].Frame == 40 && Keys[2].Frame == 50);
    FARO_EXPECT(Keys[0].Id != 1 && Keys[1].Id != 1 && Keys[0].Id != Keys[1].Id);
}

FARO_TEST(LevelSequence, TimesAreSpokenInFull)
{
    FARO_EXPECT(DescribeSequenceTime(0) == "0 segundos");
    FARO_EXPECT(DescribeSequenceTime(31) == "1 segundo y 1 fotograma");
    FARO_EXPECT(DescribeSequenceTime(75) == "2 segundos y 15 fotogramas");
    FARO_EXPECT(DescribeSequenceTime(30 * 60 + 60) == "1 minuto, 2 segundos");
    FARO_EXPECT(FormatSequenceTime(30 * 61 + 5) == "01:01:05");
}

FARO_TEST(LevelSequence, CheckWarnsAboutFlashingAndMissingText)
{
    FLevelSequence Sequence;
    Sequence.Duration = 100;
    TArray<FSequenceKey> Cuts;
    for (int32 Index = 0; Index < 4; ++Index)
    {
        FSequenceKey Key = MakeKey(10 + Index, Index * 8);
        Key.Camera = FString(Index % 2 == 0 ? "A" : "B");
        Key.Description = FString("Algo");
        Cuts.push_back(Key);
    }
    Sequence.Tracks.push_back(MakeTrack(1, ESequenceTrackType::Camera, "", Cuts));
    FARO_EXPECT(CheckSequence(Sequence).size() == 1); // el cuarto corte en menos de un segundo
    Sequence.Tracks[0].Keys[3].Frame = 90;
    FARO_EXPECT(CheckSequence(Sequence).empty());
    Sequence.Tracks[0].Keys[1].Description = FString();
    FARO_EXPECT(CheckSequence(Sequence).size() == 1);
    FARO_EXPECT(CheckSequence(Sequence, [](const FString& Name, bool) { return Name == "A"; }).size() == 3); // B no está, dos veces
    FSequenceKey Sound = MakeKey(20, 0);
    Sound.Sound = FString("/Game/Trueno");
    Sequence.Tracks = {MakeTrack(2, ESequenceTrackType::Audio, "", {Sound})};
    FARO_EXPECT(CheckSequence(Sequence).size() == 1); // sin subtítulo
}

FARO_TEST(LevelSequence, PlaysMovesAndFiresEventsOnce)
{
    FStage Stage(MakeMove());
    Stage.Player->PlaySequence();
    FARO_EXPECT(Stage.Door->Count == 1); // la del fotograma 0
    FARO_EXPECT_NEAR(Stage.Door->GetActorLocation().X, 0.0f, 0.01f);
    Stage.World->Tick(0.5f);
    FARO_EXPECT_NEAR(Stage.Door->GetActorLocation().X, 50.0f, 0.5f);
    for (int32 Index = 0; Index < 60 && Stage.Player->IsSequencePlaying(); ++Index)
    {
        Stage.World->Tick(1.0f / 60.0f);
    }
    FARO_EXPECT(!Stage.Player->IsSequencePlaying());
    FARO_EXPECT(Stage.Door->Count == 2);
    FARO_EXPECT_NEAR(Stage.Door->GetActorLocation().X, 100.0f, 0.01f);
}

FARO_TEST(LevelSequence, SkippingStillRunsPendingEvents)
{
    FStage Stage(MakeMove());
    Stage.Player->PlaySequence();
    Stage.Player->SkipSequence();
    FARO_EXPECT(!Stage.Player->IsSequencePlaying() && Stage.Door->Count == 2);
    FARO_EXPECT_NEAR(Stage.Door->GetActorLocation().X, 100.0f, 0.01f);
    Stage.Player->bRestoreActors = true;
    Stage.Door->SetActorLocation(FVector3(7, 7, 7));
    Stage.Player->PlaySequence();
    Stage.Player->SkipSequence();
    FARO_EXPECT_NEAR(Stage.Door->GetActorLocation().X, 7.0f, 0.01f); // cada uno a su sitio
}

FARO_TEST(LevelSequence, AnEventCanStopIt)
{
    FStage Stage(MakeMove());
    Stage.Door->Player = Stage.Player;
    Stage.Player->PlaySequence();
    FARO_EXPECT(!Stage.Player->IsSequencePlaying() && Stage.Door->Count == 1);
    Stage.World->Tick(1.0f);
    FARO_EXPECT(Stage.Door->Count == 1);
}

FARO_TEST(LevelSequence, CutsTellWhatIsSeenAndGiveTheCameraBack)
{
    FLevelSequence Sequence;
    Sequence.Duration = 30;
    Sequence.Tracks.push_back(MakeTrack(1, ESequenceTrackType::Transform, "Camara", {MakeKey(2, 0), MakeKey(3, 30, FVector3(100, 0, 0))}));
    FSequenceKey Cut = MakeKey(5, 0);
    Cut.Camera = FString("Camara");
    Cut.FieldOfView = 30.0f;
    Cut.Description = FString("La puerta, de cerca");
    FSequenceKey Zoom = Cut;
    Zoom.Id = 6;
    Zoom.Frame = 30;
    Zoom.FieldOfView = 50.0f;
    Sequence.Tracks.push_back(MakeTrack(4, ESequenceTrackType::Camera, "", {Cut, Zoom}));

    FStage Stage(Sequence);
    TArray<FString> Said;
    SetGameAnnounceHandler([&Said](const FString& Text, const FGameAnnounceOptions&) { Said.push_back(Text); });
    UCameraComponent* const Camera = Stage.Camera->FindComponentByClass<UCameraComponent>();
    const float Before = Camera->FieldOfView;
    Stage.Player->PlaySequence();
    // El aviso de omitir y la primera descripción, en una frase: en pantalla solo se ve la última.
    FARO_EXPECT(Said.size() == 1 && Said[0].Contains("Saltar") && Said[0].Contains("La puerta, de cerca"));
    FARO_EXPECT(Stage.Player->GetCamera() == Camera);
    Stage.World->Tick(0.5f);
    FARO_EXPECT_NEAR(Camera->FieldOfView, 40.0f, 0.5f); // el zum
    FARO_EXPECT_NEAR(Stage.Camera->GetActorLocation().X, 50.0f, 1.0f);
    Stage.Player->StopSequence();
    FARO_EXPECT(Stage.Player->GetCamera() == nullptr);
    FARO_EXPECT_NEAR(Camera->FieldOfView, Before, 0.001f);

    Stage.Player->PlaySequence();
    Stage.World->Tick(2.0f);
    FARO_EXPECT(Said.back() == "Fin de la cinemática.");

    USequenceComponent::SetReduceMotion(true); // la cámara no viaja
    Stage.Player->PlaySequence();
    Stage.World->Tick(0.5f);
    FARO_EXPECT_NEAR(Stage.Camera->GetActorLocation().X, 0.0f, 0.001f);
    FARO_EXPECT_NEAR(Camera->FieldOfView, 30.0f, 0.001f);
    SetGameAnnounceHandler({});
}
