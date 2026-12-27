// Widget.h — UWidget: la base de la interfaz de juego (el equivalente a UMG).
//
// Un widget sabe medirse, colocarse, pintarse en una lista de dibujo y contar QUÉ ES con palabras. No
// toca la GPU ni la ventana: por eso las pruebas lo ejercitan entero sin pantalla.
//
// Cada fotograma, FWidgetNavigator hace tres pasadas sobre el árbol:
//   1. Medir (de abajo arriba): cuánto querría ocupar cada uno con el ancho disponible.
//   2. Colocar (de arriba abajo): qué rectángulo le toca, en píxeles de la vista.
//   3. Pintar: órdenes en un FUIDrawList.
// Medir siempre, en vez de avisar de los cambios, es más simple y no deja nada mal colocado al cambiar
// el DPI, el tamaño de texto o el idioma; DirectWrite reutiliza los textos ya medidos.
//
// ACCESIBILIDAD: nombre, rol, descripción, estado y valor forman parte de la base, no de un añadido.
// GetAccessibleInfo los da juntos; FindWidgetAccessibilityProblems señala lo que un lector no podría decir.
#pragma once

#include "Containers/Array.h"
#include "Object/GarbageCollector.h"
#include "Object/Object.h"
#include "Object/WeakObjectPtr.h"
#include "String/Text.h"
#include "UIRenderer.h"

namespace Faro
{
    class UPanelWidget;
    using FWidgetRect = Renderer::FUIRect;

    FARO_ENUM(EWidgetRole, uint8, None, Panel, Button, Text, Image, Slider, CheckBox, ComboBox, ProgressBar, ScrollArea);
    // Hidden ocupa su sitio sin verse; Collapsed ni eso. Ninguno de los dos existe para el foco ni el lector.
    FARO_ENUM(EWidgetVisibility, uint8, Visible, Hidden, Collapsed);
    FARO_ENUM(EWidgetAlign, uint8, Fill, Start, Center, End);

    // Nombre del rol para decirlo en voz alta ("botón"). Vacío para None y Panel: no aportan nada.
    [[nodiscard]] FText GetWidgetRoleName(EWidgetRole Role);

    // Lo que un widget pide a la navegación o recibe de ella, venga de teclado, mando o ratón.
    enum class EWidgetAction : uint8
    {
        None,
        Next,
        Previous,
        Up,
        Down,
        Left,
        Right,
        Home,
        End,
        PageUp,
        PageDown,
        Accept,
        Cancel,
    };

    // Colores y medidas de toda la interfaz. Las medidas son unidades: 1 = un píxel a 100 % de escala.
    struct FWidgetTheme
    {
        FColor Panel{20, 24, 32};
        FColor Fill{44, 52, 68};
        FColor FillHovered{62, 74, 98};
        FColor FillPressed{28, 34, 46};
        FColor Text{240, 242, 248};
        FColor TextDisabled{170, 176, 188};
        FColor Border{150, 160, 180};
        FColor Accent{255, 196, 64};
        FColor AccentText{16, 18, 24};
        FColor Focus{255, 214, 0};
        // Los colores son los de Windows: ningún widget debe usar los suyos.
        bool bHighContrast = false;

        float TextSize = 18.0f;
        float FocusThickness = 4.0f; // nunca se dibuja con menos de MinFocusThickness
        float FocusGap = 2.0f;       // aire entre el widget y su marco
        float CornerRadius = 4.0f;
        float MinTargetSize = 40.0f; // alto mínimo de lo que se pulsa: temblor, pantallas táctiles

        static constexpr float MinFocusThickness = 3.0f;
        [[nodiscard]] float GetFocusThickness() const noexcept { return FMath::Max(FocusThickness, MinFocusThickness); }
        // Lo que sobresale el marco de foco (con su filete) de su widget.
        [[nodiscard]] float GetFocusExtent() const noexcept { return FocusGap + GetFocusThickness() + 2.0f * FocusOutline; }
        // Filete a ambos lados del marco, blanco o negro: el que más contraste con Focus. Así el marco se
        // distingue 3:1 sobre CUALQUIER fondo y con cualquier color que elija el jugador.
        static constexpr float FocusOutline = 1.5f;
        [[nodiscard]] FColor GetFocusOutlineColor() const noexcept;

        // Alto contraste de Windows: solo los colores que eligió el usuario.
        [[nodiscard]] static FWidgetTheme MakeHighContrast(FColor Window, FColor WindowText, FColor Highlight, FColor HighlightText,
                                                           FColor GrayText);
    };

    // Con qué se mide, coloca y pinta en este fotograma.
    struct FWidgetContext
    {
        const FWidgetTheme& Theme;
        Renderer::IUITextMeasurer& Measurer;
        FVector2 ViewSize;       // píxeles
        float Scale = 1.0f;      // DPI por la escala de interfaz del jugador
        float TextScale = 1.0f;  // tamaño de texto del sistema, encima de la escala

        [[nodiscard]] float Px(float Units) const noexcept { return Units * Scale; }
        [[nodiscard]] Renderer::FUITextStyle TextStyle(float Units = 0.0f, bool bBold = false) const;
        [[nodiscard]] FVector2 Measure(const FString& Text, const Renderer::FUITextStyle& Style, float MaxWidth) const;
    };

    struct FWidgetPaint
    {
        const FWidgetContext& Context;
        Renderer::FUIDrawList& List;
        const class UWidget* Focused = nullptr;
        const class UWidget* Hovered = nullptr;
        const class UWidget* Pressed = nullptr;
    };

    // Un FVector2 que la reflexión conoce: se guarda con el widget y se edita en Detalles.
    struct FWidgetPoint
    {
        FARO_STRUCT(FWidgetPoint)

        FARO_PROPERTY("Colocación", float, X) = 0.0f;
        FARO_PROPERTY("Colocación", float, Y) = 0.0f;

        FWidgetPoint() = default;
        FWidgetPoint(float InX, float InY) : X(InX), Y(InY) {}
        FWidgetPoint(FVector2 Point) : X(Point.X), Y(Point.Y) {}
        operator FVector2() const { return {X, Y}; }
    };

    // Cómo coloca el panel a este hijo. Cada panel usa lo suyo y no mira lo demás.
    struct FWidgetSlot
    {
        FARO_STRUCT(FWidgetSlot)

        // Cajas y ScrollBox.
        FARO_PROPERTY("Colocación", float, Padding, .Min(0)) = 0.0f; // unidades, por los cuatro lados
        FARO_PROPERTY("Colocación", EWidgetAlign, HorizontalAlign) = EWidgetAlign::Fill;
        FARO_PROPERTY("Colocación", EWidgetAlign, VerticalAlign) = EWidgetAlign::Fill;
        FARO_PROPERTY("Colocación", float, Fill, .Min(0)) = 0.0f; // 0 = lo que mida; > 0 = parte del espacio sobrante

        // Canvas.
        FARO_PROPERTY("Colocación", FWidgetPoint, Anchor);    // punto del Canvas, de 0 a 1
        FARO_PROPERTY("Colocación", FWidgetPoint, Alignment); // punto del widget que cae en el ancla, de 0 a 1
        FARO_PROPERTY("Colocación", FWidgetPoint, Position);  // desplazamiento en unidades
        FARO_PROPERTY("Colocación", FWidgetPoint, Size);      // unidades; 0 en un eje = lo que mida
    };

    struct FWidgetAccessibleInfo
    {
        EWidgetRole Role = EWidgetRole::None;
        FString Name;
        FString RoleName;
        FString Description;
        FString State; // "activada", "desplegado", "no disponible"
        FString Value; // "70 %", "Fácil"

        // Todo en una frase, lo importante primero: "Color, lista desplegable, Amarillo. Color del marco."
        [[nodiscard]] FString ToSentence() const;
    };

    class UWidget : public UObject
    {
        FARO_CLASS(UWidget, UObject)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UWidget", "widget"),
                           FARO_TEXT("Tipos", "UWidget.Description", "Base de los elementos de la interfaz de juego."))
    public:
        // Vacío = el que se deduce del contenido (la etiqueta de un botón, el texto de un texto).
        FARO_PROPERTY("Accesibilidad", FText, AccessibleName);
        FARO_PROPERTY("Accesibilidad", FText, AccessibleDescription);
        // Puro adorno: el lector no lo menciona y no se le exige nombre.
        FARO_PROPERTY("Accesibilidad", bool, bDecorative) = false;
        FARO_PROPERTY("Comportamiento", bool, bEnabled) = true;
        FARO_PROPERTY("Comportamiento", EWidgetVisibility, Visibility) = EWidgetVisibility::Visible;
        FARO_PROPERTY("Colocación", FWidgetSlot, Slot, .Inline());

        // --- Accesibilidad ---------------------------------------------------------------------
        [[nodiscard]] virtual EWidgetRole GetRole() const { return EWidgetRole::None; }
        [[nodiscard]] virtual FString GetAccessibleName() const { return AccessibleName.ToString(); }
        [[nodiscard]] virtual FString GetValueText() const { return FString(); }
        [[nodiscard]] virtual FString GetStateText() const { return FString(); }
        [[nodiscard]] FWidgetAccessibleInfo GetAccessibleInfo() const;

        // --- Árbol -----------------------------------------------------------------------------
        [[nodiscard]] UPanelWidget* GetParent() const;
        [[nodiscard]] virtual int32 GetChildCount() const { return 0; }
        [[nodiscard]] virtual UWidget* GetChildAt(int32 Index) const;
        // Cuentan también los padres: dentro de un panel oculto nada es visible.
        [[nodiscard]] bool IsVisibleInTree() const;
        [[nodiscard]] bool IsEnabledInTree() const;

        // --- Foco y entrada --------------------------------------------------------------------
        // Si su tipo admite el foco. CanTakeFocus añade que ahora mismo pueda recibirlo.
        [[nodiscard]] virtual bool IsFocusable() const { return false; }
        [[nodiscard]] bool CanTakeFocus() const { return IsFocusable() && IsVisibleInTree() && IsEnabledInTree(); }
        // Verdadero si la usa él; si no, la navegación mueve el foco.
        virtual bool HandleAction(EWidgetAction Action);
        virtual void PointerDown(FVector2 Position);
        virtual void PointerDrag(FVector2 Position);
        // bInside: se soltó encima. Soltar fuera cancela: un clic equivocado se puede corregir.
        virtual void PointerUp(FVector2 Position, bool bInside);

        // Algo desplegado encima de los demás (la lista de un ComboBox). Vacío = nada.
        [[nodiscard]] virtual FWidgetRect GetPopupRect() const { return FWidgetRect(); }
        virtual void PopupPointerMove(FVector2 Position);
        virtual void PopupPointerUp(FVector2 Position);
        virtual void PopupWheel(float Notches);
        virtual void ClosePopup() {}

        // --- Colocación y dibujo ---------------------------------------------------------------
        FVector2 Measure(const FWidgetContext& Context, float MaxWidth);
        void Arrange(const FWidgetContext& Context, const FWidgetRect& Rect);
        void Paint(const FWidgetPaint& Out) const;
        virtual void PaintPopup(const FWidgetPaint& Out) const;
        [[nodiscard]] const FWidgetRect& GetGeometry() const noexcept { return Geometry; }
        [[nodiscard]] FVector2 GetDesiredSize() const noexcept { return DesiredSize; }

    protected:
        [[nodiscard]] virtual FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth);
        virtual void OnArrange(const FWidgetContext& Context);
        virtual void OnPaint(const FWidgetPaint& Out) const;

    private:
        friend class UPanelWidget;
        TWeakObjectPtr<UObject> Parent; // siempre un UPanelWidget: la plantilla exige un tipo ya definido
        FWidgetRect Geometry;
        FVector2 DesiredSize;
    };

    // Qué le falta a este widget (sin mirar a sus hijos) para que un lector lo pueda decir. Vacío si nada.
    [[nodiscard]] FString GetWidgetAccessibilityProblem(const UWidget& Widget);
    // Recorre el árbol y añade una frase por cada widget que un lector no podría nombrar.
    void FindWidgetAccessibilityProblems(const UWidget& Root, TArray<FString>& OutProblems);
}
