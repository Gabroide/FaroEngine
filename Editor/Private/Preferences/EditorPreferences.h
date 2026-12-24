// EditorPreferences.h — preferencias de accesibilidad del editor (modelo puro, sin HWND).
//
// Se guardan en Saved/Config/EditorAccessibility.json junto al ejecutable. Este archivo solo
// depende de Core y de los tipos de AccessibilityKit, así que Tests lo compila directamente
// (comprueba límites, guardado y el contraste de las paletas).
//
// Prioridades (de mayor a menor):
//  1. Alto contraste de Windows: si está activo, MANDAN sus colores, se elija el esquema que se
//     elija. Quien lo activa lo necesita; un tema propio encima lo anularía.
//  2. Lo elegido aquí (esquema claro u oscuro, fuente, foco…).
//  3. Lo que diga Windows (esquema "Del sistema", "Seguir a Windows" en animaciones).
#pragma once

#include "Announcer.h"
#include "Math/Color.h"
#include "Reflection/Reflection.h"
#include "String/FaroString.h"

namespace Faro::Editor
{
    // System = colores de Windows (los de siempre de los controles comunes).
    FARO_ENUM(EEditorColorScheme, uint8, System, Light, Dark);
    FARO_ENUM(EReduceMotionMode, uint8, FollowSystem, Always, Never);
    // Modos visuales del viewport (04C). Mismo orden que los enums del renderer (se convierten
    // con static_cast en el panel Viewport); aquí con reflexión para guardarlos por nombre.
    FARO_ENUM(EViewportContrastMode, uint8, Off, Contours, Silhouettes);
    FARO_ENUM(EViewportColorVision, uint8, None, Protanopia, Deuteranopia, Tritanopia);
    FARO_ENUM(EViewportColorFilter, uint8, Simulate, Correct);
    // Orden en que Tab recorre los actores del viewport (06B); mismo orden que ETraversalOrder.
    FARO_ENUM(EViewportTraversalOrder, uint8, Distance, Name);

    // Límites de los valores (también los ofrece el diálogo de preferencias).
    inline constexpr int32 MinFontScalePercent = 100;
    inline constexpr int32 MaxFontScalePercent = 200;
    inline constexpr int32 FontScaleStepPercent = 25;
    // 3 px a 100 % es el mínimo de CLAUDE.md (foco visible de al menos 3 px).
    inline constexpr int32 MinFocusThicknessDip = 3;
    inline constexpr int32 MaxFocusThicknessDip = 8;
    // Grosor de contornos y líneas del viewport, en píxeles físicos.
    inline constexpr int32 MinViewportLinePixels = 1;
    inline constexpr int32 MaxViewportLinePixels = 8;
    inline constexpr int32 DefaultViewportLinePixels = 3;
    // Pasos del teclado en el viewport (06B): valores que ofrece el diálogo. El paso fino (con
    // Ctrl) es la décima parte. Un archivo con otro valor se lleva al más cercano de la lista.
    inline constexpr int32 ViewportMoveSteps[] = {1, 5, 10, 25, 50, 100};        // cm
    inline constexpr int32 ViewportRotateSteps[] = {1, 5, 10, 15, 30, 45, 90};   // grados
    inline constexpr int32 ViewportScaleSteps[] = {1, 5, 10, 25, 50, 100};       // % de escala

    struct FEditorPreferences
    {
        FARO_STRUCT(FEditorPreferences)
        FARO_PROPERTY("Accesibilidad", int32, Version) = 1;
        // Cuánto hablan los anuncios (los que se callan siguen en el historial, Ctrl+Mayús+H).
        FARO_PROPERTY("Accesibilidad", AccessibilityKit::EVerbosity, Verbosity) = AccessibilityKit::EVerbosity::Normal;
        // Familia de la fuente del editor; vacía = la fuente de mensajes de Windows.
        FARO_PROPERTY("Accesibilidad", FString, FontFace);
        // Tamaño sobre el de Windows (que ya incluye su "Tamaño del texto"), en %.
        FARO_PROPERTY("Accesibilidad", int32, FontScalePercent) = 100;
        // Grosor del marco de foco en DIP (se multiplica por la escala del monitor).
        FARO_PROPERTY("Accesibilidad", int32, FocusThickness) = MinFocusThicknessDip;
        // Señales sonoras de los anuncios (sonidos del sistema).
        FARO_PROPERTY("Accesibilidad", bool, bUiSounds) = true;
        FARO_PROPERTY("Accesibilidad", EReduceMotionMode, ReduceMotion) = EReduceMotionMode::FollowSystem;
        FARO_PROPERTY("Accesibilidad", EEditorColorScheme, ColorScheme) = EEditorColorScheme::System;

        // Viewport (04C). El alto contraste de Windows activa siempre al menos los contornos.
        FARO_PROPERTY("Viewport", EViewportContrastMode, ViewportContrast) = EViewportContrastMode::Off;
        FARO_PROPERTY("Viewport", EViewportColorVision, ViewportColorVision) = EViewportColorVision::None;
        FARO_PROPERTY("Viewport", EViewportColorFilter, ViewportColorFilter) = EViewportColorFilter::Simulate;
        FARO_PROPERTY("Viewport", int32, ViewportLinePixels) = DefaultViewportLinePixels;
        FARO_PROPERTY("Viewport", bool, bViewportAntiFlicker) = false;
        FARO_PROPERTY("Viewport", bool, bViewportShadows) = true;
        FARO_PROPERTY("Viewport", bool, bViewportSkyAndFog) = true;
        // Contornos de las formas de colisión (09C), que al jugar no se ven.
        FARO_PROPERTY("Viewport", bool, bViewportCollision) = true;
        // Edición con teclado (06B).
        FARO_PROPERTY("Viewport", EViewportTraversalOrder, ViewportTraversal) = EViewportTraversalOrder::Distance;
        FARO_PROPERTY("Viewport", int32, ViewportMoveStep) = 10;
        FARO_PROPERTY("Viewport", int32, ViewportRotateStep) = 15;
        FARO_PROPERTY("Viewport", int32, ViewportScaleStep) = 10;
        // Sonidos del viewport (06C), opcionales y apagados de serie. Solo suenan si además
        // están activados los sonidos de interfaz; cada uno acompaña a un texto anunciado.
        FARO_PROPERTY("Viewport", bool, bViewportSnapSound) = false;    // tono al saltar de rejilla
        FARO_PROPERTY("Viewport", bool, bViewportOverlapSound) = false; // aviso grave de solape
        FARO_PROPERTY("Viewport", bool, bViewportSpatialSound) = false; // dónde está la selección

        // Assets (08A): reimportar solo cuando otro programa cambia un archivo de origen.
        FARO_PROPERTY("Assets", bool, bAutoReimport) = true;
        // Content Browser (08B): cuadrícula con miniaturas en vez de lista con columnas.
        FARO_PROPERTY("Assets", bool, bContentGrid) = false;

        // Lleva los valores a sus límites (un archivo editado a mano puede traer cualquier cosa).
        // Devuelve true si cambió algo.
        bool Sanitize();
        // Resuelve "seguir a Windows" con lo que diga el sistema.
        [[nodiscard]] bool ShouldReduceMotion(bool bSystemReduceMotion) const noexcept;
    };

    // Valor de la lista más cercano a Value (el primero si empatan).
    template <size_t N>
    [[nodiscard]] constexpr int32 NearestStep(const int32 (&Steps)[N], int32 Value) noexcept
    {
        int32 Best = Steps[0];
        for (const int32 Step : Steps)
        {
            const int32 Distance = Step > Value ? Step - Value : Value - Step;
            const int32 BestDistance = Best > Value ? Best - Value : Value - Best;
            Best = Distance < BestDistance ? Step : Best;
        }
        return Best;
    }

    // Colores con nombre que usa el editor para lo que pinta él mismo.
    enum class EThemeColor : uint8
    {
        Window,        // fondo de listas, árboles y cuadros de texto
        WindowText,
        Face,          // fondo de paneles y diálogos
        FaceText,
        Highlight,     // marco de foco, panel activo, selección
        HighlightText, // texto sobre Highlight
        Border,        // bordes de panel inactivo
        Count,
    };
    inline constexpr int32 ThemeColorCount = static_cast<int32>(EThemeColor::Count);

    struct FThemePalette
    {
        FColor Colors[ThemeColorCount];
        [[nodiscard]] const FColor& Get(EThemeColor Color) const { return Colors[static_cast<int32>(Color)]; }
    };

    // Paleta fija del esquema claro u oscuro. Cumple WCAG: texto ≥ 4,5:1 sobre su fondo y
    // resaltado/bordes ≥ 3:1 sobre los fondos (lo comprueba Tests). Para System no hay paleta.
    [[nodiscard]] const FThemePalette* GetSchemePalette(EEditorColorScheme Scheme);

    // Esquema efectivo: con alto contraste de Windows siempre System.
    [[nodiscard]] EEditorColorScheme ResolveColorScheme(EEditorColorScheme Preferred, bool bSystemHighContrast) noexcept;
}
