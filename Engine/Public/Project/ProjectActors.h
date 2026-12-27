// ProjectActors.h — las piezas con que se montan los juegos de las plantillas (etapa 14A).
//
// Son actores corrientes del nivel: se ven en el World Outliner y se cambian en Detalles. Así, quien parte de una
// plantilla puede pasar de tercera a primera persona, añadir una baliza más o quitar los fosos sin escribir código.
#pragma once

#include "Delegate.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameModeBase.h"
#include "PropertyUnits.h"
#include "Reflection/Reflection.h"

namespace Faro
{
    class UAudioBeaconComponent;
    class UStaticMeshComponent;

    // SideScroller: cámara de lado y movimiento solo a izquierda y derecha (el eje Y del mundo).
    FARO_ENUM(EGameView, uint8, ThirdPerson, FirstPerson, SideScroller);

    // Cómo se juega este nivel. Sin él, tercera persona sobre un suelo sin fin. Si hay varios, manda el primero.
    class ALevelRules : public AActor
    {
        FARO_CLASS(ALevelRules, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "ALevelRules", "reglas del nivel"),
                           FARO_TEXT("Tipos", "ALevelRules.Description", "Vista, suelo y mensajes del nivel. No se ve en el juego."))
    public:
        ALevelRules();

        FARO_PROPERTY("Reglas", EGameView, View,
                      .Tooltip(FARO_TEXT("Reglas", "View.Tooltip", "Desde dónde se ve el juego: tercera persona, primera persona o de lado."))) =
            EGameView::ThirdPerson;
        FARO_PROPERTY("Reglas", bool, bGroundPlane,
                      .Tooltip(FARO_TEXT("Reglas", "bGroundPlane.Tooltip", "Un suelo sin fin a altura cero. Desactívalo si el nivel tiene fosos."))) = true;
        FARO_PROPERTY("Reglas", float, WalkableHalfExtent,
                      .Units(PropertyUnits::Centimeters()).Min(0).Step(100)
                      .Tooltip(FARO_TEXT("Reglas", "WalkableHalfExtent.Tooltip", "Mitad del lado del área en la que se puede andar. 0, sin límite."))) = 0.0f;
        FARO_PROPERTY("Reglas", float, FallHeight,
                      .Units(PropertyUnits::Centimeters()).Step(50)
                      .Tooltip(FARO_TEXT("Reglas", "FallHeight.Tooltip", "Por debajo de esta altura, el jugador vuelve a la última baliza. Solo sin suelo sin fin."))) = -500.0f;
        FARO_PROPERTY("Reglas", bool, bStopAtEdges,
                      .Tooltip(FARO_TEXT("Reglas", "bStopAtEdges.Tooltip",
                                         "En la vista de lado, andar no tira al jugador por un foso: se para en el borde y se avisa. Saltando sí se puede caer."))) = true;
        FARO_PROPERTY("Mensajes", FString, IntroText,
                      .Tooltip(FARO_TEXT("Reglas", "IntroText.Tooltip", "Lo que se dice al empezar: qué hay que hacer y con qué teclas.")));
        FARO_PROPERTY("Mensajes", FString, WinText,
                      .Tooltip(FARO_TEXT("Reglas", "WinText.Tooltip", "Lo que se dice al llegar a la última baliza.")));
    };

    // Una meta que suena. Se visitan por orden y solo pita la que toca: de oído siempre se sabe adónde ir.
    class AGoalPoint : public AActor
    {
        FARO_CLASS(AGoalPoint, AActor)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "AGoalPoint", "baliza de meta"),
                           FARO_TEXT("Tipos", "AGoalPoint.Description", "Lugar al que hay que llegar. Pita cuando es la siguiente."))
    public:
        AGoalPoint();

        FARO_PROPERTY("Meta", int32, Order,
                      .Tooltip(FARO_TEXT("Reglas", "Order.Tooltip", "Se visitan de menor a mayor."))) = 1;
        FARO_PROPERTY("Meta", float, ReachRadius,
                      .Units(PropertyUnits::Centimeters()).Min(10).Step(10)
                      .Tooltip(FARO_TEXT("Reglas", "ReachRadius.Tooltip", "A esta distancia ya se ha llegado."))) = 150.0f;

        [[nodiscard]] UAudioBeaconComponent* GetBeacon() const noexcept { return Beacon; }

    private:
        UStaticMeshComponent* Mesh = nullptr; // los mantiene vivos la lista de componentes del actor
        UAudioBeaconComponent* Beacon = nullptr;
    };

    // Jugador de la vista de lado. Mover a los lados, o girar, anda hacia ese lado. «Adelante» anda hacia donde se mira, y
    // el ratón elige el lado al moverse: así se puede jugar solo con el ratón, que no tiene izquierda ni derecha.
    class ASideScrollerController : public APlayerController
    {
        FARO_CLASS(ASideScrollerController, APlayerController)
    public:
        static constexpr float ViewPitch = -8.0f;

        [[nodiscard]] int32 GetFacing() const noexcept { return Facing; } // 1, derecha; -1, izquierda
        void SetFacing(int32 InFacing) noexcept { Facing = InFacing < 0 ? -1 : 1; } // al cargar una partida
        // Lado hacia el que no se anda porque hay un foso: 1, -1 o 0 si ninguno.
        void SetBlockedSide(int32 Side) noexcept { BlockedSide = Side; }
        // En el último fotograma se ha querido andar hacia ese lado.
        [[nodiscard]] bool IsPushingBlockedSide() const noexcept { return bPushingBlockedSide; }

        // Solo cuando lo cambia el ratón: con las teclas ya se sabe hacia dónde se va.
        TMulticastDelegate<int32> OnFacingChanged;

    protected:
        void OnPossess(APawn* InPawn) override;
        void ProcessPlayerInput(float DeltaSeconds) override;

    private:
        int32 Facing = 1;
        int32 BlockedSide = 0;
        bool bPushingBlockedSide = false;
        float MouseTravel = 0.0f;
    };

    class ASideScrollerGameMode : public AGameModeBase
    {
        FARO_CLASS(ASideScrollerGameMode, AGameModeBase)
    public:
        ASideScrollerGameMode();
    };
}
