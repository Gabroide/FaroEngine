// SkeletalMeshLibrary.h — mallas con esqueleto ya leídas, por su ruta (13A).
//
// Diez enemigos iguales comparten una sola malla y unos solos clips: cada componente guarda únicamente en
// qué punto de su animación está. De momento se leen del glTF; no hay asset .fasset de este tipo.
#pragma once

#include <memory>
#include <string>
#include <unordered_map>

#include "SkeletalMesh.h"

namespace Faro
{
    class FSkeletalMeshLibrary
    {
    public:
        static FSkeletalMeshLibrary& Get();

        // Path: relativa a la carpeta de contenido del motor («Meshes/Personaje.gltf», con o sin /Engine/
        // delante) o absoluta. Nulo, y el motivo, si no se puede leer.
        [[nodiscard]] std::shared_ptr<const Renderer::FSkeletalMeshData> Load(const FString& Path, FString& OutError);
        // Hecha por código, con la clave que se quiera.
        void AddGenerated(const FString& Path, Renderer::FSkeletalMeshData Data);

    private:
        std::unordered_map<std::string, std::shared_ptr<const Renderer::FSkeletalMeshData>> Entries;
    };
}
