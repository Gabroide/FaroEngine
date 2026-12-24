// AssetMesh.cpp — ver AssetMesh.h.
#include "Assets/AssetMesh.h"

#include <memory>
#include <unordered_map>

#include "Assets/AssetPayloads.h"
#include "String/Text.h"

namespace Faro
{
    bool BuildRenderMesh(const FGuid& Id, const FAssetLoader& Loader, Renderer::FMeshData& Out, std::vector<FString>& OutWarnings,
                         FString& OutError)
    {
        FAsset Asset;
        if (!Loader(Id, Asset, OutError))
        {
            return false;
        }
        if (Asset.Header.Type != EAssetType::StaticMesh)
        {
            OutError = FARO_TEXT("Assets", "NoEsMalla", "el asset no es una malla.").ToString();
            return false;
        }
        FStaticMeshAssetData Mesh;
        if (!ReadMeshPayload(Asset.Payload, Mesh, OutError))
        {
            return false;
        }
        // Varios materiales suelen compartir textura: se lee una vez y se sube una vez a la GPU.
        std::unordered_map<FGuid, std::shared_ptr<const Renderer::FTextureData>> Textures;
        const auto LoadTexture = [&](const FGuid& TextureId, const FString& MaterialName) -> Renderer::FMeshTextureRef
        {
            Renderer::FMeshTextureRef Ref;
            if (!TextureId.IsValid())
            {
                return Ref;
            }
            auto [It, bNew] = Textures.try_emplace(TextureId);
            if (bNew)
            {
                FAsset TextureAsset;
                FString Error;
                Renderer::FTextureData Data;
                if (Loader(TextureId, TextureAsset, Error) && ReadTexturePayload(TextureAsset.Payload, Data, Error))
                {
                    It->second = std::make_shared<const Renderer::FTextureData>(std::move(Data));
                }
                else
                {
                    OutWarnings.push_back(
                        FormatText(FARO_TEXT("Assets", "MallaSinTextura", "Falta una textura del material {}: {}"), MaterialName, Error));
                }
            }
            Ref.Decoded = It->second;
            return Ref;
        };
        for (size_t Slot = 0; Slot < Mesh.Mesh.Materials.size() && Slot < Mesh.Materials.size(); ++Slot)
        {
            if (!Mesh.Materials[Slot].IsValid())
            {
                continue;
            }
            const FString SlotName = Mesh.Mesh.Materials[Slot].Name;
            FAsset MaterialAsset;
            FMaterialAssetData Material;
            FString Error;
            if (!Loader(Mesh.Materials[Slot], MaterialAsset, Error) || !ReadMaterialPayload(MaterialAsset.Payload, Material, Error))
            {
                OutWarnings.push_back(FormatText(FARO_TEXT("Assets", "MallaSinMaterial", "Falta el material {}: {}"), SlotName, Error));
                continue;
            }
            Renderer::FMeshMaterialDesc Desc = Material.Desc;
            Desc.Name = SlotName;
            Desc.BaseColorTexture = LoadTexture(Material.BaseColorTexture, SlotName);
            Desc.MetallicRoughnessTexture = LoadTexture(Material.MetallicRoughnessTexture, SlotName);
            Desc.NormalTexture = LoadTexture(Material.NormalTexture, SlotName);
            Desc.EmissiveTexture = LoadTexture(Material.EmissiveTexture, SlotName);
            Mesh.Mesh.Materials[Slot] = std::move(Desc);
        }
        Out = std::move(Mesh.Mesh);
        return true;
    }
}
