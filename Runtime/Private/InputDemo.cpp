// InputDemo.cpp — acciones de ejemplo, remapeo y opciones de accesibilidad de la entrada.
#include "InputDemo.h"

#include "FileSystem/VirtualFileSystem.h"
#include "Log.h"
#include "Paths.h"
#include "Window.h"
#include "PlatformTime.h"

FARO_DEFINE_LOG_CATEGORY(LogInputDemo, Log);

namespace Faro
{
    namespace
    {
        constexpr std::string_view SettingsPath = "/Saved/Config/Input.json";

        // Intervalo mínimo entre actualizaciones del título por cambio de acción activa.
        constexpr double ActiveBroadcastInterval = 0.25;
    }

    bool FInputDemo::Initialize(FWindow& Window, FAnnounceFunction InAnnounce)
    {
        AnnounceFunction = std::move(InAnnounce);

        FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
        if (!FileSystem.IsMounted("/Saved"))
        {
            FileSystem.Mount("/Saved", FPaths::GetExecutableDir() / L"Saved");
        }

        FString ConfigError;
        if (LoadInputConfig(GetInputConfigFile(), Config, ConfigError))
        {
            Config.Apply(Mapper, Contexts);
        }
        else
        {
            // Sin acciones no se puede jugar, pero la ventana y sus menús siguen respondiendo: hay que decirlo.
            FARO_LOG(LogInputDemo, Error, "{}", ConfigError);
            Announce(ConfigError);
        }
        if (Mapper.LoadSettings(SettingsPath))
        {
            FARO_LOG(LogInputDemo, Log, "Ajustes de entrada cargados: {} remapeos, mantener o conmutar {}.",
                     Mapper.GetSettings().Remaps.size(), Mapper.GetSettings().Accessibility.bHoldToToggle ? "activado" : "desactivado");
        }
        FARO_LOG(LogInputDemo, Log, "Saltar está asignado a: {}.", DescribeKeys("Saltar"));

        // Registro de cada acción: así la consola "imprime" la acción activa.
        for (const std::unique_ptr<FInputAction>& ActionPointer : Mapper.GetActions())
        {
            FInputAction* Action = ActionPointer.get();
            Action->OnStarted.Add([Action](const FInputActionValue& Value) {
                if (Action->GetValueType() == EInputValueType::Digital)
                {
                    FARO_LOG(LogInputDemo, Log, "Acción iniciada: {}.", Action->GetDisplayName());
                }
                else
                {
                    FARO_LOG(LogInputDemo, Log, "Acción iniciada: {} (X {:.2f}, Y {:.2f}).", Action->GetDisplayName(), Value.Value.X,
                             Value.Value.Y);
                }
            });
            Action->OnCompleted.Add(
                [Action](const FInputActionValue&) { FARO_LOG(LogInputDemo, Log, "Acción terminada: {}.", Action->GetDisplayName()); });
        }

        // Quitar una acción del archivo solo debe quitar esa acción.
        const auto OnAction = [this](FName Name, std::function<void()> Function)
        {
            if (FInputAction* const Action = Mapper.FindAction(Name))
            {
                Action->OnStarted.Add([Function = std::move(Function)](const FInputActionValue&) { Function(); });
            }
        };
        OnAction("RemapearSalto", [this] { StartCapture(JumpTarget); });
        OnAction("AlternarConmutar", [this] { ToggleHoldMode(); });
        OnAction("RestablecerAsignaciones", [this] { ResetBindings(); });
        OnAction("AbrirMenu", [this] { OnMenuRequested.Broadcast(); });
        OnAction("LeerEstado", [this] { OnReadStatusRequested.Broadcast(); });
        OnAction("CallarNarrador", [this] { OnSilenceRequested.Broadcast(); });
        OnAction("Sonar", [this] { OnSonarRequested.Broadcast(); });
        OnAction("GuardarPartida", [this] { OnSaveRequested.Broadcast(); });
        OnAction("CargarPartida", [this] { OnLoadRequested.Broadcast(); });

        // Las mismas órdenes en el menú de la ventana: accesibles solo con el ratón.
        Window.AddSystemMenuCommand("Remapear &Saltar, o cancelar\tF2", [this] { IsCapturing() ? CancelCapture() : StartCapture(JumpTarget); });
        Window.AddSystemMenuCommand("Mantener o conm&utar\tF3", [this] { ToggleHoldMode(); });
        Window.AddSystemMenuCommand("Restablecer &asignaciones\tF4", [this] { ResetBindings(); });

        Device.OnGamepadConnectionChanged.Add([this](int32 Index, bool bConnected) {
            Announce(FString::Printf("Mando {} {}.", Index + 1, bConnected ? "conectado" : "desconectado"));
        });
        // Al cambiar de ventana se cancela la captura: si no, al volver, la primera pulsación
        // (por ejemplo, el clic para recuperar el foco) se asignaría a la acción sin querer.
        // El estado conmutado (Agacharse) se conserva a propósito: quien lo activó con una
        // pulsación no debe tener que repetirla por haber consultado otra ventana.
        Device.OnFocusChanged.Add([this](bool bFocused) {
            if (!bFocused && Remapping.IsActive())
            {
                Remapping.Cancel();
                Announce("Remapeo cancelado al cambiar de ventana.");
            }
        });
        return Device.Attach(Window);
    }

    void FInputDemo::StartCapture(const FRemapTarget& Target)
    {
        if (const FString Instruction = Remapping.Start(Target, FPlatformTime::Seconds()); !Instruction.IsEmpty())
        {
            Announce(Instruction);
        }
    }

    void FInputDemo::CancelCapture()
    {
        if (Remapping.IsActive())
        {
            Remapping.Cancel();
            Announce(FARO_TEXT("Controles", "Cancelado", "Cambio cancelado.").ToString());
        }
    }

    void FInputDemo::ToggleHoldMode()
    {
        bool& bToggle = Mapper.GetOptions().bHoldToToggle;
        bToggle = !bToggle;
        const FString Saved = SaveSettings();
        Announce(FString(bToggle ? "Mantener se convierte en conmutar: Agacharse se activa y desactiva con cada pulsación."
                                 : "Mantener vuelve a ser mantener: Agacharse dura mientras se pulsa.") +
                 Saved);
    }

    void FInputDemo::ResetBindings()
    {
        Remapping.Cancel();
        Mapper.ResetRemaps();
        const FString Saved = SaveSettings();
        OnBindingsChanged.Broadcast();
        Announce(FString::Printf("Asignaciones restablecidas. Saltar: {}.", DescribeKeys("Saltar")) + Saved);
    }

    void FInputDemo::Shutdown()
    {
        Device.Detach();
    }

    void FInputDemo::Tick()
    {
        Device.Poll();
        if (Remapping.IsActive())
        {
            HandleCapture();
            Mapper.Update(NeutralState, FPlatformTime::Seconds());
            bWaitForRelease = true; // la tecla recién elegida, o el Escape que cancela, no deben hacer nada más
        }
        else if (const double Time = FPlatformTime::Seconds(); UIInput && UIInput(Device.GetState(), Time, Mapper.GetSettings().Accessibility))
        {
            Mapper.Update(NeutralState, Time);
            bWaitForRelease = true;
        }
        else
        {
            bWaitForRelease = bWaitForRelease && IsAnyButtonDown(Device.GetState());
            Mapper.Update(bWaitForRelease ? NeutralState : Device.GetState(), Time);
        }
        Device.EndFrame();

        const FString Description = DescribeActiveActions();
        if (Description != LastActiveDescription)
        {
            LastActiveDescription = Description;
            bActiveChangePending = true;
        }
        const double Now = FPlatformTime::Seconds();
        if (bActiveChangePending && Now >= NextActiveBroadcast)
        {
            bActiveChangePending = false;
            NextActiveBroadcast = Now + ActiveBroadcastInterval;
            OnActiveActionsChanged.Broadcast();
        }
    }

    void FInputDemo::HandleCapture()
    {
        FRemapEvent Event = Remapping.Update(Device.GetState(), FPlatformTime::Seconds());
        if (Event.Result == ERemapResult::Assigned)
        {
            Event.Message += SaveSettings(); // en la misma frase: dos avisos seguidos se pisarían
            OnBindingsChanged.Broadcast();
        }
        if (Event.Result != ERemapResult::None)
        {
            Announce(Event.Message);
        }
    }

    bool FInputDemo::IsActionKeyDown(FName Action) const
    {
        for (const std::unique_ptr<FInputMappingContext>& Context : Contexts)
        {
            for (int32 Slot = 0; const FKeyMapping* const Mapping = Context->FindMapping(Action, Slot); ++Slot)
            {
                if (Device.GetState().GetValue(Mapping->Key) >= FInputMapper::ActuationThreshold)
                {
                    return true;
                }
            }
        }
        return false;
    }

    void FInputDemo::Announce(const FString& Message)
    {
        FARO_LOG(LogInputDemo, Log, "{}", Message);
        if (AnnounceFunction)
        {
            AnnounceFunction(Message);
        }
    }

    FString FInputDemo::SaveSettings()
    {
        if (Mapper.SaveSettings(SettingsPath))
        {
            FARO_LOG(LogInputDemo, Log, "Ajustes de entrada guardados en {}.", SettingsPath);
            return FString();
        }
        return FARO_TEXT("Controles", "NoGuardadas", " Las teclas no se han podido guardar en el disco: al cerrar el juego se perderán.").ToString();
    }

    void FInputDemo::Save()
    {
        if (const FString Problem = SaveSettings(); !Problem.IsEmpty())
        {
            Announce(Problem);
        }
    }

    FString FInputDemo::DescribeKeys(FName ActionName) const
    {
        FString Result;
        for (const std::unique_ptr<FInputMappingContext>& Context : Contexts)
        {
            for (int32 Slot = 0; const FKeyMapping* const Mapping = Context->FindMapping(ActionName, Slot); ++Slot)
            {
                Result += (Result.IsEmpty() ? FString() : FString(", ")) + Mapping->Key.GetDisplayName();
                if (Mapping->Trigger == EInputTrigger::DoubleTap)
                {
                    Result += FARO_TEXT("Controles", "DosToques", " (dos toques)").ToString();
                }
            }
        }
        return Result;
    }

    FString FInputDemo::DescribeActiveActions() const
    {
        FString Result;
        for (const std::unique_ptr<FInputAction>& Action : Mapper.GetActions())
        {
            if (Action->IsActive())
            {
                if (!Result.IsEmpty())
                {
                    Result.Append(", ");
                }
                Result += Action->GetDisplayName();
            }
        }
        return Result.IsEmpty() ? FString("ninguna") : Result;
    }

    FString FInputDemo::BuildStatusText() const
    {
        FString Gamepads;
        for (int32 Index = 0; Index < FInputDevice::MaxGamepads; ++Index)
        {
            if (Device.IsGamepadConnected(Index))
            {
                Gamepads.Append(Gamepads.IsEmpty() ? "" : ", ");
                Gamepads += FString::Printf("{}", Index + 1);
            }
        }
        const FString JumpKeys = DescribeKeys("Saltar");
        return FString::Printf(
            "Acciones activas: {}.\n"
            "Saltar: {}.\n"
            "Mandos conectados: {}. Mantener o conmutar: {}.\n"
            "{}"
            "{}\n"
            "Remapear Saltar: F2 o botón Vista. Mantener o conmutar: F3 o doble toque de la palanca izquierda. "
            "Restablecer asignaciones: F4 o doble toque de la palanca derecha. "
            "Las tres órdenes están también en el menú de la ventana (Alt+Espacio o clic en el icono). Las demás teclas se cambian en Opciones, Controles, dentro del menú del juego.",
            DescribeActiveActions(), JumpKeys, Gamepads.IsEmpty() ? FString("ninguno") : Gamepads,
            Mapper.GetSettings().Accessibility.bHoldToToggle ? "conmutar" : "mantener",
            Remapping.IsActive() ? "Esperando la tecla nueva (Escape o Start cancelan).\n" : "", DescribeGameControls());
    }

    FString FInputDemo::DescribeGameControls() const
    {
        FString Result;
        for (const FInputActionDesc& Action : Config.Actions)
        {
            const FInputContextDesc* const Interface = Config.FindContext("Interfaz");
            if (Interface != nullptr && Config.FindBinding(Interface->Name, Action.Name, 0) != nullptr)
            {
                continue; // las de los menús las explica el menú
            }
            Result += FString::Printf("{}: {}. ", Action.DisplayName, DescribeKeys(Action.Name));
        }
        return Result + FARO_TEXT("Controles", "TeclasVentana",
                                  "F5: pausa. F6: cuándo habla el narrador. F7: leer el estado. F8: sonar. F9, + y -: volúmenes. Control: callar al narrador.")
                            .ToString();
    }
}
