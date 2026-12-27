// ProfilerPanel.cpp — panel Rendimiento: cuánto tarda cada sistema, en tabla, en gráfica y con palabras (etapa 15A).
//
// Tres vistas de lo mismo: un resumen que empieza por la conclusión, una tabla nativa ordenable y una gráfica de barras
// que se recorre con las flechas. Ninguna tiene datos que falten en las otras.
//
// ACCESIBILIDAD: las cifras cambian sin parar, y un lector dice cada cambio de lo que tiene el foco. Por eso, mientras se
// recorre el resumen, la tabla o la gráfica, se quedan quietas (y se dice en pantalla); F5 las pone al día cuando se
// quiera. Con el foco en cualquier otro sitio se actualizan solas una vez por segundo.
#include <windows.h>

#include <windowsx.h>

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <utility>

#include "AccessibleControls.h"
#include "AccessibleScene.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorTheme.h"
#include "Profiling/ProfilerModel.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int IdSummary = 1200;
        constexpr int IdTable = 1201;
        constexpr int IdGraph = 1202;
        constexpr int IdFirstButton = 1210;
        constexpr double RefreshSeconds = 1.0;
        constexpr wchar_t GraphClassName[] = L"FaroProfilerGraph";

        // El marco de foco lo pinta el panel, alrededor del control.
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

        // Un cuadro de varias líneas se quedaría con el tabulador: sería una trampa de foco.
        LRESULT CALLBACK SummaryProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR)
        {
            if (Message == WM_GETDLGCODE)
            {
                return DLGC_WANTARROWS | DLGC_WANTCHARS;
            }
            if (Message == WM_NCDESTROY)
            {
                RemoveWindowSubclass(Window, SummaryProc, SubclassId);
            }
            return DefSubclassProc(Window, Message, WParam, LParam);
        }

        class FProfilerPanel final : public FEditorPanel, public AccessibilityKit::ISceneItemSource
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FProfilerPanel() override
            {
                Context.ProfilerAction = nullptr;
                Context.IsProfilerChecked = nullptr;
                for (HWND Read : {Summary, Table})
                {
                    if (Read != nullptr && IsWindow(Read))
                    {
                        RemoveWindowSubclass(Read, ReadProc, 3);
                    }
                }
                FProfiler::Get().SetEnabled(false);
                // La ventana sobrevive a esta parte del objeto (la destruye la clase base).
                if (Graph != nullptr && IsWindow(Graph))
                {
                    SetWindowLongPtrW(Graph, GWLP_USERDATA, 0);
                }
            }

            DWORD Tick(double DeltaSeconds) override
            {
                SinceRefresh += DeltaSeconds;
                if (GetFocus() != nullptr && !IsBeingRead())
                {
                    bHeld = false; // se ha ido a otro control del editor; con otro programa delante no hay foco, y se conserva
                }
                if (!IsWindowVisible(Hwnd) || IsBeingRead() || FProfiler::Get().GetRevision() == ShownRevision)
                {
                    return INFINITE; // nada nuevo: no se despierta al editor para esto
                }
                if (SinceRefresh < RefreshSeconds)
                {
                    return static_cast<DWORD>((RefreshSeconds - SinceRefresh) * 1000.0) + 1;
                }
                Refresh();
                return INFINITE;
            }

            void ApplyFont() override
            {
                FEditorPanel::ApplyFont();
                SizeColumns();
            }

        protected:
            void OnCreate() override
            {
                StateLabel = CreateLabel(FString());
                const FString SummaryName = FARO_TEXT("Rendimiento", "Resumen", "Resumen del rendimiento").ToString();
                Summary = CreateChild(L"EDIT", WS_TABSTOP | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, IdSummary, SummaryName);
                AccessibilityKit::SetContextHelp(Summary, FARO_TEXT("Rendimiento", "ResumenAyuda",
                                                                    "Dice si se llega a 60 fotogramas por segundo y qué ocupa más. Es de solo lectura: se recorre con las flechas.")
                                                              .ToString());
                SetWindowSubclass(Summary, FocusFrameProc, 1, 0);
                SetWindowSubclass(Summary, SummaryProc, 2, 0);
                SetWindowSubclass(Summary, ReadProc, 3, reinterpret_cast<DWORD_PTR>(this));

                Table = CreateChild(WC_LISTVIEWW, WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL, 0, IdTable,
                                    FARO_TEXT("Rendimiento", "Tabla", "Tiempo de cada sistema").ToString());
                AccessibilityKit::SetContextHelp(Table, FARO_TEXT("Rendimiento", "TablaAyuda",
                                                                  "Una fila por sistema: media, máximo y último, en milisegundos, y qué parte del total es. No cambia mientras la recorres; F5 la pone al día. "
                                                                  "Se ordena pulsando la cabecera de una columna o con el menú Herramientas, Rendimiento.")
                                                            .ToString());
                SetWindowSubclass(Table, FocusFrameProc, 1, 0);
                SetWindowSubclass(Table, ReadProc, 3, reinterpret_cast<DWORD_PTR>(this));
                SendMessageW(Table, LVM_SETEXTENDEDLISTVIEWSTYLE, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
                for (int Column = 0; Column < FProfilerModel::ColumnCount; ++Column)
                {
                    std::wstring Title = FProfilerModel::GetColumnTitle(Column).ToWide();
                    LVCOLUMNW Info = {};
                    Info.mask = LVCF_TEXT | LVCF_SUBITEM | LVCF_FMT;
                    Info.fmt = Column < 2 ? LVCFMT_LEFT : LVCFMT_RIGHT;
                    Info.pszText = Title.data();
                    Info.iSubItem = Column;
                    SendMessageW(Table, LVM_INSERTCOLUMNW, static_cast<WPARAM>(Column), reinterpret_cast<LPARAM>(&Info));
                }

                CreateGraph();
                struct FButton
                {
                    FText Label;
                    FText Help;
                    EProfilerAction Action;
                };
                const FButton Items[] = {
                    {FARO_TEXT("Rendimiento", "BotonActualizar", "Actualizar"), FARO_TEXT("Rendimiento", "DescActualizar", "Pone al día la tabla, la gráfica y el resumen, y lee el resumen."),
                     EProfilerAction::Refresh},
                    {FARO_TEXT("Rendimiento", "BotonPausar", "Pausar las medidas"), FARO_TEXT("Rendimiento", "DescPausar", "Deja de medir, para mirar con calma lo último, o vuelve a medir."),
                     EProfilerAction::Pause},
                    {FARO_TEXT("Rendimiento", "BotonReiniciar", "Empezar de cero"), FARO_TEXT("Rendimiento", "DescReiniciar", "Olvida lo medido hasta ahora."), EProfilerAction::Reset},
                    {FARO_TEXT("Rendimiento", "BotonCopiar", "Copiar el informe"), FARO_TEXT("Rendimiento", "DescCopiar", "Copia el resumen y la tabla al portapapeles, como texto."),
                     EProfilerAction::Copy},
                };
                for (const FButton& Item : Items)
                {
                    // La pausa es un estado: como botón de alternar, el lector dice si está pulsado.
                    const DWORD Style = Item.Action == EProfilerAction::Pause ? BS_CHECKBOX | BS_PUSHLIKE : BS_PUSHBUTTON;
                    HWND Button = CreateChild(L"BUTTON", WS_TABSTOP | Style, 0, IdFirstButton + static_cast<int>(Buttons.size()), FString(), Item.Label.ToString());
                    AccessibilityKit::SetContextHelp(Button, Item.Help.ToString());
                    SetWindowSubclass(Button, FocusFrameProc, 1, 0);
                    Buttons.push_back({Button, Item.Action});
                }
                RememberFocus(Table);

                Context.ProfilerAction = [this](EProfilerAction Action) { Act(Action); };
                Context.IsProfilerChecked = [this](EProfilerAction Action)
                {
                    return Action == EProfilerAction::Pause         ? !FProfiler::Get().IsEnabled()
                           : Action == EProfilerAction::SortSystem  ? Model.GetSort() == EProfilerSort::System
                           : Action == EProfilerAction::SortAverage ? Model.GetSort() == EProfilerSort::Average
                           : Action == EProfilerAction::SortMaximum ? Model.GetSort() == EProfilerSort::Maximum
                                                                    : false;
                };
                FProfiler::Get().SetEnabled(true);
                Refresh();
                SizeColumns();
            }

            // Con poca altura (la zona inferior, letra grande) no cabe todo: el panel se desplaza en vez de aplastar la gráfica.
            void OnLayout(const RECT& Inner) override
            {
                if (std::exchange(bInLayout, true))
                {
                    return; // poner o quitar la barra cambia el tamaño y vuelve a llamar
                }
                RECT Area = Inner;
                RECT Before = {};
                GetClientRect(Hwnd, &Before);
                // Dos veces: con la barra queda menos ancho, y pueden hacer falta más filas de botones.
                for (int Pass = 0; Pass < 2; ++Pass)
                {
                    const int Available = static_cast<int>(Area.bottom - Area.top);
                    const int Needed = std::max(Available, Arrange(Area, 0, false));
                    ScrollRange = Needed - Available;
                    ScrollPosition = std::clamp(ScrollPosition, 0, ScrollRange);
                    SCROLLINFO Info = {};
                    Info.cbSize = sizeof(Info);
                    Info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
                    Info.nMax = std::max(0, Needed - 1);
                    Info.nPage = static_cast<UINT>(Available);
                    Info.nPos = ScrollPosition;
                    SetScrollInfo(Hwnd, SB_VERT, &Info, TRUE);
                    RECT After = {};
                    GetClientRect(Hwnd, &After);
                    Area.right = std::max(Area.left, Inner.right + After.right - Before.right);
                }
                Arrange(Area, ScrollPosition, true);
                bInLayout = false;
                // Con la tabla aún sin altura, Windows la deja desplazada y la fila elegida, fuera de la vista.
                if (const LRESULT Row = SendMessageW(Table, LVM_GETNEXTITEM, static_cast<WPARAM>(-1), LVNI_FOCUSED); Row >= 0)
                {
                    SendMessageW(Table, LVM_ENSUREVISIBLE, static_cast<WPARAM>(Row), FALSE);
                }
            }

            void ScrollTo(int Position)
            {
                const int Wanted = std::clamp(Position, 0, ScrollRange);
                if (std::exchange(ScrollPosition, Wanted) != Wanted)
                {
                    Relayout();
                }
            }

            // El control con el foco, siempre a la vista entero, con su marco.
            void ScrollToFocus(HWND Focused)
            {
                if (ScrollRange <= 0 || GetParent(Focused) != Hwnd)
                {
                    return;
                }
                RECT Rect = {};
                RECT Client = {};
                GetWindowRect(Focused, &Rect);
                MapWindowPoints(nullptr, Hwnd, reinterpret_cast<POINT*>(&Rect), 2);
                GetClientRect(Hwnd, &Client);
                const int Margin = 2 * Theme::GetFocusThickness(Hwnd) + Px(3.0f);
                if (Rect.top < Margin || Rect.bottom - Rect.top > Client.bottom - 2 * Margin)
                {
                    ScrollTo(ScrollPosition + static_cast<int>(Rect.top) - Margin);
                }
                else if (Rect.bottom > Client.bottom - Margin)
                {
                    ScrollTo(ScrollPosition + static_cast<int>(Rect.bottom - Client.bottom) + Margin);
                }
            }

            // Coloca los controles (bMove) y devuelve la altura que necesitan.
            int Arrange(const RECT& Inner, int Offset, bool bMove)
            {
                const int Line = GetLineHeight();
                const int Frame = Theme::GetFocusThickness(Hwnd);
                const int Gap = 2 * Frame + Px(2.0f); // cabe el marco de foco de dos controles vecinos
                const int Left = static_cast<int>(Inner.left) + Frame;
                const int Width = std::max(0, static_cast<int>(Inner.right - Inner.left) - 2 * Frame);
                const int ButtonHeight = Line + Px(4.0f);

                // Los botones, abajo, en las filas que hagan falta: con letra grande no se corta ninguno.
                std::vector<POINT> Places;
                std::vector<int> Widths;
                int X = 0;
                int Row = 0;
                for (const FPanelButton& Button : Buttons)
                {
                    const int ButtonWidth = std::min(TextWidth(GetText(Button.Window)) + Px(24.0f), Width);
                    if (X > 0 && X + ButtonWidth > Width)
                    {
                        X = 0;
                        ++Row;
                    }
                    Places.push_back({X, Row});
                    Widths.push_back(ButtonWidth);
                    X += ButtonWidth + Gap;
                }
                const int Available = static_cast<int>(Inner.bottom - Inner.top);
                const int ButtonsHeight = (Row + 1) * (ButtonHeight + Gap) - Gap + Frame;
                const int Around = Line + Frame + Gap + ButtonsHeight; // todo menos resumen, tabla y gráfica
                const bool bWide = Width > (Available - Around) * 2 && Width > Px(560.0f);
                // La gráfica: dos líneas de texto y cuatro de barras.
                const int Least = Around + (bWide ? 9 * Line + Gap : 16 * Line + 2 * Gap);
                if (!bMove)
                {
                    return Least;
                }
                const int Top = static_cast<int>(Inner.top) + Line + Frame - Offset;
                const int ButtonsTop = static_cast<int>(Inner.top) - Offset + std::max(Available, Least) - ButtonsHeight;
                MoveWindow(StateLabel, Inner.left, Inner.top - Offset, Inner.right - Inner.left, Line, TRUE);
                for (size_t Index = 0; Index < Buttons.size(); ++Index)
                {
                    MoveWindow(Buttons[Index].Window, Left + Places[Index].x, ButtonsTop + Places[Index].y * (ButtonHeight + Gap), Widths[Index], ButtonHeight, TRUE);
                }

                const int Height = std::max(0, ButtonsTop - Gap - Top);
                if (bWide)
                {
                    // Ancho y bajo, como la zona inferior: resumen y gráfica a la izquierda y la tabla, entera, a la derecha.
                    const int Half = (Width - Gap) / 2;
                    const int SummaryHeight = std::clamp(3 * Line, 0, std::max(0, (Height - Gap) / 2));
                    MoveWindow(Summary, Left, Top, Half, SummaryHeight, TRUE);
                    MoveWindow(Graph, Left, Top + SummaryHeight + Gap, Half, std::max(0, Height - SummaryHeight - Gap), TRUE);
                    MoveWindow(Table, Left + Half + Gap, Top, Width - Half - Gap, Height, TRUE);
                }
                else
                {
                    const int SummaryHeight = std::clamp(4 * Line, 0, std::max(0, (Height - 2 * Gap) / 4));
                    const int GraphHeight = std::max(0, (Height - 2 * Gap - SummaryHeight) * 2 / 5);
                    const int TableHeight = std::max(0, Height - 2 * Gap - SummaryHeight - GraphHeight);
                    MoveWindow(Summary, Left, Top, Width, SummaryHeight, TRUE);
                    MoveWindow(Table, Left, Top + SummaryHeight + Gap, Width, TableHeight, TRUE);
                    MoveWindow(Graph, Left, Top + SummaryHeight + TableHeight + 2 * Gap, Width, GraphHeight, TRUE);
                }
                // El tabulador, en el orden en que se ven.
                constexpr UINT OrderOnly = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
                SetWindowPos(bWide ? Graph : Table, Summary, 0, 0, 0, 0, OrderOnly);
                SetWindowPos(bWide ? Table : Graph, bWide ? Graph : Table, 0, 0, 0, 0, OrderOnly);
                InvalidateRect(Hwnd, nullptr, TRUE);
                return Least;
            }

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

            void RememberFocus(HWND Focused) override
            {
                FEditorPanel::RememberFocus(Focused);
                UpdateStateLabel();
                if (std::exchange(ScrolledFor, Focused) != Focused) // solo al llegar: después, la rueda manda
                {
                    ScrollToFocus(Focused);
                }
            }

            LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM LParam, bool& bHandled) override
            {
                bHandled = false;
                if (Message == WM_COMMAND && HIWORD(WParam) == BN_CLICKED)
                {
                    const int Index = LOWORD(WParam) - IdFirstButton;
                    if (Index >= 0 && Index < static_cast<int>(Buttons.size()))
                    {
                        bHandled = true;
                        Act(Buttons[static_cast<size_t>(Index)].Action);
                    }
                }
                else if (Message == WM_VSCROLL)
                {
                    bHandled = true;
                    SCROLLINFO Info = {};
                    Info.cbSize = sizeof(Info);
                    Info.fMask = SIF_TRACKPOS;
                    GetScrollInfo(Hwnd, SB_VERT, &Info);
                    RECT Client = {};
                    GetClientRect(Hwnd, &Client);
                    switch (LOWORD(WParam))
                    {
                    case SB_LINEUP: ScrollTo(ScrollPosition - GetLineHeight()); break;
                    case SB_LINEDOWN: ScrollTo(ScrollPosition + GetLineHeight()); break;
                    case SB_PAGEUP: ScrollTo(ScrollPosition - static_cast<int>(Client.bottom)); break;
                    case SB_PAGEDOWN: ScrollTo(ScrollPosition + static_cast<int>(Client.bottom)); break;
                    case SB_THUMBTRACK:
                    case SB_THUMBPOSITION: ScrollTo(Info.nTrackPos); break;
                    default: break;
                    }
                }
                else if (Message == WM_MOUSEWHEEL && ScrollRange > 0)
                {
                    bHandled = true;
                    ScrollTo(ScrollPosition - GET_WHEEL_DELTA_WPARAM(WParam) * 3 * GetLineHeight() / WHEEL_DELTA);
                }
                else if (Message == WM_NOTIFY)
                {
                    const auto* const Header = reinterpret_cast<const NMHDR*>(LParam);
                    if (Header->idFrom == IdTable && Header->code == LVN_COLUMNCLICK)
                    {
                        bHandled = true;
                        const int Column = reinterpret_cast<const NMLISTVIEW*>(LParam)->iSubItem;
                        // El porcentaje ordena igual que la media, y ordenar por el último no serviría: cambia a cada momento.
                        Act(Column < 2 ? EProfilerAction::SortSystem : Column == 3 ? EProfilerAction::SortMaximum : EProfilerAction::SortAverage);
                    }
                }
                return 0;
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Rendimiento", "Descripcion",
                                 "Cuánto tarda cada sistema del motor en cada fotograma, en la CPU y en la GPU, con un resumen, una tabla y una gráfica. "
                                 "Las cifras se quedan quietas mientras las recorres; F5 las pone al día.");
            }

        private:
            struct FPanelButton
            {
                HWND Window;
                EProfilerAction Action;
            };

            // --- Datos -----------------------------------------------------------------------------

            static LRESULT CALLBACK ReadProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR, DWORD_PTR Panel)
            {
                if (Message == WM_SETFOCUS)
                {
                    reinterpret_cast<FProfilerPanel*>(Panel)->BeginReading(reinterpret_cast<HWND>(WParam)); // antes de que el lector pregunte
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }

            // Al llegar desde fuera se ponen las cifras de ahora, y desde ahí se quedan quietas. Si no, se leerían las de la
            // última vez que el panel estuvo a la vista, o ninguna.
            void BeginReading(HWND Before)
            {
                if (!std::exchange(bHeld, true) && (Before == nullptr || GetParent(Before) != Hwnd))
                {
                    Refresh();
                }
            }

            [[nodiscard]] bool IsBeingRead() const
            {
                const HWND Focus = GetFocus();
                return Focus != nullptr && (Focus == Summary || Focus == Table || Focus == Graph);
            }

            void Refresh()
            {
                SinceRefresh = 0.0;
                ShownRevision = FProfiler::Get().GetRevision();
                Model.SetSnapshot(FProfiler::Get().TakeSnapshot());
                Show();
            }

            void Show()
            {
                if (const std::wstring Text = Model.BuildSummary().ToWide(); Text != GetText(Summary))
                {
                    SetWindowTextW(Summary, Text.c_str());
                }
                ShowTable();
                InvalidateRect(Graph, nullptr, FALSE);
                if (Scene)
                {
                    // Los tramos son siempre los mismos; solo cambia lo que dicen.
                    for (int32 Index = 0; Index < FProfilerModel::SpanCount; ++Index)
                    {
                        Scene->NotifyItemChanged(static_cast<uint64>(Index) + 1, false, false, true);
                    }
                }
                UpdateStateLabel();
            }

            // Se cambian solo las celdas distintas: vaciar la tabla haría perder el sitio.
            void ShowTable()
            {
                const TArray<FProfilerRow>& Rows = Model.GetRows();
                SendMessageW(Table, WM_SETREDRAW, FALSE, 0);
                const bool bFill = ShownCells.empty();
                ShownCells.resize(Rows.size());
                for (size_t Row = 0; Row < Rows.size(); ++Row)
                {
                    ShownCells[Row].resize(static_cast<size_t>(FProfilerModel::ColumnCount));
                    for (int Column = 0; Column < FProfilerModel::ColumnCount; ++Column)
                    {
                        std::wstring Text = Model.GetCell(Rows[Row], Column).ToWide();
                        std::wstring& Shown = ShownCells[Row][static_cast<size_t>(Column)];
                        if (!bFill && Text == Shown)
                        {
                            continue;
                        }
                        LVITEMW Item = {};
                        Item.mask = LVIF_TEXT;
                        Item.iItem = static_cast<int>(Row);
                        Item.iSubItem = Column;
                        Item.pszText = Text.data();
                        SendMessageW(Table, bFill && Column == 0 ? LVM_INSERTITEMW : LVM_SETITEMW, 0, reinterpret_cast<LPARAM>(&Item));
                        Shown = std::move(Text);
                    }
                }
                if (bFill)
                {
                    SelectRow(0);
                }
                SendMessageW(Table, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(Table, nullptr, FALSE);
            }

            void SelectRow(int Row)
            {
                LVITEMW State = {};
                State.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
                State.state = State.stateMask;
                SendMessageW(Table, LVM_SETITEMSTATE, static_cast<WPARAM>(Row), reinterpret_cast<LPARAM>(&State));
                SendMessageW(Table, LVM_ENSUREVISIBLE, static_cast<WPARAM>(Row), FALSE);
            }

            // En pantalla y no como anuncio: quien usa lector ya lo oye en la descripción del panel.
            void UpdateStateLabel()
            {
                const FText Text = !FProfiler::Get().IsEnabled() ? FARO_TEXT("Rendimiento", "EstadoPausa", "En pausa: no se mide.")
                                   : IsBeingRead()               ? FARO_TEXT("Rendimiento", "EstadoQuieto", "Cifras quietas mientras las recorres. F5: ponerlas al día.")
                                                                 : FARO_TEXT("Rendimiento", "EstadoVivo", "Se actualiza cada segundo mientras se juega o se mueve la vista 3D.");
                if (const std::wstring Wide = Text.ToString().ToWide(); Wide != GetText(StateLabel))
                {
                    SetWindowTextW(StateLabel, Wide.c_str());
                }
                if (!Buttons.empty())
                {
                    SendMessageW(Buttons[1].Window, BM_SETCHECK, FProfiler::Get().IsEnabled() ? BST_UNCHECKED : BST_CHECKED, 0);
                }
            }

            void Act(EProfilerAction Action)
            {
                // Lo ha pedido quien lo oye: se dice también con la verbosidad mínima.
                const auto Tell = [this](const FString& Text)
                {
                    Context.Announce({.Text = Text,
                                      .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .ActivityId = "Faro.Rendimiento"});
                };
                const auto Say = [&Tell](const FText& Text) { Tell(Text.ToString()); };
                switch (Action)
                {
                case EProfilerAction::Refresh:
                    Refresh();
                    Tell(Model.BuildSummary());
                    break;
                case EProfilerAction::Describe: Tell(Model.BuildSummary()); break;
                case EProfilerAction::Pause:
                {
                    const bool bMeasure = !FProfiler::Get().IsEnabled();
                    FProfiler::Get().SetEnabled(bMeasure);
                    Refresh();
                    Say(bMeasure ? FARO_TEXT("Rendimiento", "Midiendo", "Midiendo otra vez.") : FARO_TEXT("Rendimiento", "Pausado", "Medidas en pausa. Se conserva lo último."));
                    break;
                }
                case EProfilerAction::Reset:
                    FProfiler::Get().Reset();
                    Refresh();
                    Say(FARO_TEXT("Rendimiento", "Reiniciado", "Medidas borradas. Se empieza de cero."));
                    break;
                case EProfilerAction::Copy:
                    if (CopyText(Model.BuildReport().ToWide()))
                    {
                        Say(FARO_TEXT("Rendimiento", "Copiado", "Informe de rendimiento copiado."));
                    }
                    else
                    {
                        Say(FARO_TEXT("Rendimiento", "NoCopiado", "No se ha podido copiar: otro programa está usando el portapapeles. Vuelve a intentarlo."));
                    }
                    break;
                case EProfilerAction::SortSystem:
                    SetSort(EProfilerSort::System);
                    Say(FARO_TEXT("Rendimiento", "OrdenadoSistema", "Tabla en el orden del fotograma: primero la CPU y luego la GPU."));
                    break;
                case EProfilerAction::SortAverage:
                    SetSort(EProfilerSort::Average);
                    Say(FARO_TEXT("Rendimiento", "OrdenadoMedia", "Tabla ordenada por la media, de mayor a menor."));
                    break;
                case EProfilerAction::SortMaximum:
                    SetSort(EProfilerSort::Maximum);
                    Say(FARO_TEXT("Rendimiento", "OrdenadoMaximo", "Tabla ordenada por el máximo, de mayor a menor."));
                    break;
                }
            }

            void SetSort(EProfilerSort Sort)
            {
                Model.SetSort(Sort);
                ShowTable();
                SelectRow(0); // lo que más ocupa, que es lo que se busca al ordenar
                // La flecha de la cabecera, como en el Explorador.
                HWND Header = reinterpret_cast<HWND>(SendMessageW(Table, LVM_GETHEADER, 0, 0));
                for (int Column = 0; Column < FProfilerModel::ColumnCount; ++Column)
                {
                    HDITEMW Item = {};
                    Item.mask = HDI_FORMAT;
                    SendMessageW(Header, HDM_GETITEMW, static_cast<WPARAM>(Column), reinterpret_cast<LPARAM>(&Item));
                    Item.fmt &= ~(HDF_SORTDOWN | HDF_SORTUP);
                    if ((Column == 2 && Sort == EProfilerSort::Average) || (Column == 3 && Sort == EProfilerSort::Maximum))
                    {
                        Item.fmt |= HDF_SORTDOWN;
                    }
                    SendMessageW(Header, HDM_SETITEMW, static_cast<WPARAM>(Column), reinterpret_cast<LPARAM>(&Item));
                }
            }

            [[nodiscard]] bool CopyText(const std::wstring& Text) const
            {
                if (OpenClipboard(Hwnd) == FALSE)
                {
                    return false;
                }
                const size_t Bytes = (Text.size() + 1) * sizeof(wchar_t);
                HGLOBAL Memory = GlobalAlloc(GMEM_MOVEABLE, Bytes);
                bool bCopied = false;
                if (void* const Target = Memory != nullptr ? GlobalLock(Memory) : nullptr; Target != nullptr)
                {
                    std::memcpy(Target, Text.c_str(), Bytes);
                    GlobalUnlock(Memory);
                    EmptyClipboard();
                    bCopied = SetClipboardData(CF_UNICODETEXT, Memory) != nullptr; // desde aquí, la memoria es de Windows
                }
                if (!bCopied && Memory != nullptr)
                {
                    GlobalFree(Memory);
                }
                CloseClipboard();
                return bCopied;
            }

            // --- Gráfica ---------------------------------------------------------------------------

            void CreateGraph()
            {
                static const bool bRegistered = []
                {
                    WNDCLASSEXW Class = {};
                    Class.cbSize = sizeof(Class);
                    Class.style = CS_HREDRAW | CS_VREDRAW;
                    Class.lpfnWndProc = GraphProc;
                    Class.hInstance = GetModuleHandleW(nullptr);
                    Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
                    Class.lpszClassName = GraphClassName;
                    return RegisterClassExW(&Class) != 0;
                }();
                if (!bRegistered)
                {
                    return;
                }
                // Sin nombre anotado: se lo pone su proveedor UIA.
                Graph = CreateChild(GraphClassName, WS_TABSTOP | WS_BORDER, 0, IdGraph, FString());
                SetWindowLongPtrW(Graph, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
                AccessibilityKit::SetContextHelp(Graph, FARO_TEXT("Rendimiento", "GraficaAyuda",
                                                                  "Los últimos fotogramas en 24 tramos, del más antiguo al más reciente, con lo más lento de cada uno. "
                                                                  "Izquierda y derecha los recorren; Inicio y Fin van al primero y al último. Con el ratón, clic en un tramo.")
                                                            .ToString());
                Scene = std::make_unique<AccessibilityKit::FAccessibleScene>(Graph, *this);
                Scene->SetName(FARO_TEXT("Rendimiento", "Grafica", "Gráfica de los últimos fotogramas").ToString());
                Scene->SetLocalizedType(FARO_TEXT("Rendimiento", "TipoGrafica", "gráfica").ToString());
            }

            static LRESULT CALLBACK GraphProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
            {
                auto* const Panel = reinterpret_cast<FProfilerPanel*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
                LRESULT Result = 0;
                return Panel != nullptr && Panel->HandleGraphMessage(Message, WParam, LParam, Result) ? Result : DefWindowProcW(Window, Message, WParam, LParam);
            }

            bool HandleGraphMessage(UINT Message, WPARAM WParam, LPARAM LParam, LRESULT& OutResult)
            {
                intptr_t UiaResult = 0;
                if (Scene && Scene->HandleMessage(Message, WParam, LParam, UiaResult))
                {
                    OutResult = UiaResult;
                    return true;
                }
                switch (Message)
                {
                case WM_GETDLGCODE: OutResult = DLGC_WANTARROWS; return true;
                case WM_ERASEBKGND: OutResult = 1; return true;
                case WM_PAINT: PaintGraph(); return true;
                case WM_SETFOCUS:
                case WM_KILLFOCUS:
                    InvalidateRect(Hwnd, nullptr, FALSE); // su marco lo pinta el panel
                    InvalidateRect(Graph, nullptr, FALSE);
                    if (Message == WM_SETFOCUS)
                    {
                        BeginReading(reinterpret_cast<HWND>(WParam));
                    }
                    if (Message == WM_SETFOCUS && Scene)
                    {
                        Scene->NotifyFocusChanged(); // el lector va al tramo actual y no se queda en la gráfica
                    }
                    return false;
                case WM_LBUTTONDOWN:
                {
                    const int32 Hit = FindSpan(GET_X_LPARAM(LParam));
                    if (GetFocus() != Graph)
                    {
                        // Primero el tramo: al llegar el foco se lee el actual, y tiene que ser ya el pulsado.
                        CurrentSpan = Hit >= 0 ? Hit : CurrentSpan;
                        SetFocus(Graph);
                        Scene->NotifySelectionChanged();
                    }
                    else if (Hit >= 0)
                    {
                        SelectSpan(Hit);
                    }
                    return true;
                }
                case WM_KEYDOWN:
                    switch (WParam)
                    {
                    case VK_LEFT: SelectSpan(CurrentSpan - 1); return true;
                    case VK_RIGHT: SelectSpan(CurrentSpan + 1); return true;
                    case VK_HOME: SelectSpan(0); return true;
                    case VK_END: SelectSpan(FProfilerModel::SpanCount - 1); return true;
                    default: return false;
                    }
                default: return false;
                }
            }

            void SelectSpan(int32 Index)
            {
                const int32 Wanted = std::clamp(Index, 0, FProfilerModel::SpanCount - 1);
                const int32 Before = CurrentSpan;
                CurrentSpan = Wanted;
                InvalidateRect(Graph, nullptr, FALSE);
                if (Before != Wanted)
                {
                    Scene->NotifyItemChanged(static_cast<uint64>(Before) + 1, true, false);
                    Scene->NotifyItemChanged(static_cast<uint64>(Wanted) + 1, true, false);
                    Scene->NotifySelectionChanged();
                }
                // En el borde también: la tecla ha hecho algo, y se oye dónde se está.
                if (!Scene->NotifyFocusChanged() && Before != Wanted)
                {
                    Context.SetStatus(Model.DescribeSpan(Wanted), false);
                }
            }

            [[nodiscard]] static FString GetLegend()
            {
                return FormatText(FARO_TEXT("Rendimiento", "Leyenda", "CPU: barra llena. GPU: barra rayada. Línea de trazos: {} ms, 60 por segundo."), FProfilerModel::FormatMs(FProfilerModel::TargetMs));
            }

            [[nodiscard]] FString GetSpanText() const
            {
                return FormatText(FARO_TEXT("Rendimiento", "TramoElegido", "Tramo {} de {}: {}"), CurrentSpan + 1, FProfilerModel::SpanCount, Model.DescribeSpan(CurrentSpan));
            }

            // Lo que ocupa un texto en las líneas que necesite.
            [[nodiscard]] int MeasureText(const FString& Text, int Width) const
            {
                HDC Dc = GetDC(Graph);
                HGDIOBJ OldFont = SelectObject(Dc, Context.Font);
                RECT Rect = {0, 0, std::max(1, Width), 0};
                DrawTextW(Dc, Text.ToWide().c_str(), -1, &Rect, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
                SelectObject(Dc, OldFont);
                ReleaseDC(Graph, Dc);
                return static_cast<int>(Rect.bottom);
            }

            // Los textos de encima de las barras. Con poco sitio sobra la leyenda, que está también en la ayuda y en la
            // descripción del panel; lo que dice el tramo, no. El sitio del tramo es fijo: si cambiara, las barras bailarían.
            struct FGraphText
            {
                int Legend = 0;
                int Span = 0;
            };
            [[nodiscard]] FGraphText MeasureGraphText() const
            {
                RECT Client = {};
                GetClientRect(Graph, &Client);
                const int Width = static_cast<int>(Client.right) - 2 * Px(4.0f);
                const int Line = GetLineHeight();
                FGraphText Text;
                Text.Legend = MeasureText(GetLegend(), Width);
                Text.Span = std::max(MeasureText(GetSpanText(), Width), Width < 40 * Line / 2 ? 2 * Line : Line);
                if (static_cast<int>(Client.bottom) - Text.Legend - Text.Span < 4 * Line)
                {
                    Text.Legend = 0;
                }
                return Text;
            }

            // El sitio de un tramo, de arriba abajo de la zona de barras, en píxeles de la gráfica.
            [[nodiscard]] RECT GetSpanRect(int32 Index) const
            {
                RECT Client = {};
                GetClientRect(Graph, &Client);
                const int Margin = Px(4.0f);
                const int Width = std::max(0, static_cast<int>(Client.right) - 2 * Margin);
                const FGraphText Text = MeasureGraphText();
                const int Top = std::min(static_cast<int>(Client.bottom), Text.Legend + Text.Span);
                return {Margin + Width * Index / FProfilerModel::SpanCount, Top, Margin + Width * (Index + 1) / FProfilerModel::SpanCount,
                        std::max(Top, static_cast<int>(Client.bottom) - Margin)};
            }

            [[nodiscard]] int32 FindSpan(int X) const
            {
                for (int32 Index = 0; Index < FProfilerModel::SpanCount; ++Index)
                {
                    const RECT Rect = GetSpanRect(Index);
                    if (X >= Rect.left && X < Rect.right)
                    {
                        return Index;
                    }
                }
                return -1;
            }

            // CPU, barra llena; GPU, barra rayada; objetivo, línea de trazos con su cifra. Se distinguen sin ver el color.
            void PaintGraph()
            {
                PAINTSTRUCT Paint = {};
                HDC WindowDc = BeginPaint(Graph, &Paint);
                RECT Client = {};
                GetClientRect(Graph, &Client);
                HDC Dc = CreateCompatibleDC(WindowDc);
                HBITMAP Bitmap = CreateCompatibleBitmap(WindowDc, std::max(1L, Client.right), std::max(1L, Client.bottom));
                HGDIOBJ OldBitmap = SelectObject(Dc, Bitmap);
                FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Window));
                const COLORREF Ink = Theme::GetColor(EThemeColor::WindowText);
                SetBkMode(Dc, TRANSPARENT);
                SetTextColor(Dc, Ink);
                HGDIOBJ OldFont = SelectObject(Dc, Context.Font);

                const FGraphText Heights = MeasureGraphText();
                const auto Write = [&](const FString& Text, int Top, int Height)
                {
                    RECT Rect = {Px(4.0f), Top, Client.right - Px(4.0f), Top + Height};
                    DrawTextW(Dc, Text.ToWide().c_str(), -1, &Rect, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
                };
                Write(GetLegend(), 0, Heights.Legend);
                Write(GetSpanText(), Heights.Legend, Heights.Span);

                const float Scale = Model.GetScaleMs();
                HBRUSH Hatch = CreateHatchBrush(HS_BDIAGONAL, Ink);
                SetBkColor(Dc, Theme::GetColor(EThemeColor::Window));
                for (int32 Index = 0; Index < FProfilerModel::SpanCount; ++Index)
                {
                    const RECT Slot = GetSpanRect(Index);
                    const FProfilerSpan& Span = Model.GetSpans()[static_cast<size_t>(Index)];
                    const int Height = static_cast<int>(Slot.bottom - Slot.top);
                    const int Inset = std::max(1, static_cast<int>(Slot.right - Slot.left) / 8);
                    const int Middle = static_cast<int>(Slot.left + Slot.right) / 2;
                    const auto Bar = [&](int Left, int Right, float Milliseconds, HBRUSH Brush)
                    {
                        if (Milliseconds <= 0.0f || Right <= Left)
                        {
                            return;
                        }
                        const RECT Rect = {Left, Slot.bottom - std::max(1, static_cast<int>(std::lround(static_cast<float>(Height) * Milliseconds / Scale))), Right, Slot.bottom};
                        FillRect(Dc, &Rect, Brush);
                        FrameRect(Dc, &Rect, Theme::GetBrush(EThemeColor::WindowText));
                    };
                    Bar(static_cast<int>(Slot.left) + Inset, Middle, Span.CpuMaxMs, Theme::GetBrush(EThemeColor::Highlight));
                    Bar(Middle, static_cast<int>(Slot.right) - Inset, Span.GpuMaxMs, Hatch);
                    if (Index == CurrentSpan)
                    {
                        // Con el foco, el marco grueso de las preferencias; sin él, uno fino que recuerda el sitio.
                        Theme::DrawFocusFrame(Dc, Slot, GetFocus() == Graph ? Theme::GetFocusThickness(Graph) : 1, EThemeColor::WindowText);
                    }
                }
                DeleteObject(Hatch);
                const RECT First = GetSpanRect(0);
                const int TargetY = First.bottom - static_cast<int>(std::lround(static_cast<float>(First.bottom - First.top) * FProfilerModel::TargetMs / Scale));
                // Trazos gruesos sobre una banda del color del fondo: así se ve también encima de las barras.
                const int Thickness = std::max(2, Px(2.0f));
                const RECT Band = {First.left, TargetY - Thickness, Client.right - Px(4.0f), TargetY + 2 * Thickness};
                FillRect(Dc, &Band, Theme::GetBrush(EThemeColor::Window));
                for (int Left = static_cast<int>(Band.left); Left < Band.right; Left += Px(14.0f))
                {
                    const RECT Dash = {Left, TargetY, std::min(static_cast<LONG>(Left + Px(9.0f)), Band.right), TargetY + Thickness};
                    FillRect(Dc, &Dash, Theme::GetBrush(EThemeColor::WindowText));
                }

                BitBlt(WindowDc, 0, 0, Client.right, Client.bottom, Dc, 0, 0, SRCCOPY);
                SelectObject(Dc, OldFont);
                SelectObject(Dc, OldBitmap);
                DeleteObject(Bitmap);
                DeleteDC(Dc);
                EndPaint(Graph, &Paint);
            }

            // Para UIA, cada tramo es un objeto. El identificador es su índice más uno: nunca hay más ni menos.
            int32 GetSceneItemCount() override { return FProfilerModel::SpanCount; }
            uint64 GetSceneItemId(int32 Index) override { return static_cast<uint64>(Index) + 1; }
            int32 FindSceneItemIndex(uint64 ItemId) override { return ItemId >= 1 && ItemId <= static_cast<uint64>(FProfilerModel::SpanCount) ? static_cast<int32>(ItemId) - 1 : -1; }
            bool GetSceneItemInfo(uint64 ItemId, AccessibilityKit::FSceneItemInfo& OutInfo) override
            {
                const int32 Index = FindSceneItemIndex(ItemId);
                if (Index < 0)
                {
                    return false;
                }
                OutInfo.Name = Model.DescribeSpan(Index);
                OutInfo.TypeName = FARO_TEXT("Rendimiento", "TipoTramo", "tramo").ToString();
                OutInfo.bSelected = Index == CurrentSpan;
                RECT Rect = GetSpanRect(Index);
                MapWindowPoints(Graph, nullptr, reinterpret_cast<POINT*>(&Rect), 2);
                OutInfo.bOnScreen = IsWindowVisible(Graph) != FALSE;
                OutInfo.Left = Rect.left;
                OutInfo.Top = Rect.top;
                OutInfo.Width = Rect.right - Rect.left;
                OutInfo.Height = Rect.bottom - Rect.top;
                return true;
            }
            void SelectSceneItem(uint64 ItemId, AccessibilityKit::ESceneSelectOp Op) override
            {
                if (const int32 Index = FindSceneItemIndex(ItemId); Index >= 0 && Op != AccessibilityKit::ESceneSelectOp::Remove)
                {
                    SelectSpan(Index);
                }
            }
            bool CanSceneItemsHaveFocus() override { return true; }
            bool CanSelectManySceneItems() override { return false; }
            uint64 GetFocusedSceneItem() override { return static_cast<uint64>(CurrentSpan) + 1; }

            // --- Medidas de texto --------------------------------------------------------------------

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

            void SizeColumns()
            {
                for (int Column = 0; Column < FProfilerModel::ColumnCount; ++Column)
                {
                    int Width = TextWidth(FProfilerModel::GetColumnTitle(Column).ToWide()) + Px(16.0f); // y la flecha del orden
                    for (const FProfilerRow& Row : Model.GetRows())
                    {
                        Width = std::max(Width, TextWidth(Model.GetCell(Row, Column).ToWide()));
                    }
                    SendMessageW(Table, LVM_SETCOLUMNWIDTH, static_cast<WPARAM>(Column), MAKELPARAM(Width + Px(16.0f), 0));
                }
            }

            FProfilerModel Model;
            std::unique_ptr<AccessibilityKit::FAccessibleScene> Scene;
            HWND StateLabel = nullptr;
            HWND Summary = nullptr;
            HWND Table = nullptr;
            HWND Graph = nullptr;
            std::vector<FPanelButton> Buttons;
            std::vector<std::vector<std::wstring>> ShownCells;
            int32 CurrentSpan = FProfilerModel::SpanCount - 1; // el más reciente
            HWND ScrolledFor = nullptr;
            int ScrollRange = 0;
            int ScrollPosition = 0;
            bool bInLayout = false;
            bool bHeld = false; // las cifras están quietas porque se están recorriendo
            uint64 ShownRevision = 0;
            double SinceRefresh = RefreshSeconds;
        };
    }

    std::unique_ptr<FEditorPanel> CreateProfilerPanel(FEditorContext& Context)
    {
        return std::make_unique<FProfilerPanel>(EEditorPanelId::Performance, Context);
    }
}
