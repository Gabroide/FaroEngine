// CollisionShape.h — formas de colisión: esfera, caja, cápsula, convexa y malla de triángulos.
//
// Las formas son inmutables y se comparten: cien cajas iguales usan el mismo objeto y solo cambia
// la pose de cada una. La escala se aplica al crearlas y no forma parte de la pose, porque una escala
// no uniforme convertiría la esfera en elipsoide y la cápsula dejaría de ser una cápsula.
//
// Las convexas se describen como un NÚCLEO (un poliedro, un segmento o un punto) más un RADIO: la
// esfera es un punto engordado y la cápsula un segmento engordado. Así los algoritmos solo tratan
// con poliedros, que son exactos, y casi todos los contactos poco profundos de las formas redondas
// se resuelven con una simple distancia entre núcleos.
//
// Las funciones Create devuelven nullptr si los datos no forman una forma válida (radio nulo,
// puntos coplanarios, índices fuera de rango...).
#pragma once

#include <memory>
#include <span>

#include "Aabb.h"
#include "Containers/Array.h"
#include "DynamicBvh.h"
#include "Math/Quat.h"

namespace Faro::Physics
{
    enum class EShapeType : uint8
    {
        Sphere,
        Box,
        Capsule,
        Convex,
        TriangleMesh
    };

    // Colocación de una forma en el mundo. Rotation debe estar normalizada.
    struct FPose
    {
        FVector3 Position;
        FQuat Rotation;

        [[nodiscard]] FVector3 TransformPoint(const FVector3& P) const noexcept { return Position + Rotation.RotateVector(P); }
        [[nodiscard]] FVector3 InverseTransformPoint(const FVector3& P) const noexcept
        {
            return Rotation.UnrotateVector(P - Position);
        }
    };

    class FCollisionShape
    {
    public:
        virtual ~FCollisionShape() = default;
        FCollisionShape(const FCollisionShape&) = delete;
        FCollisionShape& operator=(const FCollisionShape&) = delete;

        [[nodiscard]] EShapeType GetType() const noexcept { return Type; }
        [[nodiscard]] bool IsConvex() const noexcept { return Type != EShapeType::TriangleMesh; }
        [[nodiscard]] virtual FAabb ComputeBounds(const FPose& Pose) const = 0;

    protected:
        explicit FCollisionShape(EShapeType InType) noexcept : Type(InType) {}

    private:
        EShapeType Type;
    };

    using FShapePtr = std::shared_ptr<const FCollisionShape>;

    // Cara de una forma vista desde una dirección; la usa el cálculo de puntos de contacto.
    struct FSupportFace
    {
        // Uno (vértice), dos (arista) o más puntos (polígono en orden) del núcleo.
        TArray<FVector3> Points;
        // Hacia fuera. Zero si no hay polígono.
        FVector3 Normal;
    };

    class FConvexShape : public FCollisionShape
    {
    public:
        // Radio con el que se engorda el núcleo.
        [[nodiscard]] float GetRadius() const noexcept { return Radius; }
        // Punto del núcleo más lejano en una dirección. Con esta única pregunta, GJK y EPA pueden
        // trabajar con cualquier forma convexa sin conocerla.
        [[nodiscard]] virtual FVector3 GetSupport(const FVector3& LocalDirection) const = 0;
        virtual void GetSupportFace(const FVector3& LocalDirection, FSupportFace& OutFace) const = 0;
        [[nodiscard]] FAabb ComputeBounds(const FPose& Pose) const override;

    protected:
        FConvexShape(EShapeType InType, float InRadius) noexcept : FCollisionShape(InType), Radius(InRadius) {}

    private:
        float Radius;
    };

    class FSphereShape final : public FConvexShape
    {
    public:
        [[nodiscard]] static std::shared_ptr<const FSphereShape> Create(float Radius);
        [[nodiscard]] FVector3 GetSupport(const FVector3& LocalDirection) const override;
        void GetSupportFace(const FVector3& LocalDirection, FSupportFace& OutFace) const override;

    private:
        explicit FSphereShape(float InRadius) noexcept : FConvexShape(EShapeType::Sphere, InRadius) {}
    };

    class FBoxShape final : public FConvexShape
    {
    public:
        [[nodiscard]] static std::shared_ptr<const FBoxShape> Create(const FVector3& HalfExtent);
        [[nodiscard]] const FVector3& GetHalfExtent() const noexcept { return HalfExtent; }
        [[nodiscard]] FVector3 GetSupport(const FVector3& LocalDirection) const override;
        void GetSupportFace(const FVector3& LocalDirection, FSupportFace& OutFace) const override;

    private:
        explicit FBoxShape(const FVector3& InHalfExtent) noexcept
            : FConvexShape(EShapeType::Box, 0.0f), HalfExtent(InHalfExtent)
        {
        }
        FVector3 HalfExtent;
    };

    // Cápsula vertical (eje Z local). Como en Unreal, HalfHeight incluye las semiesferas.
    class FCapsuleShape final : public FConvexShape
    {
    public:
        // HalfHeight se sube hasta Radius si es menor (la cápsula queda como una esfera).
        [[nodiscard]] static std::shared_ptr<const FCapsuleShape> Create(float Radius, float HalfHeight);
        // Semilongitud del segmento central, sin las semiesferas.
        [[nodiscard]] float GetSegmentHalfLength() const noexcept { return SegmentHalfLength; }
        [[nodiscard]] FVector3 GetSupport(const FVector3& LocalDirection) const override;
        void GetSupportFace(const FVector3& LocalDirection, FSupportFace& OutFace) const override;

    private:
        FCapsuleShape(float InRadius, float InSegmentHalfLength) noexcept
            : FConvexShape(EShapeType::Capsule, InRadius), SegmentHalfLength(InSegmentHalfLength)
        {
        }
        float SegmentHalfLength;
    };

    // Cara plana de un poliedro convexo: los puntos P con Dot(Normal, P) = Offset.
    struct FConvexFace
    {
        FVector3 Normal;
        float Offset = 0.0f;
        TArray<int32> Vertices; // En orden alrededor de la cara.
    };

    // Envolvente convexa de una nube de puntos (los interiores se descartan).
    class FConvexHullShape final : public FConvexShape
    {
    public:
        [[nodiscard]] static std::shared_ptr<const FConvexHullShape> Create(std::span<const FVector3> Points,
                                                                           const FVector3& Scale = FVector3::One);
        [[nodiscard]] const TArray<FVector3>& GetVertices() const noexcept { return Vertices; }
        [[nodiscard]] const TArray<FConvexFace>& GetFaces() const noexcept { return Faces; }
        [[nodiscard]] FVector3 GetSupport(const FVector3& LocalDirection) const override;
        void GetSupportFace(const FVector3& LocalDirection, FSupportFace& OutFace) const override;

    private:
        FConvexHullShape(TArray<FVector3> InVertices, TArray<FConvexFace> InFaces) noexcept
            : FConvexShape(EShapeType::Convex, 0.0f), Vertices(std::move(InVertices)), Faces(std::move(InFaces))
        {
        }
        TArray<FVector3> Vertices;
        TArray<FConvexFace> Faces;
    };

    // Malla de triángulos para la geometría fija del escenario. Es una SUPERFICIE: no tiene interior
    // y se detecta por las dos caras. Un objeto encerrado del todo dentro de ella no la toca.
    class FTriangleMeshShape final : public FCollisionShape
    {
    public:
        // Tres índices por triángulo. Los triángulos sin área se ignoran, pero conservan su número.
        [[nodiscard]] static std::shared_ptr<const FTriangleMeshShape> Create(std::span<const FVector3> Vertices,
                                                                             std::span<const uint32> Indices,
                                                                             const FVector3& Scale = FVector3::One);
        [[nodiscard]] int32 GetTriangleCount() const noexcept { return static_cast<int32>(Indices.size() / 3); }
        [[nodiscard]] const FVector3& GetTriangleVertex(int32 Triangle, int32 Corner) const
        {
            return Vertices[Indices[static_cast<size_t>(Triangle) * 3 + static_cast<size_t>(Corner)]];
        }
        // ¿Sobresale la arista entre Corner y el vértice siguiente, vista desde el lado hacia el que apunta
        // la normal del triángulo (bFront) o desde el otro? Las que no sobresalen (la diagonal de un suelo
        // cuadrado, el rincón entre suelo y pared) no pueden dar un contacto de canto.
        [[nodiscard]] bool IsEdgeActive(int32 Triangle, int32 Corner, bool bFront) const
        {
            return (ActiveEdges[static_cast<size_t>(Triangle)] & (1u << (Corner + (bFront ? 0 : 3)))) != 0;
        }
        [[nodiscard]] const FDynamicBvh& GetTree() const noexcept { return Tree; }
        [[nodiscard]] FAabb ComputeBounds(const FPose& Pose) const override;

    private:
        void FindActiveEdges();

        FTriangleMeshShape(TArray<FVector3> InVertices, std::span<const uint32> InIndices, const FAabb& InBounds);
        TArray<FVector3> Vertices;
        TArray<uint32> Indices;
        // Seis bits por triángulo: tres aristas por cada lado.
        TArray<uint8> ActiveEdges;
        FAabb LocalBounds;
        FDynamicBvh Tree;
    };
}
