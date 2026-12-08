// RuntimeMain.cpp — punto de entrada del ejecutable que lanza un juego empaquetado.
//
// Etapa 02A: todavía no hay juego ni Renderer. El Runtime abre la ventana del motor, ejecuta
// el bucle principal y dibuja con GDI un panel de estado que demuestra que la plataforma
// reacciona en vivo a:
//  - el alto contraste (colores del sistema en lugar de los propios),
//  - el DPI del monitor y el tamaño de texto del sistema (la letra se reescala),
//  - "reducir animaciones" (la barra de actividad deja de moverse).
// F11, Alt+Intro o el menú de sistema (Alt+Espacio) alternan la pantalla completa.
// Los cambios se anuncian al lector de pantalla (notificaciones UIA), se escriben en la consola
// y se resumen en el título. El texto del panel es la descripción UIA de la ventana (NVDA+Tab).
//
// Etapa 02B: demostración de la entrada (InputDemo.h). Las acciones activas se muestran en el
// título y en el panel, y se escriben en la consola; el remapeo se guarda y sobrevive al reinicio.
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "EngineLoop.h"
#include "InputDemo.h"
#include "FaroBuild.h"
#include "Log.h"
#include "Paths.h"
#include "String/TextLocalization.h"
#include "SystemSettings.h"
#include "AccessibleWindowRoot.h"
#include "Window.h"

using namespace Faro;

FARO_DEFINE_LOG_CATEGORY(LogRuntime, Log);

namespace
{
    // Panel de estado provisional dibujado con GDI (lo sustituirá el Renderer en la etapa 03).
    class FStatusPanel
    {
    public:
        FStatusPanel(FWindow& InWindow, FEngineLoop& InLoop, const FInputDemo& InInput)
            : Window(InWindow), Loop(InLoop), Input(InInput)
        {
        }
        ~FStatusPanel()
        {
            if (Font != nullptr)
            {
                DeleteObject(Font);
            }
        }

        FStatusPanel(const FStatusPanel&) = delete;
        FStatusPanel& operator=(const FStatusPanel&) = delete;

        // La fuente depende del DPI y del tamaño de texto: se recrea cuando cambian.
        void InvalidateFont()
        {
            if (Font != nullptr)
            {
                DeleteObject(Font);
                Font = nullptr;
            }
        }

        void FixedTick(double Step)
        {
            PreviousPhase = Phase;
            // Con "reducir animaciones" la barra queda quieta: el estado se sigue mostrando como texto.
            if (!FSystemSettings::Get().ShouldReduceMotion())
            {
                Phase = std::fmod(Phase + Step * 0.5, 1.0);
                if (Phase < PreviousPhase)
                {
                    PreviousPhase -= 1.0; // continuidad al dar la vuelta, para interpolar bien
                }
            }
        }

        void Render(double Alpha)
        {
            HWND Hwnd = static_cast<HWND>(Window.GetNativeHandle());
            if (Hwnd == nullptr)
            {
                return;
            }
            const int32 Width = Window.GetClientWidth();
            const int32 Height = Window.GetClientHeight();
            if (Width <= 0 || Height <= 0)
            {
                return;
            }

            // Doble búfer: se dibuja en memoria y se copia de una vez, sin parpadeo.
            HDC WindowDc = GetDC(Hwnd);
            HDC Dc = CreateCompatibleDC(WindowDc);
            HBITMAP Bitmap = CreateCompatibleBitmap(WindowDc, Width, Height);
            HGDIOBJ OldBitmap = SelectObject(Dc, Bitmap);

            const FSystemAccessibilitySettings& Settings = FSystemSettings::Get().GetAccessibility();
            // En alto contraste se usan SOLO los colores que el usuario eligió en el sistema.
            const COLORREF Background = Settings.bHighContrast ? GetSysColor(COLOR_WINDOW) : RGB(24, 28, 36);
            const COLORREF Foreground = Settings.bHighContrast ? GetSysColor(COLOR_WINDOWTEXT) : RGB(232, 234, 240);
            const COLORREF Accent = Settings.bHighContrast ? GetSysColor(COLOR_HIGHLIGHT) : RGB(255, 196, 64);

            RECT Client{0, 0, Width, Height};
            HBRUSH BackgroundBrush = CreateSolidBrush(Background);
            FillRect(Dc, &Client, BackgroundBrush);
            DeleteObject(BackgroundBrush);

            EnsureFont();
            HGDIOBJ OldFont = SelectObject(Dc, Font);
            SetBkMode(Dc, TRANSPARENT);
            SetTextColor(Dc, Foreground);

            const float Scale = Window.GetDpiScale();
            const int32 Margin = static_cast<int32>(24.0f * Scale);
            const std::wstring Text = BuildStatusText(Settings).ToWide();
            RECT TextRect{Margin, Margin, Width - Margin, Height - Margin};
            DrawTextW(Dc, Text.c_str(), static_cast<int>(Text.size()), &TextRect, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);

            // Barra de actividad: un bloque que recorre el borde inferior. Además del color, tiene
            // forma y movimiento propios, y su estado ("quieta") también se dice en el texto.
            const int32 BarHeight = static_cast<int32>(8.0f * Scale);
            const int32 BarWidth = std::max(BarHeight, Width / 6);
            const double Interpolated = PreviousPhase + (Phase - PreviousPhase) * Alpha;
            const int32 BarX = static_cast<int32>((Width - BarWidth) * (Interpolated < 0.0 ? Interpolated + 1.0 : Interpolated));
            RECT Bar{BarX, Height - Margin - BarHeight, BarX + BarWidth, Height - Margin};
            HBRUSH AccentBrush = CreateSolidBrush(Accent);
            FillRect(Dc, &Bar, AccentBrush);
            DeleteObject(AccentBrush);

            BitBlt(WindowDc, 0, 0, Width, Height, Dc, 0, 0, SRCCOPY);

            SelectObject(Dc, OldFont);
            SelectObject(Dc, OldBitmap);
            DeleteObject(Bitmap);
            DeleteDC(Dc);
            ReleaseDC(Hwnd, WindowDc);
        }

    private:
        void EnsureFont()
        {
            if (Font != nullptr)
            {
                return;
            }
            // 12 puntos base, escalados por el DPI del monitor y por el tamaño de texto del sistema.
            const float Points = 12.0f * FSystemSettings::Get().GetTextScale();
            const int32 PixelHeight = -static_cast<int32>(std::lround(Points * static_cast<float>(Window.GetDpi()) / 72.0f));
            Font = CreateFontW(PixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                               CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        }

    public:
        // Mismo texto en pantalla y en la descripción UIA: lo que se ve es lo que se oye.
        // Lo más importante va primero, por si la ventana es tan pequeña que se recorta el final.
        // La descripción UIA no lleva los FPS: cambiarían cada segundo y el lector de pantalla
        // recibiría un cambio de descripción continuo sin información útil.
        FString BuildStatusText(const FSystemAccessibilitySettings& Settings, bool bIncludeFps = true) const
        {
            const FString Fps = bIncludeFps ? FString::Printf("Fotogramas por segundo: {:.0f}.\n", Loop.GetAverageFps()) : FString();
            return FString::Printf(
                "Faro Runtime ({})\n"
                "Sistema: {}\n"
                "Barra de actividad: {}.\n"
                "Ventana: {} por {} píxeles, {} PPP ({} %){}.\n"
                "{}\n"
                "{}\n\n"
                "F11 o Alt+Intro: pantalla completa. Alt+Espacio: menú de la ventana.",
                FARO_CONFIG_NAME, FSystemSettings::Describe(Settings),
                Settings.bReduceMotion ? "quieta (animaciones reducidas)" : "en movimiento", Window.GetClientWidth(),
                Window.GetClientHeight(), Window.GetDpi(), static_cast<int32>(Window.GetDpiScale() * 100.0f + 0.5f),
                Window.IsFullscreen() ? ", pantalla completa" : "", Fps, Input.BuildStatusText());
        }

    private:

        FWindow& Window;
        FEngineLoop& Loop;
        const FInputDemo& Input;
        HFONT Font = nullptr;
        double Phase = 0.0;
        double PreviousPhase = 0.0;
    };

    int32 ToPercent(float Scale)
    {
        return static_cast<int32>(Scale * 100.0f + 0.5f);
    }

    // El título resume el estado: los lectores de pantalla lo leen al enfocar la ventana (NVDA+T).
    // Sin raya larga: algunos lectores la leen en voz alta ("guion largo").
    // La acción activa va primero: es lo que cambia y lo que interesa oír.
    void UpdateTitle(FWindow& Window, AccessibilityKit::FAccessibleWindowRoot& Accessible, const FInputDemo& Input)
    {
        const FSystemAccessibilitySettings& Settings = FSystemSettings::Get().GetAccessibility();
        const FString Title = FString::Printf("Faro Runtime: acción {}; escala {} %, texto {} %{}{}{}", Input.DescribeActiveActions(),
                                              ToPercent(Window.GetDpiScale()),
                                              ToPercent(Settings.TextScale), Settings.bHighContrast ? ", alto contraste" : "",
                                              Settings.bReduceMotion ? ", animaciones reducidas" : "",
                                              Window.IsFullscreen() ? ", pantalla completa" : "");
        Window.SetTitle(Title);
        Accessible.SetName(Title);
    }
}

int main()
{
    // La consola usa UTF-8 para que las tildes se muestren (y se lean) correctamente.
    SetConsoleOutputCP(CP_UTF8);
    FConsoleLogSink ConsoleSink;
    FLog::AddSink(ConsoleSink);

    FTextLocalization::LoadCulturesFromDirectory(FPaths::FindEngineContentDir() / L"Localization");

    FWindow Window;
    FWindowDesc Desc;
    Desc.Title = "Faro Runtime";
    if (!Window.Create(Desc))
    {
        FLog::RemoveSink(ConsoleSink);
        return 1;
    }

    FFrameTimerSettings TimerSettings;
    TimerSettings.TargetFps = 60.0; // sin Renderer no hay sincronía vertical: se limita a mano
    FEngineLoop Loop(TimerSettings);
    Loop.SetWindow(&Window);

    FInputDemo Input;
    FStatusPanel Panel(Window, Loop, Input);
    AccessibilityKit::FAccessibleWindowRoot Accessible(Window.GetNativeHandle());
    Window.SetMessageHook([&Accessible](uint32 Message, uintptr_t WParam, intptr_t LParam, intptr_t& OutResult) {
        return Accessible.HandleMessage(Message, WParam, LParam, OutResult);
    });
    auto RefreshDescription = [&] { Accessible.SetDescription(Panel.BuildStatusText(FSystemSettings::Get().GetAccessibility(), false)); };
    // Los mensajes de la entrada (remapeo, mandos, opciones) se anuncian con prioridad "lo más
    // reciente": si llegan dos seguidos, el lector dice solo el último y no se acumulan.
    if (!Input.Initialize(Window, [&](const FString& Message) {
            RefreshDescription();
            Accessible.Announce(Message, AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Entrada");
        }))
    {
        FARO_LOG(LogRuntime, Error, "La entrada no se pudo iniciar: solo funcionarán los atajos de la ventana.");
    }
    Input.OnActiveActionsChanged.Add([&] {
        UpdateTitle(Window, Accessible, Input);
        RefreshDescription();
        FARO_LOG(LogRuntime, Log, "Acción activa: {}.", Input.DescribeActiveActions());
    });
    // La entrada se lee al principio del fotograma, antes de la lógica del juego.
    Loop.OnPreTick.Add([&Input](double) { Input.Tick(); });
    UpdateTitle(Window, Accessible, Input);
    RefreshDescription();
    FARO_LOG(LogRuntime, Log, "Preferencias del sistema al arrancar: {}",
             FSystemSettings::Describe(FSystemSettings::Get().GetAccessibility()));

    Loop.OnFixedTick.Add([&Panel](double Step) { Panel.FixedTick(Step); });
    Loop.OnRender.Add([&Panel](double Alpha) { Panel.Render(Alpha); });
    // Durante el arrastre del borde el bucle está detenido (bucle modal de Windows): WM_PAINT
    // permite seguir dibujando.
    Window.OnPaint.Add([&Panel] { Panel.Render(1.0); });
    // La descripción solo se actualiza cuando cambia algo de lo que dice (tamaño, escala,
    // preferencias, acciones o ajustes de entrada), nunca por tiempo.
    Window.OnResized.Add([&](int32, int32) { RefreshDescription(); });

    // Cada cambio relevante se anuncia una sola vez, con una frase completa.
    Window.OnDpiChanged.Add([&](uint32 Dpi) {
        Panel.InvalidateFont();
        UpdateTitle(Window, Accessible, Input);
        RefreshDescription();
        Accessible.Announce(FString::Printf("Escala de la ventana: {} % ({} PPP).", ToPercent(Window.GetDpiScale()), Dpi),
                            AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Escala");
    });
    Window.OnFullscreenChanged.Add([&](bool bFullscreen) {
        UpdateTitle(Window, Accessible, Input);
        RefreshDescription();
        Accessible.Announce(bFullscreen ? "Pantalla completa activada." : "Pantalla completa desactivada.",
                            AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.PantallaCompleta");
    });
    const FDelegateHandle SettingsHandle = FSystemSettings::Get().OnChanged.Add(
        [&](const FSystemAccessibilitySettings&, const FSystemAccessibilitySettings& New) {
            Panel.InvalidateFont();
            UpdateTitle(Window, Accessible, Input);
            RefreshDescription();
            Accessible.Announce(FString::Printf("Preferencias del sistema: {}", FSystemSettings::Describe(New)),
                                AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Sistema");
        });

    const uint64 Frames = Loop.Run();
    FARO_LOG(LogRuntime, Log, "Runtime cerrado tras {} fotogramas.", Frames);

    FSystemSettings::Get().OnChanged.Remove(SettingsHandle);
    Input.Shutdown();
    Window.SetMessageHook(nullptr);
    FLog::RemoveSink(ConsoleSink);
    return 0;
}
