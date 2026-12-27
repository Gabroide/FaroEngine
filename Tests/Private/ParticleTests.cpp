// ParticleTests.cpp — partículas (etapa 13C): simulación, destellos, «reducir animaciones», disco, componente y dibujo.
#include "TestFramework.h"

#include <algorithm>
#include <cmath>

#include "Components/ParticleSystemComponent.h"
#include "Effects/ParticleSystem.h"
#include "GameFramework/World.h"
#include "GameFramework/WorldRenderScene.h"
#include "MeshScene.h"
#include "Object/GarbageCollector.h"

using namespace Faro;

namespace
{
    constexpr float Frame = 1.0f / 60.0f;

    std::shared_ptr<const FParticleSystem> Share(FParticleSystem System) { return std::make_shared<const FParticleSystem>(std::move(System)); }

    // Un emisor quieto y sin azar en lo que se mide.
    FParticleEmitter MakePlain()
    {
        FParticleEmitter Emitter;
        Emitter.Name = "Prueba";
        Emitter.Spawn.Rate = 0.0f;
        Emitter.Spawn.Shape = EParticleShape::Point;
        Emitter.Spawn.MinLifetime = Emitter.Spawn.MaxLifetime = 1.0f;
        Emitter.Velocity.ConeAngle = 0.0f;
        Emitter.Velocity.MinSpeed = Emitter.Velocity.MaxSpeed = 100.0f;
        Emitter.Color.FadeIn = Emitter.Color.FadeOut = 0.0f;
        Emitter.Size.Variation = 0.0f;
        return Emitter;
    }

    TArray<Renderer::FParticleSprite> GetSprites(const FParticleSystemInstance& Instance)
    {
        TArray<Renderer::FParticleSprite> Sprites;
        Instance.AppendSprites(Sprites);
        return Sprites;
    }

    void Run(FParticleSystemInstance& Instance, float Seconds, bool bReduce = false)
    {
        for (int32 Index = 0; Index < static_cast<int32>(std::lround(Seconds / Frame)); ++Index)
        {
            Instance.Update(Frame, FTransform(), bReduce);
        }
    }

    // Cuántas veces por segundo, como mucho, la luz sube más de Rise (parte del máximo) tras haber bajado otro tanto.
    int32 CountFlashes(FParticleSystemInstance& Instance, float Seconds, bool bReduce, float Rise = 0.5f)
    {
        TArray<float> Lights;
        for (int32 Index = 0; Index < static_cast<int32>(Seconds / Frame); ++Index)
        {
            Instance.Update(Frame, FTransform(), bReduce);
            Lights.push_back(Instance.GetShownLight());
        }
        const float Step = *std::ranges::max_element(Lights) * Rise;
        TArray<size_t> Flashes;
        float Low = 0.0f;
        float High = 0.0f;
        bool bUp = false;
        for (size_t Index = 0; Index < Lights.size() && Step > 0.0f; ++Index)
        {
            const float Light = Lights[Index];
            if (!bUp && Light - Low > Step)
            {
                bUp = true;
                High = Light;
                Flashes.push_back(Index);
            }
            else if (bUp && High - Light > Step)
            {
                bUp = false;
                Low = Light;
            }
            Low = std::min(Low, Light);
            High = std::max(High, Light);
        }
        int32 Worst = 0;
        for (size_t First = 0; First < Flashes.size(); ++First)
        {
            size_t Last = First;
            while (Last < Flashes.size() && Flashes[Last] - Flashes[First] < 60)
            {
                ++Last;
            }
            Worst = std::max(Worst, static_cast<int32>(Last - First));
        }
        return Worst;
    }
}

FARO_TEST(Particles, RateLifetimeAndLimit)
{
    FParticleEmitter Emitter = MakePlain();
    Emitter.Spawn.Rate = 60.0f;
    FParticleSystemInstance Instance;
    Instance.SetSystem(Share({{Emitter}}));
    Run(Instance, 3.0f);
    FARO_EXPECT(std::abs(Instance.GetParticleCount() - 60) <= 3); // nacen 60 por segundo y viven uno
    Instance.SetEmitting(false);
    Run(Instance, 0.5f);
    FARO_EXPECT(Instance.GetParticleCount() > 0);
    Run(Instance, 0.7f);
    FARO_EXPECT(Instance.GetParticleCount() == 0);

    Emitter.Spawn.MaxParticles = 10;
    Instance.SetEmitting(true);
    Instance.SetSystem(Share({{Emitter}}));
    Run(Instance, 2.0f);
    FARO_EXPECT(Instance.GetParticleCount() == 10);

    Emitter.bEnabled = false;
    Instance.SetSystem(Share({{Emitter}}));
    Run(Instance, 1.0f);
    FARO_EXPECT(Instance.GetParticleCount() == 0);
}

FARO_TEST(Particles, VelocityModule)
{
    FParticleEmitter Emitter = MakePlain();
    Emitter.Spawn.BurstCount = 1;
    Emitter.Spawn.BurstInterval = 0.0f;
    FParticleSystemInstance Instance;
    Instance.SetSystem(Share({{Emitter}}));
    Run(Instance, 0.5f);
    TArray<Renderer::FParticleSprite> Sprites = GetSprites(Instance);
    FARO_EXPECT(Sprites.size() == 1);
    if (!Sprites.empty())
    {
        FARO_EXPECT_NEAR(Sprites[0].Position.Z, 50.0f, 3.0f);
        FARO_EXPECT_NEAR(Sprites[0].Position.X, 0.0f, 0.01f);
    }

    // Con gravedad acaba por debajo; la dirección gira con el efecto, pero la gravedad no.
    Emitter.Velocity.Gravity = 1000.0f;
    Instance.SetSystem(Share({{Emitter}}));
    FTransform Turned(FRotator(0.0f, 0.0f, 90.0f), FVector3(10.0f, 0.0f, 0.0f), FVector3::One);
    for (int32 Index = 0; Index < 30; ++Index)
    {
        Instance.Update(Frame, Turned, false);
    }
    Sprites = GetSprites(Instance);
    FARO_EXPECT(Sprites.size() == 1);
    if (!Sprites.empty())
    {
        FARO_EXPECT(Sprites[0].Position.Z < -90.0f);
        FARO_EXPECT_NEAR(std::abs(Sprites[0].Position.Y), 50.0f, 3.0f);
    }
}

FARO_TEST(Particles, ColorAndSizeOverLife)
{
    FParticleEmitter Emitter = MakePlain();
    Emitter.Spawn.BurstCount = 1;
    Emitter.Spawn.BurstInterval = 0.0f;
    Emitter.Color.StartColor = {1, 0, 0, 1};
    Emitter.Color.MiddleColor = {0, 1, 0, 1};
    Emitter.Color.EndColor = {0, 0, 1, 1};
    Emitter.Color.FadeOut = 0.5f;
    Emitter.Size.StartSize = 10.0f;
    Emitter.Size.EndSize = 30.0f;
    FParticleSystemInstance Instance;
    Instance.SetSystem(Share({{Emitter}}));
    Instance.Update(Frame, FTransform(), false);
    TArray<Renderer::FParticleSprite> Sprites = GetSprites(Instance);
    FARO_EXPECT(Sprites.size() == 1 && Sprites[0].Color.R > 0.9f && Sprites[0].Size < 11.0f);
    Run(Instance, 0.5f - Frame);
    Sprites = GetSprites(Instance);
    FARO_EXPECT(Sprites.size() == 1 && Sprites[0].Color.G > 0.9f && std::abs(Sprites[0].Size - 20.0f) < 1.0f);
    Run(Instance, 0.4f);
    Sprites = GetSprites(Instance);
    FARO_EXPECT(Sprites.size() == 1 && Sprites[0].Color.B > 0.7f && Sprites[0].Color.A < 0.3f);
}

FARO_TEST(Particles, SameSeedSameResult)
{
    FParticleSystemInstance A;
    FParticleSystemInstance B;
    FParticleSystemInstance C;
    A.SetSystem(Share(FParticleSystem::MakeFire()), 7);
    B.SetSystem(Share(FParticleSystem::MakeFire()), 7);
    C.SetSystem(Share(FParticleSystem::MakeFire()), 8);
    for (FParticleSystemInstance* const One : {&A, &B, &C})
    {
        Run(*One, 1.0f);
    }
    const auto First = GetSprites(A);
    const auto Second = GetSprites(B);
    const auto Third = GetSprites(C);
    FARO_EXPECT(!First.empty() && First.size() == Second.size());
    FARO_EXPECT(!First.empty() && !Second.empty() && !Third.empty() && First[0].Position == Second[0].Position && !(First[0].Position == Third[0].Position));
}

FARO_TEST(Particles, NeverFlashesTooOften)
{
    // El peor caso a propósito: destellos cortos y seguidos con los dos medios de aparición.
    FParticleEmitter Strobe = MakePlain();
    Strobe.Spawn.MinLifetime = Strobe.Spawn.MaxLifetime = 0.1f;
    Strobe.Spawn.Rate = 6.0f;
    FParticleEmitter Bursts = Strobe;
    Bursts.Spawn.Rate = 0.0f;
    Bursts.Spawn.BurstCount = 50;
    Bursts.Spawn.BurstInterval = 0.1f;
    for (const FParticleSystem& System : {FParticleSystem{{Strobe}}, FParticleSystem{{Bursts}}, FParticleSystem{{Strobe, Bursts}}, FParticleSystem::MakeFire(), FParticleSystem::MakeSparks()})
    {
        for (const bool bReduce : {false, true})
        {
            FParticleSystemInstance Instance;
            Instance.SetSystem(Share(System));
            FARO_EXPECT(CountFlashes(Instance, 20.0f, bReduce) <= 2);
        }
    }
    // Tampoco reiniciando sin parar.
    FParticleSystemInstance Instance;
    Instance.SetSystem(Share({{Bursts}}));
    int32 Bright = 0;
    for (int32 Index = 0; Index < 60; ++Index)
    {
        if (Index % 10 == 0)
        {
            Instance.Restart();
        }
        const float Before = Instance.GetShownLight();
        Instance.Update(Frame, FTransform(), false);
        Bright += Instance.GetShownLight() > Before + 2500.0f ? 1 : 0; // la mitad de una ráfaga
    }
    FARO_EXPECT(Bright <= 2);
}

FARO_TEST(Particles, ReducedMotionIsCalmButVisible)
{
    for (const FParticleSystem& System : {FParticleSystem::MakeFire(), FParticleSystem::MakeSparks()})
    {
        FParticleSystemInstance Full;
        FParticleSystemInstance Reduced;
        Full.SetSystem(Share(System));
        Reduced.SetSystem(Share(System));
        int32 FullCount = 0;
        int32 ReducedCount = 0;
        int32 Largest = 0;
        for (int32 Index = 0; Index < 600; ++Index)
        {
            Full.Update(Frame, FTransform(), false);
            const int32 Before = Reduced.GetParticleCount();
            Reduced.Update(Frame, FTransform(), true);
            Largest = std::max(Largest, Reduced.GetParticleCount() - Before);
            FullCount += Full.GetParticleCount();
            ReducedCount += Reduced.GetParticleCount();
        }
        FARO_EXPECT(ReducedCount > 0 && ReducedCount < FullCount * 6 / 10);
        FARO_EXPECT(Largest <= 2); // ninguna ráfaga
        FARO_EXPECT(Reduced.GetShownLight() > 0.0f);
        for (const Renderer::FParticleSprite& Sprite : GetSprites(Reduced))
        {
            FARO_EXPECT(Sprite.Stretch == FVector3(0.0f));
        }
    }
}

FARO_TEST(Particles, PayloadRoundTripAndDamage)
{
    const FParticleSystem Fire = FParticleSystem::MakeFire();
    const std::vector<uint8> Bytes = WriteParticlePayload(Fire);
    FParticleSystem Read;
    FString Error;
    FARO_EXPECT(ReadParticlePayload(Bytes, Read, Error) && WriteParticlePayload(Read) == Bytes);
    FARO_EXPECT(Read.Emitters.size() == 2 && Read.Emitters[0].Color.Blend == EParticleBlend::Additive);

    const auto ReadText = [&](std::string_view Text) { return ReadParticlePayload({reinterpret_cast<const uint8*>(Text.data()), Text.size()}, Read, Error); };
    FARO_EXPECT(!ReadText("{") && !Error.IsEmpty());
    FARO_EXPECT(!ReadText(R"({"Version":1})"));
    FARO_EXPECT(!ReadText(R"({"Version":99,"Emitters":[]})"));
    FARO_EXPECT(Read.Emitters.size() == 2); // un fallo no toca lo que había
    // Valores imposibles escritos a mano: se llevan al margen.
    FARO_EXPECT(ReadText(R"({"Version":1,"Emitters":[{"Name":"X","Spawn":{"Rate":1e9,"MinLifetime":-5,"MaxParticles":99999999}}]})"));
    FARO_EXPECT(Read.Emitters.size() == 1 && Read.Emitters[0].Spawn.Rate == 1000.0f && Read.Emitters[0].Spawn.MinLifetime == 0.1f && Read.Emitters[0].Spawn.MaxParticles == 2000);
}

FARO_TEST(Particles, ComponentReachesTheRenderScene)
{
    UWorld* const World = UWorld::CreateWorld("Particulas");
    AActor* const Actor = World->SpawnActorDeferred<AActor>(FVector3(100.0f, 0.0f, 0.0f));
    auto* const Effect = Actor->CreateDefaultSubobject<UParticleSystemComponent>("Efecto");
    Actor->SetRootComponent(Effect);
    Actor->SetActorLocation(FVector3(100.0f, 0.0f, 0.0f));
    World->FinishSpawning(Actor);
    Effect->SetParticleSystem(Share(FParticleSystem::MakeFire()));
    World->BeginPlay();
    for (int32 Index = 0; Index < 60; ++Index)
    {
        World->Tick(Frame);
    }
    const FWorldRenderScene Scene = GatherWorldRenderScene(*World);
    FARO_EXPECT(!Scene.Particles.empty() && std::abs(Scene.Particles[0].Position.X - 100.0f) < 60.0f);
    Effect->SetVisibility(false);
    FARO_EXPECT(GatherWorldRenderScene(*World).Particles.empty());
    Effect->SetVisibility(true);
    Effect->StopEffect();
    for (int32 Index = 0; Index < 240; ++Index)
    {
        World->Tick(Frame);
    }
    FARO_EXPECT(GatherWorldRenderScene(*World).Particles.empty());
    World->DestroyWorld();
    FGarbageCollector::Collect(); // otras pruebas cuentan los objetos vivos
}

FARO_TEST(Particles, SortedPremultipliedAndHighContrast)
{
    using namespace Faro::Renderer;
    FCamera Camera; // en el origen, mirando a +X
    FSceneStyle Style;
    FParticleSprite Near{.Position = FVector3(100, 0, 0), .Size = 10.0f, .Color = {1, 1, 1, 0.5f}};
    FParticleSprite Far = Near;
    Far.Position.X = 300.0f;
    Far.bAdditive = true;
    const TArray<FParticleVertex> Vertices = BuildParticleVertices({Near, Far}, Camera, Style);
    FARO_EXPECT(Vertices.size() == 12);
    if (Vertices.size() == 12)
    {
        FARO_EXPECT(Vertices[0].Position[0] > 200.0f && Vertices[6].Position[0] < 200.0f); // la lejana, primero
        FARO_EXPECT(Vertices[0].Color[3] == 0.0f);                                          // aditiva: no tapa
        FARO_EXPECT_NEAR(Vertices[6].Color[3], 0.5f, 0.001f);
        FARO_EXPECT_NEAR(Vertices[6].Color[0], 0.5f, 0.001f);
    }
    // Alto contraste: solo el color de primer plano, y la opacidad se vuelve tamaño.
    Style.bHighContrast = true;
    Style.Foreground = {1, 1, 0, 1};
    const TArray<FParticleVertex> Contrast = BuildParticleVertices({Near}, Camera, Style);
    FARO_EXPECT(Contrast.size() == 6 && Contrast[0].Color[2] == 0.0f && Contrast[0].Color[3] == 1.0f && std::abs(Contrast[0].Position[1]) < 4.0f);
}

FARO_TEST(Particles, DrawnBehindAndInFrontOfTheScene)
{
    using namespace Faro::Renderer;
    constexpr uint32 Size = 64;
    FRenderDevice Device;
    FShaderLibrary Shaders;
    FRenderDeviceDesc Desc;
    Desc.bUseWarp = true;
    Desc.bDebugLayer = true;
    FARO_EXPECT(Device.Initialize(Desc) && Shaders.Initialize(Device));
    FParticleRenderer Particles;
    FARO_EXPECT(Particles.Initialize(Device, Shaders));
    FRenderTarget Target;
    FARO_EXPECT(Target.Create(Device.GetDevice(), Size, Size, true));
    ID3D11DeviceContext* const Context = Device.GetContext();
    FCamera Camera;
    FSceneStyle Style;
    Style.Background = {0, 0, 0, 1};
    const auto Draw = [&](const TArray<FParticleSprite>& Sprites)
    {
        TArray<FColor> Pixels;
        Target.Bind(Context);
        Target.Clear(Context, Style.Background);
        Particles.Render(Device.GetDevice(), Context, Target, Sprites, Camera, Style);
        FARO_EXPECT(Target.ReadPixels(Device.GetDevice(), Context, Pixels) && Pixels.size() == Size * Size);
        return Pixels.size() == Size * Size ? Pixels[Size * Size / 2 + Size / 2] : FColor();
    };
    const FParticleSprite Red{.Position = FVector3(100, 0, 0), .Size = 60.0f, .Color = {1, 0, 0, 1}};
    FParticleSprite Blue{.Position = FVector3(200, 0, 0), .Size = 120.0f, .Color = {0, 0, 1, 1}};
    const FColor Alone = Draw({Red});
    FARO_EXPECT(Alone.R > 230 && Alone.B < 10);
    const FColor Covered = Draw({Red, Blue}); // la normal de delante tapa la de detrás, venga en el orden que venga
    FARO_EXPECT(Covered.R > 230 && Covered.B < 25);
    FParticleSprite Glow = Red;
    Glow.bAdditive = true;
    const FColor Added = Draw({Glow, Blue}); // la aditiva suma
    FARO_EXPECT(Added.R > 230 && Added.B > 200);
    Style.bHighContrast = true;
    Style.Foreground = {1, 1, 0, 1};
    const FColor Contrast = Draw({Red});
    FARO_EXPECT(Contrast.R == 255 && Contrast.G == 255 && Contrast.B == 0);
    FARO_EXPECT(Draw({}) == FColor(0, 0, 0));
}
