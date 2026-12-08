// LogTests.cpp — pruebas del registro (categorías, niveles, sinks) y de ensure.
#include <filesystem>
#include <fstream>
#include <sstream>

#include "Assert.h"
#include "Log.h"
#include "TestFramework.h"

using namespace Faro;

// Verbose por defecto en esta categoría de prueba para poder probar el filtrado subiéndolo.
FARO_DEFINE_LOG_CATEGORY(LogTest, Log);

FARO_TEST(Log, MemorySinkAndReadableFormat)
{
    FMemoryLogSink Sink(10);
    FLog::AddSink(Sink);
    const uint64 RevisionBefore = Sink.GetRevision();

    FARO_LOG(LogTest, Log, "Cargado el nivel {} en {} milisegundos.", "Bosque", 42);
    FARO_LOG(LogTest, Verbose, "Este detalle no debe registrarse con el nivel Log.");

    FLog::RemoveSink(Sink);

    const std::vector<FLogRecord> Records = Sink.GetRecords();
    FARO_EXPECT(Records.size() == 1);
    FARO_EXPECT(Sink.GetRevision() == RevisionBefore + 1);
    if (Records.size() == 1)
    {
        FARO_EXPECT(Records[0].Verbosity == ELogVerbosity::Log);
        FARO_EXPECT(Records[0].Message == "Cargado el nivel Bosque en 42 milisegundos.");
        // Frase legible en voz alta: sin corchetes ni abreviaturas.
        FARO_EXPECT(FLog::FormatForReading(Records[0]) ==
                    "Información de LogTest: Cargado el nivel Bosque en 42 milisegundos.");
    }
}

FARO_TEST(Log, CategoryVerbosity)
{
    FARO_EXPECT(LogTest.IsEnabled(ELogVerbosity::Error));
    FARO_EXPECT(!LogTest.IsEnabled(ELogVerbosity::Verbose));
    LogTest.SetVerbosity(ELogVerbosity::Verbose);
    FARO_EXPECT(LogTest.IsEnabled(ELogVerbosity::Verbose));
    LogTest.SetVerbosity(ELogVerbosity::Fatal);
    FARO_EXPECT(!LogTest.IsEnabled(ELogVerbosity::Error));
    FARO_EXPECT(LogTest.IsEnabled(ELogVerbosity::Fatal)); // Fatal nunca se silencia.
    LogTest.SetVerbosity(ELogVerbosity::Log);
    FARO_EXPECT(std::string_view(FLog::GetVerbosityName(ELogVerbosity::Warning)) == "Aviso");
}

FARO_TEST(Log, MemorySinkCapacity)
{
    FMemoryLogSink Sink(3);
    FLog::AddSink(Sink);
    for (int32 Index = 1; Index <= 5; ++Index)
    {
        FARO_LOG(LogTest, Log, "Mensaje {}.", Index);
    }
    FLog::RemoveSink(Sink);

    // Solo se conservan los 3 más recientes, en orden.
    const std::vector<FLogRecord> Records = Sink.GetRecords();
    FARO_EXPECT(Records.size() == 3);
    if (Records.size() == 3)
    {
        FARO_EXPECT(Records[0].Message == "Mensaje 3." && Records[2].Message == "Mensaje 5.");
        FARO_EXPECT(Records[0].SequenceNumber < Records[1].SequenceNumber);
    }
    Sink.Clear();
    FARO_EXPECT(Sink.GetRecords().empty());
}

FARO_TEST(Log, FileSink)
{
    const std::filesystem::path Path = std::filesystem::temp_directory_path() / "FaroLogTest.txt";
    {
        FFileLogSink Sink(Path);
        FARO_EXPECT(Sink.IsOpen());
        FLog::AddSink(Sink);
        FARO_LOG(LogTest, Log, "Línea con tildes: canción, años.");
        FLog::RemoveSink(Sink);
    }
    std::ifstream File(Path, std::ios::binary);
    std::stringstream Content;
    Content << File.rdbuf();
    File.close();
    FARO_EXPECT(Content.str().find("Información de LogTest: Línea con tildes: canción, años.") != std::string::npos);
    std::error_code Ignored;
    std::filesystem::remove(Path, Ignored);
}

FARO_TEST(Assert, EnsureReturnsCondition)
{
    // Silenciamos LogCore: el ensure fallido es intencionado y no debe parecer un error real.
    const ELogVerbosity PreviousVerbosity = LogCore.GetVerbosity();
    LogCore.SetVerbosity(ELogVerbosity::Fatal);
    const int32 Value = 3;
    FARO_EXPECT(ensure(Value == 3));
    FARO_EXPECT(!ensure(Value == 4));
    FARO_EXPECT(!ensuref(Value > 10, "El valor {} es demasiado pequeño.", Value));
    LogCore.SetVerbosity(PreviousVerbosity);

    check(Value == 3); // No debe hacer nada.
    checkf(Value == 3, "No debe saltar.");
    verify(Value == 3);
}
