// MeshData.cpp — utilidades de FMeshData: caja envolvente, normales, tangentes y validación.
#include "MeshData.h"
#include "String/Text.h"

#include <cmath>

namespace Faro::Renderer
{
    namespace
    {
        [[nodiscard]] FVector3 Load3(const float (&V)[3]) noexcept { return {V[0], V[1], V[2]}; }
        void Store3(float (&Out)[3], const FVector3& V) noexcept
        {
            Out[0] = V.X;
            Out[1] = V.Y;
            Out[2] = V.Z;
        }
        // Un vector cualquiera perpendicular a N (para tangentes sin UV utilizables).
        [[nodiscard]] FVector3 AnyPerpendicular(const FVector3& N) noexcept
        {
            const FVector3 Axis = std::fabs(N.Z) < 0.9f ? FVector3{0, 0, 1} : FVector3{1, 0, 0};
            return FVector3::Cross(Axis, N).GetSafeNormal();
        }
    }

    void FMeshData::ComputeBounds()
    {
        if (Vertices.empty())
        {
            BoundsMin = BoundsMax = FVector3{0.0f};
            return;
        }
        BoundsMin = BoundsMax = Load3(Vertices[0].Position);
        for (const FMeshVertex& Vertex : Vertices)
        {
            const FVector3 P = Load3(Vertex.Position);
            BoundsMin = {FMath::Min(BoundsMin.X, P.X), FMath::Min(BoundsMin.Y, P.Y), FMath::Min(BoundsMin.Z, P.Z)};
            BoundsMax = {FMath::Max(BoundsMax.X, P.X), FMath::Max(BoundsMax.Y, P.Y), FMath::Max(BoundsMax.Z, P.Z)};
        }
    }

    void FMeshData::ComputeNormals(uint32 FirstVertex)
    {
        for (size_t Index = FirstVertex; Index < Vertices.size(); ++Index)
        {
            Store3(Vertices[Index].Normal, FVector3{0.0f});
        }
        // El producto vectorial sin normalizar pesa cada cara por su área: las caras grandes
        // influyen más que las astillas, lo que da normales más estables.
        for (size_t Tri = 0; Tri + 2 < Indices.size(); Tri += 3)
        {
            const uint32 I0 = Indices[Tri];
            const uint32 I1 = Indices[Tri + 1];
            const uint32 I2 = Indices[Tri + 2];
            if (I0 < FirstVertex || I1 < FirstVertex || I2 < FirstVertex)
            {
                continue;
            }
            const FVector3 P0 = Load3(Vertices[I0].Position);
            const FVector3 P1 = Load3(Vertices[I1].Position);
            const FVector3 P2 = Load3(Vertices[I2].Position);
            // Con la cara delantera horaria del motor, (P1-P0) × (P2-P0) apunta hacia FUERA
            // (compruébese con la cara -X del cubo de DemoScene).
            const FVector3 FaceNormal = FVector3::Cross(P1 - P0, P2 - P0);
            for (const uint32 I : {I0, I1, I2})
            {
                Store3(Vertices[I].Normal, Load3(Vertices[I].Normal) + FaceNormal);
            }
        }
        for (size_t Index = FirstVertex; Index < Vertices.size(); ++Index)
        {
            FVector3 N = Load3(Vertices[Index].Normal).GetSafeNormal();
            Store3(Vertices[Index].Normal, N.IsNearlyZero() ? FVector3{0, 0, 1} : N);
        }
    }

    void FMeshData::ComputeTangents(uint32 FirstVertex)
    {
        const size_t Count = Vertices.size();
        std::vector<FVector3> Tan(Count, FVector3{0.0f});
        std::vector<FVector3> Bitan(Count, FVector3{0.0f});
        for (size_t Tri = 0; Tri + 2 < Indices.size(); Tri += 3)
        {
            const uint32 I[3] = {Indices[Tri], Indices[Tri + 1], Indices[Tri + 2]};
            if (I[0] < FirstVertex || I[1] < FirstVertex || I[2] < FirstVertex)
            {
                continue;
            }
            const FVector3 E1 = Load3(Vertices[I[1]].Position) - Load3(Vertices[I[0]].Position);
            const FVector3 E2 = Load3(Vertices[I[2]].Position) - Load3(Vertices[I[0]].Position);
            const float DU1 = Vertices[I[1]].UV[0] - Vertices[I[0]].UV[0];
            const float DV1 = Vertices[I[1]].UV[1] - Vertices[I[0]].UV[1];
            const float DU2 = Vertices[I[2]].UV[0] - Vertices[I[0]].UV[0];
            const float DV2 = Vertices[I[2]].UV[1] - Vertices[I[0]].UV[1];
            const float Det = DU1 * DV2 - DU2 * DV1;
            if (std::fabs(Det) < 1e-12f)
            {
                continue; // UV degeneradas: este triángulo no aporta dirección
            }
            const float R = 1.0f / Det;
            // T apunta hacia +U y B hacia +V en el espacio del objeto.
            const FVector3 T = (E1 * DV2 - E2 * DV1) * R;
            const FVector3 B = (E2 * DU1 - E1 * DU2) * R;
            for (const uint32 V : I)
            {
                Tan[V] += T;
                Bitan[V] += B;
            }
        }
        for (size_t Index = FirstVertex; Index < Count; ++Index)
        {
            FMeshVertex& Vertex = Vertices[Index];
            const FVector3 N = Load3(Vertex.Normal);
            // Gram-Schmidt: se quita a T su componente sobre N para que sean perpendiculares.
            FVector3 T = (Tan[Index] - N * FVector3::Dot(N, Tan[Index])).GetSafeNormal();
            if (T.IsNearlyZero())
            {
                T = AnyPerpendicular(N);
            }
            // Signo, con la convención de glTF: la bitangente w·(N × T) apunta hacia ARRIBA en la
            // imagen (-V, porque V crece hacia abajo), que es el +Y de los mapas de normales.
            const float W = FVector3::Dot(FVector3::Cross(N, T), Bitan[Index]) < 0.0f ? 1.0f : -1.0f;
            Vertex.Tangent[0] = T.X;
            Vertex.Tangent[1] = T.Y;
            Vertex.Tangent[2] = T.Z;
            Vertex.Tangent[3] = W;
        }
    }

    bool FMeshData::Validate(FString& OutError) const
    {
        if (Vertices.empty() || Indices.empty())
        {
            OutError = FARO_TEXT("Assets", "MallaSinGeometria", "La malla no tiene geometría triangular.").ToString();
            return false;
        }
        if (Indices.size() % 3 != 0)
        {
            OutError = FARO_TEXT("Assets", "MallaMultiplo", "El número de índices no es múltiplo de 3.").ToString();
            return false;
        }
        if (!Skin.empty() && Skin.size() != Vertices.size())
        {
            OutError = FARO_TEXT("Assets", "PielIncompleta", "La piel de la malla no cubre todos sus vértices.").ToString();
            return false;
        }
        for (const uint32 Index : Indices)
        {
            if (Index >= Vertices.size())
            {
                OutError = FormatText(FARO_TEXT("Assets", "MallaIndiceRango", "Índice {} fuera de rango ({} vértices)."), Index, Vertices.size());
                return false;
            }
        }
        for (const FMeshSection& Section : Sections)
        {
            if (static_cast<uint64>(Section.FirstIndex) + Section.IndexCount > Indices.size() ||
                Section.MaterialIndex >= static_cast<int32>(Materials.size()))
            {
                OutError = FARO_TEXT("Assets", "MallaSeccion", "Una sección de la malla está fuera de rango.").ToString();
                return false;
            }
        }
        return true;
    }

    bool ImportMesh(const std::filesystem::path& Path, FMeshData& Out, FString& OutError, const FMeshImportOptions& Options)
    {
        const FString Extension = FString(Path.extension().u8string()).ToLower();
        if (Extension.View() == ".gltf" || Extension.View() == ".glb")
        {
            return ImportGltf(Path, Out, OutError, Options);
        }
        if (Extension.View() == ".obj")
        {
            return ImportObj(Path, Out, OutError, Options);
        }
        OutError = FormatText(FARO_TEXT("Assets", "MallaFormato", "Formato de malla no admitido: «{}» (se aceptan .gltf, .glb y .obj)."), Extension);
        return false;
    }
}
