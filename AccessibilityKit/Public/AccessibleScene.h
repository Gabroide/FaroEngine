// AccessibleScene.h — proveedor UI Automation para una ventana que dibuja una escena con objetos
// (el viewport del editor, etapa 06C).
//
// Problema: FAccessibleWindowRoot hace que la ventana tenga nombre y descripción, pero para un
// lector de pantalla sigue siendo una caja vacía: los actores dibujados con Direct3D no existen.
// Esta clase convierte la ventana en un "fragmento raíz" UIA con un hijo por objeto de la escena:
//  - Cada hijo tiene nombre, tipo, ayuda (posición, dirección) y rectángulo en pantalla, así que
//    el navegador de objetos de NVDA, la vista de objetos de JAWS y el modo escaneo de Narrador
//    los listan, y al tocar la pantalla o mover el ratón se puede saber qué hay debajo.
//  - El contenedor tiene el patrón Selection (qué está seleccionado) y cada hijo el patrón
//    SelectionItem: el lector puede seleccionar un actor con sus propias órdenes (en NVDA,
//    "activar" sobre el objeto), igual que haría el ratón.
//
// La escena no vive aquí: la ventana dueña implementa ISceneItemSource y esta clase solo
// traduce entre UIA y esa interfaz. Así AccessibilityKit no conoce actores ni mundos.
//
// Hilos: los proveedores declaran ProviderOptions_UseComThreading, así que UIA respeta el
// apartamento COM en que se crearon: el hilo de la UI (STA, inicializado en EditorMain). Sin esa
// opción UIA puede llamar desde sus propios hilos RPC, a la vez que la UI modifica la escena.
// Con ella la fuente se consulta siempre en el hilo que la modifica y no hacen falta cerrojos.
// El hilo de la ventana debe tener COM inicializado como STA y atender mensajes.
#pragma once

#include "AccessibleWindowRoot.h"
#include "CoreTypes.h"
#include "String/FaroString.h"

namespace Faro::AccessibilityKit
{
    // Datos de un objeto, tal y como los lee el lector.
    struct FSceneItemInfo
    {
        FString Name;     // "Faro_2" (nombre UIA)
        FString TypeName; // "actor con malla estática" (tipo de control localizado)
        FString HelpText; // "3 metros delante y 1 a la izquierda. En X 150, Y 0, Z 0 centímetros."
        bool bSelected = false;
        // Sitio entre los suyos ("clave 2 de 4") y nivel, si la escena tiene grupos. 0 = el orden general, sin niveles.
        int32 Position = 0;
        int32 SetSize = 0;
        int32 Level = 0;
        bool bCanInvoke = false; // se puede abrir o editar (InvokeSceneItem)
        bool bCanToggle = false; // se activa y desactiva (ToggleSceneItem)
        bool bToggled = false;
        // Rectángulo en coordenadas de PANTALLA (píxeles físicos). Sin rectángulo (detrás de la
        // cámara o fuera de la vista) el objeto se marca como fuera de pantalla.
        bool bOnScreen = false;
        int32 Left = 0;
        int32 Top = 0;
        int32 Width = 0;
        int32 Height = 0;
    };

    enum class ESceneSelectOp : uint8
    {
        Replace, // solo este (SelectionItem.Select)
        Add,     // añadirlo (AddToSelection)
        Remove,  // quitarlo (RemoveFromSelection)
    };

    class ISceneItemSource
    {
    public:
        virtual ~ISceneItemSource() = default;

        // Objetos en el orden en que se recorren con el navegador (el orden de Tab de la vista).
        [[nodiscard]] virtual int32 GetSceneItemCount() = 0;
        // Identificador ESTABLE de un objeto (no reutilizado mientras la ventana viva; nunca 0):
        // UIA lo usa como RuntimeId, y un lector que guarda un elemento debe seguir encontrándolo
        // aunque cambie el orden.
        [[nodiscard]] virtual uint64 GetSceneItemId(int32 Index) = 0;
        // false si el objeto ya no existe (se borró): UIA recibe "elemento no disponible".
        virtual bool GetSceneItemInfo(uint64 Id, FSceneItemInfo& OutInfo) = 0;
        // Posición de Id en el orden, o -1. La versión de serie recorre los identificadores;
        // una fuente grande la sustituye por una búsqueda en un mapa (UIA la pide a menudo).
        [[nodiscard]] virtual int32 FindSceneItemIndex(uint64 Id)
        {
            const int32 Count = GetSceneItemCount();
            for (int32 Index = 0; Index < Count; ++Index)
            {
                if (GetSceneItemId(Index) == Id)
                {
                    return Index;
                }
            }
            return -1;
        }
        virtual void SelectSceneItem(uint64 Id, ESceneSelectOp Op) = 0;
        // Las pide un lector, que espera la respuesta: si van a abrir un diálogo, hay que dejarlo para después.
        virtual void InvokeSceneItem(uint64 /*Id*/) {}
        virtual void ToggleSceneItem(uint64 /*Id*/) {}
        // Si las teclas recorren los objetos, el lector (y su línea braille) debe seguir al actual y no
        // quedarse en la ventana. Verdadero: los objetos pueden tener el foco UIA.
        [[nodiscard]] virtual bool CanSceneItemsHaveFocus() { return false; }
        // ¿Se pueden elegir varios a la vez?
        [[nodiscard]] virtual bool CanSelectManySceneItems() { return true; }
        // El objeto actual, o 0. Solo cuenta mientras la ventana tiene el foco del teclado.
        [[nodiscard]] virtual uint64 GetFocusedSceneItem() { return 0; }
    };

    class FSceneProvider;

    class FAccessibleScene
    {
    public:
        FAccessibleScene(void* WindowHandle, ISceneItemSource& Source);
        ~FAccessibleScene();

        FAccessibleScene(const FAccessibleScene&) = delete;
        FAccessibleScene& operator=(const FAccessibleScene&) = delete;

        void SetName(const FString& Name);
        void SetDescription(const FString& Description);
        // Tipo de control que dice el lector en vez de "lista" (p. ej. "escena 3D"). Vacío: "lista".
        void SetLocalizedType(const FString& TypeName);
        void Announce(const FString& Text, EAnnouncePriority Priority = EAnnouncePriority::Polite,
                      const char* ActivityId = "Faro.Estado");

        // Se añadieron o quitaron objetos (o cambió su orden): los clientes vuelven a leer los hijos.
        void NotifyStructureChanged();
        // Cambió la selección: los clientes vuelven a leer el patrón Selection.
        void NotifySelectionChanged();
        // Un objeto cambió: su estado de selección (bSelectionChanged) o su posición, dirección o
        // rectángulo (bMoved). Avisa a los clientes que guardan el elemento en caché.
        void NotifyItemChanged(uint64 Id, bool bSelectionChanged, bool bMoved, bool bNameChanged = false);

        // Ha cambiado el objeto actual, o la ventana acaba de recibir el foco. Falso si no se avisa a nadie:
        // la ventana no tiene el foco, no hay objeto actual o no escucha ningún lector.
        bool NotifyFocusChanged();

        // WM_GETOBJECT y WM_DESTROY. true si consumió el mensaje.
        bool HandleMessage(uint32 Message, uintptr_t WParam, intptr_t LParam, intptr_t& OutResult);

    private:
        void Disconnect();

        void* Hwnd = nullptr;
        FSceneProvider* Provider = nullptr; // objeto COM con recuento propio
    };
}
