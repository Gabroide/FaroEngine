// InputTests.cpp — teclas, estado de entrada e Input Mapping (etapa 02B).
//
// Todo con entrada simulada: FInputState se rellena a mano y el tiempo lo pone la prueba, así
// no hace falta ventana, teclado ni mando y las pruebas son deterministas.
#include <filesystem>

#include "FileSystem/VirtualFileSystem.h"
#include "Input/InputMapping.h"
#include "InputState.h"
#include "TestFramework.h"

using namespace Faro;

namespace
{
    FInputModifiers MakeModifiers(float DeadZone, bool bInvert = false, bool bToYAxis = false, float Scale = 1.0f)
    {
        FInputModifiers Result;
        Result.DeadZone = DeadZone;
        Result.bInvert = bInvert;
        Result.bToYAxis = bToYAxis;
        Result.Scale = Scale;
        return Result;
    }

    // Simula un fotograma: el mapeador evalúa y el estado se cierra, como en el bucle real.
    void Frame(FInputMapper& Mapper, FInputState& State, double Now)
    {
        Mapper.Update(State, Now);
        State.EndFrame();
    }

    struct FEventCounter
    {
        int32 Started = 0;
        int32 Triggered = 0;
        int32 Completed = 0;

        void Bind(FInputAction& Action)
        {
            Action.OnStarted.Add([this](const FInputActionValue&) { ++Started; });
            Action.OnTriggered.Add([this](const FInputActionValue&) { ++Triggered; });
            Action.OnCompleted.Add([this](const FInputActionValue&) { ++Completed; });
        }
    };
}

FARO_TEST(Input, KeyNamesRoundTrip)
{
    FARO_EXPECT(EKeys::SpaceBar.GetName() == "SpaceBar");
    FARO_EXPECT(EKeys::SpaceBar.GetDisplayName() == "Barra espaciadora");
    FARO_EXPECT(EKeys::Letter('J').GetName() == "J");
    FARO_EXPECT(EKeys::Function(2).GetName() == "F2");
    FARO_EXPECT(FKey::FromName("Gamepad_A") == EKeys::GamepadA);
    FARO_EXPECT(FKey::FromName("Digit7") == EKeys::Digit(7));
    FARO_EXPECT(!FKey::FromName("NoExiste").IsValid());
    FARO_EXPECT(!FKey::FromName("Key_0xFFFFF").IsValid());
    // Todo código válido tiene un nombre estable que vuelve a dar el mismo código.
    bool bAllRoundTrip = true;
    for (uint16 Code = 1; Code < KeyCodeCount; ++Code)
    {
        const FKey Key(Code);
        if (FKey::FromName(Key.GetName().View()) != Key)
        {
            bAllRoundTrip = false;
        }
    }
    FARO_EXPECT(bAllRoundTrip);
    FARO_EXPECT(EKeys::GamepadLeftX.IsAxis() && EKeys::MouseX.IsRelative() && !EKeys::GamepadA.IsAxis());
}

FARO_TEST(Input, StateTapsRepeatsAndRelative)
{
    FInputState State;
    // Pulsación y liberación en el mismo fotograma: no está abajo, pero se pulsó.
    State.SetButton(EKeys::SpaceBar, true, 0.0);
    State.SetButton(EKeys::SpaceBar, false, 0.01);
    FARO_EXPECT(!State.IsDown(EKeys::SpaceBar));
    FARO_EXPECT(State.WasPressed(EKeys::SpaceBar));
    // La repetición automática del sistema no genera eventos nuevos.
    State.SetButton(EKeys::Enter, true, 0.0);
    State.SetButton(EKeys::Enter, true, 0.1);
    FARO_EXPECT(State.GetEvents().size() == 3);
    State.AddRelative(EKeys::MouseX, 3.0f);
    State.AddRelative(EKeys::MouseX, 2.0f);
    FARO_EXPECT_NEAR(State.GetValue(EKeys::MouseX), 5.0f);
    State.EndFrame();
    FARO_EXPECT(State.GetEvents().empty());
    FARO_EXPECT(State.GetValue(EKeys::MouseX) == 0.0f);
    FARO_EXPECT(State.IsDown(EKeys::Enter)); // los botones mantienen su estado
    State.ReleaseAll(1.0);
    FARO_EXPECT(!State.IsDown(EKeys::Enter));
}

FARO_TEST(Input, ModifiersDeadZoneInvertScale)
{
    const FInputModifiers DeadZone = MakeModifiers(0.2f);
    FARO_EXPECT(DeadZone.Apply(0.1f) == 0.0f);
    FARO_EXPECT_NEAR(DeadZone.Apply(0.6f), 0.5f);
    FARO_EXPECT_NEAR(DeadZone.Apply(-1.0f), -1.0f);
    FARO_EXPECT_NEAR(MakeModifiers(0.0f, true, false, 2.0f).Apply(0.5f), -1.0f);
}

FARO_TEST(Input, Axis2DFromKeysAndEvents)
{
    FInputMapper Mapper;
    FInputAction& Move = Mapper.AddAction("Mover", "Mover", EInputValueType::Axis2D);
    FInputMappingContext Context("Juego");
    Context.Map("Mover", EKeys::Letter('W'), MakeModifiers(0.0f, false, true));
    Context.Map("Mover", EKeys::Letter('S'), MakeModifiers(0.0f, true, true));
    Context.Map("Mover", EKeys::Letter('D'));
    Context.Map("Mover", EKeys::GamepadLeftX, MakeModifiers(0.25f));
    Mapper.AddContext(Context);
    FEventCounter Counter;
    Counter.Bind(Move);

    FInputState State;
    State.SetButton(EKeys::Letter('W'), true, 0.0);
    State.SetButton(EKeys::Letter('D'), true, 0.0);
    Frame(Mapper, State, 0.0);
    FARO_EXPECT(Move.IsActive());
    FARO_EXPECT_NEAR(Move.GetValue().Value.X, 1.0f);
    FARO_EXPECT_NEAR(Move.GetValue().Value.Y, 1.0f);
    Frame(Mapper, State, 0.016);
    FARO_EXPECT(Counter.Started == 1 && Counter.Triggered == 2 && Counter.Completed == 0);

    State.SetButton(EKeys::Letter('W'), false, 0.03);
    State.SetButton(EKeys::Letter('D'), false, 0.03);
    State.SetAxis(EKeys::GamepadLeftX, 0.2f); // dentro de la zona muerta
    Frame(Mapper, State, 0.033);
    FARO_EXPECT(!Move.IsActive());
    FARO_EXPECT(Counter.Completed == 1);
}

FARO_TEST(Input, DigitalThresholdAndQuickTap)
{
    FInputMapper Mapper;
    FInputAction& Fire = Mapper.AddAction("Disparar", "Disparar", EInputValueType::Digital);
    FInputAction& Jump = Mapper.AddAction("Saltar", "Saltar", EInputValueType::Digital);
    FInputMappingContext Context("Juego");
    Context.Map("Disparar", EKeys::GamepadRightTrigger);
    Context.Map("Saltar", EKeys::SpaceBar);
    Mapper.AddContext(Context);

    FInputState State;
    State.SetAxis(EKeys::GamepadRightTrigger, 0.3f);
    Frame(Mapper, State, 0.0);
    FARO_EXPECT(!Fire.IsActive());
    State.SetAxis(EKeys::GamepadRightTrigger, 0.8f);
    Frame(Mapper, State, 0.1);
    FARO_EXPECT(Fire.IsActive());

    // Pulsación brevísima entre dos fotogramas: la acción se inicia y termina en el siguiente.
    FEventCounter Counter;
    Counter.Bind(Jump);
    State.SetButton(EKeys::SpaceBar, true, 0.11);
    State.SetButton(EKeys::SpaceBar, false, 0.12);
    Frame(Mapper, State, 0.13);
    FARO_EXPECT(Jump.IsActive() && Counter.Started == 1);
    Frame(Mapper, State, 0.15);
    FARO_EXPECT(!Jump.IsActive() && Counter.Completed == 1);
}

FARO_TEST(Input, ContextPriorityConsumesKeys)
{
    FInputMapper Mapper;
    FInputAction& Jump = Mapper.AddAction("Saltar", "Saltar", EInputValueType::Digital);
    FInputAction& Accept = Mapper.AddAction("Aceptar", "Aceptar", EInputValueType::Digital);
    FInputMappingContext Game("Juego");
    Game.Map("Saltar", EKeys::Enter);
    FInputMappingContext Menu("Menu");
    Menu.Map("Aceptar", EKeys::Enter);
    FInputMappingContext Overlay("Superpuesto", false); // no consume
    Overlay.Map("Aceptar", EKeys::SpaceBar);
    Game.Map("Saltar", EKeys::SpaceBar);

    Mapper.AddContext(Game, 0);
    Mapper.AddContext(Menu, 10);
    Mapper.AddContext(Overlay, 20);
    FInputState State;
    State.SetButton(EKeys::Enter, true, 0.0);
    Frame(Mapper, State, 0.0);
    FARO_EXPECT(Accept.IsActive() && !Jump.IsActive());

    Mapper.RemoveContext(Menu);
    Frame(Mapper, State, 0.1);
    FARO_EXPECT(!Accept.IsActive() && Jump.IsActive());

    // Un contexto que no consume deja pasar la tecla a los de debajo.
    State.SetButton(EKeys::Enter, false, 0.2);
    State.SetButton(EKeys::SpaceBar, true, 0.2);
    Frame(Mapper, State, 0.2);
    FARO_EXPECT(Accept.IsActive() && Jump.IsActive());
}

FARO_TEST(Input, HoldToToggle)
{
    FInputMapper Mapper;
    FInputAction& Crouch = Mapper.AddAction("Agacharse", "Agacharse", EInputValueType::Digital);
    Crouch.bAllowToggle = true;
    FInputMappingContext Context("Juego");
    Context.Map("Agacharse", EKeys::Letter('C'));
    Mapper.AddContext(Context);
    FInputState State;

    // Sin la opción: dura lo que dura la pulsación.
    State.SetButton(EKeys::Letter('C'), true, 0.0);
    Frame(Mapper, State, 0.0);
    State.SetButton(EKeys::Letter('C'), false, 0.1);
    Frame(Mapper, State, 0.1);
    FARO_EXPECT(!Crouch.IsActive());

    // Con la opción: una pulsación activa, la siguiente desactiva.
    Mapper.GetOptions().bHoldToToggle = true;
    State.SetButton(EKeys::Letter('C'), true, 0.2);
    Frame(Mapper, State, 0.2);
    State.SetButton(EKeys::Letter('C'), false, 0.3);
    Frame(Mapper, State, 0.3);
    Frame(Mapper, State, 0.4);
    FARO_EXPECT(Crouch.IsActive());
    State.SetButton(EKeys::Letter('C'), true, 0.5);
    Frame(Mapper, State, 0.5);
    FARO_EXPECT(!Crouch.IsActive());
}

FARO_TEST(Input, RepeatDelayAndInterval)
{
    FInputMapper Mapper;
    FInputAction& Next = Mapper.AddAction("Siguiente", "Siguiente", EInputValueType::Digital);
    Next.bRepeat = true;
    Mapper.GetOptions().RepeatDelay = 0.5f;
    Mapper.GetOptions().RepeatInterval = 0.1f;
    FInputMappingContext Context("Menu");
    Context.Map("Siguiente", EKeys::Down);
    Mapper.AddContext(Context);
    FEventCounter Counter;
    Counter.Bind(Next);

    FInputState State;
    State.SetButton(EKeys::Down, true, 0.0);
    Frame(Mapper, State, 0.0);
    FARO_EXPECT(Counter.Triggered == 1); // al pulsar
    Frame(Mapper, State, 0.2);
    FARO_EXPECT(Counter.Triggered == 1); // aún dentro del retardo
    Frame(Mapper, State, 0.51);
    FARO_EXPECT(Counter.Triggered == 2); // primera repetición
    Frame(Mapper, State, 0.55);
    FARO_EXPECT(Counter.Triggered == 2);
    Frame(Mapper, State, 0.62);
    Frame(Mapper, State, 0.73);
    FARO_EXPECT(Counter.Triggered == 4);
    // Un fotograma muy largo no acumula repeticiones atrasadas.
    Frame(Mapper, State, 2.0);
    FARO_EXPECT(Counter.Triggered == 5);
}

FARO_TEST(Input, DoubleTapTolerance)
{
    FInputMapper Mapper;
    FInputAction& Use = Mapper.AddAction("Interactuar", "Interactuar", EInputValueType::Digital);
    FInputMappingContext Context("Juego");
    Context.Map("Interactuar", EKeys::Letter('E'), {}, EInputTrigger::DoubleTap);
    Context.Map("Interactuar", EKeys::MouseLeft, {}, EInputTrigger::DoubleTap);
    Mapper.AddContext(Context);
    Mapper.GetOptions().DoubleClickTime = 0.5f;
    Mapper.GetOptions().DoubleClickDistance = 8.0f;
    FEventCounter Counter;
    Counter.Bind(Use);
    FInputState State;

    const auto Tap = [&](FKey Key, double Time) {
        State.SetButton(Key, true, Time);
        State.SetButton(Key, false, Time + 0.05);
        Frame(Mapper, State, Time + 0.05);
    };
    Tap(EKeys::Letter('E'), 0.0);
    FARO_EXPECT(Counter.Started == 0);
    Tap(EKeys::Letter('E'), 0.3);
    FARO_EXPECT(Counter.Started == 1);
    Frame(Mapper, State, 0.4);
    FARO_EXPECT(!Use.IsActive()); // el doble toque es un pulso de un fotograma
    // Demasiado lento: no cuenta.
    Tap(EKeys::Letter('E'), 2.0);
    Tap(EKeys::Letter('E'), 2.9);
    FARO_EXPECT(Counter.Started == 1);
    // Ratón: a tiempo pero demasiado lejos no cuenta; cerca, sí.
    State.SetMousePosition(FVector2(0.0f, 0.0f));
    Tap(EKeys::MouseLeft, 5.0);
    State.SetMousePosition(FVector2(100.0f, 0.0f));
    Tap(EKeys::MouseLeft, 5.2);
    FARO_EXPECT(Counter.Started == 1);
    State.SetMousePosition(FVector2(104.0f, 3.0f));
    Tap(EKeys::MouseLeft, 5.4);
    FARO_EXPECT(Counter.Started == 2);
}

FARO_TEST(Input, RemapPersistsAcrossRestart)
{
    const std::filesystem::path Root = std::filesystem::temp_directory_path() / "FaroInputTest";
    std::error_code Error;
    std::filesystem::remove_all(Root, Error);
    FVirtualFileSystem& FileSystem = FVirtualFileSystem::Get();
    const bool bWasMounted = FileSystem.IsMounted("/Saved");
    if (bWasMounted)
    {
        FileSystem.Unmount("/Saved");
    }
    FARO_EXPECT(FileSystem.Mount("/Saved", Root));

    // Mismo "juego" en dos sesiones: las asignaciones de diseño se crean igual cada vez.
    const auto BuildGame = [](FInputMapper& Mapper, FInputMappingContext& Context) {
        Mapper.AddAction("Saltar", "Saltar", EInputValueType::Digital);
        Context.Map("Saltar", EKeys::SpaceBar);
        Context.Map("Saltar", EKeys::GamepadA);
        Mapper.AddContext(Context);
    };
    {
        FInputMapper Mapper;
        FInputMappingContext Context("Juego");
        BuildGame(Mapper, Context);
        FARO_EXPECT(Mapper.Remap("Juego", "Saltar", 0, EKeys::Letter('J')));
        FARO_EXPECT(!Mapper.Remap("Juego", "Saltar", 5, EKeys::Letter('K'))); // ranura inexistente
        Mapper.GetOptions().bHoldToToggle = true;
        Mapper.GetOptions().RepeatDelay = 0.8f;
        FARO_EXPECT(Mapper.SaveSettings("/Saved/Config/Input.json"));
    }
    {
        FInputMapper Mapper;
        FInputMappingContext Context("Juego");
        BuildGame(Mapper, Context);
        FARO_EXPECT(Context.FindMapping("Saltar", 0)->Key == EKeys::SpaceBar);
        FARO_EXPECT(Mapper.LoadSettings("/Saved/Config/Input.json"));
        FARO_EXPECT(Context.FindMapping("Saltar", 0)->Key == EKeys::Letter('J'));
        FARO_EXPECT(Context.FindMapping("Saltar", 1)->Key == EKeys::GamepadA);
        FARO_EXPECT(Mapper.GetSettings().Accessibility.bHoldToToggle);
        FARO_EXPECT_NEAR(Mapper.GetSettings().Accessibility.RepeatDelay, 0.8f);

        // La tecla nueva funciona; la antigua ya no.
        FInputState State;
        State.SetButton(EKeys::SpaceBar, true, 0.0);
        Frame(Mapper, State, 0.0);
        FARO_EXPECT(!Mapper.FindAction("Saltar")->IsActive());
        State.SetButton(EKeys::Letter('J'), true, 0.1);
        Frame(Mapper, State, 0.1);
        FARO_EXPECT(Mapper.FindAction("Saltar")->IsActive());

        // Volver a la tecla de diseño borra el remapeo; restablecer lo deja todo de fábrica.
        FARO_EXPECT(Mapper.Remap("Juego", "Saltar", 0, EKeys::SpaceBar));
        FARO_EXPECT(Mapper.GetSettings().Remaps.empty());
        FARO_EXPECT(Mapper.Remap("Juego", "Saltar", 1, EKeys::GamepadY));
        Mapper.ResetRemaps();
        FARO_EXPECT(Context.FindMapping("Saltar", 1)->Key == EKeys::GamepadA);
    }
    // Sin archivo: se quedan los valores por defecto, sin error.
    FInputMapper Fresh;
    FARO_EXPECT(!Fresh.LoadSettings("/Saved/Config/NoExiste.json"));

    FileSystem.Unmount("/Saved");
    std::filesystem::remove_all(Root, Error);
}
