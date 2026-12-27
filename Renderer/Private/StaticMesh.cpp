// StaticMesh.cpp — carga de mallas con sus texturas y materiales, y subida a la GPU.
#include "StaticMesh.h"

#include "RendererModule.h"

namespace Faro::Renderer
{
    bool FStaticMesh::Load(const std::filesystem::path& Path, FString& OutError, const FMeshImportOptions& Options)
    {
        FMeshData Imported;
        if (!ImportMesh(Path, Imported, OutError, Options))
        {
            FARO_LOG(LogRenderer, Error, "{}", OutError);
            return false;
        }
        return LoadFromData(std::move(Imported), OutError);
    }

    bool FStaticMesh::LoadFromData(FMeshData&& InData, FString& OutError)
    {
        ReleaseGpu();
        Textures.clear();
        TexturePaths.clear();
        TextureSources.clear();
        Materials.clear();
        Warnings.clear();
        if (!InData.Validate(OutError))
        {
            Data = {};
            return false;
        }
        Data = std::move(InData);
        for (const FMeshMaterialDesc& Desc : Data.Materials)
        {
            // El padre (material base) se fija en CreateGpu: depende del dispositivo actual.
            auto Instance = std::make_unique<FMaterialInstance>(nullptr, Desc.Name);
            Instance->SetVector("BaseColor", Desc.BaseColor);
            Instance->SetVector("Emissive", Desc.Emissive);
            Instance->SetScalar("Metallic", Desc.Metallic);
            Instance->SetScalar("Roughness", Desc.Roughness);
            Instance->SetScalar("NormalScale", Desc.NormalScale);
            const struct
            {
                const FMeshTextureRef& Ref;
                EMaterialTextureSlot Slot;
                const char* Usage;
            } Slots[] = {
                {Desc.BaseColorTexture, EMaterialTextureSlot::BaseColor, "color base"},
                {Desc.MetallicRoughnessTexture, EMaterialTextureSlot::MetallicRoughness, "metálico/rugosidad"},
                {Desc.NormalTexture, EMaterialTextureSlot::Normal, "normales"},
                {Desc.EmissiveTexture, EMaterialTextureSlot::Emissive, "emisión"},
            };
            for (const auto& Entry : Slots)
            {
                if (Entry.Ref.IsSet())
                {
                    if (const FTexture2D* Texture = LoadTexture(Entry.Ref, Entry.Usage))
                    {
                        Instance->SetTexture(Entry.Slot, Texture);
                    }
                }
            }
            Materials.push_back(std::move(Instance));
        }
        return true;
    }

    const FTexture2D* FStaticMesh::LoadTexture(const FMeshTextureRef& Ref, const char* Usage)
    {
        if (Ref.Decoded != nullptr)
        {
            for (size_t Index = 0; Index < TextureSources.size(); ++Index)
            {
                if (TextureSources[Index] == Ref.Decoded.get())
                {
                    return &Textures[Index]->Gpu;
                }
            }
            auto Shared = std::make_unique<FTextureEntry>();
            Shared->Cpu = *Ref.Decoded;
            Textures.push_back(std::move(Shared));
            TexturePaths.emplace_back();
            TextureSources.push_back(Ref.Decoded.get());
            return &Textures.back()->Gpu;
        }
        if (!Ref.Path.empty())
        {
            for (size_t Index = 0; Index < TexturePaths.size(); ++Index)
            {
                if (TexturePaths[Index] == Ref.Path)
                {
                    return &Textures[Index]->Gpu;
                }
            }
        }
        auto Entry = std::make_unique<FTextureEntry>();
        FString Error;
        const bool bOk = Ref.EmbeddedBytes.empty() ? LoadTextureFromFile(Ref.Path, Entry->Cpu, Error)
                                                   : LoadTextureFromMemory(Ref.EmbeddedBytes.data(), Ref.EmbeddedBytes.size(), Entry->Cpu, Error);
        if (!bOk)
        {
            FString Warning = FString::Printf("Textura de {} no cargada: {}", Usage, Error);
            FARO_LOG(LogRenderer, Warning, "{}", Warning);
            Warnings.push_back(std::move(Warning));
            return nullptr;
        }
        // Los DDS ya traen sus niveles (o están comprimidos); el resto se completa aquí.
        GenerateMipmaps(Entry->Cpu);
        Textures.push_back(std::move(Entry));
        TexturePaths.push_back(Ref.Path);
        TextureSources.push_back(nullptr);
        return &Textures.back()->Gpu;
    }

    bool FStaticMesh::CreateGpu(ID3D11Device* Device, const FMaterial& BaseMaterial)
    {
        ReleaseGpu();
        if (Device == nullptr || !IsLoaded())
        {
            return false;
        }
        bool bOk = VertexBuffer.Create(Device, EBufferUsage::Vertex, static_cast<uint32>(Data.Vertices.size() * sizeof(FMeshVertex)),
                                       Data.Vertices.data(), sizeof(FMeshVertex)) &&
                   IndexBuffer.Create(Device, EBufferUsage::Index, static_cast<uint32>(Data.Indices.size() * sizeof(uint32)),
                                      Data.Indices.data(), sizeof(uint32)) &&
                   (Data.Skin.empty() || SkinBuffer.Create(Device, EBufferUsage::Vertex, static_cast<uint32>(Data.Skin.size() * sizeof(FSkinVertex)),
                                                           Data.Skin.data(), sizeof(FSkinVertex)));
        for (const auto& Entry : Textures)
        {
            // Una textura que la GPU rechaza (p. ej. BC de tamaño no múltiplo de 4) se queda sin
            // vista: el renderizador usará la neutra. No invalida la malla entera.
            if (!Entry->Gpu.Create(Device, Entry->Cpu))
            {
                FARO_LOG(LogRenderer, Warning, "Una textura de «{}» no se pudo subir a la GPU; se usa la neutra.", Data.Name);
            }
        }
        for (const auto& Instance : Materials)
        {
            Instance->SetParent(&BaseMaterial);
        }
        if (!bOk)
        {
            FARO_LOG(LogRenderer, Error, "La malla «{}» no se pudo subir a la GPU.", Data.Name);
            ReleaseGpu();
        }
        return bOk;
    }

    void FStaticMesh::ReleaseGpu() noexcept
    {
        VertexBuffer.Release();
        IndexBuffer.Release();
        SkinBuffer.Release();
        for (const auto& Entry : Textures)
        {
            Entry->Gpu.Release();
        }
    }

    const IMaterialInterface& FStaticMesh::GetSectionMaterial(const FMeshSection& Section, const FMaterial& BaseMaterial) const noexcept
    {
        if (Section.MaterialIndex >= 0 && static_cast<size_t>(Section.MaterialIndex) < Materials.size())
        {
            return *Materials[static_cast<size_t>(Section.MaterialIndex)];
        }
        return BaseMaterial;
    }
}
