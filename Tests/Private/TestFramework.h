// TestFramework.h — mini marco de pruebas unitarias propio.
//
// Por qué propio y no GoogleTest o Catch2: las restricciones del proyecto solo admiten
// bibliotecas de uno o pocos archivos, y lo que necesitamos cabe en un par de cientos de líneas.
//
// Uso:
//   FARO_TEST(Math, VectorCross)
//   {
//       FARO_EXPECT(FVector3::Cross(FVector3::Forward, FVector3::Right).Equals(FVector3::Up));
//       FARO_EXPECT_NEAR(FVector3(3, 4, 0).Length(), 5.0f);
//   }
//
// Las pruebas se registran solas al arrancar el programa (una variable global por prueba cuyo
// inicializador llama a RegisterTest). Una prueba falla si alguna comprobación FARO_EXPECT_*
// falla; la ejecución de la prueba continúa para informar de todos los fallos a la vez.
// Los mensajes de fallo son frases completas, para que se entiendan leídos en voz alta.
#pragma once

#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include "CoreTypes.h"
#include "Math/FaroMath.h"

namespace Faro::Tests
{
    using FTestFunction = void (*)();

    bool RegisterTest(const char* Name, FTestFunction Function, const char* File, int32 Line);

    // Anota un fallo en la prueba en curso.
    void ReportFailure(const char* File, int32 Line, const std::string& Description);

    struct FTestRunResult
    {
        int32 TestsRun = 0;
        int32 TestsFailed = 0;
    };

    // Ejecuta las pruebas cuyo nombre contenga Filter (todas si está vacío).
    FTestRunResult RunTests(std::string_view Filter, bool bQuiet);

    // --- Descripción legible de valores, para los mensajes de fallo ---------------------------

    inline std::string Describe(float Value) { return std::format("{:g}", Value); }
    inline std::string Describe(double Value) { return std::format("{:g}", Value); }
    inline std::string Describe(const FVector2& V) { return std::format("X {:g}, Y {:g}", V.X, V.Y); }
    inline std::string Describe(const FVector3& V) { return std::format("X {:g}, Y {:g}, Z {:g}", V.X, V.Y, V.Z); }
    inline std::string Describe(const FVector4& V)
    {
        return std::format("X {:g}, Y {:g}, Z {:g}, W {:g}", V.X, V.Y, V.Z, V.W);
    }
    inline std::string Describe(const FQuat& Q) { return std::format("X {:g}, Y {:g}, Z {:g}, W {:g}", Q.X, Q.Y, Q.Z, Q.W); }
    inline std::string Describe(const FRotator& R)
    {
        return std::format("Pitch {:g}, Yaw {:g}, Roll {:g}", R.Pitch, R.Yaw, R.Roll);
    }
    inline std::string Describe(const FLinearColor& C)
    {
        return std::format("R {:g}, G {:g}, B {:g}, A {:g}", C.R, C.G, C.B, C.A);
    }
    inline std::string Describe(const FTransform& T)
    {
        return std::format("rotación {}; traslación {}; escala {}", Describe(T.Rotation), Describe(T.Translation),
                           Describe(T.Scale3D));
    }
    inline std::string Describe(const FMatrix44& M)
    {
        std::string Text;
        for (int32 Row = 0; Row < 4; ++Row)
        {
            Text += std::format("{}fila {}: {:g}, {:g}, {:g}, {:g}", Row == 0 ? "" : "; ", Row, M.M[Row][0], M.M[Row][1],
                                M.M[Row][2], M.M[Row][3]);
        }
        return Text;
    }

    // Tolerancia de FARO_EXPECT_NEAR: la indicada o, si no se indica, la de por defecto.
    constexpr float PickTolerance() noexcept { return FMath::KindaSmallNumber; }
    constexpr float PickTolerance(float Tolerance) noexcept { return Tolerance; }

    // Compara con tolerancia: floats con IsNearlyEqual, tipos matemáticos con su Equals.
    template <typename T>
    void ExpectNear(const T& Actual, const T& Expected, float Tolerance, const char* ActualText,
                    const char* ExpectedText, const char* File, int32 Line)
    {
        bool bEqual = false;
        if constexpr (std::is_floating_point_v<T>)
        {
            // Se compara en el tipo del valor (float o double): convertir un double a float
            // perdería precisión y además provoca un aviso.
            const T Difference = Actual > Expected ? Actual - Expected : Expected - Actual;
            bEqual = Difference <= static_cast<T>(Tolerance);
        }
        else
        {
            bEqual = Actual.Equals(Expected, Tolerance);
        }
        if (!bEqual)
        {
            ReportFailure(File, Line,
                          std::format("Se esperaba que {} valiera aproximadamente {}. Valor obtenido: {}. Valor esperado: {}.",
                                      ActualText, ExpectedText, Describe(Actual), Describe(Expected)));
        }
    }
}

#define FARO_TEST(Group, Name)                                                                                   \
    static void FaroTest_##Group##_##Name();                                                                     \
    [[maybe_unused]] static const bool FaroTestRegistered_##Group##_##Name =                                     \
        ::Faro::Tests::RegisterTest(#Group "." #Name, &FaroTest_##Group##_##Name, __FILE__, __LINE__);           \
    static void FaroTest_##Group##_##Name()

#define FARO_EXPECT(Expr)                                                                                     \
    do                                                                                                        \
    {                                                                                                         \
        if (!(Expr))                                                                                          \
        {                                                                                                     \
            ::Faro::Tests::ReportFailure(__FILE__, __LINE__, "Se esperaba que se cumpliera: " #Expr "."); \
        }                                                                                                     \
    } while (0)

// Tolerancia opcional como tercer argumento (por defecto FMath::KindaSmallNumber).
#define FARO_EXPECT_NEAR(Actual, Expected, ...)                                                             \
    ::Faro::Tests::ExpectNear<std::remove_cvref_t<decltype(Actual)>>(                                       \
        (Actual), (Expected), ::Faro::Tests::PickTolerance(__VA_ARGS__), #Actual, #Expected, __FILE__, __LINE__)
