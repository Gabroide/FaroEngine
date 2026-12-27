// DetailsPanel.cpp — panel Detalles: propiedades del actor seleccionado, editables (etapa 07A).
//
// Qué filas hay, qué valor muestran y qué pasa al editarlas lo decide FDetailsModel por reflexión;
// aquí solo se crean y colocan los controles. Todos son controles nativos de Windows (cuadros de
// edición, casillas, cuadros combinados, botones), que ya traen proveedor UIA, menos la cabecera de
// cada categoría (FAccessibleExpander), porque ninguno nativo dice "expandido" o "contraído".
//
// Teclado dentro de un campo: Intro aplica, Esc descarta lo escrito, salir del campo también aplica.
// En los números, flechas arriba/abajo cambian un paso (Ctrl: décima parte) y Re Pág/Av Pág, diez;
// con el ratón hacen lo mismo los botones de subir y bajar. Un valor que no vale nunca atrapa el
// foco: se anuncia el error y, si se sale del campo, vuelve el valor anterior.
//
// Los controles viven en una ventana hija con barra de desplazamiento que sigue al foco. Si se elige
// otro actor con las mismas propiedades, los controles se reutilizan y solo cambian los valores.
#include <windows.h>

#include <windowsx.h>

#include <commctrl.h>

#include <algorithm>
#include <memory>
#include <string>
#include <unordered_set>

#include "AccessibleControls.h"
#include "AccessibleExpander.h"
#include "Details/ColorText.h"
#include "Details/DetailsModel.h"
#include "Content/ContentModel.h"
#include "Dialogs/AssetPickerDialog.h"
#include "Dialogs/ColorDialog.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorTheme.h"
#include "Transactions/TransactionHistory.h"
#include "UI/PanelWidgets.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr wchar_t ScrollClassName[] = L"FaroDetailsScroll";
        constexpr int IdSearch = 300;
        constexpr int IdOnlyModified = 301;
        constexpr int IdHint = 302;
        constexpr int IdHeaderBase = 400;
        constexpr int IdRowBase = 1000;
        constexpr int IdsPerRow = 4;
        constexpr UINT_PTR CountTimerId = 1;
        constexpr UINT CountDelayMs = 450;   // como en la paleta: no pisar el eco de escritura
        constexpr double RefreshSeconds = 0.05; // mientras se arrastra un actor, 20 veces por segundo
        constexpr int SpinRange = 1000000;

        // Control de una fila: su id es IdRowBase + fila * IdsPerRow + papel.
        enum EPart : int
        {
            PartEditor = 0,
            PartSpinner = 1,
            PartButton = 2,
            PartSecondButton = 3,
        };

        // El marco de foco lo dibuja la ventana que contiene el control: hay que repintarla tanto al
        // llegar el foco como al irse (también a otro panel o a un diálogo).
        LRESULT CALLBACK FocusFrameProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR)
        {
            if (Message == WM_SETFOCUS || Message == WM_KILLFOCUS)
            {
                InvalidateRect(GetParent(Window), nullptr, FALSE);
            }
            else if (Message == WM_NCDESTROY)
            {
                RemoveWindowSubclass(Window, FocusFrameProc, SubclassId);
            }
            return DefSubclassProc(Window, Message, WParam, LParam);
        }

        class FDetailsPanel final : public FEditorPanel
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FDetailsPanel() override
            {
                bIgnoreNotifications = true;
                Context.OnGameCodeUnloading.Remove(GameUnloadingHandle);
                Context.OnGameCodeReloaded.Remove(GameReloadedHandle);
                Context.DetailsAction = nullptr;
                Context.CanDetailsAction = nullptr;
                Context.IsDetailsOnlyModified = nullptr;
                Context.CommitPendingEdits = nullptr;
                if (Hwnd != nullptr)
                {
                    // La ventana sobrevive a esta parte del objeto (la destruye la clase base): que no
                    // quede nada que la llame.
                    KillTimer(Hwnd, CountTimerId);
                    DestroyRows();
                    SetWindowLongPtrW(Scroll, GWLP_USERDATA, 0);
                }
            }

            DWORD Tick(double DeltaSeconds) override
            {
                SinceRefresh += DeltaSeconds;
                const TArray<AActor*> Selected = Context.GetSelectedActors ? Context.GetSelectedActors() : TArray<AActor*>{};
                UWidget* const Widget = GetWidget(Selected);
                UObject* const Effect = GetEffect(); // después de GetWidget, que mira si se ha elegido otra cosa en el nivel
                const UPanelWidget* const Container = Widget != nullptr ? Widget->GetParent() : nullptr;
                const UClass* const ContainerClass = Container != nullptr ? &Container->GetClass() : nullptr;
                const bool bSame = Widget != nullptr   ? Widget == Model.GetTarget() && ContainerClass == WidgetContainer
                                   : Effect != nullptr ? Effect == Model.GetTarget() && Context.GetDetailsEffectFilter() == EffectFilter
                                                       : Model.GetTarget() == nullptr && Selected == Model.GetActors();
                if (!bSame || !Model.IsCurrent())
                {
                    Bind(Selected);
                    SinceRefresh = 0.0;
                    return INFINITE;
                }
                if ((Selected.empty() && Widget == nullptr && Effect == nullptr) || !IsWindowVisible(Hwnd))
                {
                    return INFINITE;
                }
                if (SinceRefresh < RefreshSeconds)
                {
                    return static_cast<DWORD>((RefreshSeconds - SinceRefresh) * 1000.0) + 1;
                }
                // El actor también cambia desde fuera: gizmo, flechas del viewport, transformación exacta.
                SinceRefresh = 0.0;
                UpdateTitle(); // también pudo cambiar de nombre
                RefreshAll(false);
                return INFINITE;
            }

            void RememberFocus(HWND Focused) override
            {
                FEditorPanel::RememberFocus(Focused);
                if (bTellTitle)
                {
                    // Al llegar al panel con varios seleccionados, o con uno bloqueado, hay que saberlo
                    // antes de escribir, y la etiqueta que lo dice no recibe el foco.
                    bTellTitle = false;
                    Context.SetStatus(FString::FromWide(GetText(Title)), true);
                }
                if (Focused == Scroll || !IsChild(Scroll, Focused))
                {
                    CurrentRow = Focused == Search || Focused == OnlyModified ? INDEX_NONE : CurrentRow;
                    return;
                }
                const int32 Row = RowOf(Focused);
                CurrentRow = Row;
                if (Row != INDEX_NONE)
                {
                    EnsureVisible(RowUis[static_cast<size_t>(Row)].Area);
                    return;
                }
                const size_t Header = static_cast<size_t>(GetDlgCtrlID(Focused) - IdHeaderBase);
                if (Header < Headers.size())
                {
                    EnsureVisible(Headers[Header].Area);
                }
            }

            bool HandleEscape() override
            {
                HWND Focus = GetFocus();
                if (Focus == Search && GetWindowTextLengthW(Search) > 0)
                {
                    SetWindowTextW(Search, L""); // EN_CHANGE vuelve a mostrar todas
                    return true;
                }
                const int32 Row = RowOf(Focus);
                if (Row == INDEX_NONE || !IsDirty(Row))
                {
                    return false; // Esc sigue siendo "volver al viewport"
                }
                RestoreText(Row);
                SendMessageW(Focus, EM_SETSEL, 0, -1);
                Context.SetStatus(FormatText(FARO_TEXT("Editor", "DetDescartado", "Cambio descartado. {}: {}."), GetRow(Row).Name, Model.GetValueText(GetRow(Row))), true);
                return true;
            }

            bool OwnsTextUndo(HWND Focused) override
            {
                const int32 Row = RowOf(Focused);
                return Row == INDEX_NONE || IsDirty(Row); // el cuadro de búsqueda sí es dueño de su texto
            }

            // Mensajes de la zona desplazable y de los controles de las filas (uso interno).
            LRESULT HandleScrollMessage(UINT Message, WPARAM WParam, LPARAM LParam);
            bool HandleRowControlMessage(HWND Control, UINT Message, WPARAM WParam, LPARAM LParam, LRESULT& OutResult);

        protected:
            void OnCreate() override
            {
                Title = CreateLabel(FString());
                // Sin selección el panel también tiene algo que leer al llegar con F6 o Tab.
                const FString NoSelection =
                    FARO_TEXT("Editor", "DetSinSeleccion", "Ningún actor seleccionado. Elige uno en el viewport.").ToString();
                Hint = CreateChild(L"EDIT", WS_TABSTOP | ES_READONLY | ES_AUTOHSCROLL, 0, IdHint,
                                   FARO_TEXT("Editor", "PanelDetails", "Detalles").ToString(), NoSelection);
                SearchLabel = CreateLabel(FARO_TEXT("Editor", "DetBuscar", "Buscar").ToString());
                Search = CreateChild(L"EDIT", WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, 0, IdSearch,
                                     FARO_TEXT("Editor", "DetBuscarNombre", "Buscar propiedades").ToString());
                AccessibilityKit::SetContextHelp(Search, FARO_TEXT("Editor", "DetBuscarAyuda",
                                                                   "Escribe parte del nombre o de la categoría de una propiedad para ver solo las que "
                                                                   "coinciden. Esc borra la búsqueda.")
                                                             .ToString());
                OnlyModified = CreateChild(L"BUTTON", WS_TABSTOP | BS_AUTOCHECKBOX, 0, IdOnlyModified, FString(),
                                           FARO_TEXT("Editor", "DetSoloModificadas", "Solo modificadas").ToString());
                AccessibilityKit::SetContextHelp(OnlyModified, FARO_TEXT("Editor", "DetSoloModificadasAyuda",
                                                                         "Muestra solo las propiedades con un valor distinto del de serie. En pantalla se "
                                                                         "marcan con un asterisco.")
                                                                   .ToString());
                Count = CreateLabel(FString());
                CreateScroll();
                SetWindowLongPtrW(Title, GWL_STYLE, GetWindowLongPtrW(Title, GWL_STYLE) | SS_ENDELLIPSIS);
                for (HWND Control : {Hint, Search, OnlyModified})
                {
                    SetWindowSubclass(Control, FocusFrameProc, 2, 0);
                }

                Context.DetailsAction = [this](EDetailsAction Action) { OnAction(Action); };
                // Recargar el código del juego (11A): las filas apuntan a propiedades de sus clases.
                GameUnloadingHandle = Context.OnGameCodeUnloading.Add([this] {
                    ReleasedFocus = CaptureFocus();
                    Model.Release();
                    bReleased = true;
                });
                GameReloadedHandle = Context.OnGameCodeReloaded.Add([this] {
                    Bind(Context.GetSelectedActors ? Context.GetSelectedActors() : TArray<AActor*>{});
                });
                Context.CanDetailsAction = [this](EDetailsAction Action) { return CanAct(Action); };
                Context.IsDetailsOnlyModified = [this] { return IsOnlyModified(); };
                Context.CommitPendingEdits = [this] {
                    if (const int32 Row = RowOf(GetFocus()); Row != INDEX_NONE && IsDirty(Row))
                    {
                        Commit(Row, false);
                    }
                };
                Bind({});
            }

            void OnPaint(HDC Dc) override
            {
                // Mismo marco de foco que las filas para los controles de la parte de arriba.
                HWND Focus = GetFocus();
                if (Focus != nullptr && (Focus == Search || Focus == OnlyModified || Focus == Hint))
                {
                    RECT Rect = {};
                    GetWindowRect(Focus, &Rect);
                    MapWindowPoints(nullptr, Hwnd, reinterpret_cast<POINT*>(&Rect), 2);
                    const int Thickness = Theme::GetFocusThickness(Hwnd);
                    InflateRect(&Rect, Thickness, Thickness);
                    Theme::DrawFocusFrame(Dc, Rect, Thickness);
                }
            }

            void OnLayout(const RECT& Inner) override
            {
                const int Line = GetLineHeight();
                const int Width = Inner.right - Inner.left;
                const int Frame = Theme::GetFocusThickness(Hwnd) + 1; // hueco para el marco de foco
                const int FieldWidth = std::max(0, Width - 2 * Frame);
                MoveWindow(Hint, Inner.left + Frame, Inner.top + Frame, FieldWidth, Line, TRUE);
                int Y = Inner.top;
                MoveWindow(Title, Inner.left, Y, Width, Line, TRUE);
                Y += Line + Frame;
                const int LabelWidth = std::min(TextWidth(SearchLabel) + Px(8.0f) + Frame, Width / 2);
                MoveWindow(SearchLabel, Inner.left, Y, std::max(0, LabelWidth - Frame), Line, TRUE);
                MoveWindow(Search, Inner.left + LabelWidth, Y, std::max(0, Width - LabelWidth - Frame), Line, TRUE);
                Y += Line + 2 * Frame;
                MoveWindow(OnlyModified, Inner.left + Frame, Y, FieldWidth, Line, TRUE);
                Y += Line + Frame;
                MoveWindow(Count, Inner.left, Y, Width, Line, TRUE);
                Y += Line;
                MoveWindow(Scroll, Inner.left, Y, Width, std::max(0, static_cast<int>(Inner.bottom) - Y), TRUE);
                LayoutRows();
            }

            LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM LParam, bool& bHandled) override
            {
                static_cast<void>(LParam);
                if (Message == WM_DESTROY)
                {
                    bIgnoreNotifications = true; // al destruirse, el campo con el foco aún avisa
                }
                else if (Message == WM_COMMAND && !bIgnoreNotifications)
                {
                    const int ControlId = LOWORD(WParam);
                    if (ControlId == IdSearch && HIWORD(WParam) == EN_CHANGE)
                    {
                        FilterCollapsed.clear();
                        ScrollPosition = 0; // los resultados se ven desde el primero
                        ApplyFilter();
                        SetTimer(Hwnd, CountTimerId, CountDelayMs, nullptr);
                        bHandled = true;
                    }
                    else if (ControlId == IdOnlyModified && HIWORD(WParam) == BN_CLICKED)
                    {
                        OnOnlyModifiedChanged();
                        bHandled = true;
                    }
                }
                else if (Message == WM_TIMER && WParam == CountTimerId)
                {
                    KillTimer(Hwnd, CountTimerId);
                    AnnounceCount();
                    bHandled = true;
                }
                return 0;
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "DetailsDescripcion", "Propiedades editables del actor seleccionado.");
            }

        private:
            // Zona que ocupa algo en el contenido desplazable (sin descontar el desplazamiento).
            struct FArea
            {
                int Top = 0;
                int Height = 0;
            };

            struct FRowUi
            {
                HWND Label = nullptr;
                HWND Editor = nullptr;
                HWND Spinner = nullptr;
                HWND Button = nullptr;
                HWND SecondButton = nullptr;
                std::wstring Shown; // lo que se escribió en el cuadro: si difiere, hay cambios sin aplicar
                bool bShown = true;
                bool bModified = false;
                FArea Area;
                RECT Swatch = {}; // muestra de color, en el contenido
            };

            struct FHeaderUi
            {
                std::unique_ptr<AccessibilityKit::FAccessibleExpander> Expander;
                bool bShown = true;
                FArea Area;
            };

            [[nodiscard]] const FDetailsRow& GetRow(int32 Row) const { return Model.GetRows()[static_cast<size_t>(Row)]; }
            [[nodiscard]] FRowUi& GetUi(int32 Row) { return RowUis[static_cast<size_t>(Row)]; }

            [[nodiscard]] int32 RowOf(HWND Control) const
            {
                if (Control == nullptr || GetParent(Control) != Scroll)
                {
                    return INDEX_NONE;
                }
                const int32 Row = (GetDlgCtrlID(Control) - IdRowBase) / IdsPerRow;
                return GetDlgCtrlID(Control) >= IdRowBase && static_cast<size_t>(Row) < RowUis.size() ? Row : INDEX_NONE;
            }

            [[nodiscard]] static std::wstring GetText(HWND Control)
            {
                std::wstring Text(static_cast<size_t>(GetWindowTextLengthW(Control)) + 1, L'\0');
                Text.resize(static_cast<size_t>(GetWindowTextW(Control, Text.data(), static_cast<int>(Text.size()))));
                return Text;
            }

            [[nodiscard]] static bool UsesTextBox(const FDetailsRow& Row)
            {
                return Row.bReadOnly || Row.Editor == EDetailsEditor::Number || Row.Editor == EDetailsEditor::Text ||
                       Row.Editor == EDetailsEditor::Color || Row.Editor == EDetailsEditor::Asset;
            }

            [[nodiscard]] bool IsOnlyModified() const { return SendMessageW(OnlyModified, BM_GETCHECK, 0, 0) == BST_CHECKED; }
            [[nodiscard]] bool IsFiltering() const { return IsOnlyModified() || GetWindowTextLengthW(Search) > 0; }

            int TextWidth(HWND Control) const
            {
                const std::wstring Text = GetText(Control);
                HDC Dc = GetDC(Control);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                SIZE Size = {};
                GetTextExtentPoint32W(Dc, Text.c_str(), static_cast<int>(Text.size()), &Size);
                SelectObject(Dc, Old);
                ReleaseDC(Control, Dc);
                return Size.cx;
            }

            void CreateScroll();
            HWND CreateRowControl(const wchar_t* ClassName, DWORD Style, int ControlId, const FString& Name, const FString& Text);

            // --- Vincular al actor y crear controles ------------------------------------------------
            void Bind(const TArray<AActor*>& Actors);
            [[nodiscard]] FString MakeTitle() const;
            void UpdateTitle();
            // Dónde está el foco, dicho de forma que sobreviva a rehacer las filas. El nombre no basta: dos
            // componentes pueden tener una propiedad que se llame igual.
            struct FFocusMark
            {
                FString CategoryKey;
                FString CategoryTitle;
                FString Name; // vacío: el foco está en la cabecera
                int Part = PartEditor;
                bool bDirty = false; // hay texto sin aplicar: Text, con la selección en Start y End
                std::wstring Text;
                DWORD Start = 0;
                DWORD End = 0;
            };
            [[nodiscard]] FFocusMark CaptureFocus();
            [[nodiscard]] int32 FindRow(const FFocusMark& Mark) const;
            [[nodiscard]] HWND FindFocusTarget(const FFocusMark& Mark);
            void RestoreUnsaved(const FFocusMark& Mark);

            void DestroyRows();
            void CreateRows();
            void CreateRow(int32 Index);
            [[nodiscard]] FString GetAccessibleRowName(int32 Index) const;
            void ShowChoice(int32 Index);

            // --- Valores -----------------------------------------------------------------------------
            void RefreshAll(bool bForce);
            void RefreshRow(int32 Index, bool bForce);
            [[nodiscard]] bool IsDirty(int32 Index)
            {
                const FRowUi& Ui = GetUi(Index);
                return UsesTextBox(GetRow(Index)) && !GetRow(Index).bReadOnly && GetText(Ui.Editor) != Ui.Shown;
            }
            void RestoreText(int32 Index) { SetWindowTextW(GetUi(Index).Editor, GetUi(Index).Shown.c_str()); }
            void Commit(int32 Index, bool bStay);
            void Step(int32 Index, double Steps);
            void OnRowButton(int32 Index, int Part);
            // Aplica un cambio apuntándolo en el historial: "Cambiar Ubicación X de Faro_3". Con
            // MergeKey, mantener la tecla o el botón es un solo paso.
            template <typename TChange>
            FDetailsEditResult Record(const FDetailsRow& Row, const TChange& Change, const FString& MergeKey = {})
            {
                if (const UObject* const Object = Model.GetTarget())
                {
                    // Un widget o un emisor: al historial de su editor, no al del nivel. Lo dice el objeto y no lo que toca
                    // enseñar ahora: al cambiar de uno a otro se aplica lo que estaba a medio escribir en el anterior.
                    const bool bWidget = Object->IsA<UWidget>();
                    const auto& Begin = bWidget ? Context.BeginWidgetEdit : Context.BeginEffectEdit;
                    const auto& End = bWidget ? Context.EndWidgetEdit : Context.EndEffectEdit;
                    if (!Begin || !End)
                    {
                        return Change();
                    }
                    Begin(FormatText(FARO_TEXT("Editor", "HistCambiar", "Cambiar {} de {}"), Row.Name, GetTargetName(*Object)), !MergeKey.IsEmpty() && Context.bInputRepeat);
                    const FDetailsEditResult Result = Change();
                    End();
                    return Result;
                }
                const TArray<AActor*> Actors = Model.GetActors();
                const FString Label = Actors.empty() ? FString()
                                                     : FormatText(FARO_TEXT("Editor", "HistCambiar", "Cambiar {} de {}"), Row.Name,
                                                                  MakeChangeLabel(FText::AsCultureInvariant("{}"), Actors));
                const FScopedTransaction Transaction(Context.History, Label, Actors, MergeKey, Context.bInputRepeat);
                return Change();
            }
            void ReportResult(const FDetailsEditResult& Result, bool bAnnounceSuccess);
            // El widget que toca enseñar, o nulo si son los actores.
            [[nodiscard]] UWidget* GetWidget(const TArray<AActor*>& Selected)
            {
                if (Selected != LastSelected)
                {
                    LastSelected = Selected; // solo se compara, nunca se lee
                    Context.DetailsSource = EDetailsSource::Level; // se ha elegido otra cosa en el nivel
                }
                return Context.DetailsSource == EDetailsSource::Widget && Context.GetDetailsWidget ? Context.GetDetailsWidget() : nullptr;
            }
            // El emisor que toca enseñar (13C), o nulo.
            [[nodiscard]] UObject* GetEffect() const
            {
                return Context.DetailsSource == EDetailsSource::Effect && Context.GetDetailsEffect && Context.GetDetailsEffectFilter ? Context.GetDetailsEffect() : nullptr;
            }
            [[nodiscard]] FString GetTargetName(const UObject& Object) const
            {
                const FString Name = !Object.IsA<UWidget>() && Context.GetDetailsEffectName ? Context.GetDetailsEffectName(Object) : FString();
                return Name.IsEmpty() ? FString(Object.GetName().ToString()) : Name;
            }
            [[nodiscard]] bool HasTarget() const { return Model.GetActor() != nullptr || Model.GetTarget() != nullptr; }

            // --- Filtro, categorías y distribución ----------------------------------------------------
            void ApplyFilter();
            void AnnounceCount();
            void OnOnlyModifiedChanged()
            {
                FilterCollapsed.clear();
                ApplyFilter();
                AnnounceCount();
            }
            void SetCollapsed(size_t Category, bool bCollapsed);
            void FocusHeader(int32 Direction);
            void LayoutRows();
            void ScrollTo(int Position);
            void EnsureVisible(const FArea& Area);
            void PaintHeader(const AccessibilityKit::FExpanderPaint& Paint, const FString& Text) const;
            void PaintScroll();

            // --- Órdenes ------------------------------------------------------------------------------
            void OnAction(EDetailsAction Action);
            [[nodiscard]] bool CanAct(EDetailsAction Action) const;

            HWND Title = nullptr;
            HWND Hint = nullptr;
            HWND SearchLabel = nullptr;
            HWND Search = nullptr;
            HWND OnlyModified = nullptr;
            HWND Count = nullptr;
            HWND Scroll = nullptr;

            FDetailsModel Model;
            const UClass* WidgetContainer = nullptr; // de qué clase es el panel del widget: decide sus filas de colocación
            FName EffectFilter; // la propiedad del módulo que se enseña de un emisor; vacío = todas
            TArray<AActor*> LastSelected;
            // Al recargar el código del juego (11A): dónde estaba el foco cuando se soltó el modelo.
            bool bReleased = false;
            FFocusMark ReleasedFocus;
            FDelegateHandle GameUnloadingHandle;
            FDelegateHandle GameReloadedHandle;
            TArray<FRowUi> RowUis;
            TArray<FHeaderUi> Headers;
            std::unordered_set<std::string> Collapsed;       // categorías plegadas por el usuario
            std::unordered_set<std::string> FilterCollapsed; // mientras se busca, todas empiezan desplegadas
            FString BuiltSignature;
            bool bTellTitle = false; // falta decir que se editan varios a la vez, o que no se puede
            size_t MatchCount = 0;
            int32 CurrentRow = INDEX_NONE; // última fila con el foco: sobre ella actúa "Restablecer valor"
            int ScrollPosition = 0;
            int ContentHeight = 0;
            double SinceRefresh = 0.0;
            bool bIgnoreNotifications = false;
        };

        LRESULT CALLBACK ScrollWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                const CREATESTRUCTW* Create = reinterpret_cast<const CREATESTRUCTW*>(LParam);
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Create->lpCreateParams));
                return DefWindowProcW(Window, Message, WParam, LParam);
            }
            auto* Panel = reinterpret_cast<FDetailsPanel*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            return Panel != nullptr ? Panel->HandleScrollMessage(Message, WParam, LParam) : DefWindowProcW(Window, Message, WParam, LParam);
        }

        LRESULT CALLBACK RowControlProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
        {
            if (Message == WM_NCDESTROY)
            {
                RemoveWindowSubclass(Window, RowControlProc, SubclassId);
                return DefSubclassProc(Window, Message, WParam, LParam);
            }
            LRESULT Result = 0;
            if (reinterpret_cast<FDetailsPanel*>(Data)->HandleRowControlMessage(Window, Message, WParam, LParam, Result))
            {
                return Result;
            }
            Result = DefSubclassProc(Window, Message, WParam, LParam);
            if (Message == WM_GETDLGCODE)
            {
                // Sin esto, IsDialogMessage se quedaría el Intro para el botón predeterminado.
                const MSG* Pending = reinterpret_cast<const MSG*>(LParam);
                if (Pending != nullptr && Pending->message == WM_KEYDOWN && Pending->wParam == VK_RETURN)
                {
                    Result |= DLGC_WANTMESSAGE;
                }
            }
            return Result;
        }

        // --- Creación ------------------------------------------------------------------------------------

        void FDetailsPanel::CreateScroll()
        {
            static const bool bRegistered = []
            {
                WNDCLASSEXW Class = {};
                Class.cbSize = sizeof(Class);
                Class.lpfnWndProc = ScrollWindowProc;
                Class.hInstance = GetModuleHandleW(nullptr);
                Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
                Class.lpszClassName = ScrollClassName;
                return RegisterClassExW(&Class) != 0;
            }();
            if (!bRegistered)
            {
                return;
            }
            const std::wstring Name = FARO_TEXT("Editor", "DetailsLista", "Propiedades").ToString().ToWide();
            Scroll = CreateWindowExW(WS_EX_CONTROLPARENT, ScrollClassName, Name.c_str(),
                                     WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0, Hwnd, nullptr,
                                     GetModuleHandleW(nullptr), this);
        }

        HWND FDetailsPanel::CreateRowControl(const wchar_t* ClassName, DWORD Style, int ControlId, const FString& Name, const FString& Text)
        {
            HWND Control = CreateWindowExW(0, ClassName, Text.ToWide().c_str(), WS_CHILD | WS_VISIBLE | Style, 0, 0, 0, 0, Scroll,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(ControlId)), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(Control, WM_SETFONT, reinterpret_cast<WPARAM>(Context.Font), FALSE);
            if (!Name.IsEmpty())
            {
                AccessibilityKit::SetAccessibleName(Control, Name);
            }
            if ((Style & WS_TABSTOP) != 0)
            {
                SetWindowSubclass(Control, RowControlProc, 1, reinterpret_cast<DWORD_PTR>(this));
                SetWindowSubclass(Control, FocusFrameProc, 2, 0);
            }
            return Control;
        }

        void FDetailsPanel::DestroyRows()
        {
            const bool bOld = bIgnoreNotifications;
            bIgnoreNotifications = true;
            for (const FRowUi& Ui : RowUis)
            {
                for (HWND Control : {Ui.Label, Ui.Editor, Ui.Spinner, Ui.Button, Ui.SecondButton})
                {
                    if (Control != nullptr)
                    {
                        AccessibilityKit::ClearAccessibleProperties(Control);
                        DestroyWindow(Control);
                    }
                }
            }
            RowUis.clear();
            Headers.clear();
            BuiltSignature = FString();
            bIgnoreNotifications = bOld;
        }

        FString FDetailsPanel::MakeTitle() const
        {
            if (const UObject* const Object = Model.GetTarget())
            {
                return FString::Printf("{} ({})", GetTargetName(*Object), Object->GetClass().GetDisplayName());
            }
            const TArray<AActor*> Actors = Model.GetActors();
            if (Actors.empty())
            {
                return FString();
            }
            FString Text = FString::Printf("{} ({})", Actors.back()->GetActorLabel(), Actors.back()->GetClass().GetDisplayName().ToString());
            if (Actors.size() > 1)
            {
                Text = FormatText(FARO_TEXT("Editor", "DetVarios", "Se editan {} actores a la vez"), Actors.size());
            }
            return Model.IsLocked() ? FString::Printf("{}. {}", Text, FARO_TEXT("Editor", "DetBloqueado", "Bloqueado: solo lectura").ToString()) : Text;
        }

        void FDetailsPanel::UpdateTitle()
        {
            const std::wstring Text = MakeTitle().ToWide();
            if (GetText(Title) != Text)
            {
                SetWindowTextW(Title, Text.c_str());
            }
        }

        FDetailsPanel::FFocusMark FDetailsPanel::CaptureFocus()
        {
            FFocusMark Mark;
            HWND Focus = Context.GetPanelFocus();
            if (Focus == nullptr || GetParent(Focus) != Scroll)
            {
                return Mark;
            }
            const TArray<FDetailsCategory>& Categories = Model.GetCategories();
            const int32 Row = RowOf(Focus);
            const size_t Category = static_cast<size_t>(Row != INDEX_NONE ? GetRow(Row).Category : GetDlgCtrlID(Focus) - IdHeaderBase);
            if (Category < Categories.size())
            {
                Mark.CategoryKey = Categories[Category].Key;
                Mark.CategoryTitle = Categories[Category].Title;
            }
            if (Row != INDEX_NONE)
            {
                Mark.Name = GetRow(Row).Name;
                Mark.Part = (GetDlgCtrlID(Focus) - IdRowBase) % IdsPerRow;
                if (IsDirty(Row))
                {
                    Mark.bDirty = true;
                    Mark.Text = GetText(GetUi(Row).Editor);
                    SendMessageW(GetUi(Row).Editor, EM_GETSEL, reinterpret_cast<WPARAM>(&Mark.Start), reinterpret_cast<LPARAM>(&Mark.End));
                }
            }
            return Mark;
        }

        int32 FDetailsPanel::FindRow(const FFocusMark& Mark) const
        {
            // Al cambiar de actor puede no estar la misma categoría: entonces vale la primera con ese nombre.
            int32 SameName = INDEX_NONE;
            for (int32 Index = 0; !Mark.Name.IsEmpty() && Index < static_cast<int32>(RowUis.size()); ++Index)
            {
                if (GetRow(Index).Name != Mark.Name)
                {
                    continue;
                }
                const FDetailsCategory& Category = Model.GetCategories()[static_cast<size_t>(GetRow(Index).Category)];
                if (Category.Key == Mark.CategoryKey && Category.Title == Mark.CategoryTitle)
                {
                    return Index;
                }
                SameName = SameName == INDEX_NONE ? Index : SameName;
            }
            return SameName;
        }

        HWND FDetailsPanel::FindFocusTarget(const FFocusMark& Mark)
        {
            if (const int32 Row = FindRow(Mark); Row != INDEX_NONE)
            {
                const FRowUi& Ui = GetUi(Row);
                const HWND Parts[IdsPerRow] = {Ui.Editor, Ui.Editor, Ui.Button, Ui.SecondButton};
                if (Parts[Mark.Part] != nullptr && IsWindowVisible(Parts[Mark.Part]))
                {
                    return Parts[Mark.Part];
                }
            }
            // La cabecera, si el foco estaba en ella o si la propiedad ya no existe.
            const TArray<FDetailsCategory>& Categories = Model.GetCategories();
            for (size_t Index = 0; Index < Headers.size(); ++Index)
            {
                if (Categories[Index].Key == Mark.CategoryKey && Categories[Index].Title == Mark.CategoryTitle && Headers[Index].bShown)
                {
                    return static_cast<HWND>(Headers[Index].Expander->GetHandle());
                }
            }
            return Search;
        }

        void FDetailsPanel::RestoreUnsaved(const FFocusMark& Mark)
        {
            const int32 Row = Mark.bDirty ? FindRow(Mark) : INDEX_NONE;
            if (Row != INDEX_NONE && UsesTextBox(GetRow(Row)) && !GetRow(Row).bReadOnly)
            {
                SetWindowTextW(GetUi(Row).Editor, Mark.Text.c_str());
                SendMessageW(GetUi(Row).Editor, EM_SETSEL, Mark.Start, static_cast<LPARAM>(Mark.End));
            }
        }

        void FDetailsPanel::Bind(const TArray<AActor*>& Actors)
        {
            // Lo que estuviera a medio escribir era para el actor anterior. Al recargar el código (11A) el
            // actor es el mismo: no se aplica a medias, se devuelve al campo para seguir escribiendo.
            const int32 FocusedRow = bReleased ? INDEX_NONE : RowOf(GetFocus());
            if (FocusedRow != INDEX_NONE && IsDirty(FocusedRow))
            {
                Commit(FocusedRow, false);
            }
            // Para devolver el foco si hay que rehacer los controles (al añadir a una lista, p. ej.).
            HWND OldFocus = Context.GetPanelFocus();
            const bool bFocusInRows = IsChild(Scroll, OldFocus) != FALSE;
            const bool bFocusInPanel = IsChild(Hwnd, OldFocus) != FALSE;
            const bool bReloading = std::exchange(bReleased, false);
            const FFocusMark Mark = bReloading ? std::exchange(ReleasedFocus, {}) : CaptureFocus();

            WidgetContainer = nullptr;
            if (UWidget* const Widget = GetWidget(Actors))
            {
                const UPanelWidget* const Container = Widget->GetParent();
                WidgetContainer = Container != nullptr ? &Container->GetClass() : nullptr;
                const bool bCanvas = Container != nullptr && Container->IsA<UCanvasPanel>();
                Model.SetObject(Widget,
                                [Container, bCanvas](const TArray<FPropertyStep>& Path)
                                {
                                    // De la colocación, solo lo que mira el panel que lo contiene: el resto no haría nada.
                                    if (Path.front().Property->GetName() != FName("Slot") || Path.size() < 2)
                                    {
                                        return true;
                                    }
                                    const FName Field = Path[1].Property->GetName();
                                    const bool bForCanvas = Field == FName("Anchor") || Field == FName("Alignment") || Field == FName("Position") || Field == FName("Size");
                                    return Container != nullptr && bForCanvas == bCanvas;
                                });
            }
            else if (UObject* const Effect = GetEffect())
            {
                // Con un módulo elegido, solo sus propiedades.
                EffectFilter = Context.GetDetailsEffectFilter();
                Model.SetObject(Effect, [Only = EffectFilter](const TArray<FPropertyStep>& Path) { return Only == FName() || Path.front().Property->GetName() == Only; });
            }
            else
            {
                Model.SetActors(Actors);
            }
            const bool bAny = HasTarget();
            ShowWindow(Hint, bAny ? SW_HIDE : SW_SHOWNA);
            for (HWND Control : {Title, SearchLabel, Search, OnlyModified, Count, Scroll})
            {
                ShowWindow(Control, bAny ? SW_SHOWNA : SW_HIDE);
            }
            if (bAny)
            {
                UpdateTitle();
                bTellTitle = Actors.size() > 1 || Model.IsLocked();
                if (bTellTitle && bFocusInPanel)
                {
                    bTellTitle = false;
                    Context.SetStatus(MakeTitle(), true);
                }
            }
            else
            {
                bTellTitle = false;
            }
            if (Model.GetSignature() == BuiltSignature && bAny)
            {
                RefreshAll(true);
                if (bReloading)
                {
                    RestoreUnsaved(Mark);
                }
                return;
            }
            CurrentRow = INDEX_NONE;
            DestroyRows();
            CreateRows();
            if (!bFocusInRows)
            {
                // Buscar y el aviso de "sin selección" se turnan: el foco pasa del que se oculta al otro.
                if (bFocusInPanel && !IsWindowVisible(OldFocus))
                {
                    Context.SetPanelFocus(bAny ? Search : Hint);
                }
                return;
            }
            Context.SetPanelFocus(bAny ? FindFocusTarget(Mark) : Hint);
            if (bReloading)
            {
                RestoreUnsaved(Mark); // después del foco, que al entrar elige todo el texto
            }
        }

        void FDetailsPanel::CreateRows()
        {
            BuiltSignature = Model.GetSignature();
            SendMessageW(Scroll, WM_SETREDRAW, FALSE, 0);
            const TArray<FDetailsCategory>& Categories = Model.GetCategories();
            const int32 RowCount = static_cast<int32>(Model.GetRows().size());
            RowUis.resize(static_cast<size_t>(RowCount));
            Headers.resize(Categories.size());
            int32 Row = 0;
            // Orden de creación = orden de Tab: cada cabecera y, detrás, sus filas.
            for (size_t Category = 0; Category < Categories.size(); ++Category)
            {
                FHeaderUi& Header = Headers[Category];
                Header.Expander = std::make_unique<AccessibilityKit::FAccessibleExpander>();
                Header.Expander->OnToggleRequested = [this, Category](bool bExpand) { SetCollapsed(Category, !bExpand); };
                Header.Expander->OnNavigate = [this](int32 Direction) { FocusHeader(Direction); };
                Header.Expander->OnPaint = [this, Text = Categories[Category].Title](const AccessibilityKit::FExpanderPaint& Paint) {
                    PaintHeader(Paint, Text);
                };
                Header.Expander->Create(Scroll, IdHeaderBase + static_cast<int>(Category), Categories[Category].Title, true);
                AccessibilityKit::SetContextHelp(Header.Expander->GetHandle(),
                                                 FARO_TEXT("Editor", "DetCategoriaAyuda",
                                                           "Categoría de propiedades. Intro o Espacio la pliegan o despliegan; flechas arriba y abajo van a "
                                                           "la categoría anterior o siguiente.")
                                                     .ToString());
                for (; Row < RowCount && GetRow(Row).Category == static_cast<int32>(Category); ++Row)
                {
                    CreateRow(Row);
                }
            }
            RefreshAll(true);
            ApplyFilter();
            SendMessageW(Scroll, WM_SETREDRAW, TRUE, 0);
            Theme::ApplyToWindowTree(Scroll);
        }

        // Con dos componentes hay dos «Ubicación relativa X»: el lector, que no ve la cabecera, oye además de cuál es.
        FString FDetailsPanel::GetAccessibleRowName(int32 Index) const
        {
            const TArray<FDetailsRow>& All = Model.GetRows();
            const FDetailsRow& Row = All[static_cast<size_t>(Index)];
            const bool bRepeated = std::any_of(All.begin(), All.end(), [&Row](const FDetailsRow& Other) { return &Other != &Row && Other.Name == Row.Name; });
            return bRepeated ? FString::Printf("{}, {}", Row.Name, Model.GetCategories()[static_cast<size_t>(Row.Category)].Title) : Row.Name;
        }

        // Elige en la lista lo que vale la propiedad. Con valores distintos, una entrada de más lo dice: vacía parecería rota.
        void FDetailsPanel::ShowChoice(int32 Index)
        {
            const FDetailsRow& Row = GetRow(Index);
            const HWND Combo = GetUi(Index).Editor;
            const auto ChoiceCount = static_cast<LRESULT>(Model.GetChoiceNames(Row).size());
            const bool bHasExtra = SendMessageW(Combo, CB_GETCOUNT, 0, 0) > ChoiceCount;
            const bool bMixed = Model.IsMixed(Row);
            if (bMixed && !bHasExtra)
            {
                SendMessageW(Combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Model.GetValueText(Row).ToWide().c_str()));
            }
            else if (!bMixed && bHasExtra)
            {
                SendMessageW(Combo, CB_DELETESTRING, static_cast<WPARAM>(ChoiceCount), 0);
            }
            SendMessageW(Combo, CB_SETCURSEL, bMixed ? static_cast<WPARAM>(ChoiceCount) : static_cast<WPARAM>(Model.GetChoice(Row)), 0);
        }

        void FDetailsPanel::CreateRow(int32 Index)
        {
            const FDetailsRow& Row = GetRow(Index);
            FRowUi& Ui = GetUi(Index);
            const FString Name = GetAccessibleRowName(Index);
            const int BaseId = IdRowBase + Index * IdsPerRow;
            const auto MakeButton = [&](int Part, const FText& Text, const FText& NamePattern) {
                return CreateRowControl(L"BUTTON", WS_TABSTOP | BS_PUSHBUTTON, BaseId + Part, FormatText(NamePattern, Name), Text.ToString());
            };
            if (Row.Editor == EDetailsEditor::Checkbox && !Row.bReadOnly)
            {
                // El texto de la casilla ya es su etiqueta, y hacer clic en él también la cambia. Con varios
                // actores tiene un tercer estado, "valores múltiples", al que el usuario no puede volver:
                // por eso no es automática (BS_AUTO3STATE pasaría por él a cada tres pulsaciones).
                Ui.Editor = CreateRowControl(L"BUTTON", WS_TABSTOP | (Row.Others.empty() ? BS_AUTOCHECKBOX : BS_3STATE), BaseId + PartEditor, Name, Row.Name);
                return;
            }
            Ui.Label = CreateRowControl(L"STATIC", SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE | SS_ENDELLIPSIS, -1, FString(), Row.Name);
            if (UsesTextBox(Row))
            {
                Ui.Editor = CreateRowControl(L"EDIT", WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL | (Row.bReadOnly ? ES_READONLY : 0), BaseId + PartEditor,
                                             Name, FString());
            }
            if (Row.bReadOnly)
            {
                return;
            }
            switch (Row.Editor)
            {
            case EDetailsEditor::Number:
                Ui.Spinner = CreateRowControl(UPDOWN_CLASSW, UDS_NOTHOUSANDS, BaseId + PartSpinner,
                                              FormatText(FARO_TEXT("Editor", "DetCambiar", "Cambiar {}"), Name), FString());
                // El control solo sirve para saber "arriba" o "abajo" (UDN_DELTAPOS): su posición no
                // se usa, porque no admite decimales.
                SendMessageW(Ui.Spinner, UDM_SETRANGE32, static_cast<WPARAM>(-SpinRange), SpinRange);
                break;
            case EDetailsEditor::Choice:
                Ui.Editor = CreateRowControl(L"COMBOBOX", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, BaseId + PartEditor, Name, FString());
                for (const FString& Choice : Model.GetChoiceNames(Row))
                {
                    SendMessageW(Ui.Editor, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Choice.ToWide().c_str()));
                }
                break;
            case EDetailsEditor::Color:
                Ui.Button = MakeButton(PartButton, FARO_TEXT("Editor", "DetElegir", "Elegir..."), FARO_TEXT("Editor", "DetElegirColor", "Elegir color: {}"));
                break;
            case EDetailsEditor::Asset:
                Ui.Button = MakeButton(PartButton, FARO_TEXT("Editor", "DetElegir", "Elegir..."), FARO_TEXT("Editor", "DetElegirAsset", "Elegir archivo: {}"));
                break;
            case EDetailsEditor::List:
                Ui.Button = MakeButton(PartButton, FARO_TEXT("Editor", "DetAnadir", "Añadir"), FARO_TEXT("Editor", "DetAnadirA", "Añadir elemento: {}"));
                Ui.SecondButton =
                    MakeButton(PartSecondButton, FARO_TEXT("Editor", "DetQuitar", "Quitar"), FARO_TEXT("Editor", "DetQuitarDe", "Quitar el último elemento: {}"));
                break;
            default:
                break;
            }
        }

        // --- Valores ---------------------------------------------------------------------------------------

        void FDetailsPanel::RefreshAll(bool bForce)
        {
            bool bModifiedChanged = false;
            for (int32 Index = 0; Index < static_cast<int32>(RowUis.size()); ++Index)
            {
                const bool bBefore = GetUi(Index).bModified;
                RefreshRow(Index, bForce);
                bModifiedChanged = bModifiedChanged || GetUi(Index).bModified != bBefore;
            }
            if (bModifiedChanged && IsOnlyModified())
            {
                ApplyFilter();
            }
        }

        void FDetailsPanel::RefreshRow(int32 Index, bool bForce)
        {
            const FDetailsRow& Row = GetRow(Index);
            FRowUi& Ui = GetUi(Index);
            const FString Value = Model.GetValueText(Row);
            const std::wstring Wide = Value.ToWide();
            const bool bModified = Model.IsModified(Row);
            const bool bValueChanged = bForce || Wide != Ui.Shown;
            if (!bValueChanged && bModified == Ui.bModified)
            {
                return;
            }
            const bool bIgnoreBefore = bIgnoreNotifications;
            bIgnoreNotifications = true;
            if (bValueChanged)
            {
                if (UsesTextBox(Row))
                {
                    // Lo que el usuario está escribiendo no se pisa aunque el valor cambie desde fuera.
                    if (bForce || GetText(Ui.Editor) == Ui.Shown)
                    {
                        SetWindowTextW(Ui.Editor, Wide.c_str());
                        Ui.Shown = Wide;
                        if (GetFocus() == Ui.Editor)
                        {
                            SendMessageW(Ui.Editor, EM_SETSEL, 0, -1); // tras deshacer, escribir sustituye el valor
                        }
                    }
                }
                else
                {
                    Ui.Shown = Wide;
                    if (Row.Editor == EDetailsEditor::Checkbox)
                    {
                        const bool bMixed = Model.IsMixed(Row);
                        SendMessageW(Ui.Editor, BM_SETCHECK, bMixed ? BST_INDETERMINATE : Model.GetBool(Row) ? BST_CHECKED : BST_UNCHECKED, 0);
                    }
                    else if (Row.Editor == EDetailsEditor::Choice && SendMessageW(Ui.Editor, CB_GETDROPPEDSTATE, 0, 0) == 0)
                    {
                        ShowChoice(Index);
                    }
                }
                if (Row.Editor == EDetailsEditor::Color)
                {
                    InvalidateRect(Scroll, nullptr, FALSE);
                }
                if (Row.Editor == EDetailsEditor::List && Ui.Button != nullptr)
                {
                    // Cuántos hay solo se ve en la etiqueta, que no recibe el foco.
                    const FString NameAndCount = FString::Printf("{}, {}", GetAccessibleRowName(Index), Value);
                    AccessibilityKit::SetAccessibleName(
                        Ui.Button, FormatText(FARO_TEXT("Editor", "DetAnadirA", "Añadir elemento: {}"), NameAndCount));
                    AccessibilityKit::SetAccessibleName(
                        Ui.SecondButton, FormatText(FARO_TEXT("Editor", "DetQuitarDe", "Quitar el último elemento: {}"), NameAndCount));
                }
            }
            Ui.bModified = bModified;
            // Asterisco y no color: se ve igual en alto contraste. El nombre accesible no lo lleva
            // (los lectores leerían "asterisco"); la ayuda F1 dice que está modificada.
            std::string Label = bModified ? "* " : "";
            Label += Row.Name.View();
            if (Row.Editor == EDetailsEditor::List)
            {
                Label += ": ";
                Label += Value.View();
            }
            HWND LabelControl = Ui.Label != nullptr ? Ui.Label : Ui.Editor;
            const std::wstring WideLabel = FString(std::move(Label)).ToWide();
            if (GetText(LabelControl) != WideLabel)
            {
                SetWindowTextW(LabelControl, WideLabel.c_str());
            }
            const FString Help = Model.GetHelp(Row);
            for (HWND Control : {Ui.Editor, Ui.Button, Ui.SecondButton})
            {
                if (Control != nullptr)
                {
                    AccessibilityKit::SetContextHelp(Control, Help);
                }
            }
            bIgnoreNotifications = bIgnoreBefore;
        }

        void FDetailsPanel::ReportResult(const FDetailsEditResult& Result, bool bAnnounceSuccess)
        {
            if (!Result.bSuccess || Result.bAdjusted)
            {
                // El campo no se ha quedado con lo que se escribió: se dice siempre.
                Context.SetStatus(Result.Message, false);
                Context.Announce({.Text = Result.Message,
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .Cue = Result.bSuccess ? AccessibilityKit::EAnnounceCue::Warning : AccessibilityKit::EAnnounceCue::Error,
                                  .ActivityId = "Faro.Detalles"});
            }
            else
            {
                Context.SetStatus(Result.Message, bAnnounceSuccess);
            }
            if (Result.bSuccess)
            {
                if (Context.OnActorEdited && Model.GetTarget() == nullptr)
                {
                    Context.OnActorEdited();
                }
                // Una propiedad puede arrastrar a otras: la ubicación relativa de la raíz es la del actor.
                RefreshAll(false);
            }
        }

        void FDetailsPanel::Commit(int32 Index, bool bStay)
        {
            FRowUi& Ui = GetUi(Index);
            if (IsDirty(Index))
            {
                const FDetailsRow& Row = GetRow(Index);
                const FDetailsEditResult Result = Record(Row, [&] { return Model.SetFromText(Row, FString::FromWide(GetText(Ui.Editor))); });
                if (Result.bSuccess || !bStay)
                {
                    RestoreText(Index); // deja de estar "sin aplicar"; RefreshAll pone el valor nuevo
                }
                // Al salir del campo el lector ya está diciendo el siguiente: el éxito queda solo en la
                // barra de estado.
                ReportResult(Result, bStay);
                if (Result.bSuccess && Row.Editor == EDetailsEditor::Asset && Result.bChanged)
                {
                    const FString Path = Model.GetValueText(Row);
                    if (!Path.IsEmpty() && !DoesAssetExist(Path))
                    {
                        Context.Announce({.Text = FormatText(FARO_TEXT("Editor", "DetAssetNoExiste", "Aviso: no existe el archivo {}."), Path),
                                          .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                          .Cue = AccessibilityKit::EAnnounceCue::Warning,
                                          .ActivityId = "Faro.Detalles.Asset"});
                    }
                }
            }
            if (bStay)
            {
                SendMessageW(Ui.Editor, EM_SETSEL, 0, -1);
            }
        }

        void FDetailsPanel::Step(int32 Index, double Steps)
        {
            const FDetailsRow& Row = GetRow(Index);
            // Lo escrito y el paso, juntos: para quien edita es un único cambio.
            const FDetailsEditResult Result = Record(
                Row,
                [&] {
                    if (IsDirty(Index))
                    {
                        // El paso parte de lo escrito; si no es un número, se dice y no se suma nada.
                        FDetailsEditResult Typed = Model.SetFromText(Row, FString::FromWide(GetText(GetUi(Index).Editor)));
                        if (!Typed.bSuccess)
                        {
                            return Typed;
                        }
                        RestoreText(Index);
                    }
                    return Model.StepNumber(Row, Steps);
                },
                FString::Printf("Detalles.{}.{}", Index, Steps > 0.0 ? 1 : 0));
            ReportResult(Result, false);
            SendMessageW(GetUi(Index).Editor, EM_SETSEL, 0, -1);
            if (Result.bSuccess && !Result.bAdjusted)
            {
                // Solo el valor: el nombre ya se oyó al entrar en el campo.
                Context.Announce({.Text = Model.GetValueText(Row),
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                  .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                  .ActivityId = "Faro.Detalles",
                                  .bRecord = false});
            }
        }

        void FDetailsPanel::OnRowButton(int32 Index, int Part)
        {
            // Copia: un diálogo bombea mensajes y el actor podría cambiar mientras está abierto.
            const FDetailsRow Row = GetRow(Index);
            HWND Owner = GetAncestor(Hwnd, GA_ROOT);
            if (Row.Editor == EDetailsEditor::Color)
            {
                FLinearColor Color = Model.GetColor(Row);
                if (RunColorDialog(Owner, Row.Name, Color, Context.Font))
                {
                    ReportResult(Record(Row, [&] { return Model.SetColor(Row, Color); }), true);
                }
            }
            else if (Row.Editor == EDetailsEditor::Asset)
            {
                FString Path = Model.IsMixed(Row) ? FString() : Model.GetValueText(Row);
                if (RunAssetPickerDialog(Owner, Row.Name, Row.GetLeaf().GetMeta().AssetExtensionList, Path, Context.Font, Context.DpiScale, true,
                                         MakeAssetTypeFilter(Context.Assets, Row.GetLeaf().GetMeta().AssetTypeList)))
                {
                    ReportResult(Record(Row, [&] { return Model.SetFromText(Row, Path); }), true);
                }
            }
            else if (Row.Editor == EDetailsEditor::List)
            {
                // Las filas se rehacen en el siguiente Tick, no aquí: este botón aún está en uso.
                ReportResult(Record(Row, [&] { return Part == PartButton ? Model.AddListElement(Row) : Model.RemoveListElement(Row); }), true);
                PostMessageW(Hwnd, WM_NULL, 0, 0);
            }
        }

        // --- Filtro y categorías -----------------------------------------------------------------------------

        void FDetailsPanel::ApplyFilter()
        {
            const bool bFiltering = IsFiltering();
            const std::unordered_set<std::string>& ActiveCollapsed = bFiltering ? FilterCollapsed : Collapsed;
            const TArray<int32> Matches = Model.Filter(FString::FromWide(GetText(Search)), IsOnlyModified());
            MatchCount = Matches.size();
            TArray<bool> Keep(RowUis.size(), false);
            for (const int32 Index : Matches)
            {
                Keep[static_cast<size_t>(Index)] = true;
            }
            // La fila con el foco no desaparece bajo las manos de quien la edita (al devolverle su
            // valor de serie con "Solo modificadas", por ejemplo).
            const int32 Focused = RowOf(GetFocus());
            if (Focused != INDEX_NONE)
            {
                Keep[static_cast<size_t>(Focused)] = true;
            }
            const TArray<FDetailsCategory>& Categories = Model.GetCategories();
            for (size_t Category = 0; Category < Headers.size(); ++Category)
            {
                Headers[Category].bShown = false;
                Headers[Category].Expander->SetExpanded(!ActiveCollapsed.contains(Categories[Category].Key.ToStdString()));
            }
            for (size_t Index = 0; Index < RowUis.size(); ++Index)
            {
                FHeaderUi& Header = Headers[static_cast<size_t>(Model.GetRows()[Index].Category)];
                Header.bShown = Header.bShown || Keep[Index];
                RowUis[Index].bShown = Keep[Index] && Header.Expander->IsExpanded();
            }
            FString Text;
            if (bFiltering)
            {
                Text = MatchCount == 0   ? FARO_TEXT("Editor", "DetNinguna", "Ninguna propiedad coincide.").ToString()
                       : MatchCount == 1 ? FARO_TEXT("Editor", "DetUna", "1 propiedad.").ToString()
                                         : FormatText(FARO_TEXT("Editor", "DetVarias", "{} propiedades."), MatchCount);
            }
            SetWindowTextW(Count, Text.ToWide().c_str());

            // Nunca se oculta el control con el foco: antes pasa a la cabecera de su categoría (si está
            // plegada) o al cuadro de búsqueda (si la categoría entera desaparece).
            if (Focused != INDEX_NONE && !RowUis[static_cast<size_t>(Focused)].bShown)
            {
                SetFocus(static_cast<HWND>(Headers[static_cast<size_t>(GetRow(Focused).Category)].Expander->GetHandle()));
            }
            for (const FHeaderUi& Header : Headers)
            {
                if (!Header.bShown && Header.Expander->GetHandle() == GetFocus())
                {
                    SetFocus(Search);
                    break;
                }
            }
            LayoutRows();
        }

        void FDetailsPanel::AnnounceCount()
        {
            FString Text = FString::FromWide(GetText(Count));
            if (Text.IsEmpty())
            {
                Text = FARO_TEXT("Editor", "DetTodas", "Todas las propiedades.").ToString();
            }
            Context.Announce({.Text = Text,
                              .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                              .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                              .ActivityId = "Faro.Detalles.Filtro",
                              .bRecord = false});
        }

        void FDetailsPanel::SetCollapsed(size_t Category, bool bCollapse)
        {
            std::unordered_set<std::string>& Active = IsFiltering() ? FilterCollapsed : Collapsed;
            const std::string Key = Model.GetCategories()[Category].Key.ToStdString();
            if (bCollapse)
            {
                // Si el foco está en una fila que se va a ocultar, pasa a la cabecera.
                const int32 Focused = RowOf(GetFocus());
                if (Focused != INDEX_NONE && GetRow(Focused).Category == static_cast<int32>(Category))
                {
                    SetFocus(static_cast<HWND>(Headers[Category].Expander->GetHandle()));
                }
                Active.insert(Key);
            }
            else
            {
                Active.erase(Key);
            }
            ApplyFilter();
        }

        void FDetailsPanel::FocusHeader(int32 Direction)
        {
            // Posición de partida: la cabecera con el foco o la de la fila en que se está.
            HWND Focus = GetFocus();
            int32 Start = Direction > 0 ? -1 : static_cast<int32>(Headers.size());
            const int32 Row = RowOf(Focus);
            if (Row != INDEX_NONE)
            {
                // Desde una fila, "anterior" es la cabecera de su propia categoría.
                Start = GetRow(Row).Category + (Direction < 0 ? 1 : 0);
            }
            else if (Focus != nullptr && GetParent(Focus) == Scroll)
            {
                Start = GetDlgCtrlID(Focus) - IdHeaderBase;
            }
            for (int32 Index = Start + Direction; Index >= 0 && Index < static_cast<int32>(Headers.size()); Index += Direction)
            {
                if (Headers[static_cast<size_t>(Index)].bShown)
                {
                    SetFocus(static_cast<HWND>(Headers[static_cast<size_t>(Index)].Expander->GetHandle()));
                    return;
                }
            }
            Context.SetStatus(FARO_TEXT("Editor", "DetSinMasCategorias", "No hay más categorías.").ToString(), true);
        }

        // --- Distribución ---------------------------------------------------------------------------------------

        void FDetailsPanel::LayoutRows()
        {
            if (Scroll == nullptr)
            {
                return;
            }
            RECT Client = {};
            GetClientRect(Scroll, &Client);
            const int Line = GetLineHeight();
            const int Frame = Theme::GetFocusThickness(Scroll) + 1; // hueco para el marco de foco
            const int Width = std::max(0, static_cast<int>(Client.right) - 2 * Frame);
            // Con poco ancho (panel estrecho o letra grande), la etiqueta va encima de su campo.
            // También si algún nombre no cabe: lo que se cortaría es el final, que distingue X de Y.
            int LongestLabel = 0;
            for (const FRowUi& Ui : RowUis)
            {
                LongestLabel = std::max(LongestLabel, Ui.Label != nullptr ? TextWidth(Ui.Label) : 0);
            }
            const bool bStacked = Width < Line * 14 || LongestLabel + Line > Width * 45 / 100; // Line: hueco para "* "
            const int LabelWidth = bStacked ? Width : Width * 45 / 100;
            const int SpinnerWidth = GetSystemMetricsForDpi(SM_CXVSCROLL, GetDpiForWindow(Scroll));

            int Y = 0;
            for (size_t Category = 0, Index = 0; Category < Headers.size(); ++Category)
            {
                FHeaderUi& Header = Headers[Category];
                const int HeaderHeight = Line + 2 * Frame;
                Header.Area = {Y, HeaderHeight};
                Y += Header.bShown ? HeaderHeight + Frame : 0;
                for (; Index < RowUis.size() && Model.GetRows()[Index].Category == static_cast<int32>(Category); ++Index)
                {
                    FRowUi& Ui = RowUis[Index];
                    const bool bTwoLines = bStacked && Ui.Label != nullptr;
                    Ui.Area = {Y, (bTwoLines ? 2 * Line + Frame : Line) + 2 * Frame};
                    Y += Ui.bShown ? Ui.Area.Height : 0;
                }
            }
            ContentHeight = Y;
            ScrollPosition = std::clamp(ScrollPosition, 0, std::max(0, ContentHeight - static_cast<int>(Client.bottom)));
            SCROLLINFO Info = {};
            Info.cbSize = sizeof(Info);
            // Siempre visible: si apareciera y desapareciera, cambiaría el ancho de los campos.
            Info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
            Info.nMax = std::max(0, ContentHeight - 1);
            Info.nPage = static_cast<UINT>(Client.bottom);
            Info.nPos = ScrollPosition;
            SetScrollInfo(Scroll, SB_VERT, &Info, TRUE);

            const auto Place = [this](HWND Control, bool bShow, int X, int Top, int W, int H) {
                if (Control != nullptr)
                {
                    SetWindowPos(Control, nullptr, X, Top - ScrollPosition, std::max(0, W), H,
                                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | (bShow ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
                }
            };
            for (const FHeaderUi& Header : Headers)
            {
                Place(static_cast<HWND>(Header.Expander->GetHandle()), Header.bShown, 0, Header.Area.Top, Client.right, Header.Area.Height);
            }
            for (size_t Index = 0; Index < RowUis.size(); ++Index)
            {
                FRowUi& Ui = RowUis[Index];
                const FDetailsRow& Row = Model.GetRows()[Index];
                const int Top = Ui.Area.Top + Frame;
                Ui.Swatch = {};
                if (Ui.Label == nullptr)
                {
                    Place(Ui.Editor, Ui.bShown, Frame, Top, Width, Line);
                    continue;
                }
                Place(Ui.Label, Ui.bShown, Frame, Top, LabelWidth - Px(4.0f), Line);
                const int FieldTop = bStacked ? Top + Line + Frame : Top; // el marco de foco cabe bajo la etiqueta
                int X = bStacked ? Frame : Frame + LabelWidth;
                int Right = Frame + Width;
                if (Ui.Spinner != nullptr)
                {
                    Right -= SpinnerWidth;
                    Place(Ui.Spinner, Ui.bShown, Right, FieldTop, SpinnerWidth, Line);
                }
                for (HWND Button : {Ui.SecondButton, Ui.Button})
                {
                    if (Button != nullptr)
                    {
                        const int ButtonWidth = TextWidth(Button) + Px(20.0f);
                        Right -= ButtonWidth;
                        Place(Button, Ui.bShown, Right, FieldTop, ButtonWidth, Line);
                        Right -= 2 * Frame;
                    }
                }
                if (Row.Editor == EDetailsEditor::Color)
                {
                    Ui.Swatch = {X, FieldTop, X + Line, FieldTop + Line};
                    X += Line + 2 * Frame;
                }
                // El alto de un cuadro combinado incluye su lista desplegada.
                const bool bCombo = Row.Editor == EDetailsEditor::Choice && !Row.bReadOnly;
                Place(Ui.Editor, Ui.bShown, X, FieldTop, Right - X, bCombo ? Line * 10 : Line);
            }
            InvalidateRect(Scroll, nullptr, TRUE);
        }

        void FDetailsPanel::ScrollTo(int Position)
        {
            RECT Client = {};
            GetClientRect(Scroll, &Client);
            const int NewPosition = std::clamp(Position, 0, std::max(0, ContentHeight - static_cast<int>(Client.bottom)));
            const int Delta = ScrollPosition - NewPosition;
            if (Delta == 0)
            {
                return;
            }
            ScrollPosition = NewPosition;
            SetScrollPos(Scroll, SB_VERT, NewPosition, TRUE);
            ScrollWindowEx(Scroll, 0, Delta, nullptr, nullptr, nullptr, nullptr, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
        }

        void FDetailsPanel::EnsureVisible(const FArea& Area)
        {
            RECT Client = {};
            GetClientRect(Scroll, &Client);
            if (Area.Top < ScrollPosition)
            {
                ScrollTo(Area.Top);
            }
            else if (Area.Top + Area.Height > ScrollPosition + Client.bottom)
            {
                ScrollTo(Area.Top + Area.Height - Client.bottom);
            }
        }

        void FDetailsPanel::PaintHeader(const AccessibilityKit::FExpanderPaint& Paint, const FString& Text) const
        {
            HDC Dc = static_cast<HDC>(Paint.Dc);
            RECT Client = {0, 0, Paint.Width, Paint.Height};
            FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Face));
            const RECT Underline = {0, Client.bottom - 1, Client.right, Client.bottom};
            FillRect(Dc, &Underline, Theme::GetBrush(EThemeColor::Border));

            // Triángulo: hacia abajo si está desplegada, a la derecha si está plegada.
            const int Frame = Theme::GetFocusThickness(Scroll) + 1;
            const int Half = std::max(3, Px(4.0f));
            const int CenterX = Frame + Half + Px(2.0f);
            const int CenterY = Paint.Height / 2;
            const POINT Down[3] = {{CenterX - Half, CenterY - Half / 2}, {CenterX + Half, CenterY - Half / 2}, {CenterX, CenterY + Half}};
            const POINT Side[3] = {{CenterX - Half / 2, CenterY - Half}, {CenterX - Half / 2, CenterY + Half}, {CenterX + Half, CenterY}};
            HGDIOBJ OldBrush = SelectObject(Dc, Theme::GetBrush(EThemeColor::FaceText));
            HGDIOBJ OldPen = SelectObject(Dc, GetStockObject(NULL_PEN));
            Polygon(Dc, Paint.bExpanded ? Down : Side, 3);
            SelectObject(Dc, OldPen);
            SelectObject(Dc, OldBrush);

            HGDIOBJ OldFont = SelectObject(Dc, Context.Font);
            SetBkMode(Dc, TRANSPARENT);
            SetTextColor(Dc, Theme::GetColor(EThemeColor::FaceText));
            RECT TextRect = {CenterX + Half + Px(6.0f), 0, Client.right - Frame, Client.bottom};
            const std::wstring Wide = Text.ToWide();
            DrawTextW(Dc, Wide.c_str(), -1, &TextRect, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(Dc, OldFont);
            if (Paint.bFocused)
            {
                Theme::DrawFocusFrame(Dc, Client, Theme::GetFocusThickness(Scroll));
            }
            else if (Paint.bHot)
            {
                Theme::DrawFocusFrame(Dc, Client, 1, EThemeColor::Border);
            }
        }

        void FDetailsPanel::PaintScroll()
        {
            PAINTSTRUCT Paint;
            HDC Dc = BeginPaint(Scroll, &Paint);
            RECT Client = {};
            GetClientRect(Scroll, &Client);
            FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Face));
            for (size_t Index = 0; Index < RowUis.size(); ++Index)
            {
                const FRowUi& Ui = RowUis[Index];
                if (!Ui.bShown || IsRectEmpty(&Ui.Swatch))
                {
                    continue;
                }
                RECT Swatch = Ui.Swatch;
                OffsetRect(&Swatch, 0, -ScrollPosition);
                // Con colores distintos la muestra queda vacía: enseñar el de uno solo engañaría.
                if (const FDetailsRow& Row = Model.GetRows()[Index]; !Model.IsMixed(Row))
                {
                    const FColor Srgb = Model.GetColor(Row).ToFColor(true);
                    HBRUSH Brush = CreateSolidBrush(RGB(Srgb.R, Srgb.G, Srgb.B));
                    FillRect(Dc, &Swatch, Brush);
                    DeleteObject(Brush);
                }
                FrameRect(Dc, &Swatch, Theme::GetBrush(EThemeColor::FaceText));
            }
            // Un cuadro de edición solo enseña el foco con el cursor, que apenas se ve: se le pone
            // alrededor el marco de foco de las preferencias (las cabeceras dibujan el suyo).
            HWND Focus = GetFocus();
            if (RowOf(Focus) != INDEX_NONE)
            {
                RECT Rect = {};
                GetWindowRect(Focus, &Rect);
                if (HWND Spinner = RowUis[static_cast<size_t>(RowOf(Focus))].Spinner; Spinner != nullptr)
                {
                    // Pegado al cuadro: el marco rodea los dos o quedaría tapado por un lado.
                    RECT SpinnerRect = {};
                    GetWindowRect(Spinner, &SpinnerRect);
                    UnionRect(&Rect, &Rect, &SpinnerRect);
                }
                MapWindowPoints(nullptr, Scroll, reinterpret_cast<POINT*>(&Rect), 2);
                const int Thickness = Theme::GetFocusThickness(Scroll);
                InflateRect(&Rect, Thickness, Thickness);
                Theme::DrawFocusFrame(Dc, Rect, Thickness);
            }
            EndPaint(Scroll, &Paint);
        }

        // --- Mensajes -----------------------------------------------------------------------------------------

        LRESULT FDetailsPanel::HandleScrollMessage(UINT Message, WPARAM WParam, LPARAM LParam)
        {
            const auto RowAt = [this](int ClientY) {
                for (size_t Index = 0; Index < RowUis.size(); ++Index)
                {
                    const FArea& Area = RowUis[Index].Area;
                    const int Content = ClientY + ScrollPosition;
                    if (RowUis[Index].bShown && Content >= Area.Top && Content < Area.Top + Area.Height)
                    {
                        return static_cast<int32>(Index);
                    }
                }
                return static_cast<int32>(INDEX_NONE);
            };
            const auto FocusRow = [this](int32 Row) {
                const FRowUi& Ui = GetUi(Row);
                SetFocus(Ui.Editor != nullptr ? Ui.Editor : Ui.Button);
                CurrentRow = Row;
            };
            switch (Message)
            {
            case WM_COMMAND:
            {
                const int32 Row = RowOf(reinterpret_cast<HWND>(LParam));
                if (bIgnoreNotifications || Row == INDEX_NONE)
                {
                    return 0;
                }
                const int Part = (LOWORD(WParam) - IdRowBase) % IdsPerRow;
                const int Code = HIWORD(WParam);
                const FDetailsRow& Data = GetRow(Row);
                if (UsesTextBox(Data) && Part == PartEditor)
                {
                    if (Code == EN_KILLFOCUS)
                    {
                        Commit(Row, false);
                    }
                }
                else if (Data.Editor == EDetailsEditor::Checkbox && Code == BN_CLICKED)
                {
                    // El lector ya dice el estado nuevo de la casilla.
                    const bool bChecked = Data.Others.empty() ? SendMessageW(GetUi(Row).Editor, BM_GETCHECK, 0, 0) == BST_CHECKED
                                                              : Model.IsMixed(Data) || !Model.GetBool(Data);
                    const FDetailsEditResult Result = Record(Data, [&] { return Model.SetBool(Data, bChecked); });
                    ReportResult(Result, false);
                    if (!Result.bSuccess)
                    {
                        RefreshRow(Row, true); // la casilla vuelve a decir la verdad
                    }
                }
                else if (Data.Editor == EDetailsEditor::Choice && (Code == CBN_SELCHANGE || Code == CBN_CLOSEUP))
                {
                    auto Choice = static_cast<int32>(SendMessageW(GetUi(Row).Editor, CB_GETCURSEL, 0, 0));
                    if (Choice >= static_cast<int32>(Model.GetChoiceNames(Data).size()))
                    {
                        Choice = INDEX_NONE; // «Valores múltiples» no cambia nada
                    }
                    if (Choice != Model.GetChoice(Data))
                    {
                        const FDetailsEditResult Result = Record(Data, [&] { return Model.SetChoice(Data, Choice); });
                        ReportResult(Result, false);
                        if (!Result.bSuccess)
                        {
                            RefreshRow(Row, true);
                        }
                    }
                    if (Code == CBN_CLOSEUP)
                    {
                        ShowChoice(Row); // desplegada no se tocó
                    }
                }
                else if (Part >= PartButton && Code == BN_CLICKED)
                {
                    OnRowButton(Row, Part);
                }
                return 0;
            }
            case WM_NOTIFY:
            {
                const NMHDR* const Header = reinterpret_cast<const NMHDR*>(LParam);
                const int32 Row = RowOf(Header->hwndFrom);
                if (Header->code == UDN_DELTAPOS && Row != INDEX_NONE)
                {
                    const int Delta = reinterpret_cast<const NMUPDOWN*>(LParam)->iDelta;
                    if (GetFocus() != GetUi(Row).Editor)
                    {
                        SetFocus(GetUi(Row).Editor);
                    }
                    Step(Row, (Delta > 0 ? 1.0 : -1.0) * (GetKeyState(VK_CONTROL) < 0 ? 0.1 : 1.0));
                    return TRUE; // la posición interna del control no cambia
                }
                return 0;
            }
            case WM_VSCROLL:
            {
                RECT Client = {};
                GetClientRect(Scroll, &Client);
                const int Line = GetLineHeight();
                switch (LOWORD(WParam))
                {
                case SB_LINEUP: ScrollTo(ScrollPosition - Line); break;
                case SB_LINEDOWN: ScrollTo(ScrollPosition + Line); break;
                case SB_PAGEUP: ScrollTo(ScrollPosition - Client.bottom + Line); break;
                case SB_PAGEDOWN: ScrollTo(ScrollPosition + Client.bottom - Line); break;
                case SB_TOP: ScrollTo(0); break;
                case SB_BOTTOM: ScrollTo(ContentHeight); break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION:
                {
                    SCROLLINFO Info = {};
                    Info.cbSize = sizeof(Info);
                    Info.fMask = SIF_TRACKPOS; // HIWORD(WParam) solo tiene 16 bits
                    GetScrollInfo(Scroll, SB_VERT, &Info);
                    ScrollTo(Info.nTrackPos);
                    break;
                }
                default:
                    break;
                }
                return 0;
            }
            case WM_MOUSEWHEEL:
            {
                UINT Lines = 3;
                SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &Lines, 0);
                Lines = std::min(Lines, 10u); // "una pantalla" es UINT_MAX
                ScrollTo(ScrollPosition - GET_WHEEL_DELTA_WPARAM(WParam) * static_cast<int>(Lines) * GetLineHeight() / WHEEL_DELTA);
                return 0;
            }
            case WM_LBUTTONDOWN:
            {
                // Clic en la etiqueta (o en el hueco) de una fila: lleva a su campo.
                if (const int32 Row = RowAt(GET_Y_LPARAM(LParam)); Row != INDEX_NONE)
                {
                    FocusRow(Row);
                }
                return 0;
            }
            case WM_CONTEXTMENU:
            {
                // Clic derecho sobre una fila: el menú (Restablecer valor…) actúa sobre ella.
                POINT Point = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                if (Point.x != -1 || Point.y != -1)
                {
                    ScreenToClient(Scroll, &Point);
                    if (const int32 Row = RowAt(Point.y); Row != INDEX_NONE)
                    {
                        FocusRow(Row);
                    }
                }
                break; // DefWindowProc lo sube al panel y de ahí a la ventana principal
            }
            case WM_CTLCOLORSTATIC:
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX:
            case WM_CTLCOLORBTN:
                return Theme::HandleCtlColor(Message, reinterpret_cast<HDC>(WParam), reinterpret_cast<HWND>(LParam));
            case WM_ERASEBKGND:
                return 1; // WM_PAINT pinta todo el fondo
            case WM_PAINT:
                PaintScroll();
                return 0;
            case WM_NCDESTROY:
            {
                HWND Window = Scroll;
                SetWindowLongPtrW(Window, GWLP_USERDATA, 0);
                Scroll = nullptr;
                return DefWindowProcW(Window, Message, WParam, LParam);
            }
            default:
                break;
            }
            return DefWindowProcW(Scroll, Message, WParam, LParam);
        }

        bool FDetailsPanel::HandleRowControlMessage(HWND Control, UINT Message, WPARAM WParam, LPARAM LParam, LRESULT& OutResult)
        {
            const int32 Row = RowOf(Control);
            if (Row == INDEX_NONE || bIgnoreNotifications)
            {
                return false;
            }
            const int Part = (GetDlgCtrlID(Control) - IdRowBase) % IdsPerRow;
            const FDetailsRow& Data = GetRow(Row);
            const bool bTextBox = Part == PartEditor && UsesTextBox(Data);
            if (Message == WM_MOUSEWHEEL)
            {
                // La rueda desplaza el panel: cambiar sin querer un valor al pasar por encima sería
                // fácil y difícil de notar. Con la lista desplegada, es de la lista.
                if (Data.Editor == EDetailsEditor::Choice && SendMessageW(Control, CB_GETDROPPEDSTATE, 0, 0) != 0)
                {
                    return false;
                }
                OutResult = SendMessageW(Scroll, Message, WParam, LParam);
                return true;
            }
            if (Message == WM_CONTEXTMENU && bTextBox)
            {
                // El cuadro sacaría el menú de Windows; el de Detalles lleva también cortar, copiar y pegar.
                OutResult = SendMessageW(Scroll, Message, WParam, LParam);
                return true;
            }
            if (Message == WM_CHAR && WParam == VK_RETURN)
            {
                return true; // ya se atendió en WM_KEYDOWN; el cuadro pitaría
            }
            if (Message != WM_KEYDOWN)
            {
                return false;
            }
            if (WParam == VK_RETURN)
            {
                const bool bRepeat = (LParam & (1 << 30)) != 0;
                if (bTextBox && !Data.bReadOnly)
                {
                    Commit(Row, true);
                    return true;
                }
                if (Part >= PartButton)
                {
                    if (!bRepeat)
                    {
                        PostMessageW(Control, BM_CLICK, 0, 0);
                    }
                    return true;
                }
                return false;
            }
            if (bTextBox && !Data.bReadOnly && Data.Editor == EDetailsEditor::Number)
            {
                const double Scale = GetKeyState(VK_CONTROL) < 0 ? 0.1 : 1.0;
                switch (WParam)
                {
                case VK_UP: Step(Row, Scale); return true;
                case VK_DOWN: Step(Row, -Scale); return true;
                case VK_PRIOR: Step(Row, 10.0); return true;
                case VK_NEXT: Step(Row, -10.0); return true;
                default: break;
                }
            }
            return false;
        }

        // --- Órdenes ------------------------------------------------------------------------------------------

        bool FDetailsPanel::CanAct(EDetailsAction Action) const
        {
            if (!HasTarget())
            {
                return false;
            }
            if (Action == EDetailsAction::ResetValue)
            {
                return CurrentRow != INDEX_NONE && static_cast<size_t>(CurrentRow) < RowUis.size() && !GetRow(CurrentRow).bReadOnly &&
                       Model.IsModified(GetRow(CurrentRow));
            }
            if (Action == EDetailsAction::CutText || Action == EDetailsAction::CopyText || Action == EDetailsAction::PasteText)
            {
                return CurrentRow != INDEX_NONE && static_cast<size_t>(CurrentRow) < RowUis.size() && UsesTextBox(GetRow(CurrentRow)) &&
                       (Action == EDetailsAction::CopyText || !GetRow(CurrentRow).bReadOnly);
            }
            return true;
        }

        void FDetailsPanel::OnAction(EDetailsAction Action)
        {
            if (!CanAct(Action))
            {
                return;
            }
            switch (Action)
            {
            case EDetailsAction::Search:
                SetFocus(Search);
                SendMessageW(Search, EM_SETSEL, 0, -1);
                break;
            case EDetailsAction::ToggleOnlyModified:
                SendMessageW(OnlyModified, BM_SETCHECK, IsOnlyModified() ? BST_UNCHECKED : BST_CHECKED, 0);
                OnOnlyModifiedChanged();
                break;
            case EDetailsAction::ResetValue:
            {
                const int32 Row = CurrentRow;
                if (IsDirty(Row))
                {
                    RestoreText(Row); // lo escrito sin aplicar se descarta: se ha pedido el de serie
                }
                ReportResult(Record(GetRow(Row), [&] { return Model.ResetToDefault(GetRow(Row)); }), true);
                break;
            }
            case EDetailsAction::CutText:
            case EDetailsAction::CopyText:
            case EDetailsAction::PasteText:
            {
                HWND Editor = GetUi(CurrentRow).Editor;
                if (GetFocus() != Editor)
                {
                    SetFocus(Editor);
                }
                SendMessageW(Editor, Action == EDetailsAction::CutText ? WM_CUT : Action == EDetailsAction::CopyText ? WM_COPY : WM_PASTE, 0, 0);
                break;
            }
            case EDetailsAction::NextCategory:
                FocusHeader(1);
                break;
            case EDetailsAction::PreviousCategory:
                FocusHeader(-1);
                break;
            case EDetailsAction::CollapseAll:
            case EDetailsAction::ExpandAll:
            {
                const bool bCollapse = Action == EDetailsAction::CollapseAll;
                const int32 Focused = RowOf(GetFocus());
                if (bCollapse && Focused != INDEX_NONE)
                {
                    SetFocus(static_cast<HWND>(Headers[static_cast<size_t>(GetRow(Focused).Category)].Expander->GetHandle()));
                }
                std::unordered_set<std::string>& Active = IsFiltering() ? FilterCollapsed : Collapsed;
                Active.clear();
                if (bCollapse)
                {
                    for (const FDetailsCategory& Category : Model.GetCategories())
                    {
                        Active.insert(Category.Key.ToStdString());
                    }
                }
                ApplyFilter();
                Context.SetStatus((bCollapse ? FARO_TEXT("Editor", "DetPlegadas", "Todas las categorías plegadas.")
                                             : FARO_TEXT("Editor", "DetDesplegadas", "Todas las categorías desplegadas."))
                                      .ToString(),
                                  true);
                break;
            }
            }
        }
    }

    std::unique_ptr<FEditorPanel> CreateDetailsPanel(FEditorContext& Context)
    {
        return std::make_unique<FDetailsPanel>(EEditorPanelId::Details, Context);
    }
}
