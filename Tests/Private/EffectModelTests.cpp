// EffectModelTests.cpp — el editor de efectos de partículas sin ventanas (etapa 13C).
#include <memory>

#include "Effects/EffectModel.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Editor;

namespace
{
    bool Contains(const FString& Text, const char* Part) { return Text.View().find(Part) != std::string_view::npos; }
}

FARO_TEST(EffectModel, OpensWithFirstEmitterSelectedAndUnmodified)
{
    FEffectModel Model;
    Model.SetSystem(FParticleSystem::MakeFire());
    FARO_EXPECT(Model.GetEmitterCount() == 2);
    FARO_EXPECT(Model.GetSelectedIndex() == 0);
    FARO_EXPECT(!Model.IsModified());
    FARO_EXPECT(Model.GetUndoLabel().IsEmpty() && Model.GetRedoLabel().IsEmpty());
    FARO_EXPECT(WriteParticlePayload(Model.GetSystem()) == WriteParticlePayload(FParticleSystem::MakeFire()));
}

FARO_TEST(EffectModel, ListChangesUndoAndRedo)
{
    FEffectModel Model;
    Model.SetSystem(FParticleSystem::MakeFire());
    const FString First = Model.GetSelected()->EmitterName;
    FARO_EXPECT(!Model.Move(-1)); // ya es el primero
    FARO_EXPECT(Model.Duplicate());
    FARO_EXPECT(Model.GetEmitterCount() == 3 && Model.GetSelectedIndex() == 1);
    FARO_EXPECT(Model.GetSelected()->EmitterName != First); // dos emisores con el mismo nombre no se distinguirían al oírlos
    FARO_EXPECT(Model.IsModified());
    FARO_EXPECT(Model.Move(1) && Model.GetSelectedIndex() == 2);
    FARO_EXPECT(Model.Delete() && Model.GetSelectedIndex() == 1);
    FARO_EXPECT(!Model.IsModified()); // sin la copia vuelve a ser lo guardado: no hay nada que preguntar al cerrar
    FARO_EXPECT(Model.Undo() && Model.Undo() && Model.Undo());
    FARO_EXPECT(!Model.Undo());
    FARO_EXPECT(!Model.IsModified() && Model.GetSelected()->EmitterName == First);
    FARO_EXPECT(Model.Redo() && Model.Redo() && Model.GetEmitterCount() == 3);
    FARO_EXPECT(Model.ToggleEnabled()); // un cambio nuevo olvida lo que se podía rehacer
    FARO_EXPECT(!Model.Redo());
}

FARO_TEST(EffectModel, DetailsEditsAreStepsAndKeepTheObject)
{
    FEffectModel Model;
    Model.SetSystem(FParticleSystem::MakeSparks());
    UParticleEmitterObject* const Object = Model.GetSelected();
    const uint64 Structure = Model.GetStructure();
    const float Before = Object->Spawn.Rate;
    for (int32 Index = 0; Index < 3; ++Index) // la tecla mantenida: un solo paso
    {
        Model.BeginChange(FString("Cambiar Ritmo"), Index > 0);
        Object->Spawn.Rate += 5.0f;
        FARO_EXPECT(Model.EndChange());
    }
    Model.BeginChange(FString("Nada"), false);
    FARO_EXPECT(!Model.EndChange());
    FARO_EXPECT(Model.GetUndoLabel() == FString("Cambiar Ritmo"));
    FARO_EXPECT(Model.GetStructure() == Structure); // la vista no vuelve a empezar
    FARO_EXPECT(Model.Undo());
    FARO_EXPECT(Model.GetSelected() == Object && Object->Spawn.Rate == Before); // Detalles no pierde el sitio
    FARO_EXPECT(!Model.Undo());
}

FARO_TEST(EffectModel, StopsAtEmitterLimitAndSurvivesEmpty)
{
    FEffectModel Model;
    Model.SetSystem({});
    FARO_EXPECT(Model.GetSelected() == nullptr && !Model.Delete() && !Model.ToggleEnabled() && !Model.Duplicate());
    FARO_EXPECT(Model.Check().size() == 1); // sin emisores
    for (int32 Index = 0; Index < MaxParticleEmitters; ++Index)
    {
        FARO_EXPECT(Model.Add({}));
    }
    FARO_EXPECT(!Model.Add({}));
    while (Model.Delete())
    {
    }
    FARO_EXPECT(Model.GetEmitterCount() == 0 && Model.GetSelection() == FEffectRef{});
}

FARO_TEST(EffectModel, RowsNestModulesAndSelectionFollows)
{
    FEffectModel Model;
    Model.SetSystem(FParticleSystem::MakeFire());
    const TArray<FEffectRow> Rows = Model.BuildRows();
    FARO_EXPECT(Rows.size() == 1 + 2 * EffectModuleCount);
    if (Rows.size() < 3)
    {
        return;
    }
    FARO_EXPECT(Rows[0].Depth == 0 && Rows[1].Depth == 1 && Rows[2].Depth == 2);
    for (const FEffectRow& Row : Rows)
    {
        FARO_EXPECT(!Row.Text.IsEmpty() && Model.Select(Row.Ref));
    }
    FARO_EXPECT(!Model.Select({9999, EEffectModule::General}));
    FARO_EXPECT(!Model.Select({0, EEffectModule::Color}));
}

FARO_TEST(EffectModel, ExamplesHaveNoProblemsAndMistakesAreTold)
{
    FEffectModel Model;
    for (const FParticleSystem& System : {FParticleSystem::MakeFire(), FParticleSystem::MakeSparks()})
    {
        Model.SetSystem(System);
        FARO_EXPECT(Model.Check().empty());
    }
    FParticleEmitter Emitter;
    Emitter.Spawn.Rate = 0.0f;
    Emitter.Spawn.BurstCount = 0;
    Emitter.Color.Opacity = 0.0f;
    Model.SetSystem({{Emitter}});
    FARO_EXPECT(Model.Check().size() == 2);
    Emitter = {};
    Emitter.Spawn.BurstCount = 10;
    Emitter.Spawn.BurstInterval = 0.2f; // destellaría cinco veces por segundo
    Model.SetSystem({{Emitter}});
    FARO_EXPECT(Model.Check().size() == 1);
}

FARO_TEST(EffectModel, PreviewIsToldInWords)
{
    FParticleSystemInstance Instance;
    const FString Empty = DescribeEffectPreview(Instance);
    FARO_EXPECT(!Empty.IsEmpty());
    Instance.SetSystem(std::make_shared<const FParticleSystem>(FParticleSystem::MakeFire()));
    for (int32 Index = 0; Index < 30; ++Index)
    {
        Instance.Update(1.0f / 30.0f, FTransform(), false);
    }
    const FString Told = DescribeEffectPreview(Instance);
    FARO_EXPECT(Told != Empty);
    TArray<Renderer::FParticleSprite> Sprites;
    Instance.AppendSprites(Sprites);
    FARO_EXPECT(Contains(Told, std::to_string(Sprites.size()).c_str()));
    // Cambiar un valor no vuelve a empezar; cambiar la lista de emisores, sí.
    const int32 Count = Instance.GetParticleCount();
    FParticleSystem Changed = FParticleSystem::MakeFire();
    Changed.Emitters[0].Spawn.MaxParticles = 1; // menos sitio que partículas vivas
    Instance.ReplaceSystem(std::make_shared<const FParticleSystem>(Changed));
    FARO_EXPECT(Instance.GetParticleCount() == Count);
    Instance.Update(1.0f / 30.0f, FTransform(), false);
    FARO_EXPECT(Instance.GetParticleCount() <= Count);
    Changed.Emitters.pop_back();
    Instance.ReplaceSystem(std::make_shared<const FParticleSystem>(Changed));
    FARO_EXPECT(Instance.GetParticleCount() == 0);
}

FARO_TEST(EffectModel, BlankNameGetsReplaced)
{
    FEffectModel Model;
    Model.SetSystem(FParticleSystem::MakeSparks());
    Model.BeginChange(FString("Cambiar Nombre"), false);
    Model.GetSelected()->EmitterName = "  ";
    FARO_EXPECT(Model.EndChange());
    FARO_EXPECT(!Model.GetSelected()->EmitterName.TrimStartAndEnd().IsEmpty());
}
