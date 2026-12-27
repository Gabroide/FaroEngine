// Subtitles.h — subtítulos: qué se oye, quién lo dice y de dónde viene (12D).
//
//     ShowSubtitle({.Speaker = "Farera", .Text = "Sube, está abierto.", .Location = Door->GetActorLocation()});
//
// Desde un grafo: el nodo ShowSubtitle de cualquier actor, que usa el sitio del actor.
//
// El juego solo cuenta lo que se oye. Quien lo ejecuta los guarda en un FSubtitleQueue y los dibuja con un
// USubtitleBox según lo que eligió el jugador (FGameAccessibilitySettings).
//
// Un subtítulo repite por escrito algo que ya SUENA, así que no se manda al lector de pantalla: se oiría dos
// veces. Si no hay voz grabada, hace falta además AnnounceToPlayer.
#pragma once

#include <functional>
#include <optional>

#include "Accessibility/GameAccessibilitySettings.h"
#include "Math/Vector3.h"
#include "UI/Widget.h"

namespace Faro
{
    struct FSubtitle
    {
        FString Speaker; // vacío = no se sabe o no hace falta
        FString Text;
        std::optional<FVector3> Location; // sin sitio (una voz en off) no se dice la dirección
        float Duration = 0.0f;            // segundos; 0 = lo que se tarda en leerlo con calma
        bool bSound = false;              // un ruido y no una voz: se escribe entre corchetes
        // El mismo sonido otra vez pone al día su línea en vez de añadir otra. Vacío = siempre una nueva.
        FName Key;
    };

    using FSubtitleHandler = std::function<void(const FSubtitle& Subtitle)>;
    // Lo pone quien ejecuta el juego; vacío para quitarlo antes de destruir lo que use.
    void SetSubtitleHandler(FSubtitleHandler Handler);
    // Sin nadie que los atienda (las pruebas, el editor) no hace nada. Solo desde el hilo del juego.
    void ShowSubtitle(const FSubtitle& Subtitle);

    class FSubtitleQueue
    {
    public:
        static constexpr size_t MaxVisible = 4;

        // Lo que el jugador ha apagado no entra.
        void Add(const FSubtitle& Subtitle, const FGameAccessibilitySettings& Settings);
        // Tiempo de juego: en pausa no se pierden, y a cámara lenta duran más.
        void Tick(float DeltaSeconds);
        void Clear() { Active.clear(); }
        // Del más antiguo al más nuevo.
        [[nodiscard]] const TArray<FSubtitle>& GetActive() const noexcept { return Active; }
        // Unas 12 letras por segundo, más despacio que en el cine, y nunca menos de 2 segundos y medio.
        [[nodiscard]] static float ComputeDuration(const FString& Text);

    private:
        TArray<FSubtitle> Active; // Duration es lo que le queda
    };

    struct FSubtitleLine
    {
        FString Text; // "Farera, a la derecha: Sube." ya compuesto
        // Hacia dónde apunta la flecha: 0 = delante, 90 = a la derecha. Sin valor = sin flecha.
        std::optional<float> Angle;
    };

    // Desde dónde se escucha: Yaw en grados.
    [[nodiscard]] FSubtitleLine MakeSubtitleLine(const FSubtitle& Subtitle, const FGameAccessibilitySettings& Settings, const FVector3& Listener, float Yaw);

    // Dibuja las líneas. También sirve de muestra dentro del menú de opciones.
    class USubtitleBox : public UWidget
    {
        FARO_CLASS(USubtitleBox, UWidget)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "USubtitleBox", "subtítulos"),
                           FARO_TEXT("Tipos", "USubtitleBox.Description", "Muestra por escrito lo que se oye."))
    public:
        TArray<FSubtitleLine> Lines;
        float FontScale = 1.0f;
        ESubtitleBackground Background = ESubtitleBackground::Solid;

        [[nodiscard]] EWidgetRole GetRole() const override { return EWidgetRole::Text; }
        [[nodiscard]] FString GetAccessibleName() const override;

    protected:
        [[nodiscard]] FVector2 OnMeasure(const FWidgetContext& Context, float MaxWidth) override;
        void OnPaint(const FWidgetPaint& Out) const override;

    private:
        [[nodiscard]] Renderer::FUITextStyle GetStyle(const FWidgetContext& Context) const;
        [[nodiscard]] FVector2 MeasureLine(const FWidgetContext& Context, const FSubtitleLine& Line, float MaxWidth) const;
    };
}
