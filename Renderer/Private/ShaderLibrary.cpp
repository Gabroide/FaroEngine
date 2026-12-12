// ShaderLibrary.cpp — carga de .cso y recarga en caliente de .hlsl (ver ShaderLibrary.h).
#include "ShaderLibrary.h"

#include <format>
#include <fstream>

#include "Paths.h"
#include "String/Text.h"
#include "RendererModule.h"

#if !FARO_RELEASE
#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler.lib")
#endif

namespace Faro::Renderer
{
    namespace
    {
        bool ReadFileBytes(const std::filesystem::path& Path, std::vector<uint8>& Out)
        {
            std::ifstream File(Path, std::ios::binary | std::ios::ate);
            if (!File)
            {
                return false;
            }
            const std::streamsize Size = File.tellg();
            if (Size <= 0)
            {
                return false;
            }
            Out.resize(static_cast<size_t>(Size));
            File.seekg(0);
            return static_cast<bool>(File.read(reinterpret_cast<char*>(Out.data()), Size));
        }

        // Mensaje traducido con el nombre del shader en {0}. Una traducción con marcadores
        // incorrectos devuelve el texto tal cual en vez de lanzar.
        [[nodiscard]] FString FormatShaderMessage(const FText& Pattern, const FString& Name)
        {
            const FString PatternText = Pattern.ToString();
            try
            {
                const std::string_view NameView = Name.View();
                return FString(std::vformat(PatternText.View(), std::make_format_args(NameView)));
            }
            catch (const std::format_error&)
            {
                return PatternText;
            }
        }

        [[nodiscard]] std::filesystem::file_time_type GetWriteTime(const std::filesystem::path& Path)
        {
            std::error_code Error;
            const auto Time = std::filesystem::last_write_time(Path, Error);
            return Error ? std::filesystem::file_time_type{} : Time;
        }
    }

    void FShaderProgram::Bind(ID3D11DeviceContext* Context) const
    {
        Context->IASetInputLayout(InputLayout.Get());
        Context->VSSetShader(VertexShader.Get(), nullptr, 0);
        Context->PSSetShader(PixelShader.Get(), nullptr, 0);
    }

    FShaderLibrary::~FShaderLibrary()
    {
        Shutdown();
    }

    bool FShaderLibrary::Initialize(FRenderDevice& InDevice)
    {
        return Initialize(InDevice, FPaths::GetExecutableDir() / L"Shaders", FPaths::FindEngineContentDir() / L"Shaders");
    }

    bool FShaderLibrary::Initialize(FRenderDevice& InDevice, std::filesystem::path InCompiledDir, std::filesystem::path InSourceDir)
    {
        Shutdown();
        Device = &InDevice;
        CompiledDir = std::move(InCompiledDir);
        SourceDir = std::move(InSourceDir);
        // Los objetos D3D mueren con el dispositivo; el bytecode no, y con él se recrean.
        LostHandle = Device->OnDeviceLost.Add([this] { ReleaseGpuObjects(); });
        RestoredHandle = Device->OnDeviceRestored.Add([this] { RecreateGpuObjects(); });
        return true;
    }

    void FShaderLibrary::Shutdown()
    {
        if (Device == nullptr)
        {
            return;
        }
        Device->OnDeviceLost.Remove(LostHandle);
        Device->OnDeviceRestored.Remove(RestoredHandle);
        Programs.clear();
        Device = nullptr;
    }

    FShaderProgram* FShaderLibrary::Load(const FShaderProgramDesc& Desc)
    {
        if (Device == nullptr || !Device->IsValid())
        {
            return nullptr;
        }
        for (const std::unique_ptr<FShaderProgram>& Existing : Programs)
        {
            if (Existing->Desc.Name == Desc.Name)
            {
                return Existing.get();
            }
        }

        auto Program = std::make_unique<FShaderProgram>();
        Program->Desc = Desc;
        const std::wstring Base = Desc.Name.ToWide();
        std::vector<uint8> VertexCode;
        std::vector<uint8> PixelCode;
        bool bLoaded = ReadFileBytes(CompiledDir / (Base + L"_VS.cso"), VertexCode) &&
                       ReadFileBytes(CompiledDir / (Base + L"_PS.cso"), PixelCode);
        if (!bLoaded && IsHotReloadAvailable())
        {
            // Sin .cso (ejecutable copiado a mano, por ejemplo) se intenta compilar el fuente.
            FString Error;
            bLoaded = CompileFromSource(Desc.Name, VertexCode, PixelCode, Error);
            if (!bLoaded)
            {
                FARO_LOG(LogRenderer, Error, "El shader {} no se pudo compilar: {}", Desc.Name, Error);
            }
        }
        if (!bLoaded)
        {
            FARO_LOG(LogRenderer, Error, "No se encuentra el shader compilado {} en {}.", Desc.Name,
                     FString::FromWide(CompiledDir.wstring()));
            return nullptr;
        }
        if (!CreateObjects(*Program, VertexCode, PixelCode))
        {
            FARO_LOG(LogRenderer, Error, "El shader {} no es válido para este dispositivo.", Desc.Name);
            return nullptr;
        }
        Program->VertexCode = std::move(VertexCode);
        Program->PixelCode = std::move(PixelCode);
        Program->SourceTime = GetWriteTime(SourceDir / (Base + L".hlsl"));
        Programs.push_back(std::move(Program));
        return Programs.back().get();
    }

    bool FShaderLibrary::CreateObjects(FShaderProgram& Program, const std::vector<uint8>& VertexCode,
                                       const std::vector<uint8>& PixelCode) const
    {
        ID3D11Device* D3D = Device->GetDevice();
        TComPtr<ID3D11VertexShader> Vertex;
        TComPtr<ID3D11PixelShader> Pixel;
        TComPtr<ID3D11InputLayout> Layout;
        if (FAILED(D3D->CreateVertexShader(VertexCode.data(), VertexCode.size(), nullptr, &Vertex)) ||
            FAILED(D3D->CreatePixelShader(PixelCode.data(), PixelCode.size(), nullptr, &Pixel)) ||
            // Sin formato de vértice (pasadas de pantalla completa que generan los vértices con
            // SV_VertexID, 04C): no hay input layout; fijar uno nulo es válido.
            (!Program.Desc.Layout.empty() &&
             FAILED(D3D->CreateInputLayout(Program.Desc.Layout.data(), static_cast<UINT>(Program.Desc.Layout.size()), VertexCode.data(),
                                           VertexCode.size(), &Layout))))
        {
            return false;
        }
        // Se sustituye solo si todo se creó: un fallo nunca deja un programa a medias.
        Program.VertexShader = std::move(Vertex);
        Program.PixelShader = std::move(Pixel);
        Program.InputLayout = std::move(Layout);
        return true;
    }

    bool FShaderLibrary::CompileFromSource(const FString& Name, std::vector<uint8>& OutVertex, std::vector<uint8>& OutPixel,
                                           FString& OutError) const
    {
#if FARO_RELEASE
        (void)Name;
        (void)OutVertex;
        (void)OutPixel;
        OutError = FString("la compilación en ejecución no existe en Release.");
        return false;
#else
        const std::filesystem::path Source = SourceDir / (Name.ToWide() + L".hlsl");
        UINT Flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_WARNINGS_ARE_ERRORS;
#if FARO_DEBUG
        Flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
        Flags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif
        auto CompileStage = [&](const char* Entry, const char* Target, std::vector<uint8>& Out) {
            TComPtr<ID3DBlob> Code;
            TComPtr<ID3DBlob> Errors;
            const HRESULT Result = D3DCompileFromFile(Source.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, Entry, Target, Flags, 0,
                                                      &Code, &Errors);
            if (FAILED(Result))
            {
                OutError = Errors != nullptr ? FString(std::string_view(static_cast<const char*>(Errors->GetBufferPointer()),
                                                                        Errors->GetBufferSize()))
                                             : FString::Printf("no se pudo leer {} (código {:#010x}).",
                                                               FString::FromWide(Source.wstring()), static_cast<uint32>(Result));
                return false;
            }
            const auto* Bytes = static_cast<const uint8*>(Code->GetBufferPointer());
            Out.assign(Bytes, Bytes + Code->GetBufferSize());
            return true;
        };
        return CompileStage("VSMain", "vs_5_0", OutVertex) && CompileStage("PSMain", "ps_5_0", OutPixel);
#endif
    }

    uint32 FShaderLibrary::PollHotReload()
    {
        if (!IsHotReloadAvailable() || Device == nullptr || !Device->IsValid())
        {
            return 0;
        }
        // Mirar el disco cada fotograma sería un desperdicio: medio segundo basta para editar.
        const auto Now = std::chrono::steady_clock::now();
        if (Now < NextPoll)
        {
            return 0;
        }
        NextPoll = Now + std::chrono::milliseconds(500);

        uint32 Reloaded = 0;
        for (const std::unique_ptr<FShaderProgram>& Program : Programs)
        {
            const auto Time = GetWriteTime(SourceDir / (Program->Desc.Name.ToWide() + L".hlsl"));
            if (Time == std::filesystem::file_time_type{} || Time == Program->SourceTime)
            {
                continue;
            }
            std::vector<uint8> VertexCode;
            std::vector<uint8> PixelCode;
            FString Error;
            if (!CompileFromSource(Program->Desc.Name, VertexCode, PixelCode, Error))
            {
                // Un editor de texto puede tener el archivo bloqueado mientras guarda: si no hubo
                // mensaje de fxc, se reintenta en la próxima comprobación.
                if (Error.Contains("no se pudo leer"))
                {
                    continue;
                }
                Program->SourceTime = Time;
                FARO_LOG(LogRenderer, Error, "El shader {} tiene errores; se mantiene la versión anterior. {}", Program->Desc.Name, Error);
                OnShaderReloaded.Broadcast(
                    Program->Desc.Name, false,
                    FormatShaderMessage(FARO_TEXT("Renderer", "ShaderConErrores",
                                                  "El shader {0} tiene errores; se mantiene la versión anterior. Los detalles están "
                                                  "en el registro de salida."),
                                        Program->Desc.Name));
                continue;
            }
            Program->SourceTime = Time;
            if (!CreateObjects(*Program, VertexCode, PixelCode))
            {
                FARO_LOG(LogRenderer, Error, "El shader {} compiló pero no coincide con su formato de vértice.", Program->Desc.Name);
                OnShaderReloaded.Broadcast(
                    Program->Desc.Name, false,
                    FormatShaderMessage(FARO_TEXT("Renderer", "ShaderFormatoVertice",
                                                  "El shader {0} no coincide con su formato de vértice. Los detalles están en el "
                                                  "registro de salida."),
                                        Program->Desc.Name));
                continue;
            }
            Program->VertexCode = std::move(VertexCode);
            Program->PixelCode = std::move(PixelCode);
            ++Reloaded;
            FARO_LOG(LogRenderer, Log, "Shader {} recargado.", Program->Desc.Name);
            OnShaderReloaded.Broadcast(Program->Desc.Name, true,
                                       FormatShaderMessage(FARO_TEXT("Renderer", "ShaderRecargado", "Shader {0} recargado."),
                                                           Program->Desc.Name));
        }
        return Reloaded;
    }

    void FShaderLibrary::ReleaseGpuObjects()
    {
        for (const std::unique_ptr<FShaderProgram>& Program : Programs)
        {
            Program->VertexShader.Reset();
            Program->PixelShader.Reset();
            Program->InputLayout.Reset();
        }
    }

    void FShaderLibrary::RecreateGpuObjects()
    {
        for (const std::unique_ptr<FShaderProgram>& Program : Programs)
        {
            if (!CreateObjects(*Program, Program->VertexCode, Program->PixelCode))
            {
                FARO_LOG(LogRenderer, Error, "El shader {} no se pudo recrear tras perder el dispositivo.", Program->Desc.Name);
            }
        }
    }
}
