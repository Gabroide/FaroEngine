// EditorTheme.cpp — ver EditorTheme.h.
#include "Preferences/EditorTheme.h"

#include <commctrl.h>
#include <richedit.h>
#include <dwmapi.h>
#include <uxtheme.h>

#include <algorithm>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")

namespace Faro::Editor::Theme
{
    namespace
    {
        struct FThemeState
        {
            EEditorColorScheme Scheme = EEditorColorScheme::System;
            int FocusThicknessDip = MinFocusThicknessDip;
            bool bReduceMotion = false;
            HBRUSH Brushes[ThemeColorCount] = {};
        };

        FThemeState& GetState()
        {
            static FThemeState State;
            return State;
        }

        // Equivalente de cada color en el esquema de Windows (y en alto contraste).
        constexpr int SystemColorIndex[ThemeColorCount] = {
            COLOR_WINDOW, COLOR_WINDOWTEXT, COLOR_BTNFACE, COLOR_BTNTEXT, COLOR_HIGHLIGHT, COLOR_HIGHLIGHTTEXT, COLOR_BTNSHADOW,
        };

        void ReleaseBrushes(FThemeState& State)
        {
            for (HBRUSH& Brush : State.Brushes)
            {
                if (Brush != nullptr)
                {
                    DeleteObject(Brush);
                    Brush = nullptr;
                }
            }
        }

        bool HasClass(HWND Window, const wchar_t* ClassName)
        {
            wchar_t Name[64] = {};
            return GetClassNameW(Window, Name, 64) > 0 && lstrcmpiW(Name, ClassName) == 0;
        }

        void ApplyToControl(HWND Control)
        {
            const bool bSystem = GetActiveScheme() == EEditorColorScheme::System;
            const bool bDark = GetActiveScheme() == EEditorColorScheme::Dark;
            if (HasClass(Control, WC_LISTVIEWW))
            {
                // Con CLR_DEFAULT la lista pinta de negro lo que no ocupan los elementos: el color, siempre explícito.
                const COLORREF Back = GetColor(EThemeColor::Window);
                const COLORREF Text = GetColor(EThemeColor::WindowText);
                SendMessageW(Control, LVM_SETBKCOLOR, 0, static_cast<LPARAM>(Back));
                SendMessageW(Control, LVM_SETTEXTBKCOLOR, 0, static_cast<LPARAM>(Back));
                SendMessageW(Control, LVM_SETTEXTCOLOR, 0, static_cast<LPARAM>(Text));
            }
            else if (HasClass(Control, WC_TREEVIEWW))
            {
                // -1 = color predeterminado del sistema.
                const LPARAM Back = bSystem ? static_cast<LPARAM>(-1) : static_cast<LPARAM>(GetColor(EThemeColor::Window));
                const LPARAM Text = bSystem ? static_cast<LPARAM>(-1) : static_cast<LPARAM>(GetColor(EThemeColor::WindowText));
                SendMessageW(Control, TVM_SETBKCOLOR, 0, Back);
                SendMessageW(Control, TVM_SETTEXTCOLOR, 0, Text);
            }
            else if (HasClass(Control, MSFTEDIT_CLASS))
            {
                // No pregunta con WM_CTLCOLOREDIT: hay que decírselos.
                SendMessageW(Control, EM_SETBKGNDCOLOR, 0, static_cast<LPARAM>(GetColor(EThemeColor::Window)));
                CHARFORMATW Format = {};
                Format.cbSize = sizeof(Format);
                Format.dwMask = CFM_COLOR;
                Format.crTextColor = GetColor(EThemeColor::WindowText);
                SendMessageW(Control, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&Format));
            }
            else if (HasClass(Control, L"Button"))
            {
                // Casillas y botones de opción con tema visual v6 ignoran SetTextColor: en el
                // esquema oscuro su texto saldría negro sobre gris oscuro. Sin tema sí respetan
                // WM_CTLCOLORBTN/STATIC. En los demás esquemas se les devuelve el tema.
                const LONG_PTR Type = GetWindowLongPtrW(Control, GWL_STYLE) & BS_TYPEMASK;
                const bool bCheckLike = Type == BS_CHECKBOX || Type == BS_AUTOCHECKBOX || Type == BS_3STATE ||
                                        Type == BS_AUTO3STATE || Type == BS_RADIOBUTTON || Type == BS_AUTORADIOBUTTON;
                if (bCheckLike)
                {
                    if (bDark)
                    {
                        SetWindowTheme(Control, L"", L"");
                    }
                    else
                    {
                        SetWindowTheme(Control, nullptr, nullptr);
                    }
                    InvalidateRect(Control, nullptr, TRUE);
                }
                return;
            }
            else
            {
                return;
            }
            // Barras de desplazamiento oscuras en listas y árboles (tema de Explorador oscuro).
            // Con nullptr se quitan las asociaciones y vuelve el aspecto de siempre.
            SetWindowTheme(Control, bDark ? L"DarkMode_Explorer" : nullptr, nullptr);
            InvalidateRect(Control, nullptr, TRUE);
        }
    }

    void Apply(const FEditorPreferences& Preferences, bool bSystemHighContrast, bool bSystemReduceMotion)
    {
        FThemeState& State = GetState();
        ReleaseBrushes(State);
        State.Scheme = ResolveColorScheme(Preferences.ColorScheme, bSystemHighContrast);
        State.FocusThicknessDip = std::max(Preferences.FocusThickness, MinFocusThicknessDip);
        State.bReduceMotion = Preferences.ShouldReduceMotion(bSystemReduceMotion);
    }

    EEditorColorScheme GetActiveScheme()
    {
        return GetState().Scheme;
    }

    COLORREF GetColor(EThemeColor Color)
    {
        const FThemePalette* Palette = GetSchemePalette(GetState().Scheme);
        if (Palette == nullptr)
        {
            return GetSysColor(SystemColorIndex[static_cast<int>(Color)]);
        }
        const FColor& Value = Palette->Get(Color);
        return RGB(Value.R, Value.G, Value.B);
    }

    HBRUSH GetBrush(EThemeColor Color)
    {
        if (GetState().Scheme == EEditorColorScheme::System)
        {
            // Pinceles del sistema: siguen al alto contraste sin recrearlos.
            return GetSysColorBrush(SystemColorIndex[static_cast<int>(Color)]);
        }
        HBRUSH& Brush = GetState().Brushes[static_cast<int>(Color)];
        if (Brush == nullptr)
        {
            Brush = CreateSolidBrush(GetColor(Color));
        }
        return Brush;
    }

    int GetFocusThickness(HWND Window)
    {
        const UINT Dpi = Window != nullptr ? GetDpiForWindow(Window) : 96;
        return MulDiv(GetState().FocusThicknessDip, static_cast<int>(Dpi == 0 ? 96 : Dpi), 96);
    }

    bool ShouldReduceMotion()
    {
        return GetState().bReduceMotion;
    }

    void ApplyToWindowTree(HWND Root)
    {
        if (Root == nullptr)
        {
            return;
        }
        // Barra de título oscura (Windows 10 2004+ y 11). En otros esquemas, la normal.
        const BOOL bDarkFrame = GetActiveScheme() == EEditorColorScheme::Dark ? TRUE : FALSE;
        DwmSetWindowAttribute(Root, DWMWA_USE_IMMERSIVE_DARK_MODE, &bDarkFrame, sizeof(bDarkFrame));
        EnumChildWindows(
            Root,
            [](HWND Child, LPARAM) -> BOOL
            {
                ApplyToControl(Child);
                return TRUE;
            },
            0);
        RedrawWindow(Root, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
    }

    LRESULT HandleCtlColor(UINT Message, HDC Dc, HWND Control)
    {
        // Cuadros de texto (también los de solo lectura, que piden CTLCOLORSTATIC) y listas: los
        // colores de "ventana". Etiquetas, casillas y botones: los de "cara".
        const bool bWindowLike = Message == WM_CTLCOLOREDIT || Message == WM_CTLCOLORLISTBOX ||
                                 (Message == WM_CTLCOLORSTATIC && HasClass(Control, L"Edit"));
        const EThemeColor Back = bWindowLike ? EThemeColor::Window : EThemeColor::Face;
        const EThemeColor Text = bWindowLike ? EThemeColor::WindowText : EThemeColor::FaceText;
        SetTextColor(Dc, GetColor(Text));
        SetBkColor(Dc, GetColor(Back));
        return reinterpret_cast<LRESULT>(GetBrush(Back));
    }

    void DrawFocusFrame(HDC Dc, const RECT& Rect, int Thickness, EThemeColor Color)
    {
        DrawFocusFrame(Dc, Rect, Thickness, GetBrush(Color));
    }

    void DrawFocusFrame(HDC Dc, const RECT& Rect, int Thickness, HBRUSH Brush)
    {
        const RECT Edges[4] = {
            {Rect.left, Rect.top, Rect.right, Rect.top + Thickness},
            {Rect.left, Rect.bottom - Thickness, Rect.right, Rect.bottom},
            {Rect.left, Rect.top, Rect.left + Thickness, Rect.bottom},
            {Rect.right - Thickness, Rect.top, Rect.right, Rect.bottom},
        };
        for (const RECT& Edge : Edges)
        {
            FillRect(Dc, &Edge, Brush);
        }
    }

    namespace
    {
        constexpr int DialogFocusGap = 1;

        // El control que se enmarca: con el foco en el cuadro interior de un combo, el combo entero.
        bool GetDialogFocusRect(HWND Dialog, HWND Focus, RECT& OutRect)
        {
            while (Focus != nullptr && IsChild(Dialog, Focus) && GetParent(Focus) != Dialog)
            {
                Focus = GetParent(Focus);
            }
            if (Focus == nullptr || !IsWindow(Focus) || GetParent(Focus) != Dialog)
            {
                return false;
            }
            GetWindowRect(Focus, &OutRect);
            MapWindowPoints(nullptr, Dialog, reinterpret_cast<POINT*>(&OutRect), 2);
            const int Margin = GetDialogFocusMargin(Dialog);
            InflateRect(&OutRect, Margin, Margin);
            return true;
        }
    }

    int GetDialogFocusMargin(HWND Dialog)
    {
        return GetFocusThickness(Dialog) + DialogFocusGap;
    }

    void PaintDialogFocus(HWND Dialog)
    {
        PAINTSTRUCT Paint = {};
        HDC Dc = BeginPaint(Dialog, &Paint);
        RECT Rect = {};
        if (GetDialogFocusRect(Dialog, GetFocus(), Rect))
        {
            DrawFocusFrame(Dc, Rect, GetFocusThickness(Dialog));
        }
        EndPaint(Dialog, &Paint);
    }

    void UpdateDialogFocus(HWND Dialog, HWND& InOutLastFocus)
    {
        const HWND Focus = GetFocus();
        if (Focus == InOutLastFocus)
        {
            return;
        }
        for (const HWND Control : {InOutLastFocus, Focus})
        {
            RECT Rect = {};
            if (GetDialogFocusRect(Dialog, Control, Rect))
            {
                InvalidateRect(Dialog, &Rect, TRUE);
            }
        }
        InOutLastFocus = Focus;
    }
}
