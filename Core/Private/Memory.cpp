// Memory.cpp — reserva con seguimiento de fugas en Debug (ver Memory.h).
#include "Memory.h"

#include <malloc.h>

#include <cstring>
#include <mutex>
#include <string_view>
#include <vector>

#include "Assert.h"
#include "Log.h"

namespace Faro
{
    namespace
    {
        constexpr bool IsPowerOfTwo(size_t Value) { return Value != 0 && (Value & (Value - 1)) == 0; }
        constexpr size_t AlignUp(size_t Value, size_t Alignment) { return (Value + Alignment - 1) & ~(Alignment - 1); }

#if FARO_DEBUG
        // Valores de relleno, los mismos que usa el CRT de Visual Studio: al ver 0xCDCDCDCD en el
        // depurador sabes que lees memoria sin inicializar; 0xDDDDDDDD, memoria ya liberada.
        constexpr uint8 UninitializedFill = 0xCD;
        constexpr uint8 FreedFill = 0xDD;
        constexpr uint32 LiveMagic = 0xFA20A11C;
        constexpr uint32 FreedMagic = 0xFA20DEAD;

        // Cabecera oculta delante de cada bloque. Disposición en memoria:
        //   [relleno de alineación][FAllocationHeader][bloque del usuario...]
        //   ^ BlockStart (lo que devolvió _aligned_malloc)   ^ puntero que recibe el usuario
        struct FAllocationHeader
        {
            FAllocationHeader* Previous;
            FAllocationHeader* Next;
            void* BlockStart;
            size_t Size;
            const char* File;
            uint64 SerialNumber;
            int32 Line;
            uint32 Magic; // Detecta liberar un puntero ajeno o liberar dos veces.
        };
        static_assert(sizeof(FAllocationHeader) % alignof(FAllocationHeader) == 0);

        // Lista doblemente enlazada de reservas vivas. Variables con inicialización constante
        // (std::mutex tiene constructor constexpr): están listas antes de que se ejecute ningún
        // constructor global, así que se puede reservar memoria desde cualquier sitio.
        std::mutex TrackingMutex;
        FAllocationHeader* FirstLive = nullptr;
        size_t LiveCount = 0;
        size_t LiveBytes = 0;
        uint64 NextSerialNumber = 1;

        FAllocationHeader* GetHeader(void* Pointer)
        {
            return reinterpret_cast<FAllocationHeader*>(static_cast<uint8*>(Pointer) - sizeof(FAllocationHeader));
        }

        std::string_view GetFileName(const char* Path)
        {
            const std::string_view FullPath = Path != nullptr ? Path : "";
            const size_t Slash = FullPath.find_last_of("\\/");
            return Slash == std::string_view::npos ? FullPath : FullPath.substr(Slash + 1);
        }
#endif
    }

    void* FMemory::Malloc(size_t Size, size_t Alignment, [[maybe_unused]] const char* File, [[maybe_unused]] int32 Line)
    {
        checkf(IsPowerOfTwo(Alignment), "La alineación {} no es potencia de dos.", Alignment);
        Alignment = Alignment < DefaultAlignment ? DefaultAlignment : Alignment;
        Size = Size > 0 ? Size : 1;

#if FARO_DEBUG
        // La cabecera ocupa un múltiplo de la alineación, así el bloque del usuario sigue alineado.
        const size_t HeaderSpace = AlignUp(sizeof(FAllocationHeader), Alignment);
        void* BlockStart = _aligned_malloc(HeaderSpace + Size, Alignment);
        if (BlockStart == nullptr)
        {
            throw std::bad_alloc();
        }
        void* UserPointer = static_cast<uint8*>(BlockStart) + HeaderSpace;
        std::memset(UserPointer, UninitializedFill, Size);

        FAllocationHeader* Header = GetHeader(UserPointer);
        Header->BlockStart = BlockStart;
        Header->Size = Size;
        Header->File = File;
        Header->Line = Line;
        Header->Magic = LiveMagic;
        Header->Previous = nullptr;
        {
            std::scoped_lock Lock(TrackingMutex);
            Header->SerialNumber = NextSerialNumber++;
            Header->Next = FirstLive;
            if (FirstLive != nullptr)
            {
                FirstLive->Previous = Header;
            }
            FirstLive = Header;
            ++LiveCount;
            LiveBytes += Size;
        }
        return UserPointer;
#else
        void* Pointer = _aligned_malloc(Size, Alignment);
        if (Pointer == nullptr)
        {
            throw std::bad_alloc();
        }
        return Pointer;
#endif
    }

    void FMemory::Free(void* Pointer)
    {
        if (Pointer == nullptr)
        {
            return;
        }
#if FARO_DEBUG
        FAllocationHeader* Header = GetHeader(Pointer);
        checkf(Header->Magic != FreedMagic, "Se libera dos veces el bloque {}.", Pointer);
        checkf(Header->Magic == LiveMagic, "El bloque {} no se reservó con FMemory::Malloc.", Pointer);
        {
            std::scoped_lock Lock(TrackingMutex);
            if (Header->Previous != nullptr)
            {
                Header->Previous->Next = Header->Next;
            }
            else
            {
                FirstLive = Header->Next;
            }
            if (Header->Next != nullptr)
            {
                Header->Next->Previous = Header->Previous;
            }
            --LiveCount;
            LiveBytes -= Header->Size;
        }
        Header->Magic = FreedMagic;
        std::memset(Pointer, FreedFill, Header->Size);
        _aligned_free(Header->BlockStart);
#else
        _aligned_free(Pointer);
#endif
    }

    size_t FMemory::GetLiveAllocationCount() noexcept
    {
#if FARO_DEBUG
        std::scoped_lock Lock(TrackingMutex);
        return LiveCount;
#else
        return 0;
#endif
    }

    size_t FMemory::GetLiveBytes() noexcept
    {
#if FARO_DEBUG
        std::scoped_lock Lock(TrackingMutex);
        return LiveBytes;
#else
        return 0;
#endif
    }

    void FMemory::ForEachLiveAllocation([[maybe_unused]] const std::function<void(const FAllocationInfo&)>& Visitor)
    {
#if FARO_DEBUG
        std::scoped_lock Lock(TrackingMutex);
        for (const FAllocationHeader* Header = FirstLive; Header != nullptr; Header = Header->Next)
        {
            const FAllocationInfo Info{reinterpret_cast<const uint8*>(Header) + sizeof(FAllocationHeader),
                                       Header->Size, Header->File, Header->Line, Header->SerialNumber};
            Visitor(Info);
        }
#endif
    }

    FLeakReport FMemory::ReportLeaks()
    {
        FLeakReport Report;
#if FARO_DEBUG
        // Copiamos primero y registramos después, fuera del cerrojo: un sink podría reservar memoria.
        std::vector<FAllocationInfo> Leaks;
        ForEachLiveAllocation([&Leaks](const FAllocationInfo& Info) { Leaks.push_back(Info); });

        for (const FAllocationInfo& Leak : Leaks)
        {
            Report.LeakCount++;
            Report.LeakedBytes += Leak.Size;
            if (Leak.File != nullptr)
            {
                FARO_LOG(LogMemory, Error, "Fuga de memoria: {} bytes reservados en {}, línea {}. Número de reserva {}.",
                         Leak.Size, GetFileName(Leak.File), Leak.Line, Leak.SerialNumber);
            }
            else
            {
                FARO_LOG(LogMemory, Error, "Fuga de memoria: {} bytes de origen desconocido. Número de reserva {}.",
                         Leak.Size, Leak.SerialNumber);
            }
        }

        if (Report.LeakCount == 0)
        {
            FARO_LOG(LogMemory, Log, "No hay fugas de memoria.");
        }
        else if (Report.LeakCount == 1)
        {
            FARO_LOG(LogMemory, Error, "Se detectó 1 fuga de memoria, {} bytes en total.", Report.LeakedBytes);
        }
        else
        {
            FARO_LOG(LogMemory, Error, "Se detectaron {} fugas de memoria, {} bytes en total.", Report.LeakCount,
                     Report.LeakedBytes);
        }
#endif
        return Report;
    }
}
