// StaticMesh.h — malla estática lista para dibujar: datos de CPU + recursos de GPU + materiales.
//
// Ciclo de vida, pensado para la pérdida de dispositivo:
//   1. Load(): importa el archivo (FMeshData), decodifica sus texturas, genera mipmaps y crea una
//      FMaterialInstance por material del archivo. Todo en la CPU; se hace una sola vez.
//   2. CreateGpu(): sube vértices, índices y texturas. Se repite cada vez que el dispositivo se
//      recrea, sin volver a leer el disco (los datos de CPU se conservan).
//   3. ReleaseGpu(): suelta solo lo de la GPU.
// Los objetos FTexture2D y FMaterialInstance viven lo que la malla (punteros estables): al
// recrear la GPU cambian sus objetos COM por dentro, pero nadie se queda con un puntero colgante.
#pragma once

#include <filesystem>
#include <memory>

#include "Material.h"
#include "MeshData.h"
#include "TextureData.h"

namespace Faro::Renderer
{
    class FStaticMesh
    {
    public:
        FStaticMesh() = default;
        ~FStaticMesh() { ReleaseGpu(); }
        FStaticMesh(const FStaticMesh&) = delete;
        FStaticMesh& operator=(const FStaticMesh&) = delete;

        // Importa la malla y sus texturas. Una textura que falte no impide cargar la malla: se
        // usa la neutra del material y el motivo queda en GetWarnings() y en el registro.
        bool Load(const std::filesystem::path& Path, FString& OutError, const FMeshImportOptions& Options = {});
        // Lo mismo con una malla ya en memoria (contenido generado, pruebas).
        bool LoadFromData(FMeshData&& InData, FString& OutError);

        bool CreateGpu(ID3D11Device* Device, const FMaterial& BaseMaterial);
        void ReleaseGpu() noexcept;

        [[nodiscard]] bool IsLoaded() const noexcept { return Data.IsValid(); }
        [[nodiscard]] bool IsGpuReady() const noexcept { return VertexBuffer.IsValid() && IndexBuffer.IsValid(); }

        [[nodiscard]] const FMeshData& GetData() const noexcept { return Data; }
        [[nodiscard]] const FGpuBuffer& GetVertexBuffer() const noexcept { return VertexBuffer; }
        // Huesos y pesos (13A). Vacío en una malla sin piel.
        [[nodiscard]] const FGpuBuffer& GetSkinBuffer() const noexcept { return SkinBuffer; }
        [[nodiscard]] const FGpuBuffer& GetIndexBuffer() const noexcept { return IndexBuffer; }
        [[nodiscard]] uint32 GetTextureCount() const noexcept { return static_cast<uint32>(Textures.size()); }
        [[nodiscard]] const FTexture2D* GetTexture(uint32 Index) const noexcept
        {
            return Index < Textures.size() ? &Textures[Index]->Gpu : nullptr;
        }
        [[nodiscard]] uint32 GetMaterialCount() const noexcept { return static_cast<uint32>(Materials.size()); }
        [[nodiscard]] FMaterialInstance* GetMaterial(uint32 Index) const noexcept
        {
            return Index < Materials.size() ? Materials[Index].get() : nullptr;
        }
        // Material con el que se dibuja una sección (el base si la sección no tiene).
        [[nodiscard]] const IMaterialInterface& GetSectionMaterial(const FMeshSection& Section, const FMaterial& BaseMaterial) const noexcept;
        [[nodiscard]] const TArray<FString>& GetWarnings() const noexcept { return Warnings; }

    private:
        struct FTextureEntry
        {
            FTextureData Cpu;
            FTexture2D Gpu;
        };
        // Carga (o reutiliza, si dos materiales comparten imagen) una textura. Nulo si falla.
        const FTexture2D* LoadTexture(const FMeshTextureRef& Ref, const char* Usage);

        FMeshData Data;
        TArray<std::unique_ptr<FTextureEntry>> Textures;
        TArray<std::filesystem::path> TexturePaths; // misma posición que Textures (vacía si incrustada)
        TArray<const FTextureData*> TextureSources; // ídem; solo para comparar: Data mantiene vivo el dato
        TArray<std::unique_ptr<FMaterialInstance>> Materials;
        TArray<FString> Warnings;
        FGpuBuffer VertexBuffer;
        FGpuBuffer IndexBuffer;
        FGpuBuffer SkinBuffer;
    };
}
