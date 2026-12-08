// MemoryTests.cpp — pruebas de FMemory, del seguimiento de fugas y de los asignadores.
#include <cstdint>

#include "LinearAllocator.h"
#include "Log.h"
#include "Memory.h"
#include "PoolAllocator.h"
#include "TestFramework.h"

using namespace Faro;

namespace
{
    bool IsAligned(const void* Pointer, size_t Alignment)
    {
        return reinterpret_cast<uintptr_t>(Pointer) % Alignment == 0;
    }
}

FARO_TEST(Memory, MallocAlignment)
{
    void* Default = FARO_MALLOC(10);
    void* Aligned64 = FMemory::Malloc(100, 64, __FILE__, __LINE__);
    void* Aligned256 = FMemory::Malloc(1, 256, __FILE__, __LINE__);
    void* Empty = FARO_MALLOC(0);
    FARO_EXPECT(IsAligned(Default, FMemory::DefaultAlignment));
    FARO_EXPECT(IsAligned(Aligned64, 64));
    FARO_EXPECT(IsAligned(Aligned256, 256));
    FARO_EXPECT(Empty != nullptr);
    FMemory::Free(Default);
    FMemory::Free(Aligned64);
    FMemory::Free(Aligned256);
    FMemory::Free(Empty);
    FMemory::Free(nullptr); // Debe aceptarse sin hacer nada.
}

FARO_TEST(Memory, NewAndDelete)
{
    struct FCounted
    {
        int32* Counter;
        explicit FCounted(int32* InCounter) : Counter(InCounter) { ++*Counter; }
        ~FCounted() { --*Counter; }
    };
    int32 Alive = 0;
    FCounted* Object = FARO_NEW(FCounted, &Alive);
    FARO_EXPECT(Alive == 1);
    FARO_DELETE(Object);
    FARO_EXPECT(Alive == 0);
}

// Criterio de aceptación de la etapa 01A: una fuga provocada a propósito se detecta en Debug.
FARO_TEST(Memory, LeakIsDetected)
{
    if constexpr (!FMemory::IsTrackingEnabled())
    {
        return; // Development y Release no siguen las reservas.
    }

    const size_t LiveBefore = FMemory::GetLiveAllocationCount();
    const int32 LeakLine = __LINE__ + 1;
    void* Leak = FARO_MALLOC(48);
    FARO_EXPECT(FMemory::GetLiveAllocationCount() == LiveBefore + 1);

    // El seguimiento conoce el tamaño, el archivo y la línea exacta de la reserva.
    bool bFound = false;
    FMemory::ForEachLiveAllocation([&](const FAllocationInfo& Info) {
        if (Info.Address == Leak)
        {
            bFound = Info.Size == 48 && Info.Line == LeakLine && std::string_view(Info.File) == __FILE__;
        }
    });
    FARO_EXPECT(bFound);

    // ReportLeaks la cuenta. Silenciamos LogMemory mientras tanto para que la fuga esperada no
    // aparezca en la consola como si fuera un error real.
    const ELogVerbosity PreviousVerbosity = LogMemory.GetVerbosity();
    LogMemory.SetVerbosity(ELogVerbosity::Fatal);
    const FLeakReport Report = FMemory::ReportLeaks();
    LogMemory.SetVerbosity(PreviousVerbosity);
    FARO_EXPECT(Report.LeakCount == LiveBefore + 1);
    FARO_EXPECT(Report.LeakedBytes >= 48);

    FMemory::Free(Leak);
    FARO_EXPECT(FMemory::GetLiveAllocationCount() == LiveBefore);
}

FARO_TEST(Memory, LinearAllocator)
{
    FLinearAllocator Allocator(256);
    FARO_EXPECT(Allocator.GetCapacityBytes() == 256);

    uint8* Byte = Allocator.New<uint8>(uint8{7});
    FVector3* Vector = Allocator.New<FVector3>(1.0f, 2.0f, 3.0f);
    void* Aligned = Allocator.Allocate(8, 64);
    FARO_EXPECT(Byte != nullptr && *Byte == 7);
    FARO_EXPECT(Vector != nullptr && Vector->Equals(FVector3(1.0f, 2.0f, 3.0f)));
    FARO_EXPECT(IsAligned(Vector, alignof(FVector3)));
    FARO_EXPECT(IsAligned(Aligned, 64));

    // Sin sitio: nullptr, y lo ya reservado sigue intacto.
    FARO_EXPECT(Allocator.Allocate(1000) == nullptr);
    FARO_EXPECT(*Byte == 7);

    const size_t UsedBeforeReset = Allocator.GetUsedBytes();
    Allocator.Reset();
    FARO_EXPECT(Allocator.GetUsedBytes() == 0);
    FARO_EXPECT(Allocator.GetPeakBytes() == UsedBeforeReset);

    float* Array = Allocator.NewArray<float>(16);
    FARO_EXPECT(Array != nullptr && Array[0] == 0.0f && Array[15] == 0.0f);
}

FARO_TEST(Memory, PoolAllocator)
{
    struct FParticle
    {
        FVector3 Position;
        int32* Alive;
        FParticle(const FVector3& InPosition, int32* InAlive) : Position(InPosition), Alive(InAlive) { ++*Alive; }
        ~FParticle() { --*Alive; }
    };

    int32 Alive = 0;
    TPoolAllocator<FParticle> Pool(3);
    FParticle* A = Pool.New(FVector3(1.0f, 0.0f, 0.0f), &Alive);
    FParticle* B = Pool.New(FVector3(2.0f, 0.0f, 0.0f), &Alive);
    FParticle* C = Pool.New(FVector3(3.0f, 0.0f, 0.0f), &Alive);
    FARO_EXPECT(A != nullptr && B != nullptr && C != nullptr);
    FARO_EXPECT(Alive == 3 && Pool.GetUsedCount() == 3);
    FARO_EXPECT(Pool.New(FVector3::Zero, &Alive) == nullptr); // Lleno.
    FARO_EXPECT(Pool.Owns(B));

    int32 Outside = 0;
    FParticle Stack(FVector3::Zero, &Outside);
    FARO_EXPECT(!Pool.Owns(&Stack));

    // Al liberar B, el siguiente New reutiliza su hueco.
    Pool.Delete(B);
    FARO_EXPECT(Alive == 2);
    FParticle* D = Pool.New(FVector3(4.0f, 0.0f, 0.0f), &Alive);
    FARO_EXPECT(D == B);
    FARO_EXPECT(A->Position.Equals(FVector3(1.0f, 0.0f, 0.0f)) && C->Position.Equals(FVector3(3.0f, 0.0f, 0.0f)));

    Pool.Delete(A);
    Pool.Delete(C);
    Pool.Delete(D);
    FARO_EXPECT(Alive == 0 && Pool.GetUsedCount() == 0);
}
