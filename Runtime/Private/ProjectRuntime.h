// ProjectRuntime.h — un proyecto jugándose en el Runtime (etapa 14A): Runtime.exe --proyecto <archivo.faroproject>.
//
// Las reglas del juego están en FProjectGame (Engine), sin ventanas. Aquí, lo que falta para verlo y oírlo: las mallas, los
// sonidos y demás assets de su carpeta Content, y el cuerpo animado. En un juego empaquetado (14C) los assets ya están cocinados.
#pragma once

#include "Assets/AssetCooker.h"
#include "Assets/AssetRegistry.h"
#include "Assets/SoundLibrary.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Project/ProjectFile.h"
#include "Project/ProjectGame.h"
#include "RuntimeGame.h"

namespace Faro
{
    class FProjectRuntime final : public FRuntimeGame
    {
    public:
        // bInPackaged: viene con el ejecutable, así que los assets tienen que estar cocinados.
        FProjectRuntime(std::filesystem::path InFile, bool bInPackaged) : File(std::move(InFile)), bPackaged(bInPackaged) {}
        ~FProjectRuntime() override;

        bool Initialize(FWindow& Window, const FInputDemo& Input, FAnnounceFunction InAnnounce) override;
        void Shutdown() override;
        void Tick(double DeltaSeconds, bool bPaused) override;
        void LoadMeshes(Renderer::FMeshScene& Scene) override;
        [[nodiscard]] FString DescribeScene() const override;
        [[nodiscard]] FString BuildStatusText(bool bLive = true) const override { return Game.BuildStatusText(bLive); }
        [[nodiscard]] FString GetInstructions() const override;
        void AnnounceSonar() override { Announce(Game.DescribeSurroundings(), ECue::None, "Faro.Consulta"); }
        [[nodiscard]] bool CanSaveGame() const override { return true; }
        bool SaveGame() override { return Game.SaveToSlot(); }
        bool LoadGame() override { return Game.LoadFromSlot(); }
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
        [[nodiscard]] static FString DescribeDamagedPackage();
        void MountSaves() const;
        bool OpenAssets(); // falso si faltan los cocinados de un juego empaquetado
        void SetLoaders();

        std::filesystem::path File;
        bool bPackaged = false;
        FProjectFile Project;
        FString Problem;
        FAssetRegistry Assets{FVirtualFileSystem::Get()};
        FCookedAssets Cooked; // en su lugar, si el juego está empaquetado
        FSoundLibrary::FPathResolver FindAsset;
        FAssetLoader LoadAsset;
        FProjectGame Game;
    };
}
