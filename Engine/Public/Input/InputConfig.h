// InputConfig.h — las acciones y las teclas de un juego, en un archivo y no en el código (12D).
//
// Está en Content/Config/Controles.json para que lo lean tres sitios sin ponerse de acuerdo: el Runtime crea con
// él las acciones, el menú de opciones enseña qué se puede cambiar, y el validador del proyecto comprueba que
// todo se pueda cambiar.
//
// Los nombres que ve el jugador (DisplayName, Label) son textos localizables. Los identificadores (Name, Action)
// no cambian nunca: los remapeos guardados del jugador se refieren a ellos.
#pragma once

#include <filesystem>
#include <memory>
#include <vector>

#include "Input/InputMapping.h"
#include "String/Text.h"

namespace Faro
{
    struct FInputActionDesc
    {
        FARO_STRUCT(FInputActionDesc)
        FARO_PROPERTY("Acción", FName, Name);
        FARO_PROPERTY("Acción", FText, DisplayName);
        FARO_PROPERTY("Acción", EInputValueType, Type) = EInputValueType::Digital;
        FARO_PROPERTY("Acción", bool, bAllowToggle) = false;
        FARO_PROPERTY("Acción", bool, bRepeat) = false;
        // Por qué está bien que no se pueda cambiar, o que falte en un dispositivo, y cómo se hace entonces. El
        // validador lo da por bueno, pero lo enseña en su informe.
        FARO_PROPERTY("Acción", FText, Exception);
    };

    struct FInputBindingDesc
    {
        FARO_STRUCT(FInputBindingDesc)
        FARO_PROPERTY("Asignación", FName, Action);
        FARO_PROPERTY("Asignación", FString, Key); // nombre estable (FKey::GetName)
        // Qué parte de la acción hace, si tiene varias: «adelante», «a la izquierda».
        FARO_PROPERTY("Asignación", FText, Label);
        FARO_PROPERTY("Asignación", FInputModifiers, Modifiers);
        FARO_PROPERTY("Asignación", EInputTrigger, Trigger) = EInputTrigger::Down;
        FARO_PROPERTY("Asignación", bool, bRemappable) = true;
    };

    struct FInputContextDesc
    {
        FARO_STRUCT(FInputContextDesc)
        FARO_PROPERTY("Contexto", FName, Name);
        FARO_PROPERTY("Contexto", FText, DisplayName);
        FARO_PROPERTY("Contexto", int32, Priority) = 0;
        // Teclas para moverse por los menús. No compiten con las del juego: nunca se usan a la vez.
        FARO_PROPERTY("Contexto", bool, bInterface) = false;
        FARO_PROPERTY("Contexto", TArray<FInputBindingDesc>, Bindings);
    };

    struct FInputConfig
    {
        FARO_STRUCT(FInputConfig)
        FARO_PROPERTY("General", int32, Version) = 1;
        FARO_PROPERTY("General", TArray<FInputActionDesc>, Actions);
        FARO_PROPERTY("General", TArray<FInputContextDesc>, Contexts);
        // Teclas que se queda el sistema o la ventana del juego: ni se asignan de serie ni las puede elegir el jugador.
        FARO_PROPERTY("General", TArray<FString>, ReservedKeys);

        [[nodiscard]] const FInputActionDesc* FindAction(FName Name) const;
        [[nodiscard]] const FInputContextDesc* FindContext(FName Name) const;
        [[nodiscard]] bool IsReserved(FKey Key) const;
        // La ranura cuenta las asignaciones de la acción en el contexto, como FInputMappingContext.
        [[nodiscard]] const FInputBindingDesc* FindBinding(FName Context, FName Action, int32 Slot) const;
        // «Mover, adelante».
        [[nodiscard]] FString DescribeBinding(FName Context, FName Action, int32 Slot) const;

        // Crea las acciones y los contextos en el mapeador. OutContexts tiene que vivir más que él.
        void Apply(FInputMapper& Mapper, std::vector<std::unique_ptr<FInputMappingContext>>& OutContexts) const;
    };

    // Un eje es un movimiento, no una pulsación: el jugador no puede elegir otro pulsando.
    [[nodiscard]] bool IsBindingRemappable(const FInputBindingDesc& Binding);

    [[nodiscard]] std::filesystem::path GetInputConfigFile(); // Content/Config/Controles.json
    bool LoadInputConfig(const std::filesystem::path& File, FInputConfig& Out, FString& OutError);
}
