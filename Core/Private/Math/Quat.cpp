// Quat.cpp — ver Quat.h. Las conversiones con FRotator siguen las fórmulas de Unreal, para que
// los ángulos que vea el usuario signifiquen lo mismo que en ese motor.
#include "Math/Quat.h"

namespace Faro
{
    FQuat::FQuat(const FVector3& Axis, float AngleRadians) noexcept
    {
        float HalfSin = 0.0f;
        float HalfCos = 1.0f;
        FMath::SinCos(&HalfSin, &HalfCos, 0.5f * AngleRadians);
        X = Axis.X * HalfSin;
        Y = Axis.Y * HalfSin;
        Z = Axis.Z * HalfSin;
        W = HalfCos;
    }

    FQuat FQuat::MakeFromRotator(const FRotator& R) noexcept
    {
        // fmod antes de convertir: con ángulos enormes (miles de vueltas) se pierde menos precisión.
        constexpr float HalfDegreesToRadians = FMath::Pi / 360.0f;
        float SP = 0.0f, CP = 0.0f, SY = 0.0f, CY = 0.0f, SR = 0.0f, CR = 0.0f;
        FMath::SinCos(&SP, &CP, FMath::Fmod(R.Pitch, 360.0f) * HalfDegreesToRadians);
        FMath::SinCos(&SY, &CY, FMath::Fmod(R.Yaw, 360.0f) * HalfDegreesToRadians);
        FMath::SinCos(&SR, &CR, FMath::Fmod(R.Roll, 360.0f) * HalfDegreesToRadians);

        return {CR * SP * SY - SR * CP * CY,
                -CR * SP * CY - SR * CP * SY,
                CR * CP * SY - SR * SP * CY,
                CR * CP * CY + SR * SP * SY};
    }

    FRotator FQuat::Rotator() const noexcept
    {
        // Cerca de Pitch = ±90° (mirar recto arriba o abajo) Yaw y Roll giran sobre el mismo eje
        // y no se pueden separar (bloqueo de cardán). En ese caso fijamos Pitch a ±90 y
        // atribuimos el giro restante a Roll.
        const float SingularityTest = Z * X - W * Y;
        const float YawY = 2.0f * (W * Z + X * Y);
        const float YawX = 1.0f - 2.0f * (Y * Y + Z * Z);
        constexpr float SingularityThreshold = 0.4999995f;

        FRotator Result;
        if (SingularityTest < -SingularityThreshold)
        {
            Result.Pitch = -90.0f;
            Result.Yaw = FMath::RadiansToDegrees(FMath::Atan2(YawY, YawX));
            Result.Roll = FMath::UnwindDegrees(-Result.Yaw - FMath::RadiansToDegrees(2.0f * FMath::Atan2(X, W)));
        }
        else if (SingularityTest > SingularityThreshold)
        {
            Result.Pitch = 90.0f;
            Result.Yaw = FMath::RadiansToDegrees(FMath::Atan2(YawY, YawX));
            Result.Roll = FMath::UnwindDegrees(Result.Yaw - FMath::RadiansToDegrees(2.0f * FMath::Atan2(X, W)));
        }
        else
        {
            Result.Pitch = FMath::RadiansToDegrees(FMath::Asin(2.0f * SingularityTest));
            Result.Yaw = FMath::RadiansToDegrees(FMath::Atan2(YawY, YawX));
            Result.Roll = FMath::RadiansToDegrees(FMath::Atan2(-2.0f * (W * X + Y * Z), 1.0f - 2.0f * (X * X + Y * Y)));
        }
        return Result;
    }

    FVector3 FQuat::RotateVector(const FVector3& V) const noexcept
    {
        // Forma optimizada de Q·V·Q⁻¹ (dos productos vectoriales en lugar de dos productos de
        // cuaterniones): V' = V + W·T + Q×T, con T = 2·(Q×V).
        const FVector3 Q(X, Y, Z);
        const FVector3 T = FVector3::Cross(Q, V) * 2.0f;
        return V + T * W + FVector3::Cross(Q, T);
    }

    FQuat FQuat::GetNormalized(float Tolerance) const noexcept
    {
        const float SquaredSize = Dot(*this, *this);
        if (SquaredSize <= Tolerance)
        {
            return Identity;
        }
        const float Scale = FMath::InvSqrt(SquaredSize);
        return {X * Scale, Y * Scale, Z * Scale, W * Scale};
    }

    float FQuat::AngularDistance(const FQuat& A, const FQuat& B) noexcept
    {
        const float InnerProduct = FMath::Abs(Dot(A, B));
        return 2.0f * FMath::Acos(InnerProduct);
    }

    FQuat FQuat::Slerp(const FQuat& A, const FQuat& B, float Alpha) noexcept
    {
        // Si el producto escalar es negativo, B está "al otro lado": usamos -B (misma rotación)
        // para recorrer el camino corto y no dar la vuelta larga.
        float Cosine = Dot(A, B);
        const float Sign = Cosine < 0.0f ? -1.0f : 1.0f;
        Cosine *= Sign;

        float ScaleA = 1.0f - Alpha;
        float ScaleB = Alpha;
        // Con rotaciones casi iguales sin(Omega) ≈ 0: la interpolación lineal es igual de buena
        // y evita dividir por casi cero.
        if (Cosine < 0.9999f)
        {
            const float Omega = FMath::Acos(Cosine);
            const float InvSin = 1.0f / FMath::Sin(Omega);
            ScaleA = FMath::Sin((1.0f - Alpha) * Omega) * InvSin;
            ScaleB = FMath::Sin(Alpha * Omega) * InvSin;
        }
        ScaleB *= Sign;
        const FQuat Result(ScaleA * A.X + ScaleB * B.X, ScaleA * A.Y + ScaleB * B.Y, ScaleA * A.Z + ScaleB * B.Z,
                           ScaleA * A.W + ScaleB * B.W);
        return Result.GetNormalized();
    }
}
