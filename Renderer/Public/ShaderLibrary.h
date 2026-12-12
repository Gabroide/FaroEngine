// ShaderLibrary.h — carga de shaders HLSL compilados y recarga en caliente.
//
// Cómo llegan los shaders al motor:
//   1. Cada Content/Shaders/<Nombre>.hlsl tiene dos puntos de entrada fijos, VSMain y PSMain.
//   2. Al compilar la solución, el Custom Build Tool de Renderer.vcxproj ejecuta fxc y deja
//      <Nombre>_VS.cso y <Nombre>_PS.cso en Binaries/<plataforma>/<config>/Shaders/.
//   3. En ejecución, FShaderLibrary lee esos .cso (bytecode ya compilado: arranque rápido y
//      errores de HLSL detectados al compilar, no al jugar).
//
// Recarga en caliente (solo Debug y Development): PollHotReload() mira cada medio segundo la
// fecha del .hlsl fuente; si cambió, lo recompila con D3DCompileFromFile. Si compila, el
// programa se sustituye en el sitio (los punteros FShaderProgram* siguen valiendo); si no, se
// conserva el anterior y el error de fxc se escribe en el registro y en OnShaderReloaded.
#pragma once

#include <chrono>
#include <filesystem>
#include <memory>
#include <vector>

#include "Containers/Array.h"
#include "RenderDevice.h"

namespace Faro::Renderer
{
    struct FShaderProgramDesc
    {
        FString Name; // nombre del .hlsl sin extensión
        TArray<D3D11_INPUT_ELEMENT_DESC> Layout;
    };

    // Shader de vértices + shader de píxeles + formato de vértice.
    class FShaderProgram
    {
    public:
        void Bind(ID3D11DeviceContext* Context) const;
        [[nodiscard]] bool IsValid() const noexcept { return VertexShader != nullptr && PixelShader != nullptr; }
        [[nodiscard]] const FString& GetName() const noexcept { return Desc.Name; }

    private:
        friend class FShaderLibrary;

        FShaderProgramDesc Desc;
        // Copia del bytecode: permite recrear los objetos tras perder el dispositivo sin releer disco.
        std::vector<uint8> VertexCode;
        std::vector<uint8> PixelCode;
        TComPtr<ID3D11VertexShader> VertexShader;
        TComPtr<ID3D11PixelShader> PixelShader;
        TComPtr<ID3D11InputLayout> InputLayout;
        std::filesystem::file_time_type SourceTime{};
    };

    class FShaderLibrary
    {
    public:
        FShaderLibrary() = default;
        ~FShaderLibrary();
        FShaderLibrary(const FShaderLibrary&) = delete;
        FShaderLibrary& operator=(const FShaderLibrary&) = delete;

        // CompiledDir: carpeta de los .cso. SourceDir: carpeta de los .hlsl (para la recarga).
        bool Initialize(FRenderDevice& InDevice, std::filesystem::path InCompiledDir, std::filesystem::path InSourceDir);
        // Carpetas por defecto: <exe>/Shaders y Content/Shaders.
        bool Initialize(FRenderDevice& InDevice);
        void Shutdown();

        // Devuelve el programa (lo carga la primera vez). El puntero vive lo que la biblioteca.
        // Nulo si no se pudo cargar.
        FShaderProgram* Load(const FShaderProgramDesc& Desc);

        [[nodiscard]] static constexpr bool IsHotReloadAvailable() noexcept { return FARO_RELEASE == 0; }
        // Comprueba si algún .hlsl cambió y lo recompila. Devuelve cuántos programas se sustituyeron.
        uint32 PollHotReload();

        // Nombre del programa, si se recargó bien y mensaje legible (con el error de fxc si falló).
        TMulticastDelegate<const FString&, bool, const FString&> OnShaderReloaded;

    private:
        bool CreateObjects(FShaderProgram& Program, const std::vector<uint8>& VertexCode, const std::vector<uint8>& PixelCode) const;
        bool CompileFromSource(const FString& Name, std::vector<uint8>& OutVertex, std::vector<uint8>& OutPixel, FString& OutError) const;
        void ReleaseGpuObjects();
        void RecreateGpuObjects();

        FRenderDevice* Device = nullptr;
        std::filesystem::path CompiledDir;
        std::filesystem::path SourceDir;
        std::vector<std::unique_ptr<FShaderProgram>> Programs;
        std::chrono::steady_clock::time_point NextPoll{};
        FDelegateHandle LostHandle;
        FDelegateHandle RestoredHandle;
    };
}
