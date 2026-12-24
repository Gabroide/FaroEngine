// ConvexHull.cpp — envolvente convexa por inserción del punto más lejano (idea de Quickhull).
//
// 1. Se parte de un tetraedro formado por puntos extremos.
// 2. Mientras algún punto quede fuera de alguna cara, se toma el más lejano, se borran las caras
//    que "ve" y se cose el hueco uniendo su borde (el horizonte) con el punto nuevo.
// 3. Las caras resultantes son triángulos; los coplanarios se funden en un solo polígono. Una caja
//    debe tener 6 caras de 4 vértices y no 12 triángulos, o los contactos saldrían partidos.
#include "ConvexHull.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "PhysicsMath.h"

namespace Faro::Physics
{
    namespace
    {
        struct FHullTriangle
        {
            std::array<int32, 3> V{};
            FVec3d Normal;
            double Offset = 0.0;
        };

        FHullTriangle MakeTriangle(const TArray<FVec3d>& P, int32 A, int32 B, int32 C)
        {
            FHullTriangle Result;
            Result.V = {A, B, C};
            const FVec3d& Origin = P[static_cast<size_t>(A)];
            Result.Normal = Normalize(Cross(P[static_cast<size_t>(B)] - Origin, P[static_cast<size_t>(C)] - Origin));
            Result.Offset = Dot(Result.Normal, Origin);
            return Result;
        }

        // Cuatro puntos que encierran volumen, o false si no los hay.
        bool FindInitialTetrahedron(const TArray<FVec3d>& P, double FlatTolerance, std::array<int32, 4>& Out)
        {
            const auto FindFarthest = [&P](auto&& Measure)
            {
                std::pair<int32, double> Best{0, -1.0};
                for (size_t Index = 0; Index < P.size(); ++Index)
                {
                    const double Value = Measure(P[Index]);
                    if (Value > Best.second)
                    {
                        Best = {static_cast<int32>(Index), Value};
                    }
                }
                return Best;
            };
            const auto At = [&P](int32 Index) { return P[static_cast<size_t>(Index)]; };

            Out[0] = FindFarthest([&](const FVec3d& V) { return LengthSquared(V - P[0]); }).first;
            const FVec3d A = At(Out[0]);
            const auto Second = FindFarthest([&](const FVec3d& V) { return Length(V - A); });
            Out[1] = Second.first;
            const FVec3d Axis = Normalize(At(Out[1]) - A);
            const auto Third = FindFarthest([&](const FVec3d& V) { return Length(Cross(V - A, Axis)); });
            Out[2] = Third.first;
            const FVec3d Normal = Normalize(Cross(At(Out[1]) - A, At(Out[2]) - A));
            const auto Fourth = FindFarthest([&](const FVec3d& V) { return std::abs(Dot(V - A, Normal)); });
            Out[3] = Fourth.first;
            return Second.second > FlatTolerance && Third.second > FlatTolerance && Fourth.second > FlatTolerance;
        }

        // Ordena los puntos de una cara alrededor de ella y quita los que caen en su interior o en
        // mitad de una arista (envolvente convexa en 2D, cadena monótona de Andrew).
        TArray<int32> OrderFace(const TArray<FVec3d>& P, const TArray<int32>& Candidates, const FVec3d& Normal, double Tolerance)
        {
            struct FPoint2
            {
                double U;
                double V;
                int32 Index;
            };
            const FVec3d AxisU = AnyPerpendicular(Normal);
            const FVec3d AxisV = Cross(Normal, AxisU);
            TArray<FPoint2> Points;
            for (const int32 Index : Candidates)
            {
                const FVec3d& Point = P[static_cast<size_t>(Index)];
                Points.push_back({Dot(Point, AxisU), Dot(Point, AxisV), Index});
            }
            std::sort(Points.begin(), Points.end(),
                      [](const FPoint2& A, const FPoint2& B) { return A.U != B.U ? A.U < B.U : A.V < B.V; });

            TArray<FPoint2> Chain;
            const auto AddChain = [&](auto Begin, auto End)
            {
                const size_t Base = Chain.size();
                for (auto It = Begin; It != End; ++It)
                {
                    while (Chain.size() >= Base + 2)
                    {
                        const FPoint2& A = Chain[Chain.size() - 2];
                        const FPoint2& B = Chain.back();
                        const double Area = (B.U - A.U) * (It->V - A.V) - (B.V - A.V) * (It->U - A.U);
                        // Área / longitud = distancia de B a la recta: así la tolerancia va en centímetros.
                        if (Area > Tolerance * std::hypot(It->U - A.U, It->V - A.V))
                        {
                            break;
                        }
                        Chain.pop_back();
                    }
                    Chain.push_back(*It);
                }
                Chain.pop_back(); // El último punto es el primero de la otra cadena.
            };
            AddChain(Points.begin(), Points.end());
            AddChain(Points.rbegin(), Points.rend());

            TArray<int32> Ordered;
            for (const FPoint2& Point : Chain)
            {
                Ordered.push_back(Point.Index);
            }
            return Ordered;
        }
    }

    bool BuildConvexHull(std::span<const FVector3> Points, TArray<FVector3>& OutVertices, TArray<FConvexFace>& OutFaces)
    {
        OutVertices.clear();
        OutFaces.clear();
        if (Points.size() < 4)
        {
            return false;
        }

        TArray<FVec3d> P;
        double Largest = 0.0;
        double Size = 0.0;
        for (const FVector3& Point : Points)
        {
            P.emplace_back(Point);
            Largest = std::max({Largest, std::abs(P.back().X), std::abs(P.back().Y), std::abs(P.back().Z)});
            Size = std::max(Size, Length(P.back() - P.front()));
        }
        if (!std::isfinite(Largest) || !std::isfinite(Size))
        {
            return false;
        }
        // Los float de entrada traen un error proporcional a su valor: exigir más precisión que esa
        // haría ver "fuera" a puntos que solo están mal redondeados.
        const double Tolerance = 1.0e-6 * Largest;

        std::array<int32, 4> Start{};
        if (!FindInitialTetrahedron(P, std::max(1.0e-4 * Size, 4.0 * Tolerance), Start))
        {
            return false;
        }

        TArray<FHullTriangle> Hull;
        constexpr int32 TetraFaces[4][4] = {{0, 1, 2, 3}, {0, 3, 1, 2}, {0, 2, 3, 1}, {1, 3, 2, 0}};
        for (const auto& Face : TetraFaces)
        {
            const auto Corner = [&](int32 Slot) { return Start[static_cast<size_t>(Face[Slot])]; };
            FHullTriangle Triangle = MakeTriangle(P, Corner(0), Corner(1), Corner(2));
            // El cuarto vértice debe quedar detrás de la cara.
            if (Dot(Triangle.Normal, P[static_cast<size_t>(Corner(3))]) > Triangle.Offset)
            {
                Triangle = MakeTriangle(P, Corner(0), Corner(2), Corner(1));
            }
            Hull.push_back(Triangle);
        }

        TArray<uint8> Used(P.size(), 0);
        for (const int32 Index : Start)
        {
            Used[static_cast<size_t>(Index)] = 1;
        }
        // Cada vuelta gasta un punto, así que el bucle termina siempre.
        for (size_t Step = 0; Step < P.size(); ++Step)
        {
            int32 Farthest = -1;
            double FarthestDistance = Tolerance;
            for (size_t Index = 0; Index < P.size(); ++Index)
            {
                if (Used[Index] != 0)
                {
                    continue;
                }
                double Outside = 0.0;
                for (const FHullTriangle& Triangle : Hull)
                {
                    Outside = std::max(Outside, Dot(Triangle.Normal, P[Index]) - Triangle.Offset);
                }
                if (Outside <= Tolerance)
                {
                    Used[Index] = 1; // Ya está dentro, y la envolvente solo crece.
                }
                else if (Outside > FarthestDistance)
                {
                    Farthest = static_cast<int32>(Index);
                    FarthestDistance = Outside;
                }
            }
            if (Farthest < 0)
            {
                break;
            }
            Used[static_cast<size_t>(Farthest)] = 1;

            // El horizonte son las aristas de las caras visibles cuya gemela no es visible.
            const FVec3d& Point = P[static_cast<size_t>(Farthest)];
            TArray<std::pair<int32, int32>> Edges;
            std::erase_if(Hull,
                          [&](const FHullTriangle& Triangle)
                          {
                              if (Dot(Triangle.Normal, Point) - Triangle.Offset <= Tolerance)
                              {
                                  return false;
                              }
                              for (size_t Corner = 0; Corner < 3; ++Corner)
                              {
                                  Edges.emplace_back(Triangle.V[Corner], Triangle.V[(Corner + 1) % 3]);
                              }
                              return true;
                          });
            for (const auto& [From, To] : Edges)
            {
                if (std::find(Edges.begin(), Edges.end(), std::pair{To, From}) == Edges.end())
                {
                    Hull.push_back(MakeTriangle(P, From, To, Farthest));
                }
            }
        }

        // Fusión de caras coplanarias: por cada plano distinto se recogen todos sus vértices.
        TArray<int32> HullVertices;
        for (const FHullTriangle& Triangle : Hull)
        {
            HullVertices.insert(HullVertices.end(), Triangle.V.begin(), Triangle.V.end());
        }
        std::sort(HullVertices.begin(), HullVertices.end());
        HullVertices.erase(std::unique(HullVertices.begin(), HullVertices.end()), HullVertices.end());

        const double PlaneTolerance = std::max(1.0e-5 * Size, 2.0 * Tolerance);
        TArray<int32> Remap(P.size(), -1);
        // Vértices que cubre cada cara ya creada. Un triángulo sobra solo si sus TRES vértices están en la misma
        // cara: comparar normales no basta, porque en una cara grande un giro mínimo aleja mucho el vértice.
        TArray<TArray<int32>> Covered;
        for (const FHullTriangle& Triangle : Hull)
        {
            const FVector3 Normal = Triangle.Normal.ToFloat();
            bool bKnown = false;
            for (size_t Face = 0; Face < OutFaces.size() && !bKnown; ++Face)
            {
                // La normal distingue las dos caras de una pieza muy fina.
                bKnown = Dot(FVec3d(OutFaces[Face].Normal), Triangle.Normal) > 0.0 &&
                         std::all_of(Triangle.V.begin(), Triangle.V.end(), [&](int32 Index)
                                     { return std::binary_search(Covered[Face].begin(), Covered[Face].end(), Index); });
            }
            if (bKnown || LengthSquared(Triangle.Normal) < 0.5)
            {
                continue;
            }
            TArray<int32> OnPlane;
            double Offset = Triangle.Offset;
            for (const int32 Index : HullVertices)
            {
                const double Distance = Dot(Triangle.Normal, P[static_cast<size_t>(Index)]);
                Offset = std::max(Offset, Distance);
                if (std::abs(Distance - Triangle.Offset) <= PlaneTolerance)
                {
                    OnPlane.push_back(Index);
                }
            }
            TArray<int32> Ordered = OrderFace(P, OnPlane, Triangle.Normal, Tolerance);
            if (Ordered.size() < 3)
            {
                continue; // Astilla sin área: sus vecinas ya cubren ese plano.
            }
            for (int32& Index : Ordered)
            {
                int32& New = Remap[static_cast<size_t>(Index)];
                if (New < 0)
                {
                    New = static_cast<int32>(OutVertices.size());
                    OutVertices.push_back(Points[static_cast<size_t>(Index)]);
                }
                Index = New;
            }
            Covered.push_back(std::move(OnPlane)); // Ya ordenado: HullVertices lo está.
            OutFaces.push_back({Normal, static_cast<float>(Offset), std::move(Ordered)});
        }
        return OutFaces.size() >= 4;
    }
}
