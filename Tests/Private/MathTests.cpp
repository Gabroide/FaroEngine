// MathTests.cpp — pruebas del módulo de matemáticas de Core.
//
// Además de comprobar fórmulas, estas pruebas FIJAN LAS CONVENCIONES del motor (Z arriba,
// Yaw positivo gira de X hacia Y, A * B aplica primero B en cuaterniones...). Si alguien las
// cambia sin querer, fallan aquí y no en un bug visual difícil de rastrear semanas después.
#include <cstddef>

#include "Math/FaroMath.h"
#include "TestFramework.h"

using namespace Faro;

// --- FMath ---------------------------------------------------------------------------------

FARO_TEST(Math, ScalarHelpers)
{
    FARO_EXPECT(FMath::Clamp(5, 0, 3) == 3);
    FARO_EXPECT(FMath::Clamp(-1, 0, 3) == 0);
    FARO_EXPECT_NEAR(FMath::Lerp(10.0f, 20.0f, 0.25f), 12.5f);
    FARO_EXPECT_NEAR(FMath::DegreesToRadians(180.0f), FMath::Pi);
    FARO_EXPECT_NEAR(FMath::RadiansToDegrees(FMath::HalfPi), 90.0f);
    FARO_EXPECT_NEAR(FMath::UnwindDegrees(270.0f), -90.0f);
    FARO_EXPECT_NEAR(FMath::UnwindDegrees(-190.0f), 170.0f);
    FARO_EXPECT_NEAR(FMath::UnwindDegrees(-180.0f), 180.0f);
    FARO_EXPECT_NEAR(FMath::UnwindDegrees(720.0f + 45.0f), 45.0f);
    // Asin fuera de rango por redondeo no debe dar NaN.
    FARO_EXPECT_NEAR(FMath::Asin(1.0000001f), FMath::HalfPi);
}

// --- Vectores ------------------------------------------------------------------------------

FARO_TEST(Math, Vector2Basics)
{
    const FVector2 A(3.0f, 4.0f);
    FARO_EXPECT_NEAR(A.Length(), 5.0f);
    FARO_EXPECT_NEAR(FVector2::Dot(A, FVector2(1.0f, 0.0f)), 3.0f);
    FARO_EXPECT_NEAR(FVector2::Cross(FVector2(1.0f, 0.0f), FVector2(0.0f, 1.0f)), 1.0f);
    FARO_EXPECT_NEAR(A.GetSafeNormal(), FVector2(0.6f, 0.8f));
    FARO_EXPECT_NEAR(FVector2::Zero.GetSafeNormal(), FVector2::Zero);
    FARO_EXPECT_NEAR(2.0f * A - A, A);
}

FARO_TEST(Math, Vector3Basics)
{
    // Ejes del motor: delante × derecha = arriba.
    FARO_EXPECT_NEAR(FVector3::Cross(FVector3::Forward, FVector3::Right), FVector3::Up);
    FARO_EXPECT_NEAR(FVector3::Cross(FVector3::Right, FVector3::Up), FVector3::Forward);
    FARO_EXPECT_NEAR(FVector3::Dot(FVector3(1.0f, 2.0f, 3.0f), FVector3(4.0f, -5.0f, 6.0f)), 12.0f);
    FARO_EXPECT_NEAR(FVector3(3.0f, 0.0f, 4.0f).Length(), 5.0f);
    FARO_EXPECT_NEAR(FVector3::Distance(FVector3(1.0f, 1.0f, 1.0f), FVector3(1.0f, 1.0f, 11.0f)), 10.0f);
    FARO_EXPECT_NEAR(FVector3(0.0f, 0.0f, 7.0f).GetSafeNormal(), FVector3::Up);
    FARO_EXPECT(FVector3::Zero.GetSafeNormal().IsNearlyZero());
    FARO_EXPECT(FVector3(1.0f, 2.0f, 2.0f).GetSafeNormal().IsNormalized());
    FARO_EXPECT_NEAR(FMath::Lerp(FVector3::Zero, FVector3(10.0f, 20.0f, 30.0f), 0.5f), FVector3(5.0f, 10.0f, 15.0f));
    FARO_EXPECT_NEAR(FVector3(2.0f, 3.0f, 4.0f) * FVector3(2.0f, 2.0f, 0.5f), FVector3(4.0f, 6.0f, 2.0f));
}

FARO_TEST(Math, Vector4Basics)
{
    const FVector4 Point(FVector3(1.0f, 2.0f, 3.0f), 1.0f);
    FARO_EXPECT_NEAR(Point.XYZ(), FVector3(1.0f, 2.0f, 3.0f));
    FARO_EXPECT_NEAR(FVector4::Dot(Point, FVector4(1.0f, 1.0f, 1.0f, 1.0f)), 7.0f);
    FARO_EXPECT_NEAR(Point * 2.0f - Point, Point);
}

// --- Rotaciones ----------------------------------------------------------------------------

FARO_TEST(Math, RotatorConventions)
{
    // Yaw +90: delante pasa a ser derecha (giro a la derecha visto desde arriba).
    FARO_EXPECT_NEAR(FRotator(0.0f, 90.0f, 0.0f).RotateVector(FVector3::Forward), FVector3::Right);
    // Pitch +90: delante pasa a ser arriba (mirar hacia arriba).
    FARO_EXPECT_NEAR(FRotator(90.0f, 0.0f, 0.0f).RotateVector(FVector3::Forward), FVector3::Up);
    // Roll +90: la derecha pasa a ser abajo (alabeo hacia la derecha, como un avión).
    FARO_EXPECT_NEAR(FRotator(0.0f, 0.0f, 90.0f).RotateVector(FVector3::Right), -FVector3::Up);
    // Vector() es la dirección hacia delante.
    FARO_EXPECT_NEAR(FRotator(0.0f, 180.0f, 0.0f).Vector(), -FVector3::Forward);
    FARO_EXPECT(FRotator(0.0f, 180.0f, 0.0f).Equals(FRotator(0.0f, -180.0f, 0.0f)));
    FARO_EXPECT(FRotator(0.0f, 350.0f, 0.0f).GetNormalized().Equals(FRotator(0.0f, -10.0f, 0.0f)));
}

FARO_TEST(Math, QuatRotatorRoundTrip)
{
    const FRotator Cases[] = {
        {30.0f, 45.0f, 60.0f}, {-10.0f, 170.0f, -120.0f}, {80.0f, -45.0f, 10.0f}, {-75.0f, 0.0f, 179.0f}, {0.0f, 0.0f, 0.0f},
    };
    for (const FRotator& Rotator : Cases)
    {
        FARO_EXPECT_NEAR(Rotator.Quaternion().Rotator(), Rotator, 1.e-3f);
        FARO_EXPECT(Rotator.Quaternion().IsNormalized());
    }
    // En la singularidad (Pitch 90) Yaw y Roll no se distinguen: comprobamos la rotación, no los ángulos.
    const FRotator Singular(90.0f, 30.0f, 0.0f);
    FARO_EXPECT_NEAR(Singular.Quaternion().Rotator().Quaternion(), Singular.Quaternion(), 1.e-3f);
}

FARO_TEST(Math, QuatAxisAngle)
{
    FARO_EXPECT_NEAR(FQuat(FVector3::Up, FMath::HalfPi), FRotator(0.0f, 90.0f, 0.0f).Quaternion());
    FARO_EXPECT_NEAR(FQuat(FVector3::Up, FMath::Pi).RotateVector(FVector3(1.0f, 2.0f, 3.0f)), FVector3(-1.0f, -2.0f, 3.0f));
    FARO_EXPECT_NEAR(FQuat::AngularDistance(FQuat::Identity, FQuat(FVector3::Right, 1.0f)), 1.0f);
}

FARO_TEST(Math, QuatComposition)
{
    const FQuat Yaw = FRotator(0.0f, 90.0f, 0.0f).Quaternion();
    const FQuat Pitch = FRotator(90.0f, 0.0f, 0.0f).Quaternion();
    // A * B aplica primero B y después A.
    const FVector3 V(1.0f, 2.0f, 3.0f);
    FARO_EXPECT_NEAR((Yaw * Pitch).RotateVector(V), Yaw.RotateVector(Pitch.RotateVector(V)));
    FARO_EXPECT_NEAR((Yaw * Pitch).RotateVector(FVector3::Right), -FVector3::Forward);
    // Un FRotator aplica Roll, luego Pitch y luego Yaw.
    FARO_EXPECT_NEAR(FRotator(90.0f, 90.0f, 0.0f).Quaternion(), Yaw * Pitch);

    const FQuat Q = FRotator(12.0f, 34.0f, 56.0f).Quaternion();
    FARO_EXPECT_NEAR(Q * Q.Inverse(), FQuat::Identity);
    FARO_EXPECT_NEAR(Q.UnrotateVector(Q.RotateVector(V)), V);
    FARO_EXPECT_NEAR(Q.GetAxisX(), Q.RotateVector(FVector3::Forward));
    FARO_EXPECT_NEAR(FQuat(0.0f, 0.0f, 2.0f, 0.0f).GetNormalized(), FQuat(0.0f, 0.0f, 1.0f, 0.0f));
}

FARO_TEST(Math, QuatSlerp)
{
    const FQuat Start = FQuat::Identity;
    const FQuat End = FRotator(0.0f, 90.0f, 0.0f).Quaternion();
    FARO_EXPECT_NEAR(FQuat::Slerp(Start, End, 0.0f), Start);
    FARO_EXPECT_NEAR(FQuat::Slerp(Start, End, 1.0f), End);
    FARO_EXPECT_NEAR(FQuat::Slerp(Start, End, 0.5f), FRotator(0.0f, 45.0f, 0.0f).Quaternion());
    // Con -End (misma rotación) debe tomar igualmente el camino corto.
    const FQuat NegatedEnd(-End.X, -End.Y, -End.Z, -End.W);
    FARO_EXPECT_NEAR(FQuat::Slerp(Start, NegatedEnd, 0.5f), FRotator(0.0f, 45.0f, 0.0f).Quaternion());
}

// --- Matrices ------------------------------------------------------------------------------

FARO_TEST(Math, MatrixMatchesQuat)
{
    const FQuat Q = FRotator(20.0f, -35.0f, 70.0f).Quaternion();
    const FMatrix44 M = FMatrix44::MakeRotation(Q);
    const FVector3 V(3.0f, -1.0f, 2.0f);
    FARO_EXPECT_NEAR(M.TransformVector(V), Q.RotateVector(V));
    // Convención de filas: la fila 0 es la imagen del eje X.
    FARO_EXPECT_NEAR(FVector3(M.M[0][0], M.M[0][1], M.M[0][2]), Q.GetAxisX());
    FARO_EXPECT_NEAR(M.Determinant(), 1.0f);
}

FARO_TEST(Math, MatrixProductOrder)
{
    const FMatrix44 Translate = FMatrix44::MakeTranslation(FVector3(10.0f, 0.0f, 0.0f));
    const FMatrix44 Rotate = FMatrix44::MakeRotation(FRotator(0.0f, 90.0f, 0.0f).Quaternion());
    // A * B aplica primero A y después B.
    FARO_EXPECT_NEAR((Rotate * Translate).TransformPosition(FVector3::Forward), FVector3(10.0f, 1.0f, 0.0f));
    FARO_EXPECT_NEAR((Translate * Rotate).TransformPosition(FVector3::Forward), FVector3(0.0f, 11.0f, 0.0f));
    // Las direcciones no se trasladan.
    FARO_EXPECT_NEAR(Translate.TransformVector(FVector3::Up), FVector3::Up);
    FARO_EXPECT_NEAR(Translate.GetOrigin(), FVector3(10.0f, 0.0f, 0.0f));
}

FARO_TEST(Math, MatrixInverse)
{
    const FMatrix44 M = FMatrix44::MakeScaleRotationTranslation(
        FVector3(2.0f, 3.0f, 4.0f), FRotator(10.0f, 20.0f, 30.0f).Quaternion(), FVector3(5.0f, -6.0f, 7.0f));
    bool bInverted = false;
    const FMatrix44 Inv = M.Inverse(&bInverted);
    FARO_EXPECT(bInverted);
    FARO_EXPECT_NEAR(M * Inv, FMatrix44::Identity, 1.e-4f);
    FARO_EXPECT_NEAR(Inv * M, FMatrix44::Identity, 1.e-4f);
    FARO_EXPECT_NEAR(M.Determinant(), 24.0f, 1.e-3f);
    FARO_EXPECT_NEAR(M.GetTransposed().GetTransposed(), M);

    bool bSingularInverted = true;
    (void)FMatrix44::MakeScale(FVector3(0.0f, 1.0f, 1.0f)).Inverse(&bSingularInverted);
    FARO_EXPECT(!bSingularInverted);
}

// --- Transformadas -------------------------------------------------------------------------

FARO_TEST(Math, TransformPosition)
{
    const FTransform T(FRotator(0.0f, 90.0f, 0.0f), FVector3(100.0f, 0.0f, 0.0f), FVector3(2.0f));
    // Escala (2,0,0), rota a (0,2,0), traslada a (100,2,0).
    FARO_EXPECT_NEAR(T.TransformPosition(FVector3::Forward), FVector3(100.0f, 2.0f, 0.0f));
    FARO_EXPECT_NEAR(T.TransformVector(FVector3::Forward), FVector3(0.0f, 2.0f, 0.0f));

    const FTransform NonUniform(FRotator(15.0f, 30.0f, 45.0f), FVector3(1.0f, 2.0f, 3.0f), FVector3(1.0f, 2.0f, 3.0f));
    const FVector3 P(4.0f, -5.0f, 6.0f);
    FARO_EXPECT_NEAR(NonUniform.ToMatrixWithScale().TransformPosition(P), NonUniform.TransformPosition(P), 1.e-3f);
    FARO_EXPECT_NEAR(NonUniform.InverseTransformPosition(NonUniform.TransformPosition(P)), P, 1.e-3f);
    FARO_EXPECT_NEAR(NonUniform.InverseTransformVector(NonUniform.TransformVector(P)), P, 1.e-3f);
}

FARO_TEST(Math, TransformComposition)
{
    const FTransform Child(FRotator(0.0f, 0.0f, 30.0f), FVector3(10.0f, 0.0f, 0.0f), FVector3(1.5f));
    const FTransform Parent(FRotator(20.0f, 40.0f, 0.0f), FVector3(0.0f, 50.0f, 0.0f), FVector3(2.0f));
    const FVector3 P(1.0f, 2.0f, 3.0f);
    // Hijo * Padre = transformada del hijo en el mundo.
    FARO_EXPECT_NEAR((Child * Parent).TransformPosition(P), Parent.TransformPosition(Child.TransformPosition(P)), 1.e-3f);
    FARO_EXPECT_NEAR((Child * Parent).ToMatrixWithScale(), Child.ToMatrixWithScale() * Parent.ToMatrixWithScale(), 1.e-3f);
    FARO_EXPECT_NEAR(Parent.Inverse().TransformPosition(Parent.TransformPosition(P)), P, 1.e-3f);
    FARO_EXPECT_NEAR(Parent * Parent.Inverse(), FTransform::Identity, 1.e-4f);
}

// --- Colores -------------------------------------------------------------------------------

FARO_TEST(Math, ColorLayoutAndHex)
{
    // Orden BGRA en memoria, como DXGI_FORMAT_B8G8R8A8_UNORM.
    static_assert(sizeof(FColor) == 4);
    static_assert(offsetof(FColor, B) == 0 && offsetof(FColor, R) == 2 && offsetof(FColor, A) == 3);
    const FColor Orange = FColor::FromHex(0xFF8000);
    FARO_EXPECT(Orange.R == 255 && Orange.G == 128 && Orange.B == 0 && Orange.A == 255);
}

FARO_TEST(Math, ColorSRGBRoundTrip)
{
    // Ida y vuelta sRGB → lineal → sRGB debe conservar los 256 valores exactos.
    bool bAllExact = true;
    for (int32 Value = 0; Value < 256; ++Value)
    {
        const uint8 Channel = static_cast<uint8>(Value);
        const FColor Original(Channel, Channel, Channel, Channel);
        bAllExact = bAllExact && Original.ToLinear().ToFColor() == Original;
    }
    FARO_EXPECT(bAllExact);
    FARO_EXPECT_NEAR(FColor(128, 128, 128).ToLinear().R, 0.21586f, 1.e-4f);
    FARO_EXPECT(FLinearColor(0.5f, 0.5f, 0.5f).ToFColor(false) == FColor(128, 128, 128));
}

FARO_TEST(Math, ColorContrast)
{
    FARO_EXPECT_NEAR(FLinearColor::ContrastRatio(FLinearColor::Black, FLinearColor::White), 21.0f);
    FARO_EXPECT_NEAR(FLinearColor::ContrastRatio(FLinearColor::White, FLinearColor::White), 1.0f);
    // #767676 sobre blanco es el gris más claro que cumple 4,5:1 (texto normal, WCAG AA).
    FARO_EXPECT_NEAR(FLinearColor::ContrastRatio(FColor::FromHex(0x767676).ToLinear(), FLinearColor::White), 4.54f, 0.01f);
}
