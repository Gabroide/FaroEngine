// ControlWidgets.h — widgets con contenido propio: botón, texto, imagen, deslizador, casilla, lista
// desplegable y barra de progreso.
//
// Los que tienen etiqueta la dibujan ellos mismos, y esa etiqueta es su nombre accesible: lo que se ve es
// lo que se oye, sin una segunda cadena que alguien olvide cambiar.
//
// Estados sin depender del color: el ratón encima engorda el borde, lo pulsado lo engorda más y hunde el
// texto, lo no disponible lleva borde a trazos.
#pragma once

#include <functional>
#include <memory>

#include "Delegate.h"
#include "UI/Widget.h"

namespace Faro
{
    class ULabeledWidget : public UWidget
    {
        FARO_CLASS(ULabeledWidget, UWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "ULabeledWidget", "widget con etiqueta"),
                           FARO_TEXT("Tipos", "ULabeledWidget.Description", "Base de los widgets que muestran su propio nombre."))
    public:
        FARO_PROPERTY("Contenido", FText, Label);
        [[nodiscard]] FString GetAccessibleName() const override;

    protected:
        void PaintFrame(const FWidgetPaint& Out, const FWidgetRect& Rect) const;
        [[nodiscard]] FColor GetTextColor(const FWidgetPaint& Out) const;
    };

    class UButton : public ULabeledWidget
    {
        FARO_CLASS(UButton, ULabeledWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UButton", "botón"),
                           FARO_TEXT("Tipos", "UButton.Description", "Hace algo al pulsarlo con Intro, Espacio, A o el ratón."))
    public:
        TMulticastDelegate<> OnClicked;

        [[nodiscard]] EWidgetRole GetRole() const override { return EWidgetRole::Button; }
        [[nodiscard]] bool IsFocusable() const override { return true; }
        bool HandleAction(EWidgetAction Action) override;
        void PointerUp(FVector2 Position, bool bInside) override;

    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnPaint(const FWidgetPaint& Out) const override;
    };

    class UTextBlock : public UWidget
    {
        FARO_CLASS(UTextBlock, UWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UTextBlock", "texto"),
                           FARO_TEXT("Tipos", "UTextBlock.Description", "Texto que se parte en líneas si no cabe."))
    public:
        FARO_PROPERTY("Contenido", FText, Text);
        FARO_PROPERTY("Aspecto", float, TextSize, .Min(0)) = 0.0f; // unidades; 0 = el del tema
        FARO_PROPERTY("Aspecto", bool, bBold) = false;
        FARO_PROPERTY("Aspecto", Renderer::EUITextAlign, Align) = Renderer::EUITextAlign::Left;
        // Color de la letra en vez del que da el tema. Con el alto contraste de Windows no se usa.
        FARO_PROPERTY("Aspecto", bool, bCustomColor) = false;
        FARO_PROPERTY("Aspecto", FLinearColor, Color) = FLinearColor::White;

        [[nodiscard]] EWidgetRole GetRole() const override { return EWidgetRole::Text; }
        [[nodiscard]] FString GetAccessibleName() const override;

    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnPaint(const FWidgetPaint& Out) const override;
    };

    class UImage : public UWidget
    {
        FARO_CLASS(UImage, UWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UImage", "imagen"),
                           FARO_TEXT("Tipos", "UImage.Description", "Imagen. Necesita nombre accesible, salvo que sea un adorno."))
    public:
        std::shared_ptr<const Renderer::FTextureData> Texture;
        // De qué asset sale Texture en una interfaz guardada (WidgetAsset.h). El código puede poner Texture sin más.
        FARO_PROPERTY("Contenido", FString, TexturePath,
                      .AssetExtensions("fasset").AssetTypes("Texture"));
        FARO_PROPERTY("Aspecto", FWidgetPoint, Size){64.0f, 64.0f}; // unidades; la imagen se ajusta dentro sin deformarse

        [[nodiscard]] EWidgetRole GetRole() const override { return EWidgetRole::Image; }

    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnPaint(const FWidgetPaint& Out) const override;
    };

    class USlider : public ULabeledWidget
    {
        FARO_CLASS(USlider, ULabeledWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "USlider", "control deslizante"),
                           FARO_TEXT("Tipos", "USlider.Description", "Elige un número con izquierda y derecha o arrastrando."))
    public:
        FARO_PROPERTY("Valor", float, MinValue) = 0.0f;
        FARO_PROPERTY("Valor", float, MaxValue) = 1.0f;
        FARO_PROPERTY("Valor", float, StepSize, .Min(0)) = 0.05f;
        // Cómo se dice y se escribe el valor. Sin función: porcentaje del recorrido.
        std::function<FString(float)> FormatValue;
        TMulticastDelegate<float> OnValueChanged;

        [[nodiscard]] float GetValue() const noexcept { return Value; }
        // Ajusta al paso y a los límites. Avisa solo si cambia de verdad.
        void SetValue(float NewValue);

        [[nodiscard]] EWidgetRole GetRole() const override { return EWidgetRole::Slider; }
        [[nodiscard]] FString GetValueText() const override;
        [[nodiscard]] bool IsFocusable() const override { return true; }
        bool HandleAction(EWidgetAction Action) override;
        void PointerDown(FVector2 Position) override;
        void PointerDrag(FVector2 Position) override;
        [[nodiscard]] const FWidgetRect& GetTrackRect() const noexcept { return TrackRect; }

    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnArrange(const FWidgetContext& Context) override;
        void OnPaint(const FWidgetPaint& Out) const override;

    private:
        [[nodiscard]] float GetFraction() const noexcept;

        FARO_PROPERTY("Valor", float, Value) = 0.0f;
        FWidgetRect TrackRect; // recorrido del centro del tirador
    };

    class UCheckBox : public ULabeledWidget
    {
        FARO_CLASS(UCheckBox, ULabeledWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UCheckBox", "casilla"),
                           FARO_TEXT("Tipos", "UCheckBox.Description", "Activa o desactiva una opción."))
    public:
        TMulticastDelegate<bool> OnCheckedChanged;

        [[nodiscard]] bool IsChecked() const noexcept { return bChecked; }
        void SetChecked(bool bNewChecked);

        [[nodiscard]] EWidgetRole GetRole() const override { return EWidgetRole::CheckBox; }
        [[nodiscard]] FString GetStateText() const override;
        [[nodiscard]] bool IsFocusable() const override { return true; }
        bool HandleAction(EWidgetAction Action) override;
        void PointerUp(FVector2 Position, bool bInside) override;

    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnPaint(const FWidgetPaint& Out) const override;

    private:
        FARO_PROPERTY("Valor", bool, bChecked) = false;
    };

    // Cerrada, arriba y abajo mueven el foco. Aceptar la abre; abierta, arriba y abajo recorren las
    // opciones, Aceptar elige y Cancelar o salir la cierran sin cambiar nada.
    class UComboBox : public ULabeledWidget
    {
        FARO_CLASS(UComboBox, ULabeledWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UComboBox", "lista desplegable"),
                           FARO_TEXT("Tipos", "UComboBox.Description", "Elige una opción de una lista que se abre al pulsarla."))
    public:
        FARO_PROPERTY("Contenido", TArray<FText>, Options);
        TMulticastDelegate<int32> OnSelectionChanged;

        [[nodiscard]] int32 GetSelectedIndex() const noexcept { return SelectedIndex; } // -1 = ninguna
        void SetSelectedIndex(int32 Index);
        [[nodiscard]] bool IsOpen() const noexcept { return bOpen; }
        // Elegir una opción y cerrar, sin recorrerlas (la tecnología de apoyo).
        void ChooseOption(int32 Index);
        [[nodiscard]] int32 GetHighlightedIndex() const noexcept { return bOpen ? HighlightedIndex : -1; }
        // Fila de la opción en la lista abierta; vacía si no se ve.
        [[nodiscard]] FWidgetRect GetOptionRect(int32 Index) const;

        [[nodiscard]] EWidgetRole GetRole() const override { return EWidgetRole::ComboBox; }
        [[nodiscard]] FString GetValueText() const override;
        [[nodiscard]] FString GetStateText() const override;
        [[nodiscard]] bool IsFocusable() const override { return true; }
        bool HandleAction(EWidgetAction Action) override;
        void PointerUp(FVector2 Position, bool bInside) override;
        [[nodiscard]] FWidgetRect GetPopupRect() const override;
        void PopupPointerMove(FVector2 Position) override;
        void PopupPointerUp(FVector2 Position) override;
        void PopupWheel(float Notches) override;
        void ClosePopup() override { bOpen = false; }
        void PaintPopup(const FWidgetPaint& Out) const override;

    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnArrange(const FWidgetContext& Context) override;
        void OnPaint(const FWidgetPaint& Out) const override;

    private:
        void Open();
        void Highlight(int32 Index);
        [[nodiscard]] int32 OptionAt(FVector2 Position) const;
        // Franja a la derecha con flechas para subir y bajar; vacía si caben todas las opciones.
        [[nodiscard]] FWidgetRect GetArrowsRect() const;

        FARO_PROPERTY("Valor", int32, SelectedIndex) = -1;
        int32 HighlightedIndex = 0;
        int32 FirstVisible = 0;
        int32 VisibleRows = 1;
        bool bOpen = false;
        float RowHeight = 1.0f;
        FWidgetRect BoxRect;
        FWidgetRect PopupRect;
    };

    class UProgressBar : public ULabeledWidget
    {
        FARO_CLASS(UProgressBar, ULabeledWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UProgressBar", "barra de progreso"),
                           FARO_TEXT("Tipos", "UProgressBar.Description", "Muestra cuánto se ha avanzado, con una barra y con texto."))
    public:
        FARO_PROPERTY("Valor", float, Percent, .Range(0, 1)) = 0.0f; // de 0 a 1
        FARO_PROPERTY("Contenido", FText, ValueText); // vacío = el porcentaje

        [[nodiscard]] EWidgetRole GetRole() const override { return EWidgetRole::ProgressBar; }
        [[nodiscard]] FString GetValueText() const override;

    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnPaint(const FWidgetPaint& Out) const override;
    };
}
