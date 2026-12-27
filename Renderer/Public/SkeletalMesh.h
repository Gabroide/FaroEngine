// SkeletalMesh.h — malla con esqueleto y clips, leída de un glTF (13A). Sin GPU.
//
// «Skinning»: cada vértice sigue hasta a cuatro huesos, cada uno con un peso. La GPU multiplica el
// vértice por la media de sus matrices, y así un codo se dobla sin romperse.
//
// La matriz de cada hueso es  InverseBind · Global:  la primera lleva el vértice de la malla al hueso tal
// como estaban al unirlos, y la segunda lo devuelve al modelo con el hueso ya movido. En la pose en que
// se unieron el producto es la identidad y la malla queda como se modeló.
//
// La geometría es una FMeshData normal con la lista Skin rellena: el resto del renderer la trata igual.
#pragma once

#include <filesystem>

#include "AnimationClip.h"
#include "MeshData.h"
#include "Skeleton.h"

namespace Faro::Renderer
{
    // Una entrada de la paleta de matrices. No es lo mismo que un hueso: dos pieles pueden usar el mismo
    // hueso con uniones distintas, y muchos huesos (los de paso) no mueven ningún vértice.
    struct FSkinJoint
    {
        int32 Bone = 0;
        FMatrix44 InverseBind;
    };

    struct FSkeletalMeshData
    {
        FMeshData Mesh; // los límites son los de la pose de reposo
        FSkeleton Skeleton;
        TArray<FSkinJoint> Joints; // FSkinVertex::Joint es un índice de esta lista
        TArray<FAnimationClip> Clips;

        [[nodiscard]] const FAnimationClip* FindClip(std::string_view Name) const noexcept;
        // La paleta que se sube a la GPU: una matriz por entrada de Joints.
        [[nodiscard]] TArray<FMatrix44> ComputeSkinMatrices(const FSkeletonPose& Pose) const;
        [[nodiscard]] bool Validate(FString& OutError) const;
    };

    // Lee mallas, pieles y animaciones. Falla si el archivo no tiene ninguna piel. Se usan cuatro pesos por
    // vértice (los de JOINTS_0); una malla sin piel colgada de un hueso, como un sombrero, lo sigue entera.
    bool ImportSkeletalGltf(const std::filesystem::path& Path, FSkeletalMeshData& Out, FString& OutError, const FMeshImportOptions& Options = {});
}
