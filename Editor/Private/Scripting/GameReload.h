// GameReload.h — cambia la DLL del juego por otra versión sin perder el nivel (etapa 11A).
//
// Los actores del juego no pueden sobrevivir al cambio (su código desaparece con la DLL), así que se
// fotografían, se destruyen y se vuelven a crear con las clases nuevas: mismo nombre, sitio, padre,
// grupo y selección. Las propiedades se casan por nombre: las que ya no existen se pierden y las
// nuevas toman su valor de serie. Una propiedad que nadie había tocado toma el valor de serie NUEVO:
// quien cambia un 45 por un 90 en el código espera verlo en los actores que ya había.
//
// Si algo falla (la DLL no carga, o falta una clase que usa el nivel) se vuelve a la versión anterior.
//
// Solo lógica, sin ventanas: lo prueban los Tests con DLL de verdad.
#pragma once

#include <filesystem>

#include "Containers/Array.h"
#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro::Scripting
{
    class FGameModule;
}

namespace Faro::Editor
{
    class FEditorWorld;
    class FTransactionHistory;

    struct FGameReloadResult
    {
        bool bSuccess = false;
        FString Error; // frase completa, si no
        int32 ActorCount = 0; // actores del nivel que se han vuelto a crear
        int32 LostActors = 0; // solo si tampoco se pudo volver a la versión anterior
        bool bHistoryCleared = false; // el historial usaba clases que ya no existen
    };

    // Antes de llamar, nadie fuera del nivel puede guardar objetos ni propiedades de clases del juego.
    // World e History pueden ser nulos si no hay nivel.
    [[nodiscard]] FGameReloadResult ReloadGameModule(Scripting::FGameModule& Module, const std::filesystem::path& NewDll, FEditorWorld* World,
                                                     FTransactionHistory* History);
}
