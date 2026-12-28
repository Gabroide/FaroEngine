// PackageJob.h — empaquetar sin bloquear el editor: compilar el Runtime y montar la carpeta (etapa 14C).
//
// MSBuild trabaja en el hilo de FGameModuleBuilder; montar el paquete, en otro de aquí. Quien lo usa pregunta de vez en
// cuando con Poll, desde un solo hilo. Sin ventanas: lo usan igual la interfaz y Editor.exe --empaquetar.
#pragma once

#include <atomic>
#include <mutex>
#include <optional>
#include <thread>

#include "GameModuleBuilder.h"
#include "Project/ProjectPackager.h"

namespace Faro::Editor
{
    struct FPackageJobResult
    {
        bool bSuccess = false;
        bool bCancelled = false;
        FPackageResult Package;
        FString Error; // qué ha pasado y qué hacer
        TArray<Scripting::FBuildDiagnostic> BuildErrors; // si lo que ha fallado es la compilación
    };

    struct FPackageState
    {
        EPackagePhase Phase = EPackagePhase::Building;
        int32 Percent = 0; // de todo el trabajo; nunca baja
    };

    class FPackageJob
    {
    public:
        FPackageJob() = default;
        ~FPackageJob(); // cancela y espera
        FPackageJob(const FPackageJob&) = delete;
        FPackageJob& operator=(const FPackageJob&) = delete;

        // EngineRoot: la carpeta de FaroEngine.sln. Warnings: lo que ya se sabe del proyecto; sale delante en los avisos del
        // resultado. Falso si ya hay uno en marcha.
        bool Start(const FProjectFile& Project, const std::filesystem::path& Destination, const std::filesystem::path& EngineRoot, TArray<FString> Warnings = {});
        [[nodiscard]] bool IsRunning() const noexcept { return bBusy; }
        void Cancel();
        [[nodiscard]] FPackageState GetState() const;
        // Pasa de compilar a montar. El resultado, una sola vez, cuando termina.
        [[nodiscard]] std::optional<FPackageJobResult> Poll();

    private:
        [[nodiscard]] std::optional<FPackageJobResult> OnBuilt(const Scripting::FGameBuildResult& Build);

        FPackageRequest Request;
        TArray<FString> Warnings;
        std::filesystem::path EngineRoot;
        Scripting::FGameModuleBuilder Builder;
        std::thread Worker;
        bool bBusy = false;
        std::atomic<bool> bCancel{false};
        mutable std::mutex Mutex; // protege lo de abajo
        FPackageState State;
        std::optional<FPackageJobResult> Result;
    };

    // Los errores de accesibilidad del proyecto guardado: primero un resumen y luego uno por línea. Vacío si no hay errores;
    // los avisos solo se cuentan. No impide empaquetar: hay quien empaqueta para probar algo a medias. Desde el hilo principal,
    // porque carga los niveles y las interfaces.
    [[nodiscard]] TArray<FString> FindPackageAccessibilityErrors(const FProjectFile& Project);

    // Las DLL que hay que repartir: las de la versión más nueva. Vacía si Visual Studio no las tiene.
    [[nodiscard]] std::filesystem::path FindRuntimeLibraries(const std::filesystem::path& VisualStudio);

    // Un error de compilación, contado a quien solo quería empaquetar su juego.
    [[nodiscard]] FString DescribePackageBuildError(const TArray<Scripting::FBuildDiagnostic>& Errors);

    // Cuándo se dice el progreso: al cambiar de fase y cada 10 %. Decir cada 1 % no dejaría trabajar.
    class FPackageProgressAnnouncer
    {
    public:
        // Vacío si no hay nada nuevo que decir.
        [[nodiscard]] FString Update(const FPackageState& State);

    private:
        std::optional<EPackagePhase> LastPhase;
        int32 LastStep = 0;
    };
}
