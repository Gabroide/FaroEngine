// SoundEditTests.cpp — etapa 10: árbol de un Sound Cue y sonidos de los actores en el editor.
#include "Sound/SoundCueModel.h"
#include "Sound/SoundEdit.h"
#include "TestFramework.h"
#include "Transactions/ActorSnapshot.h"
#include "Viewport/EditorWorld.h"

using namespace Faro;
using namespace Faro::Audio;
using namespace Faro::Editor;

namespace
{
    const FGuid StepA = FGuid::NewGuid();
    const FGuid StepB = FGuid::NewGuid();

    FString NameOf(const FGuid& Id) { return Id == StepA ? "PasoA" : Id == StepB ? "PasoB" : ""; }

    FSoundCueNode MakeSound(const FGuid& Id) { return {.Type = ESoundCueNode::Sound, .Sound = Id}; }
}

FARO_TEST(SoundEdit, SoundCueTreeEditing)
{
    FSoundCue Cue;
    // En el grupo elegido, al final; con un sonido elegido, detrás de él.
    FARO_EXPECT(AddCueNode(Cue, {}, MakeSound(StepA)) == FCuePath{0});
    FARO_EXPECT(AddCueNode(Cue, {0}, MakeSound(StepB)) == FCuePath{1});
    FARO_EXPECT((AddCueNode(Cue, {0}, {.Type = ESoundCueNode::Pitch}) == FCuePath{1}));
    FARO_EXPECT((AddCueNode(Cue, {1}, MakeSound(StepA)) == FCuePath{1, 0}));
    // El tono ya tiene su pieza: lo siguiente va detrás de él.
    FARO_EXPECT(AddCueNode(Cue, {1}, MakeSound(StepA)) == FCuePath{2});
    FARO_EXPECT(!AddCueNode(Cue, {9}, MakeSound(StepA)).has_value());

    FCuePath Path{1};
    FARO_EXPECT(MoveCueNode(Cue, Path, -1) && Path == FCuePath{0} && Cue.Root.Children[0].Type == ESoundCueNode::Pitch);
    FARO_EXPECT(!MoveCueNode(Cue, Path, -1) && Path == FCuePath{0});
    FARO_EXPECT(!RemoveCueNode(Cue, {}));
    FARO_EXPECT(RemoveCueNode(Cue, {0}) && Cue.Root.Children.size() == 3);

    // Un grupo con varias piezas no puede pasar a ser de tono, y un sonido no es un grupo.
    FARO_EXPECT(!ChangeCueNodeType(Cue, {}, ESoundCueNode::Pitch) && !ChangeCueNodeType(Cue, {0}, ESoundCueNode::Random));
    FARO_EXPECT(ChangeCueNodeType(Cue, {}, ESoundCueNode::Concatenate) && Cue.Root.Type == ESoundCueNode::Concatenate);

    // Ni más niveles ni más piezas de las que se pueden guardar.
    FSoundCue Deep;
    FCuePath Last;
    int32 Levels = 0;
    while (const std::optional<FCuePath> Next = AddCueNode(Deep, Last, {.Type = ESoundCueNode::Random}))
    {
        Last = *Next;
        ++Levels;
        FARO_EXPECT(Levels < 100);
    }
    FString Error;
    FARO_EXPECT(Deep.Validate(Error) && Levels >= 8);
}

FARO_TEST(SoundEdit, SoundCueDescriptions)
{
    FSoundCue Cue;
    const FString Empty = DescribeCue(Cue, NameOf);
    FARO_EXPECT(!Empty.IsEmpty() && !Empty.Contains("PasoA"));
    Cue.Root.Children = {MakeSound(StepA), {.Type = ESoundCueNode::Pitch, .MinSemitones = -3.0f, .MaxSemitones = 2.0f, .Children = {MakeSound(StepB)}}};
    const FString Text = DescribeCue(Cue, NameOf);
    FARO_EXPECT(Text.Contains("PasoA") && Text.Contains("PasoB") && Text.Contains("2") && Text.Contains("−3"));

    FSoundCueNode Quiet = MakeSound(StepA);
    FARO_EXPECT(DescribeCueNode(Quiet, NameOf) == "PasoA");
    Quiet.VolumePercent = 40;
    FARO_EXPECT(DescribeCueNode(Quiet, NameOf).Contains("40"));
    // Un sonido borrado se dice, no se deja en blanco.
    FARO_EXPECT(!DescribeCueNode(MakeSound(FGuid::NewGuid()), NameOf).IsEmpty());
}

FARO_TEST(SoundEdit, ActorSoundsAddCopyRemove)
{
    FEditorWorld World;
    FARO_EXPECT(World.Initialize(300.0f));
    AActor* const Actor = World.SpawnMeshActor({100, 0, 0}, "Meshes/Muestra.gltf", "Faro");
    FARO_EXPECT(Actor != nullptr && !HasRemovableAudio(*Actor));
    const FActorSnapshot Before = FActorSnapshot::Capture(*Actor);

    auto* const Beacon = Cast<UAudioBeaconComponent>(AddAudio(*Actor, true, FString()));
    FARO_EXPECT(Beacon != nullptr && Beacon->BeaconName == Actor->GetActorLabel());
    FARO_EXPECT(Beacon->GetComponentLocation().Equals(FVector3(100, 0, 0), 0.01f));
    Beacon->ToneFrequency = 700.0f;
    const UAudioComponent* const Sound = AddAudio(*Actor, false, "/Game/Lluvia.fasset");
    FARO_EXPECT(Sound != nullptr && Sound->GetName() != Beacon->GetName());
    FARO_EXPECT(DescribeAudio(*Beacon).Contains("700") && DescribeAudio(*Sound).Contains("Lluvia"));

    const TArray<AActor*> Copies = World.DuplicateActors({Actor}, {500, 0, 0});
    FARO_EXPECT(Copies.size() == 1 && Copies[0]->GetComponentsByClass<UAudioComponent>().size() == 2);
    const auto* const Copied = Copies[0]->FindComponentByClass<UAudioBeaconComponent>();
    FARO_EXPECT(Copied != nullptr && Copied->ToneFrequency == 700.0f && Copied->GetComponentLocation().Equals(FVector3(600, 0, 0), 0.01f));

    // Deshacer y rehacer.
    const FActorSnapshot After = FActorSnapshot::Capture(*Actor);
    Before.Restore(*Actor);
    FARO_EXPECT(!HasRemovableAudio(*Actor));
    After.Restore(*Actor);
    FARO_EXPECT(Actor->GetComponentsByClass<UAudioComponent>().size() == 2);
    FARO_EXPECT(RemoveAudio(*Actor) == 2 && !HasRemovableAudio(*Actor));
    World.Shutdown();
}
