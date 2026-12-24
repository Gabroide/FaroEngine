// StaticMeshComponent.h — UStaticMeshComponent: dibuja una malla estática (glTF u OBJ) en su sitio.
//
// El componente NO toca la GPU: guarda qué malla es (ruta virtual) y dónde está. El renderer lo
// lee a través de GatherWorldRenderScene (GameFramework/WorldRenderScene.h), que convierte cada
// componente visible en un FStaticMeshRenderItem con su matriz de mundo. Así la lógica de juego
// no depende de que haya un dispositivo gráfico (las pruebas y un servidor no lo tienen).
#pragma once

#include "Components/SceneComponent.h"
#include "Math/Matrix44.h"

namespace Faro
{
    // Lo que el renderer necesita para dibujar una malla.
    struct FStaticMeshRenderItem
    {
        FString MeshPath;
        FMatrix44 WorldMatrix;
        bool bCastShadow = true;
        // Para anunciar o seleccionar en el editor: "Faro_1, componente Malla".
        FName OwnerName;
        FName ComponentName;
    };

    class UStaticMeshComponent : public USceneComponent
    {
        FARO_CLASS(UStaticMeshComponent, USceneComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UStaticMeshComponent", "malla estática"),
                           FARO_TEXT("Tipos", "UStaticMeshComponent.Description",
                                     "Dibuja un modelo 3D que no se deforma, como una roca, un edificio o un faro."))
    public:
        FARO_PROPERTY("Malla", FString, MeshPath,
                      .AssetExtensions("fasset;gltf;glb;obj").AssetTypes("StaticMesh")
                      .Tooltip(FARO_TEXT("Componente", "MeshPath.Tooltip", "Malla importada (.fasset) o archivo glTF u OBJ, por ejemplo /Engine/Meshes/Muestra.gltf.")));
        FARO_PROPERTY("Representación", bool, bCastShadow,
                      .Tooltip(FARO_TEXT("Componente", "bCastShadow.Tooltip", "Si es verdadero, la malla proyecta sombra."))) = true;

        void SetMeshPath(FString NewPath) { MeshPath = std::move(NewPath); }
        [[nodiscard]] bool HasMesh() const noexcept { return !MeshPath.IsEmpty(); }

        // Falso si no hay malla, no es visible o está inactiva.
        [[nodiscard]] bool ShouldRender() const;
        [[nodiscard]] FStaticMeshRenderItem MakeRenderItem() const;
    };
}
