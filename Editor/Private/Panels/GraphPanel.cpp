// GraphPanel.cpp — panel Grafo: lienzo para programar conectando nodos (etapa 11C).
//
// Reparto: FGraphCanvas (puro, con pruebas) sabe qué hay y qué hace el ratón; este archivo lo dibuja con
// Direct2D, abre los diálogos, guarda y lo cuenta al lector de pantalla.
//
//  - Todo lo que se ve se distingue sin color: los pines, por su forma según el tipo; los que no encajan
//    mientras se lleva un cable, por un aspa; lo elegido, por un marco más grueso; un error, por un signo
//    de exclamación. Los colores son los del tema, así que el alto contraste vale sin hacer nada más.
//  - Cada nodo y cada comentario es un hijo UIA (FAccessibleScene) con sus pines en la ayuda. Con el teclado:
//    izquierda y derecha recorren nodos, arriba y abajo sus pines, Intro actúa sobre el pin.
//  - Un clic en un pin engancha el cable al ratón: conectar nunca exige arrastrar.
#include <windows.h>

#include <windowsx.h>

#include <commctrl.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

#include "AccessibleControls.h"
#include "AccessibleScene.h"
#include "Assets/AssetRegistry.h"
#include "Dialogs/ColorDialog.h"
#include "Dialogs/GraphDialogs.h"
#include "Dialogs/NameDialog.h"
#include "GameFramework/Actor.h"
#include "Graph/GraphCanvas.h"
#include "Graph/GraphCompiler.h"
#include "Panels/EditorPanel.h"
#include "Preferences/EditorTheme.h"
#include "Reflection/Registry.h"

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")

namespace Faro::Editor
{
    using namespace Faro::Scripting;
    using Microsoft::WRL::ComPtr;

    namespace
    {
        constexpr wchar_t CanvasClassName[] = L"FaroEditorGraphCanvas";
        constexpr int IdCanvas = 600;
        constexpr int IdMessages = 601;
        constexpr int FirstButtonId = 610;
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

        // El marco de foco de los botones y de la lista lo dibuja el panel, alrededor: hay que repintarlo
        // tanto al llegar el foco como al irse.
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

        // Intro en la lista de problemas, igual que un doble clic. Sin esto se la quedaría el diálogo.
        LRESULT CALLBACK MessagesProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR)
        {
            if (Message == WM_GETDLGCODE)
            {
                const auto* const Pressed = reinterpret_cast<const MSG*>(LParam);
                const bool bReturn = Pressed != nullptr && Pressed->message == WM_KEYDOWN && Pressed->wParam == VK_RETURN;
                return DefSubclassProc(Window, Message, WParam, LParam) | (bReturn ? DLGC_WANTMESSAGE : 0);
            }
            if (Message == WM_KEYDOWN && WParam == VK_RETURN)
            {
                SendMessageW(GetParent(Window), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(Window), LBN_DBLCLK), reinterpret_cast<LPARAM>(Window));
                return 0;
            }
            if (Message == WM_NCDESTROY)
            {
                RemoveWindowSubclass(Window, MessagesProc, SubclassId);
            }
            return DefSubclassProc(Window, Message, WParam, LParam);
        }

        // Dibuja el modelo. Los recursos se crean al primer uso y se rehacen si se pierde el dispositivo.
        class FGraphRenderer
        {
        public:
            // Letra del editor. Devuelve cuántos píxeles mide una unidad del lienzo sin zoom.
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
                Widths.clear();
                if (FAILED(DirectWrite->CreateTextFormat(Description.lfFaceName, nullptr, static_cast<DWRITE_FONT_WEIGHT>(std::clamp(Description.lfWeight, 100L, 900L)),
                                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, FGraphCanvas::NominalFontSize, L"", &Format)))
                {
                    return 1.0f;
                }
                Format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                Format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                // Lo que no cabe acaba en puntos suspensivos: se ve que falta algo.
                ComPtr<IDWriteInlineObject> Ellipsis;
                if (SUCCEEDED(DirectWrite->CreateEllipsisTrimmingSign(Format.Get(), &Ellipsis)))
                {
                    const DWRITE_TRIMMING Trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
                    Format->SetTrimming(&Trimming, Ellipsis.Get());
                }
                return static_cast<float>(std::abs(Description.lfHeight)) / FGraphCanvas::NominalFontSize;
            }

            [[nodiscard]] float Measure(const FString& Text)
            {
                const auto Known = Widths.find(Text.ToStdString());
                if (Known != Widths.end())
                {
                    return Known->second;
                }
                const std::wstring Wide = Text.ToWide();
                float Width = static_cast<float>(Wide.size()) * 6.5f;
                ComPtr<IDWriteTextLayout> Layout;
                DWRITE_TEXT_METRICS Metrics = {};
                if (Format && SUCCEEDED(DirectWrite->CreateTextLayout(Wide.c_str(), static_cast<UINT32>(Wide.size()), Format.Get(), 10000.0f, 100.0f, &Layout)) &&
                    SUCCEEDED(Layout->GetMetrics(&Metrics)))
                {
                    Width = std::ceil(Metrics.widthIncludingTrailingWhitespace);
                }
                Widths.emplace(Text.ToStdString(), Width);
                return Width;
            }

            // Falso si Direct2D no está disponible.
            bool Draw(HWND Window, const FGraphCanvas& Canvas, const std::set<int32>& Faulty, const FString& EmptyText)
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
                if (EmptyText.IsEmpty())
                {
                    const FVector2 Offset = Canvas.ToScreen({0, 0});
                    Target->SetTransform(D2D1::Matrix3x2F::Scale(Canvas.GetScale(), Canvas.GetScale()) * D2D1::Matrix3x2F::Translation(Offset.X, Offset.Y));
                    DrawContent(Canvas, Faulty, GetFocus() == Window);
                }
                else
                {
                    const float Scale = Canvas.GetScale();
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
                    Stroke({Thickness * 0.5f, Thickness * 0.5f, static_cast<float>(Size.width) - Thickness, static_cast<float>(Size.height) - Thickness},
                           EThemeColor::Highlight, Thickness);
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
                // 96 PPP fijos: aquí una unidad es un píxel y la escala la pone el lienzo.
                const D2D1_RENDER_TARGET_PROPERTIES Properties =
                    D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), 96.0f, 96.0f);
                if (!DashedStyle)
                {
                    Factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER,
                                                                           10.0f, D2D1_DASH_STYLE_DASH),
                                               nullptr, 0, &DashedStyle);
                }
                return SUCCEEDED(Factory->CreateHwndRenderTarget(Properties, D2D1::HwndRenderTargetProperties(Window, Size), &Target)) &&
                       SUCCEEDED(Target->CreateSolidColorBrush(ToColor(EThemeColor::WindowText), &Brush));
            }

            ID2D1Brush* Use(EThemeColor Color)
            {
                Brush->SetColor(ToColor(Color));
                return Brush.Get();
            }
            void Fill(const FGraphRect& Rect, EThemeColor Color) { Target->FillRectangle(ToRect(Rect), Use(Color)); }
            void Stroke(const FGraphRect& Rect, EThemeColor Color, float Width, bool bDashed = false)
            {
                Target->DrawRectangle(ToRect(Rect), Use(Color), Width, bDashed ? DashedStyle.Get() : nullptr);
            }
            void DrawString(const FString& Text, const FGraphRect& Rect, EThemeColor Color)
            {
                const std::wstring Wide = Text.ToWide();
                Target->DrawText(Wide.c_str(), static_cast<UINT32>(Wide.size()), Format.Get(), ToRect(Rect), Use(Color), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            }

            // Una línea del grosor pedido, pero nunca de menos de un píxel aunque se aleje la vista.
            [[nodiscard]] static float Thickness(const FGraphCanvas& Canvas, float Width) { return std::max(Width, 1.0f / Canvas.GetScale()); }

            void DrawWire(const FVector2& From, const FVector2& To, EThemeColor Color, float Width, bool bDashed = false)
            {
                const FGraphCanvas::FWireCurve Curve = FGraphCanvas::MakeWire(From, To);
                ComPtr<ID2D1PathGeometry> Path;
                ComPtr<ID2D1GeometrySink> Sink;
                if (FAILED(Factory->CreatePathGeometry(&Path)) || FAILED(Path->Open(&Sink)))
                {
                    return;
                }
                Sink->BeginFigure(ToPoint(Curve.Points[0]), D2D1_FIGURE_BEGIN_HOLLOW);
                Sink->AddBezier(D2D1::BezierSegment(ToPoint(Curve.Points[1]), ToPoint(Curve.Points[2]), ToPoint(Curve.Points[3])));
                Sink->EndFigure(D2D1_FIGURE_END_OPEN);
                if (SUCCEEDED(Sink->Close()))
                {
                    Target->DrawGeometry(Path.Get(), Use(Color), Width, bDashed ? DashedStyle.Get() : nullptr);
                }
            }

            void DrawPolygon(const std::vector<FVector2>& Points, bool bFilled, float Width)
            {
                ComPtr<ID2D1PathGeometry> Path;
                ComPtr<ID2D1GeometrySink> Sink;
                if (FAILED(Factory->CreatePathGeometry(&Path)) || FAILED(Path->Open(&Sink)))
                {
                    return;
                }
                Sink->BeginFigure(ToPoint(Points.front()), D2D1_FIGURE_BEGIN_FILLED);
                for (size_t Index = 1; Index < Points.size(); ++Index)
                {
                    Sink->AddLine(ToPoint(Points[Index]));
                }
                Sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                if (SUCCEEDED(Sink->Close()))
                {
                    Target->FillGeometry(Path.Get(), Use(bFilled ? EThemeColor::WindowText : EThemeColor::Window));
                    Target->DrawGeometry(Path.Get(), Use(EThemeColor::WindowText), Width);
                }
            }

            // Una forma por familia de tipos. Relleno = conectado; hueco = libre.
            void DrawPinShape(const FGraphPinLayout& Pin, float Width)
            {
                const FVector2 C = Pin.Center;
                constexpr float R = FGraphCanvas::PinRadius;
                const auto Points = [&C](std::initializer_list<FVector2> Offsets)
                {
                    std::vector<FVector2> Result;
                    for (const FVector2& Offset : Offsets)
                    {
                        Result.push_back(C + Offset);
                    }
                    return Result;
                };
                switch (Pin.Type)
                {
                case EGraphType::Exec: DrawPolygon(Points({{-R, -R}, {R, 0}, {-R, R}}), Pin.bConnected, Width); break;            // flecha
                case EGraphType::Bool: DrawPolygon(Points({{0, -R - 1}, {R + 1, 0}, {0, R + 1}, {-R - 1, 0}}), Pin.bConnected, Width); break; // rombo
                case EGraphType::Integer: DrawPolygon(Points({{-R + 1, -R + 1}, {R - 1, -R + 1}, {R - 1, R - 1}, {-R + 1, R - 1}}), Pin.bConnected, Width); break;
                case EGraphType::String:
                case EGraphType::Name:
                case EGraphType::Text: DrawPolygon(Points({{-R - 1, -3}, {R + 1, -3}, {R + 1, 3}, {-R - 1, 3}}), Pin.bConnected, Width); break; // línea de texto
                case EGraphType::Vector:
                case EGraphType::Rotator: DrawPolygon(Points({{0, -R - 1}, {R + 1, R}, {-R - 1, R}}), Pin.bConnected, Width); break; // tres puntas, tres números
                case EGraphType::Object:
                    DrawPolygon(Points({{-R * 0.5f, -R}, {R * 0.5f, -R}, {R, 0}, {R * 0.5f, R}, {-R * 0.5f, R}, {-R, 0}}), Pin.bConnected, Width);
                    break;
                case EGraphType::Number:
                case EGraphType::Color:
                {
                    const D2D1_ELLIPSE Circle{ToPoint(C), R, R};
                    Target->FillEllipse(Circle, Use(Pin.bConnected ? EThemeColor::WindowText : EThemeColor::Window));
                    Target->DrawEllipse(Circle, Use(EThemeColor::WindowText), Width);
                    if (Pin.Type == EGraphType::Color) // con un punto dentro, para no confundirlo con un número
                    {
                        Target->FillEllipse({ToPoint(C), 2.0f, 2.0f}, Use(Pin.bConnected ? EThemeColor::Window : EThemeColor::WindowText));
                    }
                    break;
                }
                }
            }

            void DrawContent(const FGraphCanvas& Canvas, const std::set<int32>& Faulty, bool bFocused)
            {
                const float Thin = Thickness(Canvas, 1.5f);
                const float Selected = std::max(4.0f, 3.0f / Canvas.GetScale());
                for (const FGraphComment& Comment : Canvas.GetDocument().Comments)
                {
                    const FGraphRect Rect = FGraphCanvas::GetCommentRect(Comment);
                    const bool bSelected = Canvas.GetSelectedComments().contains(Comment.Id);
                    const FGraphRect Title{Rect.X, Rect.Y, Rect.Width, FGraphCanvas::CommentTitleHeight};
                    Fill(Title, bSelected ? EThemeColor::Highlight : EThemeColor::Face);
                    DrawString(Comment.Text, {Title.X + 8.0f, Title.Y, Title.Width - 16.0f, Title.Height},
                               bSelected ? EThemeColor::HighlightText : EThemeColor::FaceText);
                    Stroke(Rect, bSelected ? EThemeColor::Highlight : EThemeColor::WindowText, bSelected ? Selected : Thin, true);
                    // Las rayas de la esquina: por ahí se cambia el tamaño.
                    for (const float Offset : {6.0f, 12.0f, 18.0f})
                    {
                        Target->DrawLine({Rect.Right() - Offset, Rect.Bottom() - 2.0f}, {Rect.Right() - 2.0f, Rect.Bottom() - Offset}, Use(EThemeColor::WindowText), Thin);
                    }
                }
                for (const FGraphConnection& Connection : Canvas.GetGraph().GetConnections())
                {
                    const FGraphPinLayout* const From = Canvas.FindPinLayout({Connection.From, true});
                    const FGraphPinLayout* const To = Canvas.FindPinLayout({Connection.To, false});
                    if (From != nullptr && To != nullptr)
                    {
                        const bool bSelected = Canvas.GetSelectedWire() == Connection;
                        // El orden de ejecución, con línea gruesa; los datos, con fina.
                        const float Width = bSelected ? 6.0f : From->Type == EGraphType::Exec ? 3.5f : 1.5f;
                        DrawWire(From->Center, To->Center, bSelected ? EThemeColor::Highlight : EThemeColor::WindowText, Thickness(Canvas, Width));
                    }
                }
                const FGraphPinEnd* const Pending = Canvas.GetPendingWire();
                for (const FGraphNodeLayout& Node : Canvas.GetLayout())
                {
                    DrawNode(Canvas, Node, Faulty.contains(Node.Id), Pending, Thin, Selected);
                }
                // El cursor del teclado sobre algo sin elegir: marco discontinuo, separado del borde.
                if (const std::optional<FGraphItem>& Cursor = Canvas.GetCursor(); bFocused && Cursor && !Canvas.IsSelected(*Cursor))
                {
                    const FGraphRect Rect = Canvas.GetItemRect(*Cursor);
                    const float Away = 6.0f / Canvas.GetScale();
                    Stroke({Rect.X - Away, Rect.Y - Away, Rect.Width + 2.0f * Away, Rect.Height + 2.0f * Away}, EThemeColor::WindowText, 3.0f / Canvas.GetScale(), true);
                }
                if (Pending != nullptr)
                {
                    if (const FGraphPinLayout* const Start = Canvas.FindPinLayout(*Pending))
                    {
                        const FVector2 Mouse = Canvas.GetMousePosition();
                        DrawWire(Pending->bOutput ? Start->Center : Mouse, Pending->bOutput ? Mouse : Start->Center, EThemeColor::Highlight, Thickness(Canvas, 4.0f),
                                 true);
                    }
                }
                if (const std::optional<FGraphRect> Marquee = Canvas.GetMarquee())
                {
                    Stroke(*Marquee, EThemeColor::Highlight, Thickness(Canvas, 2.0f), true);
                }
            }

            void DrawNode(const FGraphCanvas& Canvas, const FGraphNodeLayout& Node, bool bFaulty, const FGraphPinEnd* Pending, float Thin, float SelectedWidth)
            {
                const bool bSelected = Canvas.GetSelectedNodes().contains(Node.Id);
                const FGraphRect Header{Node.Rect.X, Node.Rect.Y, Node.Rect.Width, FGraphCanvas::HeaderHeight};
                Fill(Node.Rect, EThemeColor::Window);
                Fill(Header, bSelected ? EThemeColor::Highlight : EThemeColor::Face);
                const float TitleWidth = Node.Rect.Width - 16.0f - (bFaulty ? 20.0f : 0.0f);
                DrawString(Node.Title, {Header.X + 10.0f, Header.Y, TitleWidth, Header.Height}, bSelected ? EThemeColor::HighlightText : EThemeColor::FaceText);
                Target->DrawLine({Header.X, Header.Bottom()}, {Header.Right(), Header.Bottom()}, Use(EThemeColor::WindowText), Thin);
                Stroke(Node.Rect, bSelected ? EThemeColor::Highlight : EThemeColor::WindowText, bSelected ? SelectedWidth : Thin);
                if (bFaulty)
                {
                    const FGraphRect Sign{Header.Right() - 24.0f, Header.Y + 5.0f, 18.0f, 18.0f};
                    Fill(Sign, EThemeColor::WindowText);
                    DrawString("!", {Sign.X + 7.0f, Sign.Y, 11.0f, Sign.Height}, EThemeColor::Window);
                }
                for (const FGraphPinLayout& Pin : Node.Pins)
                {
                    DrawPinShape(Pin, Thin);
                    DrawString(Pin.Label, Pin.LabelRect, EThemeColor::WindowText);
                    if (!Pin.Value.IsEmpty())
                    {
                        // Con recuadro, se puede cambiar; sin él, solo informa.
                        if (Pin.bEditable)
                        {
                            Stroke(Pin.ValueRect, EThemeColor::WindowText, Thin);
                        }
                        DrawString(Pin.Value, {Pin.ValueRect.X + 6.0f, Pin.ValueRect.Y, Pin.ValueRect.Width - 8.0f, Pin.ValueRect.Height}, EThemeColor::WindowText);
                    }
                    if (Canvas.GetCurrentPin() == Pin.End)
                    {
                        const float Left = std::min(Pin.Center.X - 9.0f, Pin.LabelRect.X - 3.0f);
                        const float Right = std::max(Pin.Center.X + 9.0f, Pin.LabelRect.Right() + 3.0f);
                        Stroke({Left, Pin.LabelRect.Y + 1.0f, Right - Left, Pin.LabelRect.Height - 2.0f}, EThemeColor::Highlight, std::max(3.0f, 3.0f / Canvas.GetScale()));
                    }
                    if (Pending != nullptr && *Pending != Pin.End && !CanConnectPins(Canvas.GetGraph(), *Pending, Pin.End))
                    {
                        constexpr float Size = 8.0f;
                        for (const float Side : {-1.0f, 1.0f})
                        {
                            Target->DrawLine({Pin.Center.X - Size, Pin.Center.Y - Size * Side}, {Pin.Center.X + Size, Pin.Center.Y + Size * Side},
                                             Use(EThemeColor::WindowText), Thickness(Canvas, 2.0f));
                        }
                    }
                }
            }

            ComPtr<ID2D1Factory> Factory;
            ComPtr<IDWriteFactory> DirectWrite;
            ComPtr<IDWriteTextFormat> Format;
            ComPtr<ID2D1StrokeStyle> DashedStyle;
            ComPtr<ID2D1HwndRenderTarget> Target;
            ComPtr<ID2D1SolidColorBrush> Brush;
            std::unordered_map<std::string, float> Widths; // medir cuesta, y los nombres se repiten mucho
        };

        class FGraphPanel final : public FEditorPanel, public AccessibilityKit::ISceneItemSource
        {
        public:
            using FEditorPanel::FEditorPanel;

            ~FGraphPanel() override
            {
                Context.GraphAction = nullptr;
                Context.CanGraphAction = nullptr;
                Context.GetGraphStepLabel = nullptr;
                Context.EditGraph = nullptr;
                Context.NewGraph = nullptr;
                Context.ConfirmCloseGraph = nullptr;
                Context.OnAssetsChanged.Remove(AssetsHandle);
                Context.OnGameCodeReloaded.Remove(CodeHandle);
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
                    // Primero se suelta la selección: un Esc de más no debe llevarse de aquí.
                    if (GetFocus() != CanvasWindow || !Canvas.HasSelection())
                    {
                        return false;
                    }
                    Canvas.ClearSelection();
                    Refresh();
                    Report(Canvas.DescribeSelection());
                    return true;
                }
                EndButton();
                Refresh();
                Report(FARO_TEXT("Editor", "GrafoCancelado", "Cancelado.").ToString());
                return true;
            }

            // Esc a medio arrastre, tenga quien tenga el foco.
            bool HandleDragKey(UINT Key) override { return Key == VK_ESCAPE && Held != 0 && HandleEscape(); }

            void ApplyFont() override
            {
                Canvas.SetBaseScale(Renderer.SetFont(Context.Font));
                Canvas.SetTextMeasure([this](const FString& Text) { return Renderer.Measure(Text); });
                FEditorPanel::ApplyFont();
                SendMessageW(Messages, LB_SETITEMHEIGHT, 0, GetLineHeight());
                InvalidateRect(CanvasWindow, nullptr, FALSE);
            }

            // --- AccessibilityKit::ISceneItemSource -------------------------------------------------
            int32 GetSceneItemCount() override
            {
                return bOpen ? static_cast<int32>(Canvas.GetGraph().GetNodes().size() + Canvas.GetDocument().Comments.size()) : 0;
            }

            uint64 GetSceneItemId(int32 Index) override
            {
                if (Index < 0 || Index >= GetSceneItemCount())
                {
                    return 0;
                }
                const FGraphItem& Item = Canvas.GetItemOrder()[static_cast<size_t>(Index)]; // el orden de las flechas
                return MakeItemId(Item.Id, Item.bComment);
            }

            bool CanSceneItemsHaveFocus() override { return true; }
            uint64 GetFocusedSceneItem() override
            {
                const std::optional<FGraphItem>& Cursor = Canvas.GetCursor();
                return bOpen && Cursor ? MakeItemId(Cursor->Id, Cursor->bComment) : 0;
            }

            bool GetSceneItemInfo(uint64 Item, AccessibilityKit::FSceneItemInfo& OutInfo) override
            {
                const int32 ItemId = FindItem(Item);
                if (ItemId == 0)
                {
                    return false;
                }
                FGraphRect Rect;
                if (IsComment(Item))
                {
                    const FGraphComment& Comment = *Canvas.FindComment(ItemId);
                    OutInfo.Name = !Comment.Text.IsEmpty() ? Comment.Text : FARO_TEXT("Editor", "GrafoComentarioVacio", "Comentario sin texto").ToString();
                    OutInfo.TypeName = FARO_TEXT("Editor", "GrafoTipoComentario", "comentario").ToString();
                    OutInfo.bSelected = Canvas.GetSelectedComments().contains(ItemId);
                    Rect = FGraphCanvas::GetCommentRect(Comment);
                }
                else
                {
                    const FGraphNodeLayout& Node = *Canvas.FindLayout(ItemId);
                    OutInfo.Name = Node.Title;
                    OutInfo.TypeName = FARO_TEXT("Editor", "GrafoTipoNodo", "nodo").ToString();
                    OutInfo.HelpText = Canvas.DescribePins(ItemId);
                    for (const FGraphCompileMessage& Message : CompileMessages)
                    {
                        if (Message.Node == ItemId)
                        {
                            OutInfo.HelpText = FString::Printf("{} {}", DescribeMessage(Message), OutInfo.HelpText);
                        }
                    }
                    if (const auto& Pin = Canvas.GetCurrentPin(); Pin && Pin->Pin.Node == ItemId)
                    {
                        OutInfo.HelpText = FString::Printf("{} {}", FormatText(FARO_TEXT("Editor", "GrafoPinActual", "Pin actual: {}"), Canvas.DescribePin(*Pin)),
                                                           OutInfo.HelpText);
                    }
                    OutInfo.bSelected = Canvas.GetSelectedNodes().contains(ItemId);
                    Rect = Node.Rect;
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
                const int32 ItemId = FindItem(Item);
                if (ItemId == 0 || Canvas.IsDragging())
                {
                    return;
                }
                const bool bAdd = Op == AccessibilityKit::ESceneSelectOp::Add;
                if (Op == AccessibilityKit::ESceneSelectOp::Remove)
                {
                    IsComment(Item) ? Canvas.DeselectComment(ItemId) : Canvas.DeselectNode(ItemId);
                }
                else
                {
                    IsComment(Item) ? Canvas.SelectComment(ItemId, bAdd) : Canvas.SelectNode(ItemId, bAdd);
                }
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
                        OutResult |= DLGC_WANTMESSAGE; // si no, el diálogo se quedaría con Intro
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
                        Canvas.Frame();
                    }
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                    return true;
                case WM_SETFOCUS:
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                    if (Scene)
                    {
                        Scene->NotifyFocusChanged(); // el lector va al nodo actual y no se queda en el lienzo
                    }
                    return false;
                case WM_KILLFOCUS: InvalidateRect(CanvasWindow, nullptr, FALSE); return false;
                case WM_KEYDOWN: return OnCanvasKey(static_cast<UINT>(WParam));
                case WM_LBUTTONDOWN:
                case WM_LBUTTONDBLCLK:
                {
                    SetFocus(CanvasWindow);
                    if (!bOpen || Held != 0)
                    {
                        return true;
                    }
                    MenuPosition.reset();
                    Held = VK_LBUTTON;
                    SetCapture(CanvasWindow);
                    const FVector2 Mouse = GetMouse(LParam);
                    OnGesture(Message == WM_LBUTTONDBLCLK ? Canvas.DoubleClick(Mouse) : Canvas.MouseDown(Mouse, (WParam & (MK_CONTROL | MK_SHIFT)) != 0));
                    return true;
                }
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
                        return bOpen; // sin grafo, el menú contextual sigue valiendo
                    }
                    EndButton();
                    if (bPanned || Message == WM_MBUTTONUP)
                    {
                        return true;
                    }
                    Canvas.SelectUnderMouse(PanFrom);
                    MenuPosition = Canvas.ToCanvas(PanFrom);
                    Refresh();
                    return false; // Windows pide entonces el menú contextual
                case WM_MOUSEMOVE: OnCanvasMouseMove(GetMouse(LParam)); return true;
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
                    if (!bOpen)
                    {
                        return true;
                    }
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
                case WM_SETCURSOR:
                    if (LOWORD(LParam) == HTCLIENT)
                    {
                        POINT Mouse = {};
                        GetCursorPos(&Mouse);
                        ScreenToClient(CanvasWindow, &Mouse);
                        SetCursor(LoadCursorW(nullptr, ChooseCursor({static_cast<float>(Mouse.x), static_cast<float>(Mouse.y)})));
                        OutResult = TRUE;
                        return true;
                    }
                    return false;
                default: return false;
                }
            }

        protected:
            FText GetDescription() const override
            {
                return FARO_TEXT("Editor", "GrafoPanelAyuda",
                                 "Programa el comportamiento de un actor conectando nodos. Con el ratón: clic derecho en vacío para añadir un nodo; clic en un "
                                 "pin y otro clic en el pin de destino, o arrastrar de uno a otro, para conectarlos; soltar el cable en vacío enseña "
                                 "solo los nodos que encajan. Con el teclado: Ctrl+E añade un nodo, izquierda y derecha recorren los nodos y comentarios, arriba y abajo los "
                                 "pines, e Intro cambia el valor del pin o empieza y termina un cable. Todas las órdenes están en el menú Grafo.");
            }

            void OnCreate() override
            {
                Status = CreateLabel(FString());
                struct FButton
                {
                    EGraphAction Action;
                    FText Label;
                    FText Help;
                };
                const FButton Items[] = {
                    {EGraphAction::New, FARO_TEXT("Editor", "GrafoBtnNuevo", "Grafo nuevo"),
                     FARO_TEXT("Editor", "GrafoBtnNuevoAyuda", "Elige la clase de actor y empieza un grafo vacío.")},
                    {EGraphAction::AddNode, FARO_TEXT("Editor", "GrafoBtnNodo", "Añadir nodo"),
                     FARO_TEXT("Editor", "GrafoBtnNodoAyuda", "Abre el buscador con todos los nodos que se pueden añadir.")},
                    {EGraphAction::AddVariable, FARO_TEXT("Editor", "GrafoBtnVariable", "Variable nueva"),
                     FARO_TEXT("Editor", "GrafoBtnVariableAyuda", "Crea una variable. Sus nodos de leer y cambiar aparecen en el buscador.")},
                    {EGraphAction::AddComment, FARO_TEXT("Editor", "GrafoBtnComentario", "Comentario"),
                     FARO_TEXT("Editor", "GrafoBtnComentarioAyuda", "Rodea los nodos elegidos con un recuadro que lleva un texto.")},
                    {EGraphAction::Compile, FARO_TEXT("Editor", "GrafoBtnCompilar", "Comprobar"),
                     FARO_TEXT("Editor", "GrafoBtnCompilarAyuda", "Comprueba que el grafo se puede ejecutar y enseña los problemas.")},
                    {EGraphAction::Save, FARO_TEXT("Editor", "GrafoBtnGuardar", "Guardar"),
                     FARO_TEXT("Editor", "GrafoBtnGuardarAyuda", "Guarda el grafo como recurso del juego.")},
                    {EGraphAction::Frame, FARO_TEXT("Editor", "GrafoBtnEncuadrar", "Encuadrar"),
                     FARO_TEXT("Editor", "GrafoBtnEncuadrarAyuda", "Ajusta la vista a los nodos elegidos o, si no hay, a todo el grafo.")},
                };
                for (const FButton& Item : Items)
                {
                    const FString Label = Item.Label.ToString();
                    HWND Button = CreateChild(L"BUTTON", WS_TABSTOP | BS_PUSHBUTTON, 0, FirstButtonId + static_cast<int>(Buttons.size()), Label, Label);
                    AccessibilityKit::SetContextHelp(Button, Item.Help.ToString());
                    SetWindowSubclass(Button, FocusFrameProc, 1, 0);
                    Buttons.push_back({Button, Item.Action});
                }

                const FString Name = FARO_TEXT("Editor", "GrafoLienzo", "Lienzo del grafo").ToString();
                if (RegisterCanvasClass())
                {
                    CanvasWindow = CreateWindowExW(0, CanvasClassName, Name.ToWide().c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, Hwnd,
                                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdCanvas)), GetModuleHandleW(nullptr), this);
                }
                AccessibilityKit::SetContextHelp(
                    CanvasWindow,
                    FARO_TEXT("Editor", "GrafoLienzoAyuda",
                              "Ratón: clic elige; Ctrl o Mayús con clic añade o quita de la selección; arrastrar un nodo lo mueve y arrastrar en vacío elige "
                              "con un recuadro. Un clic en un pin engancha un cable y el siguiente clic lo suelta; también se puede arrastrar. En un recuadro "
                              "con un valor, un clic lo cambia. La rueda acerca y aleja; con Mayús, desplaza a los lados; el botón central o el derecho "
                              "arrastrados desplazan la vista. Un comentario se mueve por su título y cambia de tamaño por la esquina inferior derecha. Teclado: "
                              "izquierda y derecha recorren los nodos y comentarios; con Mayús, sin cambiar lo elegido, y Ctrl+Espacio añade o quita el actual; arriba y "
                              "abajo recorren los pines del nodo; Intro cambia el valor del pin, empieza un cable o lo termina; Esc lo cancela; Ctrl+E añade un nodo y "
                              "Ctrl+J uno que encaje con el pin; F2 cambia el texto de un comentario y Alt+flechas su tamaño; "
                              "Supr elimina; Ctrl+flechas mueven lo elegido y Ctrl+Mayús+flechas la vista. Formas de los pines: flecha, orden de "
                              "ejecución; rombo, sí o no; cuadrado, número entero; círculo, número decimal; barra, texto; triángulo, vector o rotación; "
                              "hexágono, objeto; círculo con un punto, color. Rellena está conectada; hueca, libre.")
                        .ToString());
                Scene = std::make_unique<AccessibilityKit::FAccessibleScene>(CanvasWindow, *this);
                Scene->SetName(Name);
                Scene->SetLocalizedType(FARO_TEXT("Editor", "GrafoTipoUia", "grafo").ToString());

                const FString ListName = FARO_TEXT("Editor", "GrafoProblemas", "Problemas del grafo").ToString();
                MessagesLabel = CreateLabel(ListName);
                Messages = CreateChild(L"LISTBOX", WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, IdMessages, ListName);
                AccessibilityKit::SetContextHelp(Messages, FARO_TEXT("Editor", "GrafoProblemasAyuda",
                                                                     "Lo que ha encontrado la última comprobación. Al recorrerla se elige en el lienzo el nodo "
                                                                     "de cada problema; Intro o un doble clic llevan además el foco a él.")
                                                               .ToString());
                SetWindowSubclass(Messages, FocusFrameProc, 1, 0);
                SetWindowSubclass(Messages, MessagesProc, 2, 0);
                RememberFocus(CanvasWindow); // al entrar en el panel, al lienzo y no al primer botón

                Context.GraphAction = [this](EGraphAction Action) { Act(Action); };
                Context.CanGraphAction = [this](EGraphAction Action) { return CanAct(Action); };
                Context.GetGraphStepLabel = [this](bool bRedo) { return bRedo ? Canvas.GetRedoLabel() : Canvas.GetUndoLabel(); };
                Context.EditGraph = [this](const FGuid& ItemId) { OpenGraph(ItemId); };
                Context.NewGraph = [this](const FString& Folder) { NewGraph(Folder); };
                Context.ConfirmCloseGraph = [this] { return ConfirmDiscard(); };
                AssetsHandle = Context.OnAssetsChanged.Add([this] { UpdateStatus(); });
                CodeHandle = Context.OnGameCodeReloaded.Add(
                    [this]
                    {
                        Canvas.InvalidateLayout();
                        Refresh();
                    });
                UpdateMessages();
                UpdateStatus();
                Scene->SetDescription(GetEmptyText());
            }

            void OnPaint(HDC Dc) override
            {
                const HWND Focus = GetFocus();
                if (Focus == nullptr || Focus == CanvasWindow || GetParent(Focus) != Hwnd)
                {
                    return; // el lienzo dibuja el suyo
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
                const int Gap = Frame + Px(2.0f); // cabe el marco de foco sin tapar nada
                const int Left = static_cast<int>(Inner.left);
                const int Width = static_cast<int>(Inner.right - Inner.left);
                MoveWindow(Status, Left, Inner.top, Width, Line, TRUE);
                // En las filas que hagan falta: con letra grande o panel estrecho no se corta ningún botón.
                int X = Frame;
                int Y = static_cast<int>(Inner.top) + Line + Frame;
                const int ButtonHeight = std::max(Line + Px(4.0f), Px(24.0f));
                for (const auto& [Button, Action] : Buttons)
                {
                    const int ButtonWidth = std::min(TextWidth(Button) + Px(20.0f), std::max(0, Width - 2 * Frame));
                    if (X > Frame && X + ButtonWidth > Width - Frame)
                    {
                        X = Frame;
                        Y += ButtonHeight + Gap;
                    }
                    MoveWindow(Button, Left + X, Y, ButtonWidth, ButtonHeight, TRUE);
                    X += ButtonWidth + Gap;
                }
                Y += ButtonHeight + Gap;
                int Bottom = static_cast<int>(Inner.bottom);
                if (!CompileMessages.empty())
                {
                    const int ListHeight = std::clamp(Line * std::min(static_cast<int>(CompileMessages.size()), 4) + Px(6.0f), 0, std::max(0, (Bottom - Y) / 2));
                    Bottom -= Frame;
                    MoveWindow(Messages, Left + Frame, Bottom - ListHeight, std::max(0, Width - 2 * Frame), ListHeight, TRUE);
                    MoveWindow(MessagesLabel, Left, Bottom - ListHeight - Frame - Line, Width, Line, TRUE);
                    Bottom -= ListHeight + Frame + Line;
                }
                MoveWindow(CanvasWindow, Left, Y, Width, std::max(0, Bottom - Y), TRUE);
            }

            LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM /*LParam*/, bool& bHandled) override
            {
                bHandled = false;
                if (Message != WM_COMMAND)
                {
                    return 0;
                }
                const int ItemId = LOWORD(WParam);
                const int Code = HIWORD(WParam);
                if (ItemId >= FirstButtonId && ItemId < FirstButtonId + static_cast<int>(Buttons.size()) && Code == BN_CLICKED)
                {
                    bHandled = true;
                    MenuPosition.reset();
                    Act(Buttons[static_cast<size_t>(ItemId - FirstButtonId)].second);
                }
                else if (ItemId == IdMessages && (Code == LBN_SELCHANGE || Code == LBN_DBLCLK))
                {
                    bHandled = true;
                    ShowMessage(static_cast<int>(SendMessageW(Messages, LB_GETCURSEL, 0, 0)));
                    if (Code == LBN_DBLCLK)
                    {
                        SetFocus(CanvasWindow);
                        ReportLater(Canvas.DescribeSelection());
                    }
                }
                return 0;
            }

        private:
            [[nodiscard]] HWND GetOwner() const { return GetAncestor(Hwnd, GA_ROOT); }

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

            // --- Voz --------------------------------------------------------------------------------
            [[nodiscard]] static AccessibilityKit::FAnnounceRequest MakeRequest(const FString& Text, AccessibilityKit::EAnnounceCue Cue)
            {
                return {.Text = Text,
                        .Importance = AccessibilityKit::EAnnounceImportance::Essential,
                        .Priority = AccessibilityKit::EAnnouncePriority::MostRecent,
                        .Cue = Cue,
                        .ActivityId = "Faro.Grafo"};
            }
            // Lo que ha pasado con la lista de problemas al volver a comprobar sin que se pida: va detrás del siguiente mensaje.
            [[nodiscard]] FString TakeProblemNote(const FString& Text) const
            {
                const FString Note = std::exchange(ProblemNote, FString());
                return Note.IsEmpty() ? Text : FString::Printf("{} {}", Text, Note);
            }
            void Report(const FString& Message, AccessibilityKit::EAnnounceCue Cue = AccessibilityKit::EAnnounceCue::None) const
            {
                const FString Text = TakeProblemNote(Message);
                Context.SetStatus(Text, false);
                Context.Announce(MakeRequest(Text, Cue));
            }
            // Tras un diálogo: el lector va a decir antes adónde vuelve el foco.
            void ReportLater(const FString& Message, AccessibilityKit::EAnnounceCue Cue = AccessibilityKit::EAnnounceCue::None) const
            {
                const FString Text = TakeProblemNote(Message);
                Context.SetStatus(Text, false);
                Context.NotifyWhenReady(MakeRequest(Text, Cue));
            }

            // Lo elegido. Si el foco del lector acaba de llegar ahí, ya lo está leyendo: solo se escribe.
            void ReportSelection() const
            {
                if (bFocusSpoken && ProblemNote.IsEmpty() && !Canvas.GetCurrentPin())
                {
                    Context.SetStatus(DescribeCursor(), false);
                    return;
                }
                Report(Canvas.DescribeSelection());
            }
            [[nodiscard]] FString DescribeCursor() const
            {
                const std::optional<FGraphItem>& Cursor = Canvas.GetCursor();
                if (!Cursor)
                {
                    return Canvas.DescribeSelection();
                }
                return Cursor->bComment ? FormatText(FARO_TEXT("Grafo", "Desc.Comentario", "Comentario: {}"), Canvas.FindComment(Cursor->Id)->Text)
                                        : FString::Printf("{}.", Canvas.GetGraph().DescribeNode(Cursor->Id));
            }

            // --- Estado -----------------------------------------------------------------------------
            // Un número por grafo abierto delante: el nodo 3 de este grafo no es el nodo 3 del anterior.
            [[nodiscard]] uint64 MakeItemId(int32 ItemId, bool bComment) const
            {
                return (Session << 33) | (uint64{bComment} << 32) | static_cast<uint32>(ItemId);
            }
            [[nodiscard]] static bool IsComment(uint64 Item) { return ((Item >> 32) & 1) != 0; }
            // 0 si ya no existe.
            [[nodiscard]] int32 FindItem(uint64 Item) const
            {
                const auto ItemId = static_cast<int32>(static_cast<uint32>(Item));
                const bool bExists = bOpen && Item >> 33 == Session &&
                                     (IsComment(Item) ? Canvas.FindComment(ItemId) != nullptr : Canvas.GetGraph().FindNode(ItemId) != nullptr);
                return bExists ? ItemId : 0;
            }

            // Tras cualquier cambio: dibujo, estado y lectores de pantalla.
            void Refresh()
            {
                InvalidateRect(CanvasWindow, nullptr, FALSE);
                UpdateStatus();
                bFocusSpoken = false;
                if (Canvas.IsDragging())
                {
                    return; // los lectores se enteran al terminar, no en cada píxel
                }
                if (!CompileMessages.empty() && CheckedState != Canvas.GetState())
                {
                    const size_t Before = CompileMessages.size();
                    Check(); // un problema ya arreglado no puede seguir señalado
                    if (CompileMessages.empty())
                    {
                        ProblemNote = FARO_TEXT("Editor", "GrafoSinProblemas", "Ya no quedan problemas.").ToString();
                    }
                    else if (CompileMessages.size() != Before)
                    {
                        ProblemNote = FormatText(FARO_TEXT("Editor", "GrafoQuedanProblemas", "Problemas ahora: {}."), CompileMessages.size());
                    }
                }
                Scene->SetDescription(GetEmptyText());
                TArray<uint64> Items;
                TArray<uint64> Selected;
                for (int32 Index = 0; Index < GetSceneItemCount(); ++Index)
                {
                    const uint64 Item = GetSceneItemId(Index);
                    const auto ItemId = static_cast<int32>(static_cast<uint32>(Item));
                    Items.push_back(Item);
                    if (IsComment(Item) ? Canvas.GetSelectedComments().contains(ItemId) : Canvas.GetSelectedNodes().contains(ItemId))
                    {
                        Selected.push_back(Item);
                    }
                }
                if (Items != KnownItems)
                {
                    KnownItems = Items;
                    Scene->NotifyStructureChanged();
                }
                std::ranges::sort(Selected); // para comparar conjuntos; Items va en el orden de las flechas
                if (Selected != KnownSelection)
                {
                    TArray<uint64> Changed;
                    std::ranges::set_symmetric_difference(Selected, KnownSelection, std::back_inserter(Changed));
                    KnownSelection = Selected;
                    Scene->NotifySelectionChanged();
                    for (const uint64 Item : Changed)
                    {
                        if (std::ranges::find(Items, Item) != Items.end())
                        {
                            Scene->NotifyItemChanged(Item, true, false);
                        }
                    }
                }
                if (const uint64 Focused = GetFocusedSceneItem(); Focused != KnownFocus)
                {
                    KnownFocus = Focused;
                    bFocusSpoken = Scene->NotifyFocusChanged(); // lo último: el lector ya sabe si está elegido
                }
            }

            // Qué hacer cuando no hay nada que enseñar: se dibuja y es la descripción del lienzo para el lector.
            [[nodiscard]] FString GetEmptyText() const
            {
                if (!bOpen)
                {
                    return FARO_TEXT("Editor", "GrafoVacio",
                                     "No hay ningún grafo abierto. Pulsa Grafo nuevo para empezar uno, o abre uno con doble clic en el Content Browser.")
                        .ToString();
                }
                if (Canvas.GetGraph().GetNodes().empty() && Canvas.GetDocument().Comments.empty())
                {
                    return FARO_TEXT("Editor", "GrafoSinContenido",
                                     "El grafo está vacío. Haz clic derecho aquí, o pulsa Ctrl+E, para añadir el primer nodo. Suele ser un evento.")
                        .ToString();
                }
                return {};
            }

            [[nodiscard]] FString GetGraphName() const
            {
                const FAssetInfo* const Info = AssetId.IsValid() ? Context.Assets->Find(AssetId) : nullptr;
                return Info != nullptr ? FString(Info->GetName()) : FARO_TEXT("Editor", "GrafoSinNombre", "Grafo sin guardar").ToString();
            }

            void UpdateStatus()
            {
                FString Text = FARO_TEXT("Editor", "GrafoNinguno", "Ningún grafo abierto").ToString();
                if (bOpen)
                {
                    const UClass* const Class = FReflectionRegistry::FindClass(Canvas.GetGraph().GetParentClassName());
                    const FString Parent = Class != nullptr ? Class->GetDisplayName().ToString() : Canvas.GetGraph().GetParentClassName().ToString();
                    Text = Canvas.IsModified() ? FormatText(FARO_TEXT("Editor", "GrafoEstadoCambios", "{}, con cambios sin guardar. Clase: {}."), GetGraphName(), Parent)
                                               : FormatText(FARO_TEXT("Editor", "GrafoEstado", "{}. Clase: {}."), GetGraphName(), Parent);
                }
                if (Text != ShownStatus)
                {
                    ShownStatus = Text;
                    SetWindowTextW(Status, Text.ToWide().c_str());
                }
            }

            void PaintCanvas()
            {
                PAINTSTRUCT Paint = {};
                HDC Dc = BeginPaint(CanvasWindow, &Paint);
                std::set<int32> Faulty;
                for (const FGraphCompileMessage& Message : CompileMessages)
                {
                    Faulty.insert(Message.Node);
                }
                if (!Renderer.Draw(CanvasWindow, Canvas, Faulty, GetEmptyText()))
                {
                    RECT Client = {};
                    GetClientRect(CanvasWindow, &Client);
                    FillRect(Dc, &Client, Theme::GetBrush(EThemeColor::Window));
                    SetBkMode(Dc, TRANSPARENT);
                    SetTextColor(Dc, Theme::GetColor(EThemeColor::WindowText));
                    HGDIOBJ Old = SelectObject(Dc, Context.Font);
                    const std::wstring Text = FARO_TEXT("Editor", "GrafoSinDirect2D", "No se puede dibujar el grafo: Direct2D no está disponible.").ToString().ToWide();
                    DrawTextW(Dc, Text.c_str(), -1, &Client, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
                    SelectObject(Dc, Old);
                }
                EndPaint(CanvasWindow, &Paint);
            }

            // --- Ratón y teclado del lienzo -----------------------------------------------------------
            void EndButton()
            {
                if (Held != 0)
                {
                    Held = 0; // antes de soltar la captura: WM_CAPTURECHANGED no debe cancelar nada
                    ReleaseCapture();
                }
            }

            void OnCanvasMouseMove(const FVector2& Mouse)
            {
                if (!bOpen)
                {
                    return;
                }
                if (Held == VK_RBUTTON || Held == VK_MBUTTON)
                {
                    const FVector2 Delta = Mouse - PanFrom;
                    // Un temblor de la mano al pulsar el derecho no debe impedir que salga el menú.
                    if (bPanned || std::hypot(Delta.X, Delta.Y) >= static_cast<float>(Px(6.0f)))
                    {
                        bPanned = true;
                        Canvas.Pan(Delta);
                        PanFrom = Mouse;
                        InvalidateRect(CanvasWindow, nullptr, FALSE);
                    }
                    return;
                }
                if (Canvas.MouseMove(Mouse))
                {
                    InvalidateRect(CanvasWindow, nullptr, FALSE);
                }
                // Qué hay debajo, a la vista en la barra de estado: tipo y valor de cada pin.
                const FGraphHit Hit = Canvas.HitTest(Mouse);
                const FGraphPinEnd Hovered = Hit.Kind == EGraphHit::Pin || Hit.Kind == EGraphHit::Value ? Hit.Pin : FGraphPinEnd{};
                if (Hovered != HoveredPin)
                {
                    HoveredPin = Hovered;
                    if (Hovered.Pin.Node != 0)
                    {
                        Context.SetStatus(Canvas.DescribePin(Hovered), false);
                    }
                }
            }

            [[nodiscard]] LPCWSTR ChooseCursor(const FVector2& Mouse) const
            {
                if (bOpen && Held != VK_LBUTTON)
                {
                    switch (Canvas.HitTest(Mouse).Kind)
                    {
                    case EGraphHit::Pin:
                    case EGraphHit::Value: return IDC_HAND;
                    case EGraphHit::CommentCorner: return IDC_SIZENWSE;
                    default: break;
                    }
                }
                return bPanned && Held != 0 ? IDC_SIZEALL : IDC_ARROW;
            }

            void OnGesture(const FGraphGestureResult& Result)
            {
                using EKind = FGraphGestureResult::EKind;
                Refresh();
                switch (Result.Kind)
                {
                case EKind::None: break;
                case EKind::Selection:
                case EKind::Moved: ReportSelection(); break;
                case EKind::WireStarted: ReportWireStarted(Result.Pin); break;
                case EKind::Connected: Report(Result.Message, AccessibilityKit::EAnnounceCue::Success); break;
                case EKind::Rejected: Report(Result.Message, AccessibilityKit::EAnnounceCue::Warning); break;
                case EKind::Search:
                    EndButton();
                    SearchNode(Result.Position, &Result.Pin);
                    break;
                case EKind::EditValue:
                    EndButton();
                    EditValue(Result.Pin);
                    break;
                case EKind::EditComment:
                    EndButton();
                    EditComment(Result.Id);
                    break;
                }
            }

            void ReportWireStarted(const FGraphPinEnd& Pin) const
            {
                Report(FormatText(FARO_TEXT("Editor", "GrafoCable",
                                            "Cable desde {}. Elige el pin de destino con un clic, o con las flechas e Intro. Esc cancela."),
                                  Canvas.DescribeEnd(Pin)));
            }

            bool OnCanvasKey(UINT Key)
            {
                if (GetKeyState(VK_MENU) < 0 || Held != 0)
                {
                    return false;
                }
                const bool bShift = GetKeyState(VK_SHIFT) < 0;
                if (GetKeyState(VK_CONTROL) < 0)
                {
                    if (Key != VK_SPACE || bShift)
                    {
                        return false;
                    }
                    Act(EGraphAction::ToggleSelection);
                    return true;
                }
                if (bShift && (Key == VK_LEFT || Key == VK_RIGHT))
                {
                    Act(Key == VK_LEFT ? EGraphAction::CursorPrevious : EGraphAction::CursorNext);
                    return true;
                }
                switch (Key)
                {
                case VK_LEFT: Act(EGraphAction::PreviousNode); return true;
                case VK_RIGHT: Act(EGraphAction::NextNode); return true;
                case VK_UP: Act(EGraphAction::PreviousPin); return true;
                case VK_DOWN: Act(EGraphAction::NextPin); return true;
                case VK_RETURN: Act(EGraphAction::Activate); return true;
                default: return false;
                }
            }

            // --- Órdenes ------------------------------------------------------------------------------
            [[nodiscard]] bool CanAct(EGraphAction Action) const
            {
                if (Action == EGraphAction::New)
                {
                    return Held == 0;
                }
                if (!bOpen || Held != 0)
                {
                    return false;
                }
                const bool bWire = Canvas.GetPendingWire() != nullptr;
                const bool bMovable = !Canvas.GetSelectedNodes().empty() || !Canvas.GetSelectedComments().empty();
                switch (Action)
                {
                case EGraphAction::NextNode:
                case EGraphAction::PreviousNode: return bWire ? !Canvas.GetGraph().GetNodes().empty() : !Canvas.GetItemOrder().empty();
                case EGraphAction::CursorNext:
                case EGraphAction::CursorPrevious: return !bWire && !Canvas.GetItemOrder().empty();
                case EGraphAction::ToggleSelection: return !bWire && Canvas.GetCursor().has_value();
                case EGraphAction::WidenComment:
                case EGraphAction::NarrowComment:
                case EGraphAction::LengthenComment:
                case EGraphAction::ShortenComment: return !bWire && Canvas.GetSelectedComments().size() == 1;
                case EGraphAction::NextPin:
                case EGraphAction::PreviousPin: return Canvas.GetMainNode() != 0;
                case EGraphAction::Activate: return Canvas.HasSelection();
                case EGraphAction::Undo: return Canvas.CanUndo();
                case EGraphAction::Redo: return Canvas.CanRedo();
                case EGraphAction::AddNodeForPin:
                case EGraphAction::Connect: return !bWire && Canvas.GetCurrentPin().has_value();
                case EGraphAction::Disconnect:
                {
                    if (bWire)
                    {
                        return false;
                    }
                    const FGraphPinLayout* const Pin = Canvas.GetCurrentPin() ? Canvas.FindPinLayout(*Canvas.GetCurrentPin()) : nullptr;
                    return Canvas.GetSelectedWire().has_value() || (Pin != nullptr && Pin->bConnected);
                }
                case EGraphAction::Delete: return !bWire && Canvas.HasSelection();
                case EGraphAction::EditValue:
                {
                    const FGraphPinLayout* const Pin = Canvas.GetCurrentPin() ? Canvas.FindPinLayout(*Canvas.GetCurrentPin()) : nullptr;
                    return !bWire && ((Pin != nullptr && Pin->bEditable) || Canvas.GetSelectedComments().size() == 1);
                }
                case EGraphAction::RemoveVariable: return !bWire && !Canvas.GetGraph().GetVariables().empty();
                case EGraphAction::MoveLeft:
                case EGraphAction::MoveRight:
                case EGraphAction::MoveUp:
                case EGraphAction::MoveDown: return !bWire && bMovable;
                case EGraphAction::AddNode:
                case EGraphAction::AddVariable:
                case EGraphAction::AddComment:
                case EGraphAction::Save:
                case EGraphAction::Compile: return !bWire;
                default: return true;
                }
            }

            void Act(EGraphAction Action)
            {
                const std::optional<FVector2> Clicked = std::exchange(MenuPosition, std::nullopt);
                if (!CanAct(Action))
                {
                    // Los botones no se desactivan: así dicen por qué no se puede, en vez de callar.
                    Report((bOpen ? Canvas.GetPendingWire() != nullptr
                                        ? FARO_TEXT("Editor", "GrafoTerminaCable", "Termina antes el cable, o cancélalo con Esc.")
                                        : FARO_TEXT("Editor", "GrafoNoAhora", "Eso no se puede hacer con lo que hay elegido.")
                                  : FARO_TEXT("Editor", "GrafoAbreAntes", "Antes abre un grafo o crea uno con Grafo nuevo."))
                               .ToString(),
                           AccessibilityKit::EAnnounceCue::Warning);
                    return;
                }
                const FVector2 Center = Canvas.GetViewSize() * 0.5f;
                const auto PanStep = static_cast<float>(Px(PanStepDip));
                switch (Action)
                {
                case EGraphAction::New: NewGraph(FString("/Game")); break;
                case EGraphAction::Save: Save(); break;
                case EGraphAction::Compile: Compile(); break;
                case EGraphAction::AddNode: SearchNode(Clicked.value_or(Canvas.FindFreePosition()), nullptr); break;
                case EGraphAction::AddNodeForPin:
                {
                    const FGraphPinEnd Pin = *Canvas.GetCurrentPin();
                    FVector2 Position = Canvas.FindFreePosition();
                    if (!Pin.bOutput) // lo que alimenta una entrada va a su izquierda
                    {
                        Position = {Canvas.FindLayout(Pin.Pin.Node)->Rect.X - 60.0f, Canvas.FindPinLayout(Pin)->Center.Y};
                    }
                    SearchNode(Position, &Pin);
                    break;
                }
                case EGraphAction::Connect:
                    if (Canvas.StartWire())
                    {
                        Refresh();
                        ReportWireStarted(*Canvas.GetPendingWire());
                    }
                    break;
                case EGraphAction::Disconnect:
                {
                    const int32 Count = Canvas.Disconnect();
                    Refresh();
                    Report(FormatText(FARO_TEXT("Editor", "GrafoDesconectado", "Conexiones quitadas: {}."), Count));
                    break;
                }
                case EGraphAction::Delete:
                {
                    const FString What = Canvas.DescribeSelection();
                    Canvas.DeleteSelection();
                    Refresh();
                    Report(FormatText(FARO_TEXT("Editor", "GrafoEliminado", "Eliminado. {}"), What));
                    break;
                }
                case EGraphAction::EditValue:
                    Canvas.GetCurrentPin() ? EditValue(*Canvas.GetCurrentPin()) : EditComment(*Canvas.GetSelectedComments().begin());
                    break;
                case EGraphAction::AddComment:
                {
                    const int32 ItemId = Canvas.AddComment(FARO_TEXT("Editor", "GrafoComentarioTexto", "Comentario").ToString(),
                                                       Clicked.value_or(Canvas.FindFreePosition()));
                    Canvas.RevealSelection();
                    Refresh();
                    EditComment(ItemId, true);
                    break;
                }
                case EGraphAction::AddVariable: AddVariable(); break;
                case EGraphAction::RemoveVariable: RemoveVariable(); break;
                case EGraphAction::Undo:
                case EGraphAction::Redo:
                {
                    const bool bUndo = Action == EGraphAction::Undo;
                    const FString Label = bUndo ? Canvas.GetUndoLabel() : Canvas.GetRedoLabel();
                    bUndo ? Canvas.Undo() : Canvas.Redo();
                    Refresh();
                    Report(FormatText(bUndo ? FARO_TEXT("Editor", "GrafoDeshecho", "Deshecho: {}.") : FARO_TEXT("Editor", "GrafoRehecho", "Rehecho: {}."), Label));
                    break;
                }
                case EGraphAction::SelectAll:
                    Canvas.SelectAll();
                    Refresh();
                    Report(Canvas.DescribeSelection());
                    break;
                case EGraphAction::Frame:
                    Canvas.Frame();
                    Refresh();
                    ReportZoom();
                    break;
                case EGraphAction::ZoomIn:
                case EGraphAction::ZoomOut:
                case EGraphAction::ZoomReset:
                    Canvas.SetZoom(Action == EGraphAction::ZoomReset ? 1.0f : Canvas.GetZoom() * (Action == EGraphAction::ZoomIn ? ZoomFactor : 1.0f / ZoomFactor),
                                   Center);
                    Refresh();
                    ReportZoom();
                    break;
                case EGraphAction::PanLeft: PanView({PanStep, 0}); break;
                case EGraphAction::PanRight: PanView({-PanStep, 0}); break;
                case EGraphAction::PanUp: PanView({0, PanStep}); break;
                case EGraphAction::PanDown: PanView({0, -PanStep}); break;
                case EGraphAction::MoveLeft: Nudge({-FGraphCanvas::GridStep, 0}); break;
                case EGraphAction::MoveRight: Nudge({FGraphCanvas::GridStep, 0}); break;
                case EGraphAction::MoveUp: Nudge({0, -FGraphCanvas::GridStep}); break;
                case EGraphAction::MoveDown: Nudge({0, FGraphCanvas::GridStep}); break;
                case EGraphAction::NextNode:
                case EGraphAction::PreviousNode:
                {
                    const bool bMoved = Canvas.StepNode(Action == EGraphAction::NextNode ? 1 : -1);
                    Refresh();
                    bMoved ? ReportSelection() : ReportNoMore();
                    break;
                }
                case EGraphAction::CursorNext:
                case EGraphAction::CursorPrevious:
                {
                    const bool bMoved = Canvas.StepNode(Action == EGraphAction::CursorNext ? 1 : -1, true);
                    Refresh();
                    if (!bMoved)
                    {
                        ReportNoMore();
                    }
                    else if (bFocusSpoken) // el lector ya dice el nombre y si está elegido
                    {
                        Context.SetStatus(DescribeCursor(), false);
                    }
                    else
                    {
                        Report(FString::Printf("{} {}", DescribeCursor(),
                                               (Canvas.IsSelected(*Canvas.GetCursor()) ? FARO_TEXT("Editor", "GrafoElegido", "Elegido.")
                                                                                       : FARO_TEXT("Editor", "GrafoNoElegido", "Sin elegir."))
                                                   .ToString()));
                    }
                    break;
                }
                case EGraphAction::ToggleSelection:
                {
                    Canvas.ToggleCursor();
                    Refresh();
                    const bool bAdded = Canvas.IsSelected(*Canvas.GetCursor());
                    Report(FString::Printf("{} {}",
                                           (bAdded ? FARO_TEXT("Editor", "GrafoSeleccionMas", "Añadido a la selección.")
                                                   : FARO_TEXT("Editor", "GrafoSeleccionMenos", "Quitado de la selección."))
                                               .ToString(),
                                           Canvas.DescribeSelection()));
                    break;
                }
                case EGraphAction::WidenComment: ResizeComment({FGraphCanvas::GridStep, 0}); break;
                case EGraphAction::NarrowComment: ResizeComment({-FGraphCanvas::GridStep, 0}); break;
                case EGraphAction::LengthenComment: ResizeComment({0, FGraphCanvas::GridStep}); break;
                case EGraphAction::ShortenComment: ResizeComment({0, -FGraphCanvas::GridStep}); break;
                case EGraphAction::NextPin:
                case EGraphAction::PreviousPin:
                {
                    const bool bMoved = Canvas.StepPin(Action == EGraphAction::NextPin ? 1 : -1);
                    Refresh();
                    Report(bMoved ? DescribeCurrentPin() : FARO_TEXT("Editor", "GrafoSinMasPines", "No hay más pines.").ToString());
                    break;
                }
                case EGraphAction::Activate: Activate(); break;
                case EGraphAction::Describe:
                {
                    const int32 Node = Canvas.GetMainNode();
                    Report(Node != 0 ? FString::Printf("{}. {}", Canvas.GetGraph().DescribeNode(Node), Canvas.DescribePins(Node))
                           : Canvas.HasSelection() ? Canvas.DescribeSelection()
                                                   : FString::Printf("{} {}", ShownStatus, Canvas.DescribeGraph()));
                    break;
                }
                }
            }

            // Con un cable a medias, dice además si ese pin sirve.
            [[nodiscard]] FString DescribeCurrentPin() const
            {
                const FGraphPinEnd Pin = *Canvas.GetCurrentPin();
                const FGraphPinEnd* const Wire = Canvas.GetPendingWire();
                const FString Text = Canvas.DescribePin(Pin);
                if (Wire == nullptr)
                {
                    return Text;
                }
                return FString::Printf("{} {}",
                                       (CanConnectPins(Canvas.GetGraph(), *Wire, Pin) ? FARO_TEXT("Editor", "GrafoEncaja", "Encaja.")
                                                                                      : FARO_TEXT("Editor", "GrafoNoEncaja", "No encaja."))
                                           .ToString(),
                                       Text);
            }

            void Activate()
            {
                if (Canvas.GetPendingWire() != nullptr)
                {
                    if (!Canvas.GetCurrentPin())
                    {
                        Report(FARO_TEXT("Editor", "GrafoFaltaPin", "Elige antes un pin de este nodo con arriba y abajo.").ToString());
                        return;
                    }
                    OnGesture(Canvas.FinishWire(FGraphPinEnd(*Canvas.GetCurrentPin())));
                }
                else if (CanAct(EGraphAction::EditValue))
                {
                    Act(EGraphAction::EditValue);
                }
                else if (CanAct(EGraphAction::Connect))
                {
                    Act(EGraphAction::Connect);
                }
                else
                {
                    Act(EGraphAction::Describe);
                }
            }

            void ReportZoom() const
            {
                Report(FormatText(FARO_TEXT("Editor", "GrafoZoom", "Zoom: {} %."), static_cast<int32>(std::lround(Canvas.GetZoom() * 100.0f))));
            }
            void PanView(const FVector2& Delta)
            {
                Canvas.Pan(Delta);
                InvalidateRect(CanvasWindow, nullptr, FALSE);
            }
            void ReportNoMore() const { Report(FARO_TEXT("Editor", "GrafoSinMasNodos", "No hay más nodos en esa dirección.").ToString()); }
            void ResizeComment(const FVector2& Delta)
            {
                const bool bResized = Canvas.ResizeComment(Delta, Context.bInputRepeat);
                Refresh();
                const FVector2 Size = Canvas.FindComment(*Canvas.GetSelectedComments().begin())->Size;
                const FString Text = FormatText(FARO_TEXT("Editor", "GrafoTamano", "Ancho {} y alto {}."), static_cast<int32>(Size.X), static_cast<int32>(Size.Y));
                bResized ? Report(Text)
                         : Report(FString::Printf("{} {}", FARO_TEXT("Editor", "GrafoTamanoMinimo", "No puede ser más pequeño."), Text),
                                  AccessibilityKit::EAnnounceCue::Warning);
            }
            void Nudge(const FVector2& Delta)
            {
                Canvas.MoveSelection(Delta, Context.bInputRepeat);
                Canvas.RevealSelection();
                Refresh();
                const FGraphNodeLayout* const Node = Canvas.FindLayout(Canvas.GetMainNode());
                const FGraphRect Rect = Node != nullptr ? Node->Rect
                                        : !Canvas.GetSelectedComments().empty()
                                            ? FGraphCanvas::GetCommentRect(*Canvas.FindComment(*Canvas.GetSelectedComments().begin()))
                                            : FGraphRect{};
                Report(FormatText(FARO_TEXT("Editor", "GrafoPosicion", "A {} de la izquierda y {} de arriba."), static_cast<int32>(Rect.X), static_cast<int32>(Rect.Y)));
            }

            // --- Diálogos -----------------------------------------------------------------------------
            // El lienzo o, si su panel está detrás de otra pestaña, donde se estaba: el foco nunca se queda en una ventana que no se ve.
            void ReturnFocus(HWND Previous) const
            {
                if (IsWindowVisible(CanvasWindow))
                {
                    SetFocus(CanvasWindow);
                }
                else if (Previous != nullptr && IsWindow(Previous))
                {
                    SetFocus(Previous);
                }
            }

            // From se copia: al añadir el nodo cambia la selección, y podría apuntar a ella.
            void SearchNode(const FVector2& Position, const FGraphPinEnd* From)
            {
                const std::optional<FGraphPinEnd> Start = From != nullptr ? std::optional(*From) : std::nullopt;
                const TArray<FGraphCatalogEntry> Entries = MakeGraphCatalog(Canvas.GetGraph(), Start ? &*Start : nullptr);
                if (Entries.empty())
                {
                    Report(FARO_TEXT("Editor", "GrafoNadaCompatible", "Ningún nodo encaja con ese pin.").ToString(), AccessibilityKit::EAnnounceCue::Warning);
                    return;
                }
                const FString Title = Start ? FormatText(FARO_TEXT("Editor", "GrafoBuscarPara", "Conectar con {}"), Canvas.DescribeEnd(*Start))
                                            : FARO_TEXT("Editor", "GrafoBuscarTitulo", "Añadir un nodo").ToString();
                const int32 Chosen = RunNodeSearchDialog(GetOwner(), Title, Entries, Context.Font);
                SetFocus(CanvasWindow);
                if (Chosen == INDEX_NONE)
                {
                    Refresh();
                    return;
                }
                FGraphCatalogEntry Entry = Entries[static_cast<size_t>(Chosen)];
                if (Entry.Kind == EGraphNodeKind::CustomEvent && !AskEventName(Entry))
                {
                    return;
                }
                FString Error;
                const int32 Node = Canvas.AddNode(Entry, Position, Start ? &*Start : nullptr, &Error);
                Canvas.RevealSelection();
                Refresh();
                if (Node == 0)
                {
                    ReportLater(Error, AccessibilityKit::EAnnounceCue::Error);
                    return;
                }
                const FString Name = Canvas.GetGraph().DescribeNode(Node);
                ReportLater(Start ? FormatText(FARO_TEXT("Editor", "GrafoAnadidoConectado", "Añadido y conectado: {}."), Name)
                                  : FormatText(FARO_TEXT("Editor", "GrafoAnadido", "Añadido: {}."), Name),
                            AccessibilityKit::EAnnounceCue::Success);
            }

            bool AskEventName(FGraphCatalogEntry& Entry)
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "GrafoEventoTitulo", "Evento personalizado").ToString();
                Desc.Label = FARO_TEXT("Editor", "GrafoEventoNombre", "Nombre del evento").ToString();
                Desc.Accept = FARO_TEXT("Editor", "GrafoAnadir", "Añadir").ToString();
                Desc.Help = FARO_TEXT("Editor", "GrafoEventoAyuda",
                                      "Un evento personalizado se ejecuta cuando lo llama otro nodo o el código del juego. El nombre propuesto vale.")
                                .ToString();
                Desc.Value = Entry.Member.ToString();
                Desc.Apply = [&](const FString& Value) -> FString
                {
                    const FString Name = Value.TrimStartAndEnd();
                    FGraph Trial = Canvas.GetGraph();
                    FString Error;
                    Entry.Member = Name.IsEmpty() ? FName() : FName(Name);
                    if (CreateGraphNode(Trial, Entry, &Error) == 0)
                    {
                        return Error;
                    }
                    return Trial.FindVariable(Entry.Member) == nullptr
                               ? FString()
                               : FormatText(FARO_TEXT("Grafo", "NombreEnUso", "Ya existe algo llamado {}, o el nombre está vacío."), Name);
                };
                const bool bAccepted = RunNameDialog(GetOwner(), Desc, Context.Font);
                SetFocus(CanvasWindow);
                return bAccepted;
            }

            void EditValue(const FGraphPinEnd Pin)
            {
                const FGraphPin* const Source = FindPin(Canvas.GetGraph(), Pin);
                const FGraphPinLayout* const Item = Canvas.FindPinLayout(Pin);
                if (Source == nullptr || Item == nullptr || !Item->bEditable)
                {
                    return;
                }
                const EGraphType Type = Source->Type.Kind;
                FGraphValue Value = Source->Default;
                const FString Title = Canvas.DescribeEnd(Pin);
                bool bAccepted = true;
                if (Type == EGraphType::Bool)
                {
                    Value = FValue(!Value.AsBool()); // sin diálogo: solo hay otra opción
                }
                else if (Type == EGraphType::Color)
                {
                    FLinearColor Color = std::get<FLinearColor>(Value.GetValue());
                    bAccepted = RunColorDialog(GetOwner(), Title, Color, Context.Font, Context.DpiScale);
                    Value = FValue(Color);
                }
                else
                {
                    bAccepted = RunPinValueDialog(GetOwner(), Title, Type, Value, Context.Font);
                }
                SetFocus(CanvasWindow);
                if (!bAccepted)
                {
                    return;
                }
                FString Error;
                const bool bSet = Canvas.SetPinValue(Pin, Value, &Error);
                Refresh();
                const FString Text = bSet ? Canvas.DescribePin(Pin) : Error;
                const auto Cue = bSet ? AccessibilityKit::EAnnounceCue::None : AccessibilityKit::EAnnounceCue::Error;
                Type == EGraphType::Bool ? Report(Text, Cue) : ReportLater(Text, Cue);
            }

            void EditComment(int32 ItemId, bool bNew = false)
            {
                const FGraphComment* const Comment = Canvas.FindComment(ItemId);
                if (Comment == nullptr)
                {
                    return;
                }
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "GrafoComentarioTitulo", "Comentario").ToString();
                Desc.Label = FARO_TEXT("Editor", "GrafoComentarioCampo", "Texto del comentario").ToString();
                Desc.Accept = FARO_TEXT("Editor", "TransformacionAceptar", "Aceptar").ToString();
                Desc.Help = FARO_TEXT("Editor", "GrafoComentarioAyuda", "Explica para qué sirven los nodos que hay dentro del recuadro.").ToString();
                Desc.Value = Comment->Text;
                Desc.Apply = [&](const FString& Value) -> FString
                {
                    if (Value.TrimStartAndEnd().IsEmpty())
                    {
                        return FARO_TEXT("Editor", "GrafoComentarioFalta", "Escribe un texto: sin él, el comentario no tendría nombre.").ToString();
                    }
                    Canvas.SetCommentText(ItemId, Value); // falso si es el mismo texto: no es un error
                    return {};
                };
                const bool bAccepted = RunNameDialog(GetOwner(), Desc, Context.Font);
                SetFocus(CanvasWindow);
                Refresh();
                if (bAccepted || bNew) // al cancelar, el nuevo se queda con su texto de serie
                {
                    ReportLater(bNew ? FormatText(FARO_TEXT("Editor", "GrafoAnadido", "Añadido: {}."), Canvas.FindComment(ItemId)->Text) : Canvas.DescribeSelection());
                }
            }

            void AddVariable()
            {
                FName Created;
                const bool bAccepted = RunVariableDialog(GetOwner(), MakeFreeGraphName(Canvas.GetGraph(), "Variable").ToString(),
                                                         [&](FName Name, const FGraphType& Type) -> FString
                                                         {
                                                             FString Error;
                                                             Created = Name;
                                                             return Canvas.AddVariable(Name, Type, &Error) ? FString() : Error;
                                                         },
                                                         Context.Font);
                SetFocus(CanvasWindow);
                Refresh();
                if (bAccepted)
                {
                    ReportLater(FormatText(FARO_TEXT("Editor", "GrafoVariableCreada", "Creada la variable {}. Añadir nodo ofrece leerla y cambiarla."), Created),
                                AccessibilityKit::EAnnounceCue::Success);
                }
            }

            void RemoveVariable()
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "GrafoQuitarVarTitulo", "Quitar una variable").ToString();
                Desc.Label = FARO_TEXT("Editor", "GrafoQuitarVarCampo", "Variable").ToString();
                Desc.Accept = FARO_TEXT("Editor", "GrafoQuitar", "Quitar").ToString();
                Desc.Help = FARO_TEXT("Editor", "GrafoQuitarVarAyuda", "Los nodos que la usan se quedan, y Comprobar los señala. Se puede deshacer.").ToString();
                for (const FGraphVariable& Variable : Canvas.GetGraph().GetVariables())
                {
                    Desc.Items.push_back(Variable.Name.ToString());
                }
                Desc.Value = Desc.Items.front();
                Desc.Apply = [&](const FString& Value) -> FString
                {
                    return Canvas.RemoveVariable(FName(Value)) ? FString() : FormatText(FARO_TEXT("Grafo", "SinVariable", "No existe una variable llamada {}."), Value);
                };
                const bool bAccepted = RunNameDialog(GetOwner(), Desc, Context.Font);
                SetFocus(CanvasWindow);
                Refresh();
                if (bAccepted)
                {
                    ReportLater(FARO_TEXT("Editor", "GrafoVariableQuitada", "Variable quitada.").ToString());
                }
            }

            // --- Comprobar ----------------------------------------------------------------------------
            [[nodiscard]] FString DescribeMessage(const FGraphCompileMessage& Message) const
            {
                const FString Kind = (Message.bIsError ? FARO_TEXT("Editor", "GrafoError", "Error") : FARO_TEXT("Editor", "GrafoAviso", "Aviso")).ToString();
                const FString Node = Canvas.GetGraph().FindNode(Message.Node) != nullptr ? Canvas.GetGraph().DescribeNode(Message.Node) : FString();
                // Muchos mensajes ya empiezan por el nombre del nodo: no se dice dos veces.
                return Message.Text.View().starts_with(Node.View()) ? FString::Printf("{}: {}", Kind, Message.Text)
                                                                    : FString::Printf("{}: {}: {}", Kind, Node, Message.Text);
            }

            void UpdateMessages()
            {
                const int Command = CompileMessages.empty() ? SW_HIDE : SW_SHOW;
                if (Command == SW_HIDE && GetFocus() == Messages)
                {
                    SetFocus(CanvasWindow);
                }
                const auto Row = static_cast<int>(SendMessageW(Messages, LB_GETCURSEL, 0, 0));
                SendMessageW(Messages, LB_RESETCONTENT, 0, 0);
                HDC Dc = GetDC(Messages);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                LONG Widest = 0;
                for (const FGraphCompileMessage& Message : CompileMessages)
                {
                    const std::wstring Text = DescribeMessage(Message).ToWide();
                    SendMessageW(Messages, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.c_str()));
                    SIZE Size = {};
                    GetTextExtentPoint32W(Dc, Text.c_str(), static_cast<int>(Text.size()), &Size);
                    Widest = std::max(Widest, Size.cx);
                }
                SelectObject(Dc, Old);
                ReleaseDC(Messages, Dc);
                if (Row != LB_ERR && !CompileMessages.empty()) // quien la estuviera recorriendo sigue donde estaba
                {
                    SendMessageW(Messages, LB_SETCURSEL, static_cast<WPARAM>(std::min(Row, static_cast<int>(CompileMessages.size()) - 1)), 0);
                }
                SendMessageW(Messages, LB_SETHORIZONTALEXTENT, static_cast<WPARAM>(Widest + Px(8.0f)), 0);
                ShowWindow(Messages, Command);
                ShowWindow(MessagesLabel, Command);
                Relayout();
                InvalidateRect(CanvasWindow, nullptr, FALSE);
            }

            void Check()
            {
                CheckedState = Canvas.GetState();
                CompileMessages = CompileGraph(Canvas.GetGraph()).Messages;
                std::ranges::stable_partition(CompileMessages, [](const FGraphCompileMessage& Message) { return Message.bIsError; });
                UpdateMessages();
            }

            void Compile()
            {
                Check();
                ProblemNote = FString();
                const auto Errors = std::ranges::count_if(CompileMessages, [](const FGraphCompileMessage& Message) { return Message.bIsError; });
                const auto Warnings = static_cast<std::ptrdiff_t>(CompileMessages.size()) - Errors;
                if (Errors > 0)
                {
                    Report(FormatText(FARO_TEXT("Editor", "GrafoConErrores", "Errores: {}. Avisos: {}. {} Están en la lista Problemas del grafo."), Errors, Warnings,
                                      DescribeMessage(CompileMessages.front())),
                           AccessibilityKit::EAnnounceCue::Error);
                }
                else if (Warnings > 0)
                {
                    Report(FormatText(FARO_TEXT("Editor", "GrafoConAvisos", "El grafo se puede ejecutar. Avisos: {}. {}"), Warnings,
                                      DescribeMessage(CompileMessages.front())),
                           AccessibilityKit::EAnnounceCue::Warning);
                }
                else
                {
                    Report(FARO_TEXT("Editor", "GrafoCorrecto", "El grafo está bien: se puede ejecutar.").ToString(), AccessibilityKit::EAnnounceCue::Success);
                }
            }

            void ShowMessage(int Row)
            {
                if (Row < 0 || static_cast<size_t>(Row) >= CompileMessages.size() || Canvas.IsGesturing())
                {
                    return;
                }
                const FGraphCompileMessage Message = CompileMessages[static_cast<size_t>(Row)];
                const FGraphNode* const Node = Canvas.GetGraph().FindNode(Message.Node);
                if (Node == nullptr)
                {
                    return;
                }
                Canvas.SelectNode(Message.Node);
                if (!Message.Pin.IsNone())
                {
                    Canvas.SelectPin({{Message.Node, Message.Pin}, Node->FindInput(Message.Pin) == nullptr});
                }
                Canvas.RevealSelection();
                Refresh();
            }

            // --- Abrir y guardar ------------------------------------------------------------------------
            void SetGraph(FGraphDocument Document, const FGuid& ItemId, const FString& Folder)
            {
                EndButton();
                AssetId = ItemId;
                NewFolder = Folder;
                bOpen = true;
                ++Session;
                CompileMessages.clear();
                ProblemNote = FString();
                Canvas.SetDocument(std::move(Document));
                // Con el panel aún oculto no se sabe su tamaño: se encuadra al conocerlo.
                RECT Client = {};
                GetClientRect(CanvasWindow, &Client);
                bFramePending = Client.right == 0 || Client.bottom == 0;
                UpdateMessages();
                Refresh();
            }

            void NewGraph(const FString& Folder)
            {
                if (!ConfirmDiscard())
                {
                    return;
                }
                // De la más propia del juego a la más general; el actor sin más, el primero.
                TArray<const UClass*> Classes{&AActor::StaticClass()};
                for (const UClass* const Class : FReflectionRegistry::GetDerivedClasses(AActor::StaticClass()))
                {
                    if (Class->CanConstruct())
                    {
                        Classes.push_back(Class);
                    }
                }
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "GrafoNuevoTitulo", "Grafo nuevo").ToString();
                Desc.Label = FARO_TEXT("Editor", "GrafoNuevoClase", "Clase de actor a la que añade comportamiento").ToString();
                Desc.Accept = FARO_TEXT("Editor", "GrafoNuevoAceptar", "Crear").ToString();
                Desc.Help = FARO_TEXT("Editor", "GrafoNuevoAyuda",
                                      "El grafo puede usar las funciones y propiedades de la clase elegida, además de las comunes a todos los actores.")
                                .ToString();
                for (const UClass* const Class : Classes)
                {
                    // Con el nombre del código: dos clases pueden tener el mismo nombre legible.
                    Desc.Items.push_back(FString::Printf("{} ({})", Class->GetDisplayName(), Class->GetName()));
                }
                Desc.Value = Desc.Items.front();
                FName Parent;
                Desc.Apply = [&](const FString& Value) -> FString
                {
                    for (size_t Index = 0; Index < Classes.size(); ++Index)
                    {
                        if (Value == Desc.Items[Index] || Value == Classes[Index]->GetName().ToString())
                        {
                            Parent = Classes[Index]->GetName();
                            return {};
                        }
                    }
                    return FARO_TEXT("Editor", "GrafoNuevoSinClase", "No hay ninguna clase con ese nombre: elige una de la lista.").ToString();
                };
                const HWND Previous = GetFocus();
                if (!RunNameDialog(GetOwner(), Desc, Context.Font))
                {
                    ReturnFocus(Previous);
                    return;
                }
                FGraphDocument Document;
                Document.Graph = FGraph(Parent);
                SetGraph(std::move(Document), {}, Folder);
                Canvas.MarkUnsaved();
                UpdateStatus();
                Context.ShowPanel(GetId());
                ReportLater(FARO_TEXT("Editor", "GrafoCreado", "Grafo nuevo, vacío. Ctrl+E, clic derecho o el botón Añadir nodo ponen el primero.").ToString(),
                            AccessibilityKit::EAnnounceCue::Success);
            }

            void OpenGraph(const FGuid& ItemId)
            {
                if (!bOpen || AssetId != ItemId)
                {
                    if (!ConfirmDiscard())
                    {
                        return;
                    }
                    FAsset Asset;
                    FGraphDocument Document;
                    FString Error;
                    if (!Context.Assets->Load(ItemId, Asset, Error) || !ReadGraphPayload(Asset.Payload, Document, Error))
                    {
                        const FAssetInfo* const Info = Context.Assets->Find(ItemId);
                        ReportLater(FormatText(FARO_TEXT("Editor", "GrafoNoAbierto", "No se puede abrir {}: {}"), Info != nullptr ? FString(Info->GetName()) : FString(), Error),
                                    AccessibilityKit::EAnnounceCue::Error);
                        return;
                    }
                    SetGraph(std::move(Document), ItemId, FString("/Game"));
                }
                Context.ShowPanel(GetId());
                ReportLater(FString::Printf("{} {}", ShownStatus, Canvas.DescribeGraph()));
            }

            bool Write(const FString& Path, const FGuid& ItemId, FString& OutError)
            {
                FAsset Asset;
                Asset.Header.Id = ItemId;
                Asset.Header.Type = EAssetType::Graph;
                Asset.Payload = WriteGraphPayload(Canvas.GetDocument());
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
                        ReportLater(FormatText(FARO_TEXT("Editor", "GrafoNoGuardado", "No se ha podido guardar {}: {}"), GetGraphName(), Error),
                                    AccessibilityKit::EAnnounceCue::Error);
                        return false;
                    }
                }
                else if (!SaveWithName())
                {
                    return false;
                }
                Canvas.MarkSaved();
                Context.OnAssetsChanged.Broadcast(); // el Content Browser lo enseña, y aquí se actualiza el estado
                ReportLater(FormatText(FARO_TEXT("Editor", "GrafoGuardado", "Guardado {}."), GetGraphName()), AccessibilityKit::EAnnounceCue::Success);
                return true;
            }

            bool SaveWithName()
            {
                FNameDialogDesc Desc;
                Desc.Title = FARO_TEXT("Editor", "GrafoGuardarTitulo", "Guardar el grafo").ToString();
                Desc.Label = FormatText(FARO_TEXT("Editor", "GrafoGuardarNombre", "Nombre del grafo, en la carpeta {}"), NewFolder);
                Desc.Accept = FARO_TEXT("Editor", "GrafoBtnGuardar", "Guardar").ToString();
                Desc.Help = FARO_TEXT("Editor", "GrafoGuardarAyuda", "El nombre propuesto vale. Se puede cambiar después en el Content Browser.").ToString();
                const FString Base = FARO_TEXT("Editor", "GrafoNombreBase", "Grafo").ToString();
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

            // Verdadero si se puede cambiar de grafo o cerrar el editor sin perder nada que se quiera.
            bool ConfirmDiscard()
            {
                if (!bOpen || !Canvas.IsModified())
                {
                    return true;
                }
                const HWND Previous = GetFocus();
                const std::wstring Text = FormatText(FARO_TEXT("Editor", "GrafoPreguntaGuardar", "{} tiene cambios sin guardar. ¿Quieres guardarlos?"), GetGraphName()).ToWide();
                const std::wstring Title = FARO_TEXT("Editor", "GrafoGuardarTitulo", "Guardar el grafo").ToString().ToWide();
                const int Answer = MessageBoxW(GetOwner(), Text.c_str(), Title.c_str(), MB_YESNOCANCEL | MB_ICONWARNING);
                if (Previous != nullptr && IsWindow(Previous))
                {
                    SetFocus(Previous);
                }
                return Answer == IDNO || (Answer == IDYES && Save());
            }

            HWND Status = nullptr;
            TArray<std::pair<HWND, EGraphAction>> Buttons;
            HWND CanvasWindow = nullptr;
            HWND MessagesLabel = nullptr;
            HWND Messages = nullptr;
            FGraphRenderer Renderer;
            FGraphCanvas Canvas;
            std::unique_ptr<AccessibilityKit::FAccessibleScene> Scene;
            FDelegateHandle AssetsHandle;
            FDelegateHandle CodeHandle;

            bool bOpen = false;
            FGuid AssetId;      // sin valor: aún no se ha guardado nunca
            FString NewFolder;  // dónde guardar uno nuevo
            uint64 Session = 0; // cuántos grafos se han abierto
            bool bFramePending = false;
            TArray<FGraphCompileMessage> CompileMessages;
            mutable FString ProblemNote; // lo vacía el mensaje que la lleva
            bool bFocusSpoken = false;   // el último Refresh ha llevado el foco del lector a otro elemento
            uint64 KnownFocus = 0;
            uint64 CheckedState = 0; // el grafo al que se refieren
            FString ShownStatus;
            TArray<uint64> KnownItems;
            TArray<uint64> KnownSelection;

            int Held = 0; // botón del ratón pulsado sobre el lienzo (VK_*)
            FVector2 PanFrom;
            bool bPanned = false;
            FGraphPinEnd HoveredPin;
            std::optional<FVector2> MenuPosition; // dónde se pidió el menú: ahí van los nodos nuevos
        };

        LRESULT CALLBACK CanvasWindowProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
        {
            if (Message == WM_NCCREATE)
            {
                SetWindowLongPtrW(Window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<const CREATESTRUCTW*>(LParam)->lpCreateParams));
            }
            auto* const Panel = reinterpret_cast<FGraphPanel*>(GetWindowLongPtrW(Window, GWLP_USERDATA));
            LRESULT Result = 0;
            if (Panel != nullptr && Panel->HandleCanvasMessage(Message, WParam, LParam, Result))
            {
                return Result;
            }
            return DefWindowProcW(Window, Message, WParam, LParam);
        }
    }

    std::unique_ptr<FEditorPanel> CreateGraphPanel(FEditorContext& Context) { return std::make_unique<FGraphPanel>(EEditorPanelId::Graph, Context); }
}
