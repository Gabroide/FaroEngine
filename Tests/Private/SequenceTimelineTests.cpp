// SequenceTimelineTests.cpp — la línea de tiempo del Secuenciador, sin ventanas (etapa 13D).
#include "Sequencer/SequenceTimeline.h"
#include "Sequencer/SequencePreview.h"
#include "TestFramework.h"
#include "Transactions/TransactionHistory.h"
#include "Viewport/EditorWorld.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    bool Contains(const FString& Text, const char* Part) { return Text.View().find(Part) != std::string_view::npos; }

    // Una pista de transformación de «Faro» con claves en 0, 30 y 60.
    FSequenceTimeline MakeTimeline()
    {
        FSequenceTimeline Timeline;
        Timeline.SetSequence({});
        Timeline.SetViewSize({1000.0f, 300.0f});
        Timeline.AddTrack(ESequenceTrackType::Transform, "Faro");
        for (const int32 Frame : {0, 30, 60})
        {
            Timeline.SetCursor(Frame);
            FSequenceKey Key = Timeline.MakeKey();
            Key.Location.X = static_cast<float>(Frame);
            Timeline.SaveKey(Key);
        }
        return Timeline;
    }
    FVector2 KeyCenter(const FSequenceTimeline& Timeline, size_t Key) { return Timeline.GetKeyRect(0, Timeline.GetSequence().Tracks[0].Keys[Key]).Center(); }
}

// El criterio de la etapa: una cinemática corta con solo las operaciones que tienen tecla.
FARO_TEST(SequenceTimeline, AShortCinematicWithTheKeyboardOnly)
{
    FSequenceTimeline Timeline;
    Timeline.SetSequence({});
    FARO_EXPECT(!Timeline.IsModified() && Contains(Timeline.DescribePosition(), "Sin pistas"));

    FARO_EXPECT(Timeline.AddTrack(ESequenceTrackType::Transform, "Faro").IsEmpty());
    FARO_EXPECT(Timeline.SaveKey(Timeline.MakeKey()).IsEmpty());
    FARO_EXPECT(Timeline.SetCursor(90));
    FSequenceKey End = Timeline.MakeKey();
    End.Location = FVector3(300, 0, 0);
    FARO_EXPECT(Timeline.SaveKey(End).IsEmpty());

    FARO_EXPECT(Timeline.AddTrack(ESequenceTrackType::Camera, "").IsEmpty());
    FARO_EXPECT(Timeline.SetCursor(0));
    FSequenceKey Cut = Timeline.MakeKey();
    Cut.Camera = FString("Camara");
    Cut.Description = FString("El faro avanza");
    FARO_EXPECT(Timeline.SaveKey(Cut).IsEmpty());

    FARO_EXPECT(Timeline.AddTrack(ESequenceTrackType::Audio, "").IsEmpty());
    FSequenceKey Sound = Timeline.MakeKey();
    Sound.Sound = FString("/Game/Mar");
    Sound.Subtitle = FString("Olas");
    FARO_EXPECT(Timeline.SaveKey(Sound).IsEmpty());

    FARO_EXPECT(Timeline.AddTrack(ESequenceTrackType::Event, "Faro").IsEmpty());
    FARO_EXPECT(Timeline.SetCursor(90));
    FSequenceKey Event = Timeline.MakeKey();
    Event.Event = FString("Encender");
    FARO_EXPECT(Timeline.SaveKey(Event).IsEmpty());

    FARO_EXPECT(CheckSequence(Timeline.GetSequence()).empty());
    FARO_EXPECT(Timeline.IsModified() && Timeline.GetSequence().Tracks.size() == 4);
    FARO_EXPECT(Contains(Timeline.DescribeAll(), "El faro avanza") && Contains(Timeline.DescribeAll(), "Encender"));
}

FARO_TEST(SequenceTimeline, ArrowsWalkKeysAndSayTrackAndTime)
{
    FSequenceTimeline Timeline = MakeTimeline();
    FARO_EXPECT(!Timeline.StepKey(1)); // ya está en la última
    FARO_EXPECT(Timeline.StepKey(-1) && Timeline.GetCursor() == 30 && Timeline.GetKey() != nullptr);
    FARO_EXPECT(Contains(Timeline.DescribePosition(), "1 segundo") && Contains(Timeline.DescribePosition(), "Faro") && Contains(Timeline.DescribePosition(), "Clave 2 de 3"));
    FARO_EXPECT(Timeline.GoToEndKey(false) && Timeline.GetCursor() == 0);
    FARO_EXPECT(!Timeline.StepKey(-1));
    FARO_EXPECT(Timeline.GoToEndKey(true) && Timeline.GetCursor() == 60);
    FARO_EXPECT(Timeline.SetCursor(45) && Timeline.GetKey() == nullptr);
    FARO_EXPECT(Contains(Timeline.DescribePosition(), "sin clave"));
    FARO_EXPECT(Timeline.StepKey(-1) && Timeline.GetCursor() == 30); // desde entre dos claves, a la de al lado
    FARO_EXPECT(!Timeline.StepTrack(1) && !Timeline.StepTrack(-1));
}

FARO_TEST(SequenceTimeline, MovingKeysNeverLosesOne)
{
    FSequenceTimeline Timeline = MakeTimeline();
    Timeline.SetCursor(30);
    const int32 Id = Timeline.GetKey()->Id;
    FARO_EXPECT(Timeline.MoveKey(30)); // en 60 hay otra: pasa por encima
    FARO_EXPECT(Timeline.GetCursor() == 61 && Timeline.GetKey()->Id == Id);
    FARO_EXPECT(Timeline.GetSequence().Tracks[0].Keys.size() == 3);
    FARO_EXPECT(Timeline.MoveKey(1, true) && Timeline.MoveKey(1, true)); // tecla mantenida: el mismo paso
    FARO_EXPECT(Timeline.Undo() && Timeline.GetCursor() == 30);
    Timeline.SetCursor(0);
    FARO_EXPECT(!Timeline.MoveKey(-5));
    FARO_EXPECT(Timeline.DuplicateKey() && Timeline.GetCursor() == 31); // un segundo después está ocupado
    Timeline.SetCursor(60);
    FARO_EXPECT(Timeline.MoveKey(100000) && Timeline.GetCursor() == Timeline.GetSequence().Duration);
    FARO_EXPECT(!Timeline.DuplicateKey()); // detrás del final no hay sitio
}

FARO_TEST(SequenceTimeline, SaysWhyNot)
{
    FSequenceTimeline Timeline = MakeTimeline();
    FARO_EXPECT(!Timeline.AddTrack(ESequenceTrackType::Transform, "Faro").IsEmpty()); // repetida
    FARO_EXPECT(!Timeline.AddTrack(ESequenceTrackType::Event, "").IsEmpty());
    FARO_EXPECT(!Timeline.SetDuration(59).IsEmpty()); // no borra claves
    FARO_EXPECT(Timeline.SetDuration(60).IsEmpty() && Timeline.GetSequence().Duration == 60);
    FSequenceKey Key = *Timeline.GetKey();
    Key.Frame = 30;
    FARO_EXPECT(!Timeline.SaveKey(Key).IsEmpty()); // ocupado
    Key.Frame = 61;
    FARO_EXPECT(!Timeline.SaveKey(Key).IsEmpty()); // fuera
    const FString Label = Timeline.GetUndoLabel();
    FARO_EXPECT(Timeline.SaveKey(*Timeline.GetKey()).IsEmpty() && Timeline.GetUndoLabel() == Label); // sin cambios no hay paso
}

FARO_TEST(SequenceTimeline, UndoGoesBackToTheSavedState)
{
    FSequenceTimeline Timeline = MakeTimeline();
    Timeline.MarkSaved();
    FARO_EXPECT(Timeline.ToggleTrack() && Timeline.DeleteKey() && Timeline.DeleteTrack());
    FARO_EXPECT(Timeline.GetTrackIndex() == INDEX_NONE && Timeline.IsModified());
    FARO_EXPECT(Timeline.Undo() && Timeline.Undo() && Timeline.Undo() && !Timeline.IsModified());
    FARO_EXPECT(Timeline.Redo() && !Timeline.GetTrack()->bEnabled);
}

FARO_TEST(SequenceTimeline, NewKeysKeepTheMovement)
{
    FSequenceTimeline Timeline = MakeTimeline();
    Timeline.SetCursor(15);
    FARO_EXPECT_NEAR(Timeline.MakeKey().Location.X, 15.0f, 0.01f); // lo que ya se veía en ese instante
}

FARO_TEST(SequenceTimeline, MouseDoesTheSame)
{
    FSequenceTimeline Timeline = MakeTimeline();
    const FVector2 Middle = KeyCenter(Timeline, 1);
    FARO_EXPECT(Timeline.MouseDown(Middle) == ESequenceGesture::Selected && Timeline.GetCursor() == 30);
    Timeline.MouseMove({Middle.X + 1.0f, Middle.Y}); // el pulso no arrastra
    FARO_EXPECT(Timeline.MouseUp({Middle.X + 1.0f, Middle.Y}) == ESequenceGesture::None && Timeline.GetCursor() == 30);

    const float Ten = Timeline.GetPixelsPerFrame() * 10.0f;
    Timeline.MouseDown(Middle);
    FARO_EXPECT(Timeline.MouseUp({Middle.X + Ten, Middle.Y}) == ESequenceGesture::KeyMoved && Timeline.GetCursor() == 40);
    FARO_EXPECT(Timeline.Undo() && Timeline.GetSequence().Tracks[0].Keys[1].Frame == 30);

    Timeline.MouseDown(Middle);
    Timeline.MouseMove({Middle.X + Ten, Middle.Y});
    FARO_EXPECT(Timeline.CancelGesture() && Timeline.GetSequence().Tracks[0].Keys[1].Frame == 30);

    Timeline.MouseDown(Middle);
    FARO_EXPECT(Timeline.MouseUp({KeyCenter(Timeline, 2).X, Middle.Y}) == ESequenceGesture::Selected); // encima de otra no se suelta
    FARO_EXPECT(Timeline.GetSequence().Tracks[0].Keys.size() == 3);

    FARO_EXPECT(Timeline.DoubleClick(Middle) == ESequenceGesture::EditKey);
    FARO_EXPECT(Timeline.DoubleClick({Middle.X + Ten, Middle.Y}) == ESequenceGesture::AddKey && Timeline.GetCursor() == 40);
    FARO_EXPECT(Timeline.DoubleClick({5.0f, Middle.Y}) == ESequenceGesture::EditTrack);

    const float RulerY = 5.0f;
    Timeline.MouseDown({Timeline.FrameToX(20), RulerY}); // la regla mueve el cursor y Esc lo devuelve
    Timeline.MouseMove({Timeline.FrameToX(50), RulerY});
    FARO_EXPECT(Timeline.GetCursor() == 50 && Timeline.CancelGesture() && Timeline.GetCursor() == 40);
}

FARO_TEST(SequenceTimeline, ZoomKeepsThePointAndTheCursorStaysVisible)
{
    FSequenceTimeline Timeline = MakeTimeline();
    const float X = Timeline.FrameToX(75);
    Timeline.Zoom(4.0f, X);
    FARO_EXPECT_NEAR(Timeline.XToFrame(X), 75.0f, 0.1f);
    for (const int32 Frame : {150, 0})
    {
        Timeline.SetCursor(Frame);
        const float At = Timeline.FrameToX(static_cast<float>(Frame));
        FARO_EXPECT(At >= Timeline.GetLaneArea().X && At <= Timeline.GetViewSize().X);
    }
    FARO_EXPECT(static_cast<float>(Timeline.GetRulerStep()) * Timeline.GetPixelsPerFrame() >= 70.0f);
    Timeline.FrameAll();
    FARO_EXPECT_NEAR(Timeline.XToFrame(Timeline.FrameToX(150)), 150.0f, 0.1f);
    FARO_EXPECT(Timeline.FrameToX(150) <= Timeline.GetViewSize().X);
}

FARO_TEST(SequenceTimeline, PreviewBorrowsTheLevelAndGivesItBack)
{
    FEditorWorld Level;
    Level.Initialize(300.0f);
    FTransactionHistory History(Level);
    AActor* const Actor = Level.GetAllActors().front();
    const FVector3 Start = Actor->GetActorLocation();
    FLevelSequence Sequence;
    FSequenceTrack Track;
    Track.Id = 1;
    Track.Actor = Actor->GetName().ToString();
    FSequenceKey Key;
    Key.Id = 2;
    Key.Location = FVector3(900.0f, 0.0f, 0.0f);
    Track.Keys.push_back(Key);
    Sequence.Tracks.push_back(Track);

    FSequencePreview Preview;
    History.SetBeforeAccess([&Preview] { Preview.End(); });
    Preview.Show(Sequence, *Level.GetWorld(), 0.0f, false);
    Preview.Show(Sequence, *Level.GetWorld(), 10.0f, false); // dos veces seguidas: lo de antes sigue siendo el nivel
    FARO_EXPECT_NEAR(Actor->GetActorLocation().X, 900.0f, 0.01f);
    {
        const FScopedTransaction Transaction(&History, "Otra cosa", {Actor}); // cambiar el nivel la termina
        FARO_EXPECT(!Preview.IsActive());
        FARO_EXPECT_NEAR(Actor->GetActorLocation().X, Start.X, 0.01f);
    }
    FARO_EXPECT(History.Num() == 0); // y no ha quedado como un cambio
    Level.Shutdown();
}
