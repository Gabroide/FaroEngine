// TimeTests.cpp — pruebas del reloj, del temporizador de fotogramas y de las preferencias del sistema.
#include "FrameTimer.h"
#include "PlatformTime.h"
#include "SystemSettings.h"
#include "TestFramework.h"

using namespace Faro;

FARO_TEST(Time, ClockIsMonotonic)
{
    const double A = FPlatformTime::Seconds();
    const double B = FPlatformTime::Seconds();
    FARO_EXPECT(B >= A);
    FARO_EXPECT(FPlatformTime::CyclesPerSecond() > 0);
}

FARO_TEST(Time, SleepPreciseWaitsAtLeast)
{
    const double Start = FPlatformTime::Seconds();
    FPlatformTime::SleepPrecise(0.005);
    const double Elapsed = FPlatformTime::Seconds() - Start;
    FARO_EXPECT(Elapsed >= 0.005);
    FARO_EXPECT(Elapsed < 0.1); // margen amplio: el equipo de pruebas puede estar cargado
}

FARO_TEST(FrameTimer, DeltaAndClamp)
{
    FFrameTimerSettings Settings;
    Settings.MaxDeltaSeconds = 0.1;
    FFrameTimer Timer(Settings);
    Timer.Reset(10.0);

    FARO_EXPECT_NEAR(Timer.BeginFrame(10.016), 0.016);
    // Parón de 3 segundos: el delta se recorta al tope.
    FARO_EXPECT_NEAR(Timer.BeginFrame(13.016), 0.1);
    FARO_EXPECT_NEAR(Timer.GetUnclampedDeltaSeconds(), 3.0);
    // Una hora anterior no produce delta negativo.
    FARO_EXPECT_NEAR(Timer.BeginFrame(12.0), 0.0);
    FARO_EXPECT(Timer.GetFrameCount() == 3);
    FARO_EXPECT_NEAR(Timer.GetTotalSeconds(), 0.116);
}

FARO_TEST(FrameTimer, FixedStepAccumulates)
{
    FFrameTimerSettings Settings;
    Settings.FixedStepSeconds = 0.01;
    FFrameTimer Timer(Settings);
    Timer.Reset(0.0);

    // 25 ms: dos pasos de 10 ms y sobran 5 ms (alpha 0,5).
    Timer.BeginFrame(0.025);
    int32 Steps = 0;
    while (Timer.ConsumeFixedStep())
    {
        ++Steps;
    }
    FARO_EXPECT(Steps == 2);
    FARO_EXPECT_NEAR(Timer.GetFixedAlpha(), 0.5, 1e-6f);

    // 5 ms más: completan un tercer paso.
    Timer.BeginFrame(0.030);
    Steps = 0;
    while (Timer.ConsumeFixedStep())
    {
        ++Steps;
    }
    FARO_EXPECT(Steps == 1);
    FARO_EXPECT_NEAR(Timer.GetFixedAlpha(), 0.0, 1e-6f);
}

FARO_TEST(FrameTimer, FixedStepCapAvoidsSpiral)
{
    FFrameTimerSettings Settings;
    Settings.FixedStepSeconds = 0.01;
    Settings.MaxFixedStepsPerFrame = 4;
    Settings.MaxDeltaSeconds = 1.0;
    FFrameTimer Timer(Settings);
    Timer.Reset(0.0);

    // 105 ms darían 10 pasos; con el tope solo se simulan 4 y se descartan 6.
    Timer.BeginFrame(0.105);
    int32 Steps = 0;
    while (Timer.ConsumeFixedStep())
    {
        ++Steps;
    }
    FARO_EXPECT(Steps == 4);
    FARO_EXPECT_NEAR(Timer.GetDroppedFixedSeconds(), 0.06, 1e-6f);
    FARO_EXPECT_NEAR(Timer.GetFixedAlpha(), 0.5, 1e-6f);
}

FARO_TEST(FrameTimer, FpsLimiterWaitTime)
{
    FFrameTimer Timer;
    Timer.Reset(0.0);
    Timer.BeginFrame(1.0);
    // Sin límite no se espera nunca.
    FARO_EXPECT_NEAR(Timer.GetTimeToWait(1.001), 0.0);

    Timer.SetTargetFps(50.0); // 20 ms por fotograma
    FARO_EXPECT_NEAR(Timer.GetTimeToWait(1.005), 0.015, 1e-6f);
    FARO_EXPECT_NEAR(Timer.GetTimeToWait(1.030), 0.0); // ya vamos tarde: no se espera

    Timer.SetTargetFps(-5.0); // valores no válidos desactivan el límite
    FARO_EXPECT_NEAR(Timer.GetTimeToWait(1.005), 0.0);
}

FARO_TEST(SystemSettings, QueryAndDescribe)
{
    // No se puede cambiar el sistema desde una prueba, pero sí comprobar que la lectura es
    // coherente y que la descripción es una frase legible.
    const FSystemAccessibilitySettings Settings = FSystemSettings::Query();
    FARO_EXPECT(Settings.TextScale >= 1.0f && Settings.TextScale <= 2.25f);
    // Tras Refresh, el estado guardado coincide con una lectura nueva.
    FSystemSettings::Get().Refresh();
    FARO_EXPECT(FSystemSettings::Get().GetAccessibility() == FSystemSettings::Query());

    FSystemAccessibilitySettings Fake;
    Fake.bHighContrast = true;
    Fake.HighContrastScheme = "Desierto";
    Fake.bReduceMotion = true;
    Fake.TextScale = 1.5f;
    FARO_EXPECT(FSystemSettings::Describe(Fake) ==
                FString("alto contraste activado (Desierto); animaciones reducidas; tamaño del texto 150 %."));
}
