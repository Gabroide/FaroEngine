// TestsMain.cpp — ejecutable de pruebas del motor.
//
// Uso: Tests.exe [--quiet] [--leak] [filtro]
//   --quiet  muestra solo los fallos y la línea de resumen (lo usa tools\test.cmd para
//            ahorrar salida). Sin él, se muestra también la cabecera y cada prueba.
//   --leak   deja a propósito un bloque sin liberar, para ver el informe de fugas al salir
//            (solo informa en Debug, donde está activo el seguimiento de memoria).
//   filtro   (opcional) ejecuta solo las pruebas cuyo nombre lo contenga, p. ej. "Math.".
// Código de salida: 0 si todo pasa, 1 si alguna falla. Así los scripts detectan el fallo.
#include <windows.h>

#include <cstdio>
#include <string_view>

#include "CoreModule.h"
#include "FaroBuild.h"
#include "Log.h"
#include "Memory.h"
#include "AudioEngine.h"
#include "TestFramework.h"

int main(int ArgCount, char* ArgValues[])
{
    SetConsoleOutputCP(CP_UTF8);

    bool bQuiet = false;
    bool bLeakOnPurpose = false;
    std::string_view Filter;
    for (int Index = 1; Index < ArgCount; ++Index)
    {
        const std::string_view Arg = ArgValues[Index];
        if (Arg == "--quiet")
        {
            bQuiet = true;
        }
        else if (Arg == "--leak")
        {
            bLeakOnPurpose = true;
        }
        else
        {
            Filter = Arg;
        }
    }

    // En modo silencioso solo llegan a la consola los errores del registro.
    Faro::FConsoleLogSink ConsoleSink(bQuiet ? Faro::ELogVerbosity::Error : Faro::ELogVerbosity::Log);
    Faro::FLog::AddSink(ConsoleSink);

    if (!bQuiet)
    {
        std::printf("Pruebas de Faro, configuración %s, módulo %s enlazado.\n", FARO_CONFIG_NAME,
                    Faro::Core::GetModuleName());
        if (!Filter.empty())
        {
            std::printf("Filtro: %.*s\n", static_cast<int>(Filter.size()), Filter.data());
        }
    }

    // El motor de audio compartido, mudo: las pruebas no deben pitar.
    Faro::Audio::FAudioEngine::Get().DisableDevice();
    Faro::Tests::FTestRunResult Result = Faro::Tests::RunTests(Filter, bQuiet);

    if (bLeakOnPurpose)
    {
        std::printf("Se deja sin liberar un bloque de 64 bytes a propósito (opción --leak).\n");
        [[maybe_unused]] void* Leaked = FARO_MALLOC(64);
    }

    // Al terminar no debe quedar nada reservado con FMemory. Una fuga no provocada cuenta
    // como fallo: así las pruebas vigilan también la gestión de memoria del propio motor.
    const Faro::FLeakReport Leaks = Faro::FMemory::ReportLeaks();
    if (Leaks.LeakCount > 0 && !bLeakOnPurpose)
    {
        ++Result.TestsFailed;
    }

    std::printf("%d pruebas, %d fallos.\n", Result.TestsRun, Result.TestsFailed);
    Faro::FLog::RemoveSink(ConsoleSink);
    return Result.TestsFailed == 0 ? 0 : 1;
}
