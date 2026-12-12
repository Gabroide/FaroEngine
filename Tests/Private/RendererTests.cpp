// RendererTests.cpp — pruebas del Renderer con WARP (Direct3D por software, sin ventana).
//
// WARP da el mismo resultado en cualquier máquina (con o sin GPU, también en integración
// continua), así que se puede comprobar el dibujo leyendo píxeles. Se pide la capa de
// depuración: si está instalada, la prueba de fugas cuenta los objetos COM vivos; si no, esa
// comprobación se omite (y el dispositivo lo dice en el registro).
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

#include "DemoScene.h"
#include "Paths.h"
#include "RenderDevice.h"
#include "ShaderLibrary.h"
#include "TestFramework.h"

using namespace Faro;
using namespace Faro::Renderer;

namespace
{
    constexpr uint32 Size = 64;

    bool InitWarp(FRenderDevice& Device)
    {
        FRenderDeviceDesc Desc;
        Desc.bUseWarp = true;
        Desc.bDebugLayer = true;
        return Device.Initialize(Desc);
    }

    bool Draw(FRenderDevice& Device, FDemoScene& Scene, FRenderTarget& Target, const FSceneStyle& Style, TArray<FColor>& Pixels)
    {
        ID3D11DeviceContext* Context = Device.GetContext();
        Target.Bind(Context);
        Target.Clear(Context, Style.Background);
        Scene.Render(Context, Target, Style);
        return Target.ReadPixels(Device.GetDevice(), Context, Pixels);
    }

    [[nodiscard]] const FColor& At(const TArray<FColor>& Pixels, uint32 X, uint32 Y)
    {
        return Pixels[static_cast<size_t>(Y) * Size + X];
    }

    [[nodiscard]] bool Same(const FColor& A, const FColor& B, int Tolerance = 1)
    {
        return std::abs(A.R - B.R) <= Tolerance && std::abs(A.G - B.G) <= Tolerance && std::abs(A.B - B.B) <= Tolerance;
    }

    // Píxeles de referencia (64×64, ángulo 0, cámara en X = -5 mirando a +X):
    constexpr uint32 TriangleX = 14; // el triángulo está a la izquierda (Y = -1,6)
    constexpr uint32 CubeX = 50;     // la cara -X del cubo, a la derecha (Y = +1,6)
    constexpr uint32 MiddleY = 32;
    constexpr uint32 SkyY = 2; // por encima de las dos figuras: solo fondo
}

FARO_TEST(Renderer, DispositivoWarp)
{
    FRenderDevice Device;
    FARO_EXPECT(InitWarp(Device));
    FARO_EXPECT(Device.IsWarp());
    FARO_EXPECT(Device.GetFactory() != nullptr);
    FARO_EXPECT(!Device.GetAdapterName().IsEmpty());
}

FARO_TEST(Renderer, TrianguloYCuboSeDibujan)
{
    FRenderDevice Device;
    FShaderLibrary Shaders;
    FARO_EXPECT(InitWarp(Device) && Shaders.Initialize(Device));
    FDemoScene Scene;
    FARO_EXPECT(Scene.Initialize(Device, Shaders));
    FRenderTarget Target;
    FARO_EXPECT(Target.Create(Device.GetDevice(), Size, Size, true));
    FSceneStyle Style;
    Style.Background = {0.1f, 0.2f, 0.3f, 1.0f};
    TArray<FColor> Pixels;
    FARO_EXPECT(Draw(Device, Scene, Target, Style, Pixels));
    if (Pixels.size() != Size * Size)
    {
        return;
    }
    const FColor Sky = At(Pixels, Size / 2, SkyY);
    FARO_EXPECT(Same(Sky, FColor(26, 51, 77)));
    FARO_EXPECT(!Same(At(Pixels, TriangleX, MiddleY), Sky, 8));
    // La cara que mira a la cámara es la roja (-X). Si el orden de los vértices estuviera al
    // revés, se descartarían las delanteras y se vería la trasera, azul.
    const FColor Cube = At(Pixels, CubeX, MiddleY);
    FARO_EXPECT(Cube.R > Cube.B + 20);
}

FARO_TEST(Renderer, AltoContrasteSoloColoresDelSistema)
{
    FRenderDevice Device;
    FShaderLibrary Shaders;
    FARO_EXPECT(InitWarp(Device) && Shaders.Initialize(Device));
    FDemoScene Scene;
    FARO_EXPECT(Scene.Initialize(Device, Shaders));
    FRenderTarget Target;
    FARO_EXPECT(Target.Create(Device.GetDevice(), Size, Size, true));
    FSceneStyle Style;
    Style.bHighContrast = true;
    Style.Background = FLinearColor::Black;
    Style.Foreground = {1.0f, 1.0f, 0.0f, 1.0f}; // amarillo, como en "Contraste n.º 1"
    Scene.SetAngleRadians(0.7f);
    TArray<FColor> Pixels;
    FARO_EXPECT(Draw(Device, Scene, Target, Style, Pixels));
    // Ni un píxel con otro color: sin antialiasing y con muestreo puntual, todo es primer plano o fondo.
    uint32 Foreground = 0;
    uint32 Other = 0;
    for (const FColor& Pixel : Pixels)
    {
        if (Same(Pixel, FColor(255, 255, 0)))
        {
            ++Foreground;
        }
        else if (!Same(Pixel, FColor(0, 0, 0)))
        {
            ++Other;
        }
    }
    FARO_EXPECT(Other == 0);
    FARO_EXPECT(Foreground > 100);
}

FARO_TEST(Renderer, GiroYAnimacionesReducidas)
{
    FDemoScene Scene;
    Scene.Tick(0.5, false);
    FARO_EXPECT_NEAR(Scene.GetAngleRadians(), 0.0f);
    Scene.Tick(0.5, true);
    FARO_EXPECT(Scene.GetAngleRadians() > 0.1f);
}

FARO_TEST(Renderer, RecuperaTrasPerderDispositivo)
{
    FRenderDevice Device;
    FShaderLibrary Shaders;
    FARO_EXPECT(InitWarp(Device) && Shaders.Initialize(Device));
    FDemoScene Scene;
    FRenderTarget Target;
    // Lo mismo que hace FSceneViewport: soltar en Lost, recrear en Restored.
    Device.OnDeviceLost.Add([&] {
        Scene.Release();
        Target.Release();
    });
    Device.OnDeviceRestored.Add([&] {
        Scene.Initialize(Device, Shaders);
        Target.Create(Device.GetDevice(), Size, Size, true);
    });
    FARO_EXPECT(Scene.Initialize(Device, Shaders) && Target.Create(Device.GetDevice(), Size, Size, true));
    const uint32 Generation = Device.GetGeneration();
    FARO_EXPECT(Device.SimulateDeviceLost());
    FARO_EXPECT(Device.GetGeneration() == Generation + 1);
    FARO_EXPECT(Scene.IsValid() && Target.IsValid());
    FSceneStyle Style;
    TArray<FColor> Pixels;
    FARO_EXPECT(Draw(Device, Scene, Target, Style, Pixels));
    if (Pixels.size() == Size * Size)
    {
        FARO_EXPECT(!Same(At(Pixels, TriangleX, MiddleY), At(Pixels, Size / 2, SkyY), 8));
    }
}

FARO_TEST(Renderer, SinObjetosComVivos)
{
    FRenderDevice Device;
    FARO_EXPECT(InitWarp(Device));
    {
        FShaderLibrary Shaders;
        FARO_EXPECT(Shaders.Initialize(Device));
        FDemoScene Scene;
        FARO_EXPECT(Scene.Initialize(Device, Shaders));
        FRenderTarget Target;
        FARO_EXPECT(Target.Create(Device.GetDevice(), Size, Size, true));
        TArray<FColor> Pixels;
        FARO_EXPECT(Draw(Device, Scene, Target, FSceneStyle{}, Pixels));
    }
    const int32 Live = Device.ReportLiveObjects(true);
    // -1: capa de depuración no instalada en esta máquina; no se puede comprobar.
    FARO_EXPECT(Live <= 0);
    if (Live < 0)
    {
        std::printf("  (aviso) Renderer.SinObjetosComVivos: sin capa de depuración, no se cuentan objetos COM.\n");
    }
}

FARO_TEST(Renderer, RecargaEnCaliente)
{
    if constexpr (!FShaderLibrary::IsHotReloadAvailable())
    {
        return; // en Release no existe
    }
    // Copia del shader en una carpeta temporal: la prueba lo estropea y lo arregla sin tocar Content.
    const std::filesystem::path Temp = std::filesystem::temp_directory_path() / L"FaroRendererTests";
    std::filesystem::create_directories(Temp);
    const std::filesystem::path Source = Temp / L"Basic.hlsl";
    std::filesystem::copy_file(FPaths::FindEngineContentDir() / L"Shaders" / L"Basic.hlsl", Source,
                               std::filesystem::copy_options::overwrite_existing);
    std::stringstream Original;
    Original << std::ifstream(Source, std::ios::binary).rdbuf();

    FRenderDevice Device;
    FShaderLibrary Shaders;
    FARO_EXPECT(InitWarp(Device) && Shaders.Initialize(Device, FPaths::GetExecutableDir() / L"Shaders", Temp));
    FDemoScene Scene;
    FARO_EXPECT(Scene.Initialize(Device, Shaders));
    int32 Failures = 0;
    int32 Successes = 0;
    Shaders.OnShaderReloaded.Add([&](const FString&, bool bSuccess, const FString&) { ++(bSuccess ? Successes : Failures); });

    auto WriteAndWait = [&](const std::string& Text, int Seconds) {
        std::ofstream(Source, std::ios::binary | std::ios::trunc) << Text;
        // Fecha explícita: la resolución del sistema de archivos podría no notar el cambio.
        std::filesystem::last_write_time(Source, std::filesystem::file_time_type::clock::now() + std::chrono::seconds(Seconds));
        std::this_thread::sleep_for(std::chrono::milliseconds(550)); // la biblioteca mira cada 0,5 s
    };
    WriteAndWait(Original.str() + "\nesto no es HLSL\n", 2);
    FARO_EXPECT(Shaders.PollHotReload() == 0);
    FARO_EXPECT(Failures == 1);
    FARO_EXPECT(Scene.IsValid()); // conserva el programa anterior

    WriteAndWait(Original.str(), 4);
    FARO_EXPECT(Shaders.PollHotReload() == 1);
    FARO_EXPECT(Successes == 1);
    std::error_code Ignored;
    std::filesystem::remove_all(Temp, Ignored);
}

// Comprueba al contador de fugas: un búfer todavía vivo debe aparecer (si no, "0 vivos" no
// demostraría nada).
FARO_TEST(Renderer, DetectaObjetosComVivos)
{
    FRenderDevice Device;
    FARO_EXPECT(InitWarp(Device));
    const uint32 Data[4] = {1, 2, 3, 4};
    FGpuBuffer Buffer;
    FARO_EXPECT(Buffer.Create(Device.GetDevice(), EBufferUsage::Vertex, sizeof(Data), Data, 4));
    const int32 Live = Device.ReportLiveObjects(false);
    FARO_EXPECT(Live < 0 || Live == 1);
    Buffer.Release();
    FARO_EXPECT(Device.ReportLiveObjects(false) <= 0);
}
