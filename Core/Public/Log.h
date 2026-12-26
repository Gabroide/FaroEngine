// Log.h — registro de mensajes con categorías, niveles y destinos ("sinks").
//
// Uso:
//   FARO_DECLARE_LOG_CATEGORY(LogRender);            // en una cabecera
//   FARO_DEFINE_LOG_CATEGORY(LogRender, Log);        // en un .cpp (nivel máximo que se muestra)
//   FARO_LOG(LogRender, Warning, "No se encontró la textura {}.", Name);
//
// El formato es el de std::format y se comprueba al compilar: un "{}" de más o de menos es un
// error de compilación, no un fallo en tiempo de ejecución.
//
// Accesibilidad: los mensajes se formatean como frases ("Aviso de LogRender: No se encontró la
// textura.") en lugar de con símbolos ("[W][LogRender]"). Un lector de pantalla lee la frase
// con naturalidad; los corchetes y abreviaturas los deletrearía o los omitiría.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <format>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "CoreTypes.h"

namespace Faro
{
    // Nivel de un mensaje. Cuanto menor el valor, más grave. Una categoría muestra los mensajes
    // cuyo nivel sea menor o igual que su nivel configurado.
    enum class ELogVerbosity : uint8
    {
        Fatal,   // Error irrecuperable: se registra y el programa termina.
        Error,   // Algo ha fallado, pero se puede seguir.
        Warning, // Algo sospechoso que conviene revisar.
        Log,     // Información normal.
        Verbose, // Detalle para depurar; desactivado por defecto en casi todas las categorías.
    };

    // Una categoría agrupa mensajes de un mismo sistema (render, audio...) y permite subir o
    // bajar su nivel de detalle sin tocar el resto. Se define una vez como variable global.
    class FLogCategory
    {
    public:
        constexpr FLogCategory(const char* InName, ELogVerbosity InVerbosity) noexcept
            : Name(InName), Verbosity(InVerbosity)
        {
        }

        FLogCategory(const FLogCategory&) = delete;
        FLogCategory& operator=(const FLogCategory&) = delete;

        [[nodiscard]] const char* GetName() const noexcept { return Name; }
        [[nodiscard]] ELogVerbosity GetVerbosity() const noexcept { return Verbosity.load(std::memory_order_relaxed); }
        void SetVerbosity(ELogVerbosity NewVerbosity) noexcept { Verbosity.store(NewVerbosity, std::memory_order_relaxed); }

        // Fatal nunca se puede silenciar: un error irrecuperable siempre debe quedar registrado.
        [[nodiscard]] bool IsEnabled(ELogVerbosity MessageVerbosity) const noexcept
        {
            return MessageVerbosity == ELogVerbosity::Fatal || MessageVerbosity <= GetVerbosity();
        }

    private:
        const char* Name;
        // Atómico porque se puede cambiar desde la consola del editor mientras otro hilo registra.
        std::atomic<ELogVerbosity> Verbosity;
    };

    // Un mensaje ya formateado, tal como lo reciben los sinks.
    struct FLogRecord
    {
        std::string CategoryName;
        ELogVerbosity Verbosity = ELogVerbosity::Log;
        std::string Message; // UTF-8.
        std::string File; // copia: el texto puede ser de una DLL de juego que luego se descarga
        int32 Line = 0;
        std::chrono::system_clock::time_point Time;
        uint64 SequenceNumber = 0; // Orden global de llegada; útil para el Output Log.
    };

    // Destino de los mensajes. Los sinks se registran con FLog::AddSink. FLog los llama con un
    // cerrojo tomado, así que Receive no necesita ser seguro entre hilos por sí mismo, pero no
    // debe registrar mensajes (se descartarían para evitar una recursión infinita).
    class ILogSink
    {
    public:
        virtual ~ILogSink() = default;
        virtual void Receive(const FLogRecord& Record) = 0;
        virtual void Flush() {}
    };

    // Punto de entrada del registro. Todo es estático: hay un único registro por proceso.
    class FLog
    {
    public:
        // Los sinks NO pasan a ser propiedad de FLog: quien los registra los mantiene vivos y
        // los quita (RemoveSink) antes de destruirlos.
        static void AddSink(ILogSink& Sink);
        static void RemoveSink(ILogSink& Sink);
        static void FlushAll();

        template <typename... TArgs>
        static void Write(const FLogCategory& Category, ELogVerbosity Verbosity, const char* File, int32 Line,
                          std::format_string<TArgs...> Format, TArgs&&... Args)
        {
            WriteMessage(Category, Verbosity, File, Line, std::format(Format, std::forward<TArgs>(Args)...));
        }

        // Envía un mensaje ya formateado a todos los sinks. Si es Fatal, termina el programa.
        static void WriteMessage(const FLogCategory& Category, ELogVerbosity Verbosity, const char* File, int32 Line,
                                 std::string Message);

        // Nombre del nivel en español, pensado para leerse en voz alta ("Aviso", "Error fatal").
        [[nodiscard]] static const char* GetVerbosityName(ELogVerbosity Verbosity) noexcept;

        // "Aviso de LogRender: No se encontró la textura." — el formato común de consola y memoria.
        [[nodiscard]] static std::string FormatForReading(const FLogRecord& Record);
    };

    // Escribe en la consola: Error y Fatal por stderr, el resto por stdout.
    class FConsoleLogSink final : public ILogSink
    {
    public:
        explicit FConsoleLogSink(ELogVerbosity InMinimumVerbosity = ELogVerbosity::Log) noexcept
            : MinimumVerbosity(InMinimumVerbosity)
        {
        }
        void Receive(const FLogRecord& Record) override;
        void Flush() override;

    private:
        // Mensajes menos graves que este nivel se ignoran (p. ej. Tests --quiet solo quiere errores).
        ELogVerbosity MinimumVerbosity;
    };

    // Escribe en un archivo de texto UTF-8, una línea por mensaje con la hora local delante.
    class FFileLogSink final : public ILogSink
    {
    public:
        explicit FFileLogSink(const std::filesystem::path& FilePath);
        ~FFileLogSink() override;
        FFileLogSink(const FFileLogSink&) = delete;
        FFileLogSink& operator=(const FFileLogSink&) = delete;

        [[nodiscard]] bool IsOpen() const noexcept { return File != nullptr; }
        void Receive(const FLogRecord& Record) override;
        void Flush() override;

    private:
        std::FILE* File = nullptr;
    };

    // Guarda los últimos N mensajes en memoria. Es la fuente de datos del futuro panel Output Log:
    // el panel consulta GetRevision() y, si ha cambiado, pide los mensajes nuevos.
    class FMemoryLogSink final : public ILogSink
    {
    public:
        explicit FMemoryLogSink(size_t InCapacity = 2000) : Capacity(InCapacity > 0 ? InCapacity : 1) {}

        void Receive(const FLogRecord& Record) override;

        // Copia de los mensajes guardados, del más antiguo al más reciente.
        [[nodiscard]] std::vector<FLogRecord> GetRecords() const;
        // Aumenta con cada mensaje recibido (y con Clear). Barato de consultar cada fotograma.
        [[nodiscard]] uint64 GetRevision() const noexcept { return Revision.load(std::memory_order_acquire); }
        void Clear();

    private:
        mutable std::mutex Mutex; // GetRecords se llama desde otro hilo (el de la interfaz).
        std::deque<FLogRecord> Records;
        size_t Capacity;
        std::atomic<uint64> Revision{0};
    };
}

#define FARO_DECLARE_LOG_CATEGORY(CategoryName) extern ::Faro::FLogCategory CategoryName

// Las categorías del motor. Son variables, no funciones: para que la DLL de un juego use las del
// editor hay que decirle al compilador que vienen de fuera (dllimport).
#if defined(FARO_GAME_MODULE)
#define FARO_DECLARE_ENGINE_LOG_CATEGORY(CategoryName) extern __declspec(dllimport) ::Faro::FLogCategory CategoryName
#else
#define FARO_DECLARE_ENGINE_LOG_CATEGORY(CategoryName) FARO_DECLARE_LOG_CATEGORY(CategoryName)
#endif

#define FARO_DEFINE_LOG_CATEGORY(CategoryName, DefaultVerbosity) \
    ::Faro::FLogCategory CategoryName{#CategoryName, ::Faro::ELogVerbosity::DefaultVerbosity}

// La comprobación IsEnabled va antes de formatear: un mensaje Verbose desactivado no cuesta
// ni el formateo de sus argumentos.
#define FARO_LOG(Category, Verbosity, Format, ...)                                                        \
    do                                                                                                    \
    {                                                                                                     \
        if ((Category).IsEnabled(::Faro::ELogVerbosity::Verbosity))                                       \
        {                                                                                                 \
            ::Faro::FLog::Write((Category), ::Faro::ELogVerbosity::Verbosity, __FILE__, __LINE__, Format \
                                __VA_OPT__(, ) __VA_ARGS__);                                              \
        }                                                                                                 \
    } while (0)

// Categorías propias de Core.
FARO_DECLARE_ENGINE_LOG_CATEGORY(LogCore);
FARO_DECLARE_ENGINE_LOG_CATEGORY(LogMemory);
