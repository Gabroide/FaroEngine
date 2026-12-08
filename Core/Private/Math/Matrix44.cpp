// Matrix44.cpp — ver Matrix44.h.
#include "Math/Matrix44.h"

namespace Faro
{
    FMatrix44 FMatrix44::MakeTranslation(const FVector3& Translation) noexcept
    {
        FMatrix44 Result;
        Result.M[3][0] = Translation.X;
        Result.M[3][1] = Translation.Y;
        Result.M[3][2] = Translation.Z;
        return Result;
    }

    FMatrix44 FMatrix44::MakeScale(const FVector3& Scale) noexcept
    {
        FMatrix44 Result;
        Result.M[0][0] = Scale.X;
        Result.M[1][1] = Scale.Y;
        Result.M[2][2] = Scale.Z;
        return Result;
    }

    FMatrix44 FMatrix44::MakeRotation(const FQuat& Q) noexcept
    {
        return MakeScaleRotationTranslation(FVector3::One, Q, FVector3::Zero);
    }

    FMatrix44 FMatrix44::MakeScaleRotationTranslation(const FVector3& Scale, const FQuat& Q,
                                                      const FVector3& Translation) noexcept
    {
        // Matriz de rotación de un cuaternión unitario; cada fila (imagen de un eje) se
        // multiplica por la escala de ese eje, porque la escala se aplica antes que la rotación.
        const float X2 = Q.X + Q.X, Y2 = Q.Y + Q.Y, Z2 = Q.Z + Q.Z;
        const float XX = Q.X * X2, XY = Q.X * Y2, XZ = Q.X * Z2;
        const float YY = Q.Y * Y2, YZ = Q.Y * Z2, ZZ = Q.Z * Z2;
        const float WX = Q.W * X2, WY = Q.W * Y2, WZ = Q.W * Z2;

        FMatrix44 Result;
        Result.M[0][0] = (1.0f - (YY + ZZ)) * Scale.X;
        Result.M[0][1] = (XY + WZ) * Scale.X;
        Result.M[0][2] = (XZ - WY) * Scale.X;
        Result.M[0][3] = 0.0f;

        Result.M[1][0] = (XY - WZ) * Scale.Y;
        Result.M[1][1] = (1.0f - (XX + ZZ)) * Scale.Y;
        Result.M[1][2] = (YZ + WX) * Scale.Y;
        Result.M[1][3] = 0.0f;

        Result.M[2][0] = (XZ + WY) * Scale.Z;
        Result.M[2][1] = (YZ - WX) * Scale.Z;
        Result.M[2][2] = (1.0f - (XX + YY)) * Scale.Z;
        Result.M[2][3] = 0.0f;

        Result.M[3][0] = Translation.X;
        Result.M[3][1] = Translation.Y;
        Result.M[3][2] = Translation.Z;
        Result.M[3][3] = 1.0f;
        return Result;
    }

    FMatrix44 FMatrix44::operator*(const FMatrix44& Other) const noexcept
    {
        FMatrix44 Result;
        for (int32 Row = 0; Row < 4; ++Row)
        {
            for (int32 Column = 0; Column < 4; ++Column)
            {
                Result.M[Row][Column] = M[Row][0] * Other.M[0][Column] + M[Row][1] * Other.M[1][Column] +
                                        M[Row][2] * Other.M[2][Column] + M[Row][3] * Other.M[3][Column];
            }
        }
        return Result;
    }

    FVector4 FMatrix44::TransformVector4(const FVector4& V) const noexcept
    {
        return {V.X * M[0][0] + V.Y * M[1][0] + V.Z * M[2][0] + V.W * M[3][0],
                V.X * M[0][1] + V.Y * M[1][1] + V.Z * M[2][1] + V.W * M[3][1],
                V.X * M[0][2] + V.Y * M[1][2] + V.Z * M[2][2] + V.W * M[3][2],
                V.X * M[0][3] + V.Y * M[1][3] + V.Z * M[2][3] + V.W * M[3][3]};
    }

    FMatrix44 FMatrix44::GetTransposed() const noexcept
    {
        FMatrix44 Result;
        for (int32 Row = 0; Row < 4; ++Row)
        {
            for (int32 Column = 0; Column < 4; ++Column)
            {
                Result.M[Row][Column] = M[Column][Row];
            }
        }
        return Result;
    }

    namespace
    {
        // Los 12 menores 2x2 de las dos mitades de la matriz. Con ellos salen el determinante y
        // la adjunta sin repetir multiplicaciones (método de Laplace por bloques).
        struct FMinors
        {
            float S0, S1, S2, S3, S4, S5, C0, C1, C2, C3, C4, C5;
        };

        FMinors ComputeMinors(const float (&M)[4][4])
        {
            FMinors R{};
            R.S0 = M[0][0] * M[1][1] - M[1][0] * M[0][1];
            R.S1 = M[0][0] * M[1][2] - M[1][0] * M[0][2];
            R.S2 = M[0][0] * M[1][3] - M[1][0] * M[0][3];
            R.S3 = M[0][1] * M[1][2] - M[1][1] * M[0][2];
            R.S4 = M[0][1] * M[1][3] - M[1][1] * M[0][3];
            R.S5 = M[0][2] * M[1][3] - M[1][2] * M[0][3];
            R.C5 = M[2][2] * M[3][3] - M[3][2] * M[2][3];
            R.C4 = M[2][1] * M[3][3] - M[3][1] * M[2][3];
            R.C3 = M[2][1] * M[3][2] - M[3][1] * M[2][2];
            R.C2 = M[2][0] * M[3][3] - M[3][0] * M[2][3];
            R.C1 = M[2][0] * M[3][2] - M[3][0] * M[2][2];
            R.C0 = M[2][0] * M[3][1] - M[3][0] * M[2][1];
            return R;
        }

        float DeterminantFromMinors(const FMinors& R)
        {
            return R.S0 * R.C5 - R.S1 * R.C4 + R.S2 * R.C3 + R.S3 * R.C2 - R.S4 * R.C1 + R.S5 * R.C0;
        }
    }

    float FMatrix44::Determinant() const noexcept
    {
        return DeterminantFromMinors(ComputeMinors(M));
    }

    FMatrix44 FMatrix44::Inverse(bool* bOutSuccess) const noexcept
    {
        const FMinors R = ComputeMinors(M);
        const float Det = DeterminantFromMinors(R);
        if (FMath::Abs(Det) <= FMath::SmallNumber)
        {
            if (bOutSuccess != nullptr)
            {
                *bOutSuccess = false;
            }
            return Identity;
        }
        const float InvDet = 1.0f / Det;

        FMatrix44 Inv;
        Inv.M[0][0] = (M[1][1] * R.C5 - M[1][2] * R.C4 + M[1][3] * R.C3) * InvDet;
        Inv.M[0][1] = (-M[0][1] * R.C5 + M[0][2] * R.C4 - M[0][3] * R.C3) * InvDet;
        Inv.M[0][2] = (M[3][1] * R.S5 - M[3][2] * R.S4 + M[3][3] * R.S3) * InvDet;
        Inv.M[0][3] = (-M[2][1] * R.S5 + M[2][2] * R.S4 - M[2][3] * R.S3) * InvDet;

        Inv.M[1][0] = (-M[1][0] * R.C5 + M[1][2] * R.C2 - M[1][3] * R.C1) * InvDet;
        Inv.M[1][1] = (M[0][0] * R.C5 - M[0][2] * R.C2 + M[0][3] * R.C1) * InvDet;
        Inv.M[1][2] = (-M[3][0] * R.S5 + M[3][2] * R.S2 - M[3][3] * R.S1) * InvDet;
        Inv.M[1][3] = (M[2][0] * R.S5 - M[2][2] * R.S2 + M[2][3] * R.S1) * InvDet;

        Inv.M[2][0] = (M[1][0] * R.C4 - M[1][1] * R.C2 + M[1][3] * R.C0) * InvDet;
        Inv.M[2][1] = (-M[0][0] * R.C4 + M[0][1] * R.C2 - M[0][3] * R.C0) * InvDet;
        Inv.M[2][2] = (M[3][0] * R.S4 - M[3][1] * R.S2 + M[3][3] * R.S0) * InvDet;
        Inv.M[2][3] = (-M[2][0] * R.S4 + M[2][1] * R.S2 - M[2][3] * R.S0) * InvDet;

        Inv.M[3][0] = (-M[1][0] * R.C3 + M[1][1] * R.C1 - M[1][2] * R.C0) * InvDet;
        Inv.M[3][1] = (M[0][0] * R.C3 - M[0][1] * R.C1 + M[0][2] * R.C0) * InvDet;
        Inv.M[3][2] = (-M[3][0] * R.S3 + M[3][1] * R.S1 - M[3][2] * R.S0) * InvDet;
        Inv.M[3][3] = (M[2][0] * R.S3 - M[2][1] * R.S1 + M[2][2] * R.S0) * InvDet;

        if (bOutSuccess != nullptr)
        {
            *bOutSuccess = true;
        }
        return Inv;
    }

    bool FMatrix44::Equals(const FMatrix44& Other, float Tolerance) const noexcept
    {
        for (int32 Row = 0; Row < 4; ++Row)
        {
            for (int32 Column = 0; Column < 4; ++Column)
            {
                if (!FMath::IsNearlyEqual(M[Row][Column], Other.M[Row][Column], Tolerance))
                {
                    return false;
                }
            }
        }
        return true;
    }
}
