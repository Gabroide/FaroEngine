// AnimationPanel.cpp — panel Animación (etapa 13B): editar y probar máquinas de estados.
//
// Dos vistas de lo mismo: un árbol nativo, pensado para usarlo sin ver la pantalla, y un lienzo Direct2D cuyos
// estados y transiciones son elementos de UI Automation. La selección y el historial están en FAnimCanvas, que
// no sabe de ventanas; aquí se traducen teclas, ratón y mensajes, y se avisa a los lectores de lo que cambia.
//
// PRUEBA: aparece una lista con los parámetros. Al cambiarlos, la máquina corre con el mismo código que en el
// juego, se dice cada cambio de estado con su motivo y suenan los avisos. El nivel no se toca.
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
#include "Animation/AnimCanvas.h"
#include "Animation/AnimSession.h"
#include "Animation/AnimTree.h"
#include "Assets/AssetRegistry.h"
#include "Assets/SkeletalMeshLibrary.h"
#include "Assets/SoundLibrary.h"
#include "Dialogs/AnimDialogs.h"
#include "Dialogs/AssetPickerDialog.h"
#include "Dialogs/GraphDialogs.h"
#include "Dialogs/NameDialog.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorTheme.h"

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")

namespace Faro::Editor
{
    using AccessibilityKit::EAnnounceCue;
    using Microsoft::WRL::ComPtr;

    namespace
    {
        constexpr wchar_t CanvasClassName[] = L"FaroEditorAnimCanvas";
        constexpr int IdCanvas = 700;
        constexpr int IdTree = 701;
        constexpr int IdValues = 702;
        constexpr int IdProblems = 703;
        constexpr int FirstButtonId = 710;
        constexpr float ZoomFactor = 1.2f;
        constexpr float PanStepDip = 60.0f;

        LRESULT CALLBACK CanvasWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam);

        bool RegisterCanvasClass()
        {
            static const bool bRegistered = []
            {
                WNDCLASSEXW Class = {};
                Class.cbSize = sizeof(Class);
                Class.style = CS_DBLCLKS;
                Class.lpfnWndProc = CanvasWindowProc;
                Class.hInstance = GetModuleHandleW(nullptr);
                Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
                Class.lpszClassName = CanvasClassName;
                return RegisterClassExW(&Class) != 0;
            }();
            return bRegistered;
        }

        [[nodiscard]] D2D1_COLOR_F ToColor(EThemeColor Color)
        {
            const COLORREF Value = Theme::GetColor(Color);
            return {GetRValue(Value) / 255.0f, GetGValue(Value) / 255.0f, GetBValue(Value) / 255.0f, 1.0f};
        }
        [[nodiscard]] D2D1_POINT_2F ToPoint(const FVector2& Point) { return {Point.X, Point.Y}; }
        [[nodiscard]] D2D1_RECT_F ToRect(const FGraphRect& Rect) { return {Rect.X, Rect.Y, Rect.Right(), Rect.Bottom()}; }
        [[nodiscard]] FVector2 GetMouse(LPARAM LParam) { return {static_cast<float>(GET_X_LPARAM(LParam)), static_cast<float>(GET_Y_LPARAM(LParam))}; }

        // El marco de foco de los botones y las listas lo dibuja el panel, alrededor.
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

        // --- Dibujo ---------------------------------------------------------------------------------------
        // Nada se distingue solo por el color: lo elegido lleva el borde grueso, lo inicial y lo que está en
        // marcha se escriben, y los problemas llevan un signo.
        class FAnimRenderer
        {
        public:
            // Devuelve cuántos píxeles mide una unidad del lienzo sin zoom.
            float SetFont(HFONT Font)
            {
                LOGFONTW Description = {};
                GetObjectW(Font, sizeof(Description), &Description);
                if (!DirectWrite && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                                               reinterpret_cast<IUnknown**>(DirectWrite.ReleaseAndGetAddressOf()))))
                {
                    return 1.0f;
                }
                Format.Reset();
                if (FAILED(DirectWrite->CreateTextFormat(Description.lfFaceName, nullptr, static_cast<DWRITE_FONT_WEIGHT>(std::clamp(Description.lfWeight, 100L, 900L)),
                                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, FAnimCanvas::NominalFontSize, L"", &Format)))
                {
                    return 1.0f;
                }
                Format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                Format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                ComPtr<IDWriteInlineObject> Ellipsis;
                if (SUCCEEDED(DirectWrite->CreateEllipsisTrimmingSign(Format.Get(), &Ellipsis)))
                {
                    const DWRITE_TRIMMING Trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
                    Format->SetTrimming(&Trimming, Ellipsis.Get());
                }
                return static_cast<float>(std::abs(Description.lfHeight)) / FAnimCanvas::NominalFontSize;
            }

            // Falso si Direct2D no está disponible.
            bool Draw(HWND Window, const FAnimCanvas& Canvas, const FAnimMarks& Marks, const FString& EmptyText)
            {
                RECT Client = {};
                GetClientRect(Window, &Client);
                const D2D1_SIZE_U Size{static_cast<UINT32>(Client.right), static_cast<UINT32>(Client.bottom)};
                if (!Prepare(Window, Size))
                {
                    return false;
                }
                Target->BeginDraw();
                Target->SetTransform(D2D1::Matrix3x2F::Identity());
                Target->Clear(ToColor(EThemeColor::Window));
                const float Scale = Canvas.GetScale();
                if (EmptyText.IsEmpty())
                {
                    const FVector2 Offset = Canvas.ToScreen({0, 0});
                    Target->SetTransform(D2D1::Matrix3x2F::Scale(Scale, Scale) * D2D1::Matrix3x2F::Translation(Offset.X, Offset.Y));
                    DrawContent(Canvas, Marks);
                }
                else
                {
                    Target->SetTransform(D2D1::Matrix3x2F::Scale(Scale, Scale));
                    Format->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
                    DrawString(EmptyText, {16.0f, 16.0f, static_cast<float>(Size.width) / Scale - 32.0f, static_cast<float>(Size.height) / Scale - 32.0f},
                               EThemeColor::WindowText);
                    Format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                }
                Target->SetTransform(D2D1::Matrix3x2F::Identity());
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
                if (!Dashed)
                {
                    Factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER, 10.0f,
                                                                           D2D1_DASH_STYLE_DASH),
                                               nullptr, 0, &Dashed);
                }
                // 96 PPP fijos: aquí una unidad es un píxel y la escala la pone el lienzo.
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
            void DrawString(const FString& Text, const FGraphRect& Rect, EThemeColor Color)
            {
                const std::wstring Wide = Text.ToWide();
                Target->DrawText(Wide.c_str(), static_cast<UINT32>(Wide.size()), Format.Get(), ToRect(Rect), Use(Color), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            }

            void DrawArrow(const FVector2& From, const FVector2& To, EThemeColor Color, float Width, bool bDashed = false)
            {
                const FVector2 Offset = To - From;
                const float Length = std::sqrt(Offset.X * Offset.X + Offset.Y * Offset.Y);
                if (Length < 1.0f)
                {
                    return;
                }
                const FVector2 Along = Offset / Length;
                const FVector2 Side{-Along.Y, Along.X};
                const float Head = 9.0f + Width;
                const FVector2 Base = To - Along * Head;
                Target->DrawLine(ToPoint(From), ToPoint(Base), Use(Color), Width, bDashed ? Dashed.Get() : nullptr);
                ComPtr<ID2D1PathGeometry> Path;
                ComPtr<ID2D1GeometrySink> Sink;
                if (SUCCEEDED(Factory->CreatePathGeometry(&Path)) && SUCCEEDED(Path->Open(&Sink)))
                {
                    Sink->BeginFigure(ToPoint(To), D2D1_FIGURE_BEGIN_FILLED);
                    Sink->AddLine(ToPoint(Base + Side * Head * 0.55f));
                    Sink->AddLine(ToPoint(Base - Side * Head * 0.55f));
                    Sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    if (SUCCEEDED(Sink->Close()))
                    {
                        Target->FillGeometry(Path.Get(), Use(Color));
                    }
                }
            }

            void DrawContent(const FAnimCanvas& Canvas, const FAnimMarks& Marks)
            {
                // Nunca menos de un píxel, por mucho que se aleje la vista.
                const float Thin = std::max(1.5f, 1.0f / Canvas.GetScale());
                const float Thick = std::max(4.0f, 3.0f / Canvas.GetScale());
                const TArray<FAnimWire> Wires = Canvas.GetWires();
                for (const FAnimWire& Wire : Wires)
                {
                    const bool bSelected = Canvas.IsSelected(EAnimItem::Transition, Wire.Id);
                    DrawArrow(Wire.Start, Wire.End, bSelected ? EThemeColor::Highlight : EThemeColor::WindowText, bSelected ? Thick : Thin);
                }
                for (const FAnimState& State : Canvas.GetMachine().States)
                {
                    DrawState(Canvas, State, Marks, Thin, Thick);
                }
                for (const FAnimWire& Wire : Wires) // después: el número se lee aunque pase por encima de algo
                {
                    const bool bSelected = Canvas.IsSelected(EAnimItem::Transition, Wire.Id);
                    Fill(Wire.Label, bSelected ? EThemeColor::Highlight : EThemeColor::Window);
                    Stroke(Wire.Label, bSelected ? EThemeColor::Highlight : EThemeColor::WindowText, bSelected ? Thick : Thin);
                    const FString Text = FString::Printf("{}{}", Wire.Priority, Marks.Faulty.contains(Wire.Id) ? "!" : "");
                    DrawString(Text, {Wire.Label.X + (Text.Len() > 1 ? 8.0f : 13.0f), Wire.Label.Y, Wire.Label.Width - 8.0f, Wire.Label.Height},
                               bSelected ? EThemeColor::HighlightText : EThemeColor::WindowText);
                }
                if (const FAnimState* const From = Canvas.GetMachine().FindState(Canvas.GetPendingWire()))
                {
                    DrawArrow(FAnimCanvas::GetConnectorRect(*From).Center(), Canvas.GetMousePosition(), EThemeColor::Highlight, Thick, true);
                }
            }

            void DrawState(const FAnimCanvas& Canvas, const FAnimState& State, const FAnimMarks& Marks, float Thin, float Thick)
            {
                const FGraphRect Rect = FAnimCanvas::GetStateRect(State);
                const FGraphRect Header{Rect.X, Rect.Y, Rect.Width, FAnimCanvas::HeaderHeight};
                const bool bSelected = Canvas.IsSelected(EAnimItem::State, State.Id);
                const bool bRunning = Marks.Running == State.Id;
                const bool bFaulty = Marks.Faulty.contains(State.Id);
                Fill(Rect, EThemeColor::Window);
                Fill(Header, bSelected ? EThemeColor::Highlight : EThemeColor::Face);
                DrawString(State.Name, {Header.X + 10.0f, Header.Y, Header.Width - (bFaulty ? 40.0f : 20.0f), Header.Height},
                           bSelected ? EThemeColor::HighlightText : EThemeColor::FaceText);
                Target->DrawLine({Header.X, Header.Bottom()}, {Header.Right(), Header.Bottom()}, Use(EThemeColor::WindowText), Thin);

                FString Clips;
                for (const FAnimSample& Sample : State.Samples)
                {
                    Clips = Clips.IsEmpty() ? Sample.Clip : FString::Printf("{} + {}", Clips, Sample.Clip);
                }
                const FGraphRect Connector = FAnimCanvas::GetConnectorRect(State);
                const float TextWidth = Connector.X - Rect.X - 14.0f;
                DrawString(Clips, {Rect.X + 10.0f, Header.Bottom() + 2.0f, TextWidth, 21.0f}, EThemeColor::WindowText);
                const bool bEntry = Canvas.GetMachine().EntryState == State.Id;
                const FText Note = bRunning ? FARO_TEXT("Animacion", "LienzoEnMarcha", "En marcha") : bEntry ? FARO_TEXT("Animacion", "LienzoInicial", "Inicial") : FText();
                DrawString(Note.ToString(), {Rect.X + 10.0f, Header.Bottom() + 23.0f, TextWidth, 21.0f}, EThemeColor::WindowText);

                Stroke(Connector, EThemeColor::WindowText, Thin);
                DrawArrow({Connector.X + 5.0f, Connector.Center().Y}, {Connector.Right() - 5.0f, Connector.Center().Y}, EThemeColor::WindowText, Thin);
                Stroke(Rect, bSelected ? EThemeColor::Highlight : EThemeColor::WindowText, bSelected ? Thick : Thin);
                if (bRunning) // un segundo marco, separado
                {
                    Stroke({Rect.X - 7.0f, Rect.Y - 7.0f, Rect.Width + 14.0f, Rect.Height + 14.0f}, EThemeColor::WindowText, Thick);
                }
                if (bFaulty)
                {
                    const FGraphRect Sign{Header.Right() - 24.0f, Header.Y + 6.0f, 18.0f, 18.0f};
                    Fill(Sign, EThemeColor::WindowText);
                    DrawString("!", {Sign.X + 7.0f, Sign.Y, 11.0f, Sign.Height}, EThemeColor::Window);
                }
            }

            ComPtr<ID2D1Factory> Factory;
            ComPtr<IDWriteFactory> DirectWrite;
            ComPtr<IDWriteTextFormat> Format;
            ComPtr<ID2D1StrokeStyle> Dashed;
            ComPtr<ID2D1HwndRenderTarget> Target;
            ComPtr<ID2D1SolidColorBrush> Brush;
        };

        // --- Panel ----------------------------------------------------------------------------------------
        class FAnimationPanel final : public FEditorPanel, public AccessibilityKit::ISceneItemSource
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FAnimationPanel() override
            {
                Context.AnimAction = nullptr;
                Context.CanAnimAction = nullptr;
                Context.DescribeAnimProblem = nullptr;
                Context.GetAnimStepLabel = nullptr;
                Context.EditAnimation = nullptr;
                Context.NewAnimation = nullptr;
                Context.ConfirmCloseAnimation = nullptr;
                Context.OnAssetsChanged.Remove(AssetsHandle);
                // La ventana sobrevive a esta parte del objeto (la destruye la clase base).
                if (CanvasWindow != nullptr && IsWindow(CanvasWindow))
                {
                    DestroyWindow(CanvasWindow);
                }
            }

            bool HandleEscape() override
            {
                if (!Canvas.CancelGesture())
                {
                    if (!Session.IsRunning())
                    {
                        return false;
                    }
                    StopTest(); // primero termina la prueba; otro Esc vuelve al viewport
                    return true;
                }
                EndButton();
                Refresh();
                Report(FARO_TEXT("Editor", "GrafoCancelado", "Cancelado.").ToString());
                return true;
            }
            bool HandleDragKey(UINT Key) override { return Key == VK_ESCAPE && Held != 0 && HandleEscape(); }

            void ApplyFont() override
            {
                Canvas.SetBaseScale(Renderer.SetFont(Context.Font));
                FEditorPanel::ApplyFont();
                SendMessageW(Values, LB_SETITEMHEIGHT, 0, GetLineHeight());
                SendMessageW(ProblemList, LB_SETITEMHEIGHT, 0, GetLineHeight());
                Theme::ApplyToWindowTree(Hwnd);
                InvalidateRect(CanvasWindow, nullptr, FALSE);
            }

            void RememberFocus(HWND Focused) override
            {
                if (Focused == Tree || Focused == CanvasWindow)
                {
                    bTreeView = Focused == Tree;
                }
                FEditorPanel::RememberFocus(Focused);
            }

            DWORD Tick(double DeltaSeconds) override
            {
                if (!Session.IsRunning())
                {
                    return INFINITE;
                }
                Session.Tick(static_cast<float>(std::min(DeltaSeconds, 0.1))); // tras un diálogo no se salta el tiempo de golpe
                SinceChange += DeltaSeconds;
                HandleSession(FString());
                return 15;
            }

            // --- AccessibilityKit::ISceneItemSource: cada estado seguido de sus transiciones -----------------
            int32 GetSceneItemCount() override { return static_cast<int32>(Items.size()); }
            uint64 GetSceneItemId(int32 Index) override { return Index >= 0 && Index < GetSceneItemCount() ? MakeItemId(Items[static_cast<size_t>(Index)].Id) : 0; }
            bool CanSceneItemsHaveFocus() override { return true; }
            uint64 GetFocusedSceneItem() override
            {
                const FAnimRef& Item = Canvas.GetSelection();
                return Item.Kind == EAnimItem::State || Item.Kind == EAnimItem::Transition ? MakeItemId(Item.Id) : 0;
            }

            bool GetSceneItemInfo(uint64 Item, AccessibilityKit::FSceneItemInfo& OutInfo) override
            {
                const FAnimRef Ref = FindItem(Item);
                if (Ref.Kind == EAnimItem::None)
                {
                    return false;
                }
                const FString Marks = DescribeAnimMarks(GetMarks(), Ref);
                OutInfo.Name = Marks.IsEmpty() ? Canvas.GetItemName(Ref) : FString::Printf("{}, {}", Canvas.GetItemName(Ref), Marks);
                OutInfo.HelpText = Canvas.Describe(Ref);
                OutInfo.bSelected = Canvas.GetSelection() == Ref;
                FGraphRect Rect;
                if (Ref.Kind == EAnimItem::State)
                {
                    OutInfo.TypeName = FARO_TEXT("Animacion", "TipoEstado", "estado").ToString();
                    Rect = FAnimCanvas::GetStateRect(*Canvas.GetMachine().FindState(Ref.Id));
                }
                else
                {
                    OutInfo.TypeName = FARO_TEXT("Animacion", "TipoTransicion", "transición").ToString();
                    for (const FAnimWire& Wire : Canvas.GetWires())
                    {
                        Rect = Wire.Id == Ref.Id ? Wire.Label : Rect;
                    }
                }
                for (const FAnimProblem& Problem : Problems)
                {
                    if (Problem.Item == Ref.Id)
                    {
                        OutInfo.HelpText = FString::Printf("{} {}", DescribeProblem(Problem), OutInfo.HelpText);
                    }
                }
                const FVector2 TopLeft = Canvas.ToScreen({Rect.X, Rect.Y});
                const FVector2 BottomRight = Canvas.ToScreen({Rect.Right(), Rect.Bottom()});
                const float Left = std::max(TopLeft.X, 0.0f);
                const float Top = std::max(TopLeft.Y, 0.0f);
                const float Right = std::min(BottomRight.X, Canvas.GetViewSize().X);
                const float Bottom = std::min(BottomRight.Y, Canvas.GetViewSize().Y);
                OutInfo.bOnScreen = IsWindowVisible(CanvasWindow) && Right - Left >= 1.0f && Bottom - Top >= 1.0f;
                if (OutInfo.bOnScreen)
                {
                    POINT Origin{0, 0};
                    ClientToScreen(CanvasWindow, &Origin);
                    OutInfo.Left = Origin.x + static_cast<int32>(Left);
                    OutInfo.Top = Origin.y + static_cast<int32>(Top);
                    OutInfo.Width = static_cast<int32>(Right - Left);
                    OutInfo.Height = static_cast<int32>(Bottom - Top);
                }
                return true;
            }

            void SelectSceneItem(uint64 Item, AccessibilityKit::ESceneSelectOp Op) override
            {
                const FAnimRef Ref = FindItem(Item);
                if (Ref.Kind == EAnimItem::None || Canvas.IsDragging() || Op == AccessibilityKit::ESceneSelectOp::Remove)
                {
                    return; // solo hay un elegido: añadir es elegir, y quitarlo no lleva a ningún sitio
                }
                Canvas.Select(Ref);
                Canvas.RevealSelection();
                Refresh();
            }

            // Mensajes del lienzo. Falso si los debe tratar Windows.
            bool HandleCanvasMessage(UINT Message, WPARAM WParam, LPARAM LParam, LRESULT& OutResult)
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
                case WM_ERASEBKGND: OutResult = 1; return true;
                case WM_PAINT: PaintCanvas(); return true;
                case WM_SIZE:
                    Canvas.SetViewSize({static_cast<float>(LOWORD(LParam)), static_cast<float>(HIWORD(LParam))});
                    if (bFramePending && LOWORD(LParam) > 0 && HIWORD(LParam) > 0)
                    {
                        bFramePending = false;
                        FrameOnOpen();
                    }
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                    return true;
                case WM_SETFOCUS:
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                    if (Scene)
                    {
                        Scene->NotifyFocusChanged(); // el lector va al estado actual y no se queda en el lienzo
                    }
                    return false;
                case WM_KILLFOCUS: InvalidateRect(CanvasWindow, nullptr, FALSE); return false;
                case WM_KEYDOWN: return OnCanvasKey(static_cast<UINT>(WParam), (LParam & (1 << 30)) != 0);
                case WM_LBUTTONDOWN:
                case WM_LBUTTONDBLCLK:
                    SetFocus(CanvasWindow);
                    if (bOpen && Held == 0)
                    {
                        Held = VK_LBUTTON;
                        SetCapture(CanvasWindow);
                        OnGesture(Message == WM_LBUTTONDBLCLK ? Canvas.DoubleClick(GetMouse(LParam)) : Canvas.MouseDown(GetMouse(LParam), Session.IsRunning()));
                    }
                    return true;
                case WM_LBUTTONUP:
                    if (Held == VK_LBUTTON)
                    {
                        EndButton();
                        OnGesture(Canvas.MouseUp(GetMouse(LParam)));
                    }
                    return true;
                case WM_RBUTTONDOWN:
                case WM_MBUTTONDOWN:
                    SetFocus(CanvasWindow);
                    if (bOpen && Held == 0)
                    {
                        Held = Message == WM_RBUTTONDOWN ? VK_RBUTTON : VK_MBUTTON;
                        PanFrom = GetMouse(LParam);
                        bPanned = false;
                        SetCapture(CanvasWindow);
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
                    Canvas.SelectUnderMouse(PanFrom);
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
                            Canvas.Pan(Delta);
                            PanFrom = Mouse;
                            InvalidateRect(CanvasWindow, nullptr, FALSE);
                        }
                    }
                    else if (bOpen && Canvas.MouseMove(Mouse))
                    {
                        InvalidateRect(CanvasWindow, nullptr, FALSE);
                    }
                    return true;
                }
                case WM_CONTEXTMENU:
                    if (LParam == -1)
                    {
                        // Con el teclado, junto a lo elegido y no en la esquina del lienzo.
                        AccessibilityKit::FSceneItemInfo Info;
                        if (GetSceneItemInfo(GetFocusedSceneItem(), Info) && Info.bOnScreen)
                        {
                            SendMessageW(Hwnd, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(CanvasWindow), MAKELPARAM(Info.Left, Info.Top + Info.Height));
                            return true;
                        }
                    }
                    return false;
                case WM_CAPTURECHANGED:
                    if (Held != 0) // la ha quitado otra ventana, no nosotros
                    {
                        Held = 0;
                        Canvas.CancelGesture();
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
                        Canvas.Pan({Message == WM_MOUSEHWHEEL ? -Step : Step, 0.0f});
                    }
                    else
                    {
                        POINT Mouse{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                        ScreenToClient(CanvasWindow, &Mouse);
                        Canvas.SetZoom(Canvas.GetZoom() * std::pow(ZoomFactor, Notches), {static_cast<float>(Mouse.x), static_cast<float>(Mouse.y)});
                    }
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                    return true;
                }
                default: return false;
                }
            }

        protected:
            FText GetDescription() const override
            {
                return FARO_TEXT("Animacion", "PanelAyuda",
                                 "Decide qué animación se ve en cada momento con una máquina de estados: cada estado reproduce un clip o mezcla varios, y las transiciones dicen "
                                 "cuándo se pasa de uno a otro. A la izquierda está contada como árbol y a la derecha dibujada; lo elegido es lo mismo en los dos, y Ctrl+T "
                                 "cambia entre ellos. Con el teclado: Ctrl+E añade un estado, Ctrl+J una transición, Ctrl+M un aviso como un paso, Intro edita lo elegido y Supr lo "
                                 "elimina. Con el ratón: doble clic edita, y para unir dos estados se pulsa la flecha de la esquina de uno y después el otro. F5 la prueba, F7 "
                                 "la comprueba y Ctrl+S la guarda. Todas las órdenes están en el menú Animación.");
            }

            void OnCreate() override
            {
                Status = CreateLabel(FString());
                SetWindowLongPtrW(Status, GWL_STYLE, GetWindowLongPtrW(Status, GWL_STYLE) & ~static_cast<LONG_PTR>(SS_CENTERIMAGE)); // puede ocupar varias líneas
                struct FButton
                {
                    EAnimAction Action;
                    FText Label;
                    FText Help;
                };
                const FButton Defined[] = {
                    {EAnimAction::New, FARO_TEXT("Animacion", "BtnNueva", "Nueva"), FARO_TEXT("Animacion", "BtnNuevaAyuda", "Empieza una máquina de estados vacía.")},
                    {EAnimAction::NewSample, FARO_TEXT("Animacion", "BtnEjemplo", "Nueva de ejemplo"),
                     FARO_TEXT("Animacion", "BtnEjemploAyuda", "Empieza con Reposo, Andar, Correr y Saltar ya hechos para el personaje de ejemplo.")},
                    {EAnimAction::AddState, FARO_TEXT("Animacion", "BtnEstado", "Añadir estado"), FARO_TEXT("Animacion", "BtnEstadoAyuda", "Crea un estado con su clip.")},
                    {EAnimAction::AddTransition, FARO_TEXT("Animacion", "BtnTransicion", "Añadir transición"),
                     FARO_TEXT("Animacion", "BtnTransicionAyuda", "Une el estado elegido con otro y pide las condiciones.")},
                    {EAnimAction::AddNotify, FARO_TEXT("Animacion", "BtnAviso", "Añadir aviso"),
                     FARO_TEXT("Animacion", "BtnAvisoAyuda", "Crea algo que ocurre en un momento de un clip, como el sonido de un paso.")},
                    {EAnimAction::AddParameter, FARO_TEXT("Animacion", "BtnParametro", "Añadir parámetro"),
                     FARO_TEXT("Animacion", "BtnParametroAyuda", "Crea un valor que el juego puede cambiar y las condiciones pueden mirar.")},
                    {EAnimAction::Edit, FARO_TEXT("Animacion", "BtnEditar", "Editar"), FARO_TEXT("Animacion", "BtnEditarAyuda", "Abre los datos de lo elegido.")},
                    {EAnimAction::Check, FARO_TEXT("Animacion", "BtnComprobar", "Comprobar"),
                     FARO_TEXT("Animacion", "BtnComprobarAyuda", "Busca lo que falta o no encaja y lo enseña en una lista.")},
                    {EAnimAction::Save, FARO_TEXT("Animacion", "BtnGuardar", "Guardar"), FARO_TEXT("Animacion", "BtnGuardarAyuda", "La guarda como recurso del juego.")},
                    {EAnimAction::Test, FARO_TEXT("Animacion", "BtnProbar", "Probar"),
                     FARO_TEXT("Animacion", "BtnProbarAyuda", "La pone en marcha aquí mismo, sin tocar el nivel, para cambiar los valores a mano.")},
                    {EAnimAction::ValueDown, FARO_TEXT("Animacion", "BtnBajar", "Bajar valor"),
                     FARO_TEXT("Animacion", "BtnBajarAyuda", "Baja un paso el valor elegido en la lista de la prueba, o lo pone en no.")},
                    {EAnimAction::ValueUp, FARO_TEXT("Animacion", "BtnSubir", "Subir valor"),
                     FARO_TEXT("Animacion", "BtnSubirAyuda", "Sube un paso el valor elegido en la lista de la prueba, o lo pone en sí.")},
                    {EAnimAction::TestStop, FARO_TEXT("Animacion", "BtnDetener", "Detener la prueba"), FARO_TEXT("Animacion", "BtnDetenerAyuda", "Termina la prueba.")},
                    {EAnimAction::Frame, FARO_TEXT("Animacion", "BtnEncuadrar", "Ver entera"),
                     FARO_TEXT("Animacion", "BtnEncuadrarAyuda", "Ajusta la vista del lienzo para que se vean todos los estados.")},
                };
                for (const FButton& Item : Defined)
                {
                    const FString Label = Item.Label.ToString();
                    HWND Button = CreateChild(L"BUTTON", WS_TABSTOP | BS_PUSHBUTTON, 0, FirstButtonId + static_cast<int>(Buttons.size()), Label, Label);
                    AccessibilityKit::SetContextHelp(Button, Item.Help.ToString());
                    SetWindowSubclass(Button, FocusFrameProc, 1, 0);
                    Buttons.push_back({Button, Item.Action});
                }

                const FString ValuesName = FARO_TEXT("Animacion", "ListaValores", "Valores de la prueba").ToString();
                ValuesLabel = CreateLabel(ValuesName);
                Values = CreateChild(L"LISTBOX", WS_TABSTOP | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, IdValues, ValuesName);
                AccessibilityKit::SetContextHelp(Values, FARO_TEXT("Animacion", "ListaValoresAyuda",
                                                                   "Los parámetros de la máquina, como si los pusiera el juego. Arriba y abajo eligen uno; derecha lo sube o lo pone en "
                                                                   "sí, izquierda lo baja o lo pone en no, e Intro o doble clic piden el valor. También con los botones Subir valor y Bajar "
                                                                   "valor. Cada cambio de estado se dice con su motivo.")
                                                             .ToString());
                SetWindowSubclass(Values, FocusFrameProc, 1, 0);
                SetWindowSubclass(Values, ListProc, 2, reinterpret_cast<DWORD_PTR>(this));

                Tree = CreateChild(WC_TREEVIEWW, WS_TABSTOP | WS_BORDER | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS, 0, IdTree,
                                   FARO_TEXT("Animacion", "Arbol", "Árbol de la máquina de estados").ToString());
                AccessibilityKit::SetContextHelp(
                    Tree, FARO_TEXT("Animacion", "ArbolAyuda",
                                    "La misma máquina que el lienzo, contada por filas: la malla, los estados con sus transiciones debajo en el orden en que se miran, los parámetros y los "
                                    "avisos. Flechas arriba y abajo recorren; derecha e izquierda despliegan y pliegan. Intro edita la fila, Supr la elimina, Ctrl+Re Pág y Ctrl+Av Pág "
                                    "cambian la prioridad de una transición y Ctrl+I la describe entera. Con el ratón, doble clic edita y el botón derecho abre el menú.")
                              .ToString());
                SetWindowSubclass(Tree, TreeProc, 1, reinterpret_cast<DWORD_PTR>(this));

                const FString Name = FARO_TEXT("Animacion", "Lienzo", "Lienzo de la máquina de estados").ToString();
                if (RegisterCanvasClass())
                {
                    CanvasWindow = CreateWindowExW(0, CanvasClassName, Name.ToWide().c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, Hwnd,
                                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdCanvas)), GetModuleHandleW(nullptr), this);
                }
                AccessibilityKit::SetContextHelp(
                    CanvasWindow, FARO_TEXT("Animacion", "LienzoAyuda",
                                            "Teclado: izquierda y derecha van de un estado a otro; abajo y arriba recorren las transiciones que salen de él, y en una transición derecha va a su "
                                            "destino e izquierda a su origen. Intro edita, Supr elimina y Ctrl+flechas mueven el estado. Ratón: clic elige, arrastrar un estado lo mueve, "
                                            "doble clic edita y arrastrar en vacío desplaza la vista. Para unir dos estados, clic en la flecha de la esquina de uno y clic en el otro, o "
                                            "arrastrar; Esc lo cancela. La rueda acerca y aleja. El número de cada transición es el orden en que se mira.")
                                      .ToString());
                Scene = std::make_unique<AccessibilityKit::FAccessibleScene>(CanvasWindow, *this);
                Scene->SetName(Name);
                Scene->SetLocalizedType(FARO_TEXT("Animacion", "TipoLienzo", "máquina de estados").ToString());

                const FString ProblemsName = FARO_TEXT("Animacion", "ListaProblemas", "Problemas de la máquina de estados").ToString();
                ProblemsLabel = CreateLabel(ProblemsName);
                ProblemList = CreateChild(L"LISTBOX", WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, IdProblems, ProblemsName);
                AccessibilityKit::SetContextHelp(ProblemList, FARO_TEXT("Animacion", "ListaProblemasAyuda",
                                                                        "Lo que ha encontrado la última comprobación. Al recorrerla se elige lo que tiene cada problema; Intro o un doble clic llevan "
                                                                        "además el foco a ello.")
                                                                  .ToString());
                SetWindowSubclass(ProblemList, FocusFrameProc, 1, 0);
                SetWindowSubclass(ProblemList, ListProc, 2, reinterpret_cast<DWORD_PTR>(this));
                RememberFocus(Tree); // al entrar en el panel, al árbol y no al primer botón

                Context.AnimAction = [this](EAnimAction Action) { Act(Action); };
                Context.CanAnimAction = [this](EAnimAction Action) { return CanAct(Action); };
                Context.DescribeAnimProblem = [this](EAnimAction Action) { return DescribeProblem(Action); };
                Context.GetAnimStepLabel = [this](bool bRedo) { return bRedo ? Canvas.GetRedoLabel() : Canvas.GetUndoLabel(); };
                Context.EditAnimation = [this](const FGuid& ItemId) { OpenAsset(ItemId); };
                Context.NewAnimation = [this](const FString& Folder) { NewDocument(Folder, FAnimStateMachine::MakeEmpty()); };
                Context.ConfirmCloseAnimation = [this] { return ConfirmDiscard(); };
                AssetsHandle = Context.OnAssetsChanged.Add([this] { UpdateStatus(); });
                UpdateProblems();
                UpdateValues();
                Refresh();
            }

            void OnPaint(HDC Dc) override
            {
                const HWND Focus = GetFocus();
                if (Focus == nullptr || Focus == CanvasWindow || Focus == Tree || GetParent(Focus) != Hwnd)
                {
                    return; // el lienzo y el árbol dibujan el suyo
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
                const int Frame = Theme::GetFocusThickness(Hwnd);
                const int Left = static_cast<int>(Inner.left);
                const int Width = static_cast<int>(Inner.right - Inner.left);
                MoveWindow(Status, Left, Inner.top, Width, Line * StatusLines, TRUE);
                const int Top = static_cast<int>(Inner.top) + Line * StatusLines + Frame;
                const int ButtonHeight = std::max(Line + Px(4.0f), Px(24.0f));
                int Y = PlaceButtons(Left, Top, Width, ButtonHeight, false);
                if (static_cast<int>(Inner.bottom) - Y < 8 * Line)
                {
                    // Con letra grande o poco sitio, los botones dejarían sin altura al árbol y al lienzo. Los que
                    // se quitan siguen en el menú Animación y en el contextual.
                    Y = PlaceButtons(Left, Top, Width, ButtonHeight, true);
                }
                if (Session.IsRunning())
                {
                    const int ListHeight = Line * std::clamp(static_cast<int>(Session.GetParameters().size()), 1, 5) + Px(6.0f);
                    MoveWindow(ValuesLabel, Left, Y, Width, Line, TRUE);
                    MoveWindow(Values, Left + Frame, Y + Line + Frame, std::max(0, Width - 2 * Frame), ListHeight, TRUE);
                    Y += Line + ListHeight + 2 * Frame + Px(4.0f);
                }
                NeededHeight = Y - static_cast<int>(Inner.top) + 3 * Line + (Problems.empty() ? 0 : 3 * Line + Px(6.0f) + 2 * Frame);
                int Bottom = static_cast<int>(Inner.bottom);
                if (!Problems.empty())
                {
                    const int ListHeight = std::clamp(Line * std::min(static_cast<int>(Problems.size()), 4) + Px(6.0f), 0, std::max(0, (Bottom - Y) / 3));
                    MoveWindow(ProblemList, Left + Frame, Bottom - Frame - ListHeight, std::max(0, Width - 2 * Frame), ListHeight, TRUE);
                    Bottom -= ListHeight + 2 * Frame + Line;
                    MoveWindow(ProblemsLabel, Left, Bottom, Width, Line, TRUE);
                }
                // El árbol y el lienzo, uno al lado del otro; en un panel estrecho, uno encima del otro.
                const int Height = std::max(3 * Line, Bottom - Y); // nunca sin altura: seguirían recibiendo el foco
                if (Width >= Px(520.0f) || Height < 8 * Line)
                {
                    const int TreeWidth = Width * 2 / 5;
                    MoveWindow(Tree, Left, Y, TreeWidth, Height, TRUE);
                    MoveWindow(CanvasWindow, Left + TreeWidth + Px(4.0f), Y, std::max(0, Width - TreeWidth - Px(4.0f)), Height, TRUE);
                }
                else
                {
                    const int TreeHeight = Height / 2;
                    MoveWindow(Tree, Left, Y, Width, TreeHeight, TRUE);
                    MoveWindow(CanvasWindow, Left, Y + TreeHeight + Px(4.0f), Width, std::max(0, Height - TreeHeight - Px(4.0f)), TRUE);
                }
                // Filas más altas que el texto: el marco de foco cabe sin tapar letras.
                SendMessageW(Tree, TVM_SETITEMHEIGHT, static_cast<WPARAM>(-1), 0);
                const auto RowHeight = static_cast<int>(SendMessageW(Tree, TVM_GETITEMHEIGHT, 0, 0));
                SendMessageW(Tree, TVM_SETITEMHEIGHT, static_cast<WPARAM>(RowHeight + 2 * Frame), 0);
                if (const HWND Focus = GetFocus(); Focus != nullptr && GetParent(Focus) == Hwnd && IsWindowVisible(Hwnd) && !IsWindowVisible(Focus))
                {
                    SetFocus(GetView()); // se ha quitado el botón que lo tenía
                }
            }

            LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM LParam, bool& bHandled) override
            {
                bHandled = false;
                if (Message == WM_NOTIFY && reinterpret_cast<const NMHDR*>(LParam)->hwndFrom == Tree)
                {
                    return OnTreeNotify(LParam, bHandled);
                }
                if (Message != WM_COMMAND)
                {
                    return 0;
                }
                const int ItemId = LOWORD(WParam);
                const int Code = HIWORD(WParam);
                if (ItemId >= FirstButtonId && ItemId < FirstButtonId + static_cast<int>(Buttons.size()) && Code == BN_CLICKED)
                {
                    bHandled = true;
                    const EAnimAction Action = Buttons[static_cast<size_t>(ItemId - FirstButtonId)].second;
                    // Un botón no se desactiva: dice por qué no puede.
                    CanAct(Action) ? Act(Action) : Report(DescribeProblem(Action), EAnnounceCue::Error);
                }
                else if (ItemId == IdValues && Code == LBN_DBLCLK)
                {
                    bHandled = true;
                    Try(EAnimAction::ValueEdit);
                }
                else if (ItemId == IdProblems && (Code == LBN_SELCHANGE || Code == LBN_DBLCLK))
                {
                    bHandled = true;
                    const auto Row = static_cast<int>(SendMessageW(ProblemList, LB_GETCURSEL, 0, 0));
                    if (Row >= 0 && static_cast<size_t>(Row) < Problems.size() && Problems[static_cast<size_t>(Row)].Item != 0)
                    {
                        const int32 Item = Problems[static_cast<size_t>(Row)].Item;
                        (void)(Canvas.Select({EAnimItem::State, Item, {}}) || Canvas.Select({EAnimItem::Transition, Item, {}}) || Canvas.Select({EAnimItem::Notify, Item, {}}));
                        Canvas.RevealSelection();
                        Refresh();
                    }
                    if (Code == LBN_DBLCLK)
                    {
                        SetFocus(IsOnlyInTree() ? Tree : GetView());
                    }
                }
                return 0;
            }

        private:
            [[nodiscard]] HWND GetOwner() const { return GetAncestor(Hwnd, GA_ROOT); }
            [[nodiscard]] HWND GetView() const { return bTreeView ? Tree : CanvasWindow; }

            // Coloca los botones en las filas que hagan falta y devuelve dónde sigue lo demás.
            int PlaceButtons(int Left, int Y, int Width, int ButtonHeight, bool bCompact) const
            {
                const int Frame = Theme::GetFocusThickness(Hwnd);
                const int Gap = Frame + Px(2.0f);
                int X = Frame;
                for (const auto& [Button, Action] : Buttons)
                {
                    // En la prueba, los suyos; fuera de ella, los de editar.
                    const bool bTestOnly = Action == EAnimAction::ValueUp || Action == EAnimAction::ValueDown || Action == EAnimAction::TestStop;
                    const bool bSecondary = Action != EAnimAction::AddState && Action != EAnimAction::Edit && Action != EAnimAction::Test && !bTestOnly;
                    const bool bHidden = (Action != EAnimAction::Frame && bTestOnly != Session.IsRunning()) || (bCompact && bSecondary);
                    ShowWindow(Button, bHidden ? SW_HIDE : SW_SHOW);
                    if (bHidden)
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

            // Los avisos y los parámetros no están dibujados.
            [[nodiscard]] bool IsOnlyInTree() const
            {
                const EAnimItem Kind = Canvas.GetSelection().Kind;
                return Kind == EAnimItem::Notify || Kind == EAnimItem::Parameter;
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
            [[nodiscard]] AccessibilityKit::FAnnounceRequest MakeRequest(const FString& Message, EAnnounceCue Cue)
            {
                const FString More = std::exchange(Note, FString());
                const FString Text = More.IsEmpty() ? Message : FString::Printf("{} {}", Message, More);
                Context.SetStatus(Text, false);
                return {.Text = Text,
                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                        .Cue = Cue,
                        .ActivityId = "Faro.Animacion"};
            }
            void Report(const FString& Message, EAnnounceCue Cue = EAnnounceCue::None) { Context.Announce(MakeRequest(Message, Cue)); }
            // Tras un diálogo: el lector va a decir antes adónde vuelve el foco.
            void ReportLater(const FString& Message, EAnnounceCue Cue = EAnnounceCue::None) { Context.NotifyWhenReady(MakeRequest(Message, Cue)); }
            // Lo elegido. Si el foco del lector acaba de llegar ahí, ya lo está leyendo: solo se escribe.
            void ReportSelection()
            {
                const FString Text = Canvas.Describe(Canvas.GetSelection());
                if ((bFocusSpoken || GetFocus() == Tree) && Note.IsEmpty())
                {
                    Context.SetStatus(Text, false);
                    return;
                }
                Report(Text);
            }

            // --- Estado -------------------------------------------------------------------------------------
            // Un número por máquina abierta delante: el estado 3 de esta no es el 3 de la anterior.
            [[nodiscard]] uint64 MakeItemId(int32 ItemId) const { return (Opened << 32) | static_cast<uint32>(ItemId); }
            [[nodiscard]] FAnimRef FindItem(uint64 Item) const
            {
                const auto ItemId = static_cast<int32>(static_cast<uint32>(Item));
                if (!bOpen || Item >> 32 != Opened)
                {
                    return {};
                }
                return Canvas.GetMachine().FindState(ItemId) != nullptr        ? FAnimRef{EAnimItem::State, ItemId, {}}
                       : Canvas.GetMachine().FindTransition(ItemId) != nullptr ? FAnimRef{EAnimItem::Transition, ItemId, {}}
                                                                              : FAnimRef{};
            }

            [[nodiscard]] FAnimMarks GetMarks() const
            {
                FAnimMarks Marks;
                for (const FAnimProblem& Problem : Problems)
                {
                    if (Problem.Item != 0)
                    {
                        Marks.Faulty.insert(Problem.Item);
                    }
                }
                Marks.Running = Session.GetStateId();
                return Marks;
            }

            [[nodiscard]] FString GetEmptyText() const
            {
                if (!bOpen)
                {
                    return FARO_TEXT("Animacion", "Vacio",
                                     "No hay ninguna máquina de estados abierta. Pulsa Nueva de ejemplo para partir de una que ya funciona, Nueva para empezar de cero, o abre una con doble "
                                     "clic en el Content Browser.")
                        .ToString();
                }
                return Canvas.GetMachine().States.empty()
                           ? FARO_TEXT("Animacion", "SinEstados", "Todavía no tiene estados. Pulsa Añadir estado, o Ctrl+E, para crear el primero.").ToString()
                           : FString();
            }
            [[nodiscard]] FString GetAssetName() const
            {
                const FAssetInfo* const Info = AssetId.IsValid() ? Context.Assets->Find(AssetId) : nullptr;
                return Info != nullptr ? FString(Info->GetName()) : FARO_TEXT("Animacion", "SinNombre", "Máquina de estados sin guardar").ToString();
            }

            void UpdateStatus()
            {
                FString Text = FARO_TEXT("Animacion", "Ninguna", "Ninguna máquina de estados abierta").ToString();
                if (Session.IsRunning())
                {
                    Text = FormatText(FARO_TEXT("Animacion", "EstadoPrueba", "Probando. {}"), Session.Describe());
                    if (!LastNotify.IsEmpty())
                    {
                        Text = FString::Printf("{} {}", Text, FormatText(FARO_TEXT("Animacion", "UltimoAviso", "Avisos: {}. El último: {}."), NotifyCount, LastNotify));
                    }
                }
                else if (bOpen)
                {
                    Text = Canvas.IsModified() ? FormatText(FARO_TEXT("Animacion", "ConCambios", "{}, con cambios sin guardar"), GetAssetName()) : GetAssetName();
                }
                if (Text != ShownStatus)
                {
                    ShownStatus = Text;
                    SetWindowTextW(Status, Text.ToWide().c_str());
                    // Durante la prueba solo crece: si no, todo el panel bailaría con cada porcentaje.
                    const int Needed = MeasureStatus();
                    if (Needed > StatusLines || (Needed != StatusLines && !Session.IsRunning()))
                    {
                        StatusLines = Needed;
                        Relayout();
                    }
                }
            }

            // Líneas que ocupa el estado, de 1 a 3.
            [[nodiscard]] int MeasureStatus() const
            {
                RECT Client = {};
                GetClientRect(Status, &Client);
                if (Client.right <= 0)
                {
                    return 1;
                }
                RECT Needed{0, 0, Client.right, 0};
                HDC Dc = GetDC(Status);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                TEXTMETRICW Metrics = {};
                GetTextMetricsW(Dc, &Metrics);
                DrawTextW(Dc, ShownStatus.ToWide().c_str(), -1, &Needed, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
                SelectObject(Dc, Old);
                ReleaseDC(Status, Dc);
                return std::clamp(static_cast<int>(Needed.bottom / std::max(1L, Metrics.tmHeight)), 1, 3);
            }

            // Tras cualquier cambio: dibujo, estado y lectores de pantalla.
            void Refresh()
            {
                InvalidateRect(CanvasWindow, nullptr, FALSE);
                bFocusSpoken = false;
                if (Canvas.IsDragging())
                {
                    return; // los lectores se enteran al terminar, no en cada píxel
                }
                if (Session.IsRunning() && TestedState != Canvas.GetState())
                {
                    EndSession(); // lo que se probaba ya no es lo que hay
                    AddNote(FARO_TEXT("Animacion", "PruebaCambiada", "La prueba se ha detenido porque la máquina ha cambiado.").ToString());
                }
                if (!Problems.empty() && CheckedState != Canvas.GetState())
                {
                    const size_t Before = Problems.size();
                    Check(); // un problema ya arreglado no puede seguir señalado
                    if (Problems.size() != Before)
                    {
                        AddNote(Problems.empty() ? FARO_TEXT("Editor", "GrafoSinProblemas", "Ya no quedan problemas.").ToString()
                                                 : FormatText(FARO_TEXT("Editor", "GrafoQuedanProblemas", "Problemas ahora: {}."), Problems.size()));
                    }
                }
                UpdateStatus();
                Scene->SetDescription(GetEmptyText());
                Items.clear();
                if (bOpen)
                {
                    for (const FAnimState& State : Canvas.GetMachine().States)
                    {
                        Items.push_back({EAnimItem::State, State.Id, {}});
                        for (const int32 Transition : Canvas.GetTransitionsFrom(State.Id))
                        {
                            Items.push_back({EAnimItem::Transition, Transition, {}});
                        }
                    }
                }
                TArray<uint64> Ids;
                for (int32 Index = 0; Index < GetSceneItemCount(); ++Index)
                {
                    Ids.push_back(GetSceneItemId(Index));
                }
                if (Ids != KnownItems)
                {
                    KnownItems = Ids;
                    Scene->NotifyStructureChanged();
                }
                // Un nombre nuevo, «en marcha» o «con problemas»: sin avisar, una línea braille seguiría con el de antes.
                TArray<FString> Names;
                for (const uint64 Item : Ids)
                {
                    AccessibilityKit::FSceneItemInfo Info;
                    GetSceneItemInfo(Item, Info);
                    Names.push_back(Info.Name);
                }
                for (size_t Index = 0; Index < Ids.size() && NamedItems == Ids; ++Index)
                {
                    if (Names[Index] != KnownNames[Index])
                    {
                        Scene->NotifyItemChanged(Ids[Index], false, false, true);
                    }
                }
                NamedItems = Ids;
                KnownNames = std::move(Names);
                SyncTree();
                if (const uint64 Focused = GetFocusedSceneItem(); Focused != KnownFocus)
                {
                    const uint64 Before = std::exchange(KnownFocus, Focused);
                    Scene->NotifySelectionChanged();
                    for (const uint64 Item : {Before, Focused})
                    {
                        if (std::ranges::find(Ids, Item) != Ids.end())
                        {
                            Scene->NotifyItemChanged(Item, true, false);
                        }
                    }
                    bFocusSpoken = GetFocus() == CanvasWindow && Scene->NotifyFocusChanged(); // lo último: el lector ya sabe si está elegido
                }
            }
            void AddNote(const FString& Text) { Note = Note.IsEmpty() ? Text : FString::Printf("{} {}", Note, Text); }

            void PaintCanvas()
            {
                PAINTSTRUCT Paint = {};
                HDC Dc = BeginPaint(CanvasWindow, &Paint);
                if (!Renderer.Draw(CanvasWindow, Canvas, GetMarks(), GetEmptyText()))
                {
                    RECT Client = {};
                    GetClientRect(CanvasWindow, &Client);
                    FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Window));
                    SetBkMode(Dc, TRANSPARENT);
                    SetTextColor(Dc, Theme::GetColor(EThemeColor::WindowText));
                    HGDIOBJ Old = SelectObject(Dc, Context.Font);
                    const std::wstring Text =
                        FARO_TEXT("Animacion", "SinDirect2D", "No se puede dibujar la máquina: Direct2D no está disponible. El árbol sigue funcionando.").ToString().ToWide();
                    DrawTextW(Dc, Text.c_str(), -1, &Client, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
                    SelectObject(Dc, Old);
                    if (GetFocus() == CanvasWindow)
                    {
                        GetClientRect(CanvasWindow, &Client);
                        Theme::DrawFocusFrame(Dc, Client, Theme::GetFocusThickness(CanvasWindow));
                    }
                }
                EndPaint(CanvasWindow, &Paint);
            }

            // --- Árbol --------------------------------------------------------------------------------------
            [[nodiscard]] HTREEITEM GetTreeNext(UINT Relation, HTREEITEM From = nullptr) const
            {
                return reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_GETNEXTITEM, Relation, reinterpret_cast<LPARAM>(From)));
            }
            [[nodiscard]] int32 GetTreeCaret() const
            {
                const HTREEITEM Item = GetTreeNext(TVGN_CARET);
                const auto Found = std::ranges::find(TreeItems, Item);
                return Item != nullptr && Found != TreeItems.end() ? static_cast<int32>(Found - TreeItems.begin()) : INDEX_NONE;
            }
            [[nodiscard]] const FAnimTreeRow* GetCurrentRow() const
            {
                const int32 Row = GetTreeCaret();
                return Row != INDEX_NONE ? &TreeRows[static_cast<size_t>(Row)] : nullptr;
            }
            void MoveTreeCaret(int32 Row)
            {
                if (Row < 0 || static_cast<size_t>(Row) >= TreeItems.size())
                {
                    return;
                }
                const auto Item = reinterpret_cast<LPARAM>(TreeItems[static_cast<size_t>(Row)]);
                const bool bOld = std::exchange(bSyncingTree, true);
                SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, Item);
                SendMessageW(Tree, TVM_ENSUREVISIBLE, 0, Item);
                bSyncingTree = bOld;
                InvalidateRect(Tree, nullptr, FALSE);
            }

            // Lleva al árbol el contenido y la selección.
            void SyncTree()
            {
                TArray<FAnimTreeRow> Rows = bOpen ? BuildAnimTree(Canvas, GetMarks()) : TArray<FAnimTreeRow>();
                if (Rows.empty())
                {
                    Rows.push_back({EAnimRow::Message, {}, 0, GetEmptyText()}); // un árbol vacío no diría nada
                }
                FillTree(std::move(Rows));
                const FAnimRef& Selected = Canvas.GetSelection();
                const FAnimTreeRow* const Current = GetCurrentRow();
                if (Selected.Kind != EAnimItem::None && (Current == nullptr || Current->Ref != Selected))
                {
                    MoveTreeCaret(FindAnimRow(TreeRows, Selected));
                }
                else if (Selected.Kind == EAnimItem::None && Current != nullptr && Current->Kind == EAnimRow::Item && !Canvas.IsPanning())
                {
                    // Tras borrar o deshacer no queda nada elegido, pero en el árbol se está en una fila: esa.
                    Canvas.Select(FAnimRef(Current->Ref));
                }
            }

            void FillTree(TArray<FAnimTreeRow> Rows)
            {
                const bool bOld = std::exchange(bSyncingTree, true);
                if (TreeOpened == Opened && std::ranges::equal(TreeRows, Rows, [](const FAnimTreeRow& A, const FAnimTreeRow& B) { return A.IsSameAs(B); }))
                {
                    // Solo los textos que cambian: rehacer el árbol haría que el lector perdiera el sitio.
                    for (size_t Row = 0; Row < Rows.size(); ++Row)
                    {
                        if (TreeRows[Row].Text != Rows[Row].Text)
                        {
                            std::wstring Text = Rows[Row].Text.ToWide();
                            TVITEMW Item = {};
                            Item.mask = TVIF_TEXT;
                            Item.hItem = TreeItems[Row];
                            Item.pszText = Text.data();
                            SendMessageW(Tree, TVM_SETITEMW, 0, reinterpret_cast<LPARAM>(&Item));
                        }
                    }
                    TreeRows = std::move(Rows);
                    bSyncingTree = bOld;
                    return;
                }
                // Lo plegado sigue plegado, y el foco, en la misma fila o en su sitio.
                TArray<FAnimTreeRow> Folded;
                for (size_t Row = 0; TreeOpened == Opened && Row < TreeItems.size(); ++Row)
                {
                    if (GetTreeNext(TVGN_CHILD, TreeItems[Row]) != nullptr &&
                        (SendMessageW(Tree, TVM_GETITEMSTATE, reinterpret_cast<WPARAM>(TreeItems[Row]), TVIS_EXPANDED) & TVIS_EXPANDED) == 0)
                    {
                        Folded.push_back(TreeRows[Row]);
                    }
                }
                int32 Caret = std::clamp(GetTreeCaret(), 0, static_cast<int32>(Rows.size()) - 1);
                const FAnimTreeRow Old = GetCurrentRow() != nullptr ? *GetCurrentRow() : FAnimTreeRow{};
                SendMessageW(Tree, WM_SETREDRAW, FALSE, 0);
                SendMessageW(Tree, TVM_DELETEITEM, 0, reinterpret_cast<LPARAM>(TVI_ROOT));
                TreeRows = std::move(Rows);
                TreeOpened = Opened;
                TreeItems.clear();
                TArray<HTREEITEM> Parents; // el último de cada nivel
                for (const FAnimTreeRow& Row : TreeRows)
                {
                    const auto Depth = static_cast<size_t>(Row.Depth);
                    std::wstring Text = Row.Text.ToWide();
                    TVINSERTSTRUCTW Insert = {};
                    Insert.hParent = Depth == 0 ? TVI_ROOT : Parents[Depth - 1];
                    Insert.hInsertAfter = TVI_LAST;
                    Insert.item.mask = TVIF_TEXT;
                    Insert.item.pszText = Text.data();
                    TreeItems.push_back(reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&Insert))));
                    Parents.resize(Depth);
                    Parents.push_back(TreeItems.back());
                }
                for (size_t Row = 0; Row < TreeRows.size(); ++Row)
                {
                    if (std::ranges::none_of(Folded, [&](const FAnimTreeRow& One) { return One.IsSameAs(TreeRows[Row]); }))
                    {
                        SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(TreeItems[Row]));
                    }
                    if (TreeRows[Row].IsSameAs(Old))
                    {
                        Caret = static_cast<int32>(Row);
                    }
                }
                // Directamente a lo elegido, si lo hay: pasar antes por otra fila haría que el lector dijera las dos.
                const int32 Chosen = FindAnimRow(TreeRows, Canvas.GetSelection());
                MoveTreeCaret(Chosen != INDEX_NONE ? Chosen : Caret);
                SendMessageW(Tree, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(Tree, nullptr, TRUE);
                bSyncingTree = bOld;
            }

            LRESULT OnTreeNotify(LPARAM LParam, bool& bHandled)
            {
                bHandled = true;
                switch (reinterpret_cast<const NMHDR*>(LParam)->code)
                {
                case NM_CUSTOMDRAW: return OnTreeDraw(*reinterpret_cast<NMTVCUSTOMDRAW*>(LParam));
                case NM_SETFOCUS:
                case NM_KILLFOCUS:
                    InvalidateRect(Tree, nullptr, FALSE); // el marco ocupa toda la fila
                    bHandled = false;
                    return 0;
                case TVN_SELCHANGEDW:
                    InvalidateRect(Tree, nullptr, FALSE);
                    if (!bSyncingTree && !Canvas.IsDragging() && GetCurrentRow() != nullptr)
                    {
                        Canvas.Select(FAnimRef(GetCurrentRow()->Ref)); // en una fila de grupo, nada
                        Canvas.RevealSelection();
                        Refresh();
                        Context.SetStatus(GetCurrentRow()->Text, false); // la fila ya la lee el lector
                    }
                    return 0;
                case NM_DBLCLK:
                    if (const FAnimTreeRow* const Row = GetCurrentRow(); Row != nullptr && (Row->Kind == EAnimRow::Item || Row->Kind == EAnimRow::Mesh))
                    {
                        ActivateRow();
                        return 1;
                    }
                    return 0; // un grupo se despliega o se pliega
                default: bHandled = false; return 0;
                }
            }

            // La fila elegida, con los colores de selección también sin foco, y un marco del grosor de las preferencias.
            LRESULT OnTreeDraw(NMTVCUSTOMDRAW& Draw) const
            {
                const auto Item = reinterpret_cast<HTREEITEM>(Draw.nmcd.dwItemSpec);
                switch (Draw.nmcd.dwDrawStage)
                {
                case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
                case CDDS_ITEMPREPAINT:
                    if (Item == GetTreeNext(TVGN_CARET))
                    {
                        Draw.clrText = Theme::GetColor(EThemeColor::HighlightText);
                        Draw.clrTextBk = Theme::GetColor(EThemeColor::Highlight);
                    }
                    return CDRF_NOTIFYPOSTPAINT;
                case CDDS_ITEMPOSTPAINT:
                    if (GetFocus() == Tree && Item == GetTreeNext(TVGN_CARET))
                    {
                        RECT Text = {};
                        *reinterpret_cast<HTREEITEM*>(&Text) = Item;
                        SendMessageW(Tree, TVM_GETITEMRECT, TRUE, reinterpret_cast<LPARAM>(&Text));
                        RECT Row = Draw.nmcd.rc;
                        const int Frame = Theme::GetFocusThickness(Tree);
                        Row.left = std::max(Row.left, Text.left - Frame - 2);
                        Theme::DrawFocusFrame(Draw.nmcd.hdc, Row, Frame, EThemeColor::WindowText);
                    }
                    return CDRF_DODEFAULT;
                default: return CDRF_DODEFAULT;
                }
            }

            static LRESULT CALLBACK TreeProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
            {
                auto* const Panel = reinterpret_cast<FAnimationPanel*>(Data);
                switch (Message)
                {
                case WM_GETDLGCODE: return DefSubclassProc(Window, Message, WParam, LParam) | (IsReturnMessage(LParam) ? DLGC_WANTMESSAGE : 0);
                case WM_KEYDOWN:
                    if (WParam == VK_RETURN || WParam == VK_DELETE)
                    {
                        if ((LParam & (1 << 30)) == 0) // mantenida no repite: abriría un diálogo detrás de otro
                        {
                            WParam == VK_RETURN ? Panel->ActivateRow() : Panel->Try(EAnimAction::Delete);
                        }
                        return 0;
                    }
                    break;
                case WM_CHAR:
                    if (WParam == VK_RETURN)
                    {
                        return 0; // ya atendida; el árbol pitaría
                    }
                    break;
                case WM_RBUTTONDOWN:
                {
                    SetFocus(Window); // el menú contextual actúa sobre lo pulsado
                    TVHITTESTINFO Hit = {};
                    Hit.pt = {GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                    SendMessageW(Window, TVM_HITTEST, 0, reinterpret_cast<LPARAM>(&Hit));
                    if ((Hit.flags & TVHT_ONITEM) != 0)
                    {
                        SendMessageW(Window, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(Hit.hItem));
                    }
                    return 0;
                }
                case WM_CONTEXTMENU:
                    if (LParam == -1)
                    {
                        // Con el teclado, junto a la fila y no en la esquina del árbol.
                        RECT Rect = {};
                        *reinterpret_cast<HTREEITEM*>(&Rect) = Panel->GetTreeNext(TVGN_CARET);
                        if (Panel->GetTreeCaret() != INDEX_NONE && SendMessageW(Window, TVM_GETITEMRECT, TRUE, reinterpret_cast<LPARAM>(&Rect)) != 0)
                        {
                            POINT Corner{Rect.left, Rect.bottom};
                            ClientToScreen(Window, &Corner);
                            LParam = MAKELPARAM(Corner.x, Corner.y);
                        }
                    }
                    break;
                case WM_NCDESTROY: RemoveWindowSubclass(Window, TreeProc, SubclassId); break;
                default: break;
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }
            [[nodiscard]] static bool IsReturnMessage(LPARAM LParam)
            {
                const auto* const Pressed = reinterpret_cast<const MSG*>(LParam);
                return Pressed != nullptr && Pressed->message == WM_KEYDOWN && Pressed->wParam == VK_RETURN;
            }

            // Intro en las listas, igual que un doble clic; y en la de valores, izquierda y derecha los cambian.
            static LRESULT CALLBACK ListProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
            {
                auto* const Panel = reinterpret_cast<FAnimationPanel*>(Data);
                if (Message == WM_GETDLGCODE)
                {
                    return DefSubclassProc(Window, Message, WParam, LParam) | (IsReturnMessage(LParam) ? DLGC_WANTMESSAGE : 0);
                }
                if (Message == WM_KEYDOWN && WParam == VK_RETURN)
                {
                    if ((LParam & (1 << 30)) == 0)
                    {
                        SendMessageW(GetParent(Window), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(Window), LBN_DBLCLK), reinterpret_cast<LPARAM>(Window));
                    }
                    return 0;
                }
                if (Message == WM_KEYDOWN && Window == Panel->Values && (WParam == VK_LEFT || WParam == VK_RIGHT) && GetKeyState(VK_CONTROL) >= 0)
                {
                    Panel->Try(WParam == VK_RIGHT ? EAnimAction::ValueUp : EAnimAction::ValueDown);
                    return 0;
                }
                if (Message == WM_NCDESTROY)
                {
                    RemoveWindowSubclass(Window, ListProc, SubclassId);
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }

            void ActivateRow()
            {
                const FAnimTreeRow* const Row = GetCurrentRow();
                if (Row == nullptr || !bOpen)
                {
                    return;
                }
                if (Row->Kind == EAnimRow::Mesh)
                {
                    Try(EAnimAction::ChooseMesh);
                }
                else if (Row->Kind == EAnimRow::Item)
                {
                    Try(EAnimAction::Edit);
                }
                else
                {
                    SendMessageW(Tree, TVM_EXPAND, TVE_TOGGLE, reinterpret_cast<LPARAM>(GetTreeNext(TVGN_CARET)));
                }
            }

            // --- Ratón y teclado del lienzo -------------------------------------------------------------------
            void EndButton()
            {
                if (Held != 0)
                {
                    Held = 0; // antes de soltar la captura: WM_CAPTURECHANGED no debe cancelar nada
                    ReleaseCapture();
                }
            }

            void OnGesture(const FAnimGestureResult& Result)
            {
                const FAnimState* const From = Canvas.GetMachine().FindState(Result.From);
                switch (Result.Kind)
                {
                case EAnimGesture::Connect:
                    EndButton();
                    Refresh();
                    if (Session.IsRunning())
                    {
                        Report(DescribeProblem(EAnimAction::AddTransition), EAnnounceCue::Error);
                        break;
                    }
                    EditTransition(Canvas.MakeTransition(Result.From, Result.To));
                    break;
                case EAnimGesture::Edit:
                    EndButton();
                    Refresh();
                    Try(EAnimAction::Edit);
                    break;
                case EAnimGesture::WireStarted:
                    Refresh();
                    Report(FormatText(FARO_TEXT("Animacion", "FlechaEmpezada", "Transición desde {}: pulsa el estado de destino. Esc cancela."), From->Name));
                    break;
                case EAnimGesture::WireCancelled:
                    Refresh();
                    Report(FARO_TEXT("Editor", "GrafoCancelado", "Cancelado.").ToString());
                    break;
                case EAnimGesture::Selected:
                    Refresh();
                    ReportSelection();
                    break;
                case EAnimGesture::Moved:
                    Refresh();
                    Report(FormatText(FARO_TEXT("Animacion", "Movido", "{} movido."), From->Name));
                    break;
                case EAnimGesture::None: InvalidateRect(CanvasWindow, nullptr, FALSE); break;
                }
            }

            bool OnCanvasKey(UINT Key, bool bRepeat)
            {
                if (GetKeyState(VK_MENU) < 0 || GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0 || Held != 0)
                {
                    return false;
                }
                switch (Key)
                {
                case VK_LEFT: Try(EAnimAction::PreviousState); return true;
                case VK_RIGHT: Try(EAnimAction::NextState); return true;
                case VK_UP: Try(EAnimAction::PreviousTransition); return true;
                case VK_DOWN: Try(EAnimAction::NextTransition); return true;
                case VK_RETURN:
                case VK_DELETE:
                    if (!bRepeat && IsOnlyInTree())
                    {
                        // Borrar algo que aquí ni se ve ni se ha oído sería una trampa.
                        Report(FormatText(FARO_TEXT("Animacion", "SoloEnArbol", "Lo elegido es {}, que solo está en el árbol. Ctrl+T vuelve a él."), Canvas.GetItemName(Canvas.GetSelection())),
                               EAnnounceCue::Error);
                    }
                    else if (!bRepeat)
                    {
                        Try(Key == VK_RETURN ? EAnimAction::Edit : EAnimAction::Delete);
                    }
                    return true;
                default: return false;
                }
            }

            // --- Órdenes ------------------------------------------------------------------------------------
            // Vacío si se puede.
            [[nodiscard]] FString DescribeProblem(EAnimAction Action) const
            {
                const FAnimStateMachine& Machine = Canvas.GetMachine();
                const EAnimItem Kind = Canvas.GetSelection().Kind;
                if (Action == EAnimAction::New || Action == EAnimAction::NewSample || Action == EAnimAction::SwitchView)
                {
                    return {};
                }
                if (!bOpen)
                {
                    return FARO_TEXT("Animacion", "OrdenNo", "Ahora no se puede: hace falta una máquina de estados abierta.").ToString();
                }
                const FString Stopped = FARO_TEXT("Animacion", "NoEnPrueba", "Mientras se prueba no se puede cambiar. Mayús+F5 termina la prueba.").ToString();
                const FString NotTesting = FARO_TEXT("Animacion", "NoSinPrueba", "Solo durante la prueba. F5 la empieza.").ToString();
                const FString NeedState = FARO_TEXT("Animacion", "NoSinEstado", "Elige antes un estado.").ToString();
                switch (Action)
                {
                case EAnimAction::TestStop: return Session.IsRunning() ? FString() : NotTesting;
                case EAnimAction::ValueUp:
                case EAnimAction::ValueDown:
                case EAnimAction::ValueEdit:
                    return !Session.IsRunning()   ? NotTesting
                           : GetTestValue() == nullptr ? FARO_TEXT("Animacion", "NoSinValor", "Elige antes un valor en la lista de la prueba.").ToString()
                                                       : FString();
                case EAnimAction::Test:
                    return Session.IsRunning()       ? FARO_TEXT("Animacion", "YaEnPrueba", "La prueba ya está en marcha.").ToString()
                           : Machine.States.empty() ? FARO_TEXT("Animacion", "NoPruebaVacia", "No hay nada que probar: añade antes un estado.").ToString()
                                                    : FString();
                case EAnimAction::AddState:
                case EAnimAction::AddParameter:
                case EAnimAction::AddNotify:
                case EAnimAction::ChooseMesh: return Session.IsRunning() ? Stopped : FString();
                case EAnimAction::AddTransition:
                    return Session.IsRunning()          ? Stopped
                           : Machine.States.size() < 2 ? FARO_TEXT("Animacion", "NoDosEstados", "Una transición une dos estados: añade antes otro.").ToString()
                                                       : FString();
                case EAnimAction::Edit:
                case EAnimAction::Delete:
                    return Session.IsRunning()          ? Stopped
                           : Kind == EAnimItem::None ? FARO_TEXT("Animacion", "NadaElegido", "No hay nada elegido.").ToString()
                                                     : FString();
                case EAnimAction::SetEntry:
                    return Session.IsRunning()          ? Stopped
                           : Kind != EAnimItem::State ? NeedState
                           : Canvas.GetSelection().Id == Machine.EntryState ? FARO_TEXT("Animacion", "YaInicial", "Ya es el estado inicial.").ToString()
                                                                            : FString();
                case EAnimAction::PriorityEarlier:
                case EAnimAction::PriorityLater:
                    return Session.IsRunning()               ? Stopped
                           : Kind != EAnimItem::Transition ? FARO_TEXT("Animacion", "NoSinTransicion", "Elige antes una transición.").ToString()
                           : Canvas.CanMovePriority(Action == EAnimAction::PriorityEarlier ? -1 : 1)
                               ? FString()
                               : (Action == EAnimAction::PriorityEarlier ? FARO_TEXT("Animacion", "YaPrimera", "Ya es la primera que se mira en su estado.")
                                                                         : FARO_TEXT("Animacion", "YaUltima", "Ya es la última que se mira en su estado."))
                                     .ToString();
                case EAnimAction::Undo:
                    return Session.IsRunning() ? Stopped : Canvas.GetUndoLabel().IsEmpty() ? FARO_TEXT("Editor", "NadaQueDeshacer", "No hay nada que deshacer.").ToString() : FString();
                case EAnimAction::Redo:
                    return Session.IsRunning() ? Stopped : Canvas.GetRedoLabel().IsEmpty() ? FARO_TEXT("Editor", "NadaQueRehacer", "No hay nada que rehacer.").ToString() : FString();
                case EAnimAction::MoveLeft:
                case EAnimAction::MoveRight:
                case EAnimAction::MoveUp:
                case EAnimAction::MoveDown: return Session.IsRunning() ? Stopped : Kind != EAnimItem::State ? NeedState : FString();
                default: return {};
                }
            }
            [[nodiscard]] bool CanAct(EAnimAction Action) const { return Held == 0 && DescribeProblem(Action).IsEmpty(); }
            // Desde una tecla del panel: si no se puede, se dice por qué.
            void Try(EAnimAction Action)
            {
                if (const FString Problem = DescribeProblem(Action); !Problem.IsEmpty())
                {
                    Report(Problem, EAnnounceCue::Error);
                    return;
                }
                Act(Action);
            }

            void Act(EAnimAction Action)
            {
                if (!CanAct(Action))
                {
                    return;
                }
                const FVector2 Center = Canvas.GetViewSize() * 0.5f;
                const auto Step = static_cast<float>(Px(PanStepDip));
                switch (Action)
                {
                case EAnimAction::New: NewDocument(FString("/Game"), FAnimStateMachine::MakeEmpty()); break;
                case EAnimAction::NewSample: NewDocument(FString("/Game"), FAnimStateMachine::MakeCharacterSample()); break;
                case EAnimAction::Save: Save(); break;
                case EAnimAction::Check: CheckNow(); break;
                case EAnimAction::AddState:
                {
                    LoadClips();
                    EditState(Canvas.MakeState(GetUnusedClip()));
                    break;
                }
                case EAnimAction::AddTransition:
                {
                    // Propuesta: del elegido al siguiente estado de la lista, que se puede cambiar.
                    const TArray<FAnimState>& States = Canvas.GetMachine().States;
                    const int32 From = Canvas.GetCurrentState() != 0 ? Canvas.GetCurrentState() : States.front().Id;
                    const auto Found = std::ranges::find(States, From, &FAnimState::Id);
                    EditTransition(Canvas.MakeTransition(From, Found + 1 != States.end() ? (Found + 1)->Id : States.front().Id));
                    break;
                }
                case EAnimAction::AddNotify:
                {
                    const FAnimState* const State = Canvas.GetMachine().FindState(Canvas.GetCurrentState());
                    LoadClips();
                    EditNotify(Canvas.MakeNotify(State != nullptr && !State->Samples.empty() ? State->Samples.front().Clip : Clips.empty() ? FString() : Clips.front()));
                    break;
                }
                case EAnimAction::AddParameter: EditParameter(FName(), Canvas.MakeParameter()); break;
                case EAnimAction::ChooseMesh: ChooseMesh(); break;
                case EAnimAction::Edit: EditSelection(); break;
                case EAnimAction::Delete:
                {
                    const FString Name = Canvas.GetItemName(Canvas.GetSelection());
                    FString Error;
                    if (Canvas.DeleteSelection(Error))
                    {
                        AfterEdit(FormatText(FARO_TEXT("Animacion", "Eliminado", "Eliminado: {}."), Name), false);
                    }
                    else
                    {
                        Report(Error, EAnnounceCue::Error);
                    }
                    break;
                }
                case EAnimAction::SetEntry:
                    Canvas.SetEntry(Canvas.GetSelection().Id);
                    AfterEdit(FormatText(FARO_TEXT("Animacion", "EsInicial", "{} es ahora el estado inicial."), Canvas.GetItemName(Canvas.GetSelection())), false);
                    break;
                case EAnimAction::PriorityEarlier:
                case EAnimAction::PriorityLater:
                    Canvas.MovePriority(Action == EAnimAction::PriorityEarlier ? -1 : 1);
                    AfterEdit(FormatText(FARO_TEXT("Animacion", "NuevaPrioridad", "{}: ahora se mira en el puesto {}."), Canvas.GetItemName(Canvas.GetSelection()),
                                         Canvas.GetPriority(Canvas.GetSelection().Id)),
                              false);
                    break;
                case EAnimAction::Describe:
                    Report(Canvas.GetSelection().Kind == EAnimItem::None ? FString::Printf("{}. {}", GetAssetName(), Canvas.DescribeMachine())
                                                                         : Canvas.Describe(Canvas.GetSelection()));
                    break;
                case EAnimAction::Undo:
                case EAnimAction::Redo:
                {
                    const bool bUndo = Action == EAnimAction::Undo;
                    const FString Label = bUndo ? Canvas.GetUndoLabel() : Canvas.GetRedoLabel();
                    bUndo ? Canvas.Undo() : Canvas.Redo();
                    AfterEdit(FormatText(bUndo ? FARO_TEXT("Animacion", "Deshecho", "Deshecho: {}.") : FARO_TEXT("Animacion", "Rehecho", "Rehecho: {}."), Label), false);
                    break;
                }
                case EAnimAction::NextState:
                case EAnimAction::PreviousState:
                case EAnimAction::NextTransition:
                case EAnimAction::PreviousTransition: Walk(Action); break;
                case EAnimAction::SwitchView: SetFocus(GetFocus() == Tree ? CanvasWindow : Tree); break;
                case EAnimAction::Test: StartTest(); break;
                case EAnimAction::TestStop: StopTest(); break;
                case EAnimAction::ValueUp: ChangeValue(1); break;
                case EAnimAction::ValueDown: ChangeValue(-1); break;
                case EAnimAction::ValueEdit: EditValue(); break;
                case EAnimAction::MoveLeft: MoveSelected({-FAnimCanvas::MoveStep, 0.0f}); break;
                case EAnimAction::MoveRight: MoveSelected({FAnimCanvas::MoveStep, 0.0f}); break;
                case EAnimAction::MoveUp: MoveSelected({0.0f, -FAnimCanvas::MoveStep}); break;
                case EAnimAction::MoveDown: MoveSelected({0.0f, FAnimCanvas::MoveStep}); break;
                case EAnimAction::Frame:
                    Canvas.Frame();
                    ReportZoom();
                    break;
                case EAnimAction::ZoomIn:
                case EAnimAction::ZoomOut:
                    Canvas.SetZoom(Action == EAnimAction::ZoomIn ? Canvas.GetZoom() * ZoomFactor : Canvas.GetZoom() / ZoomFactor, Center);
                    ReportZoom();
                    break;
                case EAnimAction::ZoomReset:
                    Canvas.SetZoom(1.0f, Center);
                    ReportZoom();
                    break;
                case EAnimAction::PanLeft: Pan({Step, 0.0f}); break;
                case EAnimAction::PanRight: Pan({-Step, 0.0f}); break;
                case EAnimAction::PanUp: Pan({0.0f, Step}); break;
                case EAnimAction::PanDown: Pan({0.0f, -Step}); break;
                }
            }

            void AfterEdit(const FString& Message, bool bLater)
            {
                Canvas.RevealSelection();
                Refresh();
                bLater ? ReportLater(Message, EAnnounceCue::Success) : Report(Message);
            }

            void Walk(EAnimAction Action)
            {
                const bool bState = Action == EAnimAction::NextState || Action == EAnimAction::PreviousState;
                const int32 Direction = Action == EAnimAction::NextState || Action == EAnimAction::NextTransition ? 1 : -1;
                if (bState ? Canvas.StepState(Direction) : Canvas.StepTransition(Direction))
                {
                    Canvas.RevealSelection();
                    Refresh();
                    ReportSelection();
                    return;
                }
                Report((bState                                           ? (Direction > 0 ? FARO_TEXT("Animacion", "FinEstados", "Es el último estado.")
                                                                                          : FARO_TEXT("Animacion", "InicioEstados", "Es el primer estado."))
                        : Direction < 0                                  ? FARO_TEXT("Animacion", "EnEstado", "Ya estás en el estado.")
                        : Canvas.GetSelection().Kind == EAnimItem::State ? FARO_TEXT("Animacion", "SinSalidas", "De este estado no sale ninguna transición.")
                                                                         : FARO_TEXT("Animacion", "FinTransiciones", "Es la última transición de su estado."))
                           .ToString());
            }

            void MoveSelected(const FVector2& Delta)
            {
                Canvas.MoveSelected(Delta);
                Canvas.RevealSelection();
                Refresh();
                const FVector2& Position = Canvas.GetMachine().FindState(Canvas.GetSelection().Id)->Position;
                Report(FormatText(FARO_TEXT("Animacion", "Posicion", "X {}, Y {}"), static_cast<int32>(Position.X), static_cast<int32>(Position.Y)));
            }
            void Pan(const FVector2& Delta)
            {
                Canvas.Pan(Delta);
                InvalidateRect(CanvasWindow, nullptr, FALSE);
            }
            void ReportZoom()
            {
                InvalidateRect(CanvasWindow, nullptr, FALSE);
                Report(FormatText(FARO_TEXT("Animacion", "Zoom", "Zoom al {} %."), static_cast<int32>(std::lround(Canvas.GetZoom() * 100.0f))));
            }

            // --- Diálogos -----------------------------------------------------------------------------------
            // A donde se estaba o, si ya no se ve, al árbol o al lienzo.
            void ReturnFocus(HWND Previous) const
            {
                if (Previous != nullptr && IsWindow(Previous) && IsWindowVisible(Previous))
                {
                    SetFocus(Previous);
                }
                else if (IsWindowVisible(GetView()))
                {
                    SetFocus(GetView());
                }
            }

            // Los clips de la malla elegida, con lo que duran. Se leen al necesitarlos: la malla puede ser grande.
            void LoadClips()
            {
                const FString& Path = Canvas.GetMachine().MeshPath;
                if (bClipsLoaded && Path == ClipsPath)
                {
                    return;
                }
                bClipsLoaded = true;
                ClipsPath = Path;
                Clips.clear();
                Durations.clear();
                ClipsError = FString();
                if (Path.IsEmpty())
                {
                    return;
                }
                if (const auto Mesh = FSkeletalMeshLibrary::Get().Load(Path, ClipsError))
                {
                    for (const Renderer::FAnimationClip& Clip : Mesh->Clips)
                    {
                        Clips.push_back(Clip.Name);
                        Durations[Clip.Name] = Clip.Duration;
                    }
                }
            }
            [[nodiscard]] FString GetUnusedClip() const
            {
                for (const FString& Clip : Clips)
                {
                    if (std::ranges::none_of(Canvas.GetMachine().States, [&](const FAnimState& State)
                                             { return std::ranges::find(State.Samples, Clip, &FAnimSample::Clip) != State.Samples.end(); }))
                    {
                        return Clip;
                    }
                }
                return Clips.empty() ? FString() : Clips.front();
            }

            // Lo común: abre el diálogo y, si algo ha cambiado, lo enseña y lo dice.
            void RunEdit(const std::function<bool()>& Open)
            {
                const uint64 Before = Canvas.GetState();
                const HWND Previous = GetFocus();
                const bool bAccepted = Open();
                const bool bChanged = Canvas.GetState() != Before;
                if (bAccepted)
                {
                    // Antes de volver el foco: así el lector lee ya lo nuevo, y una sola vez.
                    Canvas.RevealSelection();
                    Refresh();
                }
                ReturnFocus(Previous);
                if (bAccepted)
                {
                    const bool bRead = GetFocus() == Tree || (GetFocus() == CanvasWindow && !IsOnlyInTree());
                    ReportLater(!bChanged ? FARO_TEXT("Animacion", "SinCambios", "Sin cambios.").ToString()
                                : bRead   ? FormatText(FARO_TEXT("Animacion", "Hecho", "Hecho: {}."), Canvas.GetUndoLabel())
                                          : Canvas.Describe(Canvas.GetSelection()),
                                bChanged ? EAnnounceCue::Success : EAnnounceCue::None);
                }
            }
            void EditState(const FAnimState& Value)
            {
                LoadClips();
                const FString Title = Value.Id == 0 ? FARO_TEXT("Animacion", "TituloEstadoNuevo", "Estado nuevo").ToString()
                                                    : FormatText(FARO_TEXT("Animacion", "TituloEstado", "Estado {}"), Value.Name);
                RunEdit([&] { return RunAnimStateDialog(GetOwner(), Context.Font, Title, Canvas.GetMachine(), Clips, Value, [this](const FAnimState& New) { return Apply(&FAnimCanvas::SaveState, New); }); });
            }
            void EditTransition(const FAnimTransition& Value)
            {
                const FString Title = Value.Id == 0 ? FARO_TEXT("Animacion", "TituloTransicionNueva", "Transición nueva").ToString()
                                                    : FormatText(FARO_TEXT("Animacion", "TituloTransicion", "Transición: {}"), Canvas.GetItemName({EAnimItem::Transition, Value.Id, {}}));
                RunEdit([&] { return RunAnimTransitionDialog(GetOwner(), Context.Font, Title, Canvas.GetMachine(), Value, [this](const FAnimTransition& New) { return Apply(&FAnimCanvas::SaveTransition, New); }); });
            }
            void EditNotify(const FAnimNotify& Value)
            {
                LoadClips();
                TArray<FString> Sounds;
                for (const EAssetType Type : {EAssetType::Sound, EAssetType::SoundCue})
                {
                    for (const FAssetInfo* const Info : Context.Assets->GetAssets(Type))
                    {
                        Sounds.push_back(FString(Info->Path));
                    }
                }
                const FString Title =
                    Value.Id == 0 ? FARO_TEXT("Animacion", "TituloAvisoNuevo", "Aviso nuevo").ToString() : FormatText(FARO_TEXT("Animacion", "TituloAviso", "Aviso {}"), Value.Name);
                RunEdit([&] { return RunAnimNotifyDialog(GetOwner(), Context.Font, Title, Clips, Sounds, Value, [this](const FAnimNotify& New) { return Apply(&FAnimCanvas::SaveNotify, New); }); });
            }
            void EditParameter(FName OldName, const FAnimParameter& Value)
            {
                const FString Title = OldName.IsNone() ? FARO_TEXT("Animacion", "TituloParametroNuevo", "Parámetro nuevo").ToString()
                                                       : FormatText(FARO_TEXT("Animacion", "TituloParametro", "Parámetro {}"), OldName);
                RunEdit(
                    [&]
                    {
                        return RunAnimParameterDialog(GetOwner(), Context.Font, Title, Value,
                                                      [this, OldName](const FAnimParameter& New)
                                                      {
                                                          FString Error;
                                                          return Canvas.SaveParameter(OldName, New, Error) ? FString() : Error;
                                                      });
                    });
            }
            template <typename TValue>
            [[nodiscard]] FString Apply(bool (FAnimCanvas::*Function)(TValue, FString&), const TValue& Value)
            {
                FString Error;
                return (Canvas.*Function)(Value, Error) ? FString() : Error;
            }

            void EditSelection()
            {
                const FAnimRef Item = Canvas.GetSelection();
                // Copias: al aceptar cambia la máquina, y con ella lo que hay dentro.
                switch (Item.Kind)
                {
                case EAnimItem::State: EditState(FAnimState(*Canvas.GetMachine().FindState(Item.Id))); break;
                case EAnimItem::Transition: EditTransition(FAnimTransition(*Canvas.GetMachine().FindTransition(Item.Id))); break;
                case EAnimItem::Notify: EditNotify(FAnimNotify(*Canvas.GetMachine().FindNotify(Item.Id))); break;
                case EAnimItem::Parameter: EditParameter(Item.Name, FAnimParameter(*Canvas.GetMachine().FindParameter(Item.Name))); break;
                case EAnimItem::None: break;
                }
            }

            void ChooseMesh()
            {
                FString Path = Canvas.GetMachine().MeshPath;
                const HWND Previous = GetFocus();
                const bool bAccepted = RunAssetPickerDialog(GetOwner(), FARO_TEXT("Animacion", "MallaTitulo", "Malla con esqueleto").ToString(), "gltf;glb", Path, Context.Font,
                                                            Context.DpiScale, false);
                if (!bAccepted)
                {
                    ReturnFocus(Previous);
                    return;
                }
                FString Error;
                const auto Mesh = FSkeletalMeshLibrary::Get().Load(Path, Error);
                if (Mesh == nullptr)
                {
                    ReturnFocus(Previous);
                    ReportLater(Error, EAnnounceCue::Error); // sin cambiar la que había
                    return;
                }
                Canvas.SetMeshPath(Path);
                Refresh(); // antes de volver el foco, para que se lea ya la nueva
                ReturnFocus(Previous);
                AfterEdit(FormatText(FARO_TEXT("Animacion", "MallaElegida", "Malla {}. Clips: {}."), Path, Mesh->Clips.size()), true);
            }

            // --- Comprobar ----------------------------------------------------------------------------------
            [[nodiscard]] static FString DescribeProblem(const FAnimProblem& Problem)
            {
                return FormatText(Problem.bError ? FARO_TEXT("Animacion", "ProblemaError", "Error. {}") : FARO_TEXT("Animacion", "ProblemaAviso", "Atención. {}"), Problem.Message);
            }

            void Check()
            {
                LoadClips();
                CheckedState = Canvas.GetState();
                Problems = CheckAnimStateMachine(Canvas.GetMachine(), Clips);
                if (!ClipsError.IsEmpty())
                {
                    Problems.push_back({0, true, ClipsError});
                }
                std::ranges::stable_partition(Problems, [](const FAnimProblem& Problem) { return Problem.bError; });
                UpdateProblems();
            }

            void UpdateProblems()
            {
                const int Command = Problems.empty() ? SW_HIDE : SW_SHOW;
                if (Command == SW_HIDE && GetFocus() == ProblemList)
                {
                    SetFocus(GetView());
                }
                const auto Row = static_cast<int>(SendMessageW(ProblemList, LB_GETCURSEL, 0, 0));
                SendMessageW(ProblemList, LB_RESETCONTENT, 0, 0);
                HDC Dc = GetDC(ProblemList);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                LONG Widest = 0;
                for (const FAnimProblem& Problem : Problems)
                {
                    const std::wstring Text = DescribeProblem(Problem).ToWide();
                    SendMessageW(ProblemList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.c_str()));
                    SIZE Size = {};
                    GetTextExtentPoint32W(Dc, Text.c_str(), static_cast<int>(Text.size()), &Size);
                    Widest = std::max(Widest, Size.cx);
                }
                SelectObject(Dc, Old);
                ReleaseDC(ProblemList, Dc);
                SendMessageW(ProblemList, LB_SETHORIZONTALEXTENT, static_cast<WPARAM>(Widest + Px(8.0f)), 0);
                if (Row != LB_ERR && !Problems.empty()) // quien la estuviera recorriendo sigue donde estaba
                {
                    SendMessageW(ProblemList, LB_SETCURSEL, static_cast<WPARAM>(std::min(Row, static_cast<int>(Problems.size()) - 1)), 0);
                }
                ShowWindow(ProblemList, Command);
                ShowWindow(ProblemsLabel, Command);
                Relayout();
            }

            void CheckNow()
            {
                Check();
                Refresh();
                const auto Errors = std::ranges::count_if(Problems, [](const FAnimProblem& Problem) { return Problem.bError; });
                if (Problems.empty())
                {
                    Report(FARO_TEXT("Animacion", "Correcta", "La máquina de estados está bien.").ToString(), EAnnounceCue::Success);
                    return;
                }
                Report(FormatText(FARO_TEXT("Animacion", "ConProblemas", "Errores: {}. Avisos: {}. {} Están en la lista de problemas."), Errors,
                                  static_cast<std::ptrdiff_t>(Problems.size()) - Errors, DescribeProblem(Problems.front())),
                       Errors > 0 ? EAnnounceCue::Error : EAnnounceCue::None);
            }

            // --- Prueba -------------------------------------------------------------------------------------
            void StartTest()
            {
                LoadClips();
                TestedState = Canvas.GetState();
                LastNotify = FString();
                NotifyCount = 0;
                Changes = 0;
                SinceChange = 1.0;
                bEndlessTold = false;
                StatusLines = 1;
                Canvas.CancelGesture(); // una transición a medias ya no se puede terminar
                Session.Start(Canvas.GetMachine(), Durations);
                UpdateValues();
                Relayout();
                Canvas.RevealSelection(); // la lista de valores le quita sitio al lienzo
                Refresh();
                SetFocus(Values);
                if (Session.GetParameters().empty())
                {
                    ReportLater(FormatText(FARO_TEXT("Animacion", "PruebaSinValores", "Prueba en marcha. {} No hay parámetros que cambiar. Mayús+F5 o Esc terminan."), Session.Describe()));
                    return;
                }
                ReportLater(FormatText(FARO_TEXT("Animacion", "PruebaEmpieza", "Prueba en marcha. {} Derecha sube el valor elegido e izquierda lo baja. Mayús+F5 o Esc terminan."),
                                       Session.Describe()));
            }
            void EndSession()
            {
                const HWND Focus = GetFocus();
                Session.Stop();
                UpdateValues();
                Relayout();
                if (Focus != nullptr && GetParent(Focus) == Hwnd && !IsWindowVisible(Focus))
                {
                    SetFocus(GetView()); // la lista o el botón que lo tenía ya no se ve
                }
            }
            void StopTest()
            {
                EndSession();
                Refresh();
                ReportLater(FARO_TEXT("Animacion", "PruebaTermina", "Prueba terminada.").ToString());
            }

            [[nodiscard]] const FAnimParameter* GetTestValue() const
            {
                const LRESULT Row = SendMessageW(Values, LB_GETCURSEL, 0, 0);
                return Session.IsRunning() && Row >= 0 && static_cast<size_t>(Row) < Session.GetParameters().size() ? &Session.GetParameters()[static_cast<size_t>(Row)] : nullptr;
            }

            void UpdateValues()
            {
                const int Command = Session.IsRunning() ? SW_SHOW : SW_HIDE;
                SendMessageW(Values, LB_RESETCONTENT, 0, 0);
                if (Session.IsRunning())
                {
                    for (const FAnimParameter& One : Session.GetParameters())
                    {
                        SendMessageW(Values, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Session.DescribeValue(One.Name).ToWide().c_str()));
                    }
                    if (Session.GetParameters().empty()) // una lista vacía no diría nada
                    {
                        SendMessageW(Values, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(FARO_TEXT("Animacion", "SinParametros", "No hay parámetros").ToString().ToWide().c_str()));
                    }
                    SendMessageW(Values, LB_SETCURSEL, 0, 0);
                }
                ShowWindow(Values, Command);
                ShowWindow(ValuesLabel, Command);
            }

            void ChangeValue(int32 Direction)
            {
                const FName Name = GetTestValue()->Name;
                Session.StepValue(Name, Direction);
                ShowValue(Name, false);
            }
            void EditValue()
            {
                const FAnimParameter Parameter = *GetTestValue();
                if (Parameter.bFlag)
                {
                    ChangeValue(Session.GetValue(Parameter.Name) != 0.0f ? -1 : 1);
                    return;
                }
                Scripting::FGraphValue Value(FValue(static_cast<double>(Session.GetValue(Parameter.Name))));
                const HWND Previous = GetFocus();
                const bool bAccepted = RunPinValueDialog(GetOwner(), Parameter.Name.ToString(), Scripting::EGraphType::Number, Value, Context.Font);
                ReturnFocus(Previous);
                if (bAccepted)
                {
                    Session.SetValue(Parameter.Name, static_cast<float>(Value.AsNumber()));
                    ShowValue(Parameter.Name, true);
                }
            }
            // Enseña y dice el valor junto con el cambio de estado que provoca: por separado, uno taparía al otro.
            void ShowValue(FName Name, bool bLater)
            {
                const FString Text = Session.DescribeValue(Name);
                const LRESULT Row = SendMessageW(Values, LB_GETCURSEL, 0, 0);
                SendMessageW(Values, WM_SETREDRAW, FALSE, 0);
                SendMessageW(Values, LB_DELETESTRING, static_cast<WPARAM>(Row), 0);
                SendMessageW(Values, LB_INSERTSTRING, static_cast<WPARAM>(Row), reinterpret_cast<LPARAM>(Text.ToWide().c_str()));
                SendMessageW(Values, LB_SETCURSEL, static_cast<WPARAM>(Row), 0);
                SendMessageW(Values, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(Values, nullptr, TRUE);
                Session.Tick(0.0f);
                HandleSession(FString::Printf("{}.", Text), bLater);
            }

            // Lo ocurrido en la prueba. Value: lo que se acaba de cambiar, si se ha cambiado algo.
            void HandleSession(const FString& Value, bool bLater = false)
            {
                for (const FAnimNotify& Notify : Session.TakeNotifies())
                {
                    // Con la cuenta: dos pasos seguidos también se tienen que ver, no solo oír.
                    ++NotifyCount;
                    LastNotify = Notify.Subtitle.IsEmpty() ? Notify.Name.ToString() : FString::Printf("{}, «{}»", Notify.Name, Notify.Subtitle);
                    FSoundPlayback Playback;
                    FString Error;
                    if (!Notify.Sound.IsEmpty() && Context.TogglePreview && FSoundLibrary::Get().MakePlayback(Notify.Sound.View(), CueState, Playback, Error))
                    {
                        // Una clave distinta cada vez: con la misma, el segundo paso pararía el primero en vez de sonar.
                        (void)Context.TogglePreview(FString::Printf("aviso:{}", ++PlayedNotifies), LastNotify, std::move(Playback), {.Volume = Notify.Volume, .Priority = 100});
                    }
                }
                if (const FString New = Session.TakeStateMessage(); !New.IsEmpty())
                {
                    LastChange = New;
                    ++Changes;
                    if (Changes < ManyChanges)
                    {
                        Refresh(); // la marca «en marcha» cambia de sitio en el árbol y en el lienzo
                    }
                }
                UpdateStatus();
                // Una vez por segundo como mucho: dos estados que se pasan el uno al otro cambian en cada fotograma, y
                // el lector no acabaría ninguna frase. Entonces se dice una vez lo que pasa, y después nada.
                FString Change;
                if (Changes > 0 && (!Value.IsEmpty() || SinceChange >= 1.0))
                {
                    const bool bEndless = Changes >= ManyChanges;
                    if (!bEndless)
                    {
                        Change = LastChange;
                    }
                    else if (!bEndlessTold)
                    {
                        Change = FARO_TEXT("Animacion", "PruebaSinParar", "La máquina cambia de estado sin parar: revisa las condiciones de sus transiciones.").ToString();
                    }
                    bEndlessTold = bEndless;
                    Changes = 0;
                    SinceChange = 0.0;
                    if (bEndless)
                    {
                        Refresh();
                    }
                }
                if (!Value.IsEmpty() || !Change.IsEmpty())
                {
                    const FString Text = Value.IsEmpty() ? Change : Change.IsEmpty() ? Value : FString::Printf("{} {}", Value, Change);
                    bLater ? ReportLater(Text) : Report(Text);
                }
            }

            // --- Documento ----------------------------------------------------------------------------------
            void SetDocument(FAnimStateMachine Machine, const FGuid& ItemId, const FString& Folder)
            {
                EndButton();
                if (Session.IsRunning())
                {
                    EndSession();
                }
                AssetId = ItemId;
                NewFolder = Folder;
                bOpen = true;
                ++Opened;
                Problems.clear();
                Note = FString();
                Canvas.SetMachine(std::move(Machine));
                // Con el panel aún oculto no se sabe su tamaño: se encuadra al conocerlo.
                RECT Client = {};
                GetClientRect(CanvasWindow, &Client);
                bFramePending = Client.right == 0 || Client.bottom == 0;
                if (!bFramePending)
                {
                    FrameOnOpen();
                }
                UpdateProblems();
                Refresh();
                Context.ShowPanel(GetId());
            }

            // Entera, pero sin que la letra baje mucho del tamaño elegido: mejor desplazarse que no poder leer.
            void FrameOnOpen()
            {
                constexpr float ReadableZoom = 0.75f;
                Canvas.Frame();
                if (Canvas.GetZoom() < ReadableZoom)
                {
                    Canvas.SetZoom(ReadableZoom, Canvas.GetViewSize() * 0.5f);
                    Canvas.RevealSelection();
                }
            }

            void NewDocument(const FString& Folder, FAnimStateMachine Machine)
            {
                if (!ConfirmDiscard())
                {
                    return;
                }
                SetDocument(std::move(Machine), {}, Folder);
                ReportLater(FString::Printf("{} {}", FARO_TEXT("Animacion", "Creada", "Máquina de estados nueva.").ToString(), Canvas.DescribeMachine()));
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
                    FAnimStateMachine Machine;
                    FString Error;
                    if (!Context.Assets->Load(ItemId, Asset, Error) || !ReadAnimPayload(Asset.Payload, Machine, Error))
                    {
                        const FAssetInfo* const Info = Context.Assets->Find(ItemId);
                        ReportLater(FormatText(FARO_TEXT("Editor", "GrafoNoAbierto", "No se puede abrir {}: {}"), Info != nullptr ? FString(Info->GetName()) : FString(), Error),
                                    EAnnounceCue::Error);
                        return;
                    }
                    SetDocument(std::move(Machine), ItemId, FString("/Game"));
                }
                ReportLater(FString::Printf("{}. {}", ShownStatus, Canvas.DescribeMachine()));
            }

            bool Write(const FString& Path, const FGuid& ItemId, FString& OutError) const
            {
                FAsset Asset;
                Asset.Header.Id = ItemId;
                Asset.Header.Type = EAssetType::AnimStateMachine;
                Asset.Payload = WriteAnimPayload(Canvas.GetMachine());
                // Las dependencias avisan antes de borrar un sonido que se usa aquí, y lo llevan a lo cocinado.
                for (const FAnimNotify& Notify : Canvas.GetMachine().Notifies)
                {
                    const FAssetInfo* const Info = Notify.Sound.IsEmpty() ? nullptr : Context.Assets->FindByReference(Notify.Sound.View());
                    if (Info != nullptr && std::ranges::find(Asset.Header.Dependencies, Info->Header.Id, &FAssetDependency::Id) == Asset.Header.Dependencies.end())
                    {
                        Asset.Header.Dependencies.push_back({Info->Header.Id, Info->Path});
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
                Canvas.MarkSaved();
                Context.OnAssetsChanged.Broadcast(); // el Content Browser lo enseña, y aquí se actualiza el estado
                ReportLater(FormatText(FARO_TEXT("Editor", "GrafoGuardado", "Guardado {}."), GetAssetName()), EAnnounceCue::Success);
                return true;
            }

            bool SaveWithName()
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Animacion", "GuardarTitulo", "Guardar la máquina de estados").ToString();
                Desc.Label = FormatText(FARO_TEXT("Animacion", "GuardarNombre", "Nombre de la máquina de estados, en la carpeta {}"), NewFolder);
                Desc.Accept = FARO_TEXT("Editor", "GrafoBtnGuardar", "Guardar").ToString();
                Desc.Help = FARO_TEXT("Editor", "GrafoGuardarAyuda", "El nombre propuesto vale. Se puede cambiar después en el Content Browser.").ToString();
                const FString Base = FARO_TEXT("Animacion", "NombreBase", "Animacion").ToString();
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

            // Verdadero si se puede cambiar de máquina o cerrar el editor sin perder nada que se quiera.
            bool ConfirmDiscard()
            {
                if (!bOpen || !Canvas.IsModified())
                {
                    return true;
                }
                const HWND Previous = GetFocus();
                const std::wstring Text = FormatText(FARO_TEXT("Editor", "GrafoPreguntaGuardar", "{} tiene cambios sin guardar. ¿Quieres guardarlos?"), GetAssetName()).ToWide();
                const std::wstring Title = FARO_TEXT("Animacion", "GuardarTitulo", "Guardar la máquina de estados").ToString().ToWide();
                const int Answer = MessageBoxW(GetOwner(), Text.c_str(), Title.c_str(), MB_YESNOCANCEL | MB_ICONWARNING);
                ReturnFocus(Previous);
                return Answer == IDNO || (Answer == IDYES && Save());
            }

            HWND Status = nullptr;
            TArray<std::pair<HWND, EAnimAction>> Buttons;
            HWND ValuesLabel = nullptr;
            HWND Values = nullptr;
            HWND Tree = nullptr;
            HWND CanvasWindow = nullptr;
            HWND ProblemsLabel = nullptr;
            HWND ProblemList = nullptr;
            FAnimRenderer Renderer;
            FAnimCanvas Canvas;
            std::unique_ptr<AccessibilityKit::FAccessibleScene> Scene;
            FDelegateHandle AssetsHandle;

            bool bOpen = false;
            FGuid AssetId;     // sin valor: aún no se ha guardado nunca
            FString NewFolder; // dónde guardar una nueva
            uint64 Opened = 0; // cuántas se han abierto
            bool bFramePending = false;
            FString ShownStatus;
            int StatusLines = 1;
            FString Note; // algo que ha pasado sin pedirlo: va detrás del siguiente mensaje

            TArray<FAnimTreeRow> TreeRows;
            TArray<HTREEITEM> TreeItems; // uno por fila
            uint64 TreeOpened = 0;
            bool bSyncingTree = false;
            bool bTreeView = true; // de los dos, el último usado: ahí vuelve el foco

            TArray<FAnimRef> Items; // los elementos del lienzo, en el orden en que se leen
            TArray<uint64> KnownItems;
            TArray<uint64> NamedItems; // de quién es cada nombre de KnownNames
            TArray<FString> KnownNames;
            uint64 KnownFocus = 0;
            bool bFocusSpoken = false; // el último Refresh ha llevado el foco del lector a otro elemento

            TArray<FString> Clips;
            std::map<FString, float> Durations;
            FString ClipsPath;
            FString ClipsError;
            bool bClipsLoaded = false;
            TArray<FAnimProblem> Problems;
            uint64 CheckedState = 0;

            FAnimSession Session;
            uint64 TestedState = 0;
            FString LastNotify;
            int32 NotifyCount = 0;
            static constexpr int32 ManyChanges = 10; // en un segundo
            FString LastChange;                      // el último cambio de estado, quizá aún sin decir
            int32 Changes = 0;                       // cuántos desde que se dijo el anterior
            double SinceChange = 0.0;
            bool bEndlessTold = false;
            Audio::FSoundCueState CueState;
            uint64 PlayedNotifies = 0;

            int Held = 0; // botón del ratón pulsado sobre el lienzo (VK_*)
            FVector2 PanFrom;
            bool bPanned = false;
        };

        LRESULT CALLBACK CanvasWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<const CREATESTRUCTW*>(LParam)->lpCreateParams));
            }
            auto* const Panel = reinterpret_cast<FAnimationPanel*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            LRESULT Result = 0;
            if (Panel != nullptr && Panel->HandleCanvasMessage(Message, WParam, LParam, Result))
            {
                return Result;
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }
    }

    std::unique_ptr<FEditorPanel> CreateAnimationPanel(FEditorContext& Context) { return std::make_unique<FAnimationPanel>(EEditorPanelId::Animation, Context); }
}
