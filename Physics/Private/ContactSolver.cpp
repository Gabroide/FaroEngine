// ContactSolver.cpp — ver ContactSolver.h.
#include "ContactSolver.h"

#include <algorithm>

#include "PhysicsMath.h"

namespace Faro::Physics
{
    namespace
    {
        // Rigidez del muelle de contacto. Más alta corrige antes, pero con pasos de 1/240 s no puede
        // pasar de unos 60 Hz sin vibrar.
        constexpr float ContactHertz = 30.0f;
        constexpr float ContactDampingRatio = 10.0f;
        // Velocidad máxima (cm/s) a la que se separan dos cuerpos hundidos: sin tope, saldrían disparados.
        constexpr float MaxPushSpeed = 300.0f;
        // Por debajo de esta velocidad (cm/s) no hay rebote; si no, nada llegaría a pararse.
        constexpr float RestitutionThreshold = 100.0f;
        // Radianes por segundo. Con más, un subpaso giraría tanto que el contacto dejaría de tener sentido.
        constexpr float MaxAngularSpeed = 100.0f;

        struct FSoftness
        {
            float BiasRate = 0.0f;
            float MassScale = 1.0f;
            float ImpulseScale = 0.0f;
        };

        FSoftness MakeSoftness(float Hertz, float DampingRatio, float Step)
        {
            const float Omega = FMath::TwoPi * Hertz;
            const float A1 = 2.0f * DampingRatio + Step * Omega;
            const float A2 = Step * Omega * A1;
            const float A3 = 1.0f / (1.0f + A2);
            return {Omega / A1, A2 * A3, A3};
        }

        FVector3 GetRelativeVelocity(const FSolverBody& A, const FSolverBody& B, const FVector3& ArmA, const FVector3& ArmB)
        {
            return B.LinearVelocity + FVector3::Cross(B.AngularVelocity, ArmB) - A.LinearVelocity -
                   FVector3::Cross(A.AngularVelocity, ArmA);
        }

        void ApplyImpulse(FSolverBody& A, FSolverBody& B, const FVector3& ArmA, const FVector3& ArmB, const FVector3& Impulse)
        {
            A.LinearVelocity -= Impulse * A.InverseMass;
            A.AngularVelocity -= A.InverseInertia * FVector3::Cross(ArmA, Impulse);
            B.LinearVelocity += Impulse * B.InverseMass;
            B.AngularVelocity += B.InverseInertia * FVector3::Cross(ArmB, Impulse);
        }

        // Masa que "ve" un impulso en una dirección: cuánto impulso hace falta para cambiar 1 cm/s.
        float GetEffectiveMass(const FSolverBody& A, const FSolverBody& B, const FVector3& ArmA, const FVector3& ArmB, const FVector3& Axis)
        {
            const FVector3 TurnA = FVector3::Cross(ArmA, Axis);
            const FVector3 TurnB = FVector3::Cross(ArmB, Axis);
            const float Inverse = A.InverseMass + B.InverseMass + FVector3::Dot(TurnA, A.InverseInertia * TurnA) +
                                  FVector3::Dot(TurnB, B.InverseInertia * TurnB);
            return Inverse > 0.0f ? 1.0f / Inverse : 0.0f;
        }

        FQuat IntegrateRotation(const FQuat& Q, const FVector3& AngularVelocity, float Step)
        {
            const FVector3 Half = AngularVelocity * (0.5f * Step);
            const FQuat Spin = FQuat(Half.X, Half.Y, Half.Z, 0.0f) * Q;
            return FQuat(Q.X + Spin.X, Q.Y + Spin.Y, Q.Z + Spin.Z, Q.W + Spin.W).GetNormalized();
        }

        void IntegrateVelocity(FSolverBody& Body, float Step)
        {
            if (Body.InverseMass <= 0.0f)
            {
                return;
            }
            // Amortiguación implícita: por grande que sea el coeficiente, nunca invierte la velocidad.
            Body.LinearVelocity = (Body.LinearVelocity + Body.LinearAcceleration * Step) / (1.0f + Step * Body.LinearDamping);
            Body.AngularVelocity = (Body.AngularVelocity + Body.AngularAcceleration * Step) / (1.0f + Step * Body.AngularDamping);
            const float Speed = Body.AngularVelocity.Length();
            if (Speed > MaxAngularSpeed)
            {
                Body.AngularVelocity *= MaxAngularSpeed / Speed;
            }
        }

        void IntegratePosition(FSolverBody& Body, float Step)
        {
            if (Body.bMoves)
            {
                Body.DeltaPosition += Body.LinearVelocity * Step;
                Body.DeltaRotation = IntegrateRotation(Body.DeltaRotation, Body.AngularVelocity, Step);
            }
        }
    }

    void FContactSolver::Add(FPersistentContact& Contact, int32 BodyA, int32 BodyB, const FContactMaterial& Material)
    {
        FConstraint& Constraint = Constraints.emplace_back();
        Constraint.Contact = &Contact;
        Constraint.BodyA = BodyA;
        Constraint.BodyB = BodyB;
        Constraint.Material = Material;
        Constraint.Normal = Contact.Manifold.Normal;
        Constraint.PointCount = Contact.Manifold.PointCount;
    }

    void FContactSolver::Prepare(std::span<const FSolverBody> Bodies)
    {
        for (FConstraint& Constraint : Constraints)
        {
            const FSolverBody& A = Bodies[static_cast<size_t>(Constraint.BodyA)];
            const FSolverBody& B = Bodies[static_cast<size_t>(Constraint.BodyB)];
            Constraint.bAgainstFixed = A.InverseMass == 0.0f || B.InverseMass == 0.0f;
            const FVector3 TangentX = AnyPerpendicular(FVec3d(Constraint.Normal)).ToFloat();
            Constraint.Tangents = {TangentX, FVector3::Cross(Constraint.Normal, TangentX)};
            for (int32 Index = 0; Index < Constraint.PointCount; ++Index)
            {
                const size_t Slot = static_cast<size_t>(Index);
                const FContactPoint& Source = Constraint.Contact->Manifold.Points[Slot];
                FPoint& Point = Constraint.Points[Slot];
                // El impulso se aplica en el punto medio: así las dos partes comparten la recta de acción
                // y el momento angular se conserva.
                const FVector3 Middle = (Source.PointOnA + Source.PointOnB) * 0.5f;
                Point.ArmA = Middle - A.CenterOfMass;
                Point.ArmB = Middle - B.CenterOfMass;
                Point.CoreArmA = Point.ArmA - Constraint.Normal * Constraint.Material.RadiusA;
                Point.CoreArmB = Point.ArmB + Constraint.Normal * Constraint.Material.RadiusB;
                Point.Separation = Source.Separation;
                Point.NormalMass = GetEffectiveMass(A, B, Point.ArmA, Point.ArmB, Constraint.Normal);
                Point.NormalSpeed = FVector3::Dot(GetRelativeVelocity(A, B, Point.ArmA, Point.ArmB), Constraint.Normal);
                Point.NormalImpulse = Constraint.Contact->NormalImpulses[Slot];
                for (size_t Axis = 0; Axis < 2; ++Axis)
                {
                    Point.TangentMass[Axis] = GetEffectiveMass(A, B, Point.ArmA, Point.ArmB, Constraint.Tangents[Axis]);
                    Point.TangentImpulse[Axis] =
                        FVector3::Dot(Constraint.Contact->FrictionImpulses[Slot], Constraint.Tangents[Axis]);
                }
            }
        }
    }

    void FContactSolver::WarmStart(std::span<FSolverBody> Bodies)
    {
        for (const FConstraint& Constraint : Constraints)
        {
            FSolverBody& A = Bodies[static_cast<size_t>(Constraint.BodyA)];
            FSolverBody& B = Bodies[static_cast<size_t>(Constraint.BodyB)];
            for (int32 Index = 0; Index < Constraint.PointCount; ++Index)
            {
                const FPoint& Point = Constraint.Points[static_cast<size_t>(Index)];
                ApplyImpulse(A, B, Point.ArmA, Point.ArmB,
                             Constraint.Normal * Point.NormalImpulse + Constraint.Tangents[0] * Point.TangentImpulse[0] +
                                 Constraint.Tangents[1] * Point.TangentImpulse[1]);
            }
        }
    }

    void FContactSolver::SolveVelocities(std::span<FSolverBody> Bodies, float Step, bool bUseBias)
    {
        const FSoftness Soft = MakeSoftness(ContactHertz, ContactDampingRatio, Step);
        // Contra algo fijo se puede ser más rígido: solo cede un lado.
        const FSoftness Stiff = MakeSoftness(2.0f * ContactHertz, ContactDampingRatio, Step);
        for (FConstraint& Constraint : Constraints)
        {
            FSolverBody& A = Bodies[static_cast<size_t>(Constraint.BodyA)];
            FSolverBody& B = Bodies[static_cast<size_t>(Constraint.BodyB)];
            const FVector3 Shift = B.DeltaPosition - A.DeltaPosition;
            const FSoftness& Spring = Constraint.bAgainstFixed ? Stiff : Soft;
            for (int32 Index = 0; Index < Constraint.PointCount; ++Index)
            {
                FPoint& Point = Constraint.Points[static_cast<size_t>(Index)];
                // Separación actual: la inicial más lo que se ha movido cada punto.
                const FVector3 MovedA = A.DeltaRotation.RotateVector(Point.CoreArmA) - Point.CoreArmA;
                const FVector3 MovedB = B.DeltaRotation.RotateVector(Point.CoreArmB) - Point.CoreArmB;
                const float Separation = Point.Separation + FVector3::Dot(Shift + MovedB - MovedA, Constraint.Normal);
                float Bias = 0.0f;
                FSoftness Softness;
                if (Separation > 0.0f)
                {
                    // Aún no se tocan: solo se frena lo justo para no pasarse en este subpaso.
                    Bias = Separation / Step;
                }
                else if (bUseBias)
                {
                    Bias = FMath::Max(Spring.BiasRate * Separation, -MaxPushSpeed);
                    Softness = Spring;
                }
                const float Speed = FVector3::Dot(GetRelativeVelocity(A, B, Point.ArmA, Point.ArmB), Constraint.Normal);
                const float Wanted = Point.NormalImpulse - Point.NormalMass * Softness.MassScale * (Speed + Bias) -
                                     Softness.ImpulseScale * Point.NormalImpulse;
                // Se limita el TOTAL y no cada corrección: una pasada puede devolver parte de lo que otra dio
                // de más, pero un contacto nunca tira de los cuerpos.
                const float Total = FMath::Max(Wanted, 0.0f);
                ApplyImpulse(A, B, Point.ArmA, Point.ArmB, Constraint.Normal * (Total - Point.NormalImpulse));
                Point.NormalImpulse = Total;
                Point.MaxNormalImpulse = FMath::Max(Point.MaxNormalImpulse, Total);
            }
            // Fricción de Coulomb: como mucho, el coeficiente por la fuerza que aprieta.
            for (int32 Index = 0; Index < Constraint.PointCount; ++Index)
            {
                FPoint& Point = Constraint.Points[static_cast<size_t>(Index)];
                const FVector3 Slide = GetRelativeVelocity(A, B, Point.ArmA, Point.ArmB);
                std::array<float, 2> Total;
                for (size_t Axis = 0; Axis < 2; ++Axis)
                {
                    Total[Axis] = Point.TangentImpulse[Axis] - Point.TangentMass[Axis] * FVector3::Dot(Slide, Constraint.Tangents[Axis]);
                }
                const float Limit = Constraint.Material.Friction * Point.NormalImpulse;
                const float Size = FMath::Sqrt(Total[0] * Total[0] + Total[1] * Total[1]);
                const float Scale = Size > Limit ? Limit / Size : 1.0f;
                Total = {Total[0] * Scale, Total[1] * Scale};
                ApplyImpulse(A, B, Point.ArmA, Point.ArmB,
                             Constraint.Tangents[0] * (Total[0] - Point.TangentImpulse[0]) +
                                 Constraint.Tangents[1] * (Total[1] - Point.TangentImpulse[1]));
                Point.TangentImpulse = Total;
            }
        }
    }

    void FContactSolver::ApplyRestitution(std::span<FSolverBody> Bodies)
    {
        for (FConstraint& Constraint : Constraints)
        {
            if (Constraint.Material.Restitution <= 0.0f)
            {
                continue;
            }
            FSolverBody& A = Bodies[static_cast<size_t>(Constraint.BodyA)];
            FSolverBody& B = Bodies[static_cast<size_t>(Constraint.BodyB)];
            for (int32 Index = 0; Index < Constraint.PointCount; ++Index)
            {
                FPoint& Point = Constraint.Points[static_cast<size_t>(Index)];
                if (Point.NormalSpeed > -RestitutionThreshold || Point.MaxNormalImpulse <= 0.0f)
                {
                    continue;
                }
                const float Speed = FVector3::Dot(GetRelativeVelocity(A, B, Point.ArmA, Point.ArmB), Constraint.Normal);
                const float Wanted =
                    Point.NormalImpulse - Point.NormalMass * (Speed + Constraint.Material.Restitution * Point.NormalSpeed);
                const float Total = FMath::Max(Wanted, 0.0f);
                ApplyImpulse(A, B, Point.ArmA, Point.ArmB, Constraint.Normal * (Total - Point.NormalImpulse));
                Point.NormalImpulse = Total;
                Point.MaxNormalImpulse = FMath::Max(Point.MaxNormalImpulse, Total);
            }
        }
    }

    void FContactSolver::Store()
    {
        for (const FConstraint& Constraint : Constraints)
        {
            FPersistentContact& Contact = *Constraint.Contact;
            Contact.MaxNormalImpulse = 0.0f;
            for (int32 Index = 0; Index < Constraint.PointCount; ++Index)
            {
                const size_t Slot = static_cast<size_t>(Index);
                const FPoint& Point = Constraint.Points[Slot];
                Contact.NormalImpulses[Slot] = Point.NormalImpulse;
                Contact.FrictionImpulses[Slot] =
                    Constraint.Tangents[0] * Point.TangentImpulse[0] + Constraint.Tangents[1] * Point.TangentImpulse[1];
                if (Point.MaxNormalImpulse > Contact.MaxNormalImpulse)
                {
                    Contact.MaxNormalImpulse = Point.MaxNormalImpulse;
                    Contact.ApproachSpeed = FMath::Max(-Point.NormalSpeed, 0.0f);
                    Contact.StrongestPoint = Index;
                }
            }
        }
    }

    void FContactSolver::Solve(std::span<FSolverBody> Bodies, float DeltaSeconds)
    {
        const float Step = DeltaSeconds / static_cast<float>(SubstepCount);
        Prepare(Bodies);
        for (int32 Substep = 0; Substep < SubstepCount; ++Substep)
        {
            for (FSolverBody& Body : Bodies)
            {
                IntegrateVelocity(Body, Step);
            }
            WarmStart(Bodies);
            SolveVelocities(Bodies, Step, true);
            for (FSolverBody& Body : Bodies)
            {
                IntegratePosition(Body, Step);
            }
            SolveVelocities(Bodies, Step, false);
        }
        ApplyRestitution(Bodies);
        Store();
    }
}
