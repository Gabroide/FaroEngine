// PanelWidgets.h — widgets que colocan a otros: Canvas, cajas y ScrollBox.
//
// El orden de los hijos es el orden del tabulador y el de lectura: colócalos como se deben leer.
#pragma once

#include "UI/Widget.h"

namespace Faro
{
    class UPanelWidget : public UWidget
    {
        FARO_CLASS(UPanelWidget, UWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UPanelWidget", "panel"),
                           FARO_TEXT("Tipos", "UPanelWidget.Description", "Widget que contiene y coloca a otros."))
    public:
        // Fondo liso con borde, para que el texto se lea sobre la escena 3D.
        FARO_PROPERTY("Aspecto", bool, bDrawBackground) = false;
        // Color del fondo en vez del que da el tema. Con el alto contraste de Windows no se usa.
        FARO_PROPERTY("Aspecto", bool, bCustomBackground) = false;
        FARO_PROPERTY("Aspecto", FLinearColor, BackgroundColor){0.007f, 0.009f, 0.014f, 1.0f};
        // Aire entre el borde del panel y sus hijos, en unidades.
        FARO_PROPERTY("Aspecto", float, ContentPadding, .Min(0)) = 0.0f;

        // Crea un hijo al final. El panel lo mantiene vivo.
        template <typename T>
            requires std::derived_from<T, UWidget>
        T* Add(FName Name = FName())
        {
            T* const Child = NewObject<T>(this, Name);
            AddChild(Child);
            return Child;
        }
        // Lo quita de su panel anterior, si tenía. No hace nada si crearía un ciclo.
        void AddChild(UWidget* Child) { InsertChild(Child, GetChildCount()); }
        // Index cuenta los hijos como están antes de moverlo; fuera de rango = al final.
        void InsertChild(UWidget* Child, int32 Index);
        [[nodiscard]] int32 GetChildIndex(const UWidget* Child) const; // -1 si no es suyo
        void RemoveChild(UWidget* Child);
        void ClearChildren();

        [[nodiscard]] EWidgetRole GetRole() const override { return EWidgetRole::Panel; }
        [[nodiscard]] int32 GetChildCount() const override { return static_cast<int32>(Children.size()); }
        [[nodiscard]] UWidget* GetChildAt(int32 Index) const override;
        void AddReferencedObjects(FReferenceCollector& Collector) override;

    protected:
        void OnPaint(const FWidgetPaint& Out) const override;
        void PaintBackground(const FWidgetPaint& Out) const;
        // Rectángulo de los hijos dentro de este widget.
        [[nodiscard]] FWidgetRect GetContentRect(const FWidgetContext& Context) const;
        // Los que cuentan para colocar: ni nulos (recolectados) ni Collapsed.
        [[nodiscard]] TArray<UWidget*> GetLayoutChildren() const;

    private:
        TArray<UWidget*> Children;
    };

    // Coloca cada hijo con un ancla y un desplazamiento. Nunca los deja salir de la vista: con texto
    // grande, un hijo que ya no cabe se recorta al tamaño del Canvas en vez de perderse por un lado.
    class UCanvasPanel : public UPanelWidget
    {
        FARO_CLASS(UCanvasPanel, UPanelWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UCanvasPanel", "Canvas"),
                           FARO_TEXT("Tipos", "UCanvasPanel.Description", "Coloca a sus hijos libremente, anclados a un punto."))
    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnArrange(const FWidgetContext& Context) override;
    };

    class UVerticalBox : public UPanelWidget
    {
        FARO_CLASS(UVerticalBox, UPanelWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UVerticalBox", "caja vertical"),
                           FARO_TEXT("Tipos", "UVerticalBox.Description", "Coloca a sus hijos uno debajo de otro."))
    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnArrange(const FWidgetContext& Context) override;
    };

    class UHorizontalBox : public UPanelWidget
    {
        FARO_CLASS(UHorizontalBox, UPanelWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UHorizontalBox", "caja horizontal"),
                           FARO_TEXT("Tipos", "UHorizontalBox.Description", "Coloca a sus hijos uno al lado de otro."))
    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnArrange(const FWidgetContext& Context) override;
    };

    // Columna que se desplaza en vertical si no cabe. Rueda, arrastrar la barra, Re Pág y Av Pág, palanca
    // derecha; y sola, para enseñar el widget con el foco. Sin nada enfocable dentro (un texto largo) y
    // con contenido oculto, recibe ella el foco: si no, el teclado no podría leer el final.
    class UScrollBox : public UPanelWidget
    {
        FARO_CLASS(UScrollBox, UPanelWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UScrollBox", "zona desplazable"),
                           FARO_TEXT("Tipos", "UScrollBox.Description", "Coloca a sus hijos en columna y se desplaza si no caben."))
    public:
        [[nodiscard]] EWidgetRole GetRole() const override { return EWidgetRole::ScrollArea; }
        [[nodiscard]] FString GetValueText() const override;
        [[nodiscard]] bool IsFocusable() const override;
        bool HandleAction(EWidgetAction Action) override;
        void PointerDown(FVector2 Position) override;
        void PointerDrag(FVector2 Position) override;

        [[nodiscard]] bool CanScroll() const noexcept { return ContentHeight > ViewHeight + 0.5f; }
        [[nodiscard]] float GetOffset() const noexcept { return Offset; }
        [[nodiscard]] float GetMaxOffset() const noexcept { return FMath::Max(0.0f, ContentHeight - ViewHeight); }
        // Parte del contenido que cabe a la vez, de 0 a 1.
        [[nodiscard]] float GetViewFraction() const noexcept { return ContentHeight > 0.0f ? FMath::Min(ViewHeight / ContentHeight, 1.0f) : 1.0f; }
        // Píxeles. Falso si ya estaba en el tope.
        bool ScrollBy(float Pixels);
        void ScrollPage(int32 Direction) { ScrollBy(ViewHeight * 0.85f * static_cast<float>(Direction)); }
        // Lo justo para que se vea, con sitio para su marco de foco.
        void ScrollIntoView(const FWidgetRect& Target, float Margin);
        [[nodiscard]] const FWidgetRect& GetBarRect() const noexcept { return BarRect; }

    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnArrange(const FWidgetContext& Context) override;
        void OnPaint(const FWidgetPaint& Out) const override;

    private:
        [[nodiscard]] FWidgetRect GetThumbRect() const;

        float Offset = 0.0f;         // píxeles
        float ArrangedOffset = 0.0f; // el de la última colocación: con él están calculadas las posiciones de los hijos
        float ContentHeight = 0.0f;
        float ViewHeight = 0.0f;
        float MinThumb = 24.0f;
        FWidgetRect BarRect; // vacío si todo cabe
        float DragOffset = 0.0f;
    };
}
