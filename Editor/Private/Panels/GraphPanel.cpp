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
//  - Al lado del lienzo está el mismo grafo como árbol (11D, FGraphTree): un TreeView nativo con la misma
//    selección. Las órdenes valen igual desde los dos, y el foco vuelve al que se estuviera usando.
//  - La prueba con depurador (11D, FGraphSession) avanza en Tick y cuenta lo ocurrido con ReportTest.
//  - La vista de texto (11E, GraphText.h) ocupa el sitio del árbol y el lienzo. Lo escrito se aplica al salir de
//    ella o al dar una orden que necesite el grafo. Con errores no se aplica nada, no se pierde nada y no se retiene
//    el foco: las otras vistas enseñan el último grafo válido, sin dejar cambiarlo hasta corregir o descartar el texto.
//  - Un clic en un pin engancha el cable al ratón: conectar nunca exige arrastrar.
#include <windows.h>

#include <windowsx.h>

#include <commctrl.h>
#include <richedit.h>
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
#include "Graph/GraphSession.h"
#include "Graph/GraphText.h"
#include "Graph/GraphTree.h"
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
        constexpr int IdTree = 602;
        constexpr int IdWatch = 603;
        constexpr int IdText = 604;
        constexpr UINT ApplyTextMessage = WM_APP + 60; // el foco ha salido del texto hacia otro panel
        constexpr int FirstButtonId = 610;
        constexpr float ZoomFactor = 1.2f;
        constexpr float PanStepDip = 60.0f;
        constexpr double FlowDelaySeconds = 0.35; // el lector dice antes la fila, y al recorrer deprisa no se acumula nada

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
            bool Draw(HWND Window, const FGraphCanvas& Canvas, const FGraphMarks& Marks, const FString& EmptyText)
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
                    DrawContent(Canvas, Marks, GetFocus() == Window);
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

            void DrawContent(const FGraphCanvas& Canvas, const FGraphMarks& Marks, bool bFocused)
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
                    DrawNode(Canvas, Node, Marks.Faulty.contains(Node.Id), Pending, Thin, Selected);
                    DrawDebugMarks(Node.Rect, Marks.Breakpoints.contains(Node.Id), Marks.Paused == Node.Id, Thin);
                }
                // El cursor del teclado sobre algo sin elegir, o elegido junto con otros: marco discontinuo, separado del borde.
                if (const std::optional<FGraphItem>& Cursor = Canvas.GetCursor(); bFocused && Cursor && (!Canvas.IsSelected(*Cursor) || Canvas.GetSelectedNodes().size() + Canvas.GetSelectedComments().size() > 1))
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

            // Fuera del nodo, para no tapar nada: un disco en la esquina es un punto de ruptura; una flecha gruesa que
            // lo señala, dónde está detenida la prueba.
            void DrawDebugMarks(const FGraphRect& Rect, bool bBreakpoint, bool bPaused, float Thin)
            {
                if (bBreakpoint)
                {
                    const D2D1_POINT_2F Corner{Rect.X, Rect.Y};
                    Target->FillEllipse({Corner, 9.0f, 9.0f}, Use(EThemeColor::Window));
                    Target->DrawEllipse({Corner, 9.0f, 9.0f}, Use(EThemeColor::WindowText), Thin);
                    Target->FillEllipse({Corner, 6.0f, 6.0f}, Use(EThemeColor::WindowText));
                }
                if (bPaused)
                {
                    const float Tip = Rect.X - 12.0f;
                    const float Y = Rect.Y + FGraphCanvas::HeaderHeight * 0.5f;
                    DrawPolygon({{Tip, Y}, {Tip - 14.0f, Y - 12.0f}, {Tip - 14.0f, Y - 5.0f}, {Tip - 32.0f, Y - 5.0f}, {Tip - 32.0f, Y + 5.0f}, {Tip - 14.0f, Y + 5.0f},
                                 {Tip - 14.0f, Y + 12.0f}},
                                true, Thin);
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
                Context.ReadGraph = nullptr;
                Context.AddGraphEvent = nullptr;
                Context.ShowGraphEvent = nullptr;
                Context.OnAssetsChanged.Remove(AssetsHandle);
                Context.OnGameCodeReloaded.Remove(CodeHandle);
                Context.OnGameCodeUnloading.Remove(UnloadHandle);
                Test.Stop();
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
                SendMessageW(Watch, LB_SETITEMHEIGHT, 0, GetLineHeight());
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

            // El tiempo de la prueba, y lo que se dice después de que el lector lea la fila del árbol.
            DWORD Tick(double DeltaSeconds) override
            {
                DWORD Wait = INFINITE;
                if (!PendingFlow.IsEmpty())
                {
                    FlowIn -= DeltaSeconds;
                    if (FlowIn <= 0.0)
                    {
                        AccessibilityKit::FAnnounceRequest Request = MakeRequest(std::exchange(PendingFlow, FString()), AccessibilityKit::EAnnounceCue::None);
                        Request.Importance = AccessibilityKit::EAnnounceImportance::Normal;
                        if (GetFocus() == Tree)
                        {
                            Context.Announce(Request);
                        }
                    }
                    else
                    {
                        Wait = static_cast<DWORD>(FlowIn * 1000.0) + 1;
                    }
                }
                if (Test.IsRunning() && !Test.IsPaused())
                {
                    Test.Tick(static_cast<float>(DeltaSeconds));
                    if (Test.HasReport())
                    {
                        ReportTest(FString(), false);
                    }
                    Wait = std::min<DWORD>(Wait, 15);
                }
                return Wait;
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
                    if (const FString Marks = DescribeMarks(GetMarks(), ItemId); !Marks.IsEmpty())
                    {
                        OutInfo.HelpText = FString::Printf("{}. {}", Marks, OutInfo.HelpText);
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
                                 "pines, e Intro cambia el valor del pin o empieza y termina un cable. Al lado está el mismo grafo como árbol, pensado para "
                                 "usarlo sin ver la pantalla, y también se puede ver y editar como texto: Ctrl+T pasa de uno a otro. F5 prueba el grafo, F9 pone un punto de ruptura y F10 avanza "
                                 "un paso. Todas las órdenes están en el menú Grafo.");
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
                    {EGraphAction::TestRun, FARO_TEXT("Editor", "GrafoBtnProbar", "Probar o continuar"),
                     FARO_TEXT("Editor", "GrafoBtnProbarAyuda", "Empieza a probar el grafo con un actor aparte, sin tocar el nivel. En pausa, continúa.")},
                    {EGraphAction::TestLaunch, FARO_TEXT("Editor", "GrafoBtnLanzar", "Lanzar evento"),
                     FARO_TEXT("Editor", "GrafoBtnLanzarAyuda", "Elige un evento del grafo y lo ejecuta en la prueba.")},
                    {EGraphAction::TestStep, FARO_TEXT("Editor", "GrafoBtnPaso", "Dar un paso"),
                     FARO_TEXT("Editor", "GrafoBtnPasoAyuda", "En pausa, ejecuta el nodo actual y se detiene en el siguiente.")},
                    {EGraphAction::TestStop, FARO_TEXT("Editor", "GrafoBtnDetener", "Detener la prueba"),
                     FARO_TEXT("Editor", "GrafoBtnDetenerAyuda", "Termina la prueba. Los puntos de ruptura se conservan.")},
                    {EGraphAction::ToggleText, FARO_TEXT("Editor", "GrafoBtnTexto", "Ver como texto"),
                     FARO_TEXT("Editor", "GrafoBtnTextoAyuda", "Cambia el árbol y el lienzo por un texto que se puede editar, o vuelve a ellos.")},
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

                // El árbol va antes que el lienzo, también con Tab.
                Tree = CreateChild(WC_TREEVIEWW, WS_TABSTOP | WS_BORDER | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS, 0, IdTree,
                                   FARO_TEXT("Editor", "GrafoArbol", "Árbol del grafo").ToString());
                AccessibilityKit::SetContextHelp(
                    Tree, FARO_TEXT("Editor", "GrafoArbolAyuda",
                                    "El mismo grafo que el lienzo, contado en orden: cada evento es una raíz y debajo van los nodos que ejecuta, uno tras otro. "
                                    "Dentro de cada nodo están sus pines, y donde el camino se divide, cada salida lleva debajo lo suyo. Flechas arriba y abajo "
                                    "recorren; derecha e izquierda despliegan y pliegan. Intro cambia el valor del pin o enseña con qué se puede conectar; en una "
                                    "fila que lleva a otro nodo, va a él. Ctrl+Intro añade un nodo después, Ctrl+Mayús+Intro conecta el pin eligiendo en una lista, "
                                    "Ctrl+G va al otro extremo del cable, Mayús+Supr desconecta, F2 cambia el valor y Ctrl+I lo describe todo. Con el ratón, un "
                                    "clic elige, doble clic hace lo mismo que Intro y el botón derecho abre el menú.")
                              .ToString());
                SetWindowSubclass(Tree, TreeProc, 1, reinterpret_cast<DWORD_PTR>(this));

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

                // Con RichEdit y no con EDIT: deshace más de un paso y cada línea es de verdad una línea para los lectores.
                static const HMODULE RichEdit = LoadLibraryExW(L"Msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                (void)RichEdit;
                const FString TextName = FARO_TEXT("Editor", "GrafoTexto", "Texto del grafo").ToString();
                TextLabel = CreateLabel(TextName);
                TextView = CreateChild(MSFTEDIT_CLASS,
                                       WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN | ES_NOHIDESEL, 0,
                                       IdText, TextName);
                SendMessageW(TextView, EM_SETTEXTMODE, TM_PLAINTEXT | TM_MULTILEVELUNDO, 0); // al pegar no entran fuentes ni colores
                SendMessageW(TextView, EM_EXLIMITTEXT, 0, 16 * 1024 * 1024);
                SendMessageW(TextView, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE);
                AccessibilityKit::SetContextHelp(
                    TextView, FARO_TEXT("Editor", "GrafoTextoAyuda",
                                        "El mismo grafo escrito como instrucciones, una por línea. Un evento va de «evento» a «fin», y dentro van, en orden: llamadas como "
                                        "OpenDoor(Angle: 90); variables como Veces = 3; «esperar 2»; «si» condición «entonces», «si no» y «fin»; «repetir desde 1 hasta 5» y "
                                        "«fin»; «secuencia» con sus «paso» y «fin»; «lanzar» y un evento propio; e «ir a» una etiqueta, como @puerta. Mayús+F7 aplica lo "
                                        "escrito, y también se aplica al cambiar de vista, guardar, comprobar o probar. F8 y Mayús+F8 van de un error a otro. F9 pone un punto de "
                                        "ruptura en la instrucción del cursor y Ctrl+I la describe. Ctrl+E busca un nodo y Ctrl+Intro lo añade después. Tab sale del texto. La "
                                        "sintaxis completa está en docs, GRAFOS-TEXTO.")
                                  .ToString());
                SetWindowSubclass(TextView, FocusFrameProc, 1, 0);
                SetWindowSubclass(TextView, TextProc, 2, reinterpret_cast<DWORD_PTR>(this));
                ShowWindow(TextView, SW_HIDE);
                ShowWindow(TextLabel, SW_HIDE);

                const FString ListName = FARO_TEXT("Editor", "GrafoProblemas", "Problemas del grafo").ToString();
                MessagesLabel = CreateLabel(ListName);
                Messages = CreateChild(L"LISTBOX", WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, IdMessages, ListName);
                AccessibilityKit::SetContextHelp(Messages, FARO_TEXT("Editor", "GrafoProblemasAyuda",
                                                                     "Lo que ha encontrado la última comprobación. Al recorrerla se elige en el lienzo el nodo "
                                                                     "de cada problema; Intro o un doble clic llevan además el foco a él.")
                                                               .ToString());
                SetWindowSubclass(Messages, FocusFrameProc, 1, 0);
                SetWindowSubclass(Messages, MessagesProc, 2, 0);

                const FString WatchName = FARO_TEXT("Editor", "GrafoVariables", "Variables de la prueba").ToString();
                WatchLabel = CreateLabel(WatchName);
                Watch = CreateChild(L"LISTBOX", WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, IdWatch, WatchName);
                AccessibilityKit::SetContextHelp(Watch, FARO_TEXT("Editor", "GrafoVariablesAyuda",
                                                                  "En pausa, primero lo que va a usar el nodo actual y los eventos en curso; después, las variables del "
                                                                  "grafo y las propiedades del actor, con su valor. Se actualiza en cada pausa y al terminar cada evento.")
                                                            .ToString());
                SetWindowSubclass(Watch, FocusFrameProc, 1, 0);
                RememberFocus(CanvasWindow); // al entrar en el panel, al lienzo y no al primer botón

                Context.GraphAction = [this](EGraphAction Action) { Act(Action); };
                Context.CanGraphAction = [this](EGraphAction Action) { return CanAct(Action); };
                Context.GetGraphStepLabel = [this](bool bRedo)
                {
                    if (bTextShown && SendMessageW(TextView, bRedo ? EM_CANREDO : EM_CANUNDO, 0, 0) != 0)
                    {
                        return FARO_TEXT("Editor", "GrafoTextoPaso", "Escribir en el texto").ToString();
                    }
                    return bRedo ? Canvas.GetRedoLabel() : Canvas.GetUndoLabel();
                };
                Context.EditGraph = [this](const FGuid& ItemId) { OpenGraph(ItemId); };
                Context.NewGraph = [this](const FString& Folder) { NewGraph(Folder); };
                Context.ConfirmCloseGraph = [this] { return ConfirmDiscard(); };
                Context.ReadGraph = [this](const FGuid& ItemId, FGraph& OutGraph, FString& OutError)
                {
                    FGraphDocument Document;
                    if (!ReadDocument(ItemId, Document, OutError))
                    {
                        return false;
                    }
                    OutGraph = std::move(Document.Graph);
                    return true;
                };
                Context.AddGraphEvent = [this](const FGuid& ItemId, FName Event, const TArray<FGraphParameter>& Parameters, bool& bOutUnsaved, FString& OutError)
                { return AddEvent(ItemId, Event, Parameters, bOutUnsaved, OutError); };
                Context.ShowGraphEvent = [this](const FGuid& ItemId, FName Event) { ShowEvent(ItemId, Event); };
                AssetsHandle = Context.OnAssetsChanged.Add([this] { UpdateStatus(); });
                CodeHandle = Context.OnGameCodeReloaded.Add(
                    [this]
                    {
                        Canvas.InvalidateLayout();
                        bTreeDirty = true;
                        TextState = 0; // con otras funciones, algún nombre puede necesitar su clase o dejar de necesitarla
                        Refresh();
                    });
                // La prueba tiene objetos de las clases que se van a descargar.
                UnloadHandle = Context.OnGameCodeUnloading.Add(
                    [this]
                    {
                        if (Test.IsRunning())
                        {
                            Test.Stop();
                            UpdateWatch();
                            ReportLater(FARO_TEXT("Editor", "GrafoPruebaRecarga", "La prueba se ha detenido porque se recarga el código del juego.").ToString());
                        }
                    });
                UpdateMessages();
                UpdateWatch();
                UpdateStatus();
                Scene->SetDescription(GetEmptyText());
                SyncTree();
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
                    const bool bTestOnly = Action == EGraphAction::TestLaunch || Action == EGraphAction::TestStep || Action == EGraphAction::TestStop;
                    const bool bHidden = (bTestOnly && !Test.IsRunning()) || (bTextShown && Action == EGraphAction::Frame);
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
                Y += ButtonHeight + Gap;
                int Bottom = static_cast<int>(Inner.bottom);
                const auto PlaceList = [&](HWND Label, HWND List, int Rows)
                {
                    const int ListHeight = std::clamp(Line * std::min(Rows, 4) + Px(6.0f), 0, std::max(0, (Bottom - Y) / 3));
                    Bottom -= Frame;
                    MoveWindow(List, Left + Frame, Bottom - ListHeight, std::max(0, Width - 2 * Frame), ListHeight, TRUE);
                    MoveWindow(Label, Left, Bottom - ListHeight - Frame - Line, Width, Line, TRUE);
                    Bottom -= ListHeight + Frame + Line;
                };
                if (Test.IsRunning())
                {
                    PlaceList(WatchLabel, Watch, 4);
                }
                if (NumProblems() > 0)
                {
                    PlaceList(MessagesLabel, Messages, static_cast<int>(NumProblems()));
                }
                if (bTextShown)
                {
                    MoveWindow(TextLabel, Left, Y, Width, Line, TRUE);
                    const int Top = Y + Line + Frame;
                    MoveWindow(TextView, Left + Frame, Top, std::max(0, Width - 2 * Frame), std::max(0, Bottom - Frame - Top), TRUE);
                }
                // El árbol y el lienzo, uno al lado del otro; en un panel estrecho, uno encima del otro.
                const int Height = std::max(0, Bottom - Y);
                if (Width >= Px(520.0f))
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
            }

            LRESULT OnMessage(UINT Message, WPARAM WParam, LPARAM LParam, bool& bHandled) override
            {
                bHandled = false;
                if (Message == WM_NOTIFY && reinterpret_cast<const NMHDR*>(LParam)->hwndFrom == Tree)
                {
                    return OnTreeNotify(LParam, bHandled);
                }
                if (Message == WM_NOTIFY && reinterpret_cast<const NMHDR*>(LParam)->hwndFrom == TextView)
                {
                    bHandled = true;
                    if (reinterpret_cast<const NMHDR*>(LParam)->code == EN_SELCHANGE)
                    {
                        OnTextCaret();
                    }
                    return 0;
                }
                if (Message == ApplyTextMessage)
                {
                    bHandled = true;
                    if (bTextShown && !Contains(GetFocus()))
                    {
                        LeaveText();
                    }
                    return 0;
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
                    MenuPosition.reset();
                    Act(Buttons[static_cast<size_t>(ItemId - FirstButtonId)].second);
                }
                else if (ItemId == IdText && Code == EN_CHANGE)
                {
                    bHandled = true;
                    OnTextChanged();
                }
                else if (ItemId == IdMessages && (Code == LBN_SELCHANGE || Code == LBN_DBLCLK))
                {
                    bHandled = true;
                    const auto Row = static_cast<int>(SendMessageW(Messages, LB_GETCURSEL, 0, 0));
                    if (Code == LBN_DBLCLK && !TextErrors.empty() && !bTextShown)
                    {
                        ShowText(false);
                    }
                    ShowMessage(Row);
                    if (Code == LBN_DBLCLK)
                    {
                        SetFocus(GetView());
                        ReportLater(!TextErrors.empty() && Row >= 0 ? GetProblemText(static_cast<size_t>(Row)) : Canvas.DescribeSelection());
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
                PendingFlow = FString(); // lo de la fila anterior ya no viene a cuento, y taparía esto
                const FString Text = TakeProblemNote(Message);
                Context.SetStatus(Text, false);
                Context.Announce(MakeRequest(Text, Cue));
            }
            // Tras un diálogo: el lector va a decir antes adónde vuelve el foco.
            void ReportLater(const FString& Message, AccessibilityKit::EAnnounceCue Cue = AccessibilityKit::EAnnounceCue::None) const
            {
                PendingFlow = FString();
                const FString Text = TakeProblemNote(Message);
                Context.SetStatus(Text, false);
                Context.NotifyWhenReady(MakeRequest(Text, Cue));
            }

            // Lo elegido. Si el foco del lector acaba de llegar ahí, ya lo está leyendo: solo se escribe.
            void ReportSelection()
            {
                if (GetFocus() == Tree && ProblemNote.IsEmpty())
                {
                    AnnounceRow(); // la fila ya la lee el lector
                    return;
                }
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
                if (Test.IsRunning() && TestState != Canvas.GetState())
                {
                    TestState = Canvas.GetState();
                    if (!Test.IsCurrent(Canvas.GetGraph())) // mover nodos no cambia nada; lo demás haría mentir al depurador
                    {
                        Test.Stop();
                        UpdateWatch();
                        AddNote(FARO_TEXT("Editor", "GrafoPruebaCambio", "La prueba se ha detenido porque el grafo ha cambiado.").ToString());
                    }
                }
                SyncTree();
                SyncText();
                Scene->SetDescription(GetSceneDescription());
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
                    bFocusSpoken = GetFocus() == CanvasWindow && Scene->NotifyFocusChanged(); // lo último: el lector ya sabe si está elegido
                }
            }

            // Algo que ha pasado sin pedirlo: va detrás del siguiente mensaje.
            void AddNote(const FString& Text) { ProblemNote = ProblemNote.IsEmpty() ? Text : FString::Printf("{} {}", ProblemNote, Text); }

            // --- Árbol --------------------------------------------------------------------------------
            // El texto, si es lo que se ve; si no, el último usado de los otros dos. Ahí vuelve el foco tras un diálogo.
            [[nodiscard]] HWND GetView() const { return bTextShown ? TextView : bTreeView ? Tree : CanvasWindow; }

            [[nodiscard]] FGraphMarks GetMarks() const
            {
                FGraphMarks Marks;
                for (const FGraphCompileMessage& Message : CompileMessages)
                {
                    Marks.Faulty.insert(Message.Node);
                }
                Marks.Breakpoints = Test.GetBreakpoints();
                Marks.Paused = Test.GetPausedNode();
                return Marks;
            }

            [[nodiscard]] HTREEITEM GetTreeNext(UINT Relation, HTREEITEM From = nullptr) const
            {
                return reinterpret_cast<HTREEITEM>(SendMessageW(Tree, TVM_GETNEXTITEM, Relation, reinterpret_cast<LPARAM>(From)));
            }
            [[nodiscard]] int32 FindTreeItem(HTREEITEM Item) const
            {
                const auto Found = std::ranges::find(TreeItems, Item);
                return Item != nullptr && Found != TreeItems.end() ? static_cast<int32>(Found - TreeItems.begin()) : INDEX_NONE;
            }
            [[nodiscard]] int32 GetTreeCaret() const { return FindTreeItem(GetTreeNext(TVGN_CARET)); }
            [[nodiscard]] const FGraphTreeRow* GetCurrentRow() const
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
                SendMessageW(Tree, TVM_SELECTITEM, TVGN_CARET, Item); // despliega lo que haga falta
                SendMessageW(Tree, TVM_ENSUREVISIBLE, 0, Item);
                bSyncingTree = bOld;
                InvalidateRect(Tree, nullptr, FALSE);
            }

            // Lleva al árbol el contenido y la selección del lienzo.
            void SyncTree()
            {
                FGraphMarks Marks = GetMarks();
                const bool bSameMarks = Marks.Faulty == TreeMarks.Faulty && Marks.Breakpoints == TreeMarks.Breakpoints && Marks.Paused == TreeMarks.Paused;
                if (bTreeDirty || TreeState != Canvas.GetState() || TreeSession != Session || !bSameMarks)
                {
                    bTreeDirty = false;
                    TreeState = Canvas.GetState();
                    TreeMarks = std::move(Marks);
                    TArray<FGraphTreeRow> Rows = bOpen ? BuildGraphTree(Canvas, TreeMarks) : TArray<FGraphTreeRow>();
                    if (Rows.empty())
                    {
                        Rows.push_back({{}, 0, GetEmptyText()}); // un árbol vacío no diría nada
                    }
                    FillTree(std::move(Rows));
                    TreeSession = Session;
                }
                const FGraphTreeRow* const Current = GetCurrentRow();
                if (Current == nullptr || !IsTreeRowSelected(*Current, Canvas))
                {
                    MoveTreeCaret(FindTreeRow(TreeRows, Canvas));
                }
            }

            void FillTree(TArray<FGraphTreeRow> Rows)
            {
                const bool bOld = std::exchange(bSyncingTree, true);
                if (std::ranges::equal(TreeRows, Rows, [](const FGraphTreeRow& A, const FGraphTreeRow& B) { return A.Ref == B.Ref && A.Depth == B.Depth; }))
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
                // Lo desplegado y lo plegado siguen igual, y el foco, en la misma fila o en su sitio.
                TArray<std::pair<FGraphTreeRef, bool>> Expanded;
                for (size_t Row = 0; TreeSession == Session && Row < TreeItems.size(); ++Row)
                {
                    if (GetTreeNext(TVGN_CHILD, TreeItems[Row]) != nullptr)
                    {
                        const auto State = SendMessageW(Tree, TVM_GETITEMSTATE, reinterpret_cast<WPARAM>(TreeItems[Row]), TVIS_EXPANDED);
                        Expanded.push_back({TreeRows[Row].Ref, (State & TVIS_EXPANDED) != 0});
                    }
                }
                const int32 OldCaret = std::max(GetTreeCaret(), 0);
                const FGraphTreeRef OldRef = GetCurrentRow() != nullptr ? GetCurrentRow()->Ref : FGraphTreeRef{};

                SendMessageW(Tree, WM_SETREDRAW, FALSE, 0);
                SendMessageW(Tree, TVM_DELETEITEM, 0, reinterpret_cast<LPARAM>(TVI_ROOT));
                TreeRows = std::move(Rows);
                TreeItems.clear();
                TArray<HTREEITEM> Parents; // el último de cada nivel
                for (const FGraphTreeRow& Row : TreeRows)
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
                int32 Caret = std::min(OldCaret, static_cast<int32>(TreeRows.size()) - 1);
                for (size_t Row = 0; Row < TreeRows.size(); ++Row)
                {
                    const auto Known = std::ranges::find(Expanded, TreeRows[Row].Ref, &std::pair<FGraphTreeRef, bool>::first);
                    if (Known != Expanded.end() ? Known->second : TreeRows[Row].bExpanded)
                    {
                        SendMessageW(Tree, TVM_EXPAND, TVE_EXPAND, reinterpret_cast<LPARAM>(TreeItems[Row]));
                    }
                    if (TreeRows[Row].Ref == OldRef)
                    {
                        Caret = static_cast<int32>(Row);
                    }
                }
                // Directamente a lo elegido, si lo hay: pasar antes por otra fila haría que el lector dijera las dos.
                const int32 Chosen = FindTreeRow(TreeRows, Canvas);
                const bool bKeep = IsTreeRowSelected(TreeRows[static_cast<size_t>(Caret)], Canvas);
                MoveTreeCaret(Chosen != INDEX_NONE && !bKeep ? Chosen : Caret);
                SendMessageW(Tree, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(Tree, nullptr, TRUE);
                bSyncingTree = bOld;
            }

            // Al borrar o deshacer no queda nada elegido, pero en el árbol se sigue estando en una fila: esa.
            void AdoptRow()
            {
                const FGraphTreeRow* const Row = GetFocus() == Tree && !Canvas.HasSelection() && !Canvas.IsGesturing() && TreeState == Canvas.GetState() && TreeSession == Session
                                                     ? GetCurrentRow() : nullptr;
                if (Row != nullptr)
                {
                    ApplyTreeRow(FGraphTreeRow(*Row), Canvas);
                    Refresh();
                }
            }

            LRESULT OnTreeNotify(LPARAM LParam, bool& bHandled)
            {
                bHandled = true;
                switch (reinterpret_cast<const NMHDR*>(LParam)->code)
                {
                case NM_CUSTOMDRAW: return OnTreeDraw(*reinterpret_cast<NMTVCUSTOMDRAW*>(LParam));
                case NM_SETFOCUS:
                case NM_KILLFOCUS:
                case NM_CLICK:
                    InvalidateRect(Tree, nullptr, FALSE); // el marco ocupa toda la fila
                    AdoptRow(); // si en el lienzo se soltó la selección, la fila actual vuelve a estar elegida
                    bHandled = false;
                    return 0;
                case TVN_SELCHANGEDW:
                    InvalidateRect(Tree, nullptr, FALSE);
                    if (!bSyncingTree && !Canvas.IsDragging() && GetCurrentRow() != nullptr)
                    {
                        ApplyTreeRow(FGraphTreeRow(*GetCurrentRow()), Canvas); // copia: Refresh puede rehacer las filas
                        Canvas.RevealSelection();
                        Refresh();
                        AnnounceRow();
                    }
                    return 0;
                case NM_DBLCLK:
                {
                    const FGraphTreeRow* const Row = GetCurrentRow();
                    if (Row == nullptr || Row->Ref.Kind == EGraphRowKind::Node || Row->Ref.Kind == EGraphRowKind::Group)
                    {
                        return 0; // despliega o pliega, como en cualquier árbol
                    }
                    ActivateRow();
                    return 1;
                }
                default: bHandled = false; return 0;
                }
            }

            // Como en el World Outliner: la fila elegida, con los colores de selección también sin foco, y un marco
            // de foco del grosor de las preferencias.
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
                auto* const Panel = reinterpret_cast<FGraphPanel*>(Data);
                switch (Message)
                {
                case WM_GETDLGCODE:
                {
                    const auto* const Pressed = reinterpret_cast<const MSG*>(LParam);
                    const bool bReturn = Pressed != nullptr && Pressed->message == WM_KEYDOWN && Pressed->wParam == VK_RETURN;
                    return DefSubclassProc(Window, Message, WParam, LParam) | (bReturn ? DLGC_WANTMESSAGE : 0);
                }
                case WM_KEYDOWN:
                    if (WParam == VK_RETURN)
                    {
                        if ((LParam & (1 << 30)) == 0) // mantenida no repite: abriría un diálogo detrás de otro
                        {
                            Panel->ActivateRow();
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
                    // El menú contextual actúa sobre lo pulsado.
                    SetFocus(Window);
                    Panel->MenuPosition.reset();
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
                        Panel->MenuPosition.reset();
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

            // Lo que la fila no dice: de dónde llega la ejecución y qué valen los pines. El lector lee antes la fila.
            void AnnounceRow()
            {
                const FGraphTreeRow* const Row = GetCurrentRow();
                PendingFlow = FString();
                if (Row == nullptr)
                {
                    return;
                }
                if (const FGraphPinEnd* const Wire = Canvas.GetPendingWire(); Wire != nullptr && Row->Ref.Kind == EGraphRowKind::Pin)
                {
                    PendingFlow = (CanConnectPins(Canvas.GetGraph(), *Wire, Row->Ref.Pin) ? FARO_TEXT("Editor", "GrafoEncaja", "Encaja.")
                                                                                         : FARO_TEXT("Editor", "GrafoNoEncaja", "No encaja."))
                                      .ToString();
                }
                else if (Row->Ref.Kind == EGraphRowKind::Node)
                {
                    PendingFlow = DescribeNodeFlow(Canvas, Row->Ref.Id, false);
                }
                FlowIn = FlowDelaySeconds;
                Context.SetStatus(PendingFlow.IsEmpty() ? Row->Text : FString::Printf("{}. {}", Row->Text, PendingFlow), false);
            }

            [[nodiscard]] FString DescribeWholeNode(int32 Node) const
            {
                const FString Marks = DescribeMarks(GetMarks(), Node);
                const FString Text = FString::Printf("{} {}", DescribeNodeFlow(Canvas, Node, true), Canvas.DescribePins(Node));
                return Marks.IsEmpty() ? Text : FString::Printf("{} {}.", Text, Marks);
            }

            // Intro o doble clic en una fila.
            void ActivateRow()
            {
                if (!EnsureTextApplied())
                {
                    return;
                }
                const FGraphTreeRow* const Row = GetCurrentRow();
                if (Row == nullptr || !bOpen)
                {
                    return;
                }
                if (Row->Ref.Kind == EGraphRowKind::Reference)
                {
                    MoveTreeCaret(FindTreeRow(TreeRows, Canvas)); // el nodo ya está elegido: falta ir a su fila
                    AnnounceRow();
                }
                else if (Row->Ref.Kind == EGraphRowKind::Pin && Canvas.GetPendingWire() == nullptr && !CanAct(EGraphAction::EditValue))
                {
                    Act(EGraphAction::ConnectTo);
                }
                else
                {
                    Activate();
                }
            }

            // --- Texto --------------------------------------------------------------------------------
            // RichEdit separa las líneas con \r. Aquí siempre \n, que ocupa lo mismo: las posiciones coinciden.
            [[nodiscard]] std::wstring GetWideText() const
            {
                GETTEXTLENGTHEX Measure{GTL_NUMCHARS | GTL_PRECISE, 1200};
                const LRESULT Length = SendMessageW(TextView, EM_GETTEXTLENGTHEX, reinterpret_cast<WPARAM>(&Measure), 0);
                std::wstring Wide(static_cast<size_t>(std::max<LRESULT>(Length, 0)) + 1, L'\0');
                GETTEXTEX Request = {};
                Request.cb = static_cast<DWORD>(Wide.size() * sizeof(wchar_t));
                Request.codepage = 1200;
                Wide.resize(static_cast<size_t>(SendMessageW(TextView, EM_GETTEXTEX, reinterpret_cast<WPARAM>(&Request), reinterpret_cast<LPARAM>(Wide.data()))));
                std::ranges::replace_if(Wide, [](wchar_t Character) { return Character == L'\r' || Character == L'\v'; }, L'\n');
                return Wide;
            }
            [[nodiscard]] FString GetWrittenText() const { return FString::FromWide(GetWideText()); }

            void SetWrittenText(const FString& Text, bool bCanUndo)
            {
                const bool bOld = std::exchange(bSettingText, true);
                const std::wstring Wide = Text.ToWide();
                if (bCanUndo)
                {
                    SendMessageW(TextView, EM_SETSEL, 0, -1);
                    SendMessageW(TextView, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(Wide.c_str()));
                }
                else
                {
                    SETTEXTEX Request{ST_DEFAULT, 1200};
                    SendMessageW(TextView, EM_SETTEXTEX, reinterpret_cast<WPARAM>(&Request), reinterpret_cast<LPARAM>(Wide.c_str()));
                }
                bSettingText = bOld;
            }

            [[nodiscard]] LONG GetTextCaret() const
            {
                CHARRANGE Range = {};
                SendMessageW(TextView, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&Range));
                return Range.cpMin;
            }
            void SetTextCaret(LONG Position)
            {
                const bool bOld = std::exchange(bSettingText, true);
                CHARRANGE Range{Position, Position};
                SendMessageW(TextView, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&Range));
                SendMessageW(TextView, EM_SCROLLCARET, 0, 0);
                bSettingText = bOld;
            }
            // Línea y columna, desde 0.
            [[nodiscard]] std::pair<LONG, LONG> GetTextPlace() const
            {
                const LONG Caret = GetTextCaret();
                const auto Line = static_cast<LONG>(SendMessageW(TextView, EM_EXLINEFROMCHAR, 0, Caret));
                return {Line, Caret - static_cast<LONG>(SendMessageW(TextView, EM_LINEINDEX, static_cast<WPARAM>(Line), 0))};
            }
            void SetTextPlace(const std::pair<LONG, LONG>& Place)
            {
                const LONG Lines = static_cast<LONG>(SendMessageW(TextView, EM_GETLINECOUNT, 0, 0));
                const auto Start = static_cast<LONG>(SendMessageW(TextView, EM_LINEINDEX, static_cast<WPARAM>(std::clamp(Place.first, 0L, std::max(0L, Lines - 1))), 0));
                SetTextCaret(Start + std::min(Place.second, static_cast<LONG>(SendMessageW(TextView, EM_LINELENGTH, static_cast<WPARAM>(Start), 0))));
            }

            // Del texto en bytes (UTF-8) a las posiciones del cuadro (UTF-16), y al revés.
            [[nodiscard]] static LONG ToTextPosition(const FString& Text, int64 Offset)
            {
                return static_cast<LONG>(FString(Text.View().substr(0, static_cast<size_t>(std::clamp<int64>(Offset, 0, Text.Len())))).ToWide().size());
            }
            [[nodiscard]] static int64 ToTextOffset(const FString& Text, LONG Position)
            {
                const std::wstring Wide = Text.ToWide();
                return FString::FromWide(std::wstring_view(Wide).substr(0, std::min(Wide.size(), static_cast<size_t>(std::max(Position, 0L))))).Len();
            }

            // El nodo en el que está el cursor. 0 con algo escrito sin aplicar: aún no se sabe.
            [[nodiscard]] int32 GetTextNode() const
            {
                return bTextDirty ? 0 : FindNodeInText(ShownText.View(), TextSpans, ToTextOffset(ShownText, GetTextCaret()));
            }

            // Lleva al texto el grafo y lo elegido, salvo que haya algo escrito sin aplicar.
            void SyncText()
            {
                if (!bTextShown || bTextDirty)
                {
                    return;
                }
                if (TextState != Canvas.GetState() || TextSession != Session)
                {
                    FGraphText Fresh = bOpen ? WriteGraphText(Canvas.GetDocument()) : FGraphText();
                    if (Fresh.Text != ShownText || TextSession != Session || Fresh.Text != GetWrittenText())
                    {
                        const std::pair<LONG, LONG> Place = TextSession == Session ? GetTextPlace() : std::pair{0L, 0L};
                        SetWrittenText(Fresh.Text, false);
                        SetTextPlace(Place);
                    }
                    ShownText = std::move(Fresh.Text);
                    TextSpans = std::move(Fresh.Spans);
                    TextState = Canvas.GetState();
                    TextSession = Session;
                    SendMessageW(TextView, EM_SETREADONLY, !bOpen, 0);
                }
                if (const int32 Node = Canvas.GetMainNode(); Node != 0 && Node != GetTextNode())
                {
                    if (const auto Span = std::ranges::find(TextSpans, Node, &FGraphTextSpan::Node); Span != TextSpans.end())
                    {
                        SetTextCaret(ToTextPosition(ShownText, Span->Offset));
                    }
                }
                UpdateTextLabel();
            }

            void UpdateTextLabel()
            {
                const auto [Line, Column] = GetTextPlace();
                FString Text = bOpen ? FormatText(FARO_TEXT("Editor", "GrafoTextoSitio", "Texto del grafo. Línea {}, columna {}"), Line + 1, Column + 1) : GetEmptyText();
                if (const FString Marks = DescribeMarks(GetMarks(), GetTextNode()); !Marks.IsEmpty())
                {
                    // Delante: en un panel estrecho se corta el final, y esta es la única señal a la vista.
                    Text = FString::Printf("({}) {}", Marks, Text);
                }
                if (Text != ShownTextLabel)
                {
                    ShownTextLabel = Text;
                    SetWindowTextW(TextLabel, Text.ToWide().c_str());
                }
            }

            // El cursor del texto elige el nodo, como en las otras vistas: F9 o Ctrl+I actúan sobre él.
            void OnTextCaret()
            {
                if (bSettingText || !bTextShown)
                {
                    return;
                }
                if (const int32 Node = GetTextNode(); !bTextDirty && Node != Canvas.GetMainNode())
                {
                    Node != 0 ? Canvas.SelectNode(Node) : Canvas.ClearSelection();
                }
                UpdateTextLabel();
            }

            void OnTextChanged()
            {
                if (bSettingText)
                {
                    return;
                }
                const bool bDirty = GetWrittenText() != ShownText;
                if (bDirty == bTextDirty)
                {
                    return;
                }
                bTextDirty = bDirty;
                if (!bDirty) // se ha deshecho todo lo escrito
                {
                    TextErrors.clear();
                    Canvas.SetLock({});
                    UpdateMessages();
                    SyncText(); // el grafo puede haber cambiado de estado entretanto
                }
                UpdateStatus();
            }

            // Lleva lo escrito al grafo. Falso si tiene errores: quedan en la lista, y ni el texto ni el grafo cambian.
            bool ApplyText(bool& bOutChanged)
            {
                bOutChanged = false;
                if (!bOpen || !bTextDirty)
                {
                    return true;
                }
                const FString Written = GetWrittenText();
                FGraphTextResult Result = ReadGraphText(Written.View(), Canvas.GetDocument());
                TextErrors = std::move(Result.Errors);
                if (!TextErrors.empty())
                {
                    Canvas.SetLock(GetLockText());
                    UpdateStatus();
                    UpdateMessages();
                    return false;
                }
                Canvas.SetLock({});
                bTextDirty = false;
                bOutChanged = Canvas.ReplaceDocument(FARO_TEXT("Grafo", "Paso.Texto", "Editar el texto").ToString(), std::move(Result.Document));
                if (bTextShown)
                {
                    const int32 Node = FindNodeInText(Written.View(), Result.Spans, ToTextOffset(Written, GetTextCaret()));
                    Node != 0 ? Canvas.SelectNode(Node) : Canvas.ClearSelection();
                }
                TextState = 0; // aunque el grafo sea el mismo, el texto se vuelve a escribir en su forma normal
                UpdateMessages();
                Refresh();
                return true;
            }

            // Antes de algo que necesita el grafo al día. Falso, y ya dicho, si no se puede.
            bool EnsureTextApplied()
            {
                bool bChanged = false;
                if (!ApplyText(bChanged))
                {
                    Report(DescribeTextErrors(), AccessibilityKit::EAnnounceCue::Error);
                    return false;
                }
                if (bChanged)
                {
                    AddNote(FARO_TEXT("Editor", "GrafoTextoAplicado", "Texto aplicado al grafo.").ToString());
                }
                return true;
            }

            // Al salir del texto hacia otra vista u otro panel. El foco ya se ha ido y no se le retiene.
            void LeaveText()
            {
                bool bChanged = false;
                if (!ApplyText(bChanged))
                {
                    ReportLater(FString::Printf("{} {}", FARO_TEXT("Editor", "GrafoTextoPendiente", "El texto se conserva, pero no se ha aplicado.").ToString(), DescribeTextErrors()),
                                AccessibilityKit::EAnnounceCue::Warning);
                }
                else if (bChanged)
                {
                    ReportLater(FARO_TEXT("Editor", "GrafoTextoAplicado", "Texto aplicado al grafo.").ToString(), AccessibilityKit::EAnnounceCue::Success);
                }
            }

            [[nodiscard]] FString DescribeTextErrors() const
            {
                return TextErrors.empty() ? FString()
                                          : FormatText(FARO_TEXT("Editor", "GrafoTextoErrores", "Errores en el texto: {}. {} F8 va al siguiente."), TextErrors.size(), GetProblemText(0));
            }
            [[nodiscard]] static FString GetLockText()
            {
                return FARO_TEXT("Editor", "GrafoTextoBloquea",
                                 "Hay un texto con errores sin aplicar, y hasta corregirlo o descartarlo el grafo no se puede cambiar aquí. Ctrl+Mayús+T vuelve al texto.")
                    .ToString();
            }

            // Sin anunciar los errores cuando quien llama va a leer uno: se oiría dos veces.
            void ShowText(bool bAnnounceErrors = true)
            {
                bTextShown = true;
                SyncText();
                UpdateStatus();
                UpdateTextButton();
                ShowWindow(TextLabel, SW_SHOW);
                ShowWindow(TextView, SW_SHOW);
                Relayout();
                SetFocus(TextView); // antes de ocultar a quien lo tenía
                ShowWindow(Tree, SW_HIDE);
                ShowWindow(CanvasWindow, SW_HIDE);
                SendMessageW(TextView, EM_SCROLLCARET, 0, 0);
                if (bAnnounceErrors && !TextErrors.empty())
                {
                    ReportLater(DescribeTextErrors(), AccessibilityKit::EAnnounceCue::Warning);
                }
            }

            void HideText(HWND Target)
            {
                bool bChanged = false;
                (void)ApplyText(bChanged); // con el texto aún a la vista: el cursor dice qué nodo queda elegido
                bTextShown = false;
                UpdateTextButton();
                ShowWindow(Tree, SW_SHOW);
                ShowWindow(CanvasWindow, SW_SHOW);
                Relayout();
                Canvas.RevealSelection();
                Refresh();
                SetFocus(Target);
                ShowWindow(TextView, SW_HIDE);
                ShowWindow(TextLabel, SW_HIDE);
                if (bChanged)
                {
                    ReportLater(FARO_TEXT("Editor", "GrafoTextoAplicado", "Texto aplicado al grafo.").ToString(), AccessibilityKit::EAnnounceCue::Success);
                }
                else
                {
                    LeaveText(); // si sigue sin aplicar, dice por qué
                }
            }

            void UpdateTextButton()
            {
                const auto Found = std::ranges::find(Buttons, EGraphAction::ToggleText, &std::pair<HWND, EGraphAction>::second);
                if (Found != Buttons.end())
                {
                    const FString Label = (bTextShown ? FARO_TEXT("Editor", "GrafoBtnTextoFuera", "Dejar el texto") : FARO_TEXT("Editor", "GrafoBtnTexto", "Ver como texto")).ToString();
                    SetWindowTextW(Found->first, Label.ToWide().c_str());
                    AccessibilityKit::SetAccessibleName(Found->first, Label);
                }
            }

            void SwitchView()
            {
                if (bTextShown)
                {
                    HideText(Tree);
                }
                else if (GetView() == CanvasWindow && Canvas.GetPendingWire() == nullptr) // un cable a medias no se puede llevar al texto
                {
                    ShowText();
                }
                else
                {
                    SetFocus(GetView() == Tree ? CanvasWindow : Tree);
                }
                const HWND Now = GetFocus();
                if (TextErrors.empty())
                {
                    Context.SetStatus((Now == TextView ? FARO_TEXT("Editor", "GrafoEnTexto", "Texto del grafo.")
                                       : Now == Tree   ? FARO_TEXT("Editor", "GrafoEnArbol", "Árbol del grafo.")
                                                       : FARO_TEXT("Editor", "GrafoEnLienzo", "Lienzo del grafo."))
                                          .ToString(),
                                      false);
                }
            }

            void DiscardText()
            {
                FGraphText Fresh = WriteGraphText(Canvas.GetDocument());
                const std::pair<LONG, LONG> Place = GetTextPlace();
                SetWrittenText(Fresh.Text, true);
                SetTextPlace(Place);
                ShownText = std::move(Fresh.Text);
                TextSpans = std::move(Fresh.Spans);
                TextState = Canvas.GetState();
                TextSession = Session;
                bTextDirty = false;
                TextErrors.clear();
                Canvas.SetLock({});
                UpdateMessages();
                Refresh();
                Report(FARO_TEXT("Editor", "GrafoTextoDescartado", "Descartado lo escrito. En el texto, Ctrl+Z lo recupera.").ToString());
            }

            // F8 y Mayús+F8.
            void GoToProblem(int Direction)
            {
                if (bTextDirty) // lo escrito puede haber cambiado desde la última vez; el grafo no se toca
                {
                    TextErrors = ReadGraphText(GetWrittenText().View(), Canvas.GetDocument()).Errors;
                    UpdateMessages();
                    if (TextErrors.empty() && bTextShown) // ya corregido: nada bloquea las otras vistas
                    {
                        Canvas.SetLock({});
                        UpdateStatus();
                    }
                }
                const auto Count = static_cast<int>(NumProblems());
                // Con el texto bien pero sin aplicar, los problemas de la última comprobación son de un grafo que va a cambiar.
                if (Count == 0 || (bTextDirty && TextErrors.empty()))
                {
                    Report((bTextDirty ? FARO_TEXT("Editor", "GrafoTextoBien", "El texto no tiene errores. F7 lo aplica y comprueba el grafo.")
                                       : FARO_TEXT("Editor", "GrafoNadaQueCorregir", "No hay problemas a los que ir. F7 comprueba el grafo."))
                               .ToString(),
                           AccessibilityKit::EAnnounceCue::Success);
                    return;
                }
                // Si cambia la vista o el foco, el lector va a decir antes adónde llega.
                const bool bMoves = GetFocus() != GetView() || (!TextErrors.empty() && !bTextShown);
                auto Row = static_cast<int>(SendMessageW(Messages, LB_GETCURSEL, 0, 0));
                if (!TextErrors.empty())
                {
                    if (!bTextShown)
                    {
                        ShowText(false);
                    }
                    // Desde el cursor, no desde el último visitado: es donde se está escribiendo.
                    const int64 Caret = ToTextOffset(GetWrittenText(), GetTextCaret());
                    const auto After = [&](const FGraphTextError& Error) { return Direction > 0 ? Error.Offset <= Caret : Error.Offset < Caret; };
                    const auto Passed = static_cast<int>(std::ranges::count_if(TextErrors, After));
                    Row = Direction > 0 ? Passed % Count : (Passed + Count - 1) % Count;
                }
                else
                {
                    Row = Row == LB_ERR ? (Direction > 0 ? 0 : Count - 1) : (Row + Direction + Count) % Count;
                }
                SendMessageW(Messages, LB_SETCURSEL, static_cast<WPARAM>(Row), 0);
                ShowMessage(Row);
                SetFocus(GetView());
                const FString Text = FormatText(FARO_TEXT("Editor", "GrafoProblemaDe", "Problema {} de {}. {}"), Row + 1, Count, GetProblemText(static_cast<size_t>(Row)));
                const auto Cue = AccessibilityKit::EAnnounceCue::None;
                bMoves ? ReportLater(Text, Cue) : Report(Text, Cue);
            }

            // Las órdenes de cualquier cuadro de texto y las propias del texto del grafo. Las demás están en el menú Grafo.
            void ShowTextMenu(POINT Screen)
            {
                enum : UINT
                {
                    Undo = 1,
                    Cut,
                    Copy,
                    Paste,
                    All,
                    FirstAction,
                };
                CHARRANGE Range = {};
                SendMessageW(TextView, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&Range));
                const bool bSelected = Range.cpMin != Range.cpMax;
                const std::pair<EGraphAction, FText> Actions[] = {
                    {EGraphAction::ApplyText, FARO_TEXT("Editor", "GrafoTextoMenuAplicar", "&Aplicar el texto\tMayús+F7")},
                    {EGraphAction::DiscardText, FARO_TEXT("Editor", "GrafoTextoMenuDescartar", "&Descartar lo escrito")},
                    {EGraphAction::NextProblem, FARO_TEXT("Editor", "GrafoTextoMenuProblema", "Problema &siguiente\tF8")},
                    {EGraphAction::ToggleBreakpoint, FARO_TEXT("Editor", "GrafoTextoMenuRuptura", "Punto de &ruptura\tF9")},
                    {EGraphAction::Describe, FARO_TEXT("Editor", "GrafoTextoMenuDescribir", "Descri&bir\tCtrl+I")},
                    {EGraphAction::ToggleText, FARO_TEXT("Editor", "GrafoTextoMenuSalir", "De&jar el texto\tCtrl+Mayús+T")},
                };
                HMENU Menu = CreatePopupMenu();
                const auto Add = [Menu](UINT Command, const FText& Label, bool bEnabled)
                { AppendMenuW(Menu, MF_STRING | (bEnabled ? MF_ENABLED : MF_GRAYED), Command, Label.ToString().ToWide().c_str()); };
                Add(Undo, FARO_TEXT("Editor", "TextoMenuDeshacer", "Des&hacer\tCtrl+Z"), CanAct(EGraphAction::Undo));
                AppendMenuW(Menu, MF_SEPARATOR, 0, nullptr);
                Add(Cut, FARO_TEXT("Editor", "TextoMenuCortar", "Cor&tar\tCtrl+X"), bSelected && bOpen);
                Add(Copy, FARO_TEXT("Editor", "TextoMenuCopiar", "&Copiar\tCtrl+C"), bSelected);
                Add(Paste, FARO_TEXT("Editor", "TextoMenuPegar", "&Pegar\tCtrl+V"), bOpen && SendMessageW(TextView, EM_CANPASTE, 0, 0) != 0);
                Add(All, FARO_TEXT("Editor", "TextoMenuTodo", "Seleccionar t&odo\tCtrl+A"), bOpen);
                AppendMenuW(Menu, MF_SEPARATOR, 0, nullptr);
                for (size_t Index = 0; Index < std::size(Actions); ++Index)
                {
                    Add(FirstAction + static_cast<UINT>(Index), Actions[Index].second, CanAct(Actions[Index].first));
                }
                const auto Chosen = static_cast<UINT>(TrackPopupMenu(Menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, Screen.x, Screen.y, 0, GetOwner(), nullptr));
                DestroyMenu(Menu);
                switch (Chosen)
                {
                case 0: break;
                case Undo: Act(EGraphAction::Undo); break;
                case Cut: SendMessageW(TextView, WM_CUT, 0, 0); break;
                case Copy: SendMessageW(TextView, WM_COPY, 0, 0); break;
                case Paste: SendMessageW(TextView, WM_PASTE, 0, 0); break;
                case All: Act(EGraphAction::SelectAll); break;
                default: Act(Actions[Chosen - FirstAction].first); break;
                }
            }

            static LRESULT CALLBACK TextProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam, UINT_PTR SubclassId, DWORD_PTR Data)
            {
                auto* const Panel = reinterpret_cast<FGraphPanel*>(Data);
                switch (Message)
                {
                case WM_GETDLGCODE:
                {
                    // Tab sale del texto, como en todo el editor: quedárselo sería una trampa de foco. La sangría no
                    // significa nada y se pone sola. Tampoco se elige todo al entrar.
                    const auto* const Pressed = reinterpret_cast<const MSG*>(LParam);
                    const LRESULT Code = DefSubclassProc(Window, Message, WParam, LParam) & ~static_cast<LRESULT>(DLGC_HASSETSEL);
                    const bool bLeaves = Pressed != nullptr && (Pressed->wParam == VK_TAB || Pressed->wParam == VK_ESCAPE);
                    return bLeaves ? Code & ~static_cast<LRESULT>(DLGC_WANTTAB | DLGC_WANTALLKEYS) : Code;
                }
                case WM_KEYDOWN:
                    // Sin nada escrito que deshacer, Ctrl+Z sigue con los cambios del grafo.
                    if ((WParam == 'Z' || WParam == 'Y') && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_SHIFT) >= 0 && GetKeyState(VK_MENU) >= 0)
                    {
                        Panel->Act(WParam == 'Z' ? EGraphAction::Undo : EGraphAction::Redo);
                        return 0;
                    }
                    break;
                case WM_KILLFOCUS:
                {
                    // Ni un menú ni un diálogo cuentan como salir. Se aplica después: aquí el foco aún está cambiando.
                    const auto Next = reinterpret_cast<HWND>(WParam);
                    if (Panel->bTextShown && Panel->bTextDirty && Next != nullptr && !Panel->Contains(Next) && IsChild(Panel->GetOwner(), Next))
                    {
                        PostMessageW(Panel->Hwnd, ApplyTextMessage, 0, 0);
                    }
                    break;
                }
                case WM_RBUTTONDOWN:
                {
                    SetFocus(Window);
                    CHARRANGE Range = {};
                    SendMessageW(Window, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&Range));
                    if (Range.cpMin == Range.cpMax) // el menú actúa sobre la línea pulsada; una selección se respeta
                    {
                        POINTL Point{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                        const auto Position = static_cast<LONG>(SendMessageW(Window, EM_CHARFROMPOS, 0, reinterpret_cast<LPARAM>(&Point)));
                        Panel->SetTextCaret(Position);
                        Panel->OnTextCaret();
                    }
                    return 0;
                }
                case WM_RBUTTONUP:
                {
                    POINT Point{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                    ClientToScreen(Window, &Point);
                    Panel->ShowTextMenu(Point);
                    return 0;
                }
                case WM_CONTEXTMENU:
                {
                    POINT Point{GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam)};
                    if (Point.x == -1 && Point.y == -1) // con el teclado, junto al cursor
                    {
                        POINTL Caret = {};
                        SendMessageW(Window, EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&Caret), Panel->GetTextCaret());
                        Point = {Caret.x, Caret.y + Panel->GetLineHeight()};
                        ClientToScreen(Window, &Point);
                    }
                    Panel->ShowTextMenu(Point);
                    return 0;
                }
                case WM_NCDESTROY: RemoveWindowSubclass(Window, TextProc, SubclassId); break;
                default: break;
                }
                return DefSubclassProc(Window, Message, WParam, LParam);
            }

            // --- Conectar sin cable --------------------------------------------------------------------
            // Elegir un pin en una lista. Category cuenta cómo está ahora: conectar puede quitar lo que tenía.
            [[nodiscard]] int32 ChoosePin(const FString& Title, const TArray<FGraphPinEnd>& Pins, const FText& Accept)
            {
                TArray<FGraphCatalogEntry> Entries;
                for (const FGraphPinEnd& Pin : Pins)
                {
                    const TArray<FGraphPinEnd> Others = FindConnectedPins(Canvas.GetGraph(), Pin);
                    FGraphCatalogEntry Entry;
                    Entry.Name = Canvas.DescribeEnd(Pin);
                    Entry.Category = Others.empty() ? FARO_TEXT("Grafo", "Desc.Libre", "sin conectar").ToString()
                                                    : FormatText(FARO_TEXT("Grafo", "Desc.Conectado", "conectado con {}"), Canvas.DescribeEnd(Others.front()));
                    Entries.push_back(std::move(Entry));
                }
                const int32 Chosen = RunPinSearchDialog(GetOwner(), Title, Entries, Accept, Context.Font);
                SetFocus(GetView());
                return Chosen;
            }

            // Por valor: elegir otro pin cambia el actual.
            void ConnectTo(const FGraphPinEnd From)
            {
                const TArray<FGraphPinEnd> Pins = FindConnectablePins(Canvas, From);
                if (Pins.empty())
                {
                    Report(FARO_TEXT("Editor", "GrafoSinPinCompatible", "Ningún pin del grafo encaja con este. Ctrl+J busca un nodo nuevo que encaje.").ToString(),
                           AccessibilityKit::EAnnounceCue::Warning);
                    return;
                }
                const int32 Chosen = ChoosePin(FormatText(FARO_TEXT("Editor", "GrafoBuscarPara", "Conectar con {}"), Canvas.DescribeEnd(From)), Pins,
                                               FARO_TEXT("Editor", "GrafoConectarBoton", "Conectar"));
                if (Chosen == INDEX_NONE)
                {
                    return;
                }
                const FGraphPinEnd Target = Pins[static_cast<size_t>(Chosen)];
                FString Error;
                const bool bConnected = Canvas.Connect(From, Target, &Error);
                Refresh();
                ReportLater(bConnected ? FormatText(FARO_TEXT("Grafo", "ConectadoCon", "Conectado: {} con {}."), Canvas.DescribeEnd(From), Canvas.DescribeEnd(Target)) : Error,
                            bConnected ? AccessibilityKit::EAnnounceCue::Success : AccessibilityKit::EAnnounceCue::Error);
            }

            void GoToConnected(const FGraphPinEnd From)
            {
                const TArray<FGraphPinEnd> Pins = FindConnectedPins(Canvas.GetGraph(), From);
                const int32 Chosen = Pins.size() == 1 ? 0
                                                      : ChoosePin(FormatText(FARO_TEXT("Editor", "GrafoIrDesde", "Ir a un pin conectado con {}"), Canvas.DescribeEnd(From)), Pins,
                                                                  FARO_TEXT("Editor", "GrafoIrBoton", "Ir"));
                if (Chosen != INDEX_NONE)
                {
                    Canvas.SelectPin(Pins[static_cast<size_t>(Chosen)]);
                    Canvas.RevealSelection();
                    Refresh();
                    ReportSelection();
                }
            }

            // --- Prueba y depurador ---------------------------------------------------------------------
            void ToggleBreakpoint(int32 Node)
            {
                const FString Name = Canvas.GetGraph().DescribeNode(Node);
                if (!Test.ToggleBreakpoint(Canvas.GetGraph(), Node))
                {
                    Report(FormatText(FARO_TEXT("Editor", "GrafoRupturaNo", "{} solo calcula un valor: ahí no se puede detener. Pon el punto de ruptura en el nodo que lo usa."), Name),
                           AccessibilityKit::EAnnounceCue::Warning);
                    return;
                }
                Refresh();
                Report(FormatText(Test.GetBreakpoints().contains(Node) ? FARO_TEXT("Editor", "GrafoRupturaPuesta", "Punto de ruptura puesto en {}.")
                                                                       : FARO_TEXT("Editor", "GrafoRupturaQuitada", "Punto de ruptura quitado de {}."),
                                  Name));
            }

            void RunTest()
            {
                if (Test.IsPaused())
                {
                    Test.Continue();
                    ReportTest(FARO_TEXT("Editor", "GrafoContinua", "Continúa.").ToString(), false);
                }
                else if (Test.IsRunning())
                {
                    Report(FARO_TEXT("Editor", "GrafoYaEnMarcha", "La prueba ya está en marcha. Ctrl+F5 lanza un evento y Mayús+F5 la termina.").ToString());
                }
                else if (StartTest())
                {
                    ReportTest(FARO_TEXT("Editor", "GrafoEnMarcha", "Prueba en marcha. Ctrl+F5 lanza un evento y Mayús+F5 la termina.").ToString(), false);
                }
            }

            // Falso, y ya dicho, si el grafo tiene errores.
            bool StartTest()
            {
                Check();
                if (std::ranges::any_of(CompileMessages, &FGraphCompileMessage::bIsError))
                {
                    Refresh();
                    Compile();
                    return false;
                }
                FString Error;
                LastTestError = FString();
                TestState = Canvas.GetState();
                // Solo hay un depurador: la prueba de una interfaz, si la hay, termina.
                if (Context.CanDesignAction && Context.CanDesignAction(EDesignAction::TestStop))
                {
                    Context.DesignAction(EDesignAction::TestStop);
                }
                if (!Test.Start(Canvas.GetGraph(), Error))
                {
                    Report(Error, AccessibilityKit::EAnnounceCue::Error);
                    return false;
                }
                return true;
            }

            void LaunchEvent()
            {
                if (!Test.IsRunning() && !StartTest())
                {
                    return;
                }
                const TArray<FName> Events = Test.GetEvents();
                if (Test.IsPaused() || Events.empty()) // se ha detenido ya al empezar, o no hay nada más que lanzar
                {
                    ReportTest(Events.empty() ? FARO_TEXT("Editor", "GrafoSinEventos", "El grafo no tiene eventos que lanzar a mano.").ToString() : FString(), false);
                    return;
                }
                FName Chosen = Events.front();
                const bool bAsk = Events.size() > 1;
                if (bAsk)
                {
                    FNameDialogDesc Desc;
                    Desc.Title = FARO_TEXT("Editor", "GrafoLanzarTitulo", "Lanzar un evento").ToString();
                    Desc.Label = FARO_TEXT("Editor", "GrafoLanzarCampo", "Evento").ToString();
                    Desc.Accept = FARO_TEXT("Editor", "GrafoLanzarAceptar", "Lanzar").ToString();
                    Desc.Help = FARO_TEXT("Editor", "GrafoLanzarAyuda",
                                          "Ejecuta el evento en la prueba. En las zonas y los choques, el otro actor es un visitante de prueba; los demás valores son los de serie.")
                                    .ToString();
                    for (const FName Event : Events)
                    {
                        Desc.Items.push_back(DescribeEvent(Event));
                    }
                    Desc.Value = Desc.Items.front();
                    Desc.Apply = [&](const FString& Value) -> FString
                    {
                        const auto Found = std::ranges::find(Desc.Items, Value);
                        if (Found == Desc.Items.end())
                        {
                            return FARO_TEXT("Editor", "GrafoLanzarNo", "El grafo no tiene ese evento: elige uno de la lista.").ToString();
                        }
                        Chosen = Events[static_cast<size_t>(Found - Desc.Items.begin())];
                        return {};
                    };
                    const bool bAccepted = RunNameDialog(GetOwner(), Desc, Context.Font);
                    SetFocus(GetView());
                    if (!bAccepted)
                    {
                        ReportTest(FString(), true); // por si acaba de empezar
                        return;
                    }
                }
                Test.Launch(Chosen);
                ReportTest(FString(), bAsk);
            }

            [[nodiscard]] FString DescribeEvent(FName Event) const
            {
                const FGraphNode* const Node = Canvas.GetGraph().FindEvent(Event);
                return Node != nullptr ? Canvas.GetGraph().DescribeNode(Node->Id) : Event.ToString();
            }

            [[nodiscard]] static FString JoinRows(const TArray<FGraphWatchRow>& Rows)
            {
                TArray<FString> Parts;
                for (const FGraphWatchRow& Row : Rows)
                {
                    Parts.push_back(FString::Printf("{}: {}", Row.Name, Row.Value));
                }
                return FString::Join(Parts, ", ");
            }

            // Cuenta lo que ha pasado en la prueba desde la última vez y lo enseña. bAfterDialog: el lector va a
            // decir antes adónde vuelve el foco.
            void ReportTest(const FString& Intro, bool bAfterDialog)
            {
                const FGraphSession::FReport News = Test.TakeReport();
                const int32 OldRow = GetTreeCaret();
                TArray<FString> Parts;
                if (!Intro.IsEmpty())
                {
                    Parts.push_back(Intro);
                }
                auto Cue = AccessibilityKit::EAnnounceCue::None;
                for (const FGraphRuntimeError& Error : News.Errors)
                {
                    // Un fallo en cada fotograma se dice una vez; todos quedan en el Output Log.
                    const FString Text = FormatText(FARO_TEXT("Editor", "GrafoFallo", "Error en {}: {}"), Canvas.GetGraph().DescribeNode(Error.Node), Error.Text);
                    if (News.bFinished || Text != LastTestError)
                    {
                        Parts.push_back(Text);
                        Cue = AccessibilityKit::EAnnounceCue::Error;
                    }
                    LastTestError = Text;
                }
                if (News.bFinished)
                {
                    Parts.push_back(News.Event.IsNone() ? FARO_TEXT("Editor", "GrafoEsperaFin", "Ha terminado lo que seguía a una espera.").ToString()
                                                        : FormatText(FARO_TEXT("Editor", "GrafoEventoFin", "Ha terminado: {}."), DescribeEvent(News.Event)));
                    Parts.push_back(News.Changes.empty() ? FARO_TEXT("Editor", "GrafoSinCambios", "No ha cambiado ningún valor.").ToString()
                                                         : FormatText(FARO_TEXT("Editor", "GrafoCambios", "Cambios: {}."), JoinRows(News.Changes)));
                    if (News.NumDelays > 0)
                    {
                        Parts.push_back(FormatText(FARO_TEXT("Editor", "GrafoEsperas", "Esperas pendientes: {}."), News.NumDelays));
                    }
                }
                UpdateWatch(); // antes de encuadrar: al aparecer la lista, el lienzo encoge
                if (const int32 Node = News.bPaused ? Test.GetPausedNode() : 0; Node != 0)
                {
                    const TArray<FGraphWatchRow> Values = Test.GetPausedValues(Canvas.GetGraph());
                    Parts.push_back(FormatText(FARO_TEXT("Editor", "GrafoEnPausa", "En pausa en {}."), Canvas.GetGraph().DescribeNode(Node)));
                    if (!Values.empty())
                    {
                        Parts.push_back(FString::Printf("{}.", JoinRows(Values)));
                    }
                    if (!Canvas.IsGesturing()) // con un cable a medias no se le cambia a nadie el sitio
                    {
                        Canvas.ClearSelection();
                        Canvas.SelectNode(Node);
                        Canvas.RevealSelection();
                    }
                }
                Refresh();
                PendingFlow = FString();
                if (!Parts.empty())
                {
                    // En el árbol, si la pausa ha cambiado de fila, el lector va a leerla: el mensaje espera a que acabe.
                    const bool bWait = bAfterDialog || (GetFocus() == Tree && GetTreeCaret() != OldRow);
                    bWait ? ReportLater(FString::Join(Parts, " "), Cue) : Report(FString::Join(Parts, " "), Cue);
                }
            }

            void UpdateWatch()
            {
                const bool bShow = Test.IsRunning();
                TArray<FString> Rows;
                if (Test.IsPaused())
                {
                    for (const FGraphWatchRow& Row : Test.GetPausedValues(Canvas.GetGraph()))
                    {
                        Rows.push_back(FormatText(FARO_TEXT("Editor", "GrafoValorNodo", "En este nodo, {}: {}"), Row.Name, Row.Value));
                    }
                    for (const FGraphStackEntry& Entry : FGraphDebugger::Get().GetCallStack())
                    {
                        Rows.push_back(FormatText(FARO_TEXT("Editor", "GrafoPila", "En curso: {}, por {}"), DescribeEvent(Entry.Event), Canvas.GetGraph().DescribeNode(Entry.Node)));
                    }
                }
                for (const FGraphWatchRow& Row : Test.GetVariables())
                {
                    Rows.push_back(FString::Printf("{}: {}", Row.Name, Row.Value));
                }
                if (Rows != WatchRows)
                {
                    WatchRows = Rows;
                    const LRESULT Current = SendMessageW(Watch, LB_GETCURSEL, 0, 0);
                    SendMessageW(Watch, WM_SETREDRAW, FALSE, 0);
                    SendMessageW(Watch, LB_RESETCONTENT, 0, 0);
                    HDC Dc = GetDC(Watch);
                    HGDIOBJ Old = SelectObject(Dc, Context.Font);
                    LONG Widest = 0;
                    for (const FString& Row : Rows)
                    {
                        const std::wstring Text = Row.ToWide();
                        SendMessageW(Watch, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.c_str()));
                        SIZE Size = {};
                        GetTextExtentPoint32W(Dc, Text.c_str(), static_cast<int>(Text.size()), &Size);
                        Widest = std::max(Widest, Size.cx);
                    }
                    SelectObject(Dc, Old);
                    ReleaseDC(Watch, Dc);
                    SendMessageW(Watch, LB_SETHORIZONTALEXTENT, static_cast<WPARAM>(Widest + Px(8.0f)), 0);
                    if (!Rows.empty()) // quien la estuviera recorriendo sigue donde estaba
                    {
                        SendMessageW(Watch, LB_SETCURSEL, static_cast<WPARAM>(std::clamp<LRESULT>(Current, 0, static_cast<LRESULT>(Rows.size()) - 1)), 0);
                    }
                    SendMessageW(Watch, WM_SETREDRAW, TRUE, 0);
                    InvalidateRect(Watch, nullptr, TRUE);
                }
                const FString Label = Test.IsPaused() ? FormatText(FARO_TEXT("Editor", "GrafoVariablesPausa", "Variables de la prueba, en pausa en {}"),
                                                                   Canvas.GetGraph().DescribeNode(Test.GetPausedNode()))
                                                      : FARO_TEXT("Editor", "GrafoVariables", "Variables de la prueba").ToString();
                SetWindowTextW(WatchLabel, Label.ToWide().c_str());
                if (((GetWindowLongPtrW(Watch, GWL_STYLE) & WS_VISIBLE) != 0) == bShow)
                {
                    return;
                }
                // Lo que se va a ocultar no puede quedarse con el foco: ni la lista ni los botones de la prueba.
                const HWND Focus = GetFocus();
                const auto Owner = std::ranges::find(Buttons, Focus, &std::pair<HWND, EGraphAction>::first);
                if (!bShow && (Focus == Watch || (Owner != Buttons.end() && Owner->second != EGraphAction::TestRun)))
                {
                    SetFocus(GetView());
                }
                ShowWindow(Watch, bShow ? SW_SHOW : SW_HIDE);
                ShowWindow(WatchLabel, bShow ? SW_SHOW : SW_HIDE);
                Relayout();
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
                    Text = Canvas.IsModified() || bTextDirty ? FormatText(FARO_TEXT("Editor", "GrafoEstadoCambios", "{}, con cambios sin guardar. Clase: {}."), GetGraphName(), Parent)
                                               : FormatText(FARO_TEXT("Editor", "GrafoEstado", "{}. Clase: {}."), GetGraphName(), Parent);
                }
                const bool bLocked = Canvas.IsLocked();
                if (bLocked && !bTextShown) // el texto sí se puede cambiar
                {
                    Text = FString::Printf("{} {}", GetReadOnlyText(), Text);
                }
                if (Text != ShownStatus)
                {
                    ShownStatus = Text;
                    SetWindowTextW(Status, Text.ToWide().c_str());
                }
                if (bLocked != bShownLocked)
                {
                    bShownLocked = bLocked;
                    // Un árbol nativo no tiene estado «solo lectura» en UIA: va en el nombre, que se lee al entrar.
                    const FText TreeName = bLocked ? FARO_TEXT("Editor", "GrafoArbolLectura", "Árbol del grafo, solo lectura") : FARO_TEXT("Editor", "GrafoArbol", "Árbol del grafo");
                    AccessibilityKit::SetAccessibleName(Tree, TreeName.ToString());
                    Scene->SetDescription(GetSceneDescription());
                }
            }
            [[nodiscard]] static FString GetReadOnlyText()
            {
                return FARO_TEXT("Editor", "GrafoSoloLectura", "Solo lectura: hay un texto con errores sin aplicar.").ToString();
            }
            [[nodiscard]] FString GetSceneDescription() const { return Canvas.IsLocked() ? GetReadOnlyText() : GetEmptyText(); }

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

            // Lo demás trata de pines, cables o sitios del lienzo, que en el texto no existen.
            [[nodiscard]] static bool WorksInText(EGraphAction Action)
            {
                switch (Action)
                {
                case EGraphAction::New:
                case EGraphAction::Save:
                case EGraphAction::Compile:
                case EGraphAction::AddNode:
                case EGraphAction::AddNodeAfter:
                case EGraphAction::SwitchView:
                case EGraphAction::ClearBreakpoints:
                case EGraphAction::TestRun:
                case EGraphAction::TestLaunch:
                case EGraphAction::TestStep:
                case EGraphAction::TestStop:
                case EGraphAction::AddComment:
                case EGraphAction::AddVariable:
                case EGraphAction::RemoveVariable:
                case EGraphAction::SelectAll:
                case EGraphAction::Describe: return true;
                default: return false;
                }
            }

            // ¿Usa o cambia el grafo? Entonces lo escrito en el texto se aplica antes.
            [[nodiscard]] bool NeedsAppliedText(EGraphAction Action) const
            {
                switch (Action)
                {
                case EGraphAction::New: // pregunta por lo que se perdería
                case EGraphAction::SwitchView:
                case EGraphAction::ToggleText:
                case EGraphAction::ApplyText:
                case EGraphAction::DiscardText:
                case EGraphAction::NextProblem:
                case EGraphAction::PreviousProblem:
                case EGraphAction::Undo:
                case EGraphAction::Redo:
                case EGraphAction::SelectAll:
                case EGraphAction::ClearBreakpoints:
                case EGraphAction::TestStep:
                case EGraphAction::TestStop: return false;
                case EGraphAction::Describe: return bTextShown;
                case EGraphAction::NextNode:
                case EGraphAction::PreviousNode:
                case EGraphAction::CursorNext:
                case EGraphAction::CursorPrevious:
                case EGraphAction::ToggleSelection:
                case EGraphAction::NextPin:
                case EGraphAction::PreviousPin:
                case EGraphAction::GoToConnected:
                case EGraphAction::Frame:
                case EGraphAction::ZoomIn:
                case EGraphAction::ZoomOut:
                case EGraphAction::ZoomReset:
                case EGraphAction::PanLeft:
                case EGraphAction::PanRight:
                case EGraphAction::PanUp:
                case EGraphAction::PanDown: return false; // recorrer el último grafo válido
                default: return true;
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
                switch (Action)
                {
                case EGraphAction::ApplyText:
                case EGraphAction::DiscardText: return bTextDirty;
                case EGraphAction::NextProblem:
                case EGraphAction::PreviousProblem: return Canvas.GetPendingWire() == nullptr;
                case EGraphAction::ToggleText: return bTextShown || Canvas.GetPendingWire() == nullptr;
                case EGraphAction::ToggleBreakpoint:
                    if (bTextDirty) // al aplicarlo se sabrá qué nodo es
                    {
                        return true;
                    }
                    break;
                case EGraphAction::Undo:
                case EGraphAction::Redo:
                    if (bTextShown && SendMessageW(TextView, Action == EGraphAction::Undo ? EM_CANUNDO : EM_CANREDO, 0, 0) != 0)
                    {
                        return true;
                    }
                    break;
                default:
                    if (bTextShown && !WorksInText(Action))
                    {
                        return false;
                    }
                    break;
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
                // Con el grafo bloqueado también se atienden, para decir el motivo: el historial sigue ahí.
                case EGraphAction::Undo: return Canvas.CanUndo() || (Canvas.IsLocked() && !bTextShown);
                case EGraphAction::Redo: return Canvas.CanRedo() || (Canvas.IsLocked() && !bTextShown);
                case EGraphAction::AddNodeForPin:
                case EGraphAction::Connect: return !bWire && Canvas.GetCurrentPin().has_value();
                case EGraphAction::ConnectTo: return !bWire && Canvas.GetCurrentPin().has_value();
                case EGraphAction::GoToConnected:
                    return !bWire && Canvas.GetCurrentPin() && !FindConnectedPins(Canvas.GetGraph(), *Canvas.GetCurrentPin()).empty();
                case EGraphAction::ToggleBreakpoint: return !bWire && Canvas.GetMainNode() != 0;
                case EGraphAction::ClearBreakpoints: return !Test.GetBreakpoints().empty();
                case EGraphAction::TestLaunch: return !bWire && !Test.IsPaused();
                case EGraphAction::TestStep: return Test.IsPaused();
                case EGraphAction::TestStop: return Test.IsRunning();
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
                case EGraphAction::AddNodeAfter:
                case EGraphAction::TestRun:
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
                if (bTextDirty && Held == 0 && CanAct(Action) && NeedsAppliedText(Action) && !EnsureTextApplied())
                {
                    return;
                }
                if (!CanAct(Action))
                {
                    // Los botones no se desactivan: así dicen por qué no se puede, en vez de callar.
                    Report((bOpen ? Canvas.GetPendingWire() != nullptr
                                        ? FARO_TEXT("Editor", "GrafoTerminaCable", "Termina antes el cable, o cancélalo con Esc.")
                                    : Action == EGraphAction::Undo
                                        ? FARO_TEXT("Editor", "NadaQueDeshacer", "No hay nada que deshacer.")
                                    : Action == EGraphAction::Redo
                                        ? FARO_TEXT("Editor", "NadaQueRehacer", "No hay nada que rehacer.")
                                    : bTextShown && !WorksInText(Action) && Action != EGraphAction::ToggleBreakpoint
                                        ? FARO_TEXT("Editor", "GrafoNoEnTexto", "Eso se hace en el árbol o en el lienzo. Ctrl+T cambia de vista.")
                                    : Action == EGraphAction::TestLaunch
                                        ? FARO_TEXT("Editor", "GrafoEnPausaNo", "En pausa no se pueden lanzar eventos. Antes continúa con F5.")
                                    : Action == EGraphAction::TestStep || Action == EGraphAction::TestStop
                                        ? FARO_TEXT("Editor", "GrafoSinPausa", "La prueba no está en pausa. Pon un punto de ruptura con F9 y lanza un evento.")
                                        : FARO_TEXT("Editor", "GrafoNoAhora", "Eso no se puede hacer con lo que hay elegido.")
                                  : FARO_TEXT("Editor", "GrafoAbreAntes", "Antes abre un grafo o crea uno con Grafo nuevo."))
                               .ToString(),
                           AccessibilityKit::EAnnounceCue::Warning);
                    return;
                }
                if (Canvas.IsLocked() && !bTextShown && (Action == EGraphAction::Undo || Action == EGraphAction::Redo))
                {
                    Report(GetLockText(), AccessibilityKit::EAnnounceCue::Warning);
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
                case EGraphAction::AddNodeAfter:
                {
                    // Sin nodo elegido, o con uno que solo calcula, no hay un «después»: se añade suelto.
                    const std::optional<FGraphPinEnd> From = FindContinuationPin(Canvas.GetGraph(), Canvas.GetMainNode(), Canvas.GetCurrentPin());
                    SearchNode(Canvas.FindFreePosition(), From ? &*From : nullptr, From.has_value());
                    break;
                }
                case EGraphAction::ConnectTo: ConnectTo(*Canvas.GetCurrentPin()); break;
                case EGraphAction::GoToConnected: GoToConnected(*Canvas.GetCurrentPin()); break;
                case EGraphAction::SwitchView: SwitchView(); break;
                case EGraphAction::ToggleText: bTextShown ? HideText(bTreeView ? Tree : CanvasWindow) : ShowText(); break;
                case EGraphAction::ApplyText:
                {
                    bool bChanged = false;
                    if (!ApplyText(bChanged))
                    {
                        Report(DescribeTextErrors(), AccessibilityKit::EAnnounceCue::Error);
                        break;
                    }
                    Report((bChanged ? FARO_TEXT("Editor", "GrafoTextoAplicado", "Texto aplicado al grafo.")
                                     : FARO_TEXT("Editor", "GrafoTextoIgual", "El texto dice lo mismo que el grafo: no hay nada que cambiar."))
                               .ToString(),
                           AccessibilityKit::EAnnounceCue::Success);
                    break;
                }
                case EGraphAction::DiscardText: DiscardText(); break;
                case EGraphAction::NextProblem: GoToProblem(1); break;
                case EGraphAction::PreviousProblem: GoToProblem(-1); break;
                case EGraphAction::ToggleBreakpoint: ToggleBreakpoint(Canvas.GetMainNode()); break;
                case EGraphAction::ClearBreakpoints:
                    Test.ClearBreakpoints();
                    Refresh();
                    Report(FARO_TEXT("Editor", "GrafoRupturasFuera", "Quitados todos los puntos de ruptura.").ToString());
                    break;
                case EGraphAction::TestRun: RunTest(); break;
                case EGraphAction::TestLaunch: LaunchEvent(); break;
                case EGraphAction::TestStep:
                    Test.StepOver();
                    ReportTest(FString(), false);
                    break;
                case EGraphAction::TestStop:
                    Test.Stop();
                    UpdateWatch();
                    Refresh();
                    Report(FARO_TEXT("Editor", "GrafoPruebaFin", "Prueba terminada.").ToString());
                    break;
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
                    Canvas.RevealCursor();
                    Refresh();
                    AdoptRow();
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
                    if (bTextShown && SendMessageW(TextView, bUndo ? EM_CANUNDO : EM_CANREDO, 0, 0) != 0)
                    {
                        SendMessageW(TextView, bUndo ? EM_UNDO : EM_REDO, 0, 0); // primero lo escrito, y el lector lo dice solo
                        break;
                    }
                    const FString Label = bUndo ? Canvas.GetUndoLabel() : Canvas.GetRedoLabel();
                    bUndo ? Canvas.Undo() : Canvas.Redo();
                    Canvas.RevealCursor();
                    Refresh();
                    AdoptRow();
                    Report(FormatText(bUndo ? FARO_TEXT("Editor", "GrafoDeshecho", "Deshecho: {}.") : FARO_TEXT("Editor", "GrafoRehecho", "Rehecho: {}."), Label));
                    break;
                }
                case EGraphAction::SelectAll:
                    if (bTextShown)
                    {
                        SendMessageW(TextView, EM_SETSEL, 0, -1);
                        break;
                    }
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
                    Report(Node != 0 ? DescribeWholeNode(Node)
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
                        Report((GetFocus() == Tree ? FARO_TEXT("Editor", "GrafoFaltaPinArbol", "Esta fila no es un pin. Despliega el nodo y baja hasta uno.")
                                                   : FARO_TEXT("Editor", "GrafoFaltaPin", "Elige antes un pin de este nodo con arriba y abajo."))
                                   .ToString());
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
                if (IsWindowVisible(GetView()))
                {
                    SetFocus(GetView());
                }
                else if (Previous != nullptr && IsWindow(Previous))
                {
                    SetFocus(Previous);
                }
            }

            // From se copia: al añadir el nodo cambia la selección, y podría apuntar a ella.
            // bInsert: From es una salida de ejecución, y el nodo se mete entre ella y lo que venía después.
            void SearchNode(const FVector2& Position, const FGraphPinEnd* From, bool bInsert = false)
            {
                const std::optional<FGraphPinEnd> Start = From != nullptr ? std::optional(*From) : std::nullopt;
                const TArray<FGraphCatalogEntry> Entries = MakeGraphCatalog(Canvas.GetGraph(), Start ? &*Start : nullptr);
                if (Entries.empty())
                {
                    Report(FARO_TEXT("Editor", "GrafoNadaCompatible", "Ningún nodo encaja con ese pin.").ToString(), AccessibilityKit::EAnnounceCue::Warning);
                    return;
                }
                const FString Title = bInsert ? FormatText(FARO_TEXT("Editor", "GrafoBuscarTras", "Añadir el nodo siguiente. Sale de: {}"), Canvas.DescribeEnd(*Start))
                                      : Start ? FormatText(FARO_TEXT("Editor", "GrafoBuscarPara", "Conectar con {}"), Canvas.DescribeEnd(*Start))
                                            : FARO_TEXT("Editor", "GrafoBuscarTitulo", "Añadir un nodo").ToString();
                const int32 Chosen = RunNodeSearchDialog(GetOwner(), Title, Entries, Context.Font);
                SetFocus(GetView());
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
                const int32 Node = bInsert ? Canvas.InsertNode(Entry, Position, *Start, &Error) : Canvas.AddNode(Entry, Position, Start ? &*Start : nullptr, &Error);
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
                SetFocus(GetView());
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
                    bAccepted = RunColorDialog(GetOwner(), Title, Color, Context.Font);
                    Value = FValue(Color);
                }
                else
                {
                    bAccepted = RunPinValueDialog(GetOwner(), Title, Type, Value, Context.Font);
                }
                SetFocus(GetView());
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
                SetFocus(GetView());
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
                SetFocus(GetView());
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
                SetFocus(GetView());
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

            // Los del texto van delante: hasta corregirlos no hay grafo nuevo que comprobar.
            [[nodiscard]] size_t NumProblems() const { return TextErrors.empty() ? CompileMessages.size() : TextErrors.size(); }
            [[nodiscard]] FString GetProblemText(size_t Row) const
            {
                if (TextErrors.empty())
                {
                    return Row < CompileMessages.size() ? DescribeMessage(CompileMessages[Row]) : FString();
                }
                if (Row >= TextErrors.size())
                {
                    return {};
                }
                const FGraphTextError& Error = TextErrors[Row];
                return FormatText(FARO_TEXT("Editor", "GrafoTextoError", "Línea {}, columna {}: {}"), Error.Line, Error.Column, Error.Text);
            }

            void UpdateMessages()
            {
                const int Command = NumProblems() == 0 ? SW_HIDE : SW_SHOW;
                if (Command == SW_HIDE && GetFocus() == Messages)
                {
                    SetFocus(GetView());
                }
                const auto Row = static_cast<int>(SendMessageW(Messages, LB_GETCURSEL, 0, 0));
                SendMessageW(Messages, LB_RESETCONTENT, 0, 0);
                HDC Dc = GetDC(Messages);
                HGDIOBJ Old = SelectObject(Dc, Context.Font);
                LONG Widest = 0;
                for (size_t Problem = 0; Problem < NumProblems(); ++Problem)
                {
                    const std::wstring Text = GetProblemText(Problem).ToWide();
                    SendMessageW(Messages, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text.c_str()));
                    SIZE Size = {};
                    GetTextExtentPoint32W(Dc, Text.c_str(), static_cast<int>(Text.size()), &Size);
                    Widest = std::max(Widest, Size.cx);
                }
                SelectObject(Dc, Old);
                ReleaseDC(Messages, Dc);
                if (Row != LB_ERR && NumProblems() > 0) // quien la estuviera recorriendo sigue donde estaba
                {
                    SendMessageW(Messages, LB_SETCURSEL, static_cast<WPARAM>(std::min(Row, static_cast<int>(NumProblems()) - 1)), 0);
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
                if (!TextErrors.empty())
                {
                    if (bTextShown && Row >= 0 && static_cast<size_t>(Row) < TextErrors.size())
                    {
                        SetTextCaret(ToTextPosition(GetWrittenText(), TextErrors[static_cast<size_t>(Row)].Offset));
                        UpdateTextLabel();
                    }
                    return;
                }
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
                bTextDirty = false;
                TextErrors.clear();
                ProblemNote = FString();
                Test.Stop();
                Test.ClearBreakpoints(); // eran de los nodos del otro grafo
                UpdateWatch();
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

            // El abierto, con lo que aún no se ha guardado; si es otro, el del disco. Lo pide el diseñador de interfaces.
            bool ReadDocument(const FGuid& ItemId, FGraphDocument& Out, FString& OutError)
            {
                if (bOpen && AssetId == ItemId)
                {
                    bool bChanged = false;
                    if (!ApplyText(bChanged))
                    {
                        OutError = DescribeTextErrors();
                        return false;
                    }
                    Out = Canvas.GetDocument();
                    return true;
                }
                FAsset Asset;
                return Context.Assets->Load(ItemId, Asset, OutError) && ReadGraphPayload(Asset.Payload, Out, OutError);
            }

            bool AddEvent(const FGuid& ItemId, FName Event, const TArray<FGraphParameter>& Parameters, bool& bOutUnsaved, FString& OutError)
            {
                FGraphDocument Document;
                if (!ReadDocument(ItemId, Document, OutError))
                {
                    return false;
                }
                bOutUnsaved = bOpen && AssetId == ItemId;
                FGraphCanvas Closed;
                FGraphCanvas& Target = bOutUnsaved ? Canvas : Closed;
                if (!bOutUnsaved)
                {
                    Closed.SetDocument(std::move(Document));
                }
                if (Target.AddCustomEvent(Event, Parameters, &OutError) == 0)
                {
                    if (OutError.IsEmpty())
                    {
                        OutError = FARO_TEXT("Editor", "GrafoOcupado", "El grafo está abierto y ahora no se puede cambiar: termina antes lo que estuvieras haciendo en él.").ToString();
                    }
                    return false;
                }
                if (bOutUnsaved)
                {
                    Refresh();
                    return true;
                }
                const FAssetInfo* const Info = Context.Assets->Find(ItemId);
                FAsset Asset;
                if (Info == nullptr || !Context.Assets->Load(ItemId, Asset, OutError))
                {
                    return false;
                }
                Asset.Payload = WriteGraphPayload(Closed.GetDocument());
                return Context.Assets->Save(FString(Info->Path), Asset, OutError);
            }

            void ShowEvent(const FGuid& ItemId, FName Event)
            {
                OpenGraph(ItemId);
                const FGraphNode* const Node = bOpen && AssetId == ItemId ? Canvas.GetGraph().FindEvent(Event) : nullptr;
                if (Node != nullptr && !Canvas.IsGesturing())
                {
                    Canvas.SelectNode(Node->Id);
                    Canvas.RevealSelection();
                    Refresh();
                    ReportLater(DescribeWholeNode(Node->Id));
                }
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
                bool bChanged = false;
                const HWND Previous = GetFocus();
                if (!ApplyText(bChanged))
                {
                    const std::wstring Warning = FARO_TEXT("Editor", "GrafoTextoPerder",
                                                           "El texto del grafo tiene errores y no se puede aplicar. Aceptar sigue adelante y pierde lo que has escrito en él; Cancelar lo conserva.")
                                                     .ToString()
                                                     .ToWide();
                    const std::wstring Caption = FARO_TEXT("Editor", "GrafoTexto", "Texto del grafo").ToString().ToWide();
                    if (MessageBoxW(GetOwner(), Warning.c_str(), Caption.c_str(), MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) // con Cancelar, Esc cierra
                    {
                        if (Previous != nullptr && IsWindow(Previous))
                        {
                            SetFocus(Previous);
                        }
                        return false;
                    }
                }
                if (!bOpen || !Canvas.IsModified())
                {
                    return true;
                }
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
            HWND TextLabel = nullptr;
            HWND TextView = nullptr;
            bool bTextShown = false; // el texto ocupa el sitio del árbol y el lienzo
            bool bTextDirty = false; // hay algo escrito sin aplicar
            bool bShownLocked = false; // el árbol y el lienzo ya dicen que son de solo lectura
            bool bSettingText = false;
            FString ShownText; // el que salió del grafo, y sus nodos
            FString ShownTextLabel;
            TArray<FGraphTextSpan> TextSpans;
            TArray<FGraphTextError> TextErrors;
            uint64 TextState = 0;
            uint64 TextSession = 0;
            HWND Tree = nullptr;
            TArray<FGraphTreeRow> TreeRows;
            TArray<HTREEITEM> TreeItems; // uno por fila
            uint64 TreeState = 0;
            uint64 TreeSession = 0;
            FGraphMarks TreeMarks;
            bool bTreeDirty = true;
            bool bSyncingTree = false;
            bool bTreeView = false; // de los dos, el último usado: ahí vuelve el foco
            mutable FString PendingFlow; // lo anula cualquier otro mensaje
            double FlowIn = 0.0;
            FGraphSession Test;
            uint64 TestState = 0;
            FString LastTestError;
            HWND WatchLabel = nullptr;
            HWND Watch = nullptr;
            TArray<FString> WatchRows;
            FDelegateHandle UnloadHandle;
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
