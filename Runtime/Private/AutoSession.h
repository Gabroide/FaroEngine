// AutoSession.h — sesión que se juega sola para buscar fugas y cuelgues (etapa 15A).
//
//   Runtime.exe --sesion 120 [--proyecto <archivo.faroproject> | --plantilla <ThirdPerson, AudioGame…>]
//
// Durante esos segundos pulsa teclas al azar, guarda y carga, abre y cierra el menú, cambia el tamaño de la ventana, la
// minimiza y simula que se pierde la tarjeta gráfica. Al final compara lo que ocupa el juego con lo que ocupaba después
// de calentar. Recorre el programa entero (ventana, GPU, sonido, lectores), que es lo que no hacen las pruebas de Tests.
//
// Código de salida: 0, todo bien; 2, hay fugas o avisos de Direct3D (el registro dice cuáles); 3, se ha colgado.
// No molesta ni toca nada de quien la lanza: no toma el foco, no suena y guarda en una carpeta temporal.
#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <thread>
#include <vector>

#include "CoreTypes.h"
#include "InputKeys.h"
#include "String/FaroString.h"

namespace Faro
{
    class FInputState;
    class FMenuDemo;
    class FRuntimeGame;
    class FWindow;
    namespace Renderer
    {
        class FRenderDevice;
    }

    class FAutoSession
    {
    public:
        struct FTargets
        {
            FWindow* Window = nullptr;
            FInputState* Input = nullptr;
            FRuntimeGame* Game = nullptr;
            FMenuDemo* Menu = nullptr;
            Renderer::FRenderDevice* Device = nullptr;
        };

        // Lee --sesion. Si está, monta ya la carpeta temporal donde se guardará todo: va antes que quien lea opciones.
        FAutoSession();
        ~FAutoSession();
        FAutoSession(const FAutoSession&) = delete;
        FAutoSession& operator=(const FAutoSession&) = delete;

        [[nodiscard]] bool IsActive() const noexcept { return Seconds > 0.0; }
        // El proyecto recién creado de --plantilla, en la carpeta temporal; vacío si no se pidió.
        [[nodiscard]] const std::filesystem::path& GetTemplateProject() const noexcept { return TemplateProject; }
        void Begin(const FTargets& InTargets); // con todo iniciado, antes del bucle
        void Tick();                          // al principio del fotograma, antes de leer la entrada
        // Con todo cerrado menos el dispositivo de audio. Devuelve el código de salida del programa.
        [[nodiscard]] int Finish(int32 DeviceProblems, int32 LiveDeviceObjects);

    private:
        // Lo que no debería crecer.
        struct FUsage
        {
            int64 Objects = 0;
            int64 Handles = 0;
            int64 WindowObjects = 0; // de GDI y de USER
            int64 Megabytes = 0;
            void KeepMax(const FUsage& Other);
        };
        [[nodiscard]] static FUsage Measure();
        void ReleaseKeys(double Now);
        void DoSomething(double Now);
        void Watch();
        [[nodiscard]] uint32 Random(uint32 Count);

        FTargets Targets;
        std::filesystem::path Folder;
        std::filesystem::path TemplateProject;
        double Seconds = 0.0;
        double Start = 0.0;
        double NextAction = 0.0;
        double NextMeasure = 0.0;
        double NextLog = 0.0;
        int32 Step = 0;
        int32 LossTarget = 2; // --perdidas: con muchas se distingue lo que se pierde en cada una
        int32 LossCount = 0;
        int32 SaveCount = 0;
        uint32 RandomState = 15;
        bool bClosing = false;
        std::vector<FKey> Held;
        FUsage Warm;  // el máximo del segundo cuarto de la sesión
        FUsage Final; // y el del último
        std::atomic<int64> LastBeat = 0;
        std::atomic<bool> bStopWatching = false;
        std::thread Watcher;
    };
}
