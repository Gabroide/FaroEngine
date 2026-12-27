// ParticleSystem.h — partículas simuladas en la CPU (etapa 13C): fuego, chispas, humo.
//
// Un EFECTO es una lista de emisores. Un EMISOR suelta partículas según cuatro módulos:
//   Aparición  cuántas, desde qué forma y cuánto viven
//   Velocidad  hacia dónde salen y qué las frena o las hace caer
//   Color      tres colores repartidos por la vida, opacidad y modo de mezcla
//   Tamaño     al nacer y al morir, y la estela
//
// FParticleSystemInstance es un efecto en marcha. La misma corre en el juego, en la previsualización del editor y en
// las pruebas. Con la misma semilla y los mismos pasos de tiempo da siempre lo mismo.
//
// SEGURIDAD VISUAL, siempre y no como opción:
//  - DESTELLOS: la luz total del efecto solo puede subir de golpe una vez cada MinFlashSeconds; el resto de subidas
//    son graduales. Un ciclo completo de apagado y encendido no cabe más de 1,43 veces por segundo: las pautas WCAG 2.3.1
//    ponen el límite en 3. Vale para cualquier combinación de módulos, no solo para las ráfagas. Es por efecto: dos efectos
//    juntos pueden sumar el doble, que sigue por debajo del límite.
//  - REDUCIR ANIMACIONES: menos partículas y más lentas, sin estelas, y las ráfagas se vuelven un goteo suave. El efecto
//    no desaparece: que algo arde es información.
#pragma once

#include <memory>
#include <span>

#include "Assets/Asset.h"
#include "Assets/AssetMesh.h" // FAssetLoader
#include "Containers/Array.h"
#include "Math/FaroMath.h"
#include "ParticleRenderer.h"
#include "PropertyUnits.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"

namespace Faro
{
    FARO_ENUM(EParticleShape, uint8, Point, Sphere, Disc);
    FARO_ENUM(EParticleBlend, uint8, Normal, Additive);

    struct FParticleSpawnModule
    {
        FARO_STRUCT(FParticleSpawnModule)

        FARO_PROPERTY("Aparición", float, Rate,
                      .Range(0, 1000).Step(5).Tooltip(FARO_TEXT("Particulas", "Rate.Tooltip", "Cuántas nacen cada segundo, repartidas. Con 0 solo hay ráfagas."))) = 20.0f;
        FARO_PROPERTY("Aparición", int32, BurstCount,
                      .Range(0, 1000).Step(5).Tooltip(FARO_TEXT("Particulas", "BurstCount.Tooltip", "Cuántas nacen a la vez en cada ráfaga. Con 0 no hay ráfagas."))) = 0;
        FARO_PROPERTY("Aparición", float, BurstInterval,
                      .Range(0, 60).Step(0.1).Units(PropertyUnits::Seconds())
                      .Tooltip(FARO_TEXT("Particulas", "BurstInterval.Tooltip",
                                         "Tiempo entre ráfagas. Con 0 hay una sola, al empezar. Nunca van más seguidas de 0,7 segundos, para no provocar destellos."))) = 1.0f;
        FARO_PROPERTY("Aparición", EParticleShape, Shape,
                      .Tooltip(FARO_TEXT("Particulas", "Shape.Tooltip", "De dónde salen: un punto, dentro de una esfera o de un disco horizontal."))) = EParticleShape::Disc;
        FARO_PROPERTY("Aparición", float, Radius,
                      .Range(0, 5000).Step(5).Units(PropertyUnits::Centimeters()).Tooltip(FARO_TEXT("Particulas", "Radius.Tooltip", "Radio de la esfera o del disco."))) = 10.0f;
        FARO_PROPERTY("Aparición", float, MinLifetime,
                      .Range(0.1, 30).Step(0.1).Units(PropertyUnits::Seconds())
                      .Tooltip(FARO_TEXT("Particulas", "Lifetime.Tooltip", "Cada partícula vive un tiempo al azar entre la vida mínima y la máxima."))) = 0.8f;
        FARO_PROPERTY("Aparición", float, MaxLifetime,
                      .Range(0.1, 30).Step(0.1).Units(PropertyUnits::Seconds())
                      .Tooltip(FARO_TEXT("Particulas", "Lifetime.Tooltip", "Cada partícula vive un tiempo al azar entre la vida mínima y la máxima."))) = 1.2f;
        FARO_PROPERTY("Aparición", int32, MaxParticles,
                      .Range(1, 2000).Step(10)
                      .Tooltip(FARO_TEXT("Particulas", "MaxParticles.Tooltip", "Tope de partículas vivas a la vez. Al llegar a él no nacen más hasta que mueren otras."))) = 200;
    };

    struct FParticleVelocityModule
    {
        FARO_STRUCT(FParticleVelocityModule)

        FARO_PROPERTY("Velocidad", FVector3, Direction,
                      .Step(0.1).Tooltip(FARO_TEXT("Particulas", "Direction.Tooltip", "Hacia dónde salen. Z es hacia arriba; solo cuenta la dirección, no la longitud."))) =
            FVector3(0.0f, 0.0f, 1.0f);
        FARO_PROPERTY("Velocidad", float, ConeAngle,
                      .Range(0, 180).Step(5).Units(PropertyUnits::Degrees())
                      .Tooltip(FARO_TEXT("Particulas", "ConeAngle.Tooltip", "Cuánto se abren alrededor de la dirección. 0 es un chorro recto y 180, en todas direcciones."))) = 15.0f;
        FARO_PROPERTY("Velocidad", float, MinSpeed,
                      .Range(0, 5000).Step(10).Units(PropertyUnits::CentimetersPerSecond())
                      .Tooltip(FARO_TEXT("Particulas", "Speed.Tooltip", "Cada partícula sale a una velocidad al azar entre la mínima y la máxima."))) = 60.0f;
        FARO_PROPERTY("Velocidad", float, MaxSpeed,
                      .Range(0, 5000).Step(10).Units(PropertyUnits::CentimetersPerSecond())
                      .Tooltip(FARO_TEXT("Particulas", "Speed.Tooltip", "Cada partícula sale a una velocidad al azar entre la mínima y la máxima."))) = 100.0f;
        FARO_PROPERTY("Velocidad", float, Gravity,
                      .Range(-5000, 5000).Step(10).Units(PropertyUnits::CentimetersPerSecondSquared())
                      .Tooltip(FARO_TEXT("Particulas", "Gravity.Tooltip", "Aceleración hacia abajo. 980 es la de la Tierra; en negativo, las partículas flotan hacia arriba."))) = 0.0f;
        FARO_PROPERTY("Velocidad", float, Drag,
                      .Range(0, 20).Step(0.1).Tooltip(FARO_TEXT("Particulas", "Drag.Tooltip", "Cuánto las frena el aire. Con 0 no se frenan; con 1 pierden dos tercios de la velocidad en un segundo."))) = 0.0f;
    };

    struct FParticleColorModule
    {
        FARO_STRUCT(FParticleColorModule)

        FARO_PROPERTY("Color", FLinearColor, StartColor, .Tooltip(FARO_TEXT("Particulas", "StartColor.Tooltip", "Color al nacer."))) = FLinearColor::White;
        FARO_PROPERTY("Color", FLinearColor, MiddleColor, .Tooltip(FARO_TEXT("Particulas", "MiddleColor.Tooltip", "Color a media vida."))) = FLinearColor::White;
        FARO_PROPERTY("Color", FLinearColor, EndColor, .Tooltip(FARO_TEXT("Particulas", "EndColor.Tooltip", "Color al morir."))) = FLinearColor::White;
        FARO_PROPERTY("Color", float, Opacity,
                      .Range(0, 1).Step(0.05).Tooltip(FARO_TEXT("Particulas", "Opacity.Tooltip", "0 no se ve y 1 es lo más intenso."))) = 1.0f;
        FARO_PROPERTY("Color", float, FadeIn,
                      .Range(0, 1).Step(0.05).Tooltip(FARO_TEXT("Particulas", "FadeIn.Tooltip", "Parte de la vida que tarda en aparecer del todo, de 0 a 1."))) = 0.1f;
        FARO_PROPERTY("Color", float, FadeOut,
                      .Range(0, 1).Step(0.05).Tooltip(FARO_TEXT("Particulas", "FadeOut.Tooltip", "Parte final de la vida en la que se desvanece, de 0 a 1."))) = 0.5f;
        FARO_PROPERTY("Color", EParticleBlend, Blend,
                      .Tooltip(FARO_TEXT("Particulas", "Blend.Tooltip", "Normal tapa lo de detrás, como el humo. Aditiva le suma luz, como el fuego."))) = EParticleBlend::Normal;
    };

    struct FParticleSizeModule
    {
        FARO_STRUCT(FParticleSizeModule)

        FARO_PROPERTY("Tamaño", float, StartSize,
                      .Range(0, 1000).Step(1).Units(PropertyUnits::Centimeters()).Tooltip(FARO_TEXT("Particulas", "StartSize.Tooltip", "Diámetro al nacer."))) = 10.0f;
        FARO_PROPERTY("Tamaño", float, EndSize,
                      .Range(0, 1000).Step(1).Units(PropertyUnits::Centimeters()).Tooltip(FARO_TEXT("Particulas", "EndSize.Tooltip", "Diámetro al morir."))) = 10.0f;
        FARO_PROPERTY("Tamaño", float, Variation,
                      .Range(0, 1).Step(0.05).Tooltip(FARO_TEXT("Particulas", "Variation.Tooltip", "Cuánto varía el tamaño de una a otra. Con 0 son iguales; con 0,5, hasta la mitad más o menos."))) = 0.2f;
        FARO_PROPERTY("Tamaño", float, Trail,
                      .Range(0, 1).Step(0.01).Units(PropertyUnits::Seconds())
                      .Tooltip(FARO_TEXT("Particulas", "Trail.Tooltip", "Estela: se alargan lo que recorren en este tiempo. Con 0 son redondas."))) = 0.0f;
    };

    struct FParticleEmitter
    {
        FARO_STRUCT(FParticleEmitter)

        FARO_PROPERTY("General", FString, Name);
        FARO_PROPERTY("General", bool, bEnabled) = true;
        FARO_PROPERTY("Aparición", FParticleSpawnModule, Spawn);
        FARO_PROPERTY("Velocidad", FParticleVelocityModule, Velocity);
        FARO_PROPERTY("Color", FParticleColorModule, Color);
        FARO_PROPERTY("Tamaño", FParticleSizeModule, Size);

        // Devuelve al margen permitido lo que venga de un archivo editado a mano o de un cambio a medias.
        void Sanitize();
    };

    struct FParticleSystem
    {
        TArray<FParticleEmitter> Emitters;

        [[nodiscard]] static FParticleSystem MakeFire();
        [[nodiscard]] static FParticleSystem MakeSparks();
    };

    inline constexpr int32 MaxParticleEmitters = 16;

    [[nodiscard]] std::vector<uint8> WriteParticlePayload(const FParticleSystem& System);
    // Falso si está dañado o es de una versión posterior; entonces Out no cambia.
    bool ReadParticlePayload(std::span<const uint8> Bytes, FParticleSystem& Out, FString& OutError);
    // Lee el asset Id con Loader. nullptr si no existe, no es un efecto o está dañado.
    [[nodiscard]] std::shared_ptr<const FParticleSystem> LoadParticleSystem(const FGuid& Id, const FAssetLoader& Loader, FString& OutError);

    // Limita lo deprisa que puede encenderse algo (ver SEGURIDAD VISUAL arriba).
    class FFlashLimiter
    {
    public:
        static constexpr float MinFlashSeconds = 0.7f;

        void Reset() noexcept { *this = FFlashLimiter(); }
        // Light: la luz que habría sin límite. Devuelve por cuánto multiplicarla, de 0 a 1. bAllowJump = false: ninguna
        // subida de golpe.
        [[nodiscard]] float Update(float Light, float DeltaSeconds, bool bAllowJump) noexcept;

    private:
        float Shown = 0.0f;
        float Peak = 0.0f;             // la luz máxima reciente: respecto a ella se mide qué es «de golpe»
        float SinceJump = MinFlashSeconds;
        bool bJumping = false;
    };

    class FParticleSystemInstance
    {
    public:
        void SetSystem(std::shared_ptr<const FParticleSystem> InSystem, uint32 InSeed = 1);
        [[nodiscard]] const FParticleSystem* GetSystem() const noexcept { return System.get(); }
        // El mismo efecto con otros valores: si tiene los mismos emisores, las partículas vivas siguen donde estaban.
        void ReplaceSystem(std::shared_ptr<const FParticleSystem> InSystem);
        // Sin partículas y desde el principio. El límite de destellos no se olvida: reiniciar deprisa también destella.
        void Restart();
        // Transform: dónde está el efecto. Las partículas ya nacidas no lo siguen.
        void Update(float DeltaSeconds, const FTransform& Transform, bool bReduceMotion);
        // Falso: no nacen más, pero las vivas terminan su vida.
        void SetEmitting(bool bEmit) noexcept { bEmitting = bEmit; }
        [[nodiscard]] bool IsEmitting() const noexcept { return bEmitting; }

        [[nodiscard]] int32 GetParticleCount() const noexcept;
        [[nodiscard]] int32 GetParticleCount(int32 Emitter) const noexcept;
        [[nodiscard]] float GetTime() const noexcept { return Time; }
        // Las que se ven ahora, en el mundo y con el límite de destellos aplicado.
        void AppendSprites(TArray<Renderer::FParticleSprite>& Out) const;
        // Opacidad por superficie de todas, tras el límite. Es lo que miran las pruebas.
        [[nodiscard]] float GetShownLight() const noexcept { return Light * Intensity; }

        // Con «reducir animaciones»: a qué velocidad pasa el tiempo y qué parte de las partículas nace.
        static constexpr float ReducedTimeScale = 0.4f;
        static constexpr float ReducedAmount = 0.4f;
        // En cuánto tiempo del efecto se reparte una ráfaga única con «reducir animaciones».
        static constexpr float ReducedBurstSeconds = 2.0f;

    private:
        struct FParticle
        {
            FVector3 Position{0.0f};
            FVector3 Velocity{0.0f};
            float Age = 0.0f;
            float Lifetime = 1.0f;
            float SizeScale = 1.0f;
        };
        struct FEmitterState
        {
            TArray<FParticle> Particles;
            float Pending = 0.0f; // fracción de partícula que aún no ha nacido
            float NextBurst = 0.0f;
            bool bBurstsDone = false;
        };

        void Step(float DeltaSeconds, const FTransform& Transform, bool bReduceMotion);
        void Spawn(const FParticleEmitter& Emitter, FEmitterState& State, int32 Count, float DeltaSeconds, const FTransform& Transform);
        [[nodiscard]] float Random() noexcept; // de 0 a 1
        [[nodiscard]] float Random(float Min, float Max) noexcept { return Min + (Max - Min) * Random(); }

        std::shared_ptr<const FParticleSystem> System;
        TArray<FEmitterState> States;
        FFlashLimiter Limiter;
        uint32 Seed = 1;
        uint32 RandomState = 1;
        float Time = 0.0f;
        float Light = 0.0f;
        float Intensity = 1.0f;
        bool bEmitting = true;
        bool bReduced = false;
    };
}
