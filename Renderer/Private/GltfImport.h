// GltfImport.h — lo que comparten los importadores glTF de mallas estáticas y esqueléticas.
#pragma once

#include <filesystem>
#include <memory>
#include <vector>

#include <cgltf/cgltf.h>

#include "MeshData.h"

namespace Faro::Renderer::Gltf
{
    struct FDataDeleter
    {
        void operator()(cgltf_data* Data) const noexcept { cgltf_free(Data); }
    };
    struct FFile
    {
        // cgltf guarda punteros a los bytes: tienen que vivir tanto como los datos. Va antes para que se
        // destruya después.
        std::string Bytes;
        cgltf_options Options = {};
        std::unique_ptr<cgltf_data, FDataDeleter> Data;
    };

    struct FContext
    {
        const cgltf_data* Data = nullptr;
        FMeshData* Out = nullptr;
        float Scale = 1.0f;
        FString Error;
        // Solo mallas esqueléticas: se rellena Out->Skin. SkinJoints traduce los índices de JOINTS_0 a la
        // paleta; si es nulo, todos los vértices siguen a RigidJoint.
        bool bSkinned = false;
        const std::vector<uint8>* SkinJoints = nullptr;
        uint8 RigidJoint = 0;
    };

    // Abre, lee los búferes y valida.
    bool Open(const std::filesystem::path& Path, FFile& Out, FString& OutError);
    void ReadMaterials(const FFile& File, const std::filesystem::path& BaseDir, TArray<FMeshMaterialDesc>& Out);
    // Añade una primitiva (triángulos) con la matriz de mundo del nodo (glTF: por columnas).
    bool AppendPrimitive(FContext& Context, const cgltf_primitive& Primitive, const float (&M)[16]);
}
