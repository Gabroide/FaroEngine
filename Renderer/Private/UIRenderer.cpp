// UIRenderer.cpp — implementación del dibujo 2D de la interfaz (ver UIRenderer.h).
#include "UIRenderer.h"

#include "Profiler.h"
#include <d2d1_1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <dxgi.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

#include "RendererModule.h"

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")

namespace Faro::Renderer
{
    FARO_IMPLEMENT_ENUM(EUITextAlign);

    namespace
    {
        // Más ancho que cualquier pantalla: DirectWrite no admite infinito.
        constexpr float MaxLayoutExtent = 100000.0f;
        // Los textos que cambian sin parar (un contador) no deben hacer crecer la caché para siempre.
        constexpr size_t MaxCachedLayouts = 512;

        D2D1_RECT_F ToD2D(const FUIRect& Rect)
        {
            return D2D1::RectF(Rect.X, Rect.Y, Rect.Right(), Rect.Bottom());
        }

        D2D1_COLOR_F ToD2D(FColor Color)
        {
            return D2D1::ColorF(Color.R / 255.0f, Color.G / 255.0f, Color.B / 255.0f, Color.A / 255.0f);
        }
    }

    FUIRect FUIRect::Intersect(const FUIRect& Other) const noexcept
    {
        const float Left = std::max(X, Other.X);
        const float Top = std::max(Y, Other.Y);
        return {Left, Top, std::max(0.0f, std::min(Right(), Other.Right()) - Left), std::max(0.0f, std::min(Bottom(), Other.Bottom()) - Top)};
    }

    // --- FUIDrawList --------------------------------------------------------------------------

    void FUIDrawList::FillRect(const FUIRect& Rect, FColor Color, float Radius)
    {
        FUIDrawCommand& Command = Commands.emplace_back();
        Command.Type = EUIDrawType::FillRect;
        Command.Rect = Rect;
        Command.Color = Color;
        Command.Radius = Radius;
    }

    void FUIDrawList::StrokeRect(const FUIRect& Rect, FColor Color, float Thickness, float Radius, bool bDashed)
    {
        FUIDrawCommand& Command = Commands.emplace_back();
        Command.Type = EUIDrawType::StrokeRect;
        Command.Rect = Rect;
        Command.Color = Color;
        Command.Thickness = Thickness;
        Command.Radius = Radius;
        Command.bDashed = bDashed;
    }

    void FUIDrawList::Line(FVector2 From, FVector2 To, FColor Color, float Thickness)
    {
        FUIDrawCommand& Command = Commands.emplace_back();
        Command.Type = EUIDrawType::Line;
        Command.Rect = {From.X, From.Y, To.X - From.X, To.Y - From.Y};
        Command.Color = Color;
        Command.Thickness = Thickness;
    }

    void FUIDrawList::Text(const FUIRect& Rect, FString Text, const FUITextStyle& Style, FColor Color, EUITextAlign Align)
    {
        FUIDrawCommand& Command = Commands.emplace_back();
        Command.Type = EUIDrawType::Text;
        Command.Rect = Rect;
        Command.Color = Color;
        Command.Text = std::move(Text);
        Command.TextStyle = Style;
        Command.Align = Align;
    }

    void FUIDrawList::Image(const FUIRect& Rect, std::shared_ptr<const FTextureData> Image)
    {
        FUIDrawCommand& Command = Commands.emplace_back();
        Command.Type = EUIDrawType::Image;
        Command.Rect = Rect;
        Command.Image = std::move(Image);
    }

    void FUIDrawList::PushClip(const FUIRect& Rect)
    {
        FUIDrawCommand& Command = Commands.emplace_back();
        Command.Type = EUIDrawType::PushClip;
        Command.Rect = Rect;
    }

    void FUIDrawList::PopClip()
    {
        Commands.emplace_back().Type = EUIDrawType::PopClip;
    }

    void FUIDrawList::Append(const FUIDrawList& Other, FVector2 Offset, float Scale)
    {
        Commands.reserve(Commands.size() + Other.Commands.size());
        for (const FUIDrawCommand& Command : Other.Commands)
        {
            FUIDrawCommand& Moved = Commands.emplace_back(Command);
            Moved.Rect.X = Moved.Rect.X * Scale + Offset.X;
            Moved.Rect.Y = Moved.Rect.Y * Scale + Offset.Y;
            Moved.Rect.Width *= Scale;
            Moved.Rect.Height *= Scale;
            Moved.Radius *= Scale;
            Moved.Thickness = std::max(Moved.Thickness * Scale, 1.0f);
            Moved.TextStyle.Size *= Scale;
        }
    }

    // --- FUIRenderer --------------------------------------------------------------------------

    struct FUIRenderer::FImpl
    {
        struct FCachedImage
        {
            std::shared_ptr<const FTextureData> Source; // la mantiene viva: su dirección no se reutiliza
            TComPtr<ID2D1Bitmap> Bitmap;                // nula si no se pudo crear: no se reintenta en cada fotograma
        };

        TComPtr<IDWriteFactory> Write;
        std::unordered_map<std::string, TComPtr<IDWriteTextLayout>> Layouts;

        TComPtr<ID2D1Factory> Factory;
        TComPtr<ID2D1DeviceContext> DeviceContext; // el mismo que Target si se dibuja en una textura
        const ID3D11Device* FactoryDevice = nullptr; // con el que se usa; solo para comparar
        TComPtr<ID2D1RenderTarget> Target;
        TComPtr<ID2D1HwndRenderTarget> WindowTarget; // el mismo que Target si se dibuja en una ventana
        TComPtr<ID2D1SolidColorBrush> Brush;
        TComPtr<ID2D1StrokeStyle> Dashes;
        ID3D11Texture2D* TargetTexture = nullptr; // solo para comparar; Target ya mantiene viva la textura
        std::unordered_map<const FTextureData*, FCachedImage> Images;
        bool bErrorLogged = false;

        IDWriteTextLayout* GetLayout(std::string_view Text, const FUITextStyle& Style, float MaxWidth)
        {
            if (Text.empty() || Style.Size <= 0.0f)
            {
                return nullptr;
            }
            const float Width = std::clamp(MaxWidth, 1.0f, MaxLayoutExtent);
            std::string Key = std::format("{}|{}|{}|{}|", Style.Family.View(), Style.Size, Style.bBold, Width);
            Key.append(Text);
            if (const auto Found = Layouts.find(Key); Found != Layouts.end())
            {
                return Found->second.Get();
            }
            if (!Write && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                                     reinterpret_cast<IUnknown**>(Write.ReleaseAndGetAddressOf()))))
            {
                return nullptr;
            }
            TComPtr<IDWriteTextFormat> Format;
            TComPtr<IDWriteTextLayout> Layout;
            const std::wstring Wide = FString(std::string(Text)).ToWide();
            if (FAILED(Write->CreateTextFormat(Style.Family.ToWide().c_str(), nullptr,
                                               Style.bBold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                               DWRITE_FONT_STRETCH_NORMAL, Style.Size, L"", &Format)) ||
                FAILED(Write->CreateTextLayout(Wide.c_str(), static_cast<UINT32>(Wide.size()), Format.Get(), Width, MaxLayoutExtent, &Layout)))
            {
                return nullptr;
            }
            if (Layouts.size() >= MaxCachedLayouts)
            {
                Layouts.clear();
            }
            return Layouts.emplace(std::move(Key), std::move(Layout)).first->second.Get();
        }

        // Lo que no depende del tamaño: vale mientras viva el dispositivo.
        HRESULT CreateContext(ID3D11Device& Device)
        {
            TComPtr<ID2D1Factory1> NewFactory;
            TComPtr<IDXGIDevice> Dxgi;
            TComPtr<ID2D1Device> Drawing;
            HRESULT Result = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, NewFactory.ReleaseAndGetAddressOf());
            if (SUCCEEDED(Result))
            {
                Result = Device.QueryInterface(IID_PPV_ARGS(&Dxgi));
            }
            if (SUCCEEDED(Result))
            {
                Result = NewFactory->CreateDevice(Dxgi.Get(), &Drawing);
            }
            if (SUCCEEDED(Result))
            {
                Result = Drawing->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &DeviceContext);
            }
            if (FAILED(Result))
            {
                return Result;
            }
            Factory = NewFactory;
            FactoryDevice = &Device;
            DeviceContext->SetDpi(96.0f, 96.0f);
            // ClearType necesita un fondo opaco conocido y sobre una escena 3D deja halos de color.
            DeviceContext->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            const D2D1_STROKE_STYLE_PROPERTIES Stroke = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                                                                    D2D1_LINE_JOIN_MITER, 10.0f, D2D1_DASH_STYLE_DASH);
            Result = DeviceContext->CreateSolidColorBrush(D2D1::ColorF(0), &Brush);
            return SUCCEEDED(Result) ? Factory->CreateStrokeStyle(Stroke, nullptr, 0, &Dashes) : Result;
        }

        bool PrepareTarget(ID3D11Texture2D* Texture)
        {
            if (Texture == nullptr)
            {
                return false;
            }
            if (Target != nullptr && TargetTexture == Texture)
            {
                return true;
            }
            TComPtr<ID3D11Device> Device;
            Texture->GetDevice(&Device);
            // Al cambiar de tamaño solo cambia la textura: el contexto de Direct2D es siempre el mismo. Crear un destino nuevo cada
            // vez (CreateDxgiSurfaceRenderTarget) crea también su propio dispositivo, y el controlador gráfico no devuelve todo lo
            // que gasta en ellos: en una sesión larga se acumula.
            Release(FactoryDevice == Device.Get());
            HRESULT Result = DeviceContext != nullptr ? S_OK : CreateContext(*Device.Get());
            TComPtr<IDXGISurface> Surface;
            if (SUCCEEDED(Result))
            {
                Result = Texture->QueryInterface(IID_PPV_ARGS(&Surface));
            }
            TComPtr<ID2D1Bitmap1> Bitmap;
            if (SUCCEEDED(Result))
            {
                const D2D1_BITMAP_PROPERTIES1 Properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f, 96.0f);
                Result = DeviceContext->CreateBitmapFromDxgiSurface(Surface.Get(), &Properties, &Bitmap);
            }
            if (FAILED(Result))
            {
                if (!bErrorLogged)
                {
                    bErrorLogged = true;
                    FARO_LOG(LogRenderer, Error, "La interfaz de juego no se puede dibujar: Direct2D falló (código {:#010x}).",
                             static_cast<uint32>(Result));
                }
                Release();
                return false;
            }
            DeviceContext->SetTarget(Bitmap.Get()); // lo retiene él, hasta el siguiente
            Target = DeviceContext;
            TargetTexture = Texture;
            return true;
        }

        bool PrepareWindow(HWND Window)
        {
            RECT Client = {};
            GetClientRect(Window, &Client);
            const D2D1_SIZE_U Size{static_cast<UINT32>(Client.right), static_cast<UINT32>(Client.bottom)};
            if (WindowTarget != nullptr)
            {
                const D2D1_SIZE_U Current = WindowTarget->GetPixelSize();
                return (Current.width == Size.width && Current.height == Size.height) || SUCCEEDED(WindowTarget->Resize(Size));
            }
            Release();
            // 96 PPP fijos: aquí una unidad es un píxel, como en el juego.
            const D2D1_RENDER_TARGET_PROPERTIES Properties =
                D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), 96.0f, 96.0f);
            const D2D1_STROKE_STYLE_PROPERTIES Stroke = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                                                                    D2D1_LINE_JOIN_MITER, 10.0f, D2D1_DASH_STYLE_DASH);
            if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, Factory.ReleaseAndGetAddressOf())) ||
                FAILED(Factory->CreateHwndRenderTarget(Properties, D2D1::HwndRenderTargetProperties(Window, Size), &WindowTarget)) ||
                FAILED(WindowTarget->CreateSolidColorBrush(D2D1::ColorF(0), &Brush)) || FAILED(Factory->CreateStrokeStyle(Stroke, nullptr, 0, &Dashes)))
            {
                Release();
                return false;
            }
            Target = WindowTarget;
            return true;
        }

        bool Draw(const FUIDrawList& List, const FColor* Background)
        {
            Target->BeginDraw();
            if (Background != nullptr)
            {
                Target->Clear(ToD2D(*Background));
            }
            int32 ClipDepth = 0;
            for (const FUIDrawCommand& Command : List.GetCommands())
            {
                Execute(Command, ClipDepth);
            }
            for (; ClipDepth > 0; --ClipDepth)
            {
                Target->PopAxisAlignedClip(); // un recorte sin cerrar haría fallar EndDraw
            }
            if (FAILED(Target->EndDraw()))
            {
                Release(); // casi siempre, dispositivo perdido: el siguiente fotograma lo rehace
                return false;
            }
            return true;
        }

        // bKeepContext: solo suelta lo que depende de la textura. Si el dispositivo se pierde o se cierra, hay que soltarlo todo.
        void Release(bool bKeepContext = false) noexcept
        {
            TargetTexture = nullptr;
            if (DeviceContext != nullptr)
            {
                DeviceContext->SetTarget(nullptr);
            }
            if (bKeepContext)
            {
                return;
            }
            WindowTarget.Reset();
            Images.clear();
            Dashes.Reset();
            Brush.Reset();
            Target.Reset();
            DeviceContext.Reset();
            Factory.Reset(); // Direct2D guarda en ella su propio dispositivo sobre el de Direct3D
            FactoryDevice = nullptr;
        }

        ID2D1Bitmap* GetBitmap(const std::shared_ptr<const FTextureData>& Image)
        {
            if (Image == nullptr || !Image->IsValid() || Image->Format != ETextureFormat::RGBA8)
            {
                return nullptr;
            }
            if (const auto Found = Images.find(Image.get()); Found != Images.end())
            {
                return Found->second.Bitmap.Get();
            }
            // Las que ya solo guarda la caché no las usa nadie.
            std::erase_if(Images, [](const auto& Entry) { return Entry.second.Source.use_count() == 1; });
            // Direct2D quiere BGRA con el color ya multiplicado por el alfa.
            const uint32 Width = Image->GetWidth();
            const uint32 Height = Image->GetHeight();
            const uint8* const Source = Image->Mips[0].Bytes.data();
            std::vector<uint8> Pixels(static_cast<size_t>(Width) * Height * 4);
            for (size_t Index = 0; Index < Pixels.size(); Index += 4)
            {
                const uint32 Alpha = Source[Index + 3];
                Pixels[Index] = static_cast<uint8>(Source[Index + 2] * Alpha / 255);
                Pixels[Index + 1] = static_cast<uint8>(Source[Index + 1] * Alpha / 255);
                Pixels[Index + 2] = static_cast<uint8>(Source[Index] * Alpha / 255);
                Pixels[Index + 3] = static_cast<uint8>(Alpha);
            }
            FCachedImage Cached;
            Cached.Source = Image;
            Target->CreateBitmap(D2D1::SizeU(Width, Height), Pixels.data(), Width * 4,
                                 D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)),
                                 &Cached.Bitmap);
            return Images.emplace(Image.get(), std::move(Cached)).first->second.Bitmap.Get();
        }

        void Execute(const FUIDrawCommand& Command, int32& ClipDepth)
        {
            Brush->SetColor(ToD2D(Command.Color));
            switch (Command.Type)
            {
            case EUIDrawType::FillRect:
                Target->FillRoundedRectangle(D2D1::RoundedRect(ToD2D(Command.Rect), Command.Radius, Command.Radius), Brush.Get());
                break;
            case EUIDrawType::StrokeRect:
            {
                const FUIRect Inner = Command.Rect.Inflate(-Command.Thickness * 0.5f);
                if (!Inner.IsEmpty())
                {
                    Target->DrawRoundedRectangle(D2D1::RoundedRect(ToD2D(Inner), Command.Radius, Command.Radius), Brush.Get(),
                                                 Command.Thickness, Command.bDashed ? Dashes.Get() : nullptr);
                }
                break;
            }
            case EUIDrawType::Line:
                Target->DrawLine(D2D1::Point2F(Command.Rect.X, Command.Rect.Y), D2D1::Point2F(Command.Rect.Right(), Command.Rect.Bottom()),
                                 Brush.Get(), Command.Thickness);
                break;
            case EUIDrawType::Text:
                if (IDWriteTextLayout* const Layout = GetLayout(Command.Text.View(), Command.TextStyle, Command.Rect.Width))
                {
                    // La alineación no cambia el tamaño: se fija aquí y el diseño sirve para medir y dibujar.
                    Layout->SetTextAlignment(Command.Align == EUITextAlign::Center  ? DWRITE_TEXT_ALIGNMENT_CENTER
                                             : Command.Align == EUITextAlign::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                                                    : DWRITE_TEXT_ALIGNMENT_LEADING);
                    DWRITE_TEXT_METRICS Metrics = {};
                    Layout->GetMetrics(&Metrics);
                    const float Top = Command.Rect.Y + std::max(0.0f, (Command.Rect.Height - Metrics.height) * 0.5f);
                    // En píxeles enteros la letra queda más nítida.
                    Target->DrawTextLayout(D2D1::Point2F(std::round(Command.Rect.X), std::round(Top)), Layout, Brush.Get());
                }
                break;
            case EUIDrawType::Image:
                if (ID2D1Bitmap* const Bitmap = GetBitmap(Command.Image))
                {
                    Target->DrawBitmap(Bitmap, ToD2D(Command.Rect));
                }
                break;
            case EUIDrawType::PushClip:
                Target->PushAxisAlignedClip(ToD2D(Command.Rect), D2D1_ANTIALIAS_MODE_ALIASED);
                ++ClipDepth;
                break;
            case EUIDrawType::PopClip:
                if (ClipDepth > 0)
                {
                    Target->PopAxisAlignedClip();
                    --ClipDepth;
                }
                break;
            }
        }
    };

    FUIRenderer::FUIRenderer() : Impl(std::make_unique<FImpl>()) {}
    FUIRenderer::~FUIRenderer() = default;

    FVector2 FUIRenderer::MeasureText(std::string_view Text, const FUITextStyle& Style, float MaxWidth)
    {
        IDWriteTextLayout* const Layout = Impl->GetLayout(Text, Style, MaxWidth);
        DWRITE_TEXT_METRICS Metrics = {};
        if (Layout == nullptr || FAILED(Layout->GetMetrics(&Metrics)))
        {
            return FVector2();
        }
        // Un píxel de más: al dibujar con el ancho medido, un redondeo no debe partir la última palabra.
        return FVector2(std::ceil(Metrics.widthIncludingTrailingWhitespace) + 1.0f, std::ceil(Metrics.height));
    }

    bool FUIRenderer::Render(const FRenderTarget& Target, const FUIDrawList& List)
    {
        FARO_PROFILE_SCOPE(EProfileTrack::UI);
        if (List.IsEmpty())
        {
            return true;
        }
        if (!Impl->PrepareTarget(Target.GetTexture()))
        {
            return false;
        }
        return Impl->Draw(List, nullptr);
    }

    bool FUIRenderer::RenderToWindow(void* Window, const FUIDrawList& List, FColor Background)
    {
        if (!Impl->PrepareWindow(static_cast<HWND>(Window)))
        {
            return false;
        }
        return Impl->Draw(List, &Background);
    }

    void FUIRenderer::ReleaseTarget(bool bSameDevice) noexcept
    {
        Impl->Release(bSameDevice);
    }
}
