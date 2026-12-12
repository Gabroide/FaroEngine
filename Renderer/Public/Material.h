// Material.h — materiales PBR metálico/rugosidad e instancias de material parametrizables.
//
// Modelo (el mismo que glTF y que Unreal):
//   - FMaterial: el material "base". Decide el shader (MeshPBR.hlsl), qué parámetros existen y
//     sus valores por defecto, y las texturas neutras que se usan cuando no hay ninguna
//     (blanca para el color, normal plana para el relieve, negra para la emisión).
//   - FMaterialInstance: cambia solo algunos parámetros de su padre (otro material o instancia)
//     sin compilar shaders. Un importador crea una instancia por material del archivo; el editor,
//     más adelante, podrá crear variantes ("el mismo metal, pero rojo") sin duplicar nada.
//
// Parámetros con nombre (así los podrá listar y editar un panel de detalles accesible):
//   escalares  Metallic, Roughness, NormalScale, EmissiveStrength
//   vectores   BaseColor, Emissive
//   texturas   por ranura (EMaterialTextureSlot)
//
// Las texturas no pertenecen al material: las posee quien las cargó (FMeshAsset) y aquí solo
// se guarda el puntero. Así un material no tiene que saber recrearlas al perder el dispositivo.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "GpuResources.h"
#include "ShaderLibrary.h"

namespace Faro::Renderer
{
    enum class EMaterialTextureSlot : uint8
    {
        BaseColor,         // RGB = color, A = opacidad
        MetallicRoughness, // G = rugosidad, B = metálico (convención glTF)
        Normal,            // mapa de normales en espacio tangente
        Emissive,          // RGB = luz propia
        Count,
    };
    inline constexpr uint32 MaterialTextureSlotCount = static_cast<uint32>(EMaterialTextureSlot::Count);
    [[nodiscard]] const char* GetTextureSlotName(EMaterialTextureSlot Slot) noexcept;

    // Valores finales tras recorrer la cadena instancia → padre → material base.
    struct FMaterialParameters
    {
        FLinearColor BaseColor{1.0f, 1.0f, 1.0f, 1.0f};
        FLinearColor Emissive{0.0f, 0.0f, 0.0f, 1.0f};
        float Metallic = 0.0f;
        float Roughness = 0.5f;
        float NormalScale = 1.0f;
        float EmissiveStrength = 1.0f;
        const FTexture2D* Textures[MaterialTextureSlotCount] = {};
    };

    class FMaterial;

    class IMaterialInterface
    {
    public:
        virtual ~IMaterialInterface() = default;
        [[nodiscard]] virtual const FString& GetName() const noexcept = 0;
        [[nodiscard]] virtual const FMaterial* GetBaseMaterial() const noexcept = 0;
        // Devuelven false si el nombre no es un parámetro del material.
        virtual bool GetScalar(std::string_view Name, float& Out) const = 0;
        virtual bool GetVector(std::string_view Name, FLinearColor& Out) const = 0;
        // Nulo = sin textura en toda la cadena (se usará la neutra del material base).
        [[nodiscard]] virtual const FTexture2D* GetTexture(EMaterialTextureSlot Slot) const = 0;

        [[nodiscard]] FMaterialParameters Resolve() const;
    };

    class FMaterial final : public IMaterialInterface
    {
    public:
        explicit FMaterial(FString InName = FString("M_PorDefecto")) : Name(std::move(InName)) {}
        ~FMaterial() override { Release(); }
        FMaterial(const FMaterial&) = delete;
        FMaterial& operator=(const FMaterial&) = delete;

        // Carga el shader y crea las texturas neutras. Se repite tras perder el dispositivo.
        bool Initialize(ID3D11Device* Device, FShaderLibrary& Shaders);
        void Release() noexcept;
        [[nodiscard]] bool IsValid() const noexcept { return Program != nullptr && FallbackTextures[0].IsValid(); }

        [[nodiscard]] const FString& GetName() const noexcept override { return Name; }
        [[nodiscard]] const FMaterial* GetBaseMaterial() const noexcept override { return this; }
        bool GetScalar(std::string_view ParameterName, float& Out) const override;
        bool GetVector(std::string_view ParameterName, FLinearColor& Out) const override;
        [[nodiscard]] const FTexture2D* GetTexture(EMaterialTextureSlot Slot) const override;

        // Valores por defecto del material base (los que heredan las instancias).
        FMaterialParameters Defaults;

        [[nodiscard]] FShaderProgram* GetProgram() const noexcept { return Program; }
        [[nodiscard]] const FTexture2D& GetFallbackTexture(EMaterialTextureSlot Slot) const noexcept
        {
            return FallbackTextures[static_cast<uint32>(Slot)];
        }

        [[nodiscard]] static bool IsScalarParameter(std::string_view ParameterName) noexcept;
        [[nodiscard]] static bool IsVectorParameter(std::string_view ParameterName) noexcept;
        [[nodiscard]] static const std::vector<std::string_view>& GetScalarParameterNames();
        [[nodiscard]] static const std::vector<std::string_view>& GetVectorParameterNames();
        // Formato de vértice que espera MeshPBR.hlsl (el de FMeshVertex).
        [[nodiscard]] static TArray<D3D11_INPUT_ELEMENT_DESC> GetVertexLayout();

    private:
        FString Name;
        FShaderProgram* Program = nullptr;
        FTexture2D FallbackTextures[MaterialTextureSlotCount];
    };

    class FMaterialInstance final : public IMaterialInterface
    {
    public:
        FMaterialInstance(const IMaterialInterface* InParent, FString InName) : Parent(InParent), Name(std::move(InName)) {}

        [[nodiscard]] const FString& GetName() const noexcept override { return Name; }
        [[nodiscard]] const FMaterial* GetBaseMaterial() const noexcept override
        {
            return Parent != nullptr ? Parent->GetBaseMaterial() : nullptr;
        }
        bool GetScalar(std::string_view ParameterName, float& Out) const override;
        bool GetVector(std::string_view ParameterName, FLinearColor& Out) const override;
        [[nodiscard]] const FTexture2D* GetTexture(EMaterialTextureSlot Slot) const override;

        // Devuelven false (y no cambian nada) si el nombre no es un parámetro del material.
        bool SetScalar(std::string_view ParameterName, float Value);
        bool SetVector(std::string_view ParameterName, const FLinearColor& Value);
        void SetTexture(EMaterialTextureSlot Slot, const FTexture2D* Texture) noexcept;
        // Vuelve a heredar del padre.
        void ClearOverrides() noexcept;
        [[nodiscard]] bool HasOverride(std::string_view ParameterName) const noexcept;

        [[nodiscard]] const IMaterialInterface* GetParent() const noexcept { return Parent; }
        void SetParent(const IMaterialInterface* InParent) noexcept { Parent = InParent; }

    private:
        const IMaterialInterface* Parent = nullptr;
        FString Name;
        std::vector<std::pair<std::string, float>> Scalars;
        std::vector<std::pair<std::string, FLinearColor>> Vectors;
        const FTexture2D* Textures[MaterialTextureSlotCount] = {};
        bool bTextureOverridden[MaterialTextureSlotCount] = {};
    };
}
