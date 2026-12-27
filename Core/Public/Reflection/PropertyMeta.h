// PropertyMeta.h — metadatos de propiedades y funciones reflejadas.
//
// Los metadatos existen sobre todo por accesibilidad: el editor los usa para que un lector de
// pantalla diga "Vida máxima, 100 puntos, mínimo 0, máximo 500" en lugar de "MaxHealth, 100".
//  - DisplayName: nombre legible y traducible. Si falta, se deriva del identificador
//    ("MaxHealth" → "Max Health") y se busca en las tablas con el nombre de la clase como
//    espacio de nombres, así se puede traducir sin tocar el código.
//  - Tooltip: descripción larga (se expone como HelpText por UI Automation).
//  - Units: unidades en palabras completas ("centímetros", no "cm"): un lector de pantalla
//    lee mal las abreviaturas.
//  - AssetExtensions: la propiedad es una referencia a un archivo de contenido.
//  - Min, Max, Step: rango y paso para los controles numéricos (RangeValue en UIA).
//
// Se escriben encadenados dentro de FARO_PROPERTY:
//   FARO_PROPERTY("Salud", float, MaxHealth, .Units(FARO_TEXT("Unidades", "Puntos", "puntos")).Range(0, 500).Step(10))
#pragma once

#include <initializer_list>
#include <optional>
#include <utility>
#include <vector>

#include "String/Name.h"
#include "String/Text.h"

namespace Faro
{
    struct FPropertyMeta
    {
        FText DisplayNameText;
        FText TooltipText;
        FText UnitsText;
        std::optional<double> MinValue;
        std::optional<double> MaxValue;
        std::optional<double> StepValue;
        // No vacío = la propiedad (FString) es la ruta de un asset con una de estas extensiones,
        // separadas por ";" ("gltf;obj"). El editor ofrece un buscador además del texto.
        FString AssetExtensionList;
        FString AssetTypeList;
        bool bReadOnly = false;
        // Se guarda y se deshace como las demás, pero el panel Detalles no la enseña: se cambia en
        // otro sitio (el nombre y la carpeta de un actor, en el World Outliner).
        bool bHiddenInDetails = false;
        // De una estructura: sus campos se enseñan sin el nombre de ella delante («Relleno» y no «Ranura, Relleno»).
        bool bInlineInDetails = false;
        // De una estructura en línea: cada campo va a su propia categoría, no a la de ella (los ajustes, 14B).
        bool bFieldCategories = false;

        // Constructores encadenables (estilo "builder").
        FPropertyMeta& DisplayName(FText Text)
        {
            DisplayNameText = std::move(Text);
            return *this;
        }
        FPropertyMeta& Tooltip(FText Text)
        {
            TooltipText = std::move(Text);
            return *this;
        }
        FPropertyMeta& Units(FText Text)
        {
            UnitsText = std::move(Text);
            return *this;
        }
        FPropertyMeta& Min(double Value)
        {
            MinValue = Value;
            return *this;
        }
        FPropertyMeta& Max(double Value)
        {
            MaxValue = Value;
            return *this;
        }
        FPropertyMeta& Range(double InMin, double InMax)
        {
            MinValue = InMin;
            MaxValue = InMax;
            return *this;
        }
        FPropertyMeta& Step(double Value)
        {
            StepValue = Value;
            return *this;
        }
        FPropertyMeta& AssetExtensions(FString Extensions)
        {
            AssetExtensionList = std::move(Extensions);
            return *this;
        }
        // Con "fasset" entre las extensiones: qué tipos de asset valen ("Sound;SoundCue"). Vacío = todos.
        FPropertyMeta& AssetTypes(FString Types)
        {
            AssetTypeList = std::move(Types);
            return *this;
        }
        // Visible en el editor pero no editable (SetValue lo rechaza).
        FPropertyMeta& ReadOnly()
        {
            bReadOnly = true;
            return *this;
        }
        FPropertyMeta& Inline()
        {
            bInlineInDetails = true;
            return *this;
        }
        FPropertyMeta& InlineByCategory()
        {
            bInlineInDetails = true;
            bFieldCategories = true;
            return *this;
        }
        FPropertyMeta& HideInDetails()
        {
            bHiddenInDetails = true;
            return *this;
        }
    };

    struct FFunctionMeta
    {
        FText DisplayNameText;
        FText TooltipText;
        // Nombres de los parámetros (C++ no los conserva en el tipo de la función).
        std::vector<FName> ParameterNames;

        FFunctionMeta& DisplayName(FText Text)
        {
            DisplayNameText = std::move(Text);
            return *this;
        }
        FFunctionMeta& Tooltip(FText Text)
        {
            TooltipText = std::move(Text);
            return *this;
        }
        FFunctionMeta& Params(std::initializer_list<const char*> Names)
        {
            ParameterNames.assign(Names.begin(), Names.end());
            return *this;
        }
    };
}
