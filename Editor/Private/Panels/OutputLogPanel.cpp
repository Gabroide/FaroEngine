// OutputLogPanel.cpp — Output Log: registro del motor con filtro de texto y de nivel.
//
// Fuente: el FMemoryLogSink del editor. El panel consulta GetRevision() con un temporizador
// (barato) y solo añade los mensajes nuevos. El texto está en un EDIT de solo lectura de varias
// líneas: los lectores lo recorren con las flechas como un documento, se puede seleccionar y
// copiar, y no hace falta un proveedor UIA propio.
//
// Al añadir texto se respeta lo que hace el usuario: si estaba leyendo más arriba, ni el cursor
// ni el desplazamiento se mueven; si estaba al final, el registro le sigue.
#include <windows.h>

#include <commctrl.h>

#include <algorithm>
#include <string>

#include "AccessibleControls.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorTheme.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int IdFilterEdit = 500;
        constexpr int IdLevelCombo = 501;
        constexpr int IdClearButton = 502;
        constexpr int IdLogText = 503;
        constexpr UINT_PTR RefreshTimerId = 1;
        constexpr UINT RefreshIntervalMs = 250;
        constexpr UINT_PTR CountTimerId = 2;
        constexpr UINT CountDelayMs = 450; // como en la paleta: no pisar el eco de lo que se escribe
        constexpr int MaxTextLength = 2 * 1024 * 1024; // caracteres; por encima se reconstruye
        // Como mucho un anuncio de errores cada 3 s: una ráfaga de errores no debe interrumpir sin
        // parar al lector (se agrupan y se dice el total acumulado).
        constexpr ULONGLONG AnnounceIntervalMs = 3000;

        // Opciones del combo de nivel, de menos a más detalle (índice = opción).
        constexpr ELogVerbosity LevelOptions[] = {ELogVerbosity::Error, ELogVerbosity::Warning, ELogVerbosity::Log,
                                                  ELogVerbosity::Verbose};
        constexpr int DefaultLevelOption = 2; // información y superiores

        class FOutputLogPanel final : public FEditorPanel
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FOutputLogPanel() override
            {
                Context.ShowLogMessage = nullptr;
                if (Hwnd != nullptr)
                {
                    KillTimer(Hwnd, RefreshTimerId);
                    KillTimer(Hwnd, CountTimerId);
                }
            }

        protected:
            void OnCreate() override
            {
                FilterLabel = CreateLabel(FARO_TEXT("Editor", "LogFiltro", "Filtrar").ToString());
                FilterEdit = CreateChild(L"EDIT", WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, 0, IdFilterEdit,
                                         FARO_TEXT("Editor", "LogFiltroNombre", "Filtrar mensajes por texto").ToString());
                AccessibilityKit::SetContextHelp(FilterEdit, FARO_TEXT("Editor", "AyudaLogFiltro",
                                                                 "Escribe un texto para ver solo los mensajes que lo contienen. "
                                                                 "Vacío muestra todos.")
                                                           .ToString());
                // Texto de ejemplo dentro del cuadro vacío; no sustituye a la etiqueta.
                SendMessageW(FilterEdit, EM_SETCUEBANNER, FALSE,
                             reinterpret_cast<LPARAM>(FARO_TEXT("Editor", "LogFiltroEjemplo", "Texto a buscar").ToString().ToWide().c_str()));

                LevelLabel = CreateLabel(FARO_TEXT("Editor", "LogNivel", "Nivel").ToString());
                LevelCombo = CreateChild(WC_COMBOBOXW, WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, IdLevelCombo,
                                         FARO_TEXT("Editor", "LogNivelNombre", "Nivel mínimo de los mensajes").ToString());
                AccessibilityKit::SetContextHelp(LevelCombo, FARO_TEXT("Editor", "AyudaLogNivel",
                                                                 "Elige el nivel mínimo de los mensajes visibles con las flechas; "
                                                                 "Alt+Flecha abajo abre la lista.")
                                                           .ToString());
                const FText LevelNames[] = {
                    FARO_TEXT("Editor", "LogNivelErrores", "Solo errores"),
                    FARO_TEXT("Editor", "LogNivelAvisos", "Errores y avisos"),
                    FARO_TEXT("Editor", "LogNivelInfo", "Información"),
                    FARO_TEXT("Editor", "LogNivelDetalle", "Todo, con detalle"),
                };
                for (const FText& Name : LevelNames)
                {
                    SendMessageW(LevelCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Name.ToString().ToWide().c_str()));
                }
                SendMessageW(LevelCombo, CB_SETCURSEL, DefaultLevelOption, 0);

                ClearButton = CreateChild(L"BUTTON", WS_TABSTOP | BS_PUSHBUTTON, 0, IdClearButton, FString(),
                                          FARO_TEXT("Editor", "LogLimpiar", "Limpiar").ToString());
                AccessibilityKit::SetContextHelp(ClearButton, FARO_TEXT("Editor", "AyudaLogLimpiar", "Borra todos los mensajes del Output Log.").ToString());

                const FString TextName = FARO_TEXT("Editor", "LogTexto", "Mensajes del registro").ToString();
                TextLabel = CreateLabel(TextName);
                Text = CreateChild(L"EDIT",
                                   WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY |
                                       ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL,
                                   0, IdLogText, TextName);
                AccessibilityKit::SetContextHelp(Text, FARO_TEXT("Editor", "AyudaLogTexto",
                                                           "Mensajes de solo lectura, del más antiguo al más reciente: flechas para "
                                                           "recorrerlos línea a línea, Ctrl+Fin para el último, Ctrl+C copia la selección.")
                                                     .ToString());
                SendMessageW(Text, EM_SETLIMITTEXT, MaxTextLength * 2, 0);

                Rebuild();
                SetTimer(Hwnd, RefreshTimerId, RefreshIntervalMs, nullptr);
                Context.ShowLogMessage = [this](const FString& Category, const FString& Message, bool& bOutFilterCleared) {
                    return ShowMessage(Category, Message, bOutFilterCleared);
                };
            }

            void OnLayout(const RECT& Inner) override
            {
                const int Line = GetLineHeight();
                const int Frame = Theme::GetFocusThickness(Hwnd);
                const int Gap = 2 * Frame + Px(2.0f); // cabe el marco de foco de dos controles vecinos
                const int Left = static_cast<int>(Inner.left) + Frame;
                const int Width = std::max(0, static_cast<int>(Inner.right - Inner.left) - 2 * Frame);
                HDC Dc = GetDC(Hwnd);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                const auto Measure = [Dc](const std::wstring& Value)
                {
                    SIZE Size = {};
                    GetTextExtentPoint32W(Dc, Value.c_str(), static_cast<int>(Value.size()), &Size);
                    return static_cast<int>(Size.cx);
                };
                const auto MeasureWindow = [&Measure](HWND Window)
                {
                    wchar_t Buffer[128] = {};
                    return Measure(std::wstring(Buffer, static_cast<size_t>(GetWindowTextW(Window, Buffer, 128))));
                };
                int ComboWidth = 0; // el del texto más largo, para que crezca con la letra
                for (WPARAM Option = 0; Option < std::size(LevelOptions); ++Option)
                {
                    wchar_t Buffer[128] = {};
                    SendMessageW(LevelCombo, CB_GETLBTEXT, Option, reinterpret_cast<LPARAM>(Buffer));
                    ComboWidth = std::max(ComboWidth, Measure(Buffer));
                }
                const int FilterLabelWidth = MeasureWindow(FilterLabel) + Px(4.0f) + Frame;
                const int LevelLabelWidth = MeasureWindow(LevelLabel) + Px(4.0f) + Frame;
                const int ButtonWidth = std::min(MeasureWindow(ClearButton) + Px(24.0f), Width);
                SelectObject(Dc, Old);
                ReleaseDC(Hwnd, Dc);
                ComboWidth += GetSystemMetricsForDpi(SM_CXVSCROLL, GetDpiForWindow(Hwnd)) + Px(16.0f);

                // Filtro, nivel y botón: en una fila si caben y, si no, en las que hagan falta. Con letra grande no queda nada fuera.
                const int LevelWidth = std::min(LevelLabelWidth + ComboWidth, Width);
                const int MinFilter = std::min(FilterLabelWidth + Line * 5, Width);
                const bool bOneRow = MinFilter + LevelWidth + ButtonWidth + 2 * Gap <= Width;
                const bool bButtonBeside = bOneRow || LevelWidth + ButtonWidth + Gap <= Width;
                const int FilterWidth = bOneRow ? Width - LevelWidth - ButtonWidth - 2 * Gap : Width;
                int Y = static_cast<int>(Inner.top) + Frame;
                MoveWindow(FilterLabel, Left, Y, FilterLabelWidth, Line, TRUE);
                MoveWindow(FilterEdit, Left + FilterLabelWidth, Y, std::max(0, FilterWidth - FilterLabelWidth), Line, TRUE);
                int X = Left;
                if (bOneRow)
                {
                    X += FilterWidth + Gap;
                }
                else
                {
                    Y += Line + Gap;
                }
                MoveWindow(LevelLabel, X, Y, LevelLabelWidth, Line, TRUE);
                // La altura de un combo incluye la lista desplegada.
                MoveWindow(LevelCombo, X + LevelLabelWidth, Y, std::max(0, LevelWidth - LevelLabelWidth), Line * 8, TRUE);
                if (bButtonBeside)
                {
                    X += LevelWidth + Gap;
                }
                else
                {
                    X = Left;
                    Y += Line + Gap;
                }
                MoveWindow(ClearButton, X, Y, ButtonWidth, Line, TRUE);
                Y += Line + Gap;

                MoveWindow(TextLabel, Left, Y, Width, Line, TRUE);
                Y += Line + Frame;
                NeededHeight = Y - static_cast<int>(Inner.top) + 3 * Line + Frame;
                MoveWindow(Text, Left, Y, Width, std::max(0, static_cast<int>(Inner.bottom) - Frame - Y), TRUE);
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
                if (Message == WM_TIMER && WParam == RefreshTimerId)
                {
                    Refresh();
                    bHandled = true;
                }
                else if (Message == WM_TIMER && WParam == CountTimerId)
                {
                    KillTimer(Hwnd, CountTimerId);
                    Context.Announce({.Text = DescribeCount(),
                                      .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                      .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                                      .ActivityId = "Faro.Editor.RegistroFiltro"});
                    bHandled = true;
                }
                else if (Message == WM_COMMAND)
                {
                    const int Control = LOWORD(WParam);
                    const int Code = HIWORD(WParam);
                    static_assert(EN_SETFOCUS != CBN_SETFOCUS);
                    if ((Control == IdFilterEdit || Control == IdLogText) ? Code == EN_SETFOCUS || Code == EN_KILLFOCUS
                        : Control == IdLevelCombo                         ? Code == CBN_SETFOCUS || Code == CBN_KILLFOCUS
                        : Control == IdClearButton                        ? Code == BN_SETFOCUS || Code == BN_KILLFOCUS
                                                                          : false)
                    {
                        InvalidateRect(Hwnd, nullptr, TRUE); // el marco de foco cambia de sitio
                    }
                    if ((Control == IdFilterEdit && Code == EN_CHANGE) || (Control == IdLevelCombo && Code == CBN_SELCHANGE))
                    {
                        Rebuild();
                        SetTimer(Hwnd, CountTimerId, CountDelayMs, nullptr); // empieza de nuevo con cada tecla
                        bHandled = true;
                    }
                    else if (Control == IdClearButton && Code == BN_CLICKED)
                    {
                        if (Context.LogSink != nullptr)
                        {
                            Context.LogSink->Clear();
                        }
                        SetWindowTextW(Text, L"");
                        VisibleCount = 0;
                        ShowCount();
                        Context.Announce({.Text = FARO_TEXT("Editor", "LogLimpiado", "Registro limpiado.").ToString(),
                                          .Cue = AccessibilityKit::EAnnounceCue::Success});
                        bHandled = true;
                    }
                }
                return 0;
            }

            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "LogDescripcion", "Mensajes del motor y del editor, del más antiguo al más reciente.");
            }

        private:
            [[nodiscard]] bool PassesFilter(const FLogRecord& Record) const
            {
                if (Record.Verbosity > MinimumVerbosity)
                {
                    return false;
                }
                return FilterLower.IsEmpty() || FString(Record.Message).ToLower().Contains(FilterLower.View()) ||
                       FString(Record.CategoryName).ToLower().Contains(FilterLower.View());
            }

            void ReadFilter()
            {
                const int Length = GetWindowTextLengthW(FilterEdit);
                std::wstring Buffer(static_cast<size_t>(Length) + 1, L'\0');
                GetWindowTextW(FilterEdit, Buffer.data(), Length + 1);
                Buffer.resize(static_cast<size_t>(Length));
                FilterLower = FString::FromWide(Buffer).ToLower();
                const LRESULT Option = SendMessageW(LevelCombo, CB_GETCURSEL, 0, 0);
                MinimumVerbosity = LevelOptions[(Option >= 0 && Option < 4) ? Option : DefaultLevelOption];
            }

            // Elige la línea entera, para que el lector la lea y Ctrl+C la copie. F8 y Mayús+F8 (11A).
            bool ShowMessage(const FString& Category, const FString& Message, bool& bOutFilterCleared)
            {
                bOutFilterCleared = false;
                if (Context.LogSink == nullptr)
                {
                    return false;
                }
                const std::vector<FLogRecord> Records = Context.LogSink->GetRecords();
                const auto Found = std::find_if(Records.rbegin(), Records.rend(), [&](const FLogRecord& Record) {
                    return Category == FString(Record.CategoryName) && Message == FString(Record.Message);
                });
                if (Found == Records.rend())
                {
                    return false;
                }
                Refresh(); // lo registrado desde el último repaso del temporizador
                if (!PassesFilter(*Found))
                {
                    SetWindowTextW(FilterEdit, L""); // EN_CHANGE rehace el texto
                    KillTimer(Hwnd, CountTimerId);   // aquí lo que importa es el mensaje, no cuántos hay
                    bOutFilterCleared = true;
                }
                std::wstring Line = FormatRecord(*Found);
                Line.resize(Line.size() - 2); // sin el salto de línea
                std::wstring All(static_cast<size_t>(GetWindowTextLengthW(Text)) + 1, L'\0');
                All.resize(static_cast<size_t>(GetWindowTextW(Text, All.data(), static_cast<int>(All.size()))));
                const size_t Start = All.rfind(Line);
                if (Start == std::wstring::npos)
                {
                    return false;
                }
                SendMessageW(Text, EM_SETSEL, Start, static_cast<LPARAM>(Start + Line.size()));
                SendMessageW(Text, EM_SCROLLCARET, 0, 0);
                RememberFocus(Text); // el foco del panel irá al texto, no al último control usado
                return true;
            }

            static std::wstring FormatRecord(const FLogRecord& Record)
            {
                return FString(FLog::FormatForReading(Record)).ToWide() + L"\r\n";
            }

            [[nodiscard]] FString DescribeCount() const
            {
                return VisibleCount == 0   ? FARO_TEXT("Editor", "LogNinguno", "Ningún mensaje coincide.").ToString()
                       : VisibleCount == 1 ? FARO_TEXT("Editor", "LogUno", "1 mensaje.").ToString()
                                           : FormatText(FARO_TEXT("Editor", "LogVarios", "{} mensajes."), VisibleCount);
            }

            // Cuántos se ven, en la etiqueta del texto.
            void ShowCount()
            {
                SetWindowTextW(TextLabel, FString::Printf("{}: {}", FARO_TEXT("Editor", "LogTexto", "Mensajes del registro").ToString(), DescribeCount()).ToWide().c_str());
            }

            // Vuelve a escribir todo (al cambiar el filtro).
            void Rebuild()
            {
                ReadFilter();
                VisibleCount = 0;
                std::wstring All;
                if (Context.LogSink != nullptr)
                {
                    for (const FLogRecord& Record : Context.LogSink->GetRecords())
                    {
                        LastSequence = std::max(LastSequence, Record.SequenceNumber);
                        if (PassesFilter(Record))
                        {
                            All += FormatRecord(Record);
                            ++VisibleCount;
                        }
                    }
                    LastRevision = Context.LogSink->GetRevision();
                }
                SetWindowTextW(Text, All.c_str());
                ShowCount();
                // Tras reconstruir, el cursor al final: lo más reciente es lo relevante.
                const int Length = GetWindowTextLengthW(Text);
                SendMessageW(Text, EM_SETSEL, Length, Length);
                SendMessageW(Text, EM_SCROLLCARET, 0, 0);
            }

            // Añade solo lo nuevo (temporizador).
            void Refresh()
            {
                if (Context.LogSink == nullptr || Context.LogSink->GetRevision() == LastRevision)
                {
                    AnnouncePendingErrors(); // errores agrupados que aún esperaban su turno
                    return;
                }
                LastRevision = Context.LogSink->GetRevision();
                std::wstring Added;
                int32 NewErrors = 0;
                for (const FLogRecord& Record : Context.LogSink->GetRecords())
                {
                    if (Record.SequenceNumber <= LastSequence)
                    {
                        continue;
                    }
                    LastSequence = Record.SequenceNumber;
                    if (PassesFilter(Record))
                    {
                        Added += FormatRecord(Record);
                        ++VisibleCount;
                        // Solo cuentan los errores que el usuario verá con su filtro actual.
                        // Los de compilar los anuncia, con más detalle, quien compila (11A).
                        if (Record.Verbosity <= ELogVerbosity::Error && Record.CategoryName != "LogCompilador")
                        {
                            ++NewErrors;
                        }
                    }
                }
                if (!Added.empty())
                {
                    Append(Added);
                    ShowCount();
                }
                // Un error nuevo es un cambio relevante aunque el panel no tenga el foco.
                PendingErrors += NewErrors;
                AnnouncePendingErrors();
            }

            void AnnouncePendingErrors()
            {
                const ULONGLONG Now = GetTickCount64();
                // Mientras se escribe en el filtro no se interrumpe: se dirá en cuanto salga de él.
                if (PendingErrors == 0 || Now - LastAnnounceTime < AnnounceIntervalMs || GetFocus() == FilterEdit)
                {
                    return;
                }
                FString Announcement;
                if (PendingErrors == 1)
                {
                    Announcement = FARO_TEXT("Editor", "LogErrorNuevo", "1 error nuevo en el Output Log.").ToString();
                }
                else
                {
                    Announcement = FormatText(FARO_TEXT("Editor", "LogErroresNuevos", "{} errores nuevos en el Output Log."), PendingErrors);
                }
                // Esencial (se dice incluso con verbosidad mínima) y con la señal de error del
                // sistema, para quien no usa lector. Polite: se encola, no corta lo que se lee.
                Context.Announce({.Text = Announcement,
                                  .Detail = FARO_TEXT("Editor", "LogErroresDetalle", "Ctrl+5 lleva al Output Log.").ToString(),
                                  .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                                  .Cue = AccessibilityKit::EAnnounceCue::Error,
                                  .ActivityId = "Faro.Editor.Errores"});
                PendingErrors = 0;
                LastAnnounceTime = Now;
            }

            void Append(const std::wstring& Added)
            {
                const int Length = GetWindowTextLengthW(Text);
                if (Length + static_cast<int>(Added.size()) > MaxTextLength)
                {
                    Rebuild(); // descarta lo antiguo: el sink ya solo guarda los últimos N
                    return;
                }
                DWORD SelStart = 0;
                DWORD SelEnd = 0;
                SendMessageW(Text, EM_GETSEL, reinterpret_cast<WPARAM>(&SelStart), reinterpret_cast<LPARAM>(&SelEnd));
                const bool bFollow = SelStart == static_cast<DWORD>(Length) && SelEnd == static_cast<DWORD>(Length);
                const LRESULT FirstVisible = SendMessageW(Text, EM_GETFIRSTVISIBLELINE, 0, 0);

                SendMessageW(Text, WM_SETREDRAW, FALSE, 0);
                SendMessageW(Text, EM_SETSEL, Length, Length);
                SendMessageW(Text, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(Added.c_str()));
                if (bFollow)
                {
                    const int NewLength = GetWindowTextLengthW(Text);
                    SendMessageW(Text, EM_SETSEL, NewLength, NewLength);
                    SendMessageW(Text, EM_SCROLLCARET, 0, 0);
                }
                else
                {
                    SendMessageW(Text, EM_SETSEL, SelStart, SelEnd);
                    const LRESULT NowVisible = SendMessageW(Text, EM_GETFIRSTVISIBLELINE, 0, 0);
                    SendMessageW(Text, EM_LINESCROLL, 0, FirstVisible - NowVisible);
                }
                SendMessageW(Text, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(Text, nullptr, TRUE);
            }

            HWND FilterLabel = nullptr;
            HWND FilterEdit = nullptr;
            HWND LevelLabel = nullptr;
            HWND LevelCombo = nullptr;
            HWND ClearButton = nullptr;
            HWND TextLabel = nullptr;
            HWND Text = nullptr;
            FString FilterLower;
            ELogVerbosity MinimumVerbosity = ELogVerbosity::Log;
            uint64 LastRevision = 0;
            uint64 LastSequence = 0;
            int32 VisibleCount = 0; // mensajes que pasan el filtro
            int32 PendingErrors = 0;
            ULONGLONG LastAnnounceTime = 0;
        };
    }

    std::unique_ptr<FEditorPanel> CreateOutputLogPanel(FEditorContext& Context)
    {
        return std::make_unique<FOutputLogPanel>(EEditorPanelId::OutputLog, Context);
    }
}
