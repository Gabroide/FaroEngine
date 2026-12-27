// ProjectRuntime.h — un proyecto jugándose en el Runtime (etapa 14A): Runtime.exe --proyecto <archivo.faroproject>.
//
// Las reglas del juego están en FProjectGame (Engine), sin ventanas. Aquí, lo que falta para verlo y oírlo: las mallas, los
// sonidos y demás assets de su carpeta Content, y el cuerpo animado.
#pragma once

#include "Assets/AssetRegistry.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Project/ProjectFile.h"
#include "Project/ProjectGame.h"
#include "RuntimeGame.h"

namespace Faro
{
    class FProjectRuntime final : public FRuntimeGame
    {
    public:
        explicit FProjectRuntime(std::filesystem::path InFile) : File(std::move(InFile)) {}
        ~FProjectRuntime() override;

        bool Initialize(FWindow& Window, const FInputDemo& Input, FAnnounceFunction InAnnounce) override;
        void Shutdown() override;
        void Tick(double DeltaSeconds, bool bPaused) override;
        void LoadMeshes(Renderer::FMeshScene& Scene) override;
        [[nodiscard]] FString DescribeScene() const override;
        [[nodiscard]] FString BuildStatusText(bool bLive = true) const override { return Game.BuildStatusText(bLive); }
        [[nodiscard]] FString GetInstructions() const override;
        void AnnounceSonar() override { Announce(Game.DescribeSurroundings(), ECue::None, "Faro.Consulta"); }
        [[nodiscard]] int32 GetBeaconCount() const override { return Game.GetGoalCount(); }
        [[nodiscard]] int32 GetVisitedBeaconCount() const override { return Game.GetReachedCount(); }
        void SetAccessibility(const FGameAccessibilitySettings& Settings) override;

        // Si Initialize ha fallado, por qué: una frase para leer en voz alta.
        [[nodiscard]] const FString& GetProblem() const noexcept { return Problem; }
        [[nodiscard]] const FString& GetName() const noexcept { return Project.Name; }

    private:
        [[nodiscard]] UWorld* GetWorld() const override { return Game.GetWorld(); }
        [[nodiscard]] float GetGroundHalfExtent() const override;
        [[nodiscard]] bool IsFirstPerson() const override { return Game.GetView() == EGameView::FirstPerson; }
        void SetLoaders();

        std::filesystem::path File;
        FProjectFile Project;
        FString Problem;
        FAssetRegistry Assets{FVirtualFileSystem::Get()};
        FProjectGame Game;
    };
}
