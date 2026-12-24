// Gjk.cpp — algoritmos de Gilbert-Johnson-Keerthi (GJK) y del politopo expansivo (EPA).
//
// La idea común: el conjunto de todas las restas (punto de A - punto de B) es también un poliedro
// convexo, la diferencia de Minkowski. Dos formas se tocan si ese poliedro contiene el origen, y su
// distancia es la del origen al poliedro. No hace falta construirlo: basta con preguntar a cada forma
// por su punto más lejano en una dirección.
//
//   GJK: acerca al origen un símplex (punto, segmento, triángulo o tetraedro) hecho con esos puntos.
//        Si no lo alcanza, da la distancia; si lo encierra, hay solape.
//   EPA: a partir del tetraedro que encierra el origen, se hincha hacia fuera hasta dar con la cara
//        del poliedro más cercana al origen: su normal y su distancia son las de la penetración.
//
// Los núcleos son poliedros, con un número finito de vértices, así que ambos terminan siempre salvo
// por el redondeo; de eso se ocupan las comprobaciones de progreso y los límites de vueltas.
#include "Gjk.h"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace Faro::Physics
{
    namespace
    {
        // Núcleos a menos de esta distancia (cm) se dan por tocados: la dirección entre dos puntos casi
        // iguales es puro ruido, y EPA da una normal fiable.
        constexpr double TouchDistance = 1.0e-5;
        constexpr int32 MaxGjkIterations = 64;
        constexpr int32 MaxEpaIterations = 128;

        // Vértice de la diferencia de Minkowski y los puntos de A y de B de los que sale.
        struct FMinkowskiPoint
        {
            FVec3d W;
            FVec3d A;
            FVec3d B;
        };

        FMinkowskiPoint Support(const FConvexProxy& A, const FConvexProxy& B, const FVec3d& Direction)
        {
            FMinkowskiPoint Result;
            Result.A = A.GetSupport(Direction);
            Result.B = B.GetSupport(-Direction);
            Result.W = Result.A - Result.B;
            return Result;
        }

        // Símplex con los pesos (coordenadas baricéntricas) de su punto más cercano al origen.
        struct FSimplex
        {
            std::array<FMinkowskiPoint, 4> Points;
            std::array<double, 4> Weights{};
            size_t Count = 0;

            [[nodiscard]] FVec3d Blend(FVec3d FMinkowskiPoint::* Member) const
            {
                FVec3d Result;
                for (size_t Index = 0; Index < Count; ++Index)
                {
                    Result = Result + Points[Index].*Member * Weights[Index];
                }
                return Result;
            }
        };

        std::array<double, 2> ClosestOnSegment(const FVec3d& A, const FVec3d& B)
        {
            const FVec3d AB = B - A;
            const double Size = LengthSquared(AB);
            const double T = Size > 0.0 ? std::clamp(-Dot(A, AB) / Size, 0.0, 1.0) : 0.0;
            return {1.0 - T, T};
        }

        // Pesos del punto del triángulo más cercano al origen. Averigua en qué región cae el origen:
        // junto a un vértice, a una arista o a la cara (Ericson, "Real-Time Collision Detection", 5.1.5).
        std::array<double, 3> ClosestOnTriangle(const FVec3d& A, const FVec3d& B, const FVec3d& C)
        {
            const FVec3d AB = B - A;
            const FVec3d AC = C - A;
            if (LengthSquared(Cross(AB, AC)) <= 1.0e-20 * LengthSquared(AB) * LengthSquared(AC))
            {
                // Los tres puntos están alineados: el resultado es el mejor de los tres lados.
                const auto SideAB = ClosestOnSegment(A, B);
                const auto SideAC = ClosestOnSegment(A, C);
                const auto SideBC = ClosestOnSegment(B, C);
                const std::array<std::array<double, 3>, 3> Options{
                    {{SideAB[0], SideAB[1], 0.0}, {SideAC[0], 0.0, SideAC[1]}, {0.0, SideBC[0], SideBC[1]}}};
                const auto Distance = [&](const std::array<double, 3>& W) { return LengthSquared(A * W[0] + B * W[1] + C * W[2]); };
                return *std::min_element(Options.begin(), Options.end(),
                                         [&](const auto& L, const auto& R) { return Distance(L) < Distance(R); });
            }
            const double D1 = -Dot(AB, A);
            const double D2 = -Dot(AC, A);
            if (D1 <= 0.0 && D2 <= 0.0)
            {
                return {1.0, 0.0, 0.0};
            }
            const double D3 = -Dot(AB, B);
            const double D4 = -Dot(AC, B);
            if (D3 >= 0.0 && D4 <= D3)
            {
                return {0.0, 1.0, 0.0};
            }
            const double WeightC = D1 * D4 - D3 * D2;
            if (WeightC <= 0.0 && D1 >= 0.0 && D3 <= 0.0)
            {
                const double T = D1 / (D1 - D3);
                return {1.0 - T, T, 0.0};
            }
            const double D5 = -Dot(AB, C);
            const double D6 = -Dot(AC, C);
            if (D6 >= 0.0 && D5 <= D6)
            {
                return {0.0, 0.0, 1.0};
            }
            const double WeightB = D5 * D2 - D1 * D6;
            if (WeightB <= 0.0 && D2 >= 0.0 && D6 <= 0.0)
            {
                const double T = D2 / (D2 - D6);
                return {1.0 - T, 0.0, T};
            }
            const double WeightA = D3 * D6 - D5 * D4;
            if (WeightA <= 0.0 && D4 - D3 >= 0.0 && D5 - D6 >= 0.0)
            {
                const double T = (D4 - D3) / ((D4 - D3) + (D5 - D6));
                return {0.0, 1.0 - T, T};
            }
            const double Total = WeightA + WeightB + WeightC;
            return {WeightA / Total, WeightB / Total, WeightC / Total};
        }

        // Deja en el símplex solo los vértices que intervienen en el punto más cercano al origen.
        // Devuelve true si es un tetraedro que contiene el origen.
        bool ReduceSimplex(FSimplex& S)
        {
            const auto W = [&S](size_t Index) -> const FVec3d& { return S.Points[Index].W; };
            S.Weights = {};
            if (S.Count == 1)
            {
                S.Weights[0] = 1.0;
            }
            else if (S.Count == 2)
            {
                const auto Weights = ClosestOnSegment(W(0), W(1));
                std::copy(Weights.begin(), Weights.end(), S.Weights.begin());
            }
            else if (S.Count == 3)
            {
                const auto Weights = ClosestOnTriangle(W(0), W(1), W(2));
                std::copy(Weights.begin(), Weights.end(), S.Weights.begin());
            }
            else
            {
                const FVec3d E1 = W(1) - W(0);
                const FVec3d E2 = W(2) - W(0);
                const FVec3d E3 = W(3) - W(0);
                const double Volume = std::abs(Dot(Cross(E1, E2), E3));
                // En un tetraedro aplastado "dentro" y "fuera" no significan nada: se miran sus cuatro caras.
                const bool bFlat = Volume <= 1.0e-10 * Length(E1) * Length(E2) * Length(E3);
                constexpr size_t Faces[4][4] = {{0, 1, 2, 3}, {0, 1, 3, 2}, {0, 2, 3, 1}, {1, 2, 3, 0}};
                double BestDistance = std::numeric_limits<double>::max();
                for (const auto& Face : Faces)
                {
                    const FVec3d& A = W(Face[0]);
                    const FVec3d& B = W(Face[1]);
                    const FVec3d& C = W(Face[2]);
                    const FVec3d Normal = Cross(B - A, C - A);
                    const bool bOutside = -Dot(Normal, A) * Dot(Normal, W(Face[3]) - A) < 0.0;
                    if (!bOutside && !bFlat)
                    {
                        continue;
                    }
                    const auto Weights = ClosestOnTriangle(A, B, C);
                    const double Distance = LengthSquared(A * Weights[0] + B * Weights[1] + C * Weights[2]);
                    if (Distance < BestDistance)
                    {
                        BestDistance = Distance;
                        S.Weights = {};
                        for (size_t Corner = 0; Corner < 3; ++Corner)
                        {
                            S.Weights[Face[Corner]] = Weights[Corner];
                        }
                    }
                }
                if (BestDistance == std::numeric_limits<double>::max())
                {
                    return true;
                }
            }
            size_t Kept = 0;
            for (size_t Index = 0; Index < S.Count; ++Index)
            {
                if (S.Weights[Index] > 0.0)
                {
                    S.Points[Kept] = S.Points[Index];
                    S.Weights[Kept] = S.Weights[Index];
                    ++Kept;
                }
            }
            S.Count = Kept;
            return false;
        }

        enum class EGjkResult : uint8
        {
            Separated,
            Overlapping, // El símplex contiene el origen (o casi: ver TouchDistance).
            OutOfRange
        };

        EGjkResult RunGjk(const FConvexProxy& A, const FConvexProxy& B, double MaxCoreDistance, FSimplex& S)
        {
            FVec3d Start = B.Pose.Position - A.Pose.Position;
            if (LengthSquared(Start) == 0.0)
            {
                Start = {1.0, 0.0, 0.0};
            }
            S.Points[0] = Support(A, B, Start);
            S.Weights[0] = 1.0;
            S.Count = 1;
            FVec3d Closest = S.Points[0].W;
            for (int32 Iteration = 0; Iteration < MaxGjkIterations; ++Iteration)
            {
                const double DistanceSquared = LengthSquared(Closest);
                if (DistanceSquared <= TouchDistance * TouchDistance)
                {
                    return EGjkResult::Overlapping;
                }
                const FMinkowskiPoint Next = Support(A, B, -Closest);
                // Todo el poliedro queda más allá del plano que pasa por Next: es una cota inferior de la distancia.
                const double Projection = Dot(Closest, Next.W);
                if (Projection > 0.0 && Projection > MaxCoreDistance * std::sqrt(DistanceSquared))
                {
                    return EGjkResult::OutOfRange;
                }
                if (DistanceSquared - Projection <= 1.0e-10 * DistanceSquared)
                {
                    break; // Ningún punto está más cerca del origen que el actual.
                }
                const FSimplex Previous = S;
                S.Points[S.Count++] = Next;
                if (ReduceSimplex(S))
                {
                    return EGjkResult::Overlapping;
                }
                Closest = S.Blend(&FMinkowskiPoint::W);
                if (LengthSquared(Closest) >= DistanceSquared)
                {
                    // Sin progreso: se ha llegado al límite de la precisión. Vale el resultado anterior.
                    S = Previous;
                    break;
                }
            }
            return EGjkResult::Separated;
        }

        // Resultado de EPA sobre los núcleos, sin contar los radios.
        struct FPenetration
        {
            FVec3d Normal;
            double Depth = 0.0;
            FVec3d PointA;
            FVec3d PointB;
        };

        struct FEpaFace
        {
            std::array<size_t, 3> V{};
            FVec3d Normal;
            double Distance = 0.0;
        };

        FEpaFace MakeFace(const TArray<FMinkowskiPoint>& P, size_t A, size_t B, size_t C)
        {
            FEpaFace Face;
            Face.V = {A, B, C};
            const FVec3d E1 = P[B].W - P[A].W;
            const FVec3d E2 = P[C].W - P[A].W;
            const FVec3d Normal = Cross(E1, E2);
            if (LengthSquared(Normal) <= 1.0e-20 * LengthSquared(E1) * LengthSquared(E2))
            {
                // Cara sin área: se conserva para no abrir un agujero, pero nunca será la elegida.
                Face.Distance = std::numeric_limits<double>::max();
                return Face;
            }
            Face.Normal = Normalize(Normal);
            Face.Distance = std::max(0.0, Dot(Face.Normal, P[A].W));
            return Face;
        }

        // Añade puntos al símplex de GJK hasta formar un tetraedro. Si no puede, la diferencia de
        // Minkowski es plana (dos segmentos paralelos, un punto sobre un triángulo...): los núcleos se tocan
        // sin penetrar y basta con salir en perpendicular. En ese caso devuelve false y la normal.
        bool GrowToTetrahedron(const FConvexProxy& A, const FConvexProxy& B, const FSimplex& S, TArray<FMinkowskiPoint>& P,
                               FVec3d& OutFlatNormal)
        {
            P.assign(S.Points.begin(), S.Points.begin() + static_cast<std::ptrdiff_t>(S.Count));

            // Prueba varias direcciones y se queda con el punto que más se aparta de lo que ya hay.
            const auto TryAdd = [&](std::span<const FVec3d> Directions, auto&& Measure)
            {
                FMinkowskiPoint Best;
                double BestValue = 0.0;
                double Scale = 1.0e-3;
                for (const FVec3d& Direction : Directions)
                {
                    for (const FVec3d& Signed : {Direction, -Direction})
                    {
                        const FMinkowskiPoint Candidate = Support(A, B, Signed);
                        Scale = std::max(Scale, Length(Candidate.W));
                        const double Value = Measure(Candidate.W - P[0].W);
                        if (Value > BestValue)
                        {
                            Best = Candidate;
                            BestValue = Value;
                        }
                    }
                }
                if (BestValue <= 1.0e-6 * Scale)
                {
                    return false;
                }
                P.push_back(Best);
                return true;
            };
            // La normal de un contacto plano podría ir en los dos sentidos: se elige el que lleva de A a B.
            const auto FromAToB = [&](const FVec3d& N) { return Dot(N, B.Pose.Position - A.Pose.Position) < 0.0 ? -N : N; };

            if (P.size() == 1)
            {
                const FVec3d Axes[] = {{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}};
                if (!TryAdd(Axes, [](const FVec3d& V) { return Length(V); }))
                {
                    // Dos puntos coincidentes (esferas concéntricas): cualquier salida vale; se separan en vertical.
                    OutFlatNormal = {0.0, 0.0, 1.0};
                    return false;
                }
            }
            if (P.size() == 2)
            {
                const FVec3d Line = Normalize(P[1].W - P[0].W);
                const FVec3d Side = AnyPerpendicular(Line);
                const FVec3d Axes[] = {Side, Cross(Line, Side)};
                if (!TryAdd(Axes, [&](const FVec3d& V) { return Length(Cross(V, Line)); }))
                {
                    // Lo más parecido a la dirección entre centros que sea perpendicular a la línea.
                    const FVec3d Offset = B.Pose.Position - A.Pose.Position;
                    const FVec3d Across = Offset - Line * Dot(Offset, Line);
                    OutFlatNormal = Length(Across) > 1.0e-3 ? Normalize(Across) : Side;
                    return false;
                }
            }
            if (P.size() == 3)
            {
                const FVec3d Normal = Normalize(Cross(P[1].W - P[0].W, P[2].W - P[0].W));
                if (!TryAdd(std::span(&Normal, 1), [&](const FVec3d& V) { return std::abs(Dot(V, Normal)); }))
                {
                    OutFlatNormal = FromAToB(Normal);
                    return false;
                }
            }
            return true;
        }

        FPenetration RunEpa(const FConvexProxy& A, const FConvexProxy& B, const FSimplex& S)
        {
            FPenetration Result;
            TArray<FMinkowskiPoint> P;
            if (!GrowToTetrahedron(A, B, S, P, Result.Normal))
            {
                Result.PointA = S.Blend(&FMinkowskiPoint::A);
                Result.PointB = S.Blend(&FMinkowskiPoint::B);
                return Result;
            }

            double Scale = 1.0e-3;
            for (const FMinkowskiPoint& Point : P)
            {
                Scale = std::max(Scale, Length(Point.W));
            }
            const double Tolerance = 1.0e-6 * Scale;
            const double VisibleTolerance = 1.0e-10 * Scale;

            // Caras orientadas hacia fuera: el vértice opuesto queda detrás.
            const bool bFlip = Dot(Cross(P[1].W - P[0].W, P[2].W - P[0].W), P[3].W - P[0].W) > 0.0;
            const size_t I1 = bFlip ? 2 : 1;
            const size_t I2 = bFlip ? 1 : 2;
            TArray<FEpaFace> Faces{MakeFace(P, 0, I1, I2), MakeFace(P, 0, 3, I1), MakeFace(P, 0, I2, 3), MakeFace(P, I1, 3, I2)};

            const auto Nearest = [&Faces]
            {
                return *std::min_element(Faces.begin(), Faces.end(),
                                         [](const FEpaFace& L, const FEpaFace& R) { return L.Distance < R.Distance; });
            };
            FEpaFace Best = Nearest();
            TArray<std::pair<size_t, size_t>> Edges;
            for (int32 Iteration = 0; Iteration < MaxEpaIterations; ++Iteration)
            {
                const FMinkowskiPoint Next = Support(A, B, Best.Normal);
                if (Dot(Next.W, Best.Normal) - Best.Distance <= Tolerance)
                {
                    break; // La cara ya está en el borde del poliedro: es la buena.
                }
                // Se quitan las caras que el punto nuevo ve y se cose el hueco (como en ConvexHull.cpp).
                const size_t NewIndex = P.size();
                P.push_back(Next);
                Edges.clear();
                std::erase_if(Faces,
                              [&](const FEpaFace& Face)
                              {
                                  if (Dot(Face.Normal, Next.W - P[Face.V[0]].W) <= VisibleTolerance)
                                  {
                                      return false;
                                  }
                                  for (size_t Corner = 0; Corner < 3; ++Corner)
                                  {
                                      Edges.emplace_back(Face.V[Corner], Face.V[(Corner + 1) % 3]);
                                  }
                                  return true;
                              });
                for (const auto& [From, To] : Edges)
                {
                    if (std::find(Edges.begin(), Edges.end(), std::pair{To, From}) == Edges.end())
                    {
                        Faces.push_back(MakeFace(P, From, To, NewIndex));
                    }
                }
                const FEpaFace Candidate = Faces.empty() ? Best : Nearest();
                if (Faces.empty() || Candidate.Distance == std::numeric_limits<double>::max())
                {
                    break;
                }
                Best = Candidate;
            }

            const auto Weights = ClosestOnTriangle(P[Best.V[0]].W, P[Best.V[1]].W, P[Best.V[2]].W);
            for (size_t Corner = 0; Corner < 3; ++Corner)
            {
                Result.PointA = Result.PointA + P[Best.V[Corner]].A * Weights[Corner];
                Result.PointB = Result.PointB + P[Best.V[Corner]].B * Weights[Corner];
            }
            Result.Normal = Best.Normal;
            Result.Depth = Best.Distance;
            return Result;
        }
    }

    FClosestPoints ComputeClosestPoints(const FConvexProxy& A, const FConvexProxy& B, double MaxDistance)
    {
        const double RadiusA = A.Shape->GetRadius();
        const double RadiusB = B.Shape->GetRadius();
        FClosestPoints Result;
        FSimplex Simplex;
        const EGjkResult State = RunGjk(A, B, MaxDistance + RadiusA + RadiusB, Simplex);
        if (State == EGjkResult::OutOfRange)
        {
            return Result;
        }
        double CoreSeparation = 0.0;
        if (State == EGjkResult::Separated)
        {
            Result.PointA = Simplex.Blend(&FMinkowskiPoint::A);
            Result.PointB = Simplex.Blend(&FMinkowskiPoint::B);
            const FVec3d Offset = Result.PointB - Result.PointA;
            CoreSeparation = Length(Offset);
            Result.Normal = Normalize(Offset);
        }
        else
        {
            const FPenetration Penetration = RunEpa(A, B, Simplex);
            Result.PointA = Penetration.PointA;
            Result.PointB = Penetration.PointB;
            Result.Normal = Penetration.Normal;
            CoreSeparation = -Penetration.Depth;
        }
        Result.PointA = Result.PointA + Result.Normal * RadiusA;
        Result.PointB = Result.PointB - Result.Normal * RadiusB;
        Result.Separation = CoreSeparation - RadiusA - RadiusB;
        Result.bWithinRange = Result.Separation <= MaxDistance;
        return Result;
    }

    bool TestOverlap(const FConvexProxy& A, const FConvexProxy& B)
    {
        const double Radii = double{A.Shape->GetRadius()} + B.Shape->GetRadius();
        FSimplex Simplex;
        const EGjkResult State = RunGjk(A, B, Radii, Simplex);
        return State == EGjkResult::Overlapping ||
               (State == EGjkResult::Separated && Length(Simplex.Blend(&FMinkowskiPoint::W)) <= Radii);
    }
}
