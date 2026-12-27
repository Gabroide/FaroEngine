// MeshData.h — formato interno de mallas en la CPU e importadores glTF 2.0 y OBJ.
//
// Todos los importadores producen lo mismo (FMeshData), así el resto del motor no sabe de qué
// archivo vino la malla:
//   - vértices con posición, normal, tangente (xyz + signo de la bitangente) y UV;
//   - índices de 32 bits (las mallas reales superan con facilidad los 65 535 vértices);
//   - secciones: rangos de índices que comparten material (un "draw call" cada una);
//   - descripciones de material (factores PBR y texturas por ruta o incrustadas).
//
// Conversión de ejes y unidades. glTF y OBJ son de mano derecha con +Y arriba y la parte de
// delante del modelo mirando a +Z; el motor es de mano izquierda con X delante, Y derecha y
// Z arriba, en centímetros. Por eso:  X_motor = Z,  Y_motor = -X,  Z_motor = Y  (y × UnitScale).
// Esa transformación es una reflexión (determinante -1) que pasa de mano derecha a izquierda; como
// los ejes de pantalla del motor también son de mano izquierda, la imagen NO sale en espejo y un
// triángulo antihorario de glTF se sigue viendo antihorario. La cara delantera del motor es la
// horaria (FrontCounterClockwise = FALSE, como el cubo de DemoScene), así que los importadores
// invierten el orden de cada triángulo. El signo de la bitangente (Tangent.w) también se invierte,
// porque el producto vectorial cambia de signo con la reflexión.
#pragma once

#include <filesystem>
#include <memory>
#include <vector>

#include "Containers/Array.h"
#include "Math/FaroMath.h"
#include "String/FaroString.h"
#include "TextureData.h"

namespace Faro::Renderer
{
    // Debe coincidir con el formato de entrada de MeshPBR.hlsl (48 bytes).
    struct FMeshVertex
    {
        float Position[3];
        float Normal[3];
        float Tangent[4]; // xyz = tangente, w = ±1 (bitangente = w · (Normal × Tangente))
        float UV[2];
    };
    static_assert(sizeof(FMeshVertex) == 48, "FMeshVertex debe medir 48 bytes (formato de MeshPBR.hlsl).");

    // Máximo de matrices de una malla con esqueleto: las que caben en el búfer de Skinning.hlsli, y las que
    // se pueden numerar con un byte por hueso.
    inline constexpr uint32 MaxSkinJoints = 256;

    // Los huesos que mueven un vértice (13A). Va en un búfer aparte: las mallas estáticas no lo pagan.
    struct FSkinVertex
    {
        uint8 Joint[4] = {};
        float Weight[4] = {}; // suman 1
    };
    static_assert(sizeof(FSkinVertex) == 20, "FSkinVertex debe medir 20 bytes (formato de Skinning.hlsli).");

    struct FMeshSection
    {
        uint32 FirstIndex = 0;
        uint32 IndexCount = 0;
        int32 MaterialIndex = -1; // -1 = material por defecto
    };

    // Referencia a una imagen: ruta en disco o bytes incrustados en el propio archivo de malla
    // (glTF admite ambos: "uri" a un archivo, "data:" en base64 o un bufferView de un .glb).
    struct FMeshTextureRef
    {
        std::filesystem::path Path;
        std::vector<uint8> EmbeddedBytes;
        // Ya decodificada (assets del motor). Compartida: dos materiales con el mismo puntero usan una sola
        // textura en la GPU. Si está, manda sobre las otras dos.
        std::shared_ptr<const FTextureData> Decoded;
        [[nodiscard]] bool IsSet() const noexcept { return Decoded != nullptr || !Path.empty() || !EmbeddedBytes.empty(); }
    };

    struct FMeshMaterialDesc
    {
        FString Name;
        FLinearColor BaseColor{1.0f, 1.0f, 1.0f, 1.0f};
        FLinearColor Emissive{0.0f, 0.0f, 0.0f, 1.0f};
        float Metallic = 1.0f;  // valores por defecto de glTF (metallicFactor y roughnessFactor)
        float Roughness = 1.0f;
        float NormalScale = 1.0f;
        FMeshTextureRef BaseColorTexture;
        FMeshTextureRef MetallicRoughnessTexture; // G = rugosidad, B = metálico (convención glTF)
        FMeshTextureRef NormalTexture;
        FMeshTextureRef EmissiveTexture;
    };

    struct FMeshData
    {
        FString Name;
        TArray<FMeshVertex> Vertices;
        TArray<FSkinVertex> Skin; // vacía (malla estática) o tantos como Vertices
        TArray<uint32> Indices;
        TArray<FMeshSection> Sections;
        TArray<FMeshMaterialDesc> Materials;
        FVector3 BoundsMin{0.0f};
        FVector3 BoundsMax{0.0f};

        [[nodiscard]] bool IsValid() const noexcept { return !Vertices.empty() && !Indices.empty() && !Sections.empty(); }
        [[nodiscard]] uint32 GetTriangleCount() const noexcept { return static_cast<uint32>(Indices.size() / 3); }
        [[nodiscard]] FVector3 GetBoundsCenter() const noexcept { return (BoundsMin + BoundsMax) * 0.5f; }
        // Radio de la esfera que envuelve la caja (para encuadrar la cámara).
        [[nodiscard]] float GetBoundsRadius() const noexcept { return (BoundsMax - BoundsMin).Length() * 0.5f; }

        void ComputeBounds();
        // Normales por cara promediadas en cada vértice (si el archivo no las trae).
        void ComputeNormals(uint32 FirstVertex = 0);
        // Tangentes a partir de las UV (método de Lengyel), para los mapas de normales.
        void ComputeTangents(uint32 FirstVertex = 0);
        // Comprueba índices fuera de rango y secciones incoherentes. Devuelve false y el motivo.
        bool Validate(FString& OutError) const;
    };

    struct FMeshImportOptions
    {
        // Metros (glTF, y por costumbre OBJ) → centímetros del motor.
        float UnitScale = 100.0f;
    };

    // Elige el importador por la extensión (.gltf, .glb, .obj).
    bool ImportMesh(const std::filesystem::path& Path, FMeshData& Out, FString& OutError, const FMeshImportOptions& Options = {});
    bool ImportGltf(const std::filesystem::path& Path, FMeshData& Out, FString& OutError, const FMeshImportOptions& Options = {});
    bool ImportObj(const std::filesystem::path& Path, FMeshData& Out, FString& OutError, const FMeshImportOptions& Options = {});
    // OBJ desde texto; BaseDir resuelve "mtllib" y las rutas de textura (pruebas, contenido generado).
    bool ImportObjFromText(std::string_view Text, const std::filesystem::path& BaseDir, FMeshData& Out, FString& OutError,
                           const FMeshImportOptions& Options = {});

    // Conversión de ejes de glTF/OBJ al motor (sin escala), expuesta para las pruebas.
    [[nodiscard]] constexpr FVector3 ConvertRightHandedYUp(float X, float Y, float Z) noexcept { return {Z, -X, Y}; }
}
