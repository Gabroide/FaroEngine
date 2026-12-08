// Matrix44.h — matriz 4x4 de floats.
//
// Convención (la de Unreal y DirectXMath): vectores FILA que se multiplican por la IZQUIERDA,
// V' = V · M. Consecuencias:
//   - La traslación está en la última fila: M[3][0..2].
//   - La fila i es la imagen del eje i (fila 0 = hacia dónde apunta X tras transformar).
//   - A * B aplica primero A y después B (se lee de izquierda a derecha).
// Se guarda por filas (M[fila][columna]), el orden en que se suben a un búfer de constantes.
#pragma once

#include "Math/Quat.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"

namespace Faro
{
    struct FMatrix44
    {
        float M[4][4] = {{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};

        // Por defecto, la identidad (más útil y menos peligrosa que una matriz sin inicializar).
        constexpr FMatrix44() noexcept = default;
        constexpr FMatrix44(const FVector4& Row0, const FVector4& Row1, const FVector4& Row2, const FVector4& Row3) noexcept
            : M{{Row0.X, Row0.Y, Row0.Z, Row0.W},
                {Row1.X, Row1.Y, Row1.Z, Row1.W},
                {Row2.X, Row2.Y, Row2.Z, Row2.W},
                {Row3.X, Row3.Y, Row3.Z, Row3.W}}
        {
        }

        static const FMatrix44 Identity;

        [[nodiscard]] static FMatrix44 MakeTranslation(const FVector3& Translation) noexcept;
        [[nodiscard]] static FMatrix44 MakeScale(const FVector3& Scale) noexcept;
        [[nodiscard]] static FMatrix44 MakeRotation(const FQuat& Rotation) noexcept;
        // Escala, luego rotación, luego traslación: el orden habitual de un objeto en la escena.
        [[nodiscard]] static FMatrix44 MakeScaleRotationTranslation(const FVector3& Scale, const FQuat& Rotation,
                                                                    const FVector3& Translation) noexcept;

        [[nodiscard]] FMatrix44 operator*(const FMatrix44& Other) const noexcept;

        [[nodiscard]] FVector4 TransformVector4(const FVector4& V) const noexcept;
        // Punto: W = 1, le afecta la traslación.
        [[nodiscard]] FVector3 TransformPosition(const FVector3& P) const noexcept { return TransformVector4({P, 1.0f}).XYZ(); }
        // Dirección: W = 0, la traslación no le afecta.
        [[nodiscard]] FVector3 TransformVector(const FVector3& V) const noexcept { return TransformVector4({V, 0.0f}).XYZ(); }

        [[nodiscard]] FMatrix44 GetTransposed() const noexcept;
        [[nodiscard]] float Determinant() const noexcept;
        // Inversa general. Si la matriz es singular (determinante ≈ 0) devuelve la identidad
        // y bOutSuccess (si se pasa) vale false.
        [[nodiscard]] FMatrix44 Inverse(bool* bOutSuccess = nullptr) const noexcept;

        [[nodiscard]] FVector3 GetOrigin() const noexcept { return {M[3][0], M[3][1], M[3][2]}; }

        [[nodiscard]] bool Equals(const FMatrix44& Other, float Tolerance = FMath::KindaSmallNumber) const noexcept;
    };

    inline constexpr FMatrix44 FMatrix44::Identity{};
}
