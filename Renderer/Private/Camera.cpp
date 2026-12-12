// Camera.cpp — matrices de cámara y control en órbita (ver Camera.h).
#include "Camera.h"

namespace Faro::Renderer
{
    namespace
    {
        constexpr float MaxPitch = 89.0f;

        [[nodiscard]] FVector3 ForwardFromAngles(float YawDegrees, float PitchDegrees) noexcept
        {
            const float Yaw = FMath::DegreesToRadians(YawDegrees);
            const float Pitch = FMath::DegreesToRadians(PitchDegrees);
            const float CosPitch = FMath::Cos(Pitch);
            return {CosPitch * FMath::Cos(Yaw), CosPitch * FMath::Sin(Yaw), FMath::Sin(Pitch)};
        }
    }

    FVector3 FCamera::GetForward() const noexcept { return ForwardFromAngles(Yaw, FMath::Clamp(Pitch, -MaxPitch, MaxPitch)); }

    FVector3 FCamera::GetRight() const noexcept
    {
        // En mano izquierda con Z arriba, derecha = Arriba × Delante (Z × X = Y).
        return FVector3::Cross({0, 0, 1}, GetForward()).GetSafeNormal();
    }

    FVector3 FCamera::GetUp() const noexcept { return FVector3::Cross(GetForward(), GetRight()); }

    FMatrix44 FCamera::MakeLookTo(const FVector3& Position, const FVector3& Forward) noexcept
    {
        const FVector3 F = Forward.GetSafeNormal();
        FVector3 R = FVector3::Cross({0, 0, 1}, F).GetSafeNormal();
        if (R.IsNearlyZero())
        {
            R = {0, 1, 0}; // mirando justo arriba o abajo: cualquier derecha horizontal vale
        }
        const FVector3 U = FVector3::Cross(F, R);
        // Con vectores fila, las COLUMNAS de la rotación son los ejes de la cámara: el producto
        // V · M da (V·R, V·U, V·F), es decir, x derecha, y arriba, z profundidad.
        const FMatrix44 Rotation({R.X, U.X, F.X, 0}, {R.Y, U.Y, F.Y, 0}, {R.Z, U.Z, F.Z, 0}, {0, 0, 0, 1});
        return FMatrix44::MakeTranslation(Position * -1.0f) * Rotation;
    }

    FMatrix44 FCamera::MakePerspective(float FovYDegrees, float Aspect, float NearZ, float FarZ) noexcept
    {
        // Mano izquierda, profundidad 0..1 (igual que XMMatrixPerspectiveFovLH y FDemoScene).
        const float H = 1.0f / FMath::Tan(FMath::DegreesToRadians(FovYDegrees) * 0.5f);
        const float W = H / (Aspect > 0.0f ? Aspect : 1.0f);
        const float Q = FarZ / (FarZ - NearZ);
        return FMatrix44({W, 0, 0, 0}, {0, H, 0, 0}, {0, 0, Q, 1}, {0, 0, -Q * NearZ, 0});
    }

    FMatrix44 FCamera::MakeOrthographic(float Width, float Height, float NearZ, float FarZ) noexcept
    {
        // Sin división por la profundidad: el tamaño aparente no cambia con la distancia, útil para
        // medir y alinear (vistas de planta, alzado y perfil).
        const float Range = 1.0f / (FarZ - NearZ);
        return FMatrix44({2.0f / Width, 0, 0, 0}, {0, 2.0f / Height, 0, 0}, {0, 0, Range, 0}, {0, 0, -NearZ * Range, 1});
    }

    FMatrix44 FCamera::GetViewMatrix() const noexcept { return MakeLookTo(Position, GetForward()); }

    FMatrix44 FCamera::GetProjectionMatrix(float Aspect) const noexcept
    {
        if (Projection == ECameraProjection::Orthographic)
        {
            const float SafeAspect = Aspect > 0.0f ? Aspect : 1.0f;
            return MakeOrthographic(OrthoHeight * SafeAspect, OrthoHeight, NearZ, FarZ);
        }
        return MakePerspective(FieldOfViewY, Aspect, NearZ, FarZ);
    }

    void FCamera::LookAt(const FVector3& Target) noexcept
    {
        const FVector3 Direction = (Target - Position).GetSafeNormal();
        if (Direction.IsNearlyZero())
        {
            return;
        }
        Yaw = FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));
        Pitch = FMath::RadiansToDegrees(FMath::Asin(Direction.Z));
    }

    // ------------------------------------------------------------------ FOrbitCamera
    void FOrbitCamera::Orbit(float DeltaYawDegrees, float DeltaPitchDegrees) noexcept
    {
        Yaw = FMath::UnwindDegrees(Yaw + DeltaYawDegrees);
        Pitch = FMath::Clamp(Pitch + DeltaPitchDegrees, -MaxPitch, MaxPitch);
    }

    void FOrbitCamera::Zoom(float Factor) noexcept
    {
        if (Factor > 0.0f)
        {
            Distance = FMath::Clamp(Distance * Factor, MinDistance, MaxDistance);
        }
    }

    void FOrbitCamera::Frame(const FVector3& Center, float Radius, float FovYDegrees) noexcept
    {
        Target = Center;
        const float SafeRadius = Radius > FMath::KindaSmallNumber ? Radius : 1.0f;
        // La esfera cabe si sen(fov/2) = radio / distancia; un 10 % de margen alrededor.
        const float HalfFov = FMath::DegreesToRadians(FMath::Clamp(FovYDegrees, 10.0f, 170.0f)) * 0.5f;
        Distance = SafeRadius / FMath::Sin(HalfFov) * 1.1f;
        MinDistance = SafeRadius * 0.05f;
        MaxDistance = SafeRadius * 100.0f;
    }

    void FOrbitCamera::Apply(FCamera& Camera) const noexcept
    {
        // Pitch de la órbita = elevación de la cámara sobre el objetivo; por eso la cámara mira
        // hacia abajo con el ángulo contrario.
        Camera.Yaw = Yaw;
        Camera.Pitch = -Pitch;
        Camera.Position = Target - Camera.GetForward() * Distance;
        // Planos proporcionales a la distancia: precisión de profundidad aceptable a cualquier escala.
        Camera.NearZ = FMath::Max(Distance * 0.01f, 0.01f);
        Camera.FarZ = Distance * 20.0f;
        // Alto ortográfico equivalente a lo que la perspectiva ve a la distancia del objetivo: al
        // cambiar de proyección, el objeto conserva más o menos su tamaño en pantalla.
        Camera.OrthoHeight = 2.0f * Distance * FMath::Tan(FMath::DegreesToRadians(Camera.FieldOfViewY) * 0.5f);
    }

    FViewPresetPose GetViewPresetPose(EViewPreset Preset) noexcept
    {
        switch (Preset)
        {
        // Elevación máxima (89, no 90): justo encima la dirección "derecha" de la cámara no
        // estaría definida. Con yaw 0 la cámara mira ligeramente hacia +X: +X queda arriba en la
        // pantalla e +Y a la derecha, como un plano.
        case EViewPreset::Top:
            return {0.0f, MaxPitch, ECameraProjection::Orthographic};
        case EViewPreset::Front:
            return {180.0f, 0.0f, ECameraProjection::Orthographic};
        // Cámara en +Y: Objetivo - Delante(yaw) · distancia, con Delante(-90) = -Y.
        case EViewPreset::Side:
            return {-90.0f, 0.0f, ECameraProjection::Orthographic};
        // Las opuestas (06B): desde abajo, desde detrás (-X) y desde la izquierda (-Y).
        case EViewPreset::Bottom:
            return {0.0f, -MaxPitch, ECameraProjection::Orthographic};
        case EViewPreset::Back:
            return {0.0f, 0.0f, ECameraProjection::Orthographic};
        case EViewPreset::LeftSide:
            return {90.0f, 0.0f, ECameraProjection::Orthographic};
        case EViewPreset::Perspective:
        case EViewPreset::Free:
        default:
            return {200.0f, 15.0f, ECameraProjection::Perspective};
        }
    }

    EViewPreset DetectViewPreset(const FOrbitCamera& Orbit, ECameraProjection Projection) noexcept
    {
        constexpr EViewPreset Candidates[] = {EViewPreset::Perspective, EViewPreset::Top, EViewPreset::Front, EViewPreset::Side,
                                               EViewPreset::Bottom, EViewPreset::Back, EViewPreset::LeftSide};
        for (const EViewPreset Candidate : Candidates)
        {
            const FViewPresetPose Pose = GetViewPresetPose(Candidate);
            if (Pose.Projection == Projection && FMath::Abs(FMath::UnwindDegrees(Orbit.Yaw - Pose.Yaw)) < 0.01f &&
                FMath::Abs(Orbit.Pitch - Pose.Pitch) < 0.01f)
            {
                return Candidate;
            }
        }
        return EViewPreset::Free;
    }
}
