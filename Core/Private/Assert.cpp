// Assert.cpp — informe de fallos de check y ensure (ver Assert.h).
#include "Assert.h"

#include <windows.h>

#include <cstdlib>
#include <string_view>

#include "Log.h"

namespace Faro::Private
{
    namespace
    {
        // "C:\...\Core\Private\Memory.cpp" → "Memory.cpp". La ruta completa es larga y, leída
        // en voz alta, tapa lo importante: el archivo y la línea.
        std::string_view GetFileName(const char* Path)
        {
            const std::string_view FullPath = Path != nullptr ? Path : "";
            const size_t Slash = FullPath.find_last_of("\\/");
            return Slash == std::string_view::npos ? FullPath : FullPath.substr(Slash + 1);
        }

        std::string DescribeFailure(const char* Kind, const char* Expression, const char* File, int32 Line,
                                    const std::string& Message)
        {
            std::string Text = std::format("Falló la comprobación {} en {}, línea {}. Se esperaba que se cumpliera: {}.",
                                           Kind, GetFileName(File), Line, Expression);
            if (!Message.empty())
            {
                Text += std::format(" Motivo: {}", Message);
            }
            return Text;
        }
    }

    void CheckFailed(const char* Expression, const char* File, int32 Line, const std::string& Message)
    {
        // WriteMessage con Fatal vuelca los sinks, se detiene en el depurador si lo hay y aborta.
        FLog::WriteMessage(LogCore, ELogVerbosity::Fatal, File, Line,
                           DescribeFailure("check", Expression, File, Line, Message));
        // No debería llegar aquí; abort garantiza [[noreturn]] aunque cambie WriteMessage.
        std::abort();
    }

    bool EnsureFailed(const char* Expression, const char* File, int32 Line, const std::string& Message,
                      std::atomic<bool>& bAlreadyReported)
    {
        // Se respeta el nivel de LogCore: así las pruebas pueden provocar un ensure sin ensuciar
        // la salida (bajando LogCore a Fatal mientras dura la prueba).
        if (!bAlreadyReported.exchange(true) && LogCore.IsEnabled(ELogVerbosity::Error))
        {
            FLog::WriteMessage(LogCore, ELogVerbosity::Error, File, Line,
                               DescribeFailure("ensure", Expression, File, Line, Message));
            if (IsDebuggerPresent())
            {
                __debugbreak();
            }
        }
        return false;
    }
}
