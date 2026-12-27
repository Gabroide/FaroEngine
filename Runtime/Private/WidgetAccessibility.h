// WidgetAccessibility.h — los widgets de una pantalla vistos como árbol de UI Automation (12B).
//
// Une dos módulos que no se conocen: Engine (UWidget, FWidgetNavigator) y AccessibilityKit (FAccessibleElements).
//  - Los paneles sin nombre solo colocan: no salen en el árbol y sus hijos suben de nivel. Los adornos tampoco.
//  - Las opciones de una lista desplegable no son widgets: salen como hijas de la lista mientras está abierta, y la
//    resaltada tiene el foco. Así el lector dice «Cian, 3 de 4», como en cualquier lista de Windows.
//  - Lo que pide el lector pasa por el navegador, igual que un clic: mismo foco, mismos avisos.
#pragma once

#include <optional>
#include <vector>

#include "AccessibleElements.h"
#include "Object/WeakObjectPtr.h"
#include "UI/WidgetNavigation.h"

namespace Faro
{
    class FWidgetElementSource final : public AccessibilityKit::IElementTreeSource
    {
    public:
        explicit FWidgetElementSource(FWidgetNavigator& InNavigator) : Navigator(InNavigator) {}

        // Punto de la pantalla donde está la esquina superior izquierda de la vista.
        void SetViewOrigin(FVector2 InOrigin) noexcept { Origin = InOrigin; }
        // Una vista ampliada o reducida (la prueba del editor, 12C): píxeles por unidad y lo que se ve de ella en la pantalla.
        void SetView(FVector2 InOrigin, float InScale, const FWidgetRect& InClip)
        {
            Origin = InOrigin;
            Scale = InScale;
            Clip = InClip;
        }

        // Un widget suelto que se ve aunque la pantalla esté cerrada: los subtítulos. Se lee, pero no recibe el foco.
        void SetOverlay(UWidget* InOverlay) { Overlay = InOverlay; }

        [[nodiscard]] TArray<uint64> GetElementChildren(uint64 Parent) override;
        [[nodiscard]] uint64 GetElementParent(uint64 Id) override;
        bool GetElementInfo(uint64 Id, AccessibilityKit::FElementInfo& OutInfo) override;
        [[nodiscard]] uint64 GetFocusedElement() override;
        [[nodiscard]] uint64 FindElementAt(double ScreenX, double ScreenY) override;

        bool FocusElement(uint64 Id) override;
        bool InvokeElement(uint64 Id) override;
        bool SetElementNumber(uint64 Id, double Value) override;
        bool SetElementText(uint64 Id, const FString& Value) override;
        bool SetElementExpanded(uint64 Id, bool bExpanded) override;
        bool SelectElement(uint64 Id) override;
        bool ScrollElementTo(uint64 Id, double Percent) override;
        bool ScrollElementIntoView(uint64 Id) override;

    private:
        // Un identificador es un widget y, en sus 16 bits bajos, la opción más uno (0 = el propio widget).
        struct FTarget
        {
            UWidget* Widget = nullptr; // nulo: ya no existe o no está en la pantalla
            int32 Option = -1;
        };

        [[nodiscard]] FTarget Resolve(uint64 Id) const;
        [[nodiscard]] uint64 GetId(UWidget& Widget);
        [[nodiscard]] static bool IsExposed(const UWidget& Widget);
        void AddExposed(UWidget& Widget, TArray<uint64>& Out);
        void SetRect(const FWidgetRect& Full, const FWidgetRect& Visible, AccessibilityKit::FElementInfo& Out) const;

        FWidgetNavigator& Navigator;
        TWeakObjectPtr<UWidget> Overlay;
        FVector2 Origin;
        float Scale = 1.0f;
        std::optional<FWidgetRect> Clip;
        std::vector<TWeakObjectPtr<UWidget>> Known; // el widget número N es Known[N - 1]; nunca se reutilizan
    };
}
