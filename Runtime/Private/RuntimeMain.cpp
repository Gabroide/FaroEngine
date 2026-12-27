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
//
// Etapa 04A: la parte superior de la ventana es una ventana hija con la escena de demostración
// dibujada con Direct3D 11 (FSceneViewport). El panel de estado queda como franja GDI inferior.
// Etapa 04B: esa ventana muestra la malla de muestra (Content/Meshes/Muestra.gltf) si carga.
// Etapa 05C: la escena es un nivel de prueba con un personaje en tercera persona (GameDemo.h),
// controlado con teclado, ratón o mando. F5 pausa el juego; F7 lee el estado del personaje.
// Etapa 08B: con --contenido <carpeta> lee los assets cocinados por el editor y pone una de sus mallas en
// las balizas: la de --malla </Game/Ruta> o, si no se dice, la primera.
// Etapa 10: balizas que suenan, música y volúmenes con F9, + y − (VolumeControl.h). Con --contenido,
// --musica </Game/Ruta> pone de fondo un sonido o un Sound Cue cocinado.
//
// Etapa 14A: --proyecto <archivo.faroproject> juega ese proyecto en lugar del nivel de prueba (ProjectRuntime.h).
// Etapa 14C: junto a una carpeta Juego (un juego empaquetado, ProjectPackager.h) lo abre sin argumentos.
// Etapa 13B: con --contenido, --animacion </Game/Ruta> mueve al personaje con una máquina de estados hecha en
// el panel Animación del editor.
// Etapa 13C: con --contenido, --efecto </Game/Ruta> cambia el fuego del brasero por un efecto hecho en el panel
// Efectos del editor.
// Etapa 13D: --cinematica muestra enseña una cinemática de ejemplo; con --contenido, --cinematica </Game/Ruta> reproduce una
// hecha en el Secuenciador, con los actores de este nivel que se llamen como los suyos.
// Etapa 12A: Escape o Start abren un menú hecho con los widgets del motor (MenuDemo.h), que pausa el juego.
// Mientras está abierto, la escena ocupa toda la ventana y la franja de estado no se dibuja.
// Etapa 12B: el menú está en el árbol UI Automation de la ventana, y un narrador integrado (GameSpeech.h) lee en voz
// alta cuando no hay lector de pantalla. F6 cambia cuándo habla y Ctrl lo calla.
#include <windows.h>

#include <memory>

#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

#include "Assets/AssetCooker.h"
#include "Assets/AssetMesh.h"
#include "Assets/SoundLibrary.h"
#include "Components/AnimationComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/SequenceComponent.h"
#include "AudioEngine.h"
#include "EngineLoop.h"
#include "GameDemo.h"
#include "AutoSession.h"
#include "ProjectRuntime.h"
#include "InputDemo.h"
#include "GameSpeech.h"
#include "MenuDemo.h"
#include "FaroBuild.h"
#include "FileSystem/VirtualFileSystem.h"
#include "Log.h"
#include "Paths.h"
#include "Profiler.h"
#include "Project/ProjectPackager.h"
#include "String/TextLocalization.h"
#include "SystemSettings.h"
#include "AccessibleControls.h"
#include "Announcer.h"
#include "AccessibleElements.h"
#include "SceneViewport.h"
#include "VolumeControl.h"
#include "Window.h"

using namespace Faro;

FARO_DEFINE_LOG_CATEGORY(LogRuntime, Log);

namespace
{
    // Franja de estado dibujada con GDI bajo la escena 3D (el texto pasará a DirectWrite más adelante).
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
            if (!FSystemSettings::Get().ShouldReduceMotion() && !bPaused)
            {
                Phase = std::fmod(Phase + Step * 0.5, 1.0);
                if (Phase < PreviousPhase)
                {
                    PreviousPhase -= 1.0; // continuidad al dar la vuelta, para interpolar bien
                }
            }
        }

        // La ventana hija donde Direct3D dibuja la escena; el panel la coloca encima de la franja.
        // Pausa propia (F5), además de "reducir animaciones": todo lo que se mueve se puede parar.
        void SetPaused(bool bInPaused) noexcept { bPaused = bInPaused; }
        [[nodiscard]] bool IsPaused() const noexcept { return bPaused; }

        // Nivel de prueba (05C): si está, la escena lo describe y su estado entra en el texto.
        void SetGame(const FRuntimeGame* InGame) noexcept { Game = InGame; }
        [[nodiscard]] bool HasGame() const noexcept { return Game != nullptr; }
        void SetMenuOpen(bool bInMenuOpen) noexcept { bMenuOpen = bInMenuOpen; }
        // ¿Cae en la franja de estado? Con el menú abierto no hay franja.
        [[nodiscard]] bool IsInBand(int32 Y) const noexcept { return !bMenuOpen && LastBandTop >= 0 && Y >= LastBandTop; }
        // Lo último dicho de los volúmenes: también tiene que verse.
        void SetVolumeText(const FString& Text) { VolumeText = Text; }
        // Anuncio del juego o del narrador, a la vista hasta que pase otra cosa. Sin límite de tiempo: cada cual lee a su ritmo.
        void SetNotice(const FString& Text) { NoticeText = Text; }
        // Por qué no se puede jugar. No se borra, y también lo lleva la descripción UIA.
        void SetProblem(const FString& Text) { ProblemText = Text; }

        void SetSceneWindow(HWND InSceneWindow, bool bInSceneAvailable, bool bInShowingMesh)
        {
            SceneWindow = InSceneWindow;
            bSceneAvailable = bInSceneAvailable;
            bShowingMesh = bInShowingMesh;
        }

        // Dibuja con GDI la franja de estado (abajo) y deja el resto de la ventana a la escena 3D.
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

            // El menú necesita la ventana entera, sobre todo con texto grande.
            if (bMenuOpen && SceneWindow != nullptr)
            {
                PlaceScene(Width, Height);
                return;
            }

            const FSystemAccessibilitySettings& Settings = FSystemSettings::Get().GetAccessibility();
            // En alto contraste se usan SOLO los colores que el usuario eligió en el sistema.
            const COLORREF Background = Settings.bHighContrast ? GetSysColor(COLOR_WINDOW) : RGB(24, 28, 36);
            const COLORREF Foreground = Settings.bHighContrast ? GetSysColor(COLOR_WINDOWTEXT) : RGB(232, 234, 240);
            const COLORREF Accent = Settings.bHighContrast ? GetSysColor(COLOR_HIGHLIGHT) : RGB(255, 196, 64);

            EnsureFont();
            const float Scale = Window.GetDpiScale();
            const int32 Margin = static_cast<int32>(16.0f * Scale);
            const int32 BarHeight = static_cast<int32>(8.0f * Scale);
            const std::wstring Text = BuildStatusText(Settings).ToWide();

            // La franja mide lo que ocupa el texto con el ancho disponible (crece con el tamaño de
            // texto del sistema), pero nunca más de dos tercios de la ventana: la escena siempre se ve.
            HDC WindowDc = GetDC(Hwnd);
            HGDIOBJ MeasureFont = SelectObject(WindowDc, Font);
            RECT Measure{0, 0, std::max(1, Width - 2 * Margin), 0};
            DrawTextW(WindowDc, Text.c_str(), static_cast<int>(Text.size()), &Measure, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
            SelectObject(WindowDc, MeasureFont);
            const int32 BandHeight = std::min(static_cast<int32>(Measure.bottom) + 3 * Margin + BarHeight, Height * 2 / 3);
            const int32 BandTop = Height - BandHeight;
            PlaceScene(Width, BandTop);

            // Doble búfer: se dibuja en memoria y se copia de una vez, sin parpadeo.
            HDC Dc = CreateCompatibleDC(WindowDc);
            HBITMAP Bitmap = CreateCompatibleBitmap(WindowDc, Width, BandHeight);
            HGDIOBJ OldBitmap = SelectObject(Dc, Bitmap);

            RECT Band{0, 0, Width, BandHeight};
            HBRUSH BackgroundBrush = CreateSolidBrush(Background);
            FillRect(Dc, &Band, BackgroundBrush);
            DeleteObject(BackgroundBrush);
            // Línea separadora entre escena y franja: forma, no solo cambio de color.
            RECT Separator{0, 0, Width, std::max(1, static_cast<int32>(Scale))};
            HBRUSH ForegroundBrush = CreateSolidBrush(Foreground);
            FillRect(Dc, &Separator, ForegroundBrush);
            DeleteObject(ForegroundBrush);

            HGDIOBJ OldFont = SelectObject(Dc, Font);
            SetBkMode(Dc, TRANSPARENT);
            SetTextColor(Dc, Foreground);
            RECT TextRect{Margin, Margin, Width - Margin, BandHeight - Margin - BarHeight};
            DrawTextW(Dc, Text.c_str(), static_cast<int>(Text.size()), &TextRect, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL); // sin media línea al final

            // Barra de actividad: un bloque que recorre el borde inferior. Además del color, tiene
            // forma y movimiento propios, y su estado ("quieta") también se dice en el texto.
            const int32 BarWidth = std::max(BarHeight, Width / 6);
            const double Interpolated = PreviousPhase + (Phase - PreviousPhase) * Alpha;
            const int32 BarX = static_cast<int32>((Width - BarWidth) * (Interpolated < 0.0 ? Interpolated + 1.0 : Interpolated));
            RECT Bar{BarX, BandHeight - Margin / 2 - BarHeight, BarX + BarWidth, BandHeight - Margin / 2};
            HBRUSH AccentBrush = CreateSolidBrush(Accent);
            FillRect(Dc, &Bar, AccentBrush);
            DeleteObject(AccentBrush);

            BitBlt(WindowDc, 0, BandTop, Width, BandHeight, Dc, 0, 0, SRCCOPY);

            SelectObject(Dc, OldFont);
            SelectObject(Dc, OldBitmap);
            DeleteObject(Bitmap);
            DeleteDC(Dc);
            ReleaseDC(Hwnd, WindowDc);
        }

    private:
        void PlaceScene(int32 Width, int32 Height)
        {
            if (SceneWindow != nullptr && (Height != LastBandTop || Width != LastWidth))
            {
                LastBandTop = Height;
                LastWidth = Width;
                MoveWindow(SceneWindow, 0, 0, Width, Height, FALSE);
            }
        }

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
        // Lo que se ve es lo que se oye. La descripción UIA lleva además los datos técnicos, al final.
        // Lo más importante va primero, por si la ventana es tan pequeña que se recorta el final.
        // La descripción UIA no lleva los FPS: cambiarían cada segundo y el lector de pantalla
        // recibiría un cambio de descripción continuo sin información útil.
        FString BuildStatusText(const FSystemAccessibilitySettings& Settings, bool bIncludeFps = true) const
        {
            const FString Fps = bIncludeFps ? FString::Printf("Fotogramas por segundo: {:.0f}.\n", Loop.GetAverageFps()) : FString();
            const FString Scene =
                !bSceneAvailable ? FARO_TEXT("Runtime", "EscenaNoDisponible", "Escena 3D: no disponible, Direct3D 11 no arrancó.").ToString()
                : Game != nullptr && bShowingMesh
                    ? FString::Printf("{}{}\n{}",
                                      Game->DescribeScene(),
                                      bPaused ? FARO_TEXT("Runtime", "JuegoEnPausaSufijo", " Juego en pausa.").ToString() : FString(),
                                      Game->BuildStatusText(bIncludeFps))
                : bShowingMesh
                    ? (bPaused ? FARO_TEXT("Runtime", "MallaEnPausa", "Escena 3D: un faro con franjas rojas y blancas, en pausa.")
                               : Settings.bReduceMotion
                                   ? FARO_TEXT("Runtime", "MallaQuieta",
                                               "Escena 3D: un faro con franjas rojas y blancas, quieto (animaciones reducidas).")
                                   : FARO_TEXT("Runtime", "MallaGirando", "Escena 3D: un faro con franjas rojas y blancas, girando despacio."))
                          .ToString()
                : bPaused        ? FARO_TEXT("Runtime", "EscenaEnPausa", "Escena 3D: un triángulo y un cubo con cuadros, en pausa.").ToString()
                : Settings.bReduceMotion
                    ? FARO_TEXT("Runtime", "EscenaQuieta",
                                "Escena 3D: un triángulo y un cubo con cuadros, quietos (animaciones reducidas).")
                          .ToString()
                    : FARO_TEXT("Runtime", "EscenaGirando", "Escena 3D: un triángulo y un cubo con cuadros, girando.").ToString();
            // Solo en pantalla y lo primero, para que no se recorte: el lector ya lo ha oído como anuncio.
            const FString Last = bIncludeFps && Game != nullptr && !Game->GetLastMessage().IsEmpty()
                                     ? FormatText(FARO_TEXT("Runtime", "UltimoAviso", "Último aviso: {}"), Game->GetLastMessage()) + "\n"
                                     : FString();
            const FString Volume = bIncludeFps && !VolumeText.IsEmpty() ? VolumeText + "\n" : FString();
            const FString Menu =
                bMenuOpen ? FARO_TEXT("Runtime", "MenuAbierto", "Menú de pausa abierto. F7: leer el menú. Escape: cerrarlo.").ToString() + "\n" : FString();
            // Arriba, para que no se recorte: a pantalla completa es la única salida con el ratón. El lector ya oye Alt+Espacio.
            const FString Click = bIncludeFps && !bMenuOpen
                                      ? FARO_TEXT("Runtime", "FranjaClic", "Clic en esta franja: menú de la ventana, con todas las órdenes.").ToString() + "\n"
                                      : FString();
            const FString Notice = bIncludeFps && !NoticeText.IsEmpty() ? NoticeText + "\n" : FString();
            const FString Problem = !ProblemText.IsEmpty() ? ProblemText + "\n" : FString();
            const FString Help = "Escape: menú del juego. F11 o Alt+Intro: pantalla completa. F5: pausar o reanudar el juego y la animación. F6: cuándo habla el narrador integrado; Ctrl o LT lo callan. F7: leer el estado del personaje. F8: sonar. "
                                 "F9: elegir un volumen; más y menos lo cambian; Ctrl+F9 lo silencia. "
                                 "Alt+Espacio: menú de la ventana.";
            const FString State = Problem + Click + Notice + Menu + Volume + Last + Scene + "\n" + Input.BuildStatusText() + "\n\n" + Help;
            if (bIncludeFps)
            {
                // En pantalla, primero cómo va la partida. Con letra grande solo cabe el principio, y los datos técnicos
                // lo ocupaban: la escala y el contraste están en el título de la ventana.
                return State + "\n" + Fps;
            }
            return State + FString::Printf(
                "\nFaro Runtime ({})\n"
                "Sistema: {}\n"
                "Barra de actividad: {}.\n"
                "Ventana: {} por {} píxeles, {} PPP ({} %){}.",
                FARO_CONFIG_NAME, FSystemSettings::Describe(Settings),
                bPaused ? "en pausa" : Settings.bReduceMotion ? "quieta (animaciones reducidas)" : "en movimiento", Window.GetClientWidth(),
                Window.GetClientHeight(), Window.GetDpi(), static_cast<int32>(Window.GetDpiScale() * 100.0f + 0.5f),
                Window.IsFullscreen() ? ", pantalla completa" : "");
        }

    private:

        FWindow& Window;
        FEngineLoop& Loop;
        const FInputDemo& Input;
        const FRuntimeGame* Game = nullptr;
        FString VolumeText;
        FString NoticeText;
        FString ProblemText;
        HFONT Font = nullptr;
        HWND SceneWindow = nullptr;
        bool bSceneAvailable = false;
        bool bShowingMesh = false; // malla de muestra (04B) o, si no cargó, la escena de 04A
        bool bPaused = false;
        bool bMenuOpen = false;
        int32 LastBandTop = -1;
        int32 LastWidth = -1;
        double Phase = 0.0;
        double PreviousPhase = 0.0;
    };

    // Ventana hija de la escena 3D: transparente al ratón y al teclado (nunca toma el foco), así
    // la entrada sigue yendo a la ventana principal. Guarda su FSceneViewport en GWLP_USERDATA.
    constexpr wchar_t SceneClassName[] = L"FaroRuntimeScene";

    LRESULT CALLBACK SceneWindowProc(HWND SceneWindow, UINT Message, WPARAM WParam, LPARAM LParam)
    {
        auto* Viewport = reinterpret_cast<Renderer::FSceneViewport*>(GetWindowLongPtrW(SceneWindow, GWLP_USERDATA));
        switch (Message)
        {
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_ERASEBKGND:
            return 1; // la swap chain cubre toda la ventana: borrar con GDI solo daría parpadeo
        case WM_SIZE:
            if (Viewport != nullptr)
            {
                Viewport->Resize(LOWORD(LParam), HIWORD(LParam));
            }
            return 0;
        default:
            break;
        }
        return DefWindowProcW(SceneWindow, Message, WParam, LParam);
    }

    HWND CreateSceneWindow(HWND Parent)
    {
        WNDCLASSEXW Class = {};
        Class.cbSize = sizeof(Class);
        Class.lpfnWndProc = SceneWindowProc;
        Class.hInstance = GetModuleHandleW(nullptr);
        Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        Class.lpszClassName = SceneClassName;
        RegisterClassExW(&Class);
        return CreateWindowExW(0, SceneClassName, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, Parent, nullptr, GetModuleHandleW(nullptr),
                               nullptr);
    }

    // Mismos colores que la franja: en alto contraste, solo los del sistema.
    Renderer::FSceneStyle MakeSceneStyle(const FSystemAccessibilitySettings& Settings, EColorBlindMode ColorBlindMode)
    {
        auto ToLinear = [](COLORREF Color) {
            return FLinearColor(GetRValue(Color) / 255.0f, GetGValue(Color) / 255.0f, GetBValue(Color) / 255.0f, 1.0f);
        };
        // Luces, sombras, cielo y niebla con sus valores de serie (FSceneStyle).
        Renderer::FSceneStyle Style;
        // El filtro pasa también por la interfaz, y los colores de alto contraste no se tocan: los ha elegido el jugador.
        Style.ColorVision = Settings.bHighContrast ? Renderer::EColorVisionDeficiency::None : static_cast<Renderer::EColorVisionDeficiency>(ColorBlindMode);
        Style.ColorVisionFilter = Renderer::EColorVisionFilter::Correct;
        Style.bHighContrast = Settings.bHighContrast;
        Style.Background = ToLinear(Settings.bHighContrast ? GetSysColor(COLOR_WINDOW) : RGB(24, 28, 36));
        Style.Foreground = ToLinear(Settings.bHighContrast ? GetSysColor(COLOR_WINDOWTEXT) : RGB(232, 234, 240));
        return Style;
    }

    int32 ToPercent(float Scale)
    {
        return static_cast<int32>(Scale * 100.0f + 0.5f);
    }

    // El título resume el estado: los lectores de pantalla lo leen al enfocar la ventana (NVDA+T).
    // Sin raya larga: algunos lectores la leen en voz alta ("guion largo").
    // La acción activa va primero: es lo que cambia y lo que interesa oír.
    // Lo primero que dice el lector de la ventana: con un proyecto, el nombre del juego.
    FString WindowName = "Faro Runtime";

    void UpdateTitle(FWindow& Window, AccessibilityKit::FAccessibleElements& Accessible, const FInputDemo& Input)
    {
        const FSystemAccessibilitySettings& Settings = FSystemSettings::Get().GetAccessibility();
        const FString Title = FString::Printf("{}: acción {}; escala {} %, texto {} %{}{}{}", WindowName, Input.DescribeActiveActions(),
                                              ToPercent(Window.GetDpiScale()),
                                              ToPercent(Settings.TextScale), Settings.bHighContrast ? ", alto contraste" : "",
                                              Settings.bReduceMotion ? ", animaciones reducidas" : "",
                                              Window.IsFullscreen() ? ", pantalla completa" : "");
        Window.SetTitle(Title);
        Accessible.SetName(Title);
    }
}

namespace
{
    using namespace Faro;

    // El proyecto de --proyecto (14A); vacío si no se pidió.
    std::filesystem::path GetProjectArgument()
    {
        int Count = 0;
        LPWSTR* const Args = CommandLineToArgvW(GetCommandLineW(), &Count);
        std::filesystem::path Result;
        for (int Index = 1; Args != nullptr && Index + 1 < Count; ++Index)
        {
            if (lstrcmpiW(Args[Index], L"--proyecto") == 0)
            {
                Result = Args[Index + 1];
            }
        }
        LocalFree(Args);
        return Result;
    }

    // Mensaje propio, para abrirlo cuando el juego ya haya recibido que el botón se ha soltado.
    constexpr UINT WM_FARO_WINDOW_MENU = WM_APP + 0x60;

    // El menú de la ventana donde está el ratón: a pantalla completa no hay icono en el que hacer clic.
    void ShowWindowMenu(HWND Window)
    {
        POINT Cursor = {};
        GetCursorPos(&Cursor);
        const int Command = TrackPopupMenu(GetSystemMenu(Window, FALSE), TPM_RETURNCMD | TPM_RIGHTBUTTON, Cursor.x, Cursor.y, 0, Window, nullptr);
        if (Command != 0)
        {
            PostMessageW(Window, WM_SYSCOMMAND, static_cast<WPARAM>(Command), 0);
        }
    }

    // Un juego empaquetado puede estar en Archivos de programa o en un USB protegido: lo del jugador va a su perfil.
    void MountPlayerFolder(const std::filesystem::path& Project)
    {
        PWSTR Local = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &Local)))
        {
            FVirtualFileSystem::Get().Mount("/Saved", std::filesystem::path(Local) / L"Faro" / Project.stem());
        }
        CoTaskMemFree(Local);
    }

    // Pone en las balizas una malla cocinada. Devuelve qué ha pasado, para decirlo; vacío si no se pidió.
    FString UseCookedContent(Renderer::FMeshScene& Scene, FGameDemo& Game, bool& bOutSuccess)
    {
        std::filesystem::path Directory;
        FString MeshPath;
        FString MusicPath;
        FString AnimationPath;
        FString EffectPath;
        FString CinematicPath;
        int Count = 0;
        LPWSTR* const Args = CommandLineToArgvW(GetCommandLineW(), &Count);
        for (int Index = 1; Args != nullptr && Index + 1 < Count; ++Index)
        {
            if (lstrcmpiW(Args[Index], L"--contenido") == 0)
            {
                Directory = Args[++Index];
            }
            else if (lstrcmpiW(Args[Index], L"--malla") == 0)
            {
                MeshPath = FString::FromWide(Args[++Index]);
            }
            else if (lstrcmpiW(Args[Index], L"--animacion") == 0)
            {
                AnimationPath = FString::FromWide(Args[++Index]);
            }
            else if (lstrcmpiW(Args[Index], L"--efecto") == 0)
            {
                EffectPath = FString::FromWide(Args[++Index]);
            }
            else if (lstrcmpiW(Args[Index], L"--cinematica") == 0)
            {
                CinematicPath = FString::FromWide(Args[++Index]);
            }
            else if (lstrcmpiW(Args[Index], L"--musica") == 0)
            {
                MusicPath = FString::FromWide(Args[++Index]);
            }
        }
        LocalFree(Args);
        bOutSuccess = false;
        const bool bSample = CinematicPath == "muestra";
        if (bSample && Game.PlayCinematic(nullptr) && Directory.empty())
        {
            bOutSuccess = true;
            return FARO_TEXT("Runtime", "CinematicaEjemplo", "Empieza una cinemática de ejemplo. La acción Saltar la omite.").ToString();
        }
        if (Directory.empty())
        {
            return CinematicPath.IsEmpty() ? FString() : FARO_TEXT("Runtime", "CinematicaSinContenido", "Para ver esa cinemática hace falta también --contenido.").ToString();
        }
        // Los sonidos se cargan cuando hacen falta: el contenido tiene que seguir abierto toda la partida.
        static FCookedAssets Assets;
        FString Error;
        if (!Assets.Open(Directory, Error))
        {
            return FormatText(FARO_TEXT("Runtime", "CocinadoFallo", "No se ha podido abrir el contenido cocinado. {}"), Error);
        }
        const FAssetLoader Loader = [](const FGuid& Id, FAsset& Out, FString& OutError) { return Assets.Load(Id, Out, OutError); };
        FSoundLibrary::Get().SetSource(
            [](std::string_view Path)
            {
                const FCookedAssets::FEntry* const Found = Assets.FindByPath(Path);
                return Found != nullptr ? Found->Id : FGuid();
            },
            Loader);
        if (!MusicPath.IsEmpty() && !Game.SetMusic(MusicPath))
        {
            return FormatText(FARO_TEXT("Runtime", "CocinadoSinMusica", "El contenido cocinado no tiene el sonido {}, o no se puede leer."), MusicPath);
        }
        const auto LoadMachine = [Loader](const FString& Path, FString& OutError) -> std::shared_ptr<const FAnimStateMachine>
        {
            const FCookedAssets::FEntry* const Found = Assets.FindByPath(Path.View());
            return LoadAnimStateMachine(Found != nullptr ? Found->Id : FGuid(), Loader, OutError);
        };
        UAnimationComponent::SetLoader(LoadMachine);
        if (!AnimationPath.IsEmpty())
        {
            std::shared_ptr<const FAnimStateMachine> Machine = LoadMachine(AnimationPath, Error);
            if (Machine == nullptr || !Game.SetStateMachine(std::move(Machine), Error))
            {
                return FormatText(FARO_TEXT("Runtime", "CocinadoSinAnimacion", "La máquina de estados {} no se puede usar. {}"), AnimationPath, Error);
            }
        }
        const auto LoadEffect = [Loader](const FString& Path, FString& OutError)
        {
            const FCookedAssets::FEntry* const Found = Assets.FindByPath(Path.View());
            return LoadParticleSystem(Found != nullptr ? Found->Id : FGuid(), Loader, OutError);
        };
        UParticleSystemComponent::SetLoader(LoadEffect);
        if (!EffectPath.IsEmpty())
        {
            std::shared_ptr<const FParticleSystem> Effect = LoadEffect(EffectPath, Error);
            if (Effect == nullptr || !Game.SetEffect(std::move(Effect)))
            {
                return FormatText(FARO_TEXT("Runtime", "CocinadoSinEfecto", "El efecto {} no se puede usar. {}"), EffectPath, Error);
            }
        }
        const auto LoadSequence = [Loader](const FString& Path, FString& OutError)
        {
            const FCookedAssets::FEntry* const Found = Assets.FindByPath(Path.View());
            return LoadLevelSequence(Found != nullptr ? Found->Id : FGuid(), Loader, OutError);
        };
        USequenceComponent::SetLoader(LoadSequence);
        if (!CinematicPath.IsEmpty() && !bSample)
        {
            std::shared_ptr<const FLevelSequence> Sequence = LoadSequence(CinematicPath, Error);
            if (Sequence == nullptr || !Game.PlayCinematic(std::move(Sequence)))
            {
                return FormatText(FARO_TEXT("Runtime", "CocinadoSinCinematica", "La cinemática {} no se puede usar. {}"), CinematicPath, Error);
            }
        }
        const FCookedAssets::FEntry* Entry = MeshPath.IsEmpty() ? nullptr : Assets.FindByPath(MeshPath.View());
        if (MeshPath.IsEmpty())
        {
            const auto First = std::ranges::find(Assets.GetEntries(), EAssetType::StaticMesh, &FCookedAssets::FEntry::Type);
            Entry = First != Assets.GetEntries().end() ? &*First : nullptr;
        }
        if (Entry == nullptr && MeshPath.IsEmpty() && !EffectPath.IsEmpty())
        {
            bOutSuccess = true; // solo se quería ver el efecto: que no haya mallas no es un fallo
            return FormatText(FARO_TEXT("Runtime", "CocinadoSoloEfecto", "Contenido cocinado: {} assets. El brasero usa el efecto {}."), Assets.GetEntries().size(),
                              EffectPath);
        }
        if (Entry == nullptr && MeshPath.IsEmpty() && !CinematicPath.IsEmpty())
        {
            bOutSuccess = true; // igual: solo se quería ver la cinemática
            return FormatText(FARO_TEXT("Runtime", "CocinadoSoloCinematica", "Contenido cocinado: {} assets. Empieza la cinemática {}. La acción Saltar la omite."),
                              Assets.GetEntries().size(), CinematicPath);
        }
        if (Entry == nullptr || Entry->Type != EAssetType::StaticMesh)
        {
            return MeshPath.IsEmpty() ? FARO_TEXT("Runtime", "CocinadoSinMallas", "El contenido cocinado no tiene ninguna malla.").ToString()
                                      : FormatText(FARO_TEXT("Runtime", "CocinadoSinMalla", "El contenido cocinado no tiene la malla {}."), MeshPath);
        }
        Renderer::FMeshData Mesh;
        std::vector<FString> Warnings;
        const bool bRead = BuildRenderMesh(Entry->Id, Loader, Mesh, Warnings, Error);
        for (const FString& Warning : Warnings)
        {
            FARO_LOG(LogRuntime, Warning, "{}", Warning);
        }
        const float Bottom = Mesh.BoundsMin.Z;
        if (!bRead || Scene.AddMesh(Entry->Path.ToStdString(), std::move(Mesh), Error) == nullptr)
        {
            return FormatText(FARO_TEXT("Runtime", "CocinadoIlegible", "La malla {} no se puede usar. {}"), Entry->Path, Error);
        }
        Game.SetBeaconMesh(Entry->Path, Bottom);
        bOutSuccess = true;
        return FormatText(FARO_TEXT("Runtime", "CocinadoListo", "Contenido cocinado: {} assets. Las balizas usan la malla {}."), Assets.GetEntries().size(),
                          Entry->Path);
    }
}

int main()
{
    // UI Automation y la voz del narrador llaman por COM a este hilo. Lo primero, para que se cierre lo último.
    struct FComScope
    {
        const HRESULT Result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        ~FComScope()
        {
            if (SUCCEEDED(Result))
            {
                CoUninitialize();
            }
        }
    } ComScope;
    // La consola usa UTF-8 para que las tildes se muestren (y se lean) correctamente.
    SetConsoleOutputCP(CP_UTF8);
    FConsoleLogSink ConsoleSink;
    FLog::AddSink(ConsoleSink);

    FTextLocalization::LoadCulturesFromDirectory(FPaths::FindEngineContentDir() / L"Localization");

    FAutoSession Session; // --sesion (15A); sin ella no hace nada
    FWindow Window;
    FWindowDesc Desc;
    Desc.bActivate = !Session.IsActive();
    Desc.Title = "Faro Runtime";
    // Sin --proyecto, el juego que lo acompañe; si no hay ninguno, el nivel de prueba de siempre.
    std::filesystem::path ProjectFile = GetProjectArgument();
    if (ProjectFile.empty())
    {
        ProjectFile = Session.GetTemplateProject();
    }
    bool bPackaged = false;
    if (ProjectFile.empty())
    {
        ProjectFile = FindPackagedProject(FPaths::GetExecutableDir());
        if (!ProjectFile.empty())
        {
            bPackaged = true;
            if (!Session.IsActive())
            {
                MountPlayerFolder(ProjectFile);
            }
        }
    }
    if (FProjectFile Settings; !ProjectFile.empty())
    {
        // La ventana nace ya como la quiere el proyecto (14B). Si no se puede leer, lo dirá la partida al empezar.
        if (FString Ignored; LoadProject(ProjectFile, Settings, Ignored))
        {
            Desc.Title = Settings.Name;
            Desc.Width = Settings.WindowWidth;
            Desc.Height = Settings.WindowHeight;
            Desc.bStartFullscreen = Settings.bStartFullscreen && !Session.IsActive();
        }
    }
    if (!Window.Create(Desc))
    {
        // En Release no hay consola: sin esto, el juego se cerraría sin decir nada.
        MessageBoxW(nullptr, FARO_TEXT("Runtime", "SinVentana", "No se ha podido abrir la ventana del juego. Cierra otros programas o reinicia Windows y vuelve a intentarlo.").ToString().ToWide().c_str(),
                    Desc.Title.ToWide().c_str(), MB_OK | MB_ICONERROR);
        FLog::RemoveSink(ConsoleSink);
        return 1;
    }

    FFrameTimerSettings TimerSettings;
    // Con sincronía vertical la GPU ya marca el ritmo; el tope cubre la ventana tapada o minimizada.
    TimerSettings.TargetFps = 60.0;
    FEngineLoop Loop(TimerSettings);
    Loop.SetWindow(&Window);

    FInputDemo Input;
    std::unique_ptr<FRuntimeGame> GameHolder;
    FGameDemo* Demo = nullptr;
    FProjectRuntime* ProjectGame = nullptr;
    if (ProjectFile.empty())
    {
        auto Owned = std::make_unique<FGameDemo>();
        Demo = Owned.get();
        GameHolder = std::move(Owned);
    }
    else
    {
        auto Owned = std::make_unique<FProjectRuntime>(ProjectFile, bPackaged);
        ProjectGame = Owned.get();
        GameHolder = std::move(Owned);
    }
    FRuntimeGame& Game = *GameHolder;
    FString ProjectProblem; // si no se ha podido abrir: lo que contesta F7
    FVolumeControl Volumes;
    FMenuDemo Menu;
    FStatusPanel Panel(Window, Loop, Input);
    AccessibilityKit::FAccessibleElements Accessible(Window.GetNativeHandle(), Menu.GetElements());
    FGameSpeech Speech(Accessible);
    // F5 (o el menú de sistema): pausar o reanudar todo lo que se mueve. Se anuncia el estado.
    auto SetPaused = [&](bool bPaused) {
        Panel.SetPaused(bPaused);
        // La interfaz y los avisos siguen sonando en pausa; las balizas callan porque el mundo no avanza.
        for (const Audio::EAudioGroup Group : {Audio::EAudioGroup::Music, Audio::EAudioGroup::Effects, Audio::EAudioGroup::Voice})
        {
            Audio::FAudioEngine::Get().SetGroupPaused(Group, Panel.IsPaused());
        }
    };
    // El menú pausa el juego; al cerrarlo, todo queda como estaba: quien lo había parado con F5 lo quiere parado.
    bool bPausedBeforeMenu = false;
    auto TogglePause = [&] {
        if (Menu.IsOpen())
        {
            bPausedBeforeMenu = false;
            Menu.Close(); // reanudar con el menú delante dejaría al personaje sin control
            return;
        }
        SetPaused(!Panel.IsPaused());
        Speech.Announce(Panel.IsPaused() ? FARO_TEXT("Runtime", "JuegoEnPausa", "Juego y animación en pausa.").ToString()
                                             : FARO_TEXT("Runtime", "JuegoReanudado", "Juego y animación reanudados.").ToString(),
                            AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Animacion");
        Accessible.SetDescription(Panel.BuildStatusText(FSystemSettings::Get().GetAccessibility(), false));
    };
    Window.SetMessageHook([&Accessible, &Speech, &TogglePause, &Game, &Volumes, &Input, &Menu, &ProjectProblem, &Panel, &Window](uint32 Message, uintptr_t WParam, intptr_t LParam, intptr_t& OutResult) {
        if (Message == WM_LBUTTONUP && !Input.IsCapturing() && Panel.IsInBand(static_cast<int16>(HIWORD(LParam))))
        {
            PostMessageW(static_cast<HWND>(Window.GetNativeHandle()), WM_FARO_WINDOW_MENU, 0, 0); // sin consumirlo: también es una tecla del juego
        }
        if (Message == WM_FARO_WINDOW_MENU)
        {
            ShowWindowMenu(static_cast<HWND>(Window.GetNativeHandle()));
            OutResult = 0;
            return true;
        }
        // Mientras se elige una tecla, estas son teclas como las demás: el remapeo dirá que están reservadas.
        // Bit 30 de LParam: la tecla ya estaba pulsada (autorrepetición); solo cuenta la primera.
        if (Message == WM_KEYDOWN && WParam == VK_F5 && !Input.IsCapturing() && (LParam & (1 << 30)) == 0)
        {
            TogglePause();
            OutResult = 0;
            return true;
        }
        // F6: cuándo habla el narrador integrado.
        if (Message == WM_KEYDOWN && WParam == VK_F6 && !Input.IsCapturing() && (LParam & (1 << 30)) == 0)
        {
            Speech.CycleNarratorMode();
            OutResult = 0;
            return true;
        }
        // Ctrl calla al narrador, como en los lectores de pantalla. No se consume: también es una tecla del juego.
        if (Message == WM_KEYDOWN && WParam == VK_CONTROL && (LParam & (1 << 30)) == 0)
        {
            Speech.GetNarrator().Silence();
        }
        // En otra ventana no pinta nada que siga hablando; al volver, hay que saber dónde se estaba.
        if (Message == WM_KILLFOCUS)
        {
            Speech.GetNarrator().SetPaused(true);
        }
        else if (Message == WM_SETFOCUS && Speech.GetNarrator().SetPaused(false))
        {
            Menu.NarratePlace();
        }
        // F7: leer el estado del personaje (posición, estado y baliza más cercana).
        if (Message == WM_KEYDOWN && WParam == VK_F7 && !Input.IsCapturing() && (LParam & (1 << 30)) == 0)
        {
            if (!ProjectProblem.IsEmpty())
            {
                Speech.Announce(ProjectProblem, AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Proyecto");
            }
            else
            {
                Menu.IsOpen() ? Menu.AnnounceContents() : Game.AnnounceStatus();
            }
            OutResult = 0;
            return true;
        }
        // F8: qué hay alrededor del personaje.
        if (Message == WM_KEYDOWN && WParam == VK_F8 && !Input.IsCapturing() && (LParam & (1 << 30)) == 0)
        {
            Game.AnnounceSonar();
            OutResult = 0;
            return true;
        }
        // F9, + y −: volúmenes. Al asignar una tecla son teclas como las demás. Solo + y − se repiten.
        if (Message == WM_KEYDOWN && !Input.IsCapturing() && (WParam != VK_F9 || (LParam & (1 << 30)) == 0) && Volumes.HandleKey(WParam))
        {
            OutResult = 0;
            return true;
        }
        return Accessible.HandleMessage(Message, WParam, LParam, OutResult);
    });
    Window.AddSystemMenuCommand(FARO_TEXT("Runtime", "MenuPausarJuego", "&Pausar o reanudar el juego\tF5").ToString(),
                                [&TogglePause] { TogglePause(); });
    Window.AddSystemMenuCommand(FARO_TEXT("Runtime", "MenuNarrador", "Cambiar cuándo habla el &narrador\tF6").ToString(),
                                [&Speech] { Speech.CycleNarratorMode(); });
    Window.AddSystemMenuCommand(FARO_TEXT("Runtime", "MenuCallarNarrador", "&Callar al narrador ahora\tCtrl").ToString(),
                                [&Speech] { Speech.GetNarrator().Silence(); });
    Speech.OnShowText = [&Panel, &Menu](const FString& Text) {
        Panel.SetNotice(Text);
        Menu.ShowMessage(Text);
    };

    // Escena 3D en una ventana hija encima de la franja de estado.
    HWND MainHwnd = static_cast<HWND>(Window.GetNativeHandle());
    // WS_CLIPCHILDREN: lo que GDI pinte en la ventana principal nunca tapa la escena.
    SetWindowLongPtrW(MainHwnd, GWL_STYLE, GetWindowLongPtrW(MainHwnd, GWL_STYLE) | WS_CLIPCHILDREN);
    HWND SceneWindow = CreateSceneWindow(MainHwnd);
    // El menú se dibuja en esta ventana, pero sus elementos cuelgan de la principal, que es la que tiene el foco.
    Accessible.AttachCanvas(SceneWindow, FARO_TEXT("Runtime", "EscenaNombre", "Escena 3D").ToString());
    Renderer::FRenderDevice RenderDevice;
    Renderer::FShaderLibrary Shaders;
    Renderer::FSceneViewport SceneViewport;
    const bool bSceneAvailable = SceneWindow != nullptr && RenderDevice.Initialize() && Shaders.Initialize(RenderDevice) &&
                                 SceneViewport.Initialize(RenderDevice, Shaders, SceneWindow, 1, 1,
                                                          FPaths::FindEngineContentDir() / L"Meshes" / L"Muestra.gltf");
    if (!bSceneAvailable)
    {
        FARO_LOG(LogRuntime, Error, "La escena 3D no está disponible: Direct3D 11 no arrancó.");
    }
    SetWindowLongPtrW(SceneWindow, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&SceneViewport));
    Panel.SetSceneWindow(SceneWindow, bSceneAvailable, SceneViewport.IsShowingMesh());
    // Un error de shader suena distinto del éxito (señal de error), no solo se dice.
    Shaders.OnShaderReloaded.Add([&Speech](const FString&, bool bSuccess, const FString& Message) {
        AccessibilityKit::PlayCue(bSuccess ? AccessibilityKit::EAnnounceCue::Success : AccessibilityKit::EAnnounceCue::Error);
        Speech.Announce(Message, AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Shaders");
    });
    RenderDevice.OnDeviceRestored.Add([&Speech] {
        Speech.Announce(FARO_TEXT("Runtime", "DispositivoRecuperado", "La tarjeta gráfica se reinició; la escena 3D se ha recuperado.")
                                .ToString(),
                            AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Dispositivo");
    });
    auto RefreshDescription = [&] { Accessible.SetDescription(Panel.BuildStatusText(FSystemSettings::Get().GetAccessibility(), false)); };
    // Los mensajes de la entrada (remapeo, mandos, opciones) se anuncian con prioridad "lo más
    // reciente": si llegan dos seguidos, el lector dice solo el último y no se acumulan.
    if (!Input.Initialize(Window, [&](const FString& Message) {
            RefreshDescription();
            Speech.Announce(Message, AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Entrada");
            Menu.ShowMessage(Message);
        }))
    {
        FARO_LOG(LogRuntime, Error, "La entrada no se pudo iniciar: solo funcionarán los atajos de la ventana.");
    }
    Input.OnActiveActionsChanged.Add([&] {
        UpdateTitle(Window, Accessible, Input);
        RefreshDescription();
        FARO_LOG(LogRuntime, Log, "Acción activa: {}.", Input.DescribeActiveActions());
    });
    // Después de la entrada, que es quien monta /Saved.
    Volumes.Initialize(Window, [&](const FString& Message) {
        Speech.Announce(Message, AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Volumen");
        Panel.SetVolumeText(Message);
        Menu.ShowMessage(Message);
    });
    // Nivel de prueba (05C). Necesita la entrada iniciada (presta su Input Mapping al jugador).
    if (bSceneAvailable && SceneViewport.IsShowingMesh() &&
        Game.Initialize(Window, Input, [&](const FString& Message, EGameCue Cue, const char* Group) {
            if (Cue != EGameCue::None)
            {
                AccessibilityKit::PlayCue(Cue == EGameCue::Warning ? AccessibilityKit::EAnnounceCue::Warning
                                          : Cue == EGameCue::Info  ? AccessibilityKit::EAnnounceCue::Info
                                                                          : AccessibilityKit::EAnnounceCue::Success);
            }
            Panel.SetNotice(FString()); // ya hay un aviso más nuevo en «Último aviso»
            Speech.Announce(Message, AccessibilityKit::EAnnouncePriority::MostRecent, Group);
        }))
    {
        Panel.SetGame(&Game);
        if (ProjectGame != nullptr)
        {
            WindowName = ProjectGame->GetName();
        }
        Game.LoadMeshes(SceneViewport.GetMeshScene());
        if (!Game.HasAnimatedBody())
        {
            const FString Text = FARO_TEXT("Runtime", "PersonajeSinAnimar",
                                           "No se ha podido cargar el personaje animado. Se ve como un faro pequeño, y se juega igual.").ToString();
            AccessibilityKit::PlayCue(AccessibilityKit::EAnnounceCue::Error);
            Panel.SetNotice(Text);
            Speech.Announce(Text, AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Personaje");
        }
        bool bCooked = false;
        if (const FString Text = Demo != nullptr ? UseCookedContent(SceneViewport.GetMeshScene(), *Demo, bCooked) : FString(); !Text.IsEmpty())
        {
            if (bCooked)
            {
                FARO_LOG(LogRuntime, Log, "{}", Text);
            }
            else
            {
                FARO_LOG(LogRuntime, Error, "{}", Text);
                AccessibilityKit::PlayCue(AccessibilityKit::EAnnounceCue::Error);
            }
            Speech.Announce(Text, AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Contenido");
        }
        Game.OnStatusChanged.Add([&] { RefreshDescription(); });
        FMenuDemo::FCallbacks MenuCallbacks;
        MenuCallbacks.OnOpenChanged = [&](bool bOpen) {
            Panel.SetMenuOpen(bOpen);
            if (bOpen)
            {
                bPausedBeforeMenu = Panel.IsPaused();
            }
            SetPaused(bOpen || bPausedBeforeMenu);
            RefreshDescription();
        };
        MenuCallbacks.ResumeOnClose = [&bPausedBeforeMenu] { bPausedBeforeMenu = false; };
        MenuCallbacks.Mix = &Volumes.GetMix();
        MenuCallbacks.OnMixChanged = [&Volumes, &Panel](int32 Group)
        {
            Volumes.OnChangedFromMenu(Group);
            Panel.SetVolumeText(Volumes.Describe()); // la franja no se queda con el de antes
        };
        MenuCallbacks.IsPaused = [&Panel] { return Panel.IsPaused(); };
        MenuCallbacks.Quit = [MainHwnd] { PostMessageW(MainHwnd, WM_CLOSE, 0, 0); };
        Menu.Initialize(Window, Game, Input, Speech, std::move(MenuCallbacks));
        Input.SetUIInput([&Menu](const FInputState& State, double Now, const FInputAccessibilityOptions& Options) {
            return Menu.HandleInput(State, Now, Options);
        });
        Input.OnMenuRequested.Add([&Menu] { Menu.Open(); });
        // LB y cruceta arriba del mando: las mismas funciones que F7 y F8.
        Input.OnReadStatusRequested.Add([&Game] { Game.AnnounceStatus(); });
        Input.OnSonarRequested.Add([&Game] { Game.AnnounceSonar(); });
        Input.OnSaveRequested.Add([&Game] { Game.SaveGame(); });
        Input.OnLoadRequested.Add([&Game] { Game.LoadGame(); });
    }
    else
    {
        FARO_LOG(LogRuntime, Warning, "El nivel no está disponible (sin escena 3D, sin malla o sin poder leerlo): se muestra la escena de 04B.");
        // Sin juego no hay menú que las lea, pero quien apagó el narrador no tiene que volver a oírlo por un nivel dañado.
        FGameAccessibilitySettings PlayerSettings;
        FString SettingsError;
        LoadGameAccessibility(PlayerSettings, SettingsError);
        Speech.GetNarrator().SetMode(static_cast<AccessibilityKit::ENarratorMode>(PlayerSettings.NarratorMode));
        if (ProjectGame != nullptr)
        {
            ProjectProblem = !ProjectGame->GetProblem().IsEmpty() ? ProjectGame->GetProblem()
                                                                      : FARO_TEXT("Proyecto", "SinEscena", "No se puede jugar: la escena 3D no ha arrancado.").ToString();
            AccessibilityKit::PlayCue(AccessibilityKit::EAnnounceCue::Error);
            Panel.SetProblem(ProjectProblem);
            Speech.Announce(ProjectProblem, AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Proyecto");
            Input.OnReadStatusRequested.Add([&Speech, &ProjectProblem]
                                            { Speech.Announce(ProjectProblem, AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Proyecto"); });
        }
        Input.OnMenuRequested.Add([&TogglePause] { TogglePause(); }); // sin menú, al menos se puede pausar
    }
    // La entrada se lee al principio del fotograma, antes de la lógica del juego.
    Loop.OnPreTick.Add([&Session](double) { Session.Tick(); }); // hace de jugador: antes de leer la entrada
    Loop.OnPreTick.Add([&Input](double) { Input.Tick(); });
    UpdateTitle(Window, Accessible, Input);
    RefreshDescription();
    // Quien oye una voz que no ha pedido tiene que saber qué es y cómo se apaga.
    // Si no se puede jugar, lo que hace falta oír es el motivo, y no teclas que no hacen nada.
    if (ProjectProblem.IsEmpty())
    {
        Speech.GetNarrator().Say({.Text = FARO_TEXT("Runtime", "NarradorSaludo",
                                                    "Faro Runtime. Narrador integrado activado. Control o el gatillo izquierdo lo callan, y F6 cambia cuándo habla. Escape o Start: menú o pausa. F7 o LB: dónde estás.")
                                              .ToString(),
                                  .Activity = "Faro.Narrador"});
    }
    FARO_LOG(LogRuntime, Log, "Preferencias del sistema al arrancar: {}",
             FSystemSettings::Describe(FSystemSettings::Get().GetAccessibility()));

    Loop.OnFixedTick.Add([&Panel](double Step) { Panel.FixedTick(Step); });
    Loop.OnTick.Add([&](double Delta) {
        Game.Tick(Delta, Panel.IsPaused());
        Volumes.Tick(Delta);
        Menu.Tick(Delta);
        Speech.Tick(Delta);
        Audio::FAudioEngine::Get().Update(static_cast<float>(Delta)); // tras el mundo, que ya ha movido al oyente
        SceneViewport.SetParticles(Game.UpdateScene(SceneViewport.GetMeshScene()));
        SceneViewport.Tick(Delta, !FSystemSettings::Get().ShouldReduceMotion() && !Panel.IsPaused());
        Shaders.PollHotReload();
    });
    // Primero la franja (coloca la ventana de la escena) y después la escena.
    auto RenderAll = [&](double Alpha) {
        {
            FARO_PROFILE_SCOPE(EProfileTrack::UI);
            Panel.Render(Alpha);
        }
        if (bSceneAvailable)
        {
            FARO_PROFILE_SCOPE(EProfileTrack::UI); // lo de la escena lo miden sus propios ámbitos
            // Aquí y no en el tick: Panel.Render acaba de fijar el tamaño de la vista.
            Menu.UpdateView(SceneViewport, FSystemSettings::Get().GetAccessibility());
            Accessible.Sync(); // con los widgets ya colocados: el lector recibe los rectángulos buenos
            SceneViewport.RenderFrame(MakeSceneStyle(FSystemSettings::Get().GetAccessibility(), Menu.GetSettings().ColorBlindMode), true);
        }
    };
    Loop.OnRender.Add(RenderAll);
    // Durante el arrastre del borde el bucle está detenido (bucle modal de Windows): WM_PAINT
    // permite seguir dibujando.
    Window.OnPaint.Add([&RenderAll] { RenderAll(1.0); });
    // La descripción solo se actualiza cuando cambia algo de lo que dice (tamaño, escala,
    // preferencias, acciones o ajustes de entrada), nunca por tiempo.
    Window.OnResized.Add([&](int32, int32) { RefreshDescription(); });

    // Cada cambio relevante se anuncia una sola vez, con una frase completa.
    Window.OnDpiChanged.Add([&](uint32 Dpi) {
        Panel.InvalidateFont();
        UpdateTitle(Window, Accessible, Input);
        RefreshDescription();
        Speech.Announce(FString::Printf("Escala de la ventana: {} % ({} PPP).", ToPercent(Window.GetDpiScale()), Dpi),
                            AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Escala");
    });
    Window.OnFullscreenChanged.Add([&](bool bFullscreen) {
        UpdateTitle(Window, Accessible, Input);
        RefreshDescription();
        Speech.Announce(bFullscreen ? "Pantalla completa activada." : "Pantalla completa desactivada.",
                            AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.PantallaCompleta");
    });
    const FDelegateHandle SettingsHandle = FSystemSettings::Get().OnChanged.Add(
        [&](const FSystemAccessibilitySettings&, const FSystemAccessibilitySettings& New) {
            Panel.InvalidateFont();
            UpdateTitle(Window, Accessible, Input);
            RefreshDescription();
            Speech.Announce(FString::Printf("Preferencias del sistema: {}", FSystemSettings::Describe(New)),
                                AccessibilityKit::EAnnouncePriority::MostRecent, "Faro.Sistema");
        });

    if (Session.IsActive() && Panel.HasGame())
    {
        Speech.GetNarrator().SetMode(AccessibilityKit::ENarratorMode::Off);
        Session.Begin({.Window = &Window, .Input = &Input.GetState(), .Game = &Game, .Menu = &Menu, .Device = &RenderDevice});
    }
    // Si el juego no ha arrancado no hay nada que probar: Finish lo cuenta como fallo.
    const uint64 Frames = Session.IsActive() && !Panel.HasGame() ? 0 : Loop.Run();
    FARO_LOG(LogRuntime, Log, "Runtime cerrado tras {} fotogramas.", Frames);
    // Criterio de 04C (60 FPS con luz y sombra): media de los últimos fotogramas de la escena.
    if (SceneViewport.GetAverageFramesPerSecond() > 0.0)
    {
        FARO_LOG(LogRuntime, Log, "Escena 3D: {:.0f} fotogramas por segundo de media ({:.1f} ms), con luces y sombras.",
                 SceneViewport.GetAverageFramesPerSecond(), SceneViewport.GetAverageFrameMilliseconds());
    }

    FSystemSettings::Get().OnChanged.Remove(SettingsHandle);
    // Antes de quitar el registro: el dispositivo informa al cerrarse de los objetos COM vivos.
    Menu.Shutdown();
    SceneViewport.Shutdown();
    Shaders.Shutdown();
    RenderDevice.Shutdown();
    Game.Shutdown();
    Volumes.Shutdown();
    Audio::FAudioEngine::Get().Shutdown();
    Input.Shutdown();
    Window.SetMessageHook(nullptr);
    const int ExitCode = Session.Finish(RenderDevice.GetDebugProblemCount(), RenderDevice.GetLeakedObjectCount());
    FLog::RemoveSink(ConsoleSink);
    return ExitCode;
}
