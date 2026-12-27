// AnimDialogs.h — diálogos del editor de máquinas de estados (etapa 13B): estado, transición, aviso y parámetro.
//
// Se completan enteros con el ratón o con el teclado: los clips, parámetros y sonidos se eligen en listas, los
// números tienen botones de subir y bajar y los nombres llegan propuestos.
//
// Apply hace el trabajo. Si devuelve un error, el diálogo lo enseña, lo dice y sigue abierto con lo escrito.
#pragma once

#include <windows.h>

#include <functional>

#include "Animation/AnimStateMachine.h"

namespace Faro::Editor
{
    template <typename TValue>
    using TAnimApply = std::function<FString(const TValue& Value)>;

    // Clips: los de la malla. Vacío = no se saben, y el nombre se escribe.
    bool RunAnimStateDialog(HWND Owner, HFONT Font, const FString& Title, const FAnimStateMachine& Machine, const TArray<FString>& Clips, const FAnimState& Value,
                            const TAnimApply<FAnimState>& Apply);
    bool RunAnimTransitionDialog(HWND Owner, HFONT Font, const FString& Title, const FAnimStateMachine& Machine, const FAnimTransition& Value,
                                 const TAnimApply<FAnimTransition>& Apply);
    // Sounds: rutas de los sonidos y Sound Cues del proyecto.
    bool RunAnimNotifyDialog(HWND Owner, HFONT Font, const FString& Title, const TArray<FString>& Clips, const TArray<FString>& Sounds, const FAnimNotify& Value,
                             const TAnimApply<FAnimNotify>& Apply);
    bool RunAnimParameterDialog(HWND Owner, HFONT Font, const FString& Title, const FAnimParameter& Value, const TAnimApply<FAnimParameter>& Apply);
}
