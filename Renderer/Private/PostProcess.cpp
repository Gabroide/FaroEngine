// PostProcess.cpp — daltonismo y anti-parpadeo en pantalla completa (ver PostProcess.h).
#include "PostProcess.h"

#include "RendererModule.h"

namespace Faro::Renderer
{
    namespace
    {
        // Debe coincidir con el cbuffer de PostProcess.hlsl.
        struct FPostConstants
        {
            float ColorRows[3][4]; // filas de la matriz de color (w sin usar)
            float MaxStep;         // anti-parpadeo: cambio máximo por canal en este fotograma
            float HistoryValid;    // 1 si hay fotograma anterior con el que comparar
            float AntiFlicker;     // 1 = activo
            float Padding;
        };
        static_assert(sizeof(FPostConstants) % 16 == 0, "Los búferes de constantes van en bloques de 16 bytes.");

        void UnbindInputs(ID3D11DeviceContext* Context)
        {
            ID3D11ShaderResourceView* Null[2] = {};
            Context->PSSetShaderResources(0, 2, Null);
        }

        // bOutRecreated: la textura es nueva (su contenido no vale como fotograma anterior).
        bool EnsureSize(FRenderTarget& Target, ID3D11Device* Device, uint32 Width, uint32 Height, bool bDepth, bool* bOutRecreated = nullptr)
        {
            if (Target.IsValid() && Target.GetWidth() == Width && Target.GetHeight() == Height)
            {
                return true;
            }
            if (bOutRecreated != nullptr)
            {
                *bOutRecreated = true;
            }
            return Target.Create(Device, Width, Height, bDepth);
        }
    }

    float FPostProcess::ComputeAntiFlickerStep(double DeltaSeconds) noexcept
    {
        const double Clamped = DeltaSeconds < 0.0 ? 0.0 : (DeltaSeconds > 1.0 / 30.0 ? 1.0 / 30.0 : DeltaSeconds);
        return static_cast<float>(Clamped / AntiFlickerFullSwingSeconds);
    }

    bool FPostProcess::Initialize(FRenderDevice& Device, FShaderLibrary& Shaders)
    {
        Release();
        ID3D11Device* D3D = Device.GetDevice();
        if (D3D == nullptr)
        {
            return false;
        }
        FShaderProgramDesc Desc;
        Desc.Name = FString("PostProcess"); // sin formato de vértice: el triángulo sale de SV_VertexID
        Program = Shaders.Load(Desc);
        FPipelineStateDesc StateDesc;
        StateDesc.Cull = ECullMode::None;
        StateDesc.bDepthTest = false;
        StateDesc.bDepthWrite = false;
        const bool bOk = Program != nullptr && Constants.Create(D3D, EBufferUsage::Constant, sizeof(FPostConstants), nullptr) &&
                         State.Create(D3D, StateDesc);
        if (!bOk)
        {
            FARO_LOG(LogRenderer, Error, "El post-proceso no se pudo crear (¿falta PostProcess.hlsl compilado?).");
            Release();
        }
        return bOk;
    }

    void FPostProcess::Release() noexcept
    {
        Program = nullptr; // es de la biblioteca de shaders
        Constants.Release();
        State.Release();
        SceneTarget.Release();
        History[0].Release();
        History[1].Release();
        bHistoryValid = false;
    }

    const FRenderTarget* FPostProcess::GetSceneTarget(ID3D11Device* Device, uint32 Width, uint32 Height)
    {
        if (!EnsureSize(SceneTarget, Device, Width, Height, true))
        {
            return nullptr;
        }
        return &SceneTarget;
    }

    void FPostProcess::Apply(ID3D11Device* Device, ID3D11DeviceContext* Context, const FRenderTarget& Output, const FSceneStyle& Style)
    {
        if (!IsValid() || !Program->IsValid() || !SceneTarget.IsValid())
        {
            return;
        }
        const auto Now = std::chrono::steady_clock::now();
        const double Delta = std::chrono::duration<double>(Now - LastApply).count();
        LastApply = Now;

        // Corregir el daltonismo sobre los dos colores del alto contraste los cambiaría (y bajaría
        // su contraste); simularlo sí tiene sentido para revisar un diseño.
        const bool bCorrectInHighContrast = Style.bHighContrast && Style.ColorVisionFilter == EColorVisionFilter::Correct;
        const FColorMatrix Matrix =
            bCorrectInHighContrast ? FColorMatrix::Identity() : GetColorVisionMatrix(Style.ColorVision, Style.ColorVisionFilter);

        bool bAntiFlicker = Style.bAntiFlicker;
        bool bRecreated = false;
        if (bAntiFlicker && (!EnsureSize(History[0], Device, Output.GetWidth(), Output.GetHeight(), false, &bRecreated) ||
                             !EnsureSize(History[1], Device, Output.GetWidth(), Output.GetHeight(), false, &bRecreated)))
        {
            bAntiFlicker = false;
        }
        if (bRecreated)
        {
            // Historial recién creado (al redimensionar): leerlo daría negro o basura, es decir,
            // justo el destello que se quiere evitar. Este fotograma sale tal cual.
            bHistoryValid = false;
        }
        if (!bAntiFlicker)
        {
            bHistoryValid = false;
        }

        FPostConstants Data = {};
        for (int Row = 0; Row < 3; ++Row)
        {
            for (int Column = 0; Column < 3; ++Column)
            {
                Data.ColorRows[Row][Column] = Matrix.M[Row][Column];
            }
        }
        Data.MaxStep = ComputeAntiFlickerStep(Delta);
        Data.HistoryValid = bHistoryValid ? 1.0f : 0.0f;
        Data.AntiFlicker = bAntiFlicker ? 1.0f : 0.0f;
        Constants.Update(Context, &Data, sizeof(Data));

        const FRenderTarget& Destination = bAntiFlicker ? History[HistoryIndex] : Output;
        const FRenderTarget& Previous = History[HistoryIndex ^ 1u];
        UnbindInputs(Context);
        Destination.Bind(Context);
        Program->Bind(Context);
        State.Bind(Context);
        ID3D11Buffer* Buffers[] = {Constants.Get()};
        Context->PSSetConstantBuffers(0, 1, Buffers);
        ID3D11ShaderResourceView* Views[2] = {SceneTarget.GetShaderView(),
                                              bAntiFlicker && bHistoryValid ? Previous.GetShaderView() : SceneTarget.GetShaderView()};
        Context->PSSetShaderResources(0, 2, Views);
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        Context->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);
        Context->Draw(3, 0);
        // Fuera de los shaders antes de que el siguiente fotograma las use como destino.
        UnbindInputs(Context);

        if (bAntiFlicker)
        {
            Context->CopyResource(Output.GetTexture(), Destination.GetTexture());
            HistoryIndex ^= 1u;
            // Sin historial previo la imagen ya es la final; con él, avanza un paso más.
            SettleProgress = bHistoryValid ? SettleProgress + Data.MaxStep : 1.0f;
            bHistoryValid = true;
        }
        else
        {
            SettleProgress = 1.0f;
        }
    }
}
