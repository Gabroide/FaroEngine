// ParticleSystem.cpp — ver ParticleSystem.h.
#include "Effects/ParticleSystem.h"

#include <algorithm>
#include <cmath>

#include "Serialization/JsonSerializer.h"

namespace Faro
{
    FARO_IMPLEMENT_ENUM(EParticleShape);
    FARO_IMPLEMENT_ENUM(EParticleBlend);
    FARO_IMPLEMENT_STRUCT(FParticleSpawnModule);
    FARO_IMPLEMENT_STRUCT(FParticleVelocityModule);
    FARO_IMPLEMENT_STRUCT(FParticleColorModule);
    FARO_IMPLEMENT_STRUCT(FParticleSizeModule);
    FARO_IMPLEMENT_STRUCT(FParticleEmitter);

    namespace
    {
        constexpr int32 PayloadVersion = 1;
        // Con pasos más largos una partícula rápida daría saltos, y la gravedad saldría distinta a pocos FPS.
        constexpr float MaxStepSeconds = 1.0f / 30.0f;
        // Tras un parón (un diálogo, un depurador) no se recupera todo el tiempo perdido.
        constexpr float MaxUpdateSeconds = 0.25f;

        void Limit(float& Value, float Min, float Max, float Fallback) { Value = std::isfinite(Value) ? FMath::Clamp(Value, Min, Max) : Fallback; }
        void Limit(int32& Value, int32 Min, int32 Max) { Value = FMath::Clamp(Value, Min, Max); }
        void Limit(FLinearColor& Color)
        {
            for (float* const Channel : {&Color.R, &Color.G, &Color.B, &Color.A})
            {
                Limit(*Channel, 0.0f, 1.0f, 1.0f);
            }
        }

        FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float Alpha) { return A * (1.0f - Alpha) + B * Alpha; }

        float GetOpacity(const FParticleColorModule& Module, float Life)
        {
            float Opacity = Module.Opacity;
            if (Life < Module.FadeIn)
            {
                Opacity *= Life / Module.FadeIn;
            }
            if (Life > 1.0f - Module.FadeOut)
            {
                Opacity *= (1.0f - Life) / Module.FadeOut;
            }
            return Opacity;
        }
        float GetSize(const FParticleSizeModule& Module, float Life) { return FMath::Lerp(Module.StartSize, Module.EndSize, Life); }

        float GetBurstInterval(const FParticleSpawnModule& Module) { return FMath::Max(Module.BurstInterval, FFlashLimiter::MinFlashSeconds); }
    }

    void FParticleEmitter::Sanitize()
    {
        Limit(Spawn.Rate, 0.0f, 1000.0f, 0.0f);
        Limit(Spawn.BurstCount, 0, 1000);
        Limit(Spawn.BurstInterval, 0.0f, 60.0f, 1.0f);
        Limit(Spawn.Radius, 0.0f, 5000.0f, 0.0f);
        Limit(Spawn.MinLifetime, 0.1f, 30.0f, 1.0f);
        Limit(Spawn.MaxLifetime, 0.1f, 30.0f, 1.0f);
        Limit(Spawn.MaxParticles, 1, 2000);
        for (float* const Axis : {&Velocity.Direction.X, &Velocity.Direction.Y, &Velocity.Direction.Z})
        {
            Limit(*Axis, -1.0e4f, 1.0e4f, 0.0f);
        }
        Limit(Velocity.ConeAngle, 0.0f, 180.0f, 0.0f);
        Limit(Velocity.MinSpeed, 0.0f, 5000.0f, 0.0f);
        Limit(Velocity.MaxSpeed, 0.0f, 5000.0f, 0.0f);
        Limit(Velocity.Gravity, -5000.0f, 5000.0f, 0.0f);
        Limit(Velocity.Drag, 0.0f, 20.0f, 0.0f);
        Limit(Color.StartColor);
        Limit(Color.MiddleColor);
        Limit(Color.EndColor);
        Limit(Color.Opacity, 0.0f, 1.0f, 1.0f);
        Limit(Color.FadeIn, 0.0f, 1.0f, 0.0f);
        Limit(Color.FadeOut, 0.0f, 1.0f, 0.0f);
        Limit(Size.StartSize, 0.0f, 1000.0f, 10.0f);
        Limit(Size.EndSize, 0.0f, 1000.0f, 10.0f);
        Limit(Size.Variation, 0.0f, 1.0f, 0.0f);
        Limit(Size.Trail, 0.0f, 1.0f, 0.0f);
    }

    // --- Ejemplos ---------------------------------------------------------------------------------

    FParticleSystem FParticleSystem::MakeFire()
    {
        FParticleEmitter Flames;
        Flames.Name = FARO_TEXT("Particulas", "Llamas", "Llamas").ToString();
        Flames.Spawn.Rate = 45.0f;
        Flames.Spawn.Radius = 16.0f;
        Flames.Spawn.MinLifetime = 0.6f;
        Flames.Spawn.MaxLifetime = 1.1f;
        Flames.Velocity.ConeAngle = 12.0f;
        Flames.Velocity.MinSpeed = 60.0f;
        Flames.Velocity.MaxSpeed = 110.0f;
        Flames.Velocity.Gravity = -60.0f; // el aire caliente acelera hacia arriba
        Flames.Color.StartColor = FColor::FromHex(0xFFD060).ToLinear();
        Flames.Color.MiddleColor = FColor::FromHex(0xFF7010).ToLinear();
        Flames.Color.EndColor = FColor::FromHex(0xB01808).ToLinear();
        Flames.Color.Opacity = 0.55f;
        Flames.Color.FadeIn = 0.2f;
        Flames.Color.FadeOut = 0.6f;
        Flames.Color.Blend = EParticleBlend::Additive;
        Flames.Size.StartSize = 34.0f;
        Flames.Size.EndSize = 8.0f;

        FParticleEmitter Smoke;
        Smoke.Name = FARO_TEXT("Particulas", "Humo", "Humo").ToString();
        Smoke.Spawn.Rate = 6.0f;
        Smoke.Spawn.Radius = 10.0f;
        Smoke.Spawn.MinLifetime = 1.8f;
        Smoke.Spawn.MaxLifetime = 2.6f;
        Smoke.Velocity.ConeAngle = 10.0f;
        Smoke.Velocity.MinSpeed = 70.0f;
        Smoke.Velocity.MaxSpeed = 95.0f;
        Smoke.Color.StartColor = FColor::FromHex(0x505050).ToLinear();
        Smoke.Color.MiddleColor = FColor::FromHex(0x707070).ToLinear();
        Smoke.Color.EndColor = FColor::FromHex(0x909090).ToLinear();
        Smoke.Color.Opacity = 0.22f;
        Smoke.Color.FadeIn = 0.4f;
        Smoke.Size.StartSize = 24.0f;
        Smoke.Size.EndSize = 70.0f;

        return {{Flames, Smoke}};
    }

    FParticleSystem FParticleSystem::MakeSparks()
    {
        FParticleEmitter Sparks;
        Sparks.Name = FARO_TEXT("Particulas", "Chispas", "Chispas").ToString();
        Sparks.Spawn.Rate = 12.0f;
        Sparks.Spawn.BurstCount = 18;
        Sparks.Spawn.BurstInterval = 1.6f;
        Sparks.Spawn.Shape = EParticleShape::Point;
        Sparks.Spawn.MinLifetime = 0.5f;
        Sparks.Spawn.MaxLifetime = 1.1f;
        Sparks.Velocity.ConeAngle = 50.0f;
        Sparks.Velocity.MinSpeed = 180.0f;
        Sparks.Velocity.MaxSpeed = 380.0f;
        Sparks.Velocity.Gravity = 700.0f;
        Sparks.Velocity.Drag = 0.6f;
        Sparks.Color.StartColor = FColor::FromHex(0xFFF0C0).ToLinear();
        Sparks.Color.MiddleColor = FColor::FromHex(0xFFB030).ToLinear();
        Sparks.Color.EndColor = FColor::FromHex(0xD04010).ToLinear();
        Sparks.Color.FadeIn = 0.0f;
        Sparks.Color.FadeOut = 0.4f;
        Sparks.Color.Blend = EParticleBlend::Additive;
        Sparks.Size.StartSize = 5.0f;
        Sparks.Size.EndSize = 2.0f;
        Sparks.Size.Trail = 0.04f;
        return {{Sparks}};
    }

    // --- Disco ------------------------------------------------------------------------------------

    std::vector<uint8> WriteParticlePayload(const FParticleSystem& System)
    {
        FJsonValue Json = FJsonValue::MakeObject();
        Json.Add("Version", FJsonValue::MakeNumber(PayloadVersion));
        FJsonValue Emitters = FJsonValue::MakeArray();
        for (const FParticleEmitter& Emitter : System.Emitters)
        {
            Emitters.Add(FJsonSerializer::StructToJson(FParticleEmitter::StaticStruct(), &Emitter, false));
        }
        Json.Add("Emitters", std::move(Emitters));
        const FString Result = Json.ToString(false);
        return {Result.View().begin(), Result.View().end()};
    }

    bool ReadParticlePayload(std::span<const uint8> Bytes, FParticleSystem& Out, FString& OutError)
    {
        FJsonValue Json;
        if (!FJsonValue::Parse(std::string_view(reinterpret_cast<const char*>(Bytes.data()), Bytes.size()), Json, &OutError))
        {
            return false;
        }
        const FJsonValue* const Version = Json.Find("Version");
        if (Version != nullptr && Version->AsNumber() > PayloadVersion)
        {
            OutError = FARO_TEXT("Particulas", "VersionNueva", "El efecto se guardó con una versión más nueva del motor.").ToString();
            return false;
        }
        const FJsonValue* const Emitters = Json.Find("Emitters");
        if (Emitters == nullptr || !Emitters->IsArray() || Emitters->Num() > MaxParticleEmitters)
        {
            OutError = FARO_TEXT("Particulas", "ArchivoDanado", "Los datos del efecto están dañados.").ToString();
            return false;
        }
        FParticleSystem Result;
        for (int32 Index = 0; Index < Emitters->Num(); ++Index)
        {
            FParticleEmitter Emitter;
            if (!FJsonSerializer::JsonToStruct(Emitters->GetChild(Index), FParticleEmitter::StaticStruct(), &Emitter, &OutError))
            {
                return false;
            }
            Emitter.Sanitize();
            Result.Emitters.push_back(std::move(Emitter));
        }
        Out = std::move(Result);
        return true;
    }

    std::shared_ptr<const FParticleSystem> LoadParticleSystem(const FGuid& Id, const FAssetLoader& Loader, FString& OutError)
    {
        if (!Id.IsValid())
        {
            OutError = FARO_TEXT("Particulas", "NoEsta", "No existe ese recurso.").ToString();
            return nullptr;
        }
        FAsset Asset;
        if (!Loader(Id, Asset, OutError))
        {
            return nullptr;
        }
        if (Asset.Header.Type != EAssetType::ParticleSystem)
        {
            OutError = FARO_TEXT("Particulas", "OtroTipo", "El recurso no es un efecto de partículas.").ToString();
            return nullptr;
        }
        auto System = std::make_shared<FParticleSystem>();
        return ReadParticlePayload(Asset.Payload, *System, OutError) ? System : nullptr;
    }

    // --- Destellos --------------------------------------------------------------------------------

    float FFlashLimiter::Update(float Light, float DeltaSeconds, bool bAllowJump) noexcept
    {
        // Una subida que quepa en esta parte del máximo no se percibe como un destello.
        constexpr float SmallRise = 0.1f;
        // Lo que puede durar la subida de un destello permitido (las partículas de una ráfaga aparecen poco a poco).
        constexpr float JumpSeconds = 0.15f;
        constexpr float PeakMemorySeconds = 3.0f;

        SinceJump += DeltaSeconds;
        Peak = FMath::Max(Light, Peak * std::exp(-DeltaSeconds / PeakMemorySeconds));
        if (Light <= Shown)
        {
            Shown = Light;
            bJumping = false; // bajar cierra el destello: volver a subir ya es otro
            return 1.0f;
        }
        if (bAllowJump && !bJumping && SinceJump >= MinFlashSeconds && Light - Shown > SmallRise * Peak)
        {
            bJumping = true;
            SinceJump = 0.0f;
        }
        bJumping = bJumping && bAllowJump && SinceJump <= JumpSeconds;
        Shown = bJumping ? Light : FMath::Min(Light, Shown + Peak * DeltaSeconds / MinFlashSeconds);
        return Shown / Light;
    }

    // --- Simulación -------------------------------------------------------------------------------

    void FParticleSystemInstance::SetSystem(std::shared_ptr<const FParticleSystem> InSystem, uint32 InSeed)
    {
        System = std::move(InSystem);
        Seed = InSeed;
        Restart();
    }

    void FParticleSystemInstance::ReplaceSystem(std::shared_ptr<const FParticleSystem> InSystem)
    {
        const bool bSameEmitters = InSystem != nullptr && InSystem->Emitters.size() == States.size();
        System = std::move(InSystem);
        if (!bSameEmitters)
        {
            Restart();
        }
    }

    void FParticleSystemInstance::Restart()
    {
        States.clear();
        States.resize(System != nullptr ? System->Emitters.size() : 0);
        RandomState = Seed;
        Time = 0.0f;
        Light = 0.0f;
        Intensity = 1.0f;
    }

    float FParticleSystemInstance::Random() noexcept
    {
        // SplitMix32: pocas operaciones, vale cualquier semilla y no depende de la biblioteca estándar.
        uint32 Value = (RandomState += 0x9E3779B9u);
        Value = (Value ^ (Value >> 16)) * 0x21F0AAADu;
        Value = (Value ^ (Value >> 15)) * 0x735A2D97u;
        Value ^= Value >> 15;
        return static_cast<float>(Value >> 8) / 16777216.0f;
    }

    void FParticleSystemInstance::Update(float DeltaSeconds, const FTransform& Transform, bool bReduceMotion)
    {
        if (System == nullptr || !(DeltaSeconds > 0.0f))
        {
            return;
        }
        bReduced = bReduceMotion;
        const float Real = FMath::Min(DeltaSeconds, MaxUpdateSeconds);
        const float Total = Real * (bReduceMotion ? ReducedTimeScale : 1.0f);
        const int32 Steps = FMath::Max(1, static_cast<int32>(std::ceil(Total / MaxStepSeconds)));
        for (int32 Index = 0; Index < Steps; ++Index)
        {
            Step(Total / static_cast<float>(Steps), Transform, bReduceMotion);
        }

        Light = 0.0f;
        for (size_t Index = 0; Index < States.size(); ++Index)
        {
            const FParticleEmitter& Emitter = System->Emitters[Index];
            for (const FParticle& Particle : States[Index].Particles)
            {
                const float Life = Particle.Age / Particle.Lifetime;
                const float Diameter = GetSize(Emitter.Size, Life) * Particle.SizeScale;
                Light += Diameter * Diameter * GetOpacity(Emitter.Color, Life);
            }
        }
        // En tiempo real, no en el del efecto: los destellos los ve una persona.
        Intensity = Limiter.Update(Light, Real, !bReduceMotion);
    }

    void FParticleSystemInstance::Step(float DeltaSeconds, const FTransform& Transform, bool bReduceMotion)
    {
        for (size_t Index = 0; Index < States.size(); ++Index)
        {
            const FParticleEmitter& Emitter = System->Emitters[Index];
            FEmitterState& State = States[Index];
            const float Keep = std::exp(-Emitter.Velocity.Drag * DeltaSeconds);
            for (FParticle& Particle : State.Particles)
            {
                Particle.Age += DeltaSeconds;
                Particle.Velocity.Z -= Emitter.Velocity.Gravity * DeltaSeconds;
                Particle.Velocity = Particle.Velocity * Keep;
                Particle.Position = Particle.Position + Particle.Velocity * DeltaSeconds;
            }
            std::erase_if(State.Particles, [](const FParticle& Particle) { return Particle.Age >= Particle.Lifetime; });
            if (!bEmitting || !Emitter.bEnabled)
            {
                State.Pending = 0.0f;
                continue;
            }

            const FParticleSpawnModule& Module = Emitter.Spawn;
            const bool bRepeats = Module.BurstInterval > 0.0f;
            float Rate = Module.Rate;
            if (bReduceMotion)
            {
                // Las mismas partículas de las ráfagas, pero goteando.
                const auto Burst = static_cast<float>(Module.BurstCount);
                Rate += bRepeats ? Burst / GetBurstInterval(Module) : Time < ReducedBurstSeconds ? Burst / ReducedBurstSeconds : 0.0f;
                Rate *= ReducedAmount;
                State.bBurstsDone = State.bBurstsDone || !bRepeats; // que no salte de golpe si se quita la preferencia
                State.NextBurst = Time + GetBurstInterval(Module);
            }
            else if (Module.BurstCount > 0 && !State.bBurstsDone && Time >= State.NextBurst)
            {
                Spawn(Emitter, State, Module.BurstCount, 0.0f, Transform);
                State.NextBurst = Time + GetBurstInterval(Module);
                State.bBurstsDone = !bRepeats;
            }
            State.Pending += Rate * DeltaSeconds;
            const float Whole = std::floor(State.Pending);
            State.Pending -= Whole;
            Spawn(Emitter, State, static_cast<int32>(Whole), DeltaSeconds, Transform);
        }
        Time += DeltaSeconds;
    }

    void FParticleSystemInstance::Spawn(const FParticleEmitter& Emitter, FEmitterState& State, int32 Count, float DeltaSeconds, const FTransform& Transform)
    {
        Count = FMath::Min(Count, Emitter.Spawn.MaxParticles - static_cast<int32>(State.Particles.size()));
        // Dos ejes perpendiculares a la dirección, para abrir el cono a su alrededor.
        const FVector3& Wanted = Emitter.Velocity.Direction;
        const float Length = FMath::Sqrt(FVector3::Dot(Wanted, Wanted));
        const FVector3 Axis = Length > 0.0001f ? Wanted * (1.0f / Length) : FVector3(0.0f, 0.0f, 1.0f);
        FVector3 Side = FVector3::Cross(Axis, std::abs(Axis.Z) < 0.9f ? FVector3(0.0f, 0.0f, 1.0f) : FVector3(1.0f, 0.0f, 0.0f));
        Side = Side * (1.0f / FMath::Sqrt(FVector3::Dot(Side, Side)));
        const FVector3 Other = FVector3::Cross(Axis, Side);
        constexpr float TwoPi = 6.2831853f;

        for (int32 Index = 0; Index < Count; ++Index)
        {
            FParticle Particle;
            FVector3 Offset(0.0f);
            if (Emitter.Spawn.Shape != EParticleShape::Point)
            {
                // Reparto uniforme: la raíz evita que se amontonen en el centro.
                const float Angle = Random() * TwoPi;
                const bool bDisc = Emitter.Spawn.Shape == EParticleShape::Disc;
                const float Height = bDisc ? 0.0f : Random(-1.0f, 1.0f);
                const float Ring = FMath::Sqrt(1.0f - Height * Height);
                const float Reach = Emitter.Spawn.Radius * (bDisc ? FMath::Sqrt(Random()) : std::cbrt(Random()));
                Offset = FVector3(std::cos(Angle) * Ring, std::sin(Angle) * Ring, Height) * Reach;
            }
            // Uniforme sobre el casquete, no sobre el ángulo.
            const float Cosine = Random(std::cos(FMath::DegreesToRadians(Emitter.Velocity.ConeAngle)), 1.0f);
            const float Sine = FMath::Sqrt(FMath::Max(0.0f, 1.0f - Cosine * Cosine));
            const float Turn = Random() * TwoPi;
            const FVector3 Direction = Axis * Cosine + Side * (std::cos(Turn) * Sine) + Other * (std::sin(Turn) * Sine);

            Particle.Position = Transform.TransformPosition(Offset);
            // Girada con el efecto, pero sin su escala: agrandarlo no lo acelera.
            Particle.Velocity = Transform.Rotation.RotateVector(Direction) * Random(Emitter.Velocity.MinSpeed, Emitter.Velocity.MaxSpeed);
            Particle.Lifetime = Random(Emitter.Spawn.MinLifetime, Emitter.Spawn.MaxLifetime);
            Particle.SizeScale = 1.0f + Emitter.Size.Variation * Random(-1.0f, 1.0f);
            // Las de un mismo paso no nacen todas a la vez: sin esto saldrían a capas.
            Particle.Age = FMath::Min(DeltaSeconds * Random(), Particle.Lifetime * 0.5f);
            Particle.Position = Particle.Position + Particle.Velocity * Particle.Age;
            State.Particles.push_back(Particle);
        }
    }

    int32 FParticleSystemInstance::GetParticleCount() const noexcept
    {
        size_t Count = 0;
        for (const FEmitterState& State : States)
        {
            Count += State.Particles.size();
        }
        return static_cast<int32>(Count);
    }

    int32 FParticleSystemInstance::GetParticleCount(int32 Emitter) const noexcept
    {
        return Emitter >= 0 && static_cast<size_t>(Emitter) < States.size() ? static_cast<int32>(States[static_cast<size_t>(Emitter)].Particles.size()) : 0;
    }

    void FParticleSystemInstance::AppendSprites(TArray<Renderer::FParticleSprite>& Out) const
    {
        for (size_t Index = 0; Index < States.size(); ++Index)
        {
            const FParticleEmitter& Emitter = System->Emitters[Index];
            const FParticleColorModule& Module = Emitter.Color;
            for (const FParticle& Particle : States[Index].Particles)
            {
                const float Life = Particle.Age / Particle.Lifetime;
                Renderer::FParticleSprite Sprite;
                Sprite.Position = Particle.Position;
                Sprite.Size = GetSize(Emitter.Size, Life) * Particle.SizeScale;
                Sprite.Stretch = bReduced ? FVector3(0.0f) : Particle.Velocity * Emitter.Size.Trail;
                Sprite.Color = Life < 0.5f ? Mix(Module.StartColor, Module.MiddleColor, Life * 2.0f) : Mix(Module.MiddleColor, Module.EndColor, Life * 2.0f - 1.0f);
                Sprite.Color.A = GetOpacity(Module, Life) * Intensity;
                Sprite.bAdditive = Module.Blend == EParticleBlend::Additive;
                Out.push_back(Sprite);
            }
        }
    }
}
