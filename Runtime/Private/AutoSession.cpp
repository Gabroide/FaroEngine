// AutoSession.cpp — ver AutoSession.h.
#include "AutoSession.h"

#include <windows.h>

#include <psapi.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <string>

#include "AudioEngine.h"
#include "FileSystem/VirtualFileSystem.h"
#include "InputState.h"
#include "Log.h"
#include "MenuDemo.h"
#include "Object/GarbageCollector.h"
#include "PlatformTime.h"
#include "Project/ProjectFile.h"
#include "RenderDevice.h"
#include "RuntimeGame.h"
#include "SaveGame/SaveGame.h"
#include "Window.h"

FARO_DEFINE_LOG_CATEGORY(LogSesion, Log);

namespace Faro
{
    namespace
    {
        // Perder la tarjeta gráfica recompila sombreadores y vuelve a subir mallas: puede llevar unos segundos.
        constexpr int64 HangMilliseconds = 15000;
        constexpr double ActionInterval = 0.4;

        const char* GetTemplateId(EProjectTemplate Template)
        {
            switch (Template)
            {
            case EProjectTemplate::ThirdPerson: return "ThirdPerson";
            case EProjectTemplate::FirstPerson: return "FirstPerson";
            case EProjectTemplate::Platformer2D: return "Platformer2D";
            case EProjectTemplate::AudioGame: return "AudioGame";
            case EProjectTemplate::Empty:
            default: return "Empty";
            }
        }
    }

    FAutoSession::FAutoSession()
    {
        FString Template;
        int Count = 0;
        LPWSTR* const Args = CommandLineToArgvW(GetCommandLineW(), &Count);
        for (int Index = 1; Args != nullptr && Index + 1 < Count; ++Index)
        {
            if (lstrcmpiW(Args[Index], L"--sesion") == 0)
            {
                Seconds = std::clamp(wcstod(Args[Index + 1], nullptr), 0.0, 24.0 * 3600.0);
            }
            else if (lstrcmpiW(Args[Index], L"--perdidas") == 0)
            {
                LossTarget = std::clamp(_wtoi(Args[Index + 1]), 0, 1000);
            }
            else if (lstrcmpiW(Args[Index], L"--plantilla") == 0)
            {
                Template = FString::FromWide(Args[Index + 1]);
            }
        }
        LocalFree(Args);
        if (IsActive())
        {
            Folder = std::filesystem::temp_directory_path() / (L"FaroSesion" + std::to_wstring(GetCurrentProcessId()));
            FVirtualFileSystem::Get().Mount("/Saved", Folder);
            for (const EProjectTemplate Candidate : {EProjectTemplate::Empty, EProjectTemplate::ThirdPerson, EProjectTemplate::FirstPerson, EProjectTemplate::Platformer2D, EProjectTemplate::AudioGame})
            {
                if (Template == GetTemplateId(Candidate))
                {
                    std::filesystem::create_directories(Folder);
                    FProjectFile Created;
                    FString Error;
                    if (CreateProject({.Name = "Sesion", .Folder = Folder, .Template = Candidate}, Created, Error))
                    {
                        TemplateProject = Created.File;
                    }
                    else
                    {
                        FARO_LOG(LogSesion, Error, "Sesión: no se ha podido crear el proyecto. {}", Error);
                    }
                }
            }
        }
    }

    FAutoSession::~FAutoSession()
    {
        bStopWatching = true;
        if (Watcher.joinable())
        {
            Watcher.join();
        }
        if (IsActive())
        {
            std::error_code Ignored;
            std::filesystem::remove_all(Folder, Ignored);
        }
    }

    void FAutoSession::Begin(const FTargets& InTargets)
    {
        if (!IsActive())
        {
            return;
        }
        Targets = InTargets;
        // Después de iniciar el juego, que monta su propia carpeta.
        FVirtualFileSystem::Get().Mount(SaveGameFolder, Folder / L"Partidas");
        Start = FPlatformTime::Seconds();
        LastBeat = static_cast<int64>(GetTickCount64());
        Watcher = std::thread([this] { Watch(); });
        FARO_LOG(LogSesion, Log, "Empieza una sesión automática de {:.0f} segundos.", Seconds);
    }

    // En su propio hilo: si el del juego se para, alguien tiene que decirlo y cerrar.
    void FAutoSession::Watch()
    {
        while (!bStopWatching)
        {
            Sleep(100);
            if (static_cast<int64>(GetTickCount64()) - LastBeat > HangMilliseconds)
            {
                FARO_LOG(LogSesion, Error, "Sesión: el juego lleva {} segundos sin responder.", HangMilliseconds / 1000);
                TerminateProcess(GetCurrentProcess(), 3); // exit() esperaría al hilo que no contesta
            }
        }
    }

    uint32 FAutoSession::Random(uint32 Count)
    {
        RandomState = RandomState * 1664525u + 1013904223u; // la misma sesión cada vez
        return (RandomState >> 16) % Count;
    }

    void FAutoSession::FUsage::KeepMax(const FUsage& Other)
    {
        Objects = std::max(Objects, Other.Objects);
        Handles = std::max(Handles, Other.Handles);
        WindowObjects = std::max(WindowObjects, Other.WindowObjects);
        Megabytes = std::max(Megabytes, Other.Megabytes);
    }

    FAutoSession::FUsage FAutoSession::Measure()
    {
        FUsage Usage;
        Usage.Objects = FUObjectArray::Get().GetNumLiveObjects();
        DWORD Handles = 0;
        GetProcessHandleCount(GetCurrentProcess(), &Handles);
        Usage.Handles = Handles;
        Usage.WindowObjects = static_cast<int64>(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS)) + GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
        PROCESS_MEMORY_COUNTERS_EX Memory = {};
        Memory.cb = sizeof(Memory);
        GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&Memory), sizeof(Memory));
        Usage.Megabytes = static_cast<int64>(Memory.PrivateUsage / (1024 * 1024));
        return Usage;
    }

    void FAutoSession::ReleaseKeys(double Now)
    {
        for (const FKey Key : Held)
        {
            Targets.Input->SetButton(Key, false, Now);
        }
        Held.clear();
    }

    void FAutoSession::Tick()
    {
        if (!IsActive() || Start == 0.0)
        {
            return;
        }
        LastBeat = static_cast<int64>(GetTickCount64());
        // Cada vez: cambiar el volumen, o volver de una pérdida del dispositivo, lo pondría otra vez.
        Audio::FAudioMixSettings Silent = Audio::FAudioEngine::Get().GetMix();
        Silent.MasterVolume = 0;
        Silent.AccessibilityVolume = 0;
        Audio::FAudioEngine::Get().SetMix(Silent);

        const double Now = FPlatformTime::Seconds();
        const double Fraction = (Now - Start) / Seconds;
        if (Fraction >= 1.0)
        {
            if (!std::exchange(bClosing, true))
            {
                ReleaseKeys(Now);
                PostMessageW(static_cast<HWND>(Targets.Window->GetNativeHandle()), WM_CLOSE, 0, 0); // como quien pulsa Alt+F4
            }
            return;
        }
        if (Now >= NextMeasure)
        {
            NextMeasure = Now + 0.25;
            if (Fraction >= 0.25 && Fraction < 0.5)
            {
                Warm.KeepMax(Measure());
            }
            else if (Fraction >= 0.75)
            {
                Final.KeepMax(Measure());
            }
        }
        if (Now >= NextLog)
        {
            NextLog = Now + std::max(5.0, Seconds / 20.0);
            const FUsage Usage = Measure();
            FARO_LOG(LogSesion, Log, "Uso a los {:.0f} s: {} objetos, {} identificadores, {} de ventana, {} MB, {} pérdidas.", Now - Start, Usage.Objects, Usage.Handles,
                     Usage.WindowObjects, Usage.Megabytes, LossCount);
        }
        // Repartidas entre el 10 % y el 60 %. Con dos, una antes de medir y otra entre las dos medidas: si recrearlo todo pierde
        // algo, se verá.
        if (LossCount < LossTarget && Fraction > 0.1 + 0.5 * LossCount / std::max(LossTarget - 1, 1))
        {
            ++LossCount;
            Targets.Device->SimulateDeviceLost();
        }
        if (Now >= NextAction)
        {
            NextAction = Now + ActionInterval;
            DoSomething(Now);
        }
    }

    void FAutoSession::DoSomething(double Now)
    {
        const HWND Hwnd = static_cast<HWND>(Targets.Window->GetNativeHandle());
        ReleaseKeys(Now);
        const auto Press = [&](FKey Key)
        {
            Targets.Input->SetButton(Key, true, Now);
            Held.push_back(Key);
        };
        if (Targets.Menu->IsOpen())
        {
            // Sin Intro ni Espacio: podría elegir Salir. Se recorre un poco y se cierra.
            Press(Step++ % 4 == 0 ? EKeys::Escape : EKeys::Down);
            return;
        }
        switch (++Step % 25)
        {
        case 5:
            SaveCount += Targets.Game->SaveGame() ? 1 : 0; // en el aire no se puede: lo dice y sigue
            break;
        case 10:
            Targets.Game->LoadGame();
            break;
        case 15:
            Press(EKeys::Escape);
            break;
        case 20:
            SetWindowPos(Hwnd, nullptr, 0, 0, 800 + static_cast<int>(Random(500)), 600 + static_cast<int>(Random(300)), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            break;
        case 23:
            ShowWindow(Hwnd, SW_SHOWMINNOACTIVE);
            break;
        case 24:
            ShowWindow(Hwnd, SW_SHOWNOACTIVATE);
            break;
        default:
        {
            constexpr std::array<char, 6> Moves = {'W', 'W', 'A', 'S', 'D', 'C'};
            Press(EKeys::Letter(Moves[Random(static_cast<uint32>(Moves.size()))]));
            if (Random(4) == 0)
            {
                Press(EKeys::SpaceBar);
            }
            if (Random(6) == 0)
            {
                Targets.Game->AnnounceStatus();
                Targets.Game->AnnounceSonar();
            }
            break;
        }
        }
    }

    int FAutoSession::Finish(int32 DeviceProblems, int32 LiveDeviceObjects)
    {
        if (!IsActive())
        {
            return 0;
        }
        LastBeat = static_cast<int64>(GetTickCount64());
        FGarbageCollector::Collect();
        int32 Problems = 0;
        const auto Check = [&Problems](const char* Name, int64 Before, int64 After, int64 Allowed)
        {
            const bool bGrows = After > Before + Allowed;
            Problems += bGrows ? 1 : 0;
            if (bGrows)
            {
                FARO_LOG(LogSesion, Error, "Sesión: {} han crecido de {} a {}: hay una fuga.", Name, Before, After);
            }
            else
            {
                FARO_LOG(LogSesion, Log, "Sesión: {}, de {} a {}.", Name, Before, After);
            }
        };
        // Los márgenes cubren lo que va y viene (partículas, sonidos, cachés del controlador), no un goteo.
        Check("objetos del motor", Warm.Objects, Final.Objects, 64);
        // Los controladores gráficos dejan un evento por cada pareja de sombreadores usada en un dispositivo que se destruye
        // (medido con un programa mínimo, sin el motor; con WARP no pasa). El motor usa unas quince.
        Check("identificadores de Windows", Warm.Handles, Final.Handles, 12 + 16 * static_cast<int64>(std::max(LossTarget - 1, 0)));
        Check("objetos de ventana", Warm.WindowObjects, Final.WindowObjects, 8);
        Check("megabytes de memoria", Warm.Megabytes, Final.Megabytes, 32);
        Check("objetos del motor tras cerrar", 0, FUObjectArray::Get().GetNumLiveObjects(), 0);
        Check("objetos de Direct3D tras cerrar", 0, std::max(LiveDeviceObjects, 0), 0);
        Check("avisos de Direct3D", 0, DeviceProblems, 0);
        if (Warm.Handles == 0 || Final.Handles == 0 || !bClosing)
        {
            FARO_LOG(LogSesion, Error, "Sesión: se ha cerrado antes de tiempo, o es demasiado corta para medir.");
            ++Problems;
        }
        if (LiveDeviceObjects < 0)
        {
            FARO_LOG(LogSesion, Log, "Sesión: sin la capa de depuración de Direct3D no se pueden ver sus avisos. Usa la configuración Debug.");
        }
        FARO_LOG(LogSesion, Log, "Sesión terminada: {} acciones, {} partidas guardadas, {} pérdidas de la tarjeta gráfica, {} problemas.", Step, SaveCount, LossCount, Problems);
        return Problems == 0 ? 0 : 2;
    }
}
