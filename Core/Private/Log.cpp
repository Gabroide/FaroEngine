// Log.cpp — implementación del registro (ver Log.h).
#include "Log.h"

#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <share.h>

FARO_DEFINE_LOG_CATEGORY(LogCore, Log);
FARO_DEFINE_LOG_CATEGORY(LogMemory, Log);

namespace Faro
{
    namespace
    {
        // Estado global del registro. Se crea en el primer uso (función con variable estática)
        // para que se pueda registrar incluso desde constructores de otras variables globales,
        // cuyo orden de inicialización entre archivos .cpp no está definido.
        struct FLogState
        {
            std::mutex Mutex;
            std::vector<ILogSink*> Sinks;
            uint64 NextSequenceNumber = 0;
        };

        FLogState& GetLogState()
        {
            static FLogState State;
            return State;
        }

        // Evita la recursión: si un sink registra un mensaje mientras recibe otro, ese mensaje
        // se descarta en lugar de bloquear el cerrojo dos veces (que colgaría el programa).
        thread_local bool bIsDispatching = false;

        [[noreturn]] void TerminateAfterFatal()
        {
            if (IsDebuggerPresent())
            {
                __debugbreak();
            }
            std::abort();
        }
    }

    void FLog::AddSink(ILogSink& Sink)
    {
        FLogState& State = GetLogState();
        std::scoped_lock Lock(State.Mutex);
        if (std::find(State.Sinks.begin(), State.Sinks.end(), &Sink) == State.Sinks.end())
        {
            State.Sinks.push_back(&Sink);
        }
    }

    void FLog::RemoveSink(ILogSink& Sink)
    {
        FLogState& State = GetLogState();
        std::scoped_lock Lock(State.Mutex);
        std::erase(State.Sinks, &Sink);
    }

    void FLog::FlushAll()
    {
        FLogState& State = GetLogState();
        std::scoped_lock Lock(State.Mutex);
        for (ILogSink* Sink : State.Sinks)
        {
            Sink->Flush();
        }
    }

    void FLog::WriteMessage(const FLogCategory& Category, ELogVerbosity Verbosity, const char* File, int32 Line,
                            std::string Message)
    {
        if (!bIsDispatching)
        {
            FLogState& State = GetLogState();
            std::scoped_lock Lock(State.Mutex);
            bIsDispatching = true;

            FLogRecord Record;
            Record.CategoryName = Category.GetName();
            Record.Verbosity = Verbosity;
            Record.Message = std::move(Message);
            Record.File = File != nullptr ? File : "";
            Record.Line = Line;
            Record.Time = std::chrono::system_clock::now();
            Record.SequenceNumber = State.NextSequenceNumber++;

            for (ILogSink* Sink : State.Sinks)
            {
                Sink->Receive(Record);
            }

            if (Verbosity == ELogVerbosity::Fatal)
            {
                // Sin ningún sink el error fatal sería invisible: lo escribimos al menos en stderr.
                if (State.Sinks.empty())
                {
                    std::fputs(FormatForReading(Record).c_str(), stderr);
                    std::fputc('\n', stderr);
                }
                for (ILogSink* Sink : State.Sinks)
                {
                    Sink->Flush();
                }
            }
            bIsDispatching = false;
        }

        if (Verbosity == ELogVerbosity::Fatal)
        {
            TerminateAfterFatal();
        }
    }

    const char* FLog::GetVerbosityName(ELogVerbosity Verbosity) noexcept
    {
        switch (Verbosity)
        {
        case ELogVerbosity::Fatal:
            return "Error fatal";
        case ELogVerbosity::Error:
            return "Error";
        case ELogVerbosity::Warning:
            return "Aviso";
        case ELogVerbosity::Log:
            return "Información";
        case ELogVerbosity::Verbose:
            return "Detalle";
        }
        return "Mensaje";
    }

    std::string FLog::FormatForReading(const FLogRecord& Record)
    {
        return std::format("{} de {}: {}", GetVerbosityName(Record.Verbosity), Record.CategoryName, Record.Message);
    }

    // --- FConsoleLogSink -------------------------------------------------------------------

    void FConsoleLogSink::Receive(const FLogRecord& Record)
    {
        if (Record.Verbosity > MinimumVerbosity)
        {
            return;
        }
        std::FILE* Stream = Record.Verbosity <= ELogVerbosity::Error ? stderr : stdout;
        if (Stream == stderr)
        {
            // stdout tiene búfer y stderr no: sin este vaciado, un error podría aparecer en la
            // consola ANTES que mensajes normales escritos antes que él, y el relato se desordena.
            std::fflush(stdout);
        }
        const std::string Text = FLog::FormatForReading(Record);
        std::fputs(Text.c_str(), Stream);
        std::fputc('\n', Stream);
    }

    void FConsoleLogSink::Flush()
    {
        std::fflush(stdout);
        std::fflush(stderr);
    }

    // --- FFileLogSink ----------------------------------------------------------------------

    FFileLogSink::FFileLogSink(const std::filesystem::path& FilePath)
    {
        // _wfsopen con _SH_DENYWR: otros programas pueden LEER el archivo mientras escribimos
        // (útil para seguir el registro con un editor de texto), pero no escribir en él.
        File = _wfsopen(FilePath.c_str(), L"w", _SH_DENYWR);
    }

    FFileLogSink::~FFileLogSink()
    {
        if (File != nullptr)
        {
            std::fclose(File);
        }
    }

    void FFileLogSink::Receive(const FLogRecord& Record)
    {
        if (File == nullptr)
        {
            return;
        }
        const std::time_t Seconds = std::chrono::system_clock::to_time_t(Record.Time);
        std::tm Local{};
        localtime_s(&Local, &Seconds);
        // La hora en formato 14:03:27 la leen bien los lectores de pantalla ("14 03 27").
        const std::string Line = std::format("{:02}:{:02}:{:02}, {}\n", Local.tm_hour, Local.tm_min, Local.tm_sec,
                                             FLog::FormatForReading(Record));
        std::fputs(Line.c_str(), File);
        // Los errores se vuelcan al disco en el acto: si el programa cae justo después, el
        // mensaje que explica la caída no se pierde en el búfer.
        if (Record.Verbosity <= ELogVerbosity::Error)
        {
            std::fflush(File);
        }
    }

    void FFileLogSink::Flush()
    {
        if (File != nullptr)
        {
            std::fflush(File);
        }
    }

    // --- FMemoryLogSink --------------------------------------------------------------------

    void FMemoryLogSink::Receive(const FLogRecord& Record)
    {
        std::scoped_lock Lock(Mutex);
        if (Records.size() >= Capacity)
        {
            Records.pop_front();
        }
        Records.push_back(Record);
        Revision.fetch_add(1, std::memory_order_release);
    }

    std::vector<FLogRecord> FMemoryLogSink::GetRecords() const
    {
        std::scoped_lock Lock(Mutex);
        return {Records.begin(), Records.end()};
    }

    void FMemoryLogSink::Clear()
    {
        std::scoped_lock Lock(Mutex);
        Records.clear();
        Revision.fetch_add(1, std::memory_order_release);
    }
}
