// VolumeDialog.cpp — ver VolumeDialog.h.
#include "Dialogs/VolumeDialog.h"

#include <commctrl.h>

#include "AccessibleControls.h"
#include "Dialogs/ModalDialog.h"

namespace Faro::Editor
{
    using namespace Faro::Audio;

    namespace
    {
        constexpr int RowCount = 1 + AudioGroupCount; // la primera, el general
        constexpr int FirstSliderId = 101;
        constexpr int FirstMuteId = 121;

        class FVolumeDialog final : public FModalDialog
        {
        public:
            bool Open(HWND Owner, FAudioMixSettings& InOutMix, const std::function<void(const FAudioMixSettings&)>& InApply,
                      const std::function<void(EAudioGroup)>& InListen, HFONT InFont)
            {
                Mix = InOutMix;
                Apply = InApply;
                Listen = InListen;
                const bool bConfirmed =
                    Run(Owner, InFont, FARO_TEXT("Editor", "VolumenTitulo", "Volumen de los sonidos").ToString(),
                        FARO_TEXT("Editor", "VolumenAyuda",
                                  "Cada grupo tiene un deslizador de 0 a 100 y una casilla que lo silencia sin perder su valor. Las flechas cambian "
                                  "de 5 en 5; Re Pág y Av Pág, de 20 en 20; Inicio y Fin van a los extremos. Al soltar suena un tono de prueba. "
                                  "El volumen general afecta a todos los grupos. Aceptar lo guarda, también para el juego; Cancelar lo deshace.")
                            .ToString());
                if (bConfirmed)
                {
                    InOutMix = Mix;
                }
                else
                {
                    Apply(InOutMix);
                }
                return bConfirmed;
            }

        private:
            struct FRow
            {
                HWND Label = nullptr;
                HWND Slider = nullptr;
                HWND Value = nullptr;
                HWND Mute = nullptr;
            };

            [[nodiscard]] int32& Volume(int Row) { return Row == 0 ? Mix.MasterVolume : Mix.Volume(AudioGroups[Row - 1]); }
            [[nodiscard]] bool& Muted(int Row) { return Row == 0 ? Mix.bMasterMuted : Mix.Muted(AudioGroups[Row - 1]); }

            void CreateControls() override
            {
                const FText Labels[RowCount] = {
                    FARO_TEXT("Editor", "VolumenGeneral", "&General:"),     FARO_TEXT("Editor", "VolumenMusica", "&Música:"),
                    FARO_TEXT("Editor", "VolumenEfectos", "&Efectos:"),     FARO_TEXT("Editor", "VolumenVoz", "&Voz:"),
                    FARO_TEXT("Editor", "VolumenInterfaz", "&Interfaz:"),   FARO_TEXT("Editor", "VolumenAccesibilidad", "&Accesibilidad:"),
                };
                for (int Row = 0; Row < RowCount; ++Row)
                {
                    const FString Name = (Row == 0 ? FARO_TEXT("Editor", "VolumenGeneralNombre", "General") : GetAudioGroupDisplayName(AudioGroups[Row - 1])).ToString();
                    FRow& Controls = Rows[Row];
                    Controls.Label = CreateLabel(Labels[Row]);
                    // TBS_DOWNISLEFT: sin él, Arriba y Re Pág bajarían el volumen.
                    Controls.Slider = CreateControl(TRACKBAR_CLASSW, WS_TABSTOP | TBS_HORZ | TBS_NOTICKS | TBS_DOWNISLEFT, 0, FirstSliderId + Row, FString());
                    SendMessageW(Controls.Slider, TBM_SETRANGE, FALSE, MAKELPARAM(0, 100));
                    SendMessageW(Controls.Slider, TBM_SETLINESIZE, 0, VolumeStepPercent);
                    SendMessageW(Controls.Slider, TBM_SETPAGESIZE, 0, VolumeStepPercent * 4);
                    SendMessageW(Controls.Slider, TBM_SETPOS, TRUE, Volume(Row));
                    AccessibilityKit::SetAccessibleName(Controls.Slider, FormatText(FARO_TEXT("Editor", "VolumenNombre", "{}, por ciento"), Name));
                    Controls.Value = CreateControl(L"Static", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, -1, FString());
                    Controls.Mute = CreateControl(L"Button", WS_TABSTOP | BS_AUTOCHECKBOX, 0, FirstMuteId + Row,
                                                  FARO_TEXT("Editor", "VolumenSilenciar", "Silenciar").ToString());
                    AccessibilityKit::SetAccessibleName(Controls.Mute, FormatText(FARO_TEXT("Editor", "VolumenSilenciarNombre", "Silenciar {}"), Name));
                    SendMessageW(Controls.Mute, BM_SETCHECK, Muted(Row) ? BST_CHECKED : BST_UNCHECKED, 0);
                    ShowValue(Row);
                }
                OkButton = CreateButton(IDOK, FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar"), true);
                CancelButton = CreateButton(IDCANCEL, FARO_TEXT("Editor", "TransformacionCancelar", "Cancelar"));
            }

            SIZE LayoutControls() override
            {
                const int Margin = GetMargin();
                const int Gap = GetGap();
                const int RowHeight = GetRowHeight();
                int LabelWidth = 0;
                for (const FRow& Row : Rows)
                {
                    LabelWidth = std::max(LabelWidth, MeasureText(Row.Label));
                }
                const int SliderWidth = Px(240.0f);
                const int ValueWidth = MeasureText(Rows[0].Value) + Px(40.0f);
                const int MuteWidth = MeasureText(Rows[0].Mute) + GetSystemMetricsForDpi(SM_CXMENUCHECK, GetDpiForWindow(Window)) + Px(12.0f);
                int Y = Margin;
                int Right = 0;
                for (const FRow& Row : Rows)
                {
                    int X = Margin;
                    const auto Place = [&](HWND Control, int Width)
                    {
                        MoveWindow(Control, X, Y, Width, RowHeight, TRUE);
                        X += Width + Gap;
                    };
                    Place(Row.Label, LabelWidth);
                    Place(Row.Slider, SliderWidth);
                    Place(Row.Value, ValueWidth);
                    Place(Row.Mute, MuteWidth);
                    Right = X - Gap;
                    Y += RowHeight + Gap;
                }
                Y += Gap;
                const int ButtonWidth = std::max(MeasureButton(OkButton), MeasureButton(CancelButton));
                MoveWindow(OkButton, Right - ButtonWidth * 2 - Gap, Y, ButtonWidth, RowHeight, TRUE);
                MoveWindow(CancelButton, Right - ButtonWidth, Y, ButtonWidth, RowHeight, TRUE);
                return {Right + Margin, Y + RowHeight + Margin};
            }

            void ShowValue(int Row)
            {
                SetWindowTextW(Rows[Row].Value, FormatText(FARO_TEXT("Editor", "VolumenValor", "{} %"), Volume(Row)).ToWide().c_str());
            }

            void Test(int Row) const { Listen(Row == 0 ? EAudioGroup::Interface : AudioGroups[Row - 1]); }

            void OnScroll(HWND Control, int Code) override
            {
                for (int Row = 0; Row < RowCount; ++Row)
                {
                    if (Rows[Row].Slider == Control)
                    {
                        Volume(Row) = static_cast<int32>(SendMessageW(Control, TBM_GETPOS, 0, 0));
                        ShowValue(Row);
                        Apply(Mix);
                        if (Code == TB_ENDTRACK)
                        {
                            Test(Row);
                        }
                    }
                }
            }

            void OnCommand(int Id, int Code) override
            {
                if (Id == IDOK || Id == IDCANCEL)
                {
                    Close(Id == IDOK);
                }
                else if (Id >= FirstMuteId && Id < FirstMuteId + RowCount && Code == BN_CLICKED)
                {
                    const int Row = Id - FirstMuteId;
                    Muted(Row) = SendMessageW(Rows[Row].Mute, BM_GETCHECK, 0, 0) == BST_CHECKED;
                    Apply(Mix);
                    Test(Row); // al silenciar no se oye nada, que es la respuesta; la casilla ya dice su estado
                }
            }

            FAudioMixSettings Mix;
            std::function<void(const FAudioMixSettings&)> Apply;
            std::function<void(EAudioGroup)> Listen;
            FRow Rows[RowCount];
            HWND OkButton = nullptr;
            HWND CancelButton = nullptr;
        };
    }

    bool RunVolumeDialog(HWND Owner, FAudioMixSettings& InOutMix, const std::function<void(const FAudioMixSettings&)>& Apply,
                         const std::function<void(EAudioGroup)>& Listen, HFONT Font)
    {
        FVolumeDialog Dialog;
        return Dialog.Open(Owner, InOutMix, Apply, Listen, Font);
    }
}
