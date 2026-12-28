// ProjectPlay.h — jugar una plantilla sin ventanas, con teclas simuladas. Lo usan las pruebas de proyectos (14A), de partidas
// guardadas y de estabilidad (15A).
#pragma once

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "FileSystem/VirtualFileSystem.h"
#include "GameFramework/Character.h"
#include "Input/InputConfig.h"
#include "Project/ProjectGame.h"
#include "Project/ProjectTemplates.h"

namespace Faro::Tests
{
    inline constexpr float Frame = 1.0f / 60.0f;

    struct FTempFolder
    {
        std::filesystem::path Path;
        // Con el número del proceso: así se pueden ejecutar varias tandas de pruebas a la vez.
        explicit FTempFolder(const wchar_t* Name)
            : Path(std::filesystem::temp_directory_path() / (Name + std::to_wstring(GetCurrentProcessId())))
        {
            std::error_code Ignored;
            std::filesystem::remove_all(Path, Ignored);
            std::filesystem::create_directories(Path);
        }
        ~FTempFolder()
        {
            std::error_code Ignored;
            std::filesystem::remove_all(Path, Ignored);
        }
    };

    // Una partida con el teclado de serie del motor.
    struct FPlay
    {
        FInputConfig Config;
        std::vector<std::unique_ptr<FInputMappingContext>> Contexts;
        FInputMapper Mapper;
        FInputState State;
        FProjectGame Game; // antes de Mapper en el cierre
        TArray<FString> Messages;
        double Now = 0.0;
        bool bStarted = false;

        explicit FPlay(EProjectTemplate Template)
        {
            FJsonValue Level;
            const FTempFolder Folder(L"FaroPartidaPrueba");
            FVirtualFileSystem& Files = FVirtualFileSystem::Get();
            Files.Mount("/PartidaPrueba", Folder.Path);
            if (BuildTemplateLevel(Template, Level) && Files.WriteTextFile("/PartidaPrueba/Nivel.json", Level.ToString(true).View()))
            {
                Begin("/PartidaPrueba/Nivel.json");
            }
            Files.Unmount("/PartidaPrueba");
        }
        // Un nivel guardado, por ejemplo el de un proyecto ya montado (15C).
        explicit FPlay(std::string_view LevelPath) { Begin(LevelPath); }
        void Begin(std::string_view LevelPath)
        {
            FString Error;
            if (LoadInputConfig(GetInputConfigFile(), Config, Error))
            {
                Config.Apply(Mapper, Contexts);
                bStarted = Game.Start(LevelPath, Mapper, [this](const FString& Text, EGameCue, const char*) { Messages.push_back(Text); }, Error);
            }
        }
        void Step()
        {
            Mapper.Update(State, Now);
            Game.Tick(Frame);
            State.EndFrame();
            Now += Frame;
        }
        void Hold(FKey Key, bool bDown) { State.SetButton(Key, bDown, Now); }
        void Wait(float Seconds)
        {
            for (float Time = 0.0f; Time < Seconds; Time += Frame)
            {
                Step();
            }
        }
        [[nodiscard]] FVector3 Feet() const { return Game.GetCharacter()->GetActorLocation(); }
        [[nodiscard]] bool Said(std::string_view Text) const
        {
            return std::ranges::any_of(Messages, [Text](const FString& Message) { return Message.Contains(Text); });
        }
        // Mira hacia cada punto y anda con W. Falso si se queda por el camino.
        bool Follow(std::initializer_list<FVector2> Points)
        {
            Hold(EKeys::Letter('W'), true);
            bool bArrived = true;
            for (const FVector2& Point : Points)
            {
                const auto Distance = [&] { return std::hypot(Point.X - Feet().X, Point.Y - Feet().Y); };
                for (int32 Count = 0; Count < 60 * 12 && Distance() > 40.0f; ++Count)
                {
                    const float Yaw = FMath::RadiansToDegrees(std::atan2(Point.Y - Feet().Y, Point.X - Feet().X));
                    Game.GetPlayer()->SetControlRotation(FRotator(0.0f, Yaw, 0.0f));
                    Step();
                }
                bArrived = bArrived && Distance() <= 40.0f;
            }
            Hold(EKeys::Letter('W'), false);
            Wait(0.5f);
            return bArrived;
        }
    };
}
