// AssetMesh.h — de un asset de malla a los datos que dibuja el renderer.
//
// Una malla usa materiales y estos usan texturas, cada uno en su asset. Aquí se reúnen en un FMeshData.
// Que falte un material o una textura no impide dibujar la malla: se usa el valor por defecto y se avisa.
#pragma once

#include <functional>
#include <vector>

#include "Assets/Asset.h"
#include "MeshData.h"

namespace Faro
{
    // De dónde salen los assets: del registro en el editor, de lo cocinado en el Runtime.
    using FAssetLoader = std::function<bool(const FGuid& Id, FAsset& Out, FString& OutError)>;

    bool BuildRenderMesh(const FGuid& Id, const FAssetLoader& Loader, Renderer::FMeshData& Out, std::vector<FString>& OutWarnings,
                         FString& OutError);
}
