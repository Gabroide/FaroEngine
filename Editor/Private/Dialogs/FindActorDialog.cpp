// FindActorDialog.cpp — ver FindActorDialog.h. Desde la 15B deriva de FModalDialog: marco de foco, F1 y desplazamiento.
#include "Dialogs/FindActorDialog.h"

#include <algorithm>
#include <string>

#include "AccessibleControls.h"
#include "Dialogs/ModalDialog.h"
#include "Viewport/KeyboardEdit.h"

namespace Faro::Editor
{
    namespace
    {
        constexpr int EditId = 101;
        constexpr int CountId = 102;
        constexpr int ListId = 103;

        FString DescribeCount(size_t Count)
        {
            if (Count == 0)
            {
                return FARO_TEXT("Editor", "BuscarActorSinResultados", "Ningún actor coincide.").ToString();
            }
            if (Count == 1)
            {
                return FARO_TEXT("Editor", "BuscarActorUno", "1 actor.").ToString();
            }
            return FormatText(FARO_TEXT("Editor", "BuscarActorVarios", "{} actores."), Count);
        }

        class FFindActorDialog final : public FModalDialog
        {
        public:
            AActor* Open(HWND Owner, const TArray<AActor*>& InActors, const std::function<FString(const AActor*)>& InDescribe, HFONT InFont)
            {
                Actors = &InActors;
                Describe = &InDescribe;
                const bool bConfirmed = Run(Owner, InFont, FARO_TEXT("Editor", "BuscarActorTitulo", "Buscar actor").ToString(), GetHelp());
                return bConfirmed ? Chosen : nullptr;
            }

        private:
            [[nodiscard]] static FString GetHelp()
            {
                return FARO_TEXT("Editor", "BuscarActorDescripcion",
                                 "Escribe parte del nombre de un actor. Flechas para elegir, Intro para seleccionarlo, Esc para cerrar.")
                    .ToString();
            }

            void CreateControls() override
            {
                SetDescription(GetHelp());
                SearchLabel = CreateLabel(FARO_TEXT("Editor", "BuscarActorNombre", "&Nombre del actor:"));
                Edit = CreateControl(L"Edit", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, EditId, FString());
                AccessibilityKit::SetAccessibleName(Edit, FARO_TEXT("Editor", "BuscarActorNombreAccesible", "Nombre del actor").ToString());
                AccessibilityKit::SetAccessibleHelpText(
                    Edit, FARO_TEXT("Editor", "BuscarActorAyuda", "Flechas arriba y abajo eligen un actor de la lista; Intro lo selecciona; Esc cierra.").ToString());
                Count = CreateControl(L"Static", SS_LEFT, 0, CountId, FString());
                ListLabel = CreateLabel(FARO_TEXT("Editor", "BuscarActorLista", "&Actores:"));
                List = CreateControl(L"ListBox", WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE, ListId, FString());
                AccessibilityKit::SetAccessibleName(List, FARO_TEXT("Editor", "BuscarActorListaNombre", "Actores").ToString());
                SelectButton = CreateButton(IDOK, FARO_TEXT("Editor", "BuscarActorSeleccionar", "&Seleccionar"), true);
                CancelButton = CreateButton(IDCANCEL, FARO_TEXT("Editor", "BuscarActorCancelar", "Cancelar"));
                Refilter(false);
            }

            SIZE LayoutControls() override
            {
                const int Margin = GetMargin();
                const int Gap = GetGap();
                const int Line = GetLineHeight();
                const int Row = GetRowHeight();
                const int ButtonWidth = std::max(MeasureButton(SelectButton), MeasureButton(CancelButton));
                const int Width = std::min(std::max({Px(540.0f), Line * 24, ButtonWidth * 2 + Gap}), GetMaxClientWidth() - Margin * 2);
                int Y = Margin;
                MoveWindow(SearchLabel, Margin, Y, Width, Line, TRUE);
                Y += Line + Gap;
                MoveWindow(Edit, Margin, Y, Width, Row, TRUE);
                Y += Row + Gap;
                MoveWindow(Count, Margin, Y, Width, Line, TRUE);
                Y += Line + Gap;
                MoveWindow(ListLabel, Margin, Y, Width, Line, TRUE);
                Y += Line + Gap;
                MoveWindow(List, Margin, Y, Width, Line * 10, TRUE);
                Y += Line * 10 + Gap;
                MoveWindow(SelectButton, Margin + Width - ButtonWidth * 2 - Gap, Y, ButtonWidth, Row, TRUE);
                MoveWindow(CancelButton, Margin + Width - ButtonWidth, Y, ButtonWidth, Row, TRUE);
                return {Width + Margin * 2, Y + Row + Margin};
            }

            [[nodiscard]] AActor* GetSelected() const
            {
                const LRESULT Selected = SendMessageW(List, LB_GETCURSEL, 0, 0);
                return Selected >= 0 && static_cast<size_t>(Selected) < Results.size() ? Results[static_cast<size_t>(Selected)] : nullptr;
            }

            void Refilter(bool bAnnounce)
            {
                std::wstring Text(static_cast<size_t>(GetWindowTextLengthW(Edit)) + 1, L'\0');
                GetWindowTextW(Edit, Text.data(), static_cast<int>(Text.size()));
                Text.pop_back();
                Results = FilterActorsByName(*Actors, FString::FromWide(Text));
                SendMessageW(List, WM_SETREDRAW, FALSE, 0);
                SendMessageW(List, LB_RESETCONTENT, 0, 0);
                int Widest = 0;
                HDC Dc = GetDC(List);
                HGDIOBJ Old = SelectObject(Dc, Font);
                for (const AActor* Actor : Results)
                {
                    const std::wstring Item = (*Describe)(Actor).ToWide();
                    SendMessageW(List, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Item.c_str()));
                    SIZE Size = {};
                    GetTextExtentPoint32W(Dc, Item.c_str(), static_cast<int>(Item.size()), &Size);
                    Widest = std::max(Widest, static_cast<int>(Size.cx));
                }
                SelectObject(Dc, Old);
                ReleaseDC(List, Dc);
                // Con letra grande, un nombre largo se puede desplazar en vez de quedar cortado.
                SendMessageW(List, LB_SETHORIZONTALEXTENT, static_cast<WPARAM>(Widest + Px(8.0f)), 0);
                if (!Results.empty())
                {
                    SendMessageW(List, LB_SETCURSEL, 0, 0);
                }
                SendMessageW(List, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(List, nullptr, TRUE);
                FString Summary = DescribeCount(Results.size());
                SetWindowTextW(Count, Summary.ToWide().c_str());
                if (bAnnounce)
                {
                    // Con retraso, que empieza de nuevo con cada tecla: no debe tapar el eco de lo que se escribe.
                    if (!Results.empty())
                    {
                        Summary = FString::Printf("{} {}", Summary, FormatText(FARO_TEXT("Editor", "BuscarActorPrimero", "Primero: {}."), (*Describe)(Results.front())));
                    }
                    SayLater(Summary);
                }
            }

            void Choose()
            {
                Chosen = GetSelected();
                if (Chosen == nullptr)
                {
                    const FString Text = FARO_TEXT("Editor", "BuscarActorNada", "No hay ningún actor elegido en la lista.").ToString();
                    SetWindowTextW(Count, Text.ToWide().c_str()); // también a la vista
                    ForgetLater();
                    Say(Text, AccessibilityKit::EAnnounceCue::Warning);
                    return;
                }
                Close(true);
            }

            void OnCommand(int Id, int Code) override
            {
                if (Id == IDOK || (Id == ListId && Code == LBN_DBLCLK))
                {
                    Choose();
                }
                else if (Id == IDCANCEL)
                {
                    Close(false);
                }
                else if (Id == EditId && Code == EN_CHANGE)
                {
                    Refilter(true);
                }
                else if (Id == ListId && Code == LBN_SELCHANGE && GetFocus() == Edit)
                {
                    // El foco sigue en el cuadro: el lector no ve la lista, se le dice cuál quedó elegido.
                    if (const AActor* const Actor = GetSelected())
                    {
                        ForgetLater();
                        Say((*Describe)(Actor));
                    }
                }
            }

            // Flechas y Re/Av Pág en el cuadro de búsqueda mueven la selección de la lista.
            bool OnKey(HWND Control, UINT Key, bool bAlt, bool /*bRepeat*/) override
            {
                if (Control != Edit || bAlt || (Key != VK_UP && Key != VK_DOWN && Key != VK_PRIOR && Key != VK_NEXT))
                {
                    return false;
                }
                SendMessageW(List, WM_KEYDOWN, Key, 0);
                return true;
            }

            const TArray<AActor*>* Actors = nullptr;
            const std::function<FString(const AActor*)>* Describe = nullptr;
            TArray<AActor*> Results;
            AActor* Chosen = nullptr;
            HWND SearchLabel = nullptr;
            HWND Edit = nullptr;
            HWND Count = nullptr;
            HWND ListLabel = nullptr;
            HWND List = nullptr;
            HWND SelectButton = nullptr;
            HWND CancelButton = nullptr;
        };
    }

    AActor* RunFindActorDialog(HWND Owner, const TArray<AActor*>& Actors, const std::function<FString(const AActor*)>& Describe, HFONT Font)
    {
        FFindActorDialog Dialog;
        return Dialog.Open(Owner, Actors, Describe, Font);
    }
}
