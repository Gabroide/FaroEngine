// AccessibleElements.h — árbol UI Automation para una interfaz dibujada por el motor (los widgets, 12B).
//
// FAccessibleScene da una lista plana de objetos; una interfaz necesita más: grupos dentro de grupos, un foco
// que se mueve y controles que se pulsan, se marcan, se despliegan o cambian de valor. Cada elemento ofrece los
// patrones UIA de su rol, y así el lector lo dice y lo maneja como un control de Windows cualquiera:
//   botón → Invoke; casilla → Toggle; deslizador → RangeValue y Value; lista → ExpandCollapse, Value y Selection;
//   opción de la lista → SelectionItem; zona desplazable → Scroll; todos → ScrollItem.
//
// AccessibilityKit no conoce los widgets: quien los tiene implementa IElementTreeSource. Los proveedores no guardan
// datos, solo el identificador, y preguntan cada vez: nunca dicen algo viejo.
//
// Hilos: como FAccessibleScene, todo ocurre en el hilo de la ventana, que debe ser STA y atender mensajes.
#pragma once

#include "AccessibleWindowRoot.h"
#include "Containers/Array.h"
#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro::AccessibilityKit
{
    enum class EElementRole : uint8
    {
        Group,
        Button,
        Text,
        Image,
        Slider,
        CheckBox,
        ComboBox,
        ListItem,
        ProgressBar,
        ScrollArea,
    };

    struct FElementInfo
    {
        EElementRole Role = EElementRole::Group;
        FString Name;
        FString Description;
        FString Value; // como se dice: "4 píxeles"
        bool bEnabled = true;
        bool bFocusable = false;
        bool bReadOnly = false; // el valor se lee, pero no se cambia

        // Coordenadas de PANTALLA, en píxeles físicos.
        bool bOnScreen = false;
        double Left = 0.0;
        double Top = 0.0;
        double Width = 0.0;
        double Height = 0.0;

        bool bChecked = false;  // casilla
        bool bExpanded = false; // lista desplegable
        bool bSelected = false; // opción
        int32 Position = 0;     // opción: 1 de…
        int32 SetSize = 0;      // …4

        // Deslizador y barra. Sin bHasRange solo se ofrece el texto: en una barra que dice "1 de 3", los lectores
        // preferirían el número y dirían "33 %".
        bool bHasRange = false;
        double Minimum = 0.0;
        double Maximum = 0.0;
        double Current = 0.0;
        double Step = 0.0;

        // Zona desplazable, de 0 a 100.
        bool bScrollable = false;
        double ScrollPercent = 0.0;
        double ViewPercent = 100.0;
    };

    // Los identificadores no se reutilizan mientras la ventana viva, y 0 es "ninguno". Las acciones devuelven falso
    // si el elemento no las admite; con uno desactivado ni se llaman.
    class IElementTreeSource
    {
    public:
        virtual ~IElementTreeSource() = default;

        // Hijos de Parent en el orden de lectura; con 0, los que cuelgan de la ventana.
        [[nodiscard]] virtual TArray<uint64> GetElementChildren(uint64 Parent) = 0;
        [[nodiscard]] virtual uint64 GetElementParent(uint64 Id) = 0; // 0 = la ventana
        virtual bool GetElementInfo(uint64 Id, FElementInfo& OutInfo) = 0;
        [[nodiscard]] virtual uint64 GetFocusedElement() = 0;
        [[nodiscard]] virtual uint64 FindElementAt(double ScreenX, double ScreenY) = 0;

        virtual bool FocusElement(uint64 Id) = 0;
        virtual bool InvokeElement(uint64 Id) = 0; // pulsar el botón o cambiar la casilla
        virtual bool SetElementNumber(uint64 Id, double Value) = 0;
        virtual bool SetElementText(uint64 Id, const FString& Value) = 0;
        virtual bool SetElementExpanded(uint64 Id, bool bExpanded) = 0;
        virtual bool SelectElement(uint64 Id) = 0;
        virtual bool ScrollElementTo(uint64 Id, double Percent) = 0;
        virtual bool ScrollElementIntoView(uint64 Id) = 0;
    };

    // --- Qué ha cambiado (lógica pura, probada en Tests) ----------------------------------------
    struct FElementSnapshot
    {
        struct FItem
        {
            uint64 Id = 0;
            uint64 Parent = 0;
            FElementInfo Info;
        };
        TArray<FItem> Items; // en orden de lectura
        uint64 Focus = 0;
    };

    struct FElementChange
    {
        uint64 Id = 0;
        bool bName = false;
        bool bValue = false;
        bool bNumber = false;
        bool bChecked = false;
        bool bExpanded = false;
        bool bEnabled = false;
    };

    struct FElementChanges
    {
        bool bStructure = false; // hay elementos nuevos, de menos o en otro orden
        bool bFocus = false;
        TArray<FElementChange> Items;
    };

    [[nodiscard]] FElementSnapshot CaptureElements(IElementTreeSource& Source);
    [[nodiscard]] FElementChanges CompareElements(const FElementSnapshot& Old, const FElementSnapshot& New);

    class FElementRootProvider;

    // Sustituye a FAccessibleWindowRoot en una ventana con interfaz propia: mismo nombre, descripción y anuncios.
    class FAccessibleElements
    {
    public:
        FAccessibleElements(void* WindowHandle, IElementTreeSource& Source);
        ~FAccessibleElements();

        FAccessibleElements(const FAccessibleElements&) = delete;
        FAccessibleElements& operator=(const FAccessibleElements&) = delete;

        void SetName(const FString& Name);
        void SetDescription(const FString& Description);
        void Announce(const FString& Text, EAnnouncePriority Priority = EAnnouncePriority::Polite,
                      const char* ActivityId = "Faro.Estado");

        // Ventana hija donde se dibuja la interfaz, si no es la propia ventana. Los lectores buscan lo que hay bajo el
        // ratón o el dedo por ventanas, y se quedarían en ella: con esto encuentra los elementos. Le pone también nombre.
        void AttachCanvas(void* ChildWindow, const FString& Name);

        // Una vez por fotograma, con la interfaz ya colocada: compara con la vez anterior y avisa a los lectores de
        // lo que ha cambiado. Así ningún widget tiene que acordarse de avisar. Sin lectores no hace nada.
        void Sync();

        // Hay algún programa atendiendo a los avisos UIA. No asegura que hable.
        [[nodiscard]] static bool IsReaderListening();

        // WM_GETOBJECT, WM_SETFOCUS (no lo consume) y WM_DESTROY. true si consumió el mensaje.
        bool HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam, intptr_t& OutResult);

    private:
        void Disconnect();
        void DetachCanvas();

        void* Hwnd = nullptr;
        FElementRootProvider* Provider = nullptr; // objeto COM con recuento propio
        void* CanvasHwnd = nullptr;
        FElementRootProvider* Canvas = nullptr;
        FElementSnapshot Last;
        bool bRepeatFocus = false; // la ventana acaba de recibir el foco: el lector tiene que saber dónde está
    };
}
