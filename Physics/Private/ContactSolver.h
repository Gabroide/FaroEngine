// ContactSolver.h — calcula los impulsos que impiden que los cuerpos se atraviesen.
//
// Método: impulsos secuenciales con SUBPASOS y contactos blandos. Se busca una vez los contactos y
// luego el paso se divide en trozos cortos; en cada uno se visita cada contacto y se corrige la
// velocidad de sus dos cuerpos. Muchos subpasos con una pasada convergen mejor que un paso con
// muchas pasadas: es lo que deja quietas las pilas altas.
//
// "Blando" quiere decir que la penetración se corrige como lo haría un muelle muy amortiguado. Después
// de mover los cuerpos, una segunda pasada SIN muelle quita la velocidad que este añadió; si no, la
// corrección se convertiría en energía y las pilas saltarían.
//
// Los impulsos del paso anterior sirven de punto de partida (arranque en caliente): en una pila en
// reposo ya son casi la solución.
#pragma once

#include <array>

#include "Collision.h"
#include "MassProperties.h"

namespace Faro::Physics
{
    // Lo que el solver necesita de un cuerpo. Un cuerpo que no se empuja tiene masa e inercia inversas 0.
    struct FSolverBody
    {
        FVector3 CenterOfMass;
        FVector3 LinearVelocity;
        FVector3 AngularVelocity; // Radianes por segundo.
        FQuat Rotation;
        FMatrix33 InverseInertia; // En el mundo.
        float InverseMass = 0.0f;
        // Aceleraciones y amortiguación que se aplican en cada subpaso.
        FVector3 LinearAcceleration;
        FVector3 AngularAcceleration;
        float LinearDamping = 0.0f;
        float AngularDamping = 0.0f;
        // Movimiento desde el principio del paso.
        FVector3 DeltaPosition;
        FQuat DeltaRotation;
        bool bMoves = false;
    };

    // Un manifold con la memoria del paso anterior.
    struct FPersistentContact
    {
        FContactManifold Manifold;
        // Posición de cada punto en el espacio de A: identifica al mismo punto en el paso siguiente.
        std::array<FVector3, FContactManifold::MaxPoints> LocalPoints;
        std::array<float, FContactManifold::MaxPoints> NormalImpulses{};
        std::array<FVector3, FContactManifold::MaxPoints> FrictionImpulses{};
        // Resultado del último paso, para los eventos.
        float MaxNormalImpulse = 0.0f;
        float ApproachSpeed = 0.0f;
        int32 StrongestPoint = 0;
    };

    struct FContactMaterial
    {
        float Friction = 0.0f;
        float Restitution = 0.0f;
        // Radios de las formas redondas (esfera y cápsula). Al rodar, el punto que toca el suelo cambia pero
        // sigue estando justo debajo: lo que gira con el cuerpo es el núcleo, no el punto de contacto.
        float RadiusA = 0.0f;
        float RadiusB = 0.0f;
    };

    class FContactSolver
    {
    public:
        static constexpr int32 SubstepCount = 4;

        // Los contactos deben seguir en su sitio hasta que termine Solve.
        void Clear() { Constraints.clear(); }
        void Add(FPersistentContact& Contact, int32 BodyA, int32 BodyB, const FContactMaterial& Material);
        // Avanza velocidades y posiciones (DeltaPosition y DeltaRotation) y guarda los impulsos.
        void Solve(std::span<FSolverBody> Bodies, float DeltaSeconds);

    private:
        struct FPoint
        {
            FVector3 ArmA;
            FVector3 ArmB;
            FVector3 CoreArmA;
            FVector3 CoreArmB;
            float Separation = 0.0f;
            float NormalMass = 0.0f;
            std::array<float, 2> TangentMass{};
            float NormalImpulse = 0.0f;
            std::array<float, 2> TangentImpulse{};
            float MaxNormalImpulse = 0.0f;
            float NormalSpeed = 0.0f; // Antes de resolver; negativa si se acercan.
        };
        struct FConstraint
        {
            FPersistentContact* Contact = nullptr;
            int32 BodyA = 0;
            int32 BodyB = 0;
            FContactMaterial Material;
            FVector3 Normal;
            std::array<FVector3, 2> Tangents;
            std::array<FPoint, FContactManifold::MaxPoints> Points;
            int32 PointCount = 0;
            bool bAgainstFixed = false;
        };

        void Prepare(std::span<const FSolverBody> Bodies);
        void WarmStart(std::span<FSolverBody> Bodies);
        void SolveVelocities(std::span<FSolverBody> Bodies, float Step, bool bUseBias);
        void ApplyRestitution(std::span<FSolverBody> Bodies);
        void Store();

        TArray<FConstraint> Constraints;
    };
}
