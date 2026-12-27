// SequencerPanel.cpp — panel Secuenciador (etapa 13D): hacer cinemáticas sobre una línea de tiempo.
//
// La línea de tiempo es una sola ventana Direct2D: a la izquierda los nombres de las pistas y a la derecha sus claves.
// Cada pista y cada clave es un elemento de UI Automation con todo lo que hay que saber en su nombre: el momento, el valor
// y la pista. Lo elegido, los cambios y el historial están en FSequenceTimeline, que no sabe de ventanas.
//
// VISTA PREVIA: mientras el foco está en este panel, el viewport enseña el instante del cursor, moviendo de verdad los
// actores (FSequencePreview). En cuanto el foco sale, o algo va a cambiar el nivel, vuelven a su sitio.
#include <windows.h>
#include <windowsx.h>

#include <commctrl.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "AccessibleControls.h"
#include "AccessibleScene.h"
#include "Assets/AssetRegistry.h"
#include "Assets/SoundLibrary.h"
#include "AudioEngine.h"
#include "Components/CameraComponent.h"
#include "Dialogs/NameDialog.h"
#include "Dialogs/SequenceDialogs.h"
#include "Dialogs/TextViewerDialog.h"
#include "GameFramework/World.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorTheme.h"
#include "Sequencer/SequencePreview.h"
#include "Sequencer/SequenceTimeline.h"
#include "Transactions/TransactionHistory.h"
#include "Viewport/EditorWorld.h"

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")

namespace Faro::Editor
{
    using AccessibilityKit::EAnnounceCue;
    using Microsoft::WRL::ComPtr;

    namespace
    {
        constexpr wchar_t TimelineClassName[] = L"FaroEditorSequenceTimeline";
        constexpr UINT ActOnItemMessage = WM_APP + 61; // un lector pide editar o activar una pista o una clave
        constexpr int IdTimeline = 900;
        constexpr int FirstButtonId = 910;
        constexpr float ZoomFactor = 1.25f;
        constexpr float PanStepDip = 60.0f;

        LRESULT CALLBACK TimelineWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam);

        bool RegisterTimelineClass()
        {
            static const bool bRegistered = []
            {
                WNDCLASSEXW Class = {};
                Class.cbSize = sizeof(Class);
                Class.style = CS_DBLCLKS;
                Class.lpfnWndProc = TimelineWindowProc;
                Class.hInstance = GetModuleHandleW(nullptr);
                Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
                Class.lpszClassName = TimelineClassName;
                return RegisterClassExW(&Class) != 0;
            }();
            return bRegistered;
        }

        [[nodiscard]] D2D1_COLOR_F ToColor(EThemeColor Color)
        {
            const COLORREF Value = Theme::GetColor(Color);
            return {GetRValue(Value) / 255.0f, GetGValue(Value) / 255.0f, GetBValue(Value) / 255.0f, 1.0f};
        }
        [[nodiscard]] D2D1_RECT_F ToRect(const FGraphRect& Rect) { return {Rect.X, Rect.Y, Rect.Right(), Rect.Bottom()}; }
        [[nodiscard]] FVector2 GetMouse(LPARAM LParam) { return {static_cast<float>(GET_X_LPARAM(LParam)), static_cast<float>(GET_Y_LPARAM(LParam))}; }

        // --- Dibujo ---------------------------------------------------------------------------------------
        // Nada se distingue solo por el color: la clave elegida lleva un recuadro, las de una pista desactivada están huecas
        // (y su nombre lo dice) y el cursor lleva escrito el tiempo.
        class FTimelineRenderer
        {
        public:
            // Devuelve cuánto crece la letra respecto a la de diseño.
            float SetFont(HFONT Font)
            {
                LOGFONTW Description = {};
                GetObjectW(Font, sizeof(Description), &Description);
                const auto Size = static_cast<float>(std::max(1L, std::abs(Description.lfHeight)));
                if (DirectWrite || SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                                                reinterpret_cast<IUnknown**>(DirectWrite.ReleaseAndGetAddressOf()))))
                {
                    Format.Reset();
                    if (SUCCEEDED(DirectWrite->CreateTextFormat(Description.lfFaceName, nullptr, static_cast<DWRITE_FONT_WEIGHT>(std::clamp(Description.lfWeight, 100L, 900L)),
                                                                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, Size, L"", &Format)))
                    {
                        Format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                        Format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                        ComPtr<IDWriteInlineObject> Ellipsis;
                        if (SUCCEEDED(DirectWrite->CreateEllipsisTrimmingSign(Format.Get(), &Ellipsis)))
                        {
                            const DWRITE_TRIMMING Trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
                            Format->SetTrimming(&Trimming, Ellipsis.Get());
                        }
                    }
                }
                return Size / FSequenceTimeline::NominalFontSize;
            }

            // Falso si Direct2D no está disponible.
            bool Draw(HWND Window, const FSequenceTimeline& Timeline, const FString& EmptyText)
            {
                RECT Client = {};
                GetClientRect(Window, &Client);
                const D2D1_SIZE_U Size{static_cast<UINT32>(Client.right), static_cast<UINT32>(Client.bottom)};
                if (!Prepare(Window, Size))
                {
                    return false;
                }
                Target->BeginDraw();
                Target->Clear(ToColor(EThemeColor::Window));
                if (EmptyText.IsEmpty())
                {
                    DrawContent(Timeline);
                }
                else
                {
                    const float Margin = 16.0f * Timeline.GetScale();
                    Format->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
                    DrawString(EmptyText, {Margin, Margin, static_cast<float>(Size.width) - 2.0f * Margin, static_cast<float>(Size.height) - 2.0f * Margin}, EThemeColor::WindowText);
                    Format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                }
                if (GetFocus() == Window)
                {
                    const auto Thickness = static_cast<float>(Theme::GetFocusThickness(Window));
                    Stroke({Thickness * 0.5f, Thickness * 0.5f, static_cast<float>(Size.width) - Thickness, static_cast<float>(Size.height) - Thickness}, EThemeColor::Highlight,
                           Thickness);
                }
                if (Target->EndDraw() == D2DERR_RECREATE_TARGET)
                {
                    Brush.Reset();
                    Target.Reset();
                    InvalidateRect(Window, nullptr, FALSE);
                }
                return true;
            }

        private:
            bool Prepare(HWND Window, const D2D1_SIZE_U& Size)
            {
                if (!Format || (!Factory && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, Factory.ReleaseAndGetAddressOf()))))
                {
                    return false;
                }
                if (Target)
                {
                    const D2D1_SIZE_U Current = Target->GetPixelSize();
                    return (Current.width == Size.width && Current.height == Size.height) || SUCCEEDED(Target->Resize(Size));
                }
                // 96 PPP fijos: aquí una unidad es un píxel.
                const D2D1_RENDER_TARGET_PROPERTIES Properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), 96.0f, 96.0f);
                return SUCCEEDED(Factory->CreateHwndRenderTarget(Properties, D2D1::HwndRenderTargetProperties(Window, Size), &Target)) &&
                       SUCCEEDED(Target->CreateSolidColorBrush(ToColor(EThemeColor::WindowText), &Brush));
            }

            ID2D1Brush* Use(EThemeColor Color)
            {
                Brush->SetColor(ToColor(Color));
                return Brush.Get();
            }
            void Fill(const FGraphRect& Rect, EThemeColor Color) { Target->FillRectangle(ToRect(Rect), Use(Color)); }
            void Stroke(const FGraphRect& Rect, EThemeColor Color, float Width) { Target->DrawRectangle(ToRect(Rect), Use(Color), Width); }
            void Line(float X0, float Y0, float X1, float Y1, EThemeColor Color, float Width) { Target->DrawLine({X0, Y0}, {X1, Y1}, Use(Color), Width); }
            void DrawString(const FString& Text, const FGraphRect& Rect, EThemeColor Color)
            {
                const std::wstring Wide = Text.ToWide();
                Target->DrawText(Wide.c_str(), static_cast<UINT32>(Wide.size()), Format.Get(), ToRect(Rect), Use(Color), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            }

            void DrawDiamond(const FGraphRect& Rect, EThemeColor Color, bool bFilled, float Width)
            {
                const FVector2 Center = Rect.Center();
                const float Half = Rect.Width * 0.34f;
                ComPtr<ID2D1PathGeometry> Path;
                ComPtr<ID2D1GeometrySink> Sink;
                if (FAILED(Factory->CreatePathGeometry(&Path)) || FAILED(Path->Open(&Sink)))
                {
                    return;
                }
                Sink->BeginFigure({Center.X, Center.Y - Half}, D2D1_FIGURE_BEGIN_FILLED);
                Sink->AddLine({Center.X + Half, Center.Y});
                Sink->AddLine({Center.X, Center.Y + Half});
                Sink->AddLine({Center.X - Half, Center.Y});
                Sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                if (FAILED(Sink->Close()))
                {
                    return;
                }
                Target->FillGeometry(Path.Get(), Use(bFilled ? Color : EThemeColor::Window));
                Target->DrawGeometry(Path.Get(), Use(Color), Width);
            }

            void DrawContent(const FSequenceTimeline& Timeline)
            {
                const float Scale = Timeline.GetScale();
                const float Thin = std::max(1.0f, Scale);
                const float Thick = std::max(3.0f, 3.0f * Scale);
                const FGraphRect Lane = Timeline.GetLaneArea();
                const FLevelSequence& Sequence = Timeline.GetSequence();
                const FSequenceKey* const Chosen = Timeline.GetKey();

                Target->PushAxisAlignedClip(ToRect({0.0f, Lane.Y, Lane.Right(), Lane.Height}), D2D1_ANTIALIAS_MODE_ALIASED);
                for (int32 Index = 0; Index < static_cast<int32>(Sequence.Tracks.size()); ++Index)
                {
                    const FSequenceTrack& Track = Sequence.Tracks[static_cast<size_t>(Index)];
                    const FGraphRect Row = Timeline.GetRowRect(Index);
                    if (Row.Bottom() < Lane.Y || Row.Y > Lane.Bottom())
                    {
                        continue;
                    }
                    const bool bSelected = Index == Timeline.GetTrackIndex();
                    const FGraphRect Header = Timeline.GetHeaderRect(Index);
                    Fill(Header, bSelected ? EThemeColor::Highlight : EThemeColor::Face);
                    // Desactivada, delante: con letra grande, el final del nombre se corta.
                    FSequenceTrack Named; // sin el «desactivada» del final
                    Named.Type = Track.Type;
                    Named.Actor = Track.Actor;
                    const FString Name = Timeline.GetTrackName(Named);
                    DrawString(Track.bEnabled ? Name : FormatText(FARO_TEXT("Cinematica", "PistaApagadaCorta", "(No) {}"), Name), {Header.X + 8.0f * Scale, Header.Y, Header.Width - 12.0f * Scale, Header.Height},
                               bSelected ? EThemeColor::HighlightText : EThemeColor::FaceText);
                    Line(0.0f, Row.Bottom(), Row.Right(), Row.Bottom(), EThemeColor::WindowText, Thin);
                    if (bSelected)
                    {
                        Stroke({Row.X + Thick * 0.5f, Row.Y + Thick * 0.5f, Row.Width - Thick, Row.Height - Thick}, EThemeColor::Highlight, Thick);
                    }
                    Target->PushAxisAlignedClip(ToRect(Lane), D2D1_ANTIALIAS_MODE_ALIASED);
                    for (const FSequenceKey& Key : Track.Keys)
                    {
                        const FGraphRect Rect = Timeline.GetKeyRect(Index, Key);
                        if (Rect.Right() >= Lane.X && Rect.X <= Lane.Right())
                        {
                            const bool bChosen = &Key == Chosen;
                            DrawDiamond(Rect, bChosen ? EThemeColor::Highlight : EThemeColor::WindowText, Track.bEnabled, Thin * 1.5f);
                            if (bChosen)
                            {
                                Stroke({Rect.X + Thick * 0.5f, Rect.Y + Thick * 0.5f, Rect.Width - Thick, Rect.Height - Thick}, EThemeColor::WindowText, std::max(2.0f, 2.0f * Scale));
                            }
                        }
                    }
                    Target->PopAxisAlignedClip();
                }
                Target->PopAxisAlignedClip();

                // La regla, con el tiempo cada tanto, y el final.
                Fill({0.0f, 0.0f, Lane.Right(), Lane.Y}, EThemeColor::Face);
                Line(0.0f, Lane.Y, Lane.Right(), Lane.Y, EThemeColor::WindowText, Thin);
                // Cuántas hay: con poco sitio, no se ven todas.
                DrawString(FormatText(FARO_TEXT("Cinematica", "PistaDeTantas", "Pista {} de {}"), Timeline.GetTrackIndex() + 1, Sequence.Tracks.size()),
                           {8.0f * Scale, 0.0f, Lane.X - 12.0f * Scale, Lane.Y}, EThemeColor::FaceText);
                Line(Lane.X, 0.0f, Lane.X, Lane.Bottom(), EThemeColor::WindowText, Thin);
                Target->PushAxisAlignedClip(ToRect({Lane.X, 0.0f, Lane.Width, Lane.Bottom()}), D2D1_ANTIALIAS_MODE_ALIASED);
                const int32 Step = Timeline.GetRulerStep();
                const auto First = static_cast<int32>(std::max(0.0f, Timeline.XToFrame(Lane.X))) / Step * Step;
                for (int32 Frame = First; Frame <= Sequence.Duration && Timeline.FrameToX(static_cast<float>(Frame)) <= Lane.Right(); Frame += Step)
                {
                    const float X = Timeline.FrameToX(static_cast<float>(Frame));
                    Line(X, Lane.Y * 0.55f, X, Lane.Y, EThemeColor::FaceText, Thin);
                    DrawString(FormatSequenceTime(Frame), {X + 4.0f * Scale, 0.0f, 72.0f * Scale, Lane.Y}, EThemeColor::FaceText);
                }
                const float End = Timeline.FrameToX(static_cast<float>(Sequence.Duration));
                Line(End, 0.0f, End, Lane.Bottom(), EThemeColor::WindowText, Thick);

                // El cursor, con su tiempo escrito encima de la regla.
                const float X = Timeline.FrameToX(static_cast<float>(Timeline.IsDraggingKey() ? Timeline.GetDragFrame() : Timeline.GetCursor()));
                Line(X, 0.0f, X, Lane.Bottom(), EThemeColor::Highlight, Thick);
                const float FlagWidth = 78.0f * Scale;
                const FGraphRect Flag{std::clamp(X, Lane.X, std::max(Lane.X, Lane.Right() - FlagWidth)), 2.0f, FlagWidth, Lane.Y - 4.0f};
                Fill(Flag, EThemeColor::Highlight);
                DrawString(FormatSequenceTime(Timeline.IsDraggingKey() ? Timeline.GetDragFrame() : Timeline.GetCursor()), {Flag.X + 6.0f * Scale, Flag.Y, Flag.Width - 8.0f * Scale, Flag.Height},
                           EThemeColor::HighlightText);
                Target->PopAxisAlignedClip();
            }

            ComPtr<ID2D1Factory> Factory;
            ComPtr<IDWriteFactory> DirectWrite;
            ComPtr<IDWriteTextFormat> Format;
            ComPtr<ID2D1HwndRenderTarget> Target;
            ComPtr<ID2D1SolidColorBrush> Brush;
        };

        // --- Panel ----------------------------------------------------------------------------------------
        class FSequencerPanel final : public FEditorPanel, public AccessibilityKit::ISceneItemSource
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FSequencerPanel() override
            {
                StopPlaying();
                EndPreview();
                Context.SequenceAction = nullptr;
                Context.CanSequenceAction = nullptr;
                Context.IsSequenceChecked = nullptr;
                Context.DescribeSequenceProblem = nullptr;
                Context.GetSequenceStepLabel = nullptr;
                Context.EditSequence = nullptr;
                Context.NewSequence = nullptr;
                Context.ConfirmCloseSequence = nullptr;
                Context.EndSequencePreview = nullptr;
                Context.OnAssetsChanged.Remove(AssetsHandle);
                Context.OnGameCodeUnloading.Remove(UnloadingHandle);
                for (const auto& [Button, Action] : Buttons)
                {
                    RemoveWindowSubclass(Button, ButtonProc, 1);
                }
                // La ventana sobrevive a esta parte del objeto (la destruye la clase base).
                if (TimelineWindow != nullptr && IsWindow(TimelineWindow))
                {
                    DestroyWindow(TimelineWindow);
                }
            }

            bool HandleEscape() override
            {
                if (bPlaying)
                {
                    StopAndTell(); // otro Esc vuelve al viewport
                    return true;
                }
                if (!Timeline.CancelGesture())
                {
                    return false;
                }
                EndButton();
                Refresh();
                Report(FARO_TEXT("Editor", "GrafoCancelado", "Cancelado.").ToString());
                return true;
            }
            bool HandleDragKey(UINT Key) override { return Key == VK_ESCAPE && Held != 0 && HandleEscape(); }

            void ApplyFont() override
            {
                Timeline.SetScale(Renderer.SetFont(Context.Font));
                FEditorPanel::ApplyFont();
                Theme::ApplyToWindowTree(Hwnd);
                InvalidateRect(TimelineWindow, nullptr, FALSE);
            }

            DWORD Tick(double DeltaSeconds) override
            {
                if (!bPlaying)
                {
                    return INFINITE;
                }
                const float From = std::exchange(PlayFrame, std::min(PlayFrame + static_cast<float>(std::min(DeltaSeconds, 0.1)) * SequenceFramesPerSecond,
                                                                      static_cast<float>(Timeline.GetSequence().Duration)));
                RunKeys(From, PlayFrame);
                Timeline.SetCursor(static_cast<int32>(PlayFrame));
                InvalidateRect(TimelineWindow, nullptr, FALSE);
                ShowPreview(PlayFrame);
                if (PlayFrame >= static_cast<float>(Timeline.GetSequence().Duration))
                {
                    StopPlaying();
                    Refresh();
                    const FString Last = std::exchange(LastSaid, FString()); // lo del último instante, que no se pierda
                    const FString End = FARO_TEXT("Cinematica", "Terminada", "Fin de la cinemática.").ToString();
                    // Lo último ya está en la cola del lector: aquí solo se escribe con el final.
                    ReportQueued(End);
                    if (!Last.IsEmpty())
                    {
                        Context.SetStatus(FString::Printf("{} {}", Last, End), false);
                    }
                    return INFINITE;
                }
                LastSaid = FString();
                return 10;
            }

            // --- AccessibilityKit::ISceneItemSource: cada pista seguida de sus claves ------------------------
            int32 GetSceneItemCount() override { return static_cast<int32>(Items.size()); }
            uint64 GetSceneItemId(int32 Index) override { return Index >= 0 && Index < GetSceneItemCount() ? Items[static_cast<size_t>(Index)] : 0; }
            bool CanSceneItemsHaveFocus() override { return true; }
            uint64 GetFocusedSceneItem() override
            {
                if (bPlaying)
                {
                    return KnownFocus; // el foco del lector no salta de clave en clave mientras se reproduce
                }
                const FSequenceTrack* const Track = bOpen ? Timeline.GetTrack() : nullptr;
                const FSequenceKey* const Key = Timeline.GetKey();
                return Track == nullptr ? 0 : MakeItemId(Key != nullptr ? Key->Id : Track->Id);
            }

            bool GetSceneItemInfo(uint64 Item, AccessibilityKit::FSceneItemInfo& OutInfo) override
            {
                const auto ItemId = static_cast<int32>(static_cast<uint32>(Item));
                if (!bOpen || Item >> 32 != Opened)
                {
                    return false;
                }
                const TArray<FSequenceTrack>& Tracks = Timeline.GetSequence().Tracks;
                for (int32 Index = 0; Index < static_cast<int32>(Tracks.size()); ++Index)
                {
                    const FSequenceTrack& Track = Tracks[static_cast<size_t>(Index)];
                    if (Track.Id == ItemId)
                    {
                        OutInfo.Name = Timeline.DescribeTrack(Index);
                        OutInfo.TypeName = FARO_TEXT("Cinematica", "TipoPista", "pista").ToString();
                        OutInfo.bSelected = Index == Timeline.GetTrackIndex() && Timeline.GetKey() == nullptr;
                        OutInfo.Position = Index + 1;
                        OutInfo.SetSize = static_cast<int32>(Tracks.size());
                        OutInfo.Level = 1;
                        OutInfo.bCanInvoke = Track.Type != ESequenceTrackType::Camera; // no tiene actor que cambiar
                        OutInfo.bCanToggle = true;
                        OutInfo.bToggled = Track.bEnabled;
                        PlaceItem(Timeline.GetHeaderRect(Index), {0.0f, Timeline.GetLaneArea().Y, Timeline.GetLaneArea().X, Timeline.GetLaneArea().Height}, OutInfo);
                        return true;
                    }
                    if (const auto Key = std::ranges::find(Track.Keys, ItemId, &FSequenceKey::Id); Key != Track.Keys.end())
                    {
                        OutInfo.Name = Timeline.DescribeKey(Track, *Key);
                        OutInfo.TypeName = FARO_TEXT("Cinematica", "TipoClave", "clave").ToString();
                        OutInfo.bSelected = &*Key == Timeline.GetKey();
                        OutInfo.Position = static_cast<int32>(Key - Track.Keys.begin()) + 1;
                        OutInfo.SetSize = static_cast<int32>(Track.Keys.size());
                        OutInfo.Level = 2;
                        OutInfo.bCanInvoke = true;
                        PlaceItem(Timeline.GetKeyRect(Index, *Key), Timeline.GetLaneArea(), OutInfo);
                        return true;
                    }
                }
                return false;
            }

            void SelectSceneItem(uint64 Item, AccessibilityKit::ESceneSelectOp Op) override
            {
                if (Item >> 32 == Opened && Held == 0 && Op != AccessibilityKit::ESceneSelectOp::Remove)
                {
                    StopPlaying();
                    Timeline.SelectId(static_cast<int32>(static_cast<uint32>(Item)));
                    Refresh();
                }
            }

            // Editan lo elegido, así que antes se elige. Con un mensaje: el diálogo no debe dejar esperando al lector.
            void InvokeSceneItem(uint64 Item) override { ActOnItem(Item, false); }
            void ToggleSceneItem(uint64 Item) override { ActOnItem(Item, true); }
            void ActOnItem(uint64 Item, bool bToggle)
            {
                if (Item >> 32 == Opened && Held == 0)
                {
                    PostMessageW(TimelineWindow, ActOnItemMessage, bToggle ? 1 : 0, static_cast<LPARAM>(static_cast<uint32>(Item)));
                }
            }

            // Mensajes de la línea de tiempo. Falso si los debe tratar Windows.
            bool HandleTimelineMessage(UINT Message, WPARAM WParam, LPARAM LParam, LRESULT& OutResult)
            {
                intptr_t UiaResult = 0;
                if (Scene && Scene->HandleMessage(Message, WParam, LParam, UiaResult))
                {
                    OutResult = UiaResult;
                    return true;
                }
                OutResult = 0;
                switch (Message)
                {
                case WM_GETDLGCODE:
                {
                    const auto* const Pressed = reinterpret_cast<const MSG*>(LParam);
                    OutResult = DLGC_WANTARROWS;
                    if (Pressed != nullptr && Pressed->message == WM_KEYDOWN && Pressed->wParam == VK_RETURN)
                    {
                        OutResult |= DLGC_WANTMESSAGE;
                    }
                    return true;
                }
                case ActOnItemMessage:
                    if (bOpen && Held == 0)
                    {
                        const auto ItemId = static_cast<int32>(LParam);
                        const bool bTrack = std::ranges::find(Timeline.GetSequence().Tracks, ItemId, &FSequenceTrack::Id) != Timeline.GetSequence().Tracks.end();
                        SetFocus(TimelineWindow);
                        StopPlaying();
                        // La pista, aunque haya una clave en el cursor.
                        Timeline.SelectId(ItemId);
                        Refresh();
                        Try(WParam != 0 ? ESequenceAction::ToggleTrack : bTrack ? ESequenceAction::EditTrack : ESequenceAction::EditKey);
                    }
                    return true;
                case WM_ERASEBKGND: OutResult = 1; return true;
                case WM_PAINT: PaintTimeline(); return true;
                case WM_SIZE:
                    Timeline.SetViewSize({static_cast<float>(LOWORD(LParam)), static_cast<float>(HIWORD(LParam))});
                    InvalidateRect(TimelineWindow, nullptr, FALSE);
                    return true;
                case WM_SETFOCUS:
                    InvalidateRect(TimelineWindow, nullptr, FALSE);
                    ShowPreview(static_cast<float>(Timeline.GetCursor()));
                    if (Scene)
                    {
                        Scene->NotifyFocusChanged(); // el lector va a la clave actual y no se queda en la línea de tiempo
                    }
                    return false;
                case WM_KILLFOCUS:
                    InvalidateRect(TimelineWindow, nullptr, FALSE);
                    OnFocusLeaves(reinterpret_cast<HWND>(WParam));
                    return false;
                case WM_KEYDOWN: return OnTimelineKey(static_cast<UINT>(WParam), (LParam & (1 << 30)) != 0);
                case WM_LBUTTONDOWN:
                case WM_LBUTTONDBLCLK:
                    SetFocus(TimelineWindow);
                    if (bOpen && Held == 0)
                    {
                        StopPlaying();
                        Held = VK_LBUTTON;
                        SetCapture(TimelineWindow);
                        const ESequenceGesture Gesture = Message == WM_LBUTTONDBLCLK ? Timeline.DoubleClick(GetMouse(LParam)) : Timeline.MouseDown(GetMouse(LParam));
                        OnGesture(Gesture);
                    }
                    return true;
                case WM_LBUTTONUP:
                    if (Held == VK_LBUTTON)
                    {
                        EndButton();
                        const bool bDragged = Timeline.IsDraggingKey();
                        const ESequenceGesture Gesture = Timeline.MouseUp(GetMouse(LParam));
                        if (bDragged && Gesture == ESequenceGesture::Selected && Timeline.GetDragFrame() != Timeline.GetCursor())
                        {
                            Refresh();
                            Report(FormatText(FARO_TEXT("Cinematica", "Ocupado", "Ya hay otra clave en {}."), DescribeSequenceTime(Timeline.GetDragFrame())), EAnnounceCue::Error);
                            return true;
                        }
                        // Un clic en una clave, sin arrastrarla, también se dice.
                        OnGesture(bDragged && Gesture == ESequenceGesture::None ? ESequenceGesture::Selected : Gesture);
                    }
                    return true;
                case WM_RBUTTONDOWN:
                case WM_MBUTTONDOWN:
                    SetFocus(TimelineWindow);
                    if (bOpen && Held == 0)
                    {
                        Held = Message == WM_RBUTTONDOWN ? VK_RBUTTON : VK_MBUTTON;
                        PanFrom = GetMouse(LParam);
                        bPanned = false;
                        SetCapture(TimelineWindow);
                    }
                    return true;
                case WM_RBUTTONUP:
                case WM_MBUTTONUP:
                    if (Held != (Message == WM_RBUTTONUP ? VK_RBUTTON : VK_MBUTTON))
                    {
                        return bOpen;
                    }
                    EndButton();
                    if (bPanned || Message == WM_MBUTTONUP)
                    {
                        return true;
                    }
                    StopPlaying();
                    Timeline.SelectUnderMouse(PanFrom);
                    Refresh();
                    return false; // Windows pide entonces el menú contextual
                case WM_MOUSEMOVE:
                {
                    const FVector2 Mouse = GetMouse(LParam);
                    if (Held == VK_RBUTTON || Held == VK_MBUTTON)
                    {
                        const FVector2 Delta = Mouse - PanFrom;
                        if (bPanned || std::abs(Delta.X) + std::abs(Delta.Y) >= Px(4.0f))
                        {
                            bPanned = true;
                            Timeline.Pan(Delta);
                            PanFrom = Mouse;
                            InvalidateRect(TimelineWindow, nullptr, FALSE);
                        }
                    }
                    else if (Held == VK_LBUTTON)
                    {
                        // Los lectores se enteran al soltar, no en cada píxel; la vista del nivel sí acompaña.
                        if (Timeline.MouseMove(Mouse) == ESequenceGesture::Selected)
                        {
                            ShowPreview(static_cast<float>(Timeline.GetCursor()));
                        }
                        InvalidateRect(TimelineWindow, nullptr, FALSE);
                    }
                    return true;
                }
                case WM_CONTEXTMENU:
                    if (LParam == -1)
                    {
                        // Con el teclado, junto a lo elegido y no en la esquina.
                        AccessibilityKit::FSceneItemInfo Info;
                        if (GetSceneItemInfo(GetFocusedSceneItem(), Info) && Info.bOnScreen)
                        {
                            SendMessageW(Hwnd, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(TimelineWindow), MAKELPARAM(Info.Left, Info.Top + Info.Height));
                            return true;
                        }
                    }
                    return false;
                case WM_CAPTURECHANGED:
                    if (Held != 0) // la ha quitado otra ventana, no nosotros
                    {
                        Held = 0;
                        Timeline.CancelGesture();
                        Refresh();
                    }
                    return true;
                case WM_MOUSEWHEEL:
                case WM_MOUSEHWHEEL:
                {
                    const float Notches = static_cast<float>(GET_WHEEL_DELTA_WPARAM(WParam)) / WHEEL_DELTA;
                    const float Step = static_cast<float>(Px(PanStepDip)) * Notches;
                    if (Message == WM_MOUSEHWHEEL || (GET_KEYSTATE_WPARAM(WParam) & MK_SHIFT) != 0)
                    {
                        Timeline.Pan({Message == WM_MOUSEHWHEEL ? -Step : Step, 0.0f});
                    }
                    else if (POINT Mouse{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)}; ScreenToClient(TimelineWindow, &Mouse) && static_cast<float>(Mouse.x) < Timeline.GetLaneArea().X)
                    {
                        Timeline.Pan({0.0f, Step}); // sobre los nombres, recorre las pistas
                    }
                    else
                    {
                        Timeline.Zoom(std::pow(ZoomFactor, Notches), static_cast<float>(Mouse.x));
                    }
                    InvalidateRect(TimelineWindow, nullptr, FALSE);
                    return true;
                }
                default: return false;
                }
            }

        protected:
            FText GetDescription() const override
            {
                return FARO_TEXT("Cinematica", "PanelAyuda",
                                 "Hace cinemáticas: en cada pista se colocan claves que mueven un actor, cambian de cámara, reproducen un sonido o ejecutan un evento en un momento. Con el "
                                 "teclado, en la línea de tiempo: arriba y abajo cambian de pista; izquierda y derecha van de clave en clave, e Inicio y Fin a la primera y la última; "
                                 "Alt+izquierda y Alt+derecha mueven el cursor un fotograma, y Re Pág y Av Pág, un segundo; Ctrl+izquierda y Ctrl+derecha mueven la clave. Ctrl+E añade una pista, "
                                 "Ctrl+K una clave, Intro edita la clave y Supr la elimina. Espacio la reproduce y Esc la detiene. Con el ratón: arrastrar mueve claves o el cursor, doble "
                                 "clic edita o añade, y la rueda acerca y aleja. Mientras el foco está aquí, el Viewport enseña el momento del cursor; al salir, los actores vuelven a su "
                                 "sitio. Todas las órdenes están en el menú Cinemática.");
            }

            void OnCreate() override
            {
                Status = CreateLabel(FString());
                struct FButton
                {
                    ESequenceAction Action;
                    FText Label;
                    FText Help;
                };
                const FButton Defined[] = {
                    {ESequenceAction::New, FARO_TEXT("Cinematica", "BtnNueva", "Nueva"), FARO_TEXT("Cinematica", "BtnNuevaAyuda", "Empieza una cinemática vacía de cinco segundos.")},
                    {ESequenceAction::AddTrack, FARO_TEXT("Cinematica", "BtnPista", "Añadir pista"),
                     FARO_TEXT("Cinematica", "BtnPistaAyuda", "Añade una pista de transformación, cámara, sonido o eventos.")},
                    {ESequenceAction::AddKey, FARO_TEXT("Cinematica", "BtnClave", "Añadir clave"),
                     FARO_TEXT("Cinematica", "BtnClaveAyuda", "Añade una clave a la pista elegida, en el momento del cursor.")},
                    {ESequenceAction::CaptureKey, FARO_TEXT("Cinematica", "BtnCapturar", "Clave con la posición actual"),
                     FARO_TEXT("Cinematica", "BtnCapturarAyuda", "Pone en el momento del cursor una clave con la posición que tiene ahora el actor en el nivel.")},
                    {ESequenceAction::EditKey, FARO_TEXT("Cinematica", "BtnEditar", "Editar clave"), FARO_TEXT("Cinematica", "BtnEditarAyuda", "Abre los datos de la clave del cursor.")},
                    {ESequenceAction::AddCamera, FARO_TEXT("Cinematica", "BtnCamara", "Crear cámara"),
                     FARO_TEXT("Cinematica", "BtnCamaraAyuda", "Pone en el nivel una cámara que ve lo mismo que ahora el Viewport.")},
                    {ESequenceAction::SetDuration, FARO_TEXT("Cinematica", "BtnDuracion", "Duración"), FARO_TEXT("Cinematica", "BtnDuracionAyuda", "Cambia lo que dura la cinemática.")},
                    {ESequenceAction::Check, FARO_TEXT("Cinematica", "BtnComprobar", "Comprobar"),
                     FARO_TEXT("Cinematica", "BtnComprobarAyuda", "Busca lo que falta, los cortes demasiado seguidos y lo que solo se ve o solo se oye.")},
                    {ESequenceAction::Save, FARO_TEXT("Cinematica", "BtnGuardar", "Guardar"), FARO_TEXT("Cinematica", "BtnGuardarAyuda", "La guarda como recurso del juego.")},
                    {ESequenceAction::Play, FARO_TEXT("Cinematica", "BtnReproducir", "Reproducir"),
                     FARO_TEXT("Cinematica", "BtnReproducirAyuda", "La reproduce en el Viewport desde el cursor, o la detiene.")},
                };
                for (const FButton& Item : Defined)
                {
                    const FString Label = Item.Label.ToString();
                    HWND Button = CreateChild(L"BUTTON", WS_TABSTOP | BS_PUSHBUTTON, 0, FirstButtonId + static_cast<int>(Buttons.size()), Label, Label);
                    AccessibilityKit::SetContextHelp(Button, Item.Help.ToString());
                    SetWindowSubclass(Button, ButtonProc, 1, reinterpret_cast<DWORD_PTR>(this));
                    Buttons.push_back({Button, Item.Action});
                }

                const FString Name = FARO_TEXT("Cinematica", "Linea", "Línea de tiempo").ToString();
                if (RegisterTimelineClass())
                {
                    TimelineWindow = CreateWindowExW(0, TimelineClassName, Name.ToWide().c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, Hwnd,
                                                     reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdTimeline)), GetModuleHandleW(nullptr), this);
                }
                AccessibilityKit::SetContextHelp(
                    TimelineWindow, FARO_TEXT("Cinematica", "LineaAyuda",
                                              "Teclado: arriba y abajo cambian de pista; izquierda y derecha van a la clave anterior o siguiente; Inicio y Fin, a la primera y la última. "
                                              "Alt+izquierda y Alt+derecha mueven el cursor un fotograma; Re Pág y Av Pág, un segundo. Intro edita la clave o, si no hay, añade una; Supr la elimina; Espacio reproduce. Ratón: "
                                              "clic elige, arrastrar una clave la mueve, arrastrar en vacío o en la regla mueve el cursor, doble clic edita o añade, la rueda acerca y aleja (sobre los nombres, recorre las pistas), y con "
                                              "el botón derecho se desplaza.")
                                        .ToString());
                Scene = std::make_unique<AccessibilityKit::FAccessibleScene>(TimelineWindow, *this);
                Scene->SetName(Name);
                Scene->SetLocalizedType(FARO_TEXT("Cinematica", "TipoLinea", "línea de tiempo").ToString());
                RememberFocus(TimelineWindow); // al entrar en el panel, a la línea de tiempo y no al primer botón

                Timeline.SetActorNamer([this](const FString& Actor) { return NameActor(Actor); });
                Context.SequenceAction = [this](ESequenceAction Action) { Act(Action); };
                Context.CanSequenceAction = [this](ESequenceAction Action) { return CanAct(Action); };
                Context.IsSequenceChecked = [this](ESequenceAction Action)
                {
                    const FSequenceTrack* const Track = bOpen ? Timeline.GetTrack() : nullptr;
                    return Action == ESequenceAction::Play            ? bPlaying
                           : Action == ESequenceAction::TogglePreview ? bPreview
                                                                      : Action == ESequenceAction::ToggleTrack && Track != nullptr && Track->bEnabled;
                };
                Context.DescribeSequenceProblem = [this](ESequenceAction Action) { return DescribeProblem(Action); };
                Context.GetSequenceStepLabel = [this](bool bRedo) { return bRedo ? Timeline.GetRedoLabel() : Timeline.GetUndoLabel(); };
                Context.EditSequence = [this](const FGuid& ItemId) { OpenAsset(ItemId); };
                Context.NewSequence = [this](const FString& Folder) { NewDocument(Folder); };
                Context.ConfirmCloseSequence = [this] { return ConfirmDiscard(); };
                Context.EndSequencePreview = [this]
                {
                    StopPlaying();
                    EndPreview();
                };
                AssetsHandle = Context.OnAssetsChanged.Add([this] { UpdateStatus(); });
                UnloadingHandle = Context.OnGameCodeUnloading.Add(
                    [this]
                    {
                        StopPlaying();
                        EndPreview();
                    });
                Refresh();
            }

            void OnPaint(HDC Dc) override
            {
                const HWND Focus = GetFocus();
                if (Focus == nullptr || Focus == TimelineWindow || GetParent(Focus) != Hwnd)
                {
                    return; // la línea de tiempo dibuja el suyo
                }
                RECT Rect = {};
                GetWindowRect(Focus, &Rect);
                MapWindowPoints(nullptr, Hwnd, reinterpret_cast<POINT*>(&Rect), 2);
                const int Frame = Theme::GetFocusThickness(Hwnd);
                InflateRect(&Rect, Frame, Frame);
                Theme::DrawFocusFrame(Dc, Rect, Frame);
            }

            void OnLayout(const RECT& Inner) override
            {
                const int Line = GetLineHeight();
                const int Left = static_cast<int>(Inner.left);
                const int Width = static_cast<int>(Inner.right - Inner.left);
                MoveWindow(Status, Left, Inner.top, Width, Line, TRUE);
                const int Top = static_cast<int>(Inner.top) + Line + Theme::GetFocusThickness(Hwnd);
                const int ButtonHeight = std::max(Line + Px(4.0f), Px(24.0f));
                int Y = PlaceButtons(Left, Top, Width, ButtonHeight, false);
                if (static_cast<int>(Inner.bottom) - Y < 5 * Line)
                {
                    // Los que se quitan siguen en el menú Cinemática y en el contextual.
                    Y = PlaceButtons(Left, Top, Width, ButtonHeight, true);
                }
                NeededHeight = Y - static_cast<int>(Inner.top) + 3 * Line;
                MoveWindow(TimelineWindow, Left, Y, Width, std::max(3 * Line, static_cast<int>(Inner.bottom) - Y), TRUE); // nunca sin altura: seguiría recibiendo el foco
                if (const HWND Focus = GetFocus(); Focus != nullptr && GetParent(Focus) == Hwnd && IsWindowVisible(Hwnd) && !IsWindowVisible(Focus))
                {
                    SetFocus(TimelineWindow); // se ha quitado el botón que lo tenía
                }
            }

            LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM /*LParam*/, bool& bHandled) override
            {
                const int Index = LOWORD(WParam) - FirstButtonId;
                bHandled = Message == WM_COMMAND && HIWORD(WParam) == BN_CLICKED && Index >= 0 && Index < static_cast<int>(Buttons.size());
                if (bHandled)
                {
                    Try(Buttons[static_cast<size_t>(Index)].second); // un botón no se desactiva: dice por qué no puede
                }
                return 0;
            }

        private:
            [[nodiscard]] HWND GetOwner() const { return GetAncestor(Hwnd, GA_ROOT); }

            // Los botones: su marco de foco lo dibuja el panel, y al salir el foco de ellos termina la vista previa.
            static LRESULT CALLBACK ButtonProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
            {
                auto* const Panel = reinterpret_cast<FSequencerPanel*>(Data);
                if (Message == WM_SETFOCUS)
                {
                    InvalidateRect(GetParent(Window), nullptr, FALSE);
                    Panel->ShowPreview(static_cast<float>(Panel->Timeline.GetCursor()));
                }
                else if (Message == WM_KILLFOCUS)
                {
                    InvalidateRect(GetParent(Window), nullptr, FALSE);
                    Panel->OnFocusLeaves(reinterpret_cast<HWND>(WParam));
                }
                else if (Message == WM_NCDESTROY)
                {
                    RemoveWindowSubclass(Window, ButtonProc, SubclassId);
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }

            // Coloca los botones en las filas que hagan falta y devuelve dónde sigue lo demás.
            int PlaceButtons(int Left, int Y, int Width, int ButtonHeight, bool bCompact) const
            {
                const int Frame = Theme::GetFocusThickness(Hwnd);
                const int Gap = Frame + Px(2.0f);
                int X = Frame;
                for (const auto& [Button, Action] : Buttons)
                {
                    const bool bMain = Action == ESequenceAction::AddTrack || Action == ESequenceAction::AddKey || Action == ESequenceAction::Play;
                    ShowWindow(Button, bCompact && !bMain ? SW_HIDE : SW_SHOW);
                    if (bCompact && !bMain)
                    {
                        continue;
                    }
                    const int ButtonWidth = std::min(TextWidth(Button) + Px(20.0f), std::max(0, Width - 2 * Frame));
                    if (X > Frame && X + ButtonWidth > Width - Frame)
                    {
                        X = Frame;
                        Y += ButtonHeight + Gap;
                    }
                    MoveWindow(Button, Left + X, Y, ButtonWidth, ButtonHeight, TRUE);
                    X += ButtonWidth + Gap;
                }
                return Y + ButtonHeight + Gap;
            }

            [[nodiscard]] int TextWidth(HWND Control) const
            {
                wchar_t Text[128] = {};
                const int Length = GetWindowTextW(Control, Text, 128);
                HDC Dc = GetDC(Hwnd);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                SIZE Size = {};
                GetTextExtentPoint32W(Dc, Text, Length, &Size);
                SelectObject(Dc, Old);
                ReleaseDC(Hwnd, Dc);
                return Size.cx;
            }

            // --- Voz ----------------------------------------------------------------------------------------
            [[nodiscard]] AccessibilityKit::FAnnounceRequest MakeRequest(const FString& Text, EAnnounceCue Cue)
            {
                Context.SetStatus(Text, false);
                return {.Text = Text,
                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                        .Cue = Cue,
                        .ActivityId = "Faro.Cinematica"};
            }
            void Report(const FString& Text, EAnnounceCue Cue = EAnnounceCue::None) { Context.Announce(MakeRequest(Text, Cue)); }
            // Detrás de lo que se esté diciendo.
            void ReportQueued(const FString& Text)
            {
                AccessibilityKit::FAnnounceRequest Request = MakeRequest(Text, EAnnounceCue::None);
                Request.Priority = AccessibilityKit::EAnnouncePriority::Polite;
                Context.Announce(Request);
            }
            // Tras un diálogo: el lector va a decir antes adónde vuelve el foco.
            void ReportLater(const FString& Text, EAnnounceCue Cue = EAnnounceCue::None) { Context.NotifyWhenReady(MakeRequest(Text, Cue)); }
            // Dónde se está. Si el foco del lector acaba de llegar a esa clave, ya la está leyendo entera: solo se escribe.
            void ReportPosition(const FString& Before = FString())
            {
                const FString Position = Timeline.DescribePosition();
                const FString Full = Before.IsEmpty() ? Position : FString::Printf("{} {}", Before, Position);
                if (!bFocusSpoken)
                {
                    Report(Full);
                    return;
                }
                // Sin clave, el lector dice la pista pero no el momento.
                if (const FString Rest = Before.IsEmpty() ? GetMissingTime() : Before; !Rest.IsEmpty())
                {
                    Report(Rest);
                }
                Context.SetStatus(Full, false);
            }

            [[nodiscard]] FString GetMissingTime() const
            {
                return Timeline.GetKey() != nullptr ? FString()
                                                    : FormatText(FARO_TEXT("Cinematica", "MomentoSinClave", "{}, sin clave."), DescribeSequenceTime(Timeline.GetCursor()));
            }

            // --- Nivel --------------------------------------------------------------------------------------
            [[nodiscard]] UWorld* GetWorld() const { return Context.World != nullptr && Context.World->IsActive() ? Context.World->GetWorld() : nullptr; }
            [[nodiscard]] AActor* FindActor(const FString& Name) const { return GetWorld() != nullptr && !Name.IsEmpty() ? GetWorld()->FindActor(FName(Name)) : nullptr; }
            [[nodiscard]] FString NameActor(const FString& Name) const
            {
                const AActor* const Actor = FindActor(Name);
                return Actor != nullptr ? Actor->GetActorLabel() : FormatText(FARO_TEXT("Cinematica", "ActorNoEsta", "{} (no está en el nivel)"), Name);
            }
            [[nodiscard]] TArray<FSequenceActorChoice> GetActors() const
            {
                TArray<FSequenceActorChoice> Result;
                for (const AActor* const Actor : Context.World != nullptr ? Context.World->GetAllActors() : TArray<AActor*>())
                {
                    FString Label = Actor->GetActorLabel();
                    if (std::ranges::find(Result, Label, &FSequenceActorChoice::Label) != Result.end())
                    {
                        Label = FString::Printf("{} ({})", Label, Actor->GetName()); // dos con la misma etiqueta no se distinguirían
                    }
                    Result.push_back({Actor->GetName().ToString(), Label, Actor->FindComponentByClass<UCameraComponent>() != nullptr});
                }
                return Result;
            }

            // --- Vista previa -------------------------------------------------------------------------------
            void ShowPreview(float Frame)
            {
                const HWND Focus = GetFocus();
                if (!bOpen || !bPreview || GetWorld() == nullptr || (Context.History != nullptr && Context.History->IsOpen()) || Focus == nullptr || !IsChild(Hwnd, Focus))
                {
                    EndPreview();
                    return;
                }
                const bool bWasActive = Preview.IsActive();
                Preview.Show(Timeline.GetSequence(), *GetWorld(), Frame, Theme::ShouldReduceMotion());
                if (bWasActive || Preview.IsActive())
                {
                    UpdateViewport();
                }
            }
            void EndPreview()
            {
                if (Preview.End())
                {
                    UpdateViewport();
                }
            }
            void UpdateViewport()
            {
                Context.SequenceCamera = Preview.GetCamera();
                if (Context.RefreshSequencePreview)
                {
                    Context.RefreshSequencePreview();
                }
            }
            void OnFocusLeaves(HWND Next)
            {
                if (Next == nullptr || !IsChild(Hwnd, Next))
                {
                    const bool bWasPlaying = bPlaying;
                    StopPlaying();
                    EndPreview();
                    if (bWasPlaying)
                    {
                        Refresh();
                    }
                }
            }

            // --- Reproducir ---------------------------------------------------------------------------------
            void StartPlaying(bool bFromStart)
            {
                if (bFromStart || Timeline.GetCursor() >= Timeline.GetSequence().Duration)
                {
                    Timeline.SetCursor(0);
                }
                Refresh();
                PlayFrame = static_cast<float>(Timeline.GetCursor());
                LastSaid = FString();
                bPlaying = true;
                UpdateStatus();
                // Sin decir «reproduciendo» si ya hay algo que contar en el primer instante.
                RunKeys(PlayFrame - 1.0f, PlayFrame);
                if (LastSaid.IsEmpty())
                {
                    Report(FARO_TEXT("Cinematica", "Reproduciendo", "Reproduciendo.").ToString());
                }
                ShowPreview(PlayFrame);
                PostMessageW(Hwnd, WM_NULL, 0, 0); // despierta el bucle, que quizá dormía
            }
            void StopPlaying()
            {
                if (!std::exchange(bPlaying, false))
                {
                    return;
                }
                for (const auto& [Track, Sound] : Sounds)
                {
                    Audio::FAudioEngine::Get().Stop(Sound);
                }
                Sounds.clear();
                UpdateStatus();
            }
            void StopAndTell()
            {
                StopPlaying();
                Refresh();
                Report(FormatText(FARO_TEXT("Cinematica", "Detenida", "Detenida en {}."), DescribeSequenceTime(Timeline.GetCursor())));
            }

            // Lo que ocurre entre dos instantes. Los eventos no se ejecutan, porque en el editor no se está jugando: se dicen.
            void RunKeys(float From, float To)
            {
                FString Said;
                const auto Say = [&Said](const FString& Text)
                {
                    if (!Text.IsEmpty())
                    {
                        Said = Said.IsEmpty() ? Text : FString::Printf("{}. {}", Said, Text);
                    }
                };
                const FLevelSequence& Sequence = Timeline.GetSequence();
                for (const FSequenceTrack& Track : Sequence.Tracks)
                {
                    if (!Track.bEnabled || Track.Type == ESequenceTrackType::Transform || (Track.Type == ESequenceTrackType::Camera && &Track != FindSequenceCameraTrack(Sequence)))
                    {
                        continue;
                    }
                    for (const FSequenceKey& Key : FindSequenceKeysBetween(Track, From, To))
                    {
                        if (Track.Type == ESequenceTrackType::Camera)
                        {
                            Say(Key.Description); // lo mismo que se dirá en el juego
                        }
                        else if (Track.Type == ESequenceTrackType::Event)
                        {
                            Say(FormatText(FARO_TEXT("Cinematica", "EventoAhora", "Evento {} de {}"), Key.Event, NameActor(Track.Actor)));
                        }
                        else
                        {
                            PlaySound(Track, Key);
                            Say(Key.Subtitle);
                        }
                    }
                }
                if (!Said.IsEmpty())
                {
                    LastSaid = Said;
                    ReportQueued(Said); // sin cortar una descripción a medias
                }
            }
            void PlaySound(const FSequenceTrack& Track, const FSequenceKey& Key)
            {
                Audio::FAudioEngine& Engine = Audio::FAudioEngine::Get();
                if (const auto Old = Sounds.find(Track.Id); Old != Sounds.end())
                {
                    Engine.Stop(Old->second); // en una pista, el siguiente corta al anterior, como en el juego
                    Sounds.erase(Old);
                }
                FSoundPlayback Playback;
                FString Error;
                if (!Key.Sound.IsEmpty() && FSoundLibrary::Get().MakePlayback(Key.Sound.View(), CueState, Playback, Error))
                {
                    Sounds[Track.Id] = Engine.Play(std::move(Playback.Segments), {.Volume = Key.Volume, .Priority = 100});
                }
            }

            // --- Estado -------------------------------------------------------------------------------------
            // Un número por cinemática abierta delante: la clave 3 de esta no es la 3 de la anterior.
            [[nodiscard]] uint64 MakeItemId(int32 ItemId) const { return (Opened << 32) | static_cast<uint32>(ItemId); }

            void PlaceItem(const FGraphRect& Rect, const FGraphRect& Clip, AccessibilityKit::FSceneItemInfo& OutInfo) const
            {
                const float Left = std::max(Rect.X, Clip.X);
                const float Top = std::max(Rect.Y, Clip.Y);
                const float Right = std::min(Rect.Right(), Clip.Right());
                const float Bottom = std::min(Rect.Bottom(), Clip.Bottom());
                OutInfo.bOnScreen = IsWindowVisible(TimelineWindow) && Right - Left >= 1.0f && Bottom - Top >= 1.0f;
                if (OutInfo.bOnScreen)
                {
                    POINT Origin{0, 0};
                    ClientToScreen(TimelineWindow, &Origin);
                    OutInfo.Left = Origin.x + static_cast<int32>(Left);
                    OutInfo.Top = Origin.y + static_cast<int32>(Top);
                    OutInfo.Width = static_cast<int32>(Right - Left);
                    OutInfo.Height = static_cast<int32>(Bottom - Top);
                }
            }

            [[nodiscard]] FString GetEmptyText() const
            {
                if (!bOpen)
                {
                    return FARO_TEXT("Cinematica", "Vacio",
                                     "No hay ninguna cinemática abierta. Pulsa Nueva para empezar una, o abre una con doble clic o Intro en el Content Browser.")
                        .ToString();
                }
                return Timeline.GetSequence().Tracks.empty()
                           ? FARO_TEXT("Cinematica", "SinPistasAun", "Todavía no tiene pistas. Pulsa Añadir pista, o Ctrl+E, para crear la primera.").ToString()
                           : FString();
            }
            [[nodiscard]] FString GetAssetName() const
            {
                const FAssetInfo* const Info = AssetId.IsValid() ? Context.Assets->Find(AssetId) : nullptr;
                return Info != nullptr ? FString(Info->GetName()) : FARO_TEXT("Cinematica", "SinNombre", "Cinemática sin guardar").ToString();
            }

            void UpdateStatus()
            {
                FString Text = FARO_TEXT("Cinematica", "Ninguna", "Ninguna cinemática abierta").ToString();
                if (bOpen)
                {
                    Text = Timeline.IsModified() ? FormatText(FARO_TEXT("Cinematica", "ConCambios", "{}, con cambios sin guardar"), GetAssetName()) : GetAssetName();
                    Text = bPlaying    ? FormatText(FARO_TEXT("Cinematica", "EstadoReproduciendo", "{}. Reproduciendo"), Text)
                           : !bPreview ? FormatText(FARO_TEXT("Cinematica", "EstadoSinVista", "{}. Vista previa desactivada"), Text)
                                       : Text;
                }
                if (Text != ShownStatus)
                {
                    ShownStatus = Text;
                    SetWindowTextW(Status, Text.ToWide().c_str());
                }
                const FString Play = (bPlaying ? FARO_TEXT("Cinematica", "BtnDetener", "Detener") : FARO_TEXT("Cinematica", "BtnReproducir", "Reproducir")).ToString();
                for (const auto& [Button, Action] : Buttons)
                {
                    if (Action == ESequenceAction::Play && Play != ShownPlay)
                    {
                        ShownPlay = Play;
                        SetWindowTextW(Button, Play.ToWide().c_str());
                        AccessibilityKit::SetAccessibleName(Button, Play);
                    }
                }
            }

            // Tras cualquier cambio: dibujo, nivel, estado y lectores de pantalla.
            void Refresh()
            {
                InvalidateRect(TimelineWindow, nullptr, FALSE);
                bFocusSpoken = false;
                ShowPreview(static_cast<float>(Timeline.GetCursor()));
                if (!Scene || bPlaying || Timeline.IsMouseActive())
                {
                    return; // los lectores se enteran al terminar
                }
                if (const FString Empty = GetEmptyText(); Empty != ShownEmpty)
                {
                    ShownEmpty = Empty;
                    Scene->SetDescription(Empty);
                }
                if (const uint64 Revision = Timeline.GetRevision(); Revision != KnownRevision || !bEverRefreshed)
                {
                    KnownRevision = Revision;
                    bEverRefreshed = true;
                    UpdateStatus();
                    UpdateItems();
                }
                if (const uint64 Focused = GetFocusedSceneItem(); Focused != KnownFocus)
                {
                    const uint64 Before = std::exchange(KnownFocus, Focused);
                    Scene->NotifySelectionChanged();
                    for (const uint64 Item : {Before, Focused})
                    {
                        if (std::ranges::find(Items, Item) != Items.end())
                        {
                            Scene->NotifyItemChanged(Item, true, false);
                        }
                    }
                    bFocusSpoken = GetFocus() == TimelineWindow && Scene->NotifyFocusChanged(); // lo último: el lector ya sabe si está elegido
                }
            }

            void UpdateItems()
            {
                TArray<uint64> NewItems;
                TArray<FString> NewNames;
                if (bOpen)
                {
                    const TArray<FSequenceTrack>& Tracks = Timeline.GetSequence().Tracks;
                    for (int32 Index = 0; Index < static_cast<int32>(Tracks.size()); ++Index)
                    {
                        const FSequenceTrack& Track = Tracks[static_cast<size_t>(Index)];
                        NewItems.push_back(MakeItemId(Track.Id));
                        NewNames.push_back(Timeline.DescribeTrack(Index));
                        for (const FSequenceKey& Key : Track.Keys)
                        {
                            NewItems.push_back(MakeItemId(Key.Id));
                            NewNames.push_back(Timeline.DescribeKey(Track, Key));
                        }
                    }
                }
                const bool bSame = NewItems == Items;
                Items = std::move(NewItems);
                const TArray<FString> OldNames = std::exchange(Names, std::move(NewNames));
                if (!bSame)
                {
                    Scene->NotifyStructureChanged();
                    return;
                }
                // Un nombre nuevo: sin avisar, una línea braille seguiría con el de antes.
                for (size_t Index = 0; Index < Items.size(); ++Index)
                {
                    if (Names[Index] != OldNames[Index])
                    {
                        Scene->NotifyItemChanged(Items[Index], false, false, true);
                    }
                }
            }

            void PaintTimeline()
            {
                PAINTSTRUCT Paint = {};
                HDC Dc = BeginPaint(TimelineWindow, &Paint);
                if (!Renderer.Draw(TimelineWindow, Timeline, GetEmptyText()))
                {
                    RECT Client = {};
                    GetClientRect(TimelineWindow, &Client);
                    FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Window));
                    SetBkMode(Dc, TRANSPARENT);
                    SetTextColor(Dc, Theme::GetColor(EThemeColor::WindowText));
                    HGDIOBJ Old = SelectObject(Dc, Context.Font);
                    const std::wstring Text = FARO_TEXT("Cinematica", "SinDirect2D",
                                                        "No se puede dibujar la línea de tiempo: Direct2D no está disponible. El teclado y la lectura siguen funcionando.")
                                                  .ToString()
                                                  .ToWide();
                    DrawTextW(Dc, Text.c_str(), -1, &Client, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
                    SelectObject(Dc, Old);
                    if (GetFocus() == TimelineWindow)
                    {
                        GetClientRect(TimelineWindow, &Client);
                        Theme::DrawFocusFrame(Dc, Client, Theme::GetFocusThickness(TimelineWindow));
                    }
                }
                EndPaint(TimelineWindow, &Paint);
            }

            // --- Ratón y teclado ------------------------------------------------------------------------------
            void EndButton()
            {
                if (Held != 0)
                {
                    Held = 0; // antes de soltar la captura: WM_CAPTURECHANGED no debe cancelar nada
                    ReleaseCapture();
                }
            }

            void OnGesture(ESequenceGesture Gesture)
            {
                switch (Gesture)
                {
                case ESequenceGesture::None: InvalidateRect(TimelineWindow, nullptr, FALSE); break;
                case ESequenceGesture::Selected:
                    if (Timeline.IsMouseActive())
                    {
                        // Quizá empiece a arrastrar: se ve ya, y se dice al soltar.
                        ShowPreview(static_cast<float>(Timeline.GetCursor()));
                        InvalidateRect(TimelineWindow, nullptr, FALSE);
                        break;
                    }
                    Refresh();
                    ReportPosition();
                    break;
                case ESequenceGesture::KeyMoved:
                    Refresh();
                    ReportPosition(FARO_TEXT("Cinematica", "ClaveMovida", "Clave movida.").ToString());
                    break;
                case ESequenceGesture::EditKey:
                case ESequenceGesture::AddKey:
                case ESequenceGesture::EditTrack:
                    EndButton();
                    Refresh();
                    Try(Gesture == ESequenceGesture::EditKey ? ESequenceAction::EditKey : Gesture == ESequenceGesture::AddKey ? ESequenceAction::AddKey : ESequenceAction::EditTrack);
                    break;
                }
            }

            bool OnTimelineKey(UINT Key, bool bRepeat)
            {
                if (GetKeyState(VK_MENU) < 0 || GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0 || Held != 0)
                {
                    return false;
                }
                switch (Key)
                {
                case VK_LEFT: Try(ESequenceAction::PreviousKey); return true;
                case VK_RIGHT: Try(ESequenceAction::NextKey); return true;
                case VK_UP: Try(ESequenceAction::PreviousTrack); return true;
                case VK_DOWN: Try(ESequenceAction::NextTrack); return true;
                case VK_PRIOR: Try(ESequenceAction::CursorBackLong); return true;
                case VK_NEXT: Try(ESequenceAction::CursorForwardLong); return true;
                case VK_HOME: Try(ESequenceAction::FirstKey); return true;
                case VK_END: Try(ESequenceAction::LastKey); return true;
                case VK_RETURN:
                case VK_DELETE:
                case VK_SPACE:
                    if (!bRepeat)
                    {
                        // Sin clave, Intro la añade, igual que el doble clic en un sitio vacío.
                        Try(Key == VK_SPACE    ? ESequenceAction::Play
                            : Key == VK_DELETE ? ESequenceAction::DeleteKey
                                               : (Timeline.GetKey() != nullptr ? ESequenceAction::EditKey : ESequenceAction::AddKey));
                    }
                    return true;
                default: return false;
                }
            }

            // --- Órdenes ------------------------------------------------------------------------------------
            // Vacío si se puede.
            [[nodiscard]] FString DescribeProblem(ESequenceAction Action) const
            {
                if (Action == ESequenceAction::New || Action == ESequenceAction::TogglePreview)
                {
                    return {};
                }
                if (Action == ESequenceAction::AddCamera)
                {
                    return GetWorld() != nullptr && Context.AddCameraAtView ? FString() : FARO_TEXT("Cinematica", "NoNivel", "No hay ningún nivel abierto.").ToString();
                }
                if (!bOpen)
                {
                    return FARO_TEXT("Cinematica", "NoAbierta", "Antes hay que abrir o crear una cinemática.").ToString();
                }
                const FSequenceTrack* const Track = Timeline.GetTrack();
                const FString NeedTrack = Track == nullptr ? FARO_TEXT("Cinematica", "SinPista", "Añade antes una pista.").ToString() : FString();
                const FString NeedKey = Track == nullptr ? NeedTrack
                                        : Timeline.GetKey() == nullptr
                                            ? FARO_TEXT("Cinematica", "NoClave", "No hay ninguna clave en el cursor. Izquierda y derecha van a la más cercana.").ToString()
                                            : FString();
                switch (Action)
                {
                case ESequenceAction::EditTrack:
                    return Track != nullptr && Track->Type == ESequenceTrackType::Camera
                               ? FARO_TEXT("Cinematica", "SinActorQueElegir", "La pista de cámara no tiene actor: cada clave dice qué cámara usa.").ToString()
                               : NeedTrack;
                case ESequenceAction::DeleteTrack:
                case ESequenceAction::ToggleTrack:
                case ESequenceAction::PreviousTrack:
                case ESequenceAction::NextTrack:
                case ESequenceAction::PreviousKey:
                case ESequenceAction::NextKey: return NeedTrack;
                case ESequenceAction::FirstKey:
                case ESequenceAction::LastKey:
                    return Track != nullptr && Track->Keys.empty() ? FARO_TEXT("Cinematica", "PistaSinClaves", "La pista no tiene claves. Ctrl+K añade una en el cursor.").ToString()
                                                                   : NeedTrack;
                case ESequenceAction::TrackEarlier:
                case ESequenceAction::TrackLater:
                    return Track == nullptr ? NeedTrack
                           : (Action == ESequenceAction::TrackEarlier ? Timeline.GetTrackIndex() == 0
                                                                      : Timeline.GetTrackIndex() + 1 == static_cast<int32>(Timeline.GetSequence().Tracks.size()))
                               ? FARO_TEXT("Cinematica", "PistaExtremo", "La pista ya está en ese extremo.").ToString()
                               : FString();
                case ESequenceAction::AddKey:
                    return Track != nullptr && Timeline.GetKey() != nullptr
                               ? FARO_TEXT("Cinematica", "YaHayClave", "En el cursor ya hay una clave: Intro la edita. Para añadir otra, mueve antes el cursor.").ToString()
                               : NeedTrack;
                case ESequenceAction::CaptureKey:
                    return Track == nullptr ? NeedTrack
                           : Track->Type != ESequenceTrackType::Transform
                               ? FARO_TEXT("Cinematica", "SoloTransformacion", "Solo las pistas de transformación guardan la posición de un actor.").ToString()
                           : FindActor(Track->Actor) == nullptr ? FString::Printf("{}.", NameActor(Track->Actor))
                                                                : FString();
                case ESequenceAction::EditKey:
                case ESequenceAction::DeleteKey:
                case ESequenceAction::DuplicateKey:
                case ESequenceAction::KeyBack:
                case ESequenceAction::KeyForward:
                case ESequenceAction::KeyBackLong:
                case ESequenceAction::KeyForwardLong: return NeedKey;
                case ESequenceAction::Undo: return Timeline.GetUndoLabel().IsEmpty() ? FARO_TEXT("Editor", "NadaQueDeshacer", "No hay nada que deshacer.").ToString() : FString();
                case ESequenceAction::Redo: return Timeline.GetRedoLabel().IsEmpty() ? FARO_TEXT("Editor", "NadaQueRehacer", "No hay nada que rehacer.").ToString() : FString();
                case ESequenceAction::Play:
                case ESequenceAction::PlayFromStart: return NeedTrack;
                default: return {};
                }
            }
            [[nodiscard]] bool CanAct(ESequenceAction Action) const { return Held == 0 && DescribeProblem(Action).IsEmpty(); }
            // Desde una tecla o un botón del panel: si no se puede, se dice por qué.
            void Try(ESequenceAction Action)
            {
                if (const FString Problem = DescribeProblem(Action); !Problem.IsEmpty())
                {
                    Report(Problem, EAnnounceCue::Error);
                    return;
                }
                Act(Action);
            }

            void Act(ESequenceAction Action)
            {
                if (!CanAct(Action))
                {
                    return;
                }
                if (bPlaying && Action == ESequenceAction::Play)
                {
                    StopAndTell();
                    return;
                }
                StopPlaying(); // cualquier otra orden es para trabajar en el instante al que se ha llegado
                const FString NoMore = FARO_TEXT("Cinematica", "NoHayMas", "No hay más en esa dirección.").ToString();
                const bool bHeldKey = Context.bInputRepeat;
                constexpr int32 Second = SequenceFramesPerSecond;
                switch (Action)
                {
                case ESequenceAction::New: NewDocument(FString("/Game")); break;
                case ESequenceAction::Save: (void)Save(); break;
                case ESequenceAction::Check: Check(); break;
                case ESequenceAction::SetDuration:
                    RunEdit(
                        [this]
                        {
                            return RunSequenceTimeDialog(GetOwner(), Context.Font, FARO_TEXT("Cinematica", "TituloDuracion", "Duración de la cinemática").ToString(),
                                                         FARO_TEXT("Cinematica", "DlgDuracion", "&Duración, en segundos:"),
                                                         FARO_TEXT("Cinematica", "DlgDuracionAyuda", "Lo que dura entera. No se puede acortar por delante de una clave.").ToString(),
                                                         Timeline.GetSequence().Duration, [this](int32 Frame) { return Timeline.SetDuration(Frame); });
                        });
                    break;
                case ESequenceAction::AddTrack: EditTrack(true); break;
                case ESequenceAction::EditTrack: EditTrack(false); break;
                case ESequenceAction::DeleteTrack:
                    Timeline.DeleteTrack();
                    AfterEdit();
                    break;
                case ESequenceAction::ToggleTrack:
                    Timeline.ToggleTrack();
                    AfterEdit();
                    break;
                case ESequenceAction::TrackEarlier:
                case ESequenceAction::TrackLater:
                    Timeline.MoveTrack(Action == ESequenceAction::TrackEarlier ? -1 : 1);
                    AfterEdit();
                    break;
                case ESequenceAction::AddCamera: AddCamera(); break;
                case ESequenceAction::AddKey: EditKey(MakeKey()); break;
                case ESequenceAction::EditKey: EditKey(FSequenceKey(*Timeline.GetKey())); break;
                case ESequenceAction::CaptureKey: CaptureKey(); break;
                case ESequenceAction::DeleteKey:
                    Timeline.DeleteKey();
                    AfterEdit();
                    break;
                case ESequenceAction::DuplicateKey:
                    if (Timeline.DuplicateKey())
                    {
                        AfterEdit();
                    }
                    else
                    {
                        Report(FARO_TEXT("Cinematica", "SinHueco", "No queda sitio detrás de la clave. Alarga antes la cinemática.").ToString(), EAnnounceCue::Error);
                    }
                    break;
                case ESequenceAction::KeyBack: MoveKey(-1, bHeldKey, NoMore); break;
                case ESequenceAction::KeyForward: MoveKey(1, bHeldKey, NoMore); break;
                case ESequenceAction::KeyBackLong: MoveKey(-Second, bHeldKey, NoMore); break;
                case ESequenceAction::KeyForwardLong: MoveKey(Second, bHeldKey, NoMore); break;
                case ESequenceAction::Describe:
                    Report(FString::Printf("{} {}", Timeline.DescribePosition(),
                                           FormatText(FARO_TEXT("Cinematica", "DuraEntera", "La cinemática dura {}."), DescribeSequenceTime(Timeline.GetSequence().Duration))));
                    break;
                case ESequenceAction::DescribeAll: ShowText(GetAssetName(), Timeline.DescribeAll()); break;
                case ESequenceAction::Undo:
                case ESequenceAction::Redo:
                {
                    const bool bUndo = Action == ESequenceAction::Undo;
                    const FString Label = bUndo ? Timeline.GetUndoLabel() : Timeline.GetRedoLabel();
                    bUndo ? Timeline.Undo() : Timeline.Redo();
                    Refresh();
                    Report(FormatText(bUndo ? FARO_TEXT("Animacion", "Deshecho", "Deshecho: {}.") : FARO_TEXT("Animacion", "Rehecho", "Rehecho: {}."), Label));
                    break;
                }
                case ESequenceAction::PreviousKey: Move(Timeline.StepKey(-1), NoMore); break;
                case ESequenceAction::NextKey: Move(Timeline.StepKey(1), NoMore); break;
                case ESequenceAction::FirstKey: Move(Timeline.GoToEndKey(false), FString()); break;
                case ESequenceAction::LastKey: Move(Timeline.GoToEndKey(true), FString()); break;
                case ESequenceAction::PreviousTrack: Move(Timeline.StepTrack(-1), NoMore); break;
                case ESequenceAction::NextTrack: Move(Timeline.StepTrack(1), NoMore); break;
                case ESequenceAction::CursorBack: Move(Timeline.SetCursor(Timeline.GetCursor() - 1), NoMore); break;
                case ESequenceAction::CursorForward: Move(Timeline.SetCursor(Timeline.GetCursor() + 1), NoMore); break;
                case ESequenceAction::CursorBackLong: Move(Timeline.SetCursor(Timeline.GetCursor() - Second), NoMore); break;
                case ESequenceAction::CursorForwardLong: Move(Timeline.SetCursor(Timeline.GetCursor() + Second), NoMore); break;
                case ESequenceAction::CursorStart: Move(Timeline.SetCursor(0), FString()); break;
                case ESequenceAction::CursorEnd: Move(Timeline.SetCursor(Timeline.GetSequence().Duration), FString()); break;
                case ESequenceAction::GoToTime: GoToTime(); break;
                case ESequenceAction::Play: StartPlaying(false); break;
                case ESequenceAction::PlayFromStart: StartPlaying(true); break;
                case ESequenceAction::TogglePreview:
                    bPreview = !bPreview;
                    UpdateStatus();
                    Refresh();
                    Report((bPreview ? FARO_TEXT("Cinematica", "VistaActivada", "Vista previa activada: el Viewport enseña el momento del cursor.")
                                     : FARO_TEXT("Cinematica", "VistaDesactivada", "Vista previa desactivada: el Viewport enseña el nivel como está."))
                               .ToString());
                    break;
                case ESequenceAction::Frame:
                    Timeline.FrameAll();
                    InvalidateRect(TimelineWindow, nullptr, FALSE);
                    Report(FARO_TEXT("Cinematica", "Entera", "Se ve la cinemática entera.").ToString());
                    break;
                case ESequenceAction::ZoomIn:
                case ESequenceAction::ZoomOut:
                {
                    Timeline.ZoomAtCursor(Action == ESequenceAction::ZoomIn ? ZoomFactor : 1.0f / ZoomFactor);
                    InvalidateRect(TimelineWindow, nullptr, FALSE);
                    const float Visible = Timeline.GetLaneArea().Width / Timeline.GetPixelsPerFrame() / Second;
                    Report(FormatText(FARO_TEXT("Cinematica", "ZoomActual", "Caben {} segundos a la vez."), std::max(1, static_cast<int32>(std::lround(Visible)))));
                    break;
                }
                }
            }

            // Tras moverse. Edge: qué decir delante si no se podía ir más allá.
            void Move(bool bMoved, const FString& Edge)
            {
                Refresh();
                if (!bMoved && !Edge.IsEmpty())
                {
                    ReportPosition(Edge);
                    return;
                }
                bFocusSpoken = bFocusSpoken && bMoved;
                ReportPosition();
            }
            void MoveKey(int32 Frames, bool bMerge, const FString& Edge)
            {
                const bool bMoved = Timeline.MoveKey(Frames, bMerge);
                Refresh();
                ReportPosition(bMoved ? FString() : Edge);
            }
            // Lo que se ha hecho, que es el nombre del paso, y dónde se ha quedado el cursor.
            void AfterEdit()
            {
                Refresh();
                ReportPosition(FormatText(FARO_TEXT("Animacion", "Hecho", "Hecho: {}."), Timeline.GetUndoLabel()));
            }

            // --- Diálogos -----------------------------------------------------------------------------------
            void ReturnFocus(HWND Previous) const
            {
                if (Previous != nullptr && IsWindow(Previous) && IsWindowVisible(Previous))
                {
                    SetFocus(Previous);
                }
                else if (IsWindowVisible(TimelineWindow))
                {
                    SetFocus(TimelineWindow);
                }
            }

            // Lo común: abre el diálogo y, si algo ha cambiado, lo enseña y lo dice.
            void RunEdit(const std::function<bool()>& Open)
            {
                const uint64 Before = Timeline.GetRevision();
                const HWND Previous = GetFocus();
                EndPreview(); // los diálogos leen el nivel real
                const bool bAccepted = Open();
                if (bAccepted)
                {
                    Refresh(); // antes de volver el foco: así el lector lee ya lo nuevo
                }
                ReturnFocus(Previous);
                if (bAccepted)
                {
                    const bool bChanged = Timeline.GetRevision() != Before;
                    ReportLater(!bChanged ? FARO_TEXT("Animacion", "SinCambios", "Sin cambios.").ToString()
                                          : FormatText(FARO_TEXT("Animacion", "Hecho", "Hecho: {}."), Timeline.GetUndoLabel()),
                                bChanged ? EAnnounceCue::Success : EAnnounceCue::None);
                }
            }

            void EditTrack(bool bNew)
            {
                const FSequenceTrack* const Track = bNew ? nullptr : Timeline.GetTrack();
                FString Actor = Track != nullptr ? Track->Actor : FString();
                if (bNew && Context.GetSelectedActors)
                {
                    // Lo habitual es querer mover lo que se acaba de elegir en el nivel.
                    const TArray<AActor*> Selected = Context.GetSelectedActors();
                    Actor = Selected.empty() ? FString() : Selected.back()->GetName().ToString();
                }
                const TArray<FSequenceActorChoice> Actors = GetActors();
                const ESequenceTrackType Type = Track != nullptr ? Track->Type : ESequenceTrackType::Transform;
                const FString Title = (bNew ? FARO_TEXT("Cinematica", "TituloPistaNueva", "Pista nueva") : FARO_TEXT("Cinematica", "TituloPista", "Actor de la pista")).ToString();
                RunEdit(
                    [&]
                    {
                        return RunSequenceTrackDialog(GetOwner(), Context.Font, Title, Actors, Type, Actor, !bNew,
                                                      [this, bNew](ESequenceTrackType NewType, const FString& NewActor)
                                                      { return bNew ? Timeline.AddTrack(NewType, NewActor) : Timeline.SetTrackActor(NewActor); });
                    });
            }

            void Capture(const AActor& Actor, FSequenceKey& Key) const
            {
                const FTransform Transform = Actor.GetActorTransform();
                Key.Location = Transform.Translation;
                Key.Rotation = Transform.Rotation.Rotator();
                Key.Scale = Transform.Scale3D;
            }

            [[nodiscard]] FSequenceKey MakeKey()
            {
                EndPreview();
                FSequenceKey Key = Timeline.MakeKey();
                const FSequenceTrack& Track = *Timeline.GetTrack();
                if (Track.Keys.empty())
                {
                    // La primera: el actor donde está, o la primera cámara que haya.
                    if (const AActor* const Actor = Track.Type == ESequenceTrackType::Transform ? FindActor(Track.Actor) : nullptr)
                    {
                        Capture(*Actor, Key);
                    }
                    if (Track.Type == ESequenceTrackType::Camera)
                    {
                        const TArray<FSequenceActorChoice> Actors = GetActors();
                        const auto Camera = std::ranges::find(Actors, true, &FSequenceActorChoice::bCamera);
                        Key.Camera = Camera != Actors.end() ? Camera->Name : FString();
                    }
                }
                return Key;
            }

            void EditKey(const FSequenceKey& Key)
            {
                const FSequenceTrack& Track = *Timeline.GetTrack();
                FSequenceKeyChoices Choices;
                Choices.Actors = GetActors();
                AActor* const Actor = FindActor(Track.Actor);
                if (Track.Type == ESequenceTrackType::Transform && Actor != nullptr)
                {
                    Choices.Capture = [this, Actor](FSequenceKey& Out) { Capture(*Actor, Out); };
                }
                if (Track.Type == ESequenceTrackType::Audio)
                {
                    for (const EAssetType Type : {EAssetType::Sound, EAssetType::SoundCue})
                    {
                        for (const FAssetInfo* const Info : Context.Assets->GetAssets(Type))
                        {
                            Choices.Sounds.push_back(FString(Info->Path));
                        }
                    }
                }
                if (Track.Type == ESequenceTrackType::Event && Actor != nullptr)
                {
                    TArray<const UObject*> Objects{Actor};
                    Objects.insert(Objects.end(), Actor->GetComponents().begin(), Actor->GetComponents().end());
                    for (const UObject* const Object : Objects)
                    {
                        for (const FFunction* const Function : Object->GetClass().GetFunctions())
                        {
                            const FString Name = Function->GetName().ToString();
                            if (!Function->HasReturnValue() && Function->GetParameterCount() == 0 && !Function->IsConst() && std::ranges::find(Choices.Events, Name) == Choices.Events.end())
                            {
                                Choices.Events.push_back(Name);
                            }
                        }
                    }
                }
                const FString Title = FormatText(Key.Id == 0 ? FARO_TEXT("Cinematica", "TituloClaveNueva", "Clave nueva: {}") : FARO_TEXT("Cinematica", "TituloClave", "Clave: {}"),
                                                 Timeline.GetTrackName(Track));
                const ESequenceTrackType Type = Track.Type;
                RunEdit([&]
                        { return RunSequenceKeyDialog(GetOwner(), Context.Font, Title, Type, Key, Choices, [this](const FSequenceKey& New) { return Timeline.SaveKey(New); }); });
            }

            void CaptureKey()
            {
                EndPreview(); // lo que se guarda es dónde está de verdad, no dónde lo ha puesto la cinemática
                FSequenceKey Key = Timeline.GetKey() != nullptr ? *Timeline.GetKey() : Timeline.MakeKey();
                Capture(*FindActor(Timeline.GetTrack()->Actor), Key);
                const uint64 Before = Timeline.GetRevision();
                if (const FString Problem = Timeline.SaveKey(Key); !Problem.IsEmpty())
                {
                    Refresh();
                    Report(Problem, EAnnounceCue::Error);
                }
                else if (Timeline.GetRevision() == Before)
                {
                    Refresh();
                    ReportPosition(FARO_TEXT("Animacion", "SinCambios", "Sin cambios.").ToString());
                }
                else
                {
                    AfterEdit();
                }
            }

            void AddCamera()
            {
                EndPreview(); // la cámara nueva mira desde la vista propia del editor
                const FString Name = Context.AddCameraAtView();
                if (bOpen)
                {
                    Refresh();
                }
                Name.IsEmpty() ? Report(FARO_TEXT("Editor", "ActorNoCreado", "No se pudo crear el actor; el motivo está en el registro.").ToString(), EAnnounceCue::Error)
                               : Report(FormatText(FARO_TEXT("Cinematica", "CamaraCreada",
                                                             "Creada {} en el nivel, donde mira el Viewport. Ya se puede elegir en las claves de una pista de cámara. Se deshace desde el Viewport."),
                                                   Name),
                                        EAnnounceCue::Success);
            }

            void GoToTime()
            {
                const HWND Previous = GetFocus();
                const bool bAccepted = RunSequenceTimeDialog(GetOwner(), Context.Font, FARO_TEXT("Cinematica", "TituloIr", "Ir a un momento").ToString(),
                                                             FARO_TEXT("Cinematica", "DlgMomento", "&Momento, en segundos:"),
                                                             FARO_TEXT("Cinematica", "DlgIrAyuda", "Lleva el cursor a ese momento, sin cambiar de pista.").ToString(), Timeline.GetCursor(),
                                                             [this](int32 Frame) -> FString
                                                             {
                                                                 const int32 Duration = Timeline.GetSequence().Duration;
                                                                 if (Frame > Duration)
                                                                 {
                                                                     return FormatText(FARO_TEXT("Cinematica", "FueraDeTiempo",
                                                                                                 "La cinemática termina en {}. Alárgala antes o elige un momento anterior."),
                                                                                       DescribeSequenceTime(Duration));
                                                                 }
                                                                 Timeline.SetCursor(Frame);
                                                                 return {};
                                                             });
                if (bAccepted)
                {
                    Refresh();
                }
                ReturnFocus(Previous);
                if (bAccepted)
                {
                    // Al volver el foco, el lector ya dice la clave o la pista.
                    const FString Position = Timeline.DescribePosition();
                    if (const FString Rest = GetFocus() == TimelineWindow ? GetMissingTime() : Position; !Rest.IsEmpty())
                    {
                        ReportLater(Rest);
                    }
                    Context.SetStatus(Position, false);
                }
            }

            void ShowText(const FString& Title, const FString& Text)
            {
                const HWND Previous = GetFocus();
                ShowTextViewer(GetOwner(), Title, Text, Context.Font, Context.DpiScale);
                ReturnFocus(Previous);
            }

            void Check()
            {
                EndPreview();
                FSequenceActorTest HasActor;
                if (GetWorld() != nullptr)
                {
                    HasActor = [this](const FString& Name, bool bCamera)
                    {
                        const AActor* const Actor = FindActor(Name);
                        return Actor != nullptr && (!bCamera || Actor->FindComponentByClass<UCameraComponent>() != nullptr);
                    };
                }
                const TArray<FString> Problems = CheckSequence(Timeline.GetSequence(), HasActor, [this](const FString& Name) { return NameActor(Name); });
                Refresh();
                if (Problems.empty())
                {
                    Report(FARO_TEXT("Cinematica", "Correcta", "La cinemática está bien.").ToString(), EAnnounceCue::Success);
                    return;
                }
                FString Text;
                for (const FString& Problem : Problems)
                {
                    Text = Text.IsEmpty() ? Problem : FString::Printf("{}\r\n{}", Text, Problem);
                }
                ShowText(FormatText(FARO_TEXT("Cinematica", "TituloProblemas", "Problemas de la cinemática: {}"), Problems.size()), Text);
            }

            // --- Documento ----------------------------------------------------------------------------------
            void SetDocument(FLevelSequence Sequence, const FGuid& ItemId, const FString& Folder)
            {
                EndButton();
                StopPlaying();
                AssetId = ItemId;
                NewFolder = Folder;
                bOpen = true;
                ++Opened;
                Timeline.SetSequence(std::move(Sequence));
                Refresh();
                UpdateStatus();
                Context.ShowPanel(GetId());
            }

            void NewDocument(const FString& Folder)
            {
                if (!ConfirmDiscard())
                {
                    return;
                }
                SetDocument({}, {}, Folder);
                ReportLater(FARO_TEXT("Cinematica", "Creada", "Cinemática nueva de 5 segundos. Ctrl+E añade la primera pista.").ToString());
            }

            void OpenAsset(const FGuid& ItemId)
            {
                if (bOpen && AssetId == ItemId)
                {
                    Context.ShowPanel(GetId());
                }
                else
                {
                    if (!ConfirmDiscard())
                    {
                        return;
                    }
                    FAsset Asset;
                    FLevelSequence Sequence;
                    FString Error;
                    if (!Context.Assets->Load(ItemId, Asset, Error) || !ReadSequencePayload(Asset.Payload, Sequence, Error))
                    {
                        const FAssetInfo* const Info = Context.Assets->Find(ItemId);
                        ReportLater(FormatText(FARO_TEXT("Editor", "GrafoNoAbierto", "No se puede abrir {}: {}"), Info != nullptr ? FString(Info->GetName()) : FString(), Error),
                                    EAnnounceCue::Error);
                        return;
                    }
                    SetDocument(std::move(Sequence), ItemId, FString("/Game"));
                }
                ReportLater(FormatText(FARO_TEXT("Cinematica", "Abierta", "{}. Dura {}. Pistas: {}."), ShownStatus, DescribeSequenceTime(Timeline.GetSequence().Duration),
                                       Timeline.GetSequence().Tracks.size()));
            }

            bool Write(const FString& Path, const FGuid& ItemId, FString& OutError) const
            {
                FAsset Asset;
                Asset.Header.Id = ItemId;
                Asset.Header.Type = EAssetType::LevelSequence;
                Asset.Payload = WriteSequencePayload(Timeline.GetSequence());
                // Las dependencias avisan antes de borrar un sonido que se usa aquí, y lo llevan a lo cocinado.
                for (const FSequenceTrack& Track : Timeline.GetSequence().Tracks)
                {
                    for (const FSequenceKey& Key : Track.Keys)
                    {
                        const FAssetInfo* const Info =
                            Track.Type != ESequenceTrackType::Audio || Key.Sound.IsEmpty() ? nullptr : Context.Assets->FindByReference(Key.Sound.View());
                        if (Info != nullptr && std::ranges::find(Asset.Header.Dependencies, Info->Header.Id, &FAssetDependency::Id) == Asset.Header.Dependencies.end())
                        {
                            Asset.Header.Dependencies.push_back({Info->Header.Id, Info->Path});
                        }
                    }
                }
                return Context.Assets->Save(Path, Asset, OutError);
            }

            // Falso si no se ha guardado, también si se ha cancelado al pedir el nombre.
            bool Save()
            {
                const FAssetInfo* const Info = AssetId.IsValid() ? Context.Assets->Find(AssetId) : nullptr;
                FString Error;
                if (Info != nullptr)
                {
                    if (!Write(FString(Info->Path), AssetId, Error))
                    {
                        ReportLater(FormatText(FARO_TEXT("Editor", "GrafoNoGuardado", "No se ha podido guardar {}: {}"), GetAssetName(), Error), EAnnounceCue::Error);
                        return false;
                    }
                }
                else if (!SaveWithName())
                {
                    return false;
                }
                Timeline.MarkSaved();
                Context.OnAssetsChanged.Broadcast(); // el Content Browser lo enseña, y aquí se actualiza el estado
                ReportLater(FormatText(FARO_TEXT("Editor", "GrafoGuardado", "Guardado {}."), GetAssetName()), EAnnounceCue::Success);
                return true;
            }

            bool SaveWithName()
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Cinematica", "GuardarTitulo", "Guardar la cinemática").ToString();
                Desc.Label = FormatText(FARO_TEXT("Cinematica", "GuardarNombre", "Nombre de la cinemática, en la carpeta {}"), NewFolder);
                Desc.Accept = FARO_TEXT("Editor", "GrafoBtnGuardar", "Guardar").ToString();
                Desc.Help = FARO_TEXT("Editor", "GrafoGuardarAyuda", "El nombre propuesto vale. Se puede cambiar después en el Content Browser.").ToString();
                const FString Base = FARO_TEXT("Cinematica", "NombreBase", "Cinematica").ToString();
                Desc.Value = Base;
                for (int32 Number = 2; Context.Assets->FindByPath(FString::Printf("{}/{}", NewFolder, Desc.Value).View()) != nullptr; ++Number)
                {
                    Desc.Value = FString::Printf("{} {}", Base, Number);
                }
                Desc.Apply = [&](const FString& Value) -> FString
                {
                    const FString Name = Value.TrimStartAndEnd();
                    FString Error;
                    if (!ValidateAssetName(Name.View(), Error))
                    {
                        return Error;
                    }
                    const FString Path = FString::Printf("{}/{}", NewFolder, Name);
                    if (Context.Assets->FindByPath(Path.View()) != nullptr)
                    {
                        return FormatText(FARO_TEXT("Editor", "GrafoNombreUsado", "Ya hay un recurso llamado {} en esa carpeta."), Name);
                    }
                    const FGuid ItemId = FGuid::NewGuid();
                    if (!Write(Path, ItemId, Error))
                    {
                        return Error;
                    }
                    AssetId = ItemId;
                    return {};
                };
                const HWND Previous = GetFocus();
                const bool bAccepted = RunNameDialog(GetOwner(), Desc, Context.Font);
                ReturnFocus(Previous);
                return bAccepted;
            }

            // Verdadero si se puede cambiar de cinemática o cerrar el editor sin perder nada que se quiera.
            bool ConfirmDiscard()
            {
                if (!bOpen || !Timeline.IsModified())
                {
                    return true;
                }
                StopPlaying();
                const HWND Previous = GetFocus();
                const std::wstring Text = FormatText(FARO_TEXT("Editor", "GrafoPreguntaGuardar", "{} tiene cambios sin guardar. ¿Quieres guardarlos?"), GetAssetName()).ToWide();
                const std::wstring Title = FARO_TEXT("Cinematica", "GuardarTitulo", "Guardar la cinemática").ToString().ToWide();
                const int Answer = MessageBoxW(GetOwner(), Text.c_str(), Title.c_str(), MB_YESNOCANCEL | MB_ICONWARNING);
                ReturnFocus(Previous);
                return Answer == IDNO || (Answer == IDYES && Save());
            }

            HWND Status = nullptr;
            TArray<std::pair<HWND, ESequenceAction>> Buttons;
            HWND TimelineWindow = nullptr;
            FTimelineRenderer Renderer;
            FSequenceTimeline Timeline;
            std::unique_ptr<AccessibilityKit::FAccessibleScene> Scene;
            FDelegateHandle AssetsHandle;
            FDelegateHandle UnloadingHandle;

            bool bOpen = false;
            FGuid AssetId;     // sin valor: aún no se ha guardado nunca
            FString NewFolder; // dónde guardar una nueva
            uint64 Opened = 0; // cuántas se han abierto
            FString ShownStatus;
            FString ShownPlay;
            FString ShownEmpty;

            TArray<uint64> Items; // los elementos de la línea de tiempo, en el orden en que se leen
            TArray<FString> Names;
            uint64 KnownRevision = 0;
            bool bEverRefreshed = false;
            uint64 KnownFocus = 0;
            bool bFocusSpoken = false; // el último Refresh ha llevado el foco del lector a otro elemento

            FSequencePreview Preview;
            bool bPreview = true;
            bool bPlaying = false;
            float PlayFrame = 0.0f;
            FString LastSaid;
            std::map<int32, Audio::FSoundHandle> Sounds; // por pista
            Audio::FSoundCueState CueState;

            int Held = 0; // botón del ratón pulsado sobre la línea de tiempo (VK_*)
            FVector2 PanFrom;
            bool bPanned = false;
        };

        LRESULT CALLBACK TimelineWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<const CREATESTRUCTW*>(LParam)->lpCreateParams));
            }
            auto* const Panel = reinterpret_cast<FSequencerPanel*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            LRESULT Result = 0;
            if (Panel != nullptr && Panel->HandleTimelineMessage(Message, WParam, LParam, Result))
            {
                return Result;
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }
    }

    std::unique_ptr<FEditorPanel> CreateSequencerPanel(FEditorContext& Context) { return std::make_unique<FSequencerPanel>(EEditorPanelId::Sequencer, Context); }
}
