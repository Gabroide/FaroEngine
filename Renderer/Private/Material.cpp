// Material.cpp — material base PBR e instancias (ver Material.h).
#include "Material.h"

#include <algorithm>

#include "MeshData.h"
#include "RendererModule.h"

namespace Faro::Renderer
{
    const char* GetTextureSlotName(EMaterialTextureSlot Slot) noexcept
    {
        switch (Slot)
        {
        case EMaterialTextureSlot::BaseColor:
            return "BaseColor";
        case EMaterialTextureSlot::MetallicRoughness:
            return "MetallicRoughness";
        case EMaterialTextureSlot::Normal:
            return "Normal";
        case EMaterialTextureSlot::Emissive:
            return "Emissive";
        default:
            return "?";
        }
    }

    FMaterialParameters IMaterialInterface::Resolve() const
    {
        FMaterialParameters Out;
        GetVector("BaseColor", Out.BaseColor);
        GetVector("Emissive", Out.Emissive);
        GetScalar("Metallic", Out.Metallic);
        GetScalar("Roughness", Out.Roughness);
        GetScalar("NormalScale", Out.NormalScale);
        GetScalar("EmissiveStrength", Out.EmissiveStrength);
        for (uint32 Slot = 0; Slot < MaterialTextureSlotCount; ++Slot)
        {
            Out.Textures[Slot] = GetTexture(static_cast<EMaterialTextureSlot>(Slot));
        }
        return Out;
    }

    // ------------------------------------------------------------------ FMaterial
    const std::vector<std::string_view>& FMaterial::GetScalarParameterNames()
    {
        static const std::vector<std::string_view> Names = {"Metallic", "Roughness", "NormalScale", "EmissiveStrength"};
        return Names;
    }

    const std::vector<std::string_view>& FMaterial::GetVectorParameterNames()
    {
        static const std::vector<std::string_view> Names = {"BaseColor", "Emissive"};
        return Names;
    }

    bool FMaterial::IsScalarParameter(std::string_view ParameterName) noexcept
    {
        const auto& Names = GetScalarParameterNames();
        return std::find(Names.begin(), Names.end(), ParameterName) != Names.end();
    }

    bool FMaterial::IsVectorParameter(std::string_view ParameterName) noexcept
    {
        const auto& Names = GetVectorParameterNames();
        return std::find(Names.begin(), Names.end(), ParameterName) != Names.end();
    }

    TArray<D3D11_INPUT_ELEMENT_DESC> FMaterial::GetVertexLayout()
    {
        return {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FMeshVertex, Position), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FMeshVertex, Normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(FMeshVertex, Tangent), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(FMeshVertex, UV), D3D11_INPUT_PER_VERTEX_DATA, 0},
        };
    }

    bool FMaterial::Initialize(ID3D11Device* Device, FShaderLibrary& Shaders)
    {
        Release();
        FShaderProgramDesc Desc;
        Desc.Name = FString("MeshPBR");
        Desc.Layout = GetVertexLayout();
        Program = Shaders.Load(Desc);
        // Texturas neutras de 1×1 (0xAABBGGRR): multiplicar por ellas no cambia nada.
        const uint32 White = 0xFFFFFFFFu;          // color y metálico/rugosidad (el factor manda)
        const uint32 FlatNormal = 0xFFFF8080u;     // (0,5; 0,5; 1) = normal sin relieve
        const uint32 Black = 0xFF000000u;          // sin emisión
        const uint32 Pixels[MaterialTextureSlotCount] = {White, White, FlatNormal, Black};
        bool bOk = Program != nullptr;
        for (uint32 Slot = 0; Slot < MaterialTextureSlotCount && bOk; ++Slot)
        {
            bOk = FallbackTextures[Slot].Create(Device, 1, 1, &Pixels[Slot]);
        }
        if (!bOk)
        {
            FARO_LOG(LogRenderer, Error, "El material «{}» no se pudo crear (¿falta MeshPBR.hlsl compilado?).", Name);
            Release();
        }
        return bOk;
    }

    void FMaterial::Release() noexcept
    {
        Program = nullptr; // es de la biblioteca de shaders
        for (FTexture2D& Texture : FallbackTextures)
        {
            Texture.Release();
        }
    }

    bool FMaterial::GetScalar(std::string_view ParameterName, float& Out) const
    {
        if (ParameterName == "Metallic")
        {
            Out = Defaults.Metallic;
        }
        else if (ParameterName == "Roughness")
        {
            Out = Defaults.Roughness;
        }
        else if (ParameterName == "NormalScale")
        {
            Out = Defaults.NormalScale;
        }
        else if (ParameterName == "EmissiveStrength")
        {
            Out = Defaults.EmissiveStrength;
        }
        else
        {
            return false;
        }
        return true;
    }

    bool FMaterial::GetVector(std::string_view ParameterName, FLinearColor& Out) const
    {
        if (ParameterName == "BaseColor")
        {
            Out = Defaults.BaseColor;
        }
        else if (ParameterName == "Emissive")
        {
            Out = Defaults.Emissive;
        }
        else
        {
            return false;
        }
        return true;
    }

    const FTexture2D* FMaterial::GetTexture(EMaterialTextureSlot Slot) const
    {
        return Slot < EMaterialTextureSlot::Count ? Defaults.Textures[static_cast<uint32>(Slot)] : nullptr;
    }

    // ------------------------------------------------------------------ FMaterialInstance
    bool FMaterialInstance::GetScalar(std::string_view ParameterName, float& Out) const
    {
        for (const auto& [Key, Value] : Scalars)
        {
            if (Key == ParameterName)
            {
                Out = Value;
                return true;
            }
        }
        return Parent != nullptr && Parent->GetScalar(ParameterName, Out);
    }

    bool FMaterialInstance::GetVector(std::string_view ParameterName, FLinearColor& Out) const
    {
        for (const auto& [Key, Value] : Vectors)
        {
            if (Key == ParameterName)
            {
                Out = Value;
                return true;
            }
        }
        return Parent != nullptr && Parent->GetVector(ParameterName, Out);
    }

    const FTexture2D* FMaterialInstance::GetTexture(EMaterialTextureSlot Slot) const
    {
        if (Slot >= EMaterialTextureSlot::Count)
        {
            return nullptr;
        }
        const uint32 Index = static_cast<uint32>(Slot);
        if (bTextureOverridden[Index])
        {
            return Textures[Index];
        }
        return Parent != nullptr ? Parent->GetTexture(Slot) : nullptr;
    }

    bool FMaterialInstance::SetScalar(std::string_view ParameterName, float Value)
    {
        if (!FMaterial::IsScalarParameter(ParameterName))
        {
            FARO_LOG(LogRenderer, Warning, "«{}» no es un parámetro escalar de material.", FString(ParameterName));
            return false;
        }
        for (auto& [Key, Stored] : Scalars)
        {
            if (Key == ParameterName)
            {
                Stored = Value;
                return true;
            }
        }
        Scalars.emplace_back(std::string(ParameterName), Value);
        return true;
    }

    bool FMaterialInstance::SetVector(std::string_view ParameterName, const FLinearColor& Value)
    {
        if (!FMaterial::IsVectorParameter(ParameterName))
        {
            FARO_LOG(LogRenderer, Warning, "«{}» no es un parámetro vectorial de material.", FString(ParameterName));
            return false;
        }
        for (auto& [Key, Stored] : Vectors)
        {
            if (Key == ParameterName)
            {
                Stored = Value;
                return true;
            }
        }
        Vectors.emplace_back(std::string(ParameterName), Value);
        return true;
    }

    void FMaterialInstance::SetTexture(EMaterialTextureSlot Slot, const FTexture2D* Texture) noexcept
    {
        if (Slot < EMaterialTextureSlot::Count)
        {
            Textures[static_cast<uint32>(Slot)] = Texture;
            bTextureOverridden[static_cast<uint32>(Slot)] = true;
        }
    }

    void FMaterialInstance::ClearOverrides() noexcept
    {
        Scalars.clear();
        Vectors.clear();
        for (uint32 Slot = 0; Slot < MaterialTextureSlotCount; ++Slot)
        {
            Textures[Slot] = nullptr;
            bTextureOverridden[Slot] = false;
        }
    }

    bool FMaterialInstance::HasOverride(std::string_view ParameterName) const noexcept
    {
        const auto Matches = [&](const auto& Entry) { return Entry.first == ParameterName; };
        return std::any_of(Scalars.begin(), Scalars.end(), Matches) || std::any_of(Vectors.begin(), Vectors.end(), Matches);
    }
}
