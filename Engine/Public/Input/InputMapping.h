// InputMapping.h — Input Mapping al estilo de Enhanced Input de Unreal.
//
// Idea central: el juego nunca pregunta "¿está pulsada la barra espaciadora?", sino "¿está
// activa la acción Saltar?". Qué tecla, botón o eje produce cada acción lo deciden los
// contextos de asignación, y el jugador puede cambiarlo (remapeo). Para la accesibilidad esto
// es imprescindible: quien juega con una sola mano, con un conmutador, con un mando adaptado o
// solo con el ratón debe poder poner cada acción donde le venga bien.
//
// Piezas:
//  - FInputAction: acción con nombre ("Saltar") y tipo de valor (digital, eje 1D o eje 2D).
//    Emite OnStarted, OnTriggered y OnCompleted.
//  - FInputMappingContext: lista de asignaciones tecla -> acción, cada una con modificadores
//    (zona muerta, invertir, escala, pasar al eje Y) y un disparador (mantener o doble toque).
//    Una acción puede tener varias asignaciones (teclado, ratón y mando a la vez).
//  - FInputMapper: pila de contextos con prioridad. Evalúa cada fotograma un FInputState y
//    actualiza las acciones. Un contexto de mayor prioridad "consume" sus teclas: por ejemplo,
//    un menú abierto encima del juego hace que Intro no dispare también la acción del juego.
//  - FInputUserSettings: remapeos y opciones de accesibilidad del jugador. Se guardan en JSON
//    legible (se puede editar a mano o desde un lector de pantalla con cualquier editor).
//
// Opciones de accesibilidad (FInputAccessibilityOptions):
//  - Mantener -> conmutar: las acciones marcadas con bAllowToggle (agacharse, apuntar, correr)
//    se activan con una pulsación y se desactivan con otra. Evita mantener una tecla pulsada,
//    algo doloroso o imposible para muchas personas.
//  - Retardo y ritmo de repetición: para acciones con bRepeat (navegar por menús), cuánto se
//    espera antes de repetir y cada cuánto se repite después.
//  - Tolerancia de doble clic: tiempo y distancia máximos entre dos pulsaciones para que cuenten
//    como doble toque (más tiempo y distancia para quien tiene temblor o movilidad reducida).
#pragma once

#include <memory>
#include <string_view>
#include <vector>

#include "Containers/Array.h"
#include "Delegate.h"
#include "InputState.h"
#include "Math/Vector2.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"
#include "String/Name.h"

namespace Faro
{
    FARO_ENUM(EInputValueType, uint8, Digital, Axis1D, Axis2D);

    // Cuándo cuenta una asignación: mientras se mantiene, o solo en el fotograma de un doble toque.
    FARO_ENUM(EInputTrigger, uint8, Down, DoubleTap);

    struct FInputModifiers
    {
        FARO_STRUCT(FInputModifiers)
        // Por debajo de este valor (en magnitud) el eje cuenta como 0; por encima se reescala
        // para que el recorrido útil siga yendo de 0 a 1 (sin salto al salir de la zona muerta).
        FARO_PROPERTY("Modificadores", float, DeadZone, .Range(0.0, 0.95)) = 0.0f;
        FARO_PROPERTY("Modificadores", float, Scale) = 1.0f;
        FARO_PROPERTY("Modificadores", bool, bInvert) = false;
        // En acciones 2D: el valor va al eje Y en lugar del X (W y S mueven en vertical).
        FARO_PROPERTY("Modificadores", bool, bToYAxis) = false;

        [[nodiscard]] float Apply(float Value) const noexcept;
    };

    struct FKeyMapping
    {
        FName Action;
        FKey Key;
        FKey DefaultKey; // la del diseño del juego; sirve para deshacer un remapeo
        FInputModifiers Modifiers;
        EInputTrigger Trigger = EInputTrigger::Down;
    };

    struct FInputActionValue
    {
        FVector2 Value;
        bool bActive = false;

        [[nodiscard]] float GetAxis() const noexcept { return Value.X; }
    };

    class FInputAction
    {
    public:
        FInputAction(FName InName, FString InDisplayName, EInputValueType InType)
            : Name(InName), DisplayName(std::move(InDisplayName)), Type(InType)
        {
        }

        [[nodiscard]] FName GetName() const noexcept { return Name; }
        // Nombre legible ("Saltar"): para mostrar, anunciar y la futura UI de remapeo.
        [[nodiscard]] const FString& GetDisplayName() const noexcept { return DisplayName; }
        [[nodiscard]] EInputValueType GetValueType() const noexcept { return Type; }
        [[nodiscard]] const FInputActionValue& GetValue() const noexcept { return Current; }
        [[nodiscard]] bool IsActive() const noexcept { return Current.bActive; }

        // Si la opción "mantener -> conmutar" se aplica a esta acción (solo acciones digitales).
        bool bAllowToggle = false;
        // Si OnTriggered se repite con el retardo y el ritmo de las opciones (navegar menús).
        // Si no, OnTriggered se emite en cada fotograma mientras la acción esté activa.
        bool bRepeat = false;

        TMulticastDelegate<const FInputActionValue&> OnStarted;
        TMulticastDelegate<const FInputActionValue&> OnTriggered;
        TMulticastDelegate<const FInputActionValue&> OnCompleted;

    private:
        friend class FInputMapper;

        FName Name;
        FString DisplayName;
        EInputValueType Type;
        FInputActionValue Current;
        bool bRawWasActive = false;
        bool bToggledOn = false;
        double NextRepeatTime = 0.0;
    };

    class FInputMappingContext
    {
    public:
        explicit FInputMappingContext(FName InName, bool bInConsumeInput = true)
            : Name(InName), bConsumeInput(bInConsumeInput)
        {
        }

        // Añade una asignación. Devuelve su número de ranura dentro de la acción en este
        // contexto (0 para la primera asignación de la acción, 1 para la segunda...). El
        // remapeo se refiere a una asignación por (contexto, acción, ranura).
        int32 Map(FName Action, FKey Key, const FInputModifiers& Modifiers = {}, EInputTrigger Trigger = EInputTrigger::Down);

        [[nodiscard]] FName GetName() const noexcept { return Name; }
        [[nodiscard]] bool ConsumesInput() const noexcept { return bConsumeInput; }
        [[nodiscard]] const std::vector<FKeyMapping>& GetMappings() const noexcept { return Mappings; }
        [[nodiscard]] FKeyMapping* FindMapping(FName Action, int32 Slot);
        [[nodiscard]] const FKeyMapping* FindMapping(FName Action, int32 Slot) const;

    private:
        friend class FInputMapper;

        FName Name;
        bool bConsumeInput = true;
        std::vector<FKeyMapping> Mappings;
    };

    struct FInputAccessibilityOptions
    {
        FARO_STRUCT(FInputAccessibilityOptions)
        FARO_PROPERTY("Accesibilidad", bool, bHoldToToggle) = false;
        FARO_PROPERTY("Accesibilidad", float, RepeatDelay, .Range(0.05, 5.0)) = 0.5f;    // segundos
        FARO_PROPERTY("Accesibilidad", float, RepeatInterval, .Range(0.02, 2.0)) = 0.1f; // segundos
        FARO_PROPERTY("Accesibilidad", float, DoubleClickTime, .Range(0.1, 3.0)) = 0.5f; // segundos
        FARO_PROPERTY("Accesibilidad", float, DoubleClickDistance, .Range(0.0, 200.0)) = 8.0f; // píxeles
    };

    struct FInputRemap
    {
        FARO_STRUCT(FInputRemap)
        FARO_PROPERTY("Remapeo", FName, Context);
        FARO_PROPERTY("Remapeo", FName, Action);
        FARO_PROPERTY("Remapeo", int32, Slot) = 0;
        FARO_PROPERTY("Remapeo", FString, Key); // nombre estable (FKey::GetName)
    };

    struct FInputUserSettings
    {
        FARO_STRUCT(FInputUserSettings)
        FARO_PROPERTY("General", int32, Version) = 1;
        FARO_PROPERTY("General", FInputAccessibilityOptions, Accessibility);
        FARO_PROPERTY("General", TArray<FInputRemap>, Remaps);
    };

    class FInputMapper
    {
    public:
        // Valor a partir del cual un eje cuenta como "pulsado" en una acción digital (gatillo
        // usado como botón). Igual que el umbral de activación de Enhanced Input.
        static constexpr float ActuationThreshold = 0.5f;

        FInputAction& AddAction(FName Name, FString DisplayName, EInputValueType Type);
        [[nodiscard]] FInputAction* FindAction(FName Name);
        [[nodiscard]] const FInputAction* FindAction(FName Name) const;
        [[nodiscard]] const std::vector<std::unique_ptr<FInputAction>>& GetActions() const noexcept { return Actions; }

        // Los contextos no son propiedad del mapeador: deben vivir mientras estén añadidos.
        // A igual prioridad, el último añadido queda encima (como una pila).
        void AddContext(FInputMappingContext& Context, int32 Priority = 0);
        bool RemoveContext(const FInputMappingContext& Context);
        [[nodiscard]] FInputMappingContext* FindContext(FName Name);
        [[nodiscard]] const FInputMappingContext* FindContext(FName Name) const;

        // Evalúa la entrada del fotograma. Now: segundos del mismo reloj que FKeyEvent::Time.
        void Update(const FInputState& State, double Now);

        // Remapeo: cambia la tecla de una asignación y lo apunta en los ajustes del jugador.
        bool Remap(FName Context, FName Action, int32 Slot, FKey NewKey);
        // Vuelve a las teclas de diseño en todos los contextos y borra los remapeos.
        void ResetRemaps();

        [[nodiscard]] const FInputUserSettings& GetSettings() const noexcept { return Settings; }
        [[nodiscard]] FInputAccessibilityOptions& GetOptions() noexcept { return Settings.Accessibility; }
        // Sustituye todos los ajustes (por ejemplo, al cargar) y aplica los remapeos.
        void SetSettings(const FInputUserSettings& NewSettings);

        // Guardado y carga en rutas virtuales ("/Saved/Config/Input.json"). Si el archivo no
        // existe, Load deja los ajustes por defecto y devuelve false sin error en el registro.
        bool SaveSettings(std::string_view VirtualPath) const;
        bool LoadSettings(std::string_view VirtualPath, FString* OutError = nullptr);

    private:
        struct FContextEntry
        {
            FInputMappingContext* Context = nullptr;
            int32 Priority = 0;
        };

        void ApplyRemaps(FInputMappingContext& Context);
        void UpdateAction(FInputAction& Action, FVector2 Sum, bool bRawActive, double Now);

        std::vector<std::unique_ptr<FInputAction>> Actions;
        std::vector<FContextEntry> Contexts; // ordenados de mayor a menor prioridad
        FInputUserSettings Settings;
        // Última pulsación de cada tecla, para el doble toque.
        std::vector<FKeyEvent> LastPresses;
    };
}
