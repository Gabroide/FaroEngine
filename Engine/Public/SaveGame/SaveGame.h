// SaveGame.h — partidas guardadas (etapa 15A).
//
// Una partida es un UObject con propiedades reflejadas. Para guardar algo nuevo basta con declararlo:
//
//   class UMySaveGame : public USaveGame
//   {
//       FARO_CLASS(UMySaveGame, USaveGame)
//   public:
//       FARO_PROPERTY("Partida", int32, Coins) = 0;
//   };
//   SaveGameToSlot(*Save, "rapida", Error);
//   UMySaveGame* Loaded = LoadGameFromSlot<UMySaveGame>("rapida", Error);
//
// Cada ranura es un archivo JSON en /Partidas, que monta quien juega (el Runtime o el editor, cada uno en su carpeta).
// Una propiedad que falta en el archivo conserva su valor de serie: así, una versión nueva del juego lee partidas viejas.
//
// Se escribe en un archivo aparte y se cambia por el bueno al final: si se va la luz a mitad, queda la partida anterior.
#pragma once

#include <string_view>

#include "Object/Object.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"

namespace Faro
{
    class USaveGame : public UObject
    {
        FARO_CLASS(USaveGame, UObject)
    };

    inline constexpr const char* SaveGameFolder = "/Partidas";

    // Los nombres de ranura solo llevan letras sin tilde, cifras, guion y guion bajo: serán nombres de archivo.
    [[nodiscard]] bool IsValidSaveSlot(std::string_view Slot);
    [[nodiscard]] bool DoesSaveGameExist(std::string_view Slot);
    // En los fallos, OutError es una frase para leer en voz alta.
    bool SaveGameToSlot(const USaveGame& Save, std::string_view Slot, FString& OutError);
    // Nulo si no hay partida, está dañada o es de otra clase. El objeto es del recolector: quien quiera conservarlo tiene
    // que referenciarlo.
    [[nodiscard]] USaveGame* LoadGameFromSlot(std::string_view Slot, const UClass& ExpectedClass, FString& OutError);
    template <typename T>
        requires std::derived_from<T, USaveGame>
    [[nodiscard]] T* LoadGameFromSlot(std::string_view Slot, FString& OutError)
    {
        return Cast<T>(LoadGameFromSlot(Slot, T::StaticClass(), OutError));
    }
    bool DeleteSaveGame(std::string_view Slot);
}
