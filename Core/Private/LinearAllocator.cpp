// LinearAllocator.cpp — ver LinearAllocator.h.
#include "LinearAllocator.h"

#include <cstring>

#include "Assert.h"
#include "Memory.h"

namespace Faro
{
    FLinearAllocator::FLinearAllocator(size_t InCapacityBytes)
        : Capacity(InCapacityBytes)
    {
        Buffer = static_cast<uint8*>(FMemory::Malloc(Capacity, 64, __FILE__, __LINE__));
    }

    FLinearAllocator::~FLinearAllocator()
    {
        FMemory::Free(Buffer);
    }

    void* FLinearAllocator::Allocate(size_t Size, size_t Alignment) noexcept
    {
        check(Alignment != 0 && (Alignment & (Alignment - 1)) == 0);
        // Alineamos la DIRECCIÓN, no el desplazamiento: el búfer está alineado a 64, pero así
        // funciona también con alineaciones mayores.
        const uintptr_t Current = reinterpret_cast<uintptr_t>(Buffer) + Offset;
        const uintptr_t Aligned = (Current + Alignment - 1) & ~(static_cast<uintptr_t>(Alignment) - 1);
        const size_t NewOffset = (Aligned - reinterpret_cast<uintptr_t>(Buffer)) + Size;
        if (NewOffset > Capacity)
        {
            return nullptr;
        }
        Offset = NewOffset;
        Peak = Offset > Peak ? Offset : Peak;
        return reinterpret_cast<void*>(Aligned);
    }

    void FLinearAllocator::Reset() noexcept
    {
#if FARO_DEBUG
        std::memset(Buffer, 0xCD, Offset);
#endif
        Offset = 0;
    }
}
