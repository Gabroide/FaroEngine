// ColorVision.h — simulación y corrección de daltonismo (etapa 04C).
//
// Las tres deficiencias "dicromáticas" más comunes, cuando falta un tipo de cono:
//   - Protanopía: sin conos L (rojo). Rojos oscuros, confunde rojo/verde.
//   - Deuteranopía: sin conos M (verde). La más frecuente; confunde rojo/verde.
//   - Tritanopía: sin conos S (azul). Rara; confunde azul/verde y amarillo/violeta.
//
// Simular sirve a quien diseña: ver la escena como la vería una persona daltónica y comprobar
// que nada importante depende solo del color (principio 7). Corregir ("daltonizar") sirve a
// quien juega: el error que la persona no percibe se desplaza a canales que sí distingue.
//
// Todo es una matriz 3×3 sobre (R, G, B), aplicada en el post-proceso (PostProcess.hlsl):
//   - Simulación: matrices de Machado, Oliveira y Fernandes (2009) con severidad 1.
//   - Corrección (método de Fidaner y otros): C = I + E · (I − S), donde S es la simulación y
//     E reparte el error (lo que se pierde) sobre los canales que se ven.
// Las filas de S suman 1, así que un gris sigue siendo el mismo gris: ni la simulación ni la
// corrección cambian el blanco, el negro o los grises (Tests lo comprueba).
//
// Nota: se aplica sobre los valores de la swap chain, que no está en sRGB (decisión de 04A). Es
// una aproximación habitual en visores; la forma de las confusiones se conserva.
#pragma once

#include "CoreTypes.h"

namespace Faro::Renderer
{
    enum class EColorVisionDeficiency : uint8
    {
        None,
        Protanopia,
        Deuteranopia,
        Tritanopia,
    };
    inline constexpr uint32 ColorVisionDeficiencyCount = 4;

    enum class EColorVisionFilter : uint8
    {
        Simulate, // ver como la persona daltónica
        Correct,  // ayudar a la persona daltónica
    };

    struct FColorMatrix
    {
        float M[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

        [[nodiscard]] static FColorMatrix Identity() noexcept { return {}; }
        [[nodiscard]] FColorMatrix operator*(const FColorMatrix& Other) const noexcept;
        [[nodiscard]] FColorMatrix operator+(const FColorMatrix& Other) const noexcept;
        [[nodiscard]] FColorMatrix operator-(const FColorMatrix& Other) const noexcept;
        // Color de salida = M · (r, g, b) (cada fila da un canal).
        void Apply(const float In[3], float Out[3]) const noexcept;
        [[nodiscard]] bool IsIdentity(float Tolerance = 1e-6f) const noexcept;
    };

    [[nodiscard]] FColorMatrix GetColorVisionSimulation(EColorVisionDeficiency Deficiency) noexcept;
    [[nodiscard]] FColorMatrix GetColorVisionCorrection(EColorVisionDeficiency Deficiency) noexcept;
    // Lo que usa el post-proceso; None da la identidad (el paso no cambia nada).
    [[nodiscard]] FColorMatrix GetColorVisionMatrix(EColorVisionDeficiency Deficiency, EColorVisionFilter Filter) noexcept;
}
