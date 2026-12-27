// MeshScene.cpp — dibujo de una malla con materiales PBR y cámara en órbita (ver MeshScene.h).
#include "MeshScene.h"

#include "GpuProfiler.h"
#include <algorithm>
#include <iterator>

#include "RendererModule.h"

namespace Faro::Renderer
{
    namespace
    {
        // Deben coincidir byte a byte con los cbuffer de MeshPBR.hlsl.
        struct FMeshObjectConstants
        {
            FMatrix44 WorldViewProj;
            FMatrix44 World;
            float CameraPosition[4];
            float CameraForward[4];
            float Foreground[4];
            float Background[4];
            float HighContrast;
            float OutlineWidth;
            float Padding[2];
        };
        struct FMaterialConstants
        {
            float BaseColor[4];
            float Emissive[4];
            float Metallic;
            float Roughness;
            float NormalScale;
            float Padding;
        };
        static_assert(sizeof(FMeshObjectConstants) % 16 == 0, "Los búferes de constantes van en bloques de 16 bytes.");
        static_assert(sizeof(FMaterialConstants) % 16 == 0, "Los búferes de constantes van en bloques de 16 bytes.");

        struct FShadowConstants
        {
            FMatrix44 WorldLightViewProj;
        };
        // Debe coincidir con el cbuffer de Sky.hlsl.
        struct FSkyConstants
        {
            float CameraForward[4];
            float CameraRight[4];
            float CameraUp[4];
            float Zenith[4];
            float Horizon[4];
            float Ground[4];
            float SunToLight[4];
            float SunColor[4];
        };
        static_assert(sizeof(FSkyConstants) % 16 == 0, "Los búferes de constantes van en bloques de 16 bytes.");

        constexpr float TurntableSpeed = 20.0f; // grados por segundo: lento, para no marear
        // La sombra cubre una esfera algo mayor que la malla (su sombra cae sobre el suelo cercano).
        constexpr float ShadowRadiusScale = 2.0f;
        constexpr float GroundHalfSizeScale = 6.0f; // suelo de 12 radios de lado: llega hasta la niebla
        const FLinearColor GroundColor{0.42f, 0.42f, 0.40f, 1.0f};

        void CopyColor(float (&Out)[4], const FLinearColor& Color) noexcept
        {
            Out[0] = Color.R;
            Out[1] = Color.G;
            Out[2] = Color.B;
            Out[3] = Color.A;
        }
        void CopyVector(float (&Out)[4], const FVector3& V, float W) noexcept
        {
            Out[0] = V.X;
            Out[1] = V.Y;
            Out[2] = V.Z;
            Out[3] = W;
        }
    }

    bool FMeshScene::LoadMesh(const std::filesystem::path& Path, FString& OutError, const FMeshImportOptions& Options)
    {
        if (!Mesh.Load(Path, OutError, Options))
        {
            return false;
        }
        ResetCamera();
        ResetLighting();
        return true;
    }

    bool FMeshScene::LoadMesh(FMeshData&& Data, FString& OutError)
    {
        if (!Mesh.LoadFromData(std::move(Data), OutError))
        {
            return false;
        }
        ResetCamera();
        ResetLighting();
        return true;
    }

    const FStaticMesh* FMeshScene::AddMesh(const std::string& Key, FMeshData&& Data, FString& OutError)
    {
        auto Added = std::make_unique<FStaticMesh>();
        if (!Added->LoadFromData(std::move(Data), OutError))
        {
            return nullptr;
        }
        RemoveMesh(Key);
        if (GpuDevice != nullptr)
        {
            Added->CreateGpu(GpuDevice, BaseMaterial);
        }
        return (ExtraMeshes[Key] = std::move(Added)).get();
    }

    const FStaticMesh* FMeshScene::FindMesh(const std::string& Key) const
    {
        const auto It = ExtraMeshes.find(Key);
        return It != ExtraMeshes.end() ? It->second.get() : nullptr;
    }

    bool FMeshScene::CanDrawSkinned(const FStaticMesh* Skinned) const noexcept
    {
        return SkinnedProgram != nullptr && SkinnedProgram->IsValid() && Skinned != nullptr && Skinned->IsGpuReady() &&
               Skinned->GetSkinBuffer().IsValid();
    }

    void FMeshScene::RemoveMesh(const std::string& Key)
    {
        const auto It = ExtraMeshes.find(Key);
        if (It != ExtraMeshes.end())
        {
            // Hasta el siguiente SetInstances, esas copias se dibujan con la malla principal.
            std::replace(InstanceMeshes.begin(), InstanceMeshes.end(), static_cast<const FStaticMesh*>(It->second.get()),
                         static_cast<const FStaticMesh*>(nullptr));
            std::erase_if(SkinnedInstances, [&](const FSkinnedInstance& Instance) { return Instance.Mesh == It->second.get(); });
            ExtraMeshes.erase(It);
        }
    }

    void FMeshScene::ResetCamera() noexcept
    {
        const ECameraProjection Projection = Camera.Projection;
        Orbit = {};
        Orbit.Frame(Mesh.GetData().GetBoundsCenter(), Mesh.GetData().GetBoundsRadius(), Camera.FieldOfViewY);
        // Tres cuartos: delante del modelo (+X) y algo hacia su derecha (+Y), un poco elevada.
        const FViewPresetPose Pose = GetViewPresetPose(EViewPreset::Perspective);
        Orbit.Yaw = Pose.Yaw;
        Orbit.Pitch = Pose.Pitch;
        Camera.Projection = Projection;
        Orbit.Apply(Camera);
    }

    void FMeshScene::SetViewPreset(EViewPreset Preset) noexcept
    {
        const FViewPresetPose Pose = GetViewPresetPose(Preset);
        Orbit.Yaw = Pose.Yaw;
        Orbit.Pitch = Pose.Pitch;
        Camera.Projection = Pose.Projection;
        Orbit.Apply(Camera);
    }

    void FMeshScene::ResetLighting() noexcept
    {
        const FMeshData& Data = Mesh.GetData();
        const FVector3 Center = Data.GetBoundsCenter();
        const float Radius = FMath::Max(Data.GetBoundsRadius(), 1.0f);
        Lighting = {};
        Lighting.LocalLights.clear();

        // Puntual cálida cerca de lo alto (en la malla de muestra, la linterna del faro).
        FLocalLight Lantern;
        Lantern.Type = ELocalLightType::Point;
        Lantern.Position = {Center.X, Center.Y, Data.BoundsMax.Z - (Data.BoundsMax.Z - Data.BoundsMin.Z) * 0.12f};
        Lantern.Color = {1.0f, 0.82f, 0.50f, 1.0f};
        Lantern.Intensity = 1.2f;
        Lantern.Range = Radius * 1.2f;
        Lighting.LocalLights.push_back(Lantern);

        // Foco frío desde delante a la izquierda y arriba, apuntando al centro. La intensidad se
        // calcula para que llegue al objeto con fuerza parecida sea cual sea el tamaño de la malla.
        FLocalLight Spot;
        Spot.Type = ELocalLightType::Spot;
        Spot.Position = Center + FVector3{Radius * 1.5f, -Radius * 1.0f, Radius * 1.6f};
        Spot.Direction = (Center - Spot.Position).GetSafeNormal();
        Spot.Color = {0.60f, 0.75f, 1.0f, 1.0f};
        const float SpotDistance = FVector3::Distance(Spot.Position, Center);
        Spot.Intensity = 0.6f / FMath::Max(ComputeLightAttenuation(SpotDistance, SpotDistance * 2.0f), 1e-3f);
        Spot.Range = SpotDistance * 2.0f;
        Spot.InnerConeDegrees = 18.0f;
        Spot.OuterConeDegrees = 28.0f;
        Lighting.LocalLights.push_back(Spot);

        UpdateFog();
    }

    void FMeshScene::UpdateFog() noexcept
    {
        // Nada sobre lo que se mira (a unos 2 radios de la cámara) y casi opaca en el borde del suelo.
        // Lo que se mira puede ser un nivel entero: con el radio de una sola malla, sus bloques
        // más lejanos se borraban del todo y solo quedaba el contorno (14A).
        float Radius = FMath::Max(Mesh.GetData().GetBoundsRadius(), 1.0f);
        Radius = FMath::Max(Radius, bExternalView && ExternalFocusRadius > 0.0f ? ExternalFocusRadius : ShadowFocusRadius);
        Lighting.Sky.FogStart = Radius * 3.0f;
        Lighting.Sky.FogDensity = 0.25f / Radius;
    }

    float FMeshScene::GetShadowRadius() const noexcept
    {
        if (bExternalView && ExternalFocusRadius > 0.0f)
        {
            return ExternalFocusRadius;
        }
        if (ShadowFocusRadius > 0.0f)
        {
            return ShadowFocusRadius;
        }
        return FMath::Max(Mesh.GetData().GetBoundsRadius(), 1.0f) * ShadowRadiusScale;
    }

    FMatrix44 FMeshScene::GetShadowMatrix() const noexcept
    {
        // Con vista externa la sombra se centra en el foco (el jugador): un nivel entero no cabe
        // en un solo mapa de sombras con detalle suficiente (sin cascadas, ver deuda de 04C).
        // Sin radio, la vista externa no manda sobre la sombra: el editor enseña así un nivel entero desde otra cámara (13D).
        const FVector3 Center = bExternalView && ExternalFocusRadius > 0.0f ? ExternalFocus
                                : ShadowFocusRadius > 0.0f ? ShadowFocusCenter
                                                           : Mesh.GetData().GetBoundsCenter();
        return MakeDirectionalShadowMatrix(Lighting.Sun.Direction, Center, GetShadowRadius());
    }

    void FMeshScene::SetExternalView(const FCamera& InCamera, const FVector3& Focus, float FocusRadius) noexcept
    {
        bExternalView = true;
        ExternalCamera = InCamera;
        ExternalFocus = Focus;
        ExternalFocusRadius = FocusRadius;
        UpdateFog();
    }

    bool FMeshScene::Initialize(FRenderDevice& Device, FShaderLibrary& Shaders)
    {
        Release();
        ID3D11Device* D3D = Device.GetDevice();
        if (D3D == nullptr || !HasMesh())
        {
            return false;
        }
        FPipelineStateDesc Solid;
        Solid.Cull = ECullMode::Back;
        FPipelineStateDesc Outline;
        Outline.Cull = ECullMode::Front; // casco invertido: solo asoma por fuera de la silueta
        FPipelineStateDesc Ground;
        Ground.Cull = ECullMode::None;
        const bool bOk = OutlineState.Create(D3D, Outline) && BaseMaterial.Initialize(D3D, Shaders) && Mesh.CreateGpu(D3D, BaseMaterial) &&
                         ObjectConstants.Create(D3D, EBufferUsage::Constant, sizeof(FMeshObjectConstants), nullptr) &&
                         MaterialConstants.Create(D3D, EBufferUsage::Constant, sizeof(FMaterialConstants), nullptr) &&
                         LightingConstants.Create(D3D, EBufferUsage::Constant, sizeof(FLightingConstants), nullptr) &&
                         Sampler.Create(D3D, ESamplerFilter::Anisotropic, ESamplerAddress::Wrap) && SolidState.Create(D3D, Solid) &&
                         GroundState.Create(D3D, Ground);
        if (!bOk)
        {
            FARO_LOG(LogRenderer, Error, "La escena de malla no se pudo crear.");
            Release();
            return false;
        }

        GpuDevice = D3D;
        for (const auto& [Key, Extra] : ExtraMeshes)
        {
            Extra->CreateGpu(D3D, BaseMaterial);
        }

        // Sombra (opcional): sin ella la escena funciona, solo que sin sombra.
        FShaderProgramDesc ShadowDesc;
        ShadowDesc.Name = FString("ShadowDepth");
        ShadowDesc.Layout = FMaterial::GetVertexLayout();
        ShadowProgram = Shaders.Load(ShadowDesc);
        FPipelineStateDesc ShadowPipeline;
        ShadowPipeline.Cull = ECullMode::None; // mallas abiertas también proyectan sombra
        ShadowPipeline.DepthBias = 0;
        ShadowPipeline.SlopeScaledDepthBias = 1.5f;
        if (ShadowProgram == nullptr || !ShadowMap.Create(D3D) || !ShadowState.Create(D3D, ShadowPipeline) ||
            !ShadowConstants.Create(D3D, EBufferUsage::Constant, sizeof(FShadowConstants), nullptr))
        {
            FARO_LOG(LogRenderer, Warning, "La escena se dibuja sin sombras: no se pudo crear el mapa de sombras.");
            ShadowProgram = nullptr;
            ShadowMap.Release();
        }

        // Mallas con esqueleto (opcional): sin sus shaders, los personajes no se ven, pero el nivel sí.
        const auto LoadSkinned = [&Shaders](const char* Name) {
            FShaderProgramDesc Desc;
            Desc.Name = FString(Name);
            Desc.Layout = FMaterial::GetVertexLayout();
            Desc.Layout.push_back({"BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 1, offsetof(FSkinVertex, Joint), D3D11_INPUT_PER_VERTEX_DATA, 0});
            Desc.Layout.push_back({"BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(FSkinVertex, Weight), D3D11_INPUT_PER_VERTEX_DATA, 0});
            return Shaders.Load(Desc);
        };
        SkinnedProgram = LoadSkinned("MeshPBRSkinned");
        SkinnedShadowProgram = LoadSkinned("ShadowDepthSkinned");
        if (SkinnedProgram == nullptr || !BoneConstants.Create(D3D, EBufferUsage::Constant, sizeof(FMatrix44) * MaxSkinJoints, nullptr))
        {
            FARO_LOG(LogRenderer, Warning, "Las mallas con esqueleto no se dibujarán: falta MeshPBRSkinned.hlsl compilado.");
            SkinnedProgram = nullptr;
        }

        // Cielo (opcional).
        FShaderProgramDesc SkyDesc;
        SkyDesc.Name = FString("Sky");
        SkyProgram = Shaders.Load(SkyDesc);
        FPipelineStateDesc SkyPipeline;
        SkyPipeline.Cull = ECullMode::None;
        SkyPipeline.bDepthTest = false;
        SkyPipeline.bDepthWrite = false;
        if (SkyProgram == nullptr || !SkyState.Create(D3D, SkyPipeline) ||
            !SkyConstants.Create(D3D, EBufferUsage::Constant, sizeof(FSkyConstants), nullptr))
        {
            FARO_LOG(LogRenderer, Warning, "La escena se dibuja sin cielo: falta Sky.hlsl compilado.");
            SkyProgram = nullptr;
        }

        // Suelo: un cuadrado horizontal bajo la malla, centrado en ella.
        const FMeshData& Data = Mesh.GetData();
        const FVector3 Center = Data.GetBoundsCenter();
        const float Half = FMath::Max(Data.GetBoundsRadius(), 1.0f) * GroundHalfSizeScale;
        const float Z = Data.BoundsMin.Z;
        const FMeshVertex Vertices[4] = {
            {{Center.X - Half, Center.Y - Half, Z}, {0, 0, 1}, {1, 0, 0, 1}, {0, 0}},
            {{Center.X + Half, Center.Y - Half, Z}, {0, 0, 1}, {1, 0, 0, 1}, {1, 0}},
            {{Center.X + Half, Center.Y + Half, Z}, {0, 0, 1}, {1, 0, 0, 1}, {1, 1}},
            {{Center.X - Half, Center.Y + Half, Z}, {0, 0, 1}, {1, 0, 0, 1}, {0, 1}},
        };
        const uint32 Indices[6] = {0, 1, 2, 0, 2, 3};
        if (!GroundVertices.Create(D3D, EBufferUsage::Vertex, sizeof(Vertices), Vertices, sizeof(FMeshVertex)) ||
            !GroundIndices.Create(D3D, EBufferUsage::Index, sizeof(Indices), Indices, sizeof(uint32)))
        {
            GroundVertices.Release();
            GroundIndices.Release();
        }
        return true;
    }

    void FMeshScene::Release() noexcept
    {
        GpuDevice = nullptr;
        Mesh.ReleaseGpu();
        for (const auto& [Key, Extra] : ExtraMeshes)
        {
            Extra->ReleaseGpu();
        }
        BaseMaterial.Release();
        ObjectConstants.Release();
        MaterialConstants.Release();
        LightingConstants.Release();
        ShadowConstants.Release();
        SkyConstants.Release();
        BoneConstants.Release();
        GroundVertices.Release();
        GroundIndices.Release();
        Sampler.Release();
        SolidState.Release();
        OutlineState.Release();
        GroundState.Release();
        ShadowState.Release();
        SkyState.Release();
        ShadowMap.Release();
        ShadowProgram = nullptr;
        SkyProgram = nullptr;
        SkinnedProgram = nullptr;
        SkinnedShadowProgram = nullptr;
    }

    void FMeshScene::Tick(double DeltaSeconds, bool bAnimate)
    {
        if (bAnimate)
        {
            TurntableDegrees = FMath::Fmod(TurntableDegrees + static_cast<float>(DeltaSeconds) * TurntableSpeed, 360.0f);
        }
        Orbit.Apply(Camera);
    }

    FMatrix44 FMeshScene::GetWorldMatrix() const noexcept
    {
        // Gira alrededor del eje vertical que pasa por el centro de la malla (no por el origen del
        // archivo, que puede estar en cualquier sitio).
        const FVector3 Center = Mesh.GetData().GetBoundsCenter();
        return FMatrix44::MakeTranslation(Center * -1.0f) *
               FMatrix44::MakeRotation(FQuat({0, 0, 1}, FMath::DegreesToRadians(TurntableDegrees))) * FMatrix44::MakeTranslation(Center);
    }

    void FMeshScene::BindMeshBuffers(ID3D11DeviceContext* Context, const FStaticMesh& Drawn)
    {
        ID3D11Buffer* Vertices[] = {Drawn.GetVertexBuffer().Get()};
        const UINT Stride = sizeof(FMeshVertex);
        const UINT Offset = 0;
        Context->IASetVertexBuffers(0, 1, Vertices, &Stride, &Offset);
        Context->IASetIndexBuffer(Drawn.GetIndexBuffer().Get(), DXGI_FORMAT_R32_UINT, 0);
    }

    void FMeshScene::BindDrawItem(ID3D11DeviceContext* Context, const FDrawItem& Item, const FShaderProgram& Static, const FShaderProgram* Skinned)
    {
        BindMeshBuffers(Context, *Item.Mesh);
        if (Item.Skin == nullptr)
        {
            Static.Bind(Context);
            return;
        }
        Skinned->Bind(Context);
        ID3D11Buffer* const Vertices[] = {Item.Mesh->GetSkinBuffer().Get()};
        const UINT Stride = sizeof(FSkinVertex);
        const UINT Offset = 0;
        Context->IASetVertexBuffers(1, 1, Vertices, &Stride, &Offset);
        const size_t Count = FMath::Min(Item.Skin->SkinMatrices.size(), static_cast<size_t>(MaxSkinJoints));
        BoneConstants.Update(Context, Item.Skin->SkinMatrices.data(), static_cast<uint32>(Count * sizeof(FMatrix44)));
        ID3D11Buffer* const Buffers[] = {BoneConstants.Get()};
        Context->VSSetConstantBuffers(3, 1, Buffers);
    }

    void FMeshScene::RenderShadow(ID3D11DeviceContext* Context, const TArray<FDrawItem>& Items, const FMatrix44& ShadowMatrix)
    {
        if (!ShadowProgram->IsValid())
        {
            return;
        }
        ShadowMap.BeginRender(Context);
        ShadowState.Bind(Context);
        ID3D11Buffer* Buffers[] = {ShadowConstants.Get()};
        Context->VSSetConstantBuffers(0, 1, Buffers);
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const bool bSkinnedShadows = SkinnedShadowProgram != nullptr && SkinnedShadowProgram->IsValid();
        for (const FDrawItem& Item : Items)
        {
            if (Item.Skin != nullptr && (!bSkinnedShadows || !Item.Skin->bCastShadow))
            {
                continue;
            }
            BindDrawItem(Context, Item, *ShadowProgram, SkinnedShadowProgram);
            FShadowConstants Data;
            Data.WorldLightViewProj = *Item.World * ShadowMatrix;
            ShadowConstants.Update(Context, &Data, sizeof(Data));
            Context->DrawIndexed(static_cast<UINT>(Item.Mesh->GetData().Indices.size()), 0, 0);
        }
    }

    void FMeshScene::RenderSky(ID3D11DeviceContext* Context, float Aspect)
    {
        if (!SkyProgram->IsValid())
        {
            return;
        }
        const FLightingConstants Packed = PackLighting(Lighting, {});
        FSkyConstants Data = {};
        const bool bOrtho = Camera.Projection == ECameraProjection::Orthographic;
        const float TanY = FMath::Tan(FMath::DegreesToRadians(Camera.FieldOfViewY) * 0.5f);
        CopyVector(Data.CameraForward, Camera.GetForward(), bOrtho ? 1.0f : 0.0f);
        CopyVector(Data.CameraRight, Camera.GetRight(), TanY * Aspect);
        CopyVector(Data.CameraUp, Camera.GetUp(), TanY);
        CopyColor(Data.Zenith, Lighting.Sky.Zenith);
        CopyColor(Data.Horizon, Lighting.Sky.Horizon);
        CopyColor(Data.Ground, Lighting.Sky.Ground);
        std::copy(std::begin(Packed.SunToLight), std::end(Packed.SunToLight), std::begin(Data.SunToLight));
        CopyColor(Data.SunColor, Lighting.Sun.Color);
        SkyConstants.Update(Context, &Data, sizeof(Data));
        SkyProgram->Bind(Context);
        SkyState.Bind(Context);
        ID3D11Buffer* Buffers[] = {SkyConstants.Get()};
        Context->VSSetConstantBuffers(0, 1, Buffers);
        Context->PSSetConstantBuffers(0, 1, Buffers);
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        Context->Draw(3, 0);
    }

    void FMeshScene::Render(ID3D11DeviceContext* Context, const FRenderTarget& Target, const FSceneStyle& Style, FGpuProfiler* Gpu)
    {
        FShaderProgram* Program = BaseMaterial.GetProgram();
        if (!IsValid() || Program == nullptr || !Program->IsValid() || Target.GetHeight() == 0)
        {
            return;
        }
        if (bExternalView)
        {
            Camera = ExternalCamera;
        }
        else
        {
            Orbit.Apply(Camera);
        }
        const float Aspect = static_cast<float>(Target.GetWidth()) / static_cast<float>(Target.GetHeight());
        // Una matriz por copia de la malla (sin instancias: la de la plataforma giratoria).
        // Con el modo de instancias (editor, 06A) una lista vacía es un nivel vacío: no se dibuja malla.
        const TArray<FMatrix44> Worlds = (Instances.empty() && SkinnedInstances.empty() && !bInstancesOnly) ? TArray<FMatrix44>{GetWorldMatrix()} : Instances;
        const FMatrix44 World = Worlds.empty() ? FMatrix44::Identity : Worlds.front();
        TArray<FDrawItem> Items;
        Items.reserve(Worlds.size() + SkinnedInstances.size());
        for (size_t Index = 0; Index < Worlds.size(); ++Index)
        {
            Items.push_back({&GetInstanceMesh(Index), &Worlds[Index], nullptr});
        }
        for (const FSkinnedInstance& Instance : SkinnedInstances)
        {
            if (CanDrawSkinned(Instance.Mesh) && !Instance.SkinMatrices.empty())
            {
                Items.push_back({Instance.Mesh, &Instance.World, &Instance});
            }
        }
        const FMatrix44 ViewProjection = Camera.GetViewProjection(Aspect);
        const bool bLit = !Style.bHighContrast;
        const bool bShadows = bLit && Style.bShadows && Lighting.Sun.bCastShadows && HasShadows();
        const FMatrix44 ShadowMatrix = GetShadowMatrix();

        // 1. Sombra (cambia el destino de dibujo: después se vuelve a fijar el de la escena).
        if (bShadows)
        {
            RenderShadow(Context, Items, ShadowMatrix);
            if (Gpu != nullptr)
            {
                Gpu->Mark(Context, EProfileTrack::GpuShadows);
            }
        }
        Target.Bind(Context);

        // 2. Cielo.
        if (bLit && Style.bSkyAndFog && SkyProgram != nullptr)
        {
            RenderSky(Context, Aspect);
        }

        // 3. Suelo y malla.
        FMeshObjectConstants Object = {};
        Object.WorldViewProj = World * ViewProjection;
        Object.World = World;
        CopyVector(Object.CameraPosition, Camera.Position, Camera.Projection == ECameraProjection::Orthographic ? 1.0f : 0.0f);
        CopyVector(Object.CameraForward, Camera.GetForward(), 0.0f);
        CopyColor(Object.Foreground, Style.Foreground);
        CopyColor(Object.Background, Style.Background);
        Object.HighContrast = !Style.bHighContrast ? 0.0f : (Style.bSilhouettes ? 2.0f : 1.0f);

        FLightingPackOptions PackOptions;
        PackOptions.ShadowViewProj = ShadowMatrix;
        PackOptions.bShadows = bShadows;
        PackOptions.bFog = bLit && Style.bSkyAndFog;
        if (ShadowMap.IsValid())
        {
            // Desplazamiento por la normal de 1,5 texels (en unidades del mundo) y sesgo pequeño
            // en profundidad normalizada: juntos quitan el acné sin despegar la sombra del objeto.
            const float ShadowRadius = GetShadowRadius();
            PackOptions.ShadowTexelSize = 1.0f / static_cast<float>(ShadowMap.GetSize());
            PackOptions.ShadowNormalOffset = 1.5f * 2.0f * ShadowRadius / static_cast<float>(ShadowMap.GetSize());
            PackOptions.ShadowBias = 0.0005f;
        }
        const FLightingConstants LightingData = PackLighting(Lighting, PackOptions);
        LightingConstants.Update(Context, &LightingData, sizeof(LightingData));

        Program->Bind(Context);
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11Buffer* Buffers[] = {ObjectConstants.Get(), MaterialConstants.Get(), LightingConstants.Get()};
        Context->VSSetConstantBuffers(0, 3, Buffers);
        Context->PSSetConstantBuffers(0, 3, Buffers);
        ID3D11SamplerState* Samplers[] = {Sampler.Get()};
        Context->PSSetSamplers(0, 1, Samplers);
        if (ShadowMap.IsValid())
        {
            ShadowMap.BindForReading(Context);
        }
        const auto BindFallbackTextures = [&] {
            ID3D11ShaderResourceView* Views[MaterialTextureSlotCount] = {};
            for (uint32 Slot = 0; Slot < MaterialTextureSlotCount; ++Slot)
            {
                Views[Slot] = BaseMaterial.GetFallbackTexture(static_cast<EMaterialTextureSlot>(Slot)).GetView();
            }
            Context->PSSetShaderResources(0, MaterialTextureSlotCount, Views);
        };

        // Distancia de la cámara a lo que mira (para el grosor del contorno en pantalla).
        const float FocusDistance = bExternalView ? FMath::Max(FVector3::Distance(Camera.Position, ExternalFocus), 1.0f) : Orbit.Distance;
        if (Style.bHighContrast)
        {
            // Unidades del mundo por píxel a la distancia del objetivo (alto visible / alto en
            // píxeles): el contorno mide lo mismo en pantalla se acerque o se aleje la cámara.
            const float VisibleHeight = Camera.Projection == ECameraProjection::Orthographic
                                            ? Camera.OrthoHeight
                                            : 2.0f * FocusDistance * FMath::Tan(FMath::DegreesToRadians(Camera.FieldOfViewY) * 0.5f);
            Object.OutlineWidth = FMath::Max(Style.LinePixels, 1.0f) * VisibleHeight / static_cast<float>(Target.GetHeight());
            OutlineState.Bind(Context);
            for (const FDrawItem& Item : Items)
            {
                const FMatrix44& InstanceWorld = *Item.World;
                const FStaticMesh& Drawn = *Item.Mesh;
                BindDrawItem(Context, Item, *Program, SkinnedProgram);
                Object.WorldViewProj = InstanceWorld * ViewProjection;
                Object.World = InstanceWorld;
                ObjectConstants.Update(Context, &Object, sizeof(Object));
                Context->DrawIndexed(static_cast<UINT>(Drawn.GetData().Indices.size()), 0, 0);
            }
        }
        else if (Style.bSkyAndFog && bGroundVisible && GroundVertices.IsValid())
        {
            // El suelo no gira con la plataforma: matriz de mundo identidad.
            FMeshObjectConstants GroundObject = Object;
            // Escala horizontal alrededor del centro de la malla (el suelo se construyó centrado en él).
            const FVector3 GroundCenter = Mesh.GetData().GetBoundsCenter();
            const FMatrix44 GroundWorld = FMatrix44::MakeTranslation(FVector3(-GroundCenter.X, -GroundCenter.Y, 0.0f)) *
                                          FMatrix44::MakeScale(FVector3(GroundScale, GroundScale, 1.0f)) *
                                          FMatrix44::MakeTranslation(FVector3(GroundCenter.X, GroundCenter.Y, 0.0f));
            GroundObject.WorldViewProj = GroundWorld * ViewProjection;
            GroundObject.World = GroundWorld;
            ObjectConstants.Update(Context, &GroundObject, sizeof(GroundObject));
            FMaterialConstants GroundMaterial = {};
            CopyColor(GroundMaterial.BaseColor, GroundColor);
            GroundMaterial.Metallic = 0.0f;
            GroundMaterial.Roughness = 0.95f;
            GroundMaterial.NormalScale = 1.0f;
            MaterialConstants.Update(Context, &GroundMaterial, sizeof(GroundMaterial));
            BindFallbackTextures();
            GroundState.Bind(Context);
            ID3D11Buffer* Vertices[] = {GroundVertices.Get()};
            const UINT Stride = sizeof(FMeshVertex);
            const UINT Offset = 0;
            Context->IASetVertexBuffers(0, 1, Vertices, &Stride, &Offset);
            Context->IASetIndexBuffer(GroundIndices.Get(), DXGI_FORMAT_R32_UINT, 0);
            Context->DrawIndexed(6, 0, 0);
        }
        Object.OutlineWidth = 0.0f;
        SolidState.Bind(Context);

        for (const FDrawItem& Item : Items)
        {
            const FMatrix44& InstanceWorld = *Item.World;
            const FStaticMesh& Drawn = *Item.Mesh;
            BindDrawItem(Context, Item, *Program, SkinnedProgram);
            Object.WorldViewProj = InstanceWorld * ViewProjection;
            Object.World = InstanceWorld;
            ObjectConstants.Update(Context, &Object, sizeof(Object));
            for (const FMeshSection& Section : Drawn.GetData().Sections)
            {
                const FMaterialParameters Params = Drawn.GetSectionMaterial(Section, BaseMaterial).Resolve();
                FMaterialConstants Material = {};
                CopyColor(Material.BaseColor, Params.BaseColor);
                CopyColor(Material.Emissive, {Params.Emissive.R * Params.EmissiveStrength, Params.Emissive.G * Params.EmissiveStrength,
                                              Params.Emissive.B * Params.EmissiveStrength, 1.0f});
                Material.Metallic = Params.Metallic;
                Material.Roughness = Params.Roughness;
                Material.NormalScale = Params.NormalScale;
                MaterialConstants.Update(Context, &Material, sizeof(Material));

                ID3D11ShaderResourceView* Views[MaterialTextureSlotCount] = {};
                for (uint32 Slot = 0; Slot < MaterialTextureSlotCount; ++Slot)
                {
                    const FTexture2D* Texture = Params.Textures[Slot];
                    // Sin textura (o sin subir): la neutra del material, que no altera el factor.
                    if (Texture == nullptr || !Texture->IsValid())
                    {
                        Texture = &BaseMaterial.GetFallbackTexture(static_cast<EMaterialTextureSlot>(Slot));
                    }
                    Views[Slot] = Texture->GetView();
                }
                Context->PSSetShaderResources(0, MaterialTextureSlotCount, Views);
                Context->DrawIndexed(Section.IndexCount, Section.FirstIndex, 0);
            }
        }
        // El mapa de sombras sale de los shaders: el siguiente fotograma lo usará como destino.
        FShadowMap::UnbindFromShaders(Context);
    }
}
