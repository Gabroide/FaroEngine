// LightComponent.h — ULightComponent: una luz direccional (sol), puntual o de foco.
//
// Una sola clase con un tipo (LightType) en vez de tres clases: en el editor se cambia el tipo en
// una lista, sin borrar y volver a crear el componente (y se lee mejor en voz alta: "luz, tipo
// foco"). La dirección es el eje X (delante) del componente.
//
// ApplyToLighting vuelca la luz en un Renderer::FSceneLighting: la primera direccional activa se
// convierte en el sol; las puntuales y focos se añaden a LocalLights (el renderer usa las
// Renderer::MaxLocalLights primeras encendidas).
#pragma once

#include "Components/SceneComponent.h"
#include "PropertyUnits.h"
#include "Lighting.h"
#include "Math/Color.h"

namespace Faro
{
    FARO_ENUM(ELightType, uint8, Directional, Point, Spot);

    [[nodiscard]] FText GetLightTypeDisplayName(ELightType Type);

    class ULightComponent : public USceneComponent
    {
        FARO_CLASS(ULightComponent, USceneComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "ULightComponent", "luz"),
                           FARO_TEXT("Tipos", "ULightComponent.Description",
                                     "Ilumina la escena: como el sol (direccional), una bombilla (puntual) o una linterna (foco)."))
    public:
        FARO_PROPERTY("Luz", ELightType, LightType,
                      .Tooltip(FARO_TEXT("Componente", "LightType.Tooltip", "Direccional, puntual o foco."))) = ELightType::Point;
        FARO_PROPERTY("Luz", FLinearColor, LightColor,
                      .Tooltip(FARO_TEXT("Componente", "LightColor.Tooltip", "Color de la luz."))) = FLinearColor::White;
        FARO_PROPERTY("Luz", float, Intensity,
                      .Min(0).Step(0.1f).Tooltip(FARO_TEXT("Componente", "Intensity.Tooltip", "Brillo de la luz."))) = 1.0f;
        FARO_PROPERTY("Luz", float, AttenuationRadius,
                      .Units(PropertyUnits::Centimeters()).Step(10)
                      .Min(1).Tooltip(FARO_TEXT("Componente", "AttenuationRadius.Tooltip",
                                                "Distancia en centímetros a la que la luz se apaga del todo (puntual y foco)."))) = 1000.0f;
        FARO_PROPERTY("Luz", float, InnerConeAngle,
                      .Units(PropertyUnits::Degrees())
                      .Range(0, 89).Tooltip(FARO_TEXT("Componente", "InnerConeAngle.Tooltip", "Semiángulo con luz plena, en grados (foco)."))) = 20.0f;
        FARO_PROPERTY("Luz", float, OuterConeAngle,
                      .Units(PropertyUnits::Degrees())
                      .Range(1, 89).Tooltip(FARO_TEXT("Componente", "OuterConeAngle.Tooltip", "Semiángulo donde la luz se apaga, en grados (foco)."))) = 30.0f;
        FARO_PROPERTY("Luz", bool, bCastShadows,
                      .Tooltip(FARO_TEXT("Componente", "bCastShadows.Tooltip", "Si es verdadero, proyecta sombras (solo el sol, por ahora)."))) = true;

        // Visible, activa y con intensidad mayor que cero.
        [[nodiscard]] bool IsLightEnabled() const;
        // Hacia dónde viaja la luz (el eje X del componente), normalizado.
        [[nodiscard]] FVector3 GetLightDirection() const { return GetForwardVector(); }

        // bSunAssigned: entrada/salida; si ya hay sol, una segunda direccional se ignora (con aviso
        // una vez por componente).
        void ApplyToLighting(Renderer::FSceneLighting& Lighting, bool& bSunAssigned) const;

    private:
        mutable bool bWarnedExtraSun = false;
    };
}
