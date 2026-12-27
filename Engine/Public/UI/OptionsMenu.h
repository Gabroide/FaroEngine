// OptionsMenu.h — FOptionsMenu: menú de opciones de accesibilidad listo para cualquier juego (12D).
//
//     Options.Build(*Scroll, Settings, Config, Mapper, Navigator, {.OnChanged = ..., .OnRemap = ..., .OnClosed = ...});
//     Options.Open();
//
// Un índice con una página por tema (Subtítulos, Visión, Juego, Controles, Narrador): con el teclado o el mando,
// una sola lista de sesenta controles sería eterna. Cancelar vuelve atrás de una en una, y el foco vuelve al botón
// por el que se entró.
//
// El kit pinta y cambia FGameAccessibilitySettings; no guarda ni aplica nada: avisa con OnChanged. Va dentro del panel que
// le den, así que hereda el tema, el foco, el lector de pantalla y el narrador de la pantalla que lo contiene.
#pragma once

#include <functional>

#include "Accessibility/GameAccessibilitySettings.h"
#include "AudioMixer.h"
#include "Input/InputRemapping.h"
#include "UI/WidgetNavigation.h"

namespace Faro
{
    class UButton;
    class UCheckBox;
    class UComboBox;
    class UPanelWidget;
    class USlider;
    class USubtitleBox;
    class UTextBlock;

    enum class EOptionsPage : uint8
    {
        Index,
        Subtitles,
        Vision,
        Game,
        Sound, // solo si el juego presta sus volúmenes (FCallbacks::Mix)
        Controls,
        Narrator,
        Count,
    };

    // El tema con el grosor y el color de foco que eligió el jugador.
    [[nodiscard]] FWidgetTheme ApplyPlayerTheme(FWidgetTheme Theme, const FGameAccessibilitySettings& Settings);
    // Las teclas de los menús, según el contexto de interfaz de la configuración. Tab, Escape, Intro, A, B, Inicio, Fin, Re Pág
    // y Av Pág valen siempre: con un remapeo equivocado se puede volver aquí a deshacerlo.
    void ApplyInterfaceBindings(const FInputConfig& Config, const FInputMapper& Mapper, TArray<FWidgetKeyBinding>& OutBindings);

    class FOptionsMenu
    {
    public:
        struct FCallbacks
        {
            std::function<void()> OnChanged;      // cambió algo de FGameAccessibilitySettings
            std::function<void()> OnInputChanged; // cambió algo de FInputAccessibilityOptions
            Audio::FAudioMixSettings* Mix = nullptr;      // tiene que vivir más que el menú
            std::function<void(int32 Group)> OnMixChanged; // 0 = general; los demás, AudioGroups[Group - 1]; -1 = todos a la vez
            std::function<void(const FRemapTarget& Target)> OnRemap;
            std::function<void()> OnResetControls;
            std::function<void(bool bUndone)> OnReset; // todo menos las teclas ha vuelto a su valor de serie, o a como estaba antes
            std::function<void(const FText& Title)> OnPageShown;
            std::function<void()> OnClosed; // se ha vuelto atrás desde el índice
        };

        // Todo lo que recibe tiene que vivir más que el menú. Queda cerrado.
        void Build(UPanelWidget& Parent, FGameAccessibilitySettings& InSettings, const FInputConfig& InConfig, FInputMapper& InMapper,
                   FWidgetNavigator& InNavigator, FCallbacks InCallbacks);

        void Open() { ShowPage(EOptionsPage::Index); }
        void ShowPage(EOptionsPage NewPage);
        // Una página atrás. Falso si estaba cerrado: Cancelar es entonces de la pantalla.
        bool GoBack();
        void Close();
        [[nodiscard]] bool IsOpen() const noexcept { return Page != EOptionsPage::Count; }
        [[nodiscard]] EOptionsPage GetPage() const noexcept { return Page; }

        // Pone en los controles lo que dicen los ajustes, que también cambian por otros caminos (F6, menú de la ventana).
        void Refresh(bool bHighContrast);
        // Las teclas que enseñan los botones; tras cambiar o restablecer alguna.
        void RefreshBindings();

    private:
        struct FBindingButton
        {
            FRemapTarget Target;
            UButton* Button = nullptr;
        };

        [[nodiscard]] UPanelWidget* AddPage(UPanelWidget& Parent, EOptionsPage Id, const char* Name, const FText& Title, const FText& Help);
        void BuildSubtitles(UPanelWidget& Out);
        void BuildVision(UPanelWidget& Out);
        void BuildGame(UPanelWidget& Out);
        void BuildSound(UPanelWidget& Out);
        void BuildControls(UPanelWidget& Out);
        void BuildNarrator(UPanelWidget& Out);
        void ResetAll();
        void UndoReset();
        void ReplaceAll(const FGameAccessibilitySettings& NewSettings, const FInputAccessibilityOptions& NewInput, const Audio::FAudioMixSettings& NewMix);
        void NotifyChanged();

        // Controles que escriben en un ajuste. Mientras se refrescan no avisan: nadie ha elegido nada.
        UCheckBox* AddCheck(UPanelWidget& Out, const char* Name, const FText& Label, const FText& Help, std::function<void(bool)> Set);
        UComboBox* AddCombo(UPanelWidget& Out, const char* Name, const FText& Label, const FText& Help, TArray<FText> Choices, std::function<void(int32)> Set);
        USlider* AddSlider(UPanelWidget& Out, const char* Name, const FText& Label, const FText& Help, float Minimum, float Maximum, float Step,
                           std::function<FString(float)> Format, std::function<void(float)> Set);
        UTextBlock* AddText(UPanelWidget& Out, const char* Name, const FText& Text);
        UButton* AddButton(UPanelWidget& Out, const char* Name, const FText& Label, const FText& Help, std::function<void()> Do);

        FGameAccessibilitySettings* Settings = nullptr;
        const FInputConfig* Config = nullptr;
        FInputMapper* Mapper = nullptr;
        FWidgetNavigator* Navigator = nullptr;
        FCallbacks Callbacks;
        EOptionsPage Page = EOptionsPage::Count; // Count = cerrado
        bool bRefreshing = false;
        FGameAccessibilitySettings SettingsBeforeReset;
        FInputAccessibilityOptions InputBeforeReset;
        Audio::FAudioMixSettings MixBeforeReset;
        UButton* ResetButton = nullptr;
        UButton* UndoButton = nullptr; // solo tras restablecer, hasta salir de las opciones

        // Los posee el árbol, que mantiene vivo la pantalla.
        UPanelWidget* Pages[static_cast<size_t>(EOptionsPage::Count)] = {};
        UButton* Entries[static_cast<size_t>(EOptionsPage::Count)] = {}; // el botón del índice que abre cada página
        FText Titles[static_cast<size_t>(EOptionsPage::Count)];
        TArray<FBindingButton> BindingButtons;

        UCheckBox* Subtitles = nullptr;
        UCheckBox* SoundSubtitles = nullptr;
        USlider* SubtitleScale = nullptr;
        UComboBox* SubtitleBackground = nullptr;
        UCheckBox* SubtitleSpeaker = nullptr;
        UCheckBox* SubtitleDirection = nullptr;
        USubtitleBox* Sample = nullptr;
        UComboBox* InterfaceScale = nullptr; // no un deslizador: al arrastrarlo, cambiaría de tamaño bajo el ratón
        UComboBox* ColorBlind = nullptr;
        USlider* FocusThickness = nullptr;
        UComboBox* FocusColor = nullptr;
        UTextBlock* HighContrastNote = nullptr;
        USlider* GameSpeed = nullptr;
        UComboBox* AimAssist = nullptr;
        UComboBox* CameraMotion = nullptr;
        UCheckBox* MouseLook = nullptr;
        USlider* Volumes[Audio::AudioGroupCount + 1] = {}; // el primero, el general
        UCheckBox* Mutes[Audio::AudioGroupCount + 1] = {};
        UCheckBox* HoldToToggle = nullptr;
        USlider* RepeatDelay = nullptr;
        USlider* DoubleClickTime = nullptr;
        UComboBox* NarratorMode = nullptr;
        USlider* NarratorRate = nullptr;
        USlider* NarratorVolume = nullptr;
    };
}
