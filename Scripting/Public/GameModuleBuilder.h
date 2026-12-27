// GameModuleBuilder.h — compila un módulo de juego con MSBuild sin bloquear el editor (etapa 11A).
//
// Un hilo busca MSBuild, lo lanza y espera; la interfaz consulta Poll() y sigue respondiendo.
// Los errores se leen de un archivo de registro que MSBuild escribe en UTF-8: por la salida
// estándar llegarían en la página de códigos de la consola y las tildes se perderían.
#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

#include "BuildOutput.h"

namespace Faro::Scripting
{
    struct FGameBuildRequest
    {
        std::filesystem::path Project; // .vcxproj
        // Ejecutable que cargará la DLL, sin extensión: enlaza contra su Editor.lib.
        FString Host = "Editor"; // vacío = el proyecto no es un módulo de juego
        FString Configuration; // vacía = la de este mismo programa
        // Dónde se trabaja, y desde dónde se cuentan las rutas de los errores. Vacía = la del .vcxproj.
        std::filesystem::path Root;
    };

    struct FGameBuildResult
    {
        bool bSuccess = false;
        bool bCancelled = false;
        TArray<FBuildDiagnostic> Errors; // si falla, siempre hay al menos uno
        std::filesystem::path Module; // la DLL
        std::filesystem::path VisualStudio; // con el que se ha compilado: de él salen las bibliotecas que se distribuyen (14C)
        double Seconds = 0.0;
    };

    class FGameModuleBuilder
    {
    public:
        FGameModuleBuilder() = default;
        ~FGameModuleBuilder(); // cancela y espera
        FGameModuleBuilder(const FGameModuleBuilder&) = delete;
        FGameModuleBuilder& operator=(const FGameModuleBuilder&) = delete;

        // OnFinished se llama DESDE EL HILO: solo
        // debe despertar a la interfaz. Falso si ya hay una compilación en marcha.
        bool Start(const FGameBuildRequest& Request, std::function<void()> OnFinished = {});
        [[nodiscard]] bool IsRunning() const noexcept { return bBusy; }
        // El resultado, una sola vez, cuando termina.
        [[nodiscard]] std::optional<FGameBuildResult> Poll();
        void Cancel();
        // Proyectos ya terminados de esta compilación. MSBuild no dice cuántos faltan, pero quien lo lanza sí lo sabe.
        [[nodiscard]] int32 GetFinishedProjects() const noexcept { return FinishedProjects; }

    private:
        [[nodiscard]] FGameBuildResult Run(const FGameBuildRequest& Request);
        // Falso si no se pudo lanzar o se canceló.
        // OnWait se llama cada poco mientras trabaja.
        bool RunProcess(const std::wstring& CommandLine, void* Output, uint32& OutExitCode, const std::function<void()>& OnWait = {});

        std::thread Worker;
        bool bBusy = false; // solo lo toca la interfaz
        std::mutex Mutex; // protege Result y Job
        std::optional<FGameBuildResult> Result;
        void* Job = nullptr; // HANDLE del grupo de procesos en marcha
        std::atomic<bool> bCancel{false};
        std::atomic<int32> FinishedProjects{0};
    };
}
