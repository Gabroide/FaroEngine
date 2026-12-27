// HUD.h — AHUD: la información en pantalla de un jugador.
//
// ACCESIBILIDAD PRIMERO: el HUD de Faro no es solo un dibujo. Su contenido se construye como
// líneas de TEXTO (BuildLines) que el anfitrión puede dibujar, poner en la descripción UIA de la
// ventana o leer en voz alta bajo demanda. Así quien no ve la pantalla tiene la misma información
// (posición, estado del personaje, controles) que quien sí la ve. Dibujar con Direct2D/DirectWrite
// llegará con la interfaz del juego; las líneas seguirán siendo la fuente de verdad.
#pragma once

#include "Containers/Array.h"
#include "GameFramework/Actor.h"

namespace Faro
{
    class APlayerController;

    class AHUD : public AActor
    {
        FARO_CLASS(AHUD, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "AHUD", "HUD"),
                           FARO_TEXT("Tipos", "AHUD.Description",
                                     "Información en pantalla de un jugador. También se ofrece como texto para el lector de pantalla."))
    public:
        AHUD();

        FARO_PROPERTY("HUD", bool, bShowHUD, .Tooltip(FARO_TEXT("HUD", "bShowHUD.Tooltip", "Si es falso, el HUD no muestra nada."))) = true;

        [[nodiscard]] APlayerController* GetOwningPlayerController() const noexcept { return OwningPlayer; }
        void SetOwningPlayerController(APlayerController* InPlayer) noexcept { OwningPlayer = InPlayer; }

        // Palabra que sustituye a «andando» mientras el personaje se mueve por el suelo, por ejemplo «corriendo».
        // Vacía = «andando». Ya traducida: la pone el juego, que es quien sabe qué animación se ve.
        void SetMovingText(FString Text) { MovingText = std::move(Text); }

        // Líneas de texto del HUD, en orden de importancia (la primera es la que se anuncia si
        // se pide "leer estado"). Vacía si bShowHUD es falso. Virtual para que cada juego añada lo suyo.
        [[nodiscard]] virtual TArray<FString> BuildLines() const;

        void AddReferencedObjects(FReferenceCollector& Collector) override;

    private:
        APlayerController* OwningPlayer = nullptr;
        FString MovingText;
    };
}
