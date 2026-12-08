// Assert.h — aserciones del motor: check, checkf, verify y ensure.
//
//   check(Expr)            Si Expr es falsa: registra un error fatal y detiene el programa.
//                          Para condiciones que, si fallan, indican un error de programación
//                          tras el que no tiene sentido continuar.
//   checkf(Expr, Fmt, ...) Igual, con un mensaje explicativo (formato std::format).
//   verify(Expr)           Como check, pero Expr se evalúa SIEMPRE, también en Release.
//                          Para expresiones con efectos (p. ej. verify(CloseHandle(H))).
//   ensure(Expr)           Si Expr es falsa: registra un error (una sola vez por punto del
//                          código) y el programa SIGUE. Devuelve el valor de Expr, así que se
//                          usa en condiciones: if (!ensure(Ptr)) { return; }
//   ensuref(Expr, Fmt...)  Igual, con mensaje.
//
// En Release, check/checkf desaparecen (ni siquiera evalúan Expr) y ensure se reduce a evaluar
// Expr, sin informar. En Debug y Development están activas. Si hay un depurador conectado, el
// fallo detiene la ejecución en él.
//
// Los nombres van en minúscula, como en Unreal, porque se usan constantemente y así se leen
// como parte del lenguaje.
#pragma once

#include <atomic>
#include <format>
#include <string>

#include "CoreTypes.h"

namespace Faro::Private
{
    // Registra el fallo (error fatal) y termina el programa. No vuelve nunca.
    [[noreturn]] FORCENOINLINE void CheckFailed(const char* Expression, const char* File, int32 Line,
                                                const std::string& Message);

    // Registra el fallo la primera vez para este punto del código (bAlreadyReported) y devuelve
    // siempre false, para que ensure(Expr) valga false cuando Expr es falsa.
    FORCENOINLINE bool EnsureFailed(const char* Expression, const char* File, int32 Line,
                                    const std::string& Message, std::atomic<bool>& bAlreadyReported);
}

#if FARO_RELEASE
    #define FARO_DO_CHECKS 0
#else
    #define FARO_DO_CHECKS 1
#endif

#if FARO_DO_CHECKS

    #define check(Expr)                                                       \
        do                                                                    \
        {                                                                     \
            if (!(Expr)) [[unlikely]]                                         \
            {                                                                 \
                ::Faro::Private::CheckFailed(#Expr, __FILE__, __LINE__, {}); \
            }                                                                 \
        } while (0)

    #define checkf(Expr, Format, ...)                                                       \
        do                                                                                  \
        {                                                                                   \
            if (!(Expr)) [[unlikely]]                                                       \
            {                                                                               \
                ::Faro::Private::CheckFailed(#Expr, __FILE__, __LINE__,                     \
                                             std::format(Format __VA_OPT__(, ) __VA_ARGS__)); \
            }                                                                               \
        } while (0)

    #define verify(Expr) check(Expr)

    // La lambda crea una variable estática distinta en cada punto donde se escribe ensure:
    // así cada ensure informa una sola vez aunque esté dentro de un bucle que se ejecuta mil veces.
    #define FARO_ENSURE_IMPL(Expr, MessageExpr)                                                       \
        (static_cast<bool>(Expr) ||                                                                   \
         ::Faro::Private::EnsureFailed(#Expr, __FILE__, __LINE__, MessageExpr,                        \
                                       []() -> std::atomic<bool>& {                                   \
                                           static std::atomic<bool> bAlreadyReported{false};         \
                                           return bAlreadyReported;                                   \
                                       }()))

    #define ensure(Expr) FARO_ENSURE_IMPL(Expr, std::string())
    #define ensuref(Expr, Format, ...) FARO_ENSURE_IMPL(Expr, std::format(Format __VA_OPT__(, ) __VA_ARGS__))

#else

    #define check(Expr) ((void)0)
    #define checkf(Expr, Format, ...) ((void)0)
    #define verify(Expr) ((void)(Expr))
    #define ensure(Expr) static_cast<bool>(Expr)
    #define ensuref(Expr, Format, ...) static_cast<bool>(Expr)

#endif
