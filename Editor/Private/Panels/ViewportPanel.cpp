// ViewportPanel.cpp — panel Viewport: superficie donde el Renderer pintará la escena.
//
// Hasta la etapa del Renderer está vacía, pero ya es un elemento enfocable con nombre y
// descripción UIA, con foco visible, para que el recorrido con teclado sea el definitivo.
#include <string>

#include "Panels/EditorPanel.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t SurfaceClassName[] = L"FaroViewportSurface";

        // Superficie enfocable. Guarda su FAccessibleWindowRoot en GWLP_USERDATA.
        LRESULT CALLBACK SurfaceWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            auto* Root = reinterpret_cast<AccessibilityKit::FAccessibleWindowRoot*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            intptr_t UiaResult = 0;
            if (Root != nullptr && Root->HandleMessage(Message, WParam, LParam, UiaResult))
            {
                return UiaResult;
            }
            switch (Message)
            {
            case WM_GETDLGCODE:
                // Las flechas serán de la cámara; Tab sigue saliendo (sin trampa de foco).
                return DLGC_WANTARROWS | DLGC_WANTCHARS;
            case WM_SETFOCUS:
            case WM_KILLFOCUS:
                InvalidateRect(Window, nullptr, TRUE);
                break;
            case WM_LBUTTONDOWN:
                SetFocus(Window);
                return 0;
            case WM_PAINT:
            {
                PAINTSTRUCT Paint;
                HDC Dc = BeginPaint(Window, &Paint);
                RECT Client;
                GetClientRect(Window, &Client);
                FillRect(Dc, &Client, GetSysColorBrush(COLOR_WINDOW));

                const UINT Dpi = GetDpiForWindow(Window);
                const int Focus = MulDiv(3, static_cast<int>(Dpi), 96);
                if (GetFocus() == Window)
                {
                    // Foco visible de 3 px (a 100 %) con el color de resaltado del sistema.
                    HBRUSH Brush = GetSysColorBrush(COLOR_HIGHLIGHT);
                    const RECT Edges[4] = {
                        {Client.left, Client.top, Client.right, Client.top + Focus},
                        {Client.left, Client.bottom - Focus, Client.right, Client.bottom},
                        {Client.left, Client.top, Client.left + Focus, Client.bottom},
                        {Client.right - Focus, Client.top, Client.right, Client.bottom},
                    };
                    for (const RECT& Edge : Edges)
                    {
                        FillRect(Dc, &Edge, Brush);
                    }
                }

                // El texto pintado es la descripción; el texto de la ventana es el nombre corto
                // (así MSAA y UIA dicen lo mismo).
                const auto* Text = static_cast<const wchar_t*>(GetPropW(Window, L"FaroMessage"));
                Text = Text != nullptr ? Text : L"";
                SetBkMode(Dc, TRANSPARENT);
                SetTextColor(Dc, GetSysColor(COLOR_WINDOWTEXT));
                HGDIOBJ OldFont = SelectObject(Dc, reinterpret_cast<HFONT>(GetPropW(Window, L"FaroFont")));
                DrawTextW(Dc, Text, -1, &Client, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(Dc, OldFont);
                EndPaint(Window, &Paint);
                return 0;
            }
            case WM_SETFONT:
                SetPropW(Window, L"FaroFont", reinterpret_cast<HANDLE>(WParam));
                if (LOWORD(LParam) != 0)
                {
                    InvalidateRect(Window, nullptr, TRUE);
                }
                return 0;
            case WM_NCDESTROY:
                RemovePropW(Window, L"FaroFont");
                RemovePropW(Window, L"FaroMessage");
                break;
            default:
                break;
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }

        bool RegisterSurfaceClass()
        {
            static const bool bRegistered = []
            {
                WNDCLASSEXW Class = {};
                Class.cbSize = sizeof(Class);
                Class.style = CS_HREDRAW | CS_VREDRAW;
                Class.lpfnWndProc = SurfaceWindowProc;
                Class.hInstance = GetModuleHandleW(nullptr);
                Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
                Class.lpszClassName = SurfaceClassName;
                return RegisterClassExW(&Class) != 0;
            }();
            return bRegistered;
        }

        class FViewportPanel final : public FEditorPanel
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FViewportPanel() override
            {
                if (Surface != nullptr && IsWindow(Surface))
                {
                    SetWindowLongPtrW(Surface, GWLP_USERDATA, 0);
                    RemovePropW(Surface, L"FaroMessage");
                }
            }

        protected:
            void OnCreate() override
            {
                RegisterSurfaceClass();
                const FString Message =
                    FARO_TEXT("Editor", "ViewportVacio", "Viewport vacío: la escena se verá aquí cuando exista el renderizador.")
                        .ToString();
                const FString Name = FARO_TEXT("Editor", "ViewportNombre", "Vista de la escena").ToString();
                Surface = CreateChild(SurfaceClassName, WS_TABSTOP, 0, 100, FString(), Name);
                MessageText = Message.ToWide();
                SetPropW(Surface, L"FaroMessage", const_cast<wchar_t*>(MessageText.c_str()));
                SurfaceRoot = std::make_unique<AccessibilityKit::FAccessibleWindowRoot>(Surface);
                SurfaceRoot->SetName(Name);
                SurfaceRoot->SetDescription(Message);
                SetWindowLongPtrW(Surface, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(SurfaceRoot.get()));
            }

            void OnLayout(const RECT& Inner) override
            {
                MoveWindow(Surface, Inner.left, Inner.top, Inner.right - Inner.left, Inner.bottom - Inner.top, TRUE);
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "ViewportDescripcion", "Vista 3D del nivel.");
            }

        private:
            HWND Surface = nullptr;
            std::wstring MessageText; // vive mientras la superficie (la usa WM_PAINT)
            std::unique_ptr<AccessibilityKit::FAccessibleWindowRoot> SurfaceRoot;
        };
    }

    std::unique_ptr<FEditorPanel> CreateViewportPanel(FEditorContext& Context)
    {
        return std::make_unique<FViewportPanel>(EEditorPanelId::Viewport, Context);
    }
}
