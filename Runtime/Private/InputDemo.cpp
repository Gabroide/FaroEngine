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

        FInputModifiers Modifiers(float DeadZone = 0.0f, bool bInvert = false, bool bToYAxis = false, float Scale = 1.0f)
        {
            FInputModifiers Result;
            Result.DeadZone = DeadZone;
            Result.bInvert = bInvert;
            Result.bToYAxis = bToYAxis;
            Result.Scale = Scale;
            return Result;
        }

        // Zona muerta de las palancas por defecto: el jugador podrá cambiarla con la UI de 12D.
        constexpr float StickDeadZone = 0.25f;
        // Tiempo máximo esperando la tecla nueva del remapeo.
        constexpr double CaptureTimeout = 10.0;
        // Intervalo mínimo entre actualizaciones del título por cambio de acción activa.
        constexpr double ActiveBroadcastInterval = 0.25;
    }

    FInputDemo::FInputDemo()
    {
        FInputAction& Move = Mapper.AddAction("Mover", "Mover", EInputValueType::Axis2D);
        FInputAction& Look = Mapper.AddAction("Mirar", "Mirar", EInputValueType::Axis2D);
        Mapper.AddAction("Girar", "Girar la cámara", EInputValueType::Axis2D);
        Mapper.AddAction("CentrarCamara", "Centrar la cámara", EInputValueType::Digital);
        Mapper.AddAction("Saltar", "Saltar", EInputValueType::Digital);
        Mapper.AddAction("Disparar", "Disparar", EInputValueType::Digital);
        Mapper.AddAction("Agacharse", "Agacharse", EInputValueType::Digital).bAllowToggle = true;
        Mapper.AddAction("Interactuar", "Interactuar", EInputValueType::Digital);
        Mapper.AddAction("Inspeccionar", "Inspeccionar", EInputValueType::Digital);
        Mapper.AddAction("RemapearSalto", "Remapear salto", EInputValueType::Digital);
        Mapper.AddAction("AlternarConmutar", "Alternar mantener o conmutar", EInputValueType::Digital);
        Mapper.AddAction("RestablecerAsignaciones", "Restablecer asignaciones", EInputValueType::Digital);
        Mapper.AddAction("AbrirMenu", "Abrir el menú", EInputValueType::Digital);
        Mapper.AddAction("LeerEstado", "Leer estado", EInputValueType::Digital);
        Mapper.AddAction("CallarNarrador", "Callar al narrador", EInputValueType::Digital);
        Mapper.AddAction("Sonar", "Sonar", EInputValueType::Digital);
        static_cast<void>(Move);
        static_cast<void>(Look);

        // Mover: W/S van al eje Y; S y A invierten.
        GameContext.Map("Mover", EKeys::Letter('W'), Modifiers(0.0f, false, true));
        GameContext.Map("Mover", EKeys::Letter('S'), Modifiers(0.0f, true, true));
        GameContext.Map("Mover", EKeys::Letter('A'), Modifiers(0.0f, true));
        GameContext.Map("Mover", EKeys::Letter('D'));
        GameContext.Map("Mover", EKeys::GamepadLeftX, Modifiers(StickDeadZone));
        GameContext.Map("Mover", EKeys::GamepadLeftY, Modifiers(StickDeadZone, false, true));
        // Solo ratón (05C): mantener el botón izquierdo avanza hacia donde mira la cámara, y el
        // ratón gira la cámara. Con el derecho (Saltar) y el central (Agacharse) se juega entero.
        GameContext.Map("Mover", EKeys::MouseLeft, Modifiers(0.0f, false, true));

        // Mirar: el ratón da píxeles (Y positiva hacia abajo, por eso se invierte). Es un
        // desplazamiento por fotograma; la palanca y las flechas van en "Girar" (una velocidad).
        GameContext.Map("Mirar", EKeys::MouseX, Modifiers(0.0f, false, false, 0.1f));
        GameContext.Map("Mirar", EKeys::MouseY, Modifiers(0.0f, true, true, 0.1f));
        // Girar: flechas a izquierda y derecha giran; arriba y abajo inclinan la vista. Así, con el
        // teclado solo, WASD mueve y las flechas miran (como la palanca derecha).
        GameContext.Map("Girar", EKeys::Left, Modifiers(0.0f, true));
        GameContext.Map("Girar", EKeys::Right);
        GameContext.Map("Girar", EKeys::Up, Modifiers(0.0f, false, true));
        GameContext.Map("Girar", EKeys::Down, Modifiers(0.0f, true, true));
        GameContext.Map("Girar", EKeys::GamepadRightX, Modifiers(StickDeadZone));
        GameContext.Map("Girar", EKeys::GamepadRightY, Modifiers(StickDeadZone, false, true));

        // Centrar la cámara detrás del personaje: útil si uno se desorienta (y sin ver la pantalla).
        GameContext.Map("CentrarCamara", EKeys::Letter('R'));
        GameContext.Map("CentrarCamara", EKeys::GamepadRightShoulder);

        // Una asignación por dispositivo: el remapeo sustituye la del dispositivo de la tecla nueva.
        GameContext.Map("Saltar", EKeys::SpaceBar);
        GameContext.Map("Saltar", EKeys::MouseRight);
        GameContext.Map("Saltar", EKeys::GamepadA);

        // Sin modificadores solos (Control, Mayúsculas, Alt): los usan los lectores de pantalla
        // (Control calla la voz de NVDA) y los atajos del sistema.
        GameContext.Map("Disparar", EKeys::Letter('F'));
        GameContext.Map("Disparar", EKeys::GamepadRightTrigger, Modifiers(0.1f));

        GameContext.Map("Agacharse", EKeys::Letter('C'));
        GameContext.Map("Agacharse", EKeys::MouseMiddle);
        GameContext.Map("Agacharse", EKeys::GamepadB);

        // Las acciones frecuentes son de una sola pulsación; el doble toque se reserva para una
        // acción secundaria y en teclas que no comparte con nadie.
        GameContext.Map("Interactuar", EKeys::Letter('E'));
        GameContext.Map("Interactuar", EKeys::MouseX1);
        GameContext.Map("Interactuar", EKeys::GamepadX);

        GameContext.Map("Inspeccionar", EKeys::Letter('Q'), {}, EInputTrigger::DoubleTap);
        GameContext.Map("Inspeccionar", EKeys::MouseX2, {}, EInputTrigger::DoubleTap);
        GameContext.Map("Inspeccionar", EKeys::GamepadY, {}, EInputTrigger::DoubleTap);

        SystemContext.Map("RemapearSalto", EKeys::Function(2));
        SystemContext.Map("RemapearSalto", EKeys::GamepadBack);
        // En el mando, doble toque de las palancas: difícil de hacer sin querer.
        SystemContext.Map("AlternarConmutar", EKeys::Function(3));
        SystemContext.Map("AlternarConmutar", EKeys::GamepadLeftThumb, {}, EInputTrigger::DoubleTap);
        SystemContext.Map("RestablecerAsignaciones", EKeys::Function(4));
        SystemContext.Map("RestablecerAsignaciones", EKeys::GamepadRightThumb, {}, EInputTrigger::DoubleTap);
        // Solo el mando: en el teclado, F5 y F7 los atiende la ventana (funcionan aunque la entrada
        // del juego esté detenida por un remapeo).
        SystemContext.Map("AbrirMenu", EKeys::Escape);
        SystemContext.Map("AbrirMenu", EKeys::GamepadStart);
        SystemContext.Map("LeerEstado", EKeys::GamepadLeftShoulder);
        SystemContext.Map("Sonar", EKeys::GamepadDPadUp);
        SystemContext.Map("CallarNarrador", EKeys::GamepadLeftTrigger, Modifiers(0.5f));
    }

    bool FInputDemo::Initialize(FWindow& Window, FAnnounceFunction InAnnounce)
    {
        AnnounceFunction = std::move(InAnnounce);

        FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
        if (!FileSystem.IsMounted("/Saved"))
        {
            FileSystem.Mount("/Saved", FPaths::GetExecutableDir() / L"Saved");
        }

        Mapper.AddContext(GameContext, 0);
        // El contexto del sistema va encima y consume sus teclas.
        Mapper.AddContext(SystemContext, 100);
        if (Mapper.LoadSettings(SettingsPath))
        {
            FARO_LOG(LogInputDemo, Log, "Ajustes de entrada cargados: {} remapeos, mantener o conmutar {}.",
                     Mapper.GetSettings().Remaps.size(), Mapper.GetSettings().Accessibility.bHoldToToggle ? "activado" : "desactivado");
        }
        FARO_LOG(LogInputDemo, Log, "Saltar está asignado a: {}.", DescribeJumpKeys());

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

        Mapper.FindAction("RemapearSalto")->OnStarted.Add([this](const FInputActionValue&) { StartCapture(); });
        Mapper.FindAction("AlternarConmutar")->OnStarted.Add([this](const FInputActionValue&) { ToggleHoldMode(); });
        Mapper.FindAction("RestablecerAsignaciones")->OnStarted.Add([this](const FInputActionValue&) { ResetBindings(); });
        Mapper.FindAction("AbrirMenu")->OnStarted.Add([this](const FInputActionValue&) { OnMenuRequested.Broadcast(); });
        Mapper.FindAction("LeerEstado")->OnStarted.Add([this](const FInputActionValue&) { OnReadStatusRequested.Broadcast(); });
        Mapper.FindAction("CallarNarrador")->OnStarted.Add([this](const FInputActionValue&) { OnSilenceRequested.Broadcast(); });
        Mapper.FindAction("Sonar")->OnStarted.Add([this](const FInputActionValue&) { OnSonarRequested.Broadcast(); });

        // Las mismas órdenes en el menú de la ventana: accesibles solo con el ratón.
        Window.AddSystemMenuCommand("Remapear &Saltar\tF2", [this] { StartCapture(); });
        Window.AddSystemMenuCommand("Mantener o conm&utar\tF3", [this] { ToggleHoldMode(); });
        Window.AddSystemMenuCommand("Restablecer &asignaciones\tF4", [this] { ResetBindings(); });

        Device.OnGamepadConnectionChanged.Add([this](int32 Index, bool bConnected) {
            Announce(FString::Printf("Mando {} {}.", Index + 1, bConnected ? "conectado" : "desconectado"));
        });
        // Al cambiar de ventana se cancela la captura: si no, al volver, la primera pulsación
        // (por ejemplo, el clic para recuperar el foco) se asignaría a Saltar sin querer.
        // El estado conmutado (Agacharse) se conserva a propósito: quien lo activó con una
        // pulsación no debe tener que repetirla por haber consultado otra ventana.
        Device.OnFocusChanged.Add([this](bool bFocused) {
            if (!bFocused && bCapturing)
            {
                bCapturing = false;
                Announce("Remapeo cancelado al cambiar de ventana.");
            }
        });
        return Device.Attach(Window);
    }

    void FInputDemo::StartCapture()
    {
        OnCaptureStarting.Broadcast();
        bCapturing = true;
        bCaptureArmed = false;
        CaptureDeadline = FPlatformTime::Seconds() + CaptureTimeout;
        Announce("Remapear Saltar: pulsa la tecla, botón del ratón o botón del mando nuevo. "
                 "Escape o B cancelan. Mientras tanto, el juego no recibe entrada.");
    }

    void FInputDemo::ToggleHoldMode()
    {
        bool& bToggle = Mapper.GetOptions().bHoldToToggle;
        bToggle = !bToggle;
        Save();
        Announce(bToggle ? "Mantener se convierte en conmutar: Agacharse se activa y desactiva con cada pulsación."
                         : "Mantener vuelve a ser mantener: Agacharse dura mientras se pulsa.");
    }

    void FInputDemo::ResetBindings()
    {
        bCapturing = false;
        Mapper.ResetRemaps();
        Save();
        Announce(FString::Printf("Asignaciones restablecidas. Saltar: {}.", DescribeJumpKeys()));
    }

    void FInputDemo::Shutdown()
    {
        Device.Detach();
    }

    namespace
    {
        bool IsAnyButtonDown(const FInputState& State)
        {
            for (uint16 Code = 1; Code < KeyCodeCount; ++Code)
            {
                if (const FKey Key(Code); State.IsDown(Key) && !Key.IsAxis())
                {
                    return true;
                }
            }
            return false;
        }
    }

    void FInputDemo::Tick()
    {
        Device.Poll();
        if (bCapturing)
        {
            HandleCapture();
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

    FString FInputDemo::CheckJumpKey(FKey Key) const
    {
        if (Key.IsRelative() || Key.IsAxis())
        {
            return "la rueda, el movimiento del ratón y los ejes no sirven para un botón";
        }
        // Teclas del sistema, del lector de pantalla o de esta demo: no se pueden asignar.
        static constexpr uint16 Reserved[] = {0x09 /*Tab*/, 0x12 /*Alt*/, 0x5B, 0x5C /*Windows*/, 0x5D /*Menú*/,
                                              0xA4, 0xA5 /*Alt izq./der.*/, 0x7A /*F11*/};
        for (const uint16 Code : Reserved)
        {
            if (Key.Code == Code)
            {
                return "es una tecla reservada del sistema";
            }
        }
        for (const FKeyMapping& Mapping : SystemContext.GetMappings())
        {
            if (Mapping.Key == Key)
            {
                return "la usa una orden del sistema";
            }
        }
        for (const FKeyMapping& Mapping : GameContext.GetMappings())
        {
            if (Mapping.Key == Key && Mapping.Action != FName("Saltar"))
            {
                const FInputAction* Other = Mapper.FindAction(Mapping.Action);
                return FString::Printf("ya la usa {}", Other != nullptr ? Other->GetDisplayName() : Mapping.Action.ToString());
            }
        }
        return FString();
    }

    void FInputDemo::HandleCapture()
    {
        const FInputState& State = Device.GetState();
        // Se espera a que se suelte F2 (o el botón Vista) antes de aceptar la tecla nueva, para
        // no asignar la misma tecla que inició la captura.
        if (!bCaptureArmed)
        {
            bCaptureArmed = !State.IsDown(EKeys::Function(2)) && !State.IsDown(EKeys::GamepadBack);
            return;
        }
        if (FPlatformTime::Seconds() >= CaptureDeadline)
        {
            bCapturing = false;
            Announce("Remapeo cancelado: no se pulsó ninguna tecla en 10 segundos.");
            return;
        }
        for (const FKeyEvent& Event : State.GetEvents())
        {
            if (!Event.bPressed)
            {
                continue;
            }
            if (Event.Key == EKeys::Escape || Event.Key == EKeys::GamepadB)
            {
                bCapturing = false;
                Announce("Remapeo cancelado.");
                return;
            }
            const FString Problem = CheckJumpKey(Event.Key);
            if (!Problem.IsEmpty())
            {
                // Se sigue esperando: el jugador puede probar con otra tecla.
                CaptureDeadline = FPlatformTime::Seconds() + CaptureTimeout;
                Announce(FString::Printf("{} no se puede usar: {}. Pulsa otra, o Escape para cancelar.",
                                         Event.Key.GetDisplayName(), Problem));
                return;
            }
            // Ranura del mismo dispositivo que la tecla nueva (o la primera si no hay ninguna).
            int32 Slot = 0;
            int32 Index = 0;
            for (const FKeyMapping& Mapping : GameContext.GetMappings())
            {
                if (Mapping.Action == FName("Saltar"))
                {
                    if (Mapping.DefaultKey.GetDevice() == Event.Key.GetDevice())
                    {
                        Slot = Index;
                        break;
                    }
                    ++Index;
                }
            }
            bCapturing = false;
            if (Mapper.Remap("Juego", "Saltar", Slot, Event.Key))
            {
                Save();
                Announce(FString::Printf("Saltar asignado a {}. Saltar: {}.", Event.Key.GetDisplayName(), DescribeJumpKeys()));
            }
            else
            {
                Announce(FString::Printf("No se pudo asignar {} a Saltar.", Event.Key.GetDisplayName()));
            }
            return;
        }
    }

    void FInputDemo::Announce(const FString& Message)
    {
        FARO_LOG(LogInputDemo, Log, "{}", Message);
        if (AnnounceFunction)
        {
            AnnounceFunction(Message);
        }
    }

    void FInputDemo::Save()
    {
        if (Mapper.SaveSettings(SettingsPath))
        {
            FARO_LOG(LogInputDemo, Log, "Ajustes de entrada guardados en {}.", SettingsPath);
        }
    }

    FString FInputDemo::DescribeJumpKeys() const
    {
        FString Result;
        for (const FKeyMapping& Mapping : GameContext.GetMappings())
        {
            if (Mapping.Action == FName("Saltar"))
            {
                if (!Result.IsEmpty())
                {
                    Result.Append(", ");
                }
                Result += Mapping.Key.GetDisplayName();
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
        const FString JumpKeys = DescribeJumpKeys();
        return FString::Printf(
            "Acciones activas: {}.\n"
            "Saltar: {}.\n"
            "Mandos conectados: {}. Mantener o conmutar: {}.\n"
            "{}"
            "{}\n"
            "Remapear Saltar: F2 o botón Vista. Mantener o conmutar: F3 o doble toque de la palanca izquierda. "
            "Restablecer asignaciones: F4 o doble toque de la palanca derecha. "
            "Las tres órdenes están también en el menú de la ventana (Alt+Espacio o clic en el icono).",
            DescribeActiveActions(), JumpKeys, Gamepads.IsEmpty() ? FString("ninguno") : Gamepads,
            Mapper.GetSettings().Accessibility.bHoldToToggle ? "conmutar" : "mantener",
            bCapturing ? "Esperando la tecla nueva para Saltar (Escape o B cancelan).\n" : "", DescribeGameControls());
    }

    FString FInputDemo::DescribeGameControls()
    {
        return "Mover: WASD o palanca izquierda; mantener el botón izquierdo del ratón avanza. "
               "Mirar: ratón (se puede desactivar en el menú de la ventana). Girar la cámara: flechas o palanca derecha. "
               "Centrar la cámara: R, RB o el menú de la ventana. Menú del juego: Escape o Start. Pausar: F5. Leer el estado: F7 o LB. Callar al narrador: Ctrl o LT. Sonar: F8 o cruceta arriba. "
               "Saltar: Espacio, botón derecho o A. Agacharse: C, botón central o B. Disparar: F o gatillo derecho. "
               "Interactuar: E, botón lateral trasero o X. "
               "Inspeccionar: doble toque de Q, doble clic del botón lateral delantero o doble toque de Y.";
    }
}
