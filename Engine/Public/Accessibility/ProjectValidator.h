// ProjectValidator.h — busca en un proyecto lo que dejaría fuera a algún jugador (12D).
//
//   Interfaces: controles sin nombre para el lector, textos que no se dirán, y letra con poco contraste o sin fondo.
//   Controles:  acciones que no se pueden cambiar de tecla, a medias o que faltan en el teclado, el ratón o el mando,
//               y teclas que chocan o que ya son de otro.
//   Niveles:    metas sin nombre o que no se oyen, sonidos sin subtítulo y obstáculos que se anunciarían con un nombre técnico.
//
// No sustituye a probar el juego con un lector de pantalla: encuentra los fallos que se pueden encontrar solos, que son
// los que más se repiten. Cada problema dice dónde está, qué pasa y cómo se arregla.
//
// Lo usan la orden Herramientas > Comprobar accesibilidad del editor, el empaquetado y Editor.exe --validar, para los scripts.
// Crea objetos: solo desde el hilo principal.
#pragma once

#include <filesystem>

#include "Input/InputConfig.h"
#include "UI/Widget.h"

namespace Faro
{
    class FAssetRegistry;
    class UWorld;
    struct FProjectFile;

    struct FValidationIssue
    {
        bool bError = true; // falso = aviso: puede estar bien, pero hay que mirarlo
        FString Where;      // «Interfaz /Game/Menu, Caja, BotonJugar»
        FString Problem;
        FString Fix;
    };

    struct FValidationReport
    {
        TArray<FValidationIssue> Issues;
        TArray<FString> Exceptions; // lo que el proyecto da por bueno, con su motivo
        int32 InterfaceCount = 0;
        int32 LevelCount = 0;
        int32 WidgetCount = 0;
        int32 ActionCount = 0;

        [[nodiscard]] int32 GetErrorCount() const;
        [[nodiscard]] int32 GetWarningCount() const;
        // Una frase: qué se ha mirado y qué se ha encontrado.
        [[nodiscard]] FString Summarize() const;
        // Markdown que también se entiende leído tal cual: títulos, y un párrafo por problema.
        [[nodiscard]] FString ToText() const;
    };

    // Contraste mínimo de WCAG 2: 4,5:1, o 3:1 con letra grande (24 unidades, o 18,66 en negrita).
    inline constexpr float MinTextContrast = 4.5f;
    inline constexpr float MinLargeTextContrast = 3.0f;
    // Entre dos colores que pueden ser translúcidos. Detrás del fondo puede haber cualquier cosa: se toma el peor caso.
    [[nodiscard]] float ComputeWorstContrast(FColor Text, FColor Background);

    // Root y todo lo que contiene, también lo oculto: se enseñará en algún momento.
    void ValidateWidgets(const UWidget& Root, const FString& Where, FValidationReport& Out);
    void ValidateInputConfig(const FInputConfig& Config, FValidationReport& Out);
    // Un nivel cargado, sin jugarlo. bStartLevel: es el primero del juego, y por tanto el que tiene que explicar qué hacer.
    void ValidateLevel(const UWorld& World, const FString& Where, bool bStartLevel, FValidationReport& Out);
    // Todas las interfaces registradas, el archivo de controles y, si se da el proyecto, sus niveles. Mira lo guardado en disco.
    [[nodiscard]] FValidationReport ValidateProject(const FAssetRegistry& Registry, const std::filesystem::path& InputConfigFile,
                                                    const FProjectFile* Project = nullptr);
}
