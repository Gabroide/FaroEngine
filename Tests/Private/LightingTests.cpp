// LightingTests.cpp — pruebas de la etapa 04C: luces (atenuación, cono, empaquetado), matriz de
// sombra, vistas predefinidas, matrices de daltonismo, anti-parpadeo, y con WARP la sombra real
// sobre el suelo y el post-proceso.
#include <cmath>

#include "Camera.h"
#include "ColorVision.h"
#include "Lighting.h"
#include "MeshScene.h"
#include "Paths.h"
#include "PostProcess.h"
#include "RenderDevice.h"
#include "ShaderLibrary.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Renderer;

namespace
{
    bool InitWarp(FRenderDevice& Device)
    {
        FRenderDeviceDesc Desc;
        Desc.bUseWarp = true;
        Desc.bDebugLayer = true;
        return Device.Initialize(Desc);
    }

    [[nodiscard]] float Distance3(const float A[3], const float B[3])
    {
        return std::sqrt((A[0] - B[0]) * (A[0] - B[0]) + (A[1] - B[1]) * (A[1] - B[1]) + (A[2] - B[2]) * (A[2] - B[2]));
    }

    [[nodiscard]] uint64 SumBrightness(const TArray<FColor>& Pixels)
    {
        uint64 Sum = 0;
        for (const FColor& Pixel : Pixels)
        {
            Sum += static_cast<uint64>(Pixel.R) + Pixel.G + Pixel.B;
        }
        return Sum;
    }
}

FARO_TEST(Lighting, AtenuacionYCono)
{
    FARO_EXPECT_NEAR(ComputeLightAttenuation(0.0f, 1000.0f), 1.0f, 1e-5f);
    FARO_EXPECT(ComputeLightAttenuation(1000.0f, 1000.0f) == 0.0f);
    FARO_EXPECT(ComputeLightAttenuation(2000.0f, 1000.0f) == 0.0f);
    FARO_EXPECT(ComputeLightAttenuation(10.0f, 0.0f) == 0.0f);
    // Decrece siempre con la distancia y llega a 0 sin escalón (casi 0 justo antes del alcance).
    float Previous = 2.0f;
    for (float Distance = 0.0f; Distance < 1000.0f; Distance += 50.0f)
    {
        const float Value = ComputeLightAttenuation(Distance, 1000.0f);
        FARO_EXPECT(Value < Previous);
        Previous = Value;
    }
    FARO_EXPECT(ComputeLightAttenuation(995.0f, 1000.0f) < 1e-3f);

    const float CosInner = std::cos(FMath::DegreesToRadians(20.0f));
    const float CosOuter = std::cos(FMath::DegreesToRadians(30.0f));
    FARO_EXPECT_NEAR(ComputeSpotFactor(1.0f, CosInner, CosOuter), 1.0f, 1e-5f);
    FARO_EXPECT_NEAR(ComputeSpotFactor(std::cos(FMath::DegreesToRadians(45.0f)), CosInner, CosOuter), 0.0f, 1e-5f);
    const float Middle = ComputeSpotFactor(std::cos(FMath::DegreesToRadians(25.0f)), CosInner, CosOuter);
    FARO_EXPECT(Middle > 0.0f && Middle < 1.0f);
}

FARO_TEST(Lighting, EmpaquetadoDelBufer)
{
    FSceneLighting Lighting;
    Lighting.Sun.Direction = {0.0f, 0.0f, -2.0f}; // sin normalizar: el empaquetado lo hace
    for (int Index = 0; Index < 6; ++Index)
    {
        FLocalLight Light;
        Light.Type = Index == 1 ? ELocalLightType::Spot : ELocalLightType::Point;
        Light.bEnabled = Index != 0; // la primera apagada no ocupa hueco
        Light.InnerConeDegrees = 50.0f; // mayor que el exterior: se limita
        Light.OuterConeDegrees = 30.0f;
        Lighting.LocalLights.push_back(Light);
    }
    FLightingPackOptions Options;
    Options.bShadows = false;
    Options.bFog = true;
    const FLightingConstants Packed = PackLighting(Lighting, Options);
    FARO_EXPECT_NEAR(Packed.SunToLight[2], 1.0f, 1e-5f); // hacia el sol = arriba
    FARO_EXPECT(Packed.Shadow[0] == 0.0f);
    FARO_EXPECT(Packed.Fog[2] == 1.0f);
    FARO_EXPECT(Packed.LocalLightCount == MaxLocalLights);
    // La segunda luz (primera encendida) es el foco: interior < exterior en ángulo → coseno mayor.
    FARO_EXPECT(Packed.LocalLights[0].Params[1] == 1.0f);
    FARO_EXPECT(Packed.LocalLights[0].Params[0] > Packed.LocalLights[0].DirectionCosOuter[3]);
    FARO_EXPECT(Packed.LocalLights[1].Params[1] == 0.0f);

    Options.bShadows = true;
    FARO_EXPECT(PackLighting(Lighting, Options).Shadow[0] == 1.0f);
    Lighting.Sun.bCastShadows = false;
    FARO_EXPECT(PackLighting(Lighting, Options).Shadow[0] == 0.0f);
}

FARO_TEST(Lighting, MatrizDeSombraEncierraLaEsfera)
{
    const FVector3 Center{100.0f, -50.0f, 30.0f};
    const float Radius = 200.0f;
    const FVector3 Direction = FVector3{-0.55f, -0.35f, -0.76f}.GetSafeNormal();
    const FMatrix44 Matrix = MakeDirectionalShadowMatrix(Direction, Center, Radius);
    const FVector3 Middle = Matrix.TransformPosition(Center);
    FARO_EXPECT_NEAR(Middle.X, 0.0f, 1e-3f);
    FARO_EXPECT_NEAR(Middle.Y, 0.0f, 1e-3f);
    FARO_EXPECT_NEAR(Middle.Z, 0.5f, 1e-3f);
    // Lo más cercano a la luz tiene menos profundidad que lo más lejano; ambos dentro de 0..1.
    const FVector3 Near = Matrix.TransformPosition(Center - Direction * Radius * 0.99f);
    const FVector3 Far = Matrix.TransformPosition(Center + Direction * Radius * 0.99f);
    FARO_EXPECT(Near.Z >= 0.0f && Near.Z < Middle.Z && Far.Z > Middle.Z && Far.Z <= 1.0f);
    // Un punto del borde de la esfera, perpendicular a la luz, cae dentro del cuadrado -1..1.
    const FVector3 Side = FVector3::Cross(Direction, {0, 0, 1}).GetSafeNormal();
    const FVector3 Edge = Matrix.TransformPosition(Center + Side * Radius * 0.99f);
    FARO_EXPECT(std::fabs(Edge.X) <= 1.0f && std::fabs(Edge.Y) <= 1.0f);
}

FARO_TEST(Camera, VistasPredefinidas)
{
    FOrbitCamera Orbit;
    FCamera Camera;
    const auto Place = [&](EViewPreset Preset) {
        const FViewPresetPose Pose = GetViewPresetPose(Preset);
        Orbit.Yaw = Pose.Yaw;
        Orbit.Pitch = Pose.Pitch;
        Camera.Projection = Pose.Projection;
        Orbit.Apply(Camera);
    };
    Place(EViewPreset::Top);
    FARO_EXPECT(DetectViewPreset(Orbit, Camera.Projection) == EViewPreset::Top);
    FARO_EXPECT(Camera.Projection == ECameraProjection::Orthographic);
    FARO_EXPECT(Camera.GetForward().Z < -0.99f);                // mira hacia abajo
    FARO_EXPECT(Camera.GetUp().X > 0.9f);                        // +X arriba en pantalla
    Place(EViewPreset::Front);
    FARO_EXPECT(DetectViewPreset(Orbit, Camera.Projection) == EViewPreset::Front);
    FARO_EXPECT(Camera.GetForward().X < -0.99f);                // desde +X hacia -X
    FARO_EXPECT(Camera.Position.X > Orbit.Target.X);
    Place(EViewPreset::Side);
    FARO_EXPECT(DetectViewPreset(Orbit, Camera.Projection) == EViewPreset::Side);
    FARO_EXPECT(Camera.GetForward().Y < -0.99f);                // desde +Y hacia -Y
    Place(EViewPreset::Perspective);
    FARO_EXPECT(DetectViewPreset(Orbit, Camera.Projection) == EViewPreset::Perspective);
    FARO_EXPECT(Camera.Projection == ECameraProjection::Perspective);
    // Orbitar o cambiar la proyección saca de la vista predefinida.
    Orbit.Orbit(15.0f, 0.0f);
    FARO_EXPECT(DetectViewPreset(Orbit, Camera.Projection) == EViewPreset::Free);
    Place(EViewPreset::Front);
    FARO_EXPECT(DetectViewPreset(Orbit, ECameraProjection::Perspective) == EViewPreset::Free);
    // El acercamiento no cambia la vista.
    Orbit.Zoom(0.5f);
    FARO_EXPECT(DetectViewPreset(Orbit, Camera.Projection) == EViewPreset::Front);
}

FARO_TEST(ColorVision, GrisesIntactosYSimulacionConfunde)
{
    const EColorVisionDeficiency All[] = {EColorVisionDeficiency::Protanopia, EColorVisionDeficiency::Deuteranopia,
                                          EColorVisionDeficiency::Tritanopia};
    FARO_EXPECT(GetColorVisionMatrix(EColorVisionDeficiency::None, EColorVisionFilter::Simulate).IsIdentity());
    FARO_EXPECT(GetColorVisionMatrix(EColorVisionDeficiency::None, EColorVisionFilter::Correct).IsIdentity());
    for (const EColorVisionDeficiency Deficiency : All)
    {
        for (const EColorVisionFilter Filter : {EColorVisionFilter::Simulate, EColorVisionFilter::Correct})
        {
            const FColorMatrix Matrix = GetColorVisionMatrix(Deficiency, Filter);
            FARO_EXPECT(!Matrix.IsIdentity());
            // Blanco, negro y grises no cambian (filas que suman 1 / error nulo en los grises).
            for (const float Gray : {0.0f, 0.25f, 0.5f, 1.0f})
            {
                const float In[3] = {Gray, Gray, Gray};
                float Out[3] = {};
                Matrix.Apply(In, Out);
                FARO_EXPECT_NEAR(Out[0], Gray, 2e-3f);
                FARO_EXPECT_NEAR(Out[1], Gray, 2e-3f);
                FARO_EXPECT_NEAR(Out[2], Gray, 2e-3f);
            }
        }
    }
    // Simular protanopía y deuteranopía acerca el rojo y el verde (los colores que se confunden);
    // la tritanopía acerca el azul y el verde.
    const auto ConfusionShrinks = [](EColorVisionDeficiency Deficiency, const float A[3], const float B[3], float Ratio) {
        const FColorMatrix Simulation = GetColorVisionSimulation(Deficiency);
        float SimA[3] = {};
        float SimB[3] = {};
        Simulation.Apply(A, SimA);
        Simulation.Apply(B, SimB);
        return Distance3(SimA, SimB) < Distance3(A, B) * Ratio;
    };
    const float Red[3] = {0.8f, 0.2f, 0.2f};
    const float Green[3] = {0.35f, 0.55f, 0.2f};
    const float Blue[3] = {0.2f, 0.3f, 0.8f};
    const float Teal[3] = {0.2f, 0.6f, 0.6f};
    FARO_EXPECT(ConfusionShrinks(EColorVisionDeficiency::Protanopia, Red, Green, 0.7f));
    FARO_EXPECT(ConfusionShrinks(EColorVisionDeficiency::Deuteranopia, Red, Green, 0.7f));
    // La tritanopía (sin conos S) afecta a menos colores y con menos intensidad.
    FARO_EXPECT(ConfusionShrinks(EColorVisionDeficiency::Tritanopia, Blue, Teal, 0.9f));
}

FARO_TEST(PostProcess, PasoDelAntiParpadeo)
{
    // A 60 FPS, ir de negro a blanco cuesta AntiFlickerFullSwingSeconds (42 fotogramas).
    const float Step60 = FPostProcess::ComputeAntiFlickerStep(1.0 / 60.0);
    FARO_EXPECT_NEAR(Step60, (1.0f / 60.0f) / FPostProcess::AntiFlickerFullSwingSeconds, 1e-6f);
    FARO_EXPECT(1.0f / Step60 >= 40.0f);
    // Tras un rato quieto (o un tirón) el paso no crece: nada de saltos de golpe.
    FARO_EXPECT_NEAR(FPostProcess::ComputeAntiFlickerStep(5.0), FPostProcess::ComputeAntiFlickerStep(1.0 / 30.0), 1e-6f);
    FARO_EXPECT(FPostProcess::ComputeAntiFlickerStep(-1.0) == 0.0f);
    // Como mucho un cambio completo de brillo cada 0,7 s: menos de 3 destellos por segundo (WCAG 2.3.1).
    FARO_EXPECT(1.0f / (2.0f * FPostProcess::AntiFlickerFullSwingSeconds) < 3.0f);
}

FARO_TEST(Renderer, SombraSobreElSueloConWarp)
{
    FRenderDevice Device;
    FShaderLibrary Shaders;
    FARO_EXPECT(InitWarp(Device) && Shaders.Initialize(Device));
    {
        FMeshScene Scene;
        FString Error;
        FARO_EXPECT(Scene.LoadMesh(FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra.gltf", Error));
        FARO_EXPECT(Scene.Initialize(Device, Shaders));
        FARO_EXPECT(Scene.HasShadows());
        FARO_EXPECT(Scene.GetLighting().LocalLights.size() == 2); // linterna (puntual) y foco
        // Desde arriba se ve el suelo alrededor del faro, donde cae la sombra.
        Scene.SetViewPreset(EViewPreset::Top);
        FARO_EXPECT(Scene.GetViewPreset() == EViewPreset::Top);
        constexpr uint32 Size = 96;
        FRenderTarget Target;
        FARO_EXPECT(Target.Create(Device.GetDevice(), Size, Size, true));
        ID3D11DeviceContext* Context = Device.GetContext();
        const auto Draw = [&](const FSceneStyle& Style, TArray<FColor>& Pixels) {
            Target.Bind(Context);
            Target.Clear(Context, Style.Background);
            Scene.Render(Context, Target, Style);
            return Target.ReadPixels(Device.GetDevice(), Context, Pixels);
        };
        FSceneStyle Lit;
        FSceneStyle Unshadowed;
        Unshadowed.bShadows = false;
        TArray<FColor> WithShadow;
        TArray<FColor> WithoutShadow;
        FARO_EXPECT(Draw(Lit, WithShadow) && Draw(Unshadowed, WithoutShadow));
        // La sombra solo oscurece: la imagen con sombra es más oscura y ningún píxel más claro.
        FARO_EXPECT(SumBrightness(WithShadow) < SumBrightness(WithoutShadow));
        uint32 Darker = 0;
        bool bNeverBrighter = true;
        for (size_t Index = 0; Index < WithShadow.size() && Index < WithoutShadow.size(); ++Index)
        {
            const int Delta = (WithShadow[Index].R + WithShadow[Index].G + WithShadow[Index].B) -
                              (WithoutShadow[Index].R + WithoutShadow[Index].G + WithoutShadow[Index].B);
            Darker += Delta < -30 ? 1u : 0u;
            bNeverBrighter = bNeverBrighter && Delta <= 3;
        }
        FARO_EXPECT(Darker > 20); // una mancha de sombra apreciable, no un píxel suelto
        FARO_EXPECT(bNeverBrighter);

        // Con alto contraste no hay luces ni sombras: solo los dos colores del sistema. Siluetas:
        // hay primer plano (el faro relleno) y fondo (lo demás).
        FSceneStyle Contrast;
        Contrast.Background = {0, 0, 0, 1};
        Contrast.Foreground = {1, 1, 1, 1};
        Contrast.bHighContrast = true;
        Contrast.bSilhouettes = true;
        TArray<FColor> Silhouette;
        FARO_EXPECT(Draw(Contrast, Silhouette));
        uint32 White = 0;
        bool bOnlySystemColors = true;
        for (const FColor& Pixel : Silhouette)
        {
            const bool bWhite = Pixel.R == 255 && Pixel.G == 255 && Pixel.B == 255;
            const bool bBlack = Pixel.R == 0 && Pixel.G == 0 && Pixel.B == 0;
            bOnlySystemColors = bOnlySystemColors && (bWhite || bBlack);
            White += bWhite ? 1u : 0u;
        }
        FARO_EXPECT(bOnlySystemColors);
        FARO_EXPECT(White > 20 && White < Size * Size / 2);
        // Líneas más gruesas: más contorno, así que más primer plano.
        Contrast.LinePixels = 8.0f;
        TArray<FColor> Thick;
        FARO_EXPECT(Draw(Contrast, Thick));
        uint32 ThickWhite = 0;
        for (const FColor& Pixel : Thick)
        {
            ThickWhite += Pixel.R == 255 ? 1u : 0u;
        }
        FARO_EXPECT(ThickWhite > White);
    }
    Shaders.Shutdown(); // sus programas también son objetos del dispositivo
    FARO_EXPECT(Device.ReportLiveObjects(true) <= 0);
}

FARO_TEST(Renderer, PostProcesoDaltonismoYAntiParpadeoConWarp)
{
    FRenderDevice Device;
    FShaderLibrary Shaders;
    FARO_EXPECT(InitWarp(Device) && Shaders.Initialize(Device));
    {
        FPostProcess Post;
        FARO_EXPECT(Post.Initialize(Device, Shaders));
        constexpr uint32 Size = 16;
        FRenderTarget Output;
        FARO_EXPECT(Output.Create(Device.GetDevice(), Size, Size, true));
        const FRenderTarget* Scene = Post.GetSceneTarget(Device.GetDevice(), Size, Size);
        FARO_EXPECT(Scene != nullptr);
        if (Scene == nullptr)
        {
            return;
        }
        ID3D11DeviceContext* Context = Device.GetContext();
        TArray<FColor> Pixels;
        const auto Run = [&](const FLinearColor& Color, const FSceneStyle& Style) {
            Scene->Bind(Context);
            Scene->Clear(Context, Color);
            Post.RestartSettle(); // lo mismo que el viewport: el contenido cambió
            Post.Apply(Device.GetDevice(), Context, Output, Style);
            Pixels.clear();
            return Output.ReadPixels(Device.GetDevice(), Context, Pixels) && !Pixels.empty() ? Pixels[Size * Size / 2] : FColor();
        };

        // Sin filtros: la imagen pasa igual.
        FSceneStyle Plain;
        const FColor Same = Run({0.8f, 0.2f, 0.4f, 1.0f}, Plain);
        FARO_EXPECT(std::abs(Same.R - 204) <= 1 && std::abs(Same.G - 51) <= 1 && std::abs(Same.B - 102) <= 1);

        // Deuteranopía simulada: el rojo puro se vuelve un ocre apagado (verde casi igual al rojo).
        FSceneStyle Deutan;
        Deutan.ColorVision = EColorVisionDeficiency::Deuteranopia;
        const FColor Red = Run({1, 0, 0, 1}, Deutan);
        FARO_EXPECT(std::abs(Red.R - 94) <= 2 && std::abs(Red.G - 71) <= 2 && Red.B <= 2);
        const FColor Gray = Run({0.5f, 0.5f, 0.5f, 1}, Deutan);
        FARO_EXPECT(std::abs(Gray.R - Gray.G) <= 1 && std::abs(Gray.G - Gray.B) <= 1);

        // Anti-parpadeo: de blanco a negro de un fotograma al siguiente, la imagen apenas baja.
        FSceneStyle Safe;
        Safe.bAntiFlicker = true;
        const FColor First = Run({1, 1, 1, 1}, Safe);
        FARO_EXPECT(First.R == 255); // sin fotograma anterior, no hay con qué limitar
        const FColor Second = Run({0, 0, 0, 1}, Safe);
        FARO_EXPECT(Second.R > 200);  // en un fotograma solo puede bajar una fracción
        FARO_EXPECT(Post.IsSettling()); // el fundido sigue: la aplicación debe dibujar más fotogramas
        // Al redimensionar, el historial nuevo no se usa: nada de un fotograma negro o con basura.
        {
            FRenderTarget Bigger;
            FARO_EXPECT(Bigger.Create(Device.GetDevice(), Size * 2, Size * 2, true));
            const FRenderTarget* BigScene = Post.GetSceneTarget(Device.GetDevice(), Size * 2, Size * 2);
            FARO_EXPECT(BigScene != nullptr);
            if (BigScene != nullptr)
            {
                BigScene->Bind(Context);
                BigScene->Clear(Context, {1, 1, 1, 1});
                Post.RestartSettle();
                Post.Apply(Device.GetDevice(), Context, Bigger, Safe);
                TArray<FColor> Big;
                FARO_EXPECT(Bigger.ReadPixels(Device.GetDevice(), Context, Big) && !Big.empty() && Big[0].R == 255);
                FARO_EXPECT(!Post.IsSettling());
            }
            Scene = Post.GetSceneTarget(Device.GetDevice(), Size, Size);
            FARO_EXPECT(Scene != nullptr);
            if (Scene == nullptr)
            {
                return;
            }
        }
        // Sin anti-parpadeo, el corte es inmediato.
        const FColor Cut = Run({0, 0, 0, 1}, Plain);
        FARO_EXPECT(Cut.R == 0);
    }
    Shaders.Shutdown(); // sus programas también son objetos del dispositivo
    FARO_EXPECT(Device.ReportLiveObjects(true) <= 0);
}
