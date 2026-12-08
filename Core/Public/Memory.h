// Memory.h — reserva de memoria del motor, con seguimiento de fugas en Debug.
//
// Uso:
//   void* Buffer = FARO_MALLOC(1024);      ...  Faro::FMemory::Free(Buffer);
//   FMyType* Obj = FARO_NEW(FMyType, 1, 2); ...  FARO_DELETE(Obj);
//
// En Debug cada reserva guarda archivo, línea y tamaño en una cabecera oculta justo delante del
// bloque, y queda enlazada en una lista. Al salir, FMemory::ReportLeaks() recorre la lista y
// registra cada bloque no liberado ("Fuga de memoria: 64 bytes reservados en Foo.cpp, línea 12").
// En Development y Release no hay cabecera ni lista: la reserva cuesta lo mismo que _aligned_malloc.
//
// Por qué no sustituimos el operator new global: hacerlo desde una biblioteca estática es frágil
// (el enlazador puede elegir otro) y además mezclaría las reservas de la biblioteca estándar
// con las nuestras. Seguir solo lo que pasa por FMemory da informes precisos y sin ruido.
#pragma once

#include <functional>
#include <new>
#include <utility>

#include "CoreTypes.h"

namespace Faro
{
    // Una reserva viva, tal como la ve el informe de fugas.
    struct FAllocationInfo
    {
        const void* Address = nullptr;
        size_t Size = 0;
        const char* File = nullptr; // Puede ser nullptr si la reserva no indicó origen.
        int32 Line = 0;
        uint64 SerialNumber = 0; // Orden de reserva: ayuda a poner un punto de ruptura en la N-ésima.
    };

    struct FLeakReport
    {
        size_t LeakCount = 0;
        size_t LeakedBytes = 0;
    };

    class FMemory
    {
    public:
        // 16 bytes: lo que exigen las instrucciones SSE y lo mismo que garantiza malloc en x64.
        static constexpr size_t DefaultAlignment = 16;

        // Alignment debe ser potencia de dos. Size 0 devuelve un bloque válido y único.
        [[nodiscard]] static void* Malloc(size_t Size, size_t Alignment = DefaultAlignment,
                                          const char* File = nullptr, int32 Line = 0);
        // Acepta nullptr. En Debug comprueba que el bloque salió de Malloc y no se libera dos veces.
        static void Free(void* Pointer);

        // ¿Se están siguiendo las reservas? Solo en Debug.
        [[nodiscard]] static constexpr bool IsTrackingEnabled() noexcept { return FARO_DEBUG != 0; }

        // Estadísticas de reservas vivas (0 si el seguimiento está desactivado).
        [[nodiscard]] static size_t GetLiveAllocationCount() noexcept;
        [[nodiscard]] static size_t GetLiveBytes() noexcept;

        // Recorre las reservas vivas. Visitor no debe reservar ni liberar con FMemory.
        static void ForEachLiveAllocation(const std::function<void(const FAllocationInfo&)>& Visitor);

        // Registra (categoría LogMemory) cada reserva viva como fuga y un resumen. Se llama al
        // terminar el programa, después de liberar todo lo que debía liberarse.
        static FLeakReport ReportLeaks();

        template <typename T, typename... TArgs>
        [[nodiscard]] static T* New(const char* File, int32 Line, TArgs&&... Args)
        {
            constexpr size_t Alignment = alignof(T) > DefaultAlignment ? alignof(T) : DefaultAlignment;
            void* Memory = Malloc(sizeof(T), Alignment, File, Line);
            return ::new (Memory) T(std::forward<TArgs>(Args)...);
        }

        template <typename T>
        static void Delete(T* Object)
        {
            if (Object != nullptr)
            {
                Object->~T();
                Free(Object);
            }
        }
    };
}

#define FARO_MALLOC(Size) ::Faro::FMemory::Malloc((Size), ::Faro::FMemory::DefaultAlignment, __FILE__, __LINE__)
#define FARO_NEW(Type, ...) ::Faro::FMemory::New<Type>(__FILE__, __LINE__ __VA_OPT__(, ) __VA_ARGS__)
#define FARO_DELETE(Object) ::Faro::FMemory::Delete(Object)
