// SequenceDialogs.h — diálogos del Secuenciador (etapa 13D): pista, clave y un momento.
//
// Apply hace el trabajo. Si devuelve un error, el diálogo lo enseña, lo dice y sigue abierto con lo escrito.
#pragma once

#include <windows.h>

#include <functional>

#include "Cinematics/LevelSequence.h"

namespace Faro::Editor
{
    struct FSequenceActorChoice
    {
        FString Name;  // el interno, que es el que se guarda
        FString Label; // el que se lee
        bool bCamera = false;
    };

    struct FSequenceKeyChoices
    {
        TArray<FSequenceActorChoice> Actors;
        TArray<FString> Sounds;
        TArray<FString> Events; // los que se conocen; se puede escribir otro
        // Pone en la clave cómo está ahora el actor de la pista en el nivel. Vacía si no está.
        std::function<void(FSequenceKey& Key)> Capture;
    };

    // bFixedType: la pista ya existe y solo se cambia su actor.
    bool RunSequenceTrackDialog(HWND Owner, HFONT Font, const FString& Title, const TArray<FSequenceActorChoice>& Actors, ESequenceTrackType Type, const FString& Actor, bool bFixedType,
                                const std::function<FString(ESequenceTrackType Type, const FString& Actor)>& Apply);
    bool RunSequenceKeyDialog(HWND Owner, HFONT Font, const FString& Title, ESequenceTrackType Type, const FSequenceKey& Key, const FSequenceKeyChoices& Choices,
                              const std::function<FString(const FSequenceKey& Key)>& Apply);
    bool RunSequenceTimeDialog(HWND Owner, HFONT Font, const FString& Title, const FText& Label, const FString& Help, int32 Frame, const std::function<FString(int32 Frame)>& Apply);
}
