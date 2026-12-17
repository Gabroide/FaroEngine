// HistoryPanel.cpp — panel Historial: los cambios del nivel, del más antiguo al más reciente (07B).
//
// La primera línea es el nivel antes de cualquier cambio; cada una de las demás, el nivel justo
// DESPUÉS de ese cambio. Una está marcada "actual"; las de debajo son cambios deshechos que aún se
// pueden rehacer. Elegir una e ir a ella deshace o rehace todo lo que haya en medio.
//
// Recorrer la lista con las flechas no cambia nada: hace falta Intro, doble clic o el botón. Si
// bastara con moverse, explorar el historial con un lector de pantalla modificaría el nivel.
//
// Lista nativa (LISTBOX): dice su posición ("3 de 12") y el estado va escrito en cada línea, no
// solo en un color o en letra gris.
#include <windows.h>

#include <windowsx.h>

#include <commctrl.h>

#include <algorithm>
#include <string>
#include <vector>

#include "AccessibleControls.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorTheme.h"
#include "Transactions/TransactionHistory.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int IdHistoryList = 500;
        constexpr int IdGoButton = 501;
        constexpr int IdUndoButton = 502;
        constexpr int IdRedoButton = 503;

        class FHistoryPanel final : public FEditorPanel
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FHistoryPanel() override
            {
                Context.GoToSelectedHistory = nullptr;
                Context.CanGoToSelectedHistory = nullptr;
                // La ventana sobrevive a esta parte del objeto (la destruye la clase base).
                if (List != nullptr && IsWindow(List))
                {
                    RemoveWindowSubclass(List, ListProc, 1);
                }
            }

            DWORD Tick(double) override
            {
                const uint64 Revision = Context.History != nullptr ? Context.History->GetRevision() : 0;
                if (Revision != ShownRevision || Context.History != ShownHistory)
                {
                    ShownRevision = Revision;
                    ShownHistory = Context.History;
                    Refresh();
                }
                // El foco ya está en otro control del editor: ahora sí se desactiva el botón que lo tenía.
                // Si la ventana solo ha perdido la activación se espera, porque al volver lo recupera.
                if (bDisablePending)
                {
                    HWND Focus = GetFocus();
                    if (Focus != nullptr && IsChild(GetAncestor(Hwnd, GA_ROOT), Focus))
                    {
                        UpdateButtons();
                    }
                }
                return INFINITE;
            }

            void ApplyFont() override
            {
                FEditorPanel::ApplyFont();
                // El alto de línea de una LISTBOX no sigue solo a la fuente nueva.
                SendMessageW(List, LB_SETITEMHEIGHT, 0, GetLineHeight());
                UpdateExtent();
            }

        protected:
            void OnCreate() override
            {
                const FString ListName = FARO_TEXT("Editor", "HistLista", "Cambios del nivel").ToString();
                Label = CreateLabel(ListName);
                List = CreateChild(L"LISTBOX", WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0,
                                   IdHistoryList, ListName);
                SetWindowSubclass(List, ListProc, 1, reinterpret_cast<DWORD_PTR>(this));
                AccessibilityKit::SetContextHelp(List, FARO_TEXT("Editor", "HistListaAyuda",
                                                                 "Cambios del nivel, del más antiguo al más reciente. Flechas para recorrerlos sin "
                                                                 "cambiar nada; Intro o doble clic deja el nivel como estaba justo después del cambio "
                                                                 "elegido. Los deshechos se pierden al hacer un cambio nuevo.")
                                                           .ToString());
                GoButton = MakeButton(IdGoButton, FARO_TEXT("Editor", "HistIr", "Ir a este punto"),
                                      FARO_TEXT("Editor", "HistIrAyuda", "Deshace o rehace de una vez hasta el cambio elegido en la lista."));
                UndoButton = MakeButton(IdUndoButton, FARO_TEXT("Editor", "TbDeshacer", "Deshacer"),
                                        FARO_TEXT("Editor", "TbDeshacerAyuda", "Deshace el último cambio."));
                RedoButton = MakeButton(IdRedoButton, FARO_TEXT("Editor", "TbRehacer", "Rehacer"),
                                        FARO_TEXT("Editor", "TbRehacerAyuda", "Rehace el último cambio deshecho."));
                Context.GoToSelectedHistory = [this] { GoToSelected(); };
                Context.CanGoToSelectedHistory = [this] { return CanGoToSelected(); };
                Refresh();
            }

            void OnLayout(const RECT& Inner) override
            {
                const int Line = GetLineHeight();
                const int Frame = Theme::GetFocusThickness(Hwnd);
                const int Gap = 2 * Frame + Px(2.0f); // cabe el marco de foco de dos botones vecinos
                const int Left = static_cast<int>(Inner.left) + Frame;
                const int Width = std::max(0, static_cast<int>(Inner.right - Inner.left) - 2 * Frame);
                // Los botones, en una o más filas según quepan: con letra grande o panel estrecho no
                // se corta ninguno.
                struct FPlace
                {
                    HWND Button;
                    int X;
                    int Row;
                    int Width;
                };
                std::vector<FPlace> Places;
                int X = 0;
                int Row = 0;
                for (HWND Button : {GoButton, UndoButton, RedoButton})
                {
                    const int ButtonWidth = std::min(TextWidth(GetText(Button)) + Px(24.0f), Width);
                    if (X > 0 && X + ButtonWidth > Width)
                    {
                        X = 0;
                        ++Row;
                    }
                    Places.push_back({Button, X, Row, ButtonWidth});
                    X += ButtonWidth + Gap;
                }
                const int ButtonHeight = Line + Px(4.0f);
                const int ListTop = static_cast<int>(Inner.top) + Line + Frame;
                const int ButtonsTop = std::max(ListTop, static_cast<int>(Inner.bottom) - (Row + 1) * (ButtonHeight + Gap) + Gap - Frame);
                MoveWindow(Label, Inner.left, Inner.top, Inner.right - Inner.left, Line, TRUE);
                MoveWindow(List, Left, ListTop, Width, std::max(0, ButtonsTop - Gap - ListTop), TRUE);
                for (const FPlace& Place : Places)
                {
                    MoveWindow(Place.Button, Left + Place.X, ButtonsTop + Place.Row * (ButtonHeight + Gap), Place.Width, ButtonHeight, TRUE);
                }
                InvalidateRect(Hwnd, nullptr, TRUE);
            }

            // El marco de foco de las preferencias, alrededor del control que lo tiene.
            void OnPaint(HDC Dc) override
            {
                HWND Focus = GetFocus();
                if (Focus == nullptr || GetParent(Focus) != Hwnd)
                {
                    return;
                }
                RECT Rect = {};
                GetWindowRect(Focus, &Rect);
                MapWindowPoints(nullptr, Hwnd, reinterpret_cast<POINT*>(&Rect), 2);
                const int Thickness = Theme::GetFocusThickness(Hwnd);
                InflateRect(&Rect, Thickness, Thickness);
                Theme::DrawFocusFrame(Dc, Rect, Thickness);
            }

            LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM, bool& bHandled) override
            {
                bHandled = false;
                if (Message != WM_COMMAND)
                {
                    return 0;
                }
                const int Control = LOWORD(WParam);
                const int Code = HIWORD(WParam);
                if (Control == IdHistoryList)
                {
                    bHandled = true;
                    if (Code == LBN_DBLCLK)
                    {
                        GoToSelected();
                    }
                    else if (Code == LBN_SELCHANGE)
                    {
                        UpdateButtons();
                    }
                    else if (Code == LBN_SETFOCUS || Code == LBN_KILLFOCUS)
                    {
                        InvalidateRect(Hwnd, nullptr, TRUE);
                    }
                }
                else if (Control == IdGoButton || Control == IdUndoButton || Control == IdRedoButton)
                {
                    bHandled = true;
                    if (Code == BN_SETFOCUS || Code == BN_KILLFOCUS)
                    {
                        InvalidateRect(Hwnd, nullptr, TRUE);
                    }
                    else if (Code == BN_CLICKED && Control == IdGoButton)
                    {
                        GoToSelected();
                    }
                    else if (Code == BN_CLICKED)
                    {
                        Step(Control == IdUndoButton);
                    }
                }
                return 0;
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "HistDescripcion",
                                 "Lista de los cambios hechos en el nivel, para deshacerlos o rehacerlos de uno en uno o varios a la vez.");
            }

        private:
            static LRESULT CALLBACK ListProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
            {
                auto* Panel = reinterpret_cast<FHistoryPanel*>(Data);
                switch (Message)
                {
                case WM_GETDLGCODE:
                {
                    // Sin esto, IsDialogMessage se quedaría el Intro para el botón predeterminado.
                    const MSG* Pending = reinterpret_cast<const MSG*>(LParam);
                    const bool bEnter = Pending != nullptr && Pending->message == WM_KEYDOWN && Pending->wParam == VK_RETURN;
                    return DefSubclassProc(Window, Message, WParam, LParam) | (bEnter ? DLGC_WANTMESSAGE : 0);
                }
                case WM_KEYDOWN:
                    if (WParam == VK_RETURN)
                    {
                        if ((LParam & (1 << 30)) == 0)
                        {
                            Panel->GoToSelected();
                        }
                        return 0;
                    }
                    break;
                case WM_RBUTTONDOWN:
                {
                    // El menú contextual actúa sobre la línea pulsada, no sobre la que estuviera elegida.
                    SetFocus(Window);
                    const LRESULT Hit = SendMessageW(Window, LB_ITEMFROMPOINT, 0, LParam);
                    if (HIWORD(Hit) == 0)
                    {
                        SendMessageW(Window, LB_SETCURSEL, LOWORD(Hit), 0);
                        Panel->UpdateButtons();
                    }
                    break;
                }
                case WM_NCDESTROY:
                    RemoveWindowSubclass(Window, ListProc, SubclassId);
                    break;
                default:
                    break;
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }

            HWND MakeButton(int ControlId, const FText& Text, const FText& Help)
            {
                // BS_NOTIFY: avisa al ganar y perder el foco, para repintar su marco.
                HWND Button = CreateChild(L"BUTTON", WS_TABSTOP | BS_PUSHBUTTON | BS_NOTIFY, 0, ControlId, FString(), Text.ToString());
                AccessibilityKit::SetContextHelp(Button, Help.ToString());
                return Button;
            }

            [[nodiscard]] static std::wstring GetText(HWND Window)
            {
                std::wstring Text(static_cast<size_t>(GetWindowTextLengthW(Window)) + 1, L'\0');
                Text.resize(static_cast<size_t>(GetWindowTextW(Window, Text.data(), static_cast<int>(Text.size()))));
                return Text;
            }

            [[nodiscard]] int TextWidth(const std::wstring& Text) const
            {
                HDC Dc = GetDC(Hwnd);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                SIZE Size = {};
                GetTextExtentPoint32W(Dc, Text.c_str(), static_cast<int>(Text.size()), &Size);
                SelectObject(Dc, Old);
                ReleaseDC(Hwnd, Dc);
                return static_cast<int>(Size.cx);
            }

            [[nodiscard]] std::vector<std::wstring> MakeLines() const
            {
                const FTransactionHistory* History = Context.History;
                if (History == nullptr)
                {
                    return {FARO_TEXT("Editor", "HistSinNivel", "Sin nivel abierto: no hay cambios").ToString().ToWide()};
                }
                std::vector<std::wstring> Lines;
                for (int32 Position = 0; Position <= History->Num(); ++Position)
                {
                    FString Name;
                    if (Position > 0)
                    {
                        Name = History->GetLabel(Position - 1);
                    }
                    else
                    {
                        Name = (History->IsTruncated() ? FARO_TEXT("Editor", "HistMasAntiguo", "Punto más antiguo que se recuerda")
                                                       : FARO_TEXT("Editor", "HistInicial", "Estado inicial"))
                                   .ToString();
                    }
                    const FText Pattern = Position == History->GetPosition()  ? FARO_TEXT("Editor", "HistLineaActual", "{}, actual")
                                          : Position > History->GetPosition() ? FARO_TEXT("Editor", "HistLineaDeshecho", "{}, deshecho")
                                                                              : FARO_TEXT("Editor", "HistLineaAplicado", "{}, aplicado");
                    Lines.push_back(FormatText(Pattern, Name).ToWide());
                }
                return Lines;
            }

            // Solo se tocan las líneas que cambian: vaciar y rellenar la lista haría que el lector
            // perdiera el sitio (y hablara) con cada flecha pulsada en el viewport.
            void Refresh()
            {
                const std::vector<std::wstring> Lines = MakeLines();
                const LRESULT OldSelected = SendMessageW(List, LB_GETCURSEL, 0, 0);
                SendMessageW(List, WM_SETREDRAW, FALSE, 0);
                for (size_t Index = 0; Index < Lines.size(); ++Index)
                {
                    if (Index < Shown.size() && Shown[Index] == Lines[Index])
                    {
                        continue;
                    }
                    if (Index < Shown.size())
                    {
                        SendMessageW(List, LB_DELETESTRING, Index, 0);
                    }
                    SendMessageW(List, LB_INSERTSTRING, Index, reinterpret_cast<LPARAM>(Lines[Index].c_str()));
                }
                for (size_t Index = Shown.size(); Index > Lines.size(); --Index)
                {
                    SendMessageW(List, LB_DELETESTRING, Index - 1, 0);
                }
                Shown = Lines;
                // Lo elegido sigue al punto actual: al llegar al panel se está donde está el nivel. Salvo si
                // se está recorriendo la lista y se había ido a otra línea: entonces se respeta.
                const int Current = Context.History != nullptr ? Context.History->GetPosition() : 0;
                const bool bBrowsing = GetFocus() == List && OldSelected != LB_ERR && OldSelected != ShownPosition &&
                                       OldSelected < static_cast<LRESULT>(Lines.size());
                const LRESULT Wanted = bBrowsing ? OldSelected : Current;
                ShownPosition = Current;
                if (SendMessageW(List, LB_GETCURSEL, 0, 0) != Wanted)
                {
                    SendMessageW(List, LB_SETCURSEL, static_cast<WPARAM>(Wanted), 0);
                }
                SendMessageW(List, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(List, nullptr, TRUE);
                UpdateExtent();
                UpdateButtons();
            }

            void UpdateExtent()
            {
                int Widest = 0;
                for (const std::wstring& Line : Shown)
                {
                    Widest = std::max(Widest, TextWidth(Line));
                }
                SendMessageW(List, LB_SETHORIZONTALEXTENT, static_cast<WPARAM>(Widest + Px(8.0f)), 0);
            }

            void UpdateButtons()
            {
                const FTransactionHistory* History = Context.History;
                bDisablePending = false;
                SetEnabled(GoButton, CanGoToSelected());
                SetEnabled(UndoButton, History != nullptr && History->CanUndo());
                SetEnabled(RedoButton, History != nullptr && History->CanRedo());
            }

            void SetEnabled(HWND Button, bool bEnabled)
            {
                if ((IsWindowEnabled(Button) != FALSE) == bEnabled)
                {
                    return;
                }
                if (!bEnabled && GetFocus() == Button)
                {
                    // Desactivarlo dejaría el teclado sin respuesta, y mover el foco haría que el lector
                    // hablara encima de "Deshacer: ...". Sigue activo hasta que el foco salga (Tick); si se
                    // pulsa, dice por qué no hace nada.
                    bDisablePending = true;
                    return;
                }
                EnableWindow(Button, bEnabled ? TRUE : FALSE);
            }

            [[nodiscard]] bool CanGoToSelected() const
            {
                const LRESULT Selected = SendMessageW(List, LB_GETCURSEL, 0, 0);
                return Context.History != nullptr && !Context.History->IsOpen() && Selected != LB_ERR && Selected <= Context.History->Num() &&
                       Selected != Context.History->GetPosition();
            }

            void Step(bool bUndo)
            {
                const FTransactionHistory* History = Context.History;
                if (History != nullptr && Context.GoToHistory && (bUndo ? History->CanUndo() : History->CanRedo()))
                {
                    Context.GoToHistory(History->GetPosition() + (bUndo ? -1 : 1));
                    return;
                }
                Context.SetStatus((bUndo ? FARO_TEXT("Editor", "NadaQueDeshacer", "No hay nada que deshacer.")
                                         : FARO_TEXT("Editor", "NadaQueRehacer", "No hay nada que rehacer."))
                                      .ToString(),
                                  true);
            }

            void GoToSelected()
            {
                if (CanGoToSelected() && Context.GoToHistory)
                {
                    Context.GoToHistory(static_cast<int32>(SendMessageW(List, LB_GETCURSEL, 0, 0)));
                    return;
                }
                FText Reason = FARO_TEXT("Editor", "HistYaEsta", "El nivel ya está en este punto.");
                if (Context.History == nullptr)
                {
                    Reason = FARO_TEXT("Editor", "HistSinNivel", "Sin nivel abierto: no hay cambios");
                }
                else if (Context.History->IsOpen())
                {
                    Reason = FARO_TEXT("Editor", "HistCambioEnCurso", "Hay un cambio a medias: termínalo antes de deshacer o rehacer.");
                }
                Context.SetStatus(Reason.ToString(), true);
            }

            HWND Label = nullptr;
            HWND List = nullptr;
            HWND GoButton = nullptr;
            HWND UndoButton = nullptr;
            HWND RedoButton = nullptr;
            std::vector<std::wstring> Shown;
            const FTransactionHistory* ShownHistory = nullptr;
            uint64 ShownRevision = 0;
            int ShownPosition = 0;
            bool bDisablePending = false; // un botón con el foco espera a perderlo para desactivarse
        };
    }

    std::unique_ptr<FEditorPanel> CreateHistoryPanel(FEditorContext& Context)
    {
        return std::make_unique<FHistoryPanel>(EEditorPanelId::History, Context);
    }
}
