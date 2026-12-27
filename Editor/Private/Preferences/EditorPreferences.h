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
        FARO_PROPERTY("Accesibilidad", int32, Version, .HideInDetails()) = 1;
        // Cuánto hablan los anuncios (los que se callan siguen en el historial, Ctrl+Mayús+H).
        FARO_PROPERTY("Accesibilidad", AccessibilityKit::EVerbosity, Verbosity,
                      .DisplayName(FARO_TEXT("Ajustes", "Verbosity", "Verbosidad de los anuncios"))
                          .Tooltip(FARO_TEXT("Ajustes", "Verbosity.Ayuda", "Mínima: solo errores y respuestas a lo que pides. Normal: además, confirmaciones. Detallada: además, explicaciones y consejos. Todo queda en el historial (Ctrl+Mayús+H)."))) = AccessibilityKit::EVerbosity::Normal;
        // Familia de la fuente del editor; vacía = la fuente de mensajes de Windows.
        FARO_PROPERTY("Accesibilidad", FString, FontFace,
                      .DisplayName(FARO_TEXT("Ajustes", "FontFace", "Fuente del editor"))
                          .Tooltip(FARO_TEXT("Ajustes", "FontFace.Ayuda", "Familia de letra del editor. Escribe las primeras letras para saltar a una. Fuente del sistema usa la de los mensajes de Windows.")));
        // Tamaño sobre el de Windows (que ya incluye su "Tamaño del texto"), en %.
        FARO_PROPERTY("Accesibilidad", int32, FontScalePercent,
                      .DisplayName(FARO_TEXT("Ajustes", "FontScalePercent", "Tamaño del texto"))
                          .Tooltip(FARO_TEXT("Ajustes", "FontScalePercent.Ayuda", "Tamaño de la letra sobre el de Windows, que ya incluye su ajuste Tamaño del texto.")).Range(MinFontScalePercent, MaxFontScalePercent)) = 100;
        // Grosor del marco de foco en DIP (se multiplica por la escala del monitor).
        FARO_PROPERTY("Accesibilidad", int32, FocusThickness,
                      .DisplayName(FARO_TEXT("Ajustes", "FocusThickness", "Grosor del marco de foco"))
                          .Tooltip(FARO_TEXT("Ajustes", "FocusThickness.Ayuda", "Grosor del marco que rodea el panel activo y el control con el foco, a escala 100 %.")).Range(MinFocusThicknessDip, MaxFocusThicknessDip)) = MinFocusThicknessDip;
        // Señales sonoras de los anuncios (sonidos del sistema).
        FARO_PROPERTY("Accesibilidad", bool, bUiSounds,
                      .DisplayName(FARO_TEXT("Ajustes", "bUiSounds", "Sonidos de interfaz"))
                          .Tooltip(FARO_TEXT("Ajustes", "bUiSounds.Ayuda", "Señales con los sonidos de Windows para errores, avisos y acciones completadas, también sin lector de pantalla."))) = true;
        FARO_PROPERTY("Accesibilidad", EReduceMotionMode, ReduceMotion,
                      .DisplayName(FARO_TEXT("Ajustes", "ReduceMotion", "Reducir animaciones"))
                          .Tooltip(FARO_TEXT("Ajustes", "ReduceMotion.Ayuda", "Seguir a Windows usa su ajuste Efectos de animación. Afecta a las transiciones del editor y del viewport."))) = EReduceMotionMode::FollowSystem;
        FARO_PROPERTY("Accesibilidad", EEditorColorScheme, ColorScheme,
                      .DisplayName(FARO_TEXT("Ajustes", "ColorScheme", "Esquema de colores"))
                          .Tooltip(FARO_TEXT("Ajustes", "ColorScheme.Ayuda", "Colores de los paneles, listas y diálogos del editor. Del sistema usa los de Windows. Menús, botones y pestañas siguen siempre a Windows. Con el alto contraste de Windows activo mandan sus colores."))) = EEditorColorScheme::System;

        // Viewport (04C). El alto contraste de Windows activa siempre al menos los contornos.
        FARO_PROPERTY("Viewport", EViewportContrastMode, ViewportContrast,
                      .DisplayName(FARO_TEXT("Ajustes", "ViewportContrast", "Alto contraste de la vista 3D"))
                          .Tooltip(FARO_TEXT("Ajustes", "ViewportContrast.Ayuda", "Contornos dibuja el borde de cada objeto; Siluetas los pinta además de un color liso. El alto contraste de Windows activa siempre al menos los contornos."))) = EViewportContrastMode::Off;
        FARO_PROPERTY("Viewport", EViewportColorVision, ViewportColorVision,
                      .DisplayName(FARO_TEXT("Ajustes", "ViewportColorVision", "Daltonismo"))
                          .Tooltip(FARO_TEXT("Ajustes", "ViewportColorVision.Ayuda", "Qué tipo de visión del color se simula o se corrige en la vista 3D."))) = EViewportColorVision::None;
        FARO_PROPERTY("Viewport", EViewportColorFilter, ViewportColorFilter,
                      .DisplayName(FARO_TEXT("Ajustes", "ViewportColorFilter", "Qué hacer con el daltonismo"))
                          .Tooltip(FARO_TEXT("Ajustes", "ViewportColorFilter.Ayuda", "Simular enseña lo que vería otra persona. Corregir separa los colores que se confunden."))) = EViewportColorFilter::Simulate;
        FARO_PROPERTY("Viewport", int32, ViewportLinePixels,
                      .DisplayName(FARO_TEXT("Ajustes", "ViewportLinePixels", "Grosor de los contornos de la vista 3D"))
                          .Tooltip(FARO_TEXT("Ajustes", "ViewportLinePixels.Ayuda", "Grosor de los contornos y las líneas de la vista 3D, en píxeles de la pantalla.")).Range(MinViewportLinePixels, MaxViewportLinePixels)) = DefaultViewportLinePixels;
        FARO_PROPERTY("Viewport", bool, bViewportAntiFlicker,
                      .DisplayName(FARO_TEXT("Ajustes", "bViewportAntiFlicker", "Evitar parpadeos en la vista 3D"))
                          .Tooltip(FARO_TEXT("Ajustes", "bViewportAntiFlicker.Ayuda", "Los cambios bruscos de brillo se hacen poco a poco."))) = false;
        FARO_PROPERTY("Viewport", bool, bViewportShadows,
                      .DisplayName(FARO_TEXT("Ajustes", "bViewportShadows", "Luces y sombras en la vista 3D"))
                          .Tooltip(FARO_TEXT("Ajustes", "bViewportShadows.Ayuda", "Dibuja la luz y las sombras de la escena. Sin ellas, la vista va más ligera."))) = true;
        FARO_PROPERTY("Viewport", bool, bViewportSkyAndFog,
                      .DisplayName(FARO_TEXT("Ajustes", "bViewportSkyAndFog", "Cielo y niebla en la vista 3D"))
                          .Tooltip(FARO_TEXT("Ajustes", "bViewportSkyAndFog.Ayuda", "Dibuja el cielo y la niebla. Sin ellos, el fondo es liso."))) = true;
        // Contornos de las formas de colisión (09C), que al jugar no se ven.
        FARO_PROPERTY("Viewport", bool, bViewportCollision,
                      .DisplayName(FARO_TEXT("Ajustes", "bViewportCollision", "Formas de colisión en la vista 3D"))
                          .Tooltip(FARO_TEXT("Ajustes", "bViewportCollision.Ayuda", "Dibuja el contorno de las formas de colisión, que al jugar no se ven."))) = true;
        // Edición con teclado (06B).
        FARO_PROPERTY("Viewport", EViewportTraversalOrder, ViewportTraversal,
                      .DisplayName(FARO_TEXT("Ajustes", "ViewportTraversal", "Orden de Tab en la vista 3D"))
                          .Tooltip(FARO_TEXT("Ajustes", "ViewportTraversal.Ayuda", "Con el foco en la vista 3D, Tab y Mayús+Tab recorren los actores: del más cercano a la cámara al más lejano, o por nombre."))) = EViewportTraversalOrder::Distance;
        FARO_PROPERTY("Viewport", int32, ViewportMoveStep,
                      .DisplayName(FARO_TEXT("Ajustes", "ViewportMoveStep", "Paso al mover con flechas"))
                          .Tooltip(FARO_TEXT("Ajustes", "ViewportMoveStep.Ayuda", "Distancia que mueve cada flecha o Re Pág/Av Pág con el gizmo de mover. Con Ctrl, la décima parte."))) = 10;
        FARO_PROPERTY("Viewport", int32, ViewportRotateStep,
                      .DisplayName(FARO_TEXT("Ajustes", "ViewportRotateStep", "Paso al girar"))
                          .Tooltip(FARO_TEXT("Ajustes", "ViewportRotateStep.Ayuda", "Ángulo que gira cada pulsación con el gizmo de rotar. Con Ctrl, la décima parte."))) = 15;
        FARO_PROPERTY("Viewport", int32, ViewportScaleStep,
                      .DisplayName(FARO_TEXT("Ajustes", "ViewportScaleStep", "Paso al escalar"))
                          .Tooltip(FARO_TEXT("Ajustes", "ViewportScaleStep.Ayuda", "Cuánto cambia la escala de un eje en cada pulsación con el gizmo de escalar. Con Ctrl, la décima parte."))) = 10;
        // Sonidos del viewport (06C), opcionales y apagados de serie. Solo suenan si además
        // están activados los sonidos de interfaz; cada uno acompaña a un texto anunciado.
        FARO_PROPERTY("Viewport", bool, bViewportSnapSound,
                      .DisplayName(FARO_TEXT("Ajustes", "bViewportSnapSound", "Tono al saltar de rejilla"))
                          .Tooltip(FARO_TEXT("Ajustes", "bViewportSnapSound.Ayuda", "Un tono corto cada vez que el gizmo salta al siguiente paso de la rejilla. Necesita Sonidos de interfaz."))) = false;    // tono al saltar de rejilla
        FARO_PROPERTY("Viewport", bool, bViewportOverlapSound,
                      .DisplayName(FARO_TEXT("Ajustes", "bViewportOverlapSound", "Aviso sonoro de solape entre actores"))
                          .Tooltip(FARO_TEXT("Ajustes", "bViewportOverlapSound.Ayuda", "Un tono grave cuando el actor movido se mete dentro de otro; el solape también se anuncia con texto. Necesita Sonidos de interfaz."))) = false; // aviso grave de solape
        FARO_PROPERTY("Viewport", bool, bViewportSpatialSound,
                      .DisplayName(FARO_TEXT("Ajustes", "bViewportSpatialSound", "Sonido espacial de la selección"))
                          .Tooltip(FARO_TEXT("Ajustes", "bViewportSpatialSound.Ayuda", "Al cambiar la selección suena un tono a la izquierda o a la derecha según dónde esté el actor, más agudo si está por encima de la cámara y más suave si está detrás o lejos. Necesita Sonidos de interfaz."))) = false; // dónde está la selección

        // Assets (08A): reimportar solo cuando otro programa cambia un archivo de origen.
        FARO_PROPERTY("Assets", bool, bAutoReimport,
                      .DisplayName(FARO_TEXT("Ajustes", "bAutoReimport", "Reimportar solo"))
                          .Tooltip(FARO_TEXT("Ajustes", "bAutoReimport.Ayuda", "Cuando otro programa cambia el archivo del que salió un asset, se vuelve a importar sin preguntar."))) = true;
        // Content Browser (08B): cuadrícula con miniaturas en vez de lista con columnas.
        FARO_PROPERTY("Assets", bool, bContentGrid,
                      .DisplayName(FARO_TEXT("Ajustes", "bContentGrid", "Content Browser en cuadrícula"))
                          .Tooltip(FARO_TEXT("Ajustes", "bContentGrid.Ayuda", "Enseña los assets en cuadrícula, con miniaturas, en vez de en una lista con columnas."))) = false;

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
