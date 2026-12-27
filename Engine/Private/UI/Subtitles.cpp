// Subtitles.cpp — ver Subtitles.h.
#include "UI/Subtitles.h"

#include <algorithm>
#include <cmath>

#include "Components/SonarComponent.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(USubtitleBox);

    namespace
    {
        constexpr float MinDuration = 2.5f;
        constexpr float MaxDuration = 12.0f;
        constexpr float LettersPerSecond = 12.0f;
        constexpr float BaseTextSize = 22.0f; // unidades; más que el resto: se lee mirando a otro sitio
        constexpr float LinePadding = 8.0f;
        constexpr uint8 TranslucentAlpha = 191; // tres cuartos: sobre blanco puro aún queda en 7:1

        FSubtitleHandler& GetHandler()
        {
            static FSubtitleHandler Handler;
            return Handler;
        }

        // Letras y no bytes: en UTF-8 una vocal con tilde ocupa dos.
        [[nodiscard]] int32 CountLetters(const FString& Text)
        {
            return static_cast<int32>(std::ranges::count_if(Text.View(), [](char Byte) { return (static_cast<uint8>(Byte) & 0xC0u) != 0x80u; }));
        }
    }

    void SetSubtitleHandler(FSubtitleHandler Handler) { GetHandler() = std::move(Handler); }

    void ShowSubtitle(const FSubtitle& Subtitle)
    {
        if (Subtitle.Text.IsEmpty())
        {
            return;
        }
        if (const FSubtitleHandler Handler = GetHandler()) // copia: podría quitarse a sí mismo mientras se ejecuta
        {
            Handler(Subtitle);
        }
    }

    // --- FSubtitleQueue -------------------------------------------------------------------------

    float FSubtitleQueue::ComputeDuration(const FString& Text)
    {
        return FMath::Clamp(1.0f + static_cast<float>(CountLetters(Text)) / LettersPerSecond, MinDuration, MaxDuration);
    }

    void FSubtitleQueue::Add(const FSubtitle& Subtitle, const FGameAccessibilitySettings& Settings)
    {
        if (Subtitle.Text.IsEmpty() || !(Subtitle.bSound ? Settings.bSoundSubtitles : Settings.bSubtitles))
        {
            return;
        }
        FSubtitle Line = Subtitle;
        if (Line.Duration <= 0.0f)
        {
            Line.Duration = ComputeDuration(Line.Text);
        }
        if (!Line.Key.IsNone())
        {
            // En su sitio: si cambiara de fila cada vez que suena, no habría quien lo leyera.
            if (const auto Found = std::ranges::find(Active, Line.Key, &FSubtitle::Key); Found != Active.end())
            {
                *Found = std::move(Line);
                return;
            }
        }
        if (Active.size() >= MaxVisible)
        {
            // Antes un ruido que una frase.
            const auto Sound = std::ranges::find(Active, true, &FSubtitle::bSound);
            if (Sound == Active.end() && Line.bSound)
            {
                return;
            }
            Active.erase(Sound != Active.end() ? Sound : Active.begin());
        }
        Active.push_back(std::move(Line));
    }

    void FSubtitleQueue::Tick(float DeltaSeconds)
    {
        for (FSubtitle& Line : Active)
        {
            Line.Duration -= DeltaSeconds;
        }
        std::erase_if(Active, [](const FSubtitle& Line) { return Line.Duration <= 0.0f; });
    }

    FSubtitleLine MakeSubtitleLine(const FSubtitle& Subtitle, const FGameAccessibilitySettings& Settings, const FVector3& Listener, float Yaw)
    {
        FSubtitleLine Line;
        FString Prefix = Settings.bSubtitleSpeaker ? Subtitle.Speaker : FString();
        if (Settings.bSubtitleDirection && Subtitle.Location)
        {
            const FVector3 Offset = *Subtitle.Location - Listener;
            // Encima de uno mismo no hay dirección que valga.
            if (Offset.X * Offset.X + Offset.Y * Offset.Y > 50.0f * 50.0f)
            {
                Line.Angle = FMath::UnwindDegrees(FMath::RadiansToDegrees(std::atan2(Offset.Y, Offset.X)) - Yaw);
                const FString Direction = DescribeRelativeAngle(*Line.Angle);
                Prefix = Prefix.IsEmpty() ? Direction : FString::Printf("{}, {}", Prefix, Direction);
            }
        }
        const FString Text = Subtitle.bSound ? FString::Printf("[{}]", Subtitle.Text) : Subtitle.Text;
        Line.Text = Prefix.IsEmpty() ? Text : FString::Printf("{}: {}", Prefix, Text);
        return Line;
    }

    // --- USubtitleBox ---------------------------------------------------------------------------

    FString USubtitleBox::GetAccessibleName() const
    {
        FString Result = AccessibleName.ToString();
        for (const FSubtitleLine& Line : Lines)
        {
            Result += (Result.IsEmpty() ? FString() : FString(" ")) + Line.Text;
        }
        return Result;
    }

    Renderer::FUITextStyle USubtitleBox::GetStyle(const FWidgetContext& Context) const { return Context.TextStyle(BaseTextSize * FontScale, true); }

    FVector2 USubtitleBox::MeasureLine(const FWidgetContext& Context, const FSubtitleLine& Line, float MaxWidth) const
    {
        const Renderer::FUITextStyle Style = GetStyle(Context);
        const float Padding = 2.0f * Context.Px(LinePadding);
        const float Arrow = Line.Angle ? Style.Size * 1.5f : 0.0f;
        const FVector2 Text = Context.Measure(Line.Text, Style, MaxWidth - Padding - Arrow);
        return FVector2(Text.X + Padding + Arrow, Text.Y + Padding);
    }

    FVector2 USubtitleBox::OnMeasure(const FWidgetContext& Context, float MaxWidth)
    {
        FVector2 Total;
        for (const FSubtitleLine& Line : Lines)
        {
            const FVector2 Size = MeasureLine(Context, Line, MaxWidth);
            Total.X = FMath::Max(Total.X, Size.X);
            Total.Y += Size.Y;
        }
        return Total;
    }

    void USubtitleBox::OnPaint(const FWidgetPaint& Out) const
    {
        const FWidgetContext& Context = Out.Context;
        const FWidgetTheme& Theme = Context.Theme;
        const Renderer::FUITextStyle Style = GetStyle(Context);
        const float Padding = Context.Px(LinePadding);
        // En alto contraste, siempre el fondo de Windows: es lo que ha pedido quien lo usa.
        const ESubtitleBackground Back = Theme.bHighContrast ? ESubtitleBackground::Solid : Background;
        const FColor TextColor = Theme.bHighContrast ? Theme.Text : FColor::White;
        const FColor BackColor = Theme.bHighContrast ? Theme.Panel : FColor(0, 0, 0, Back == ESubtitleBackground::Translucent ? TranslucentAlpha : 255);

        // Los nuevos abajo. Si no caben todos, se pierden los de arriba, que son los más antiguos.
        float Bottom = GetGeometry().Bottom();
        for (auto It = Lines.rbegin(); It != Lines.rend(); ++It)
        {
            const FVector2 Size = MeasureLine(Context, *It, GetGeometry().Width);
            const FWidgetRect Row{GetGeometry().X + (GetGeometry().Width - Size.X) * 0.5f, Bottom - Size.Y, Size.X, Size.Y};
            if (Row.Y < GetGeometry().Y - 1.0f && It != Lines.rbegin())
            {
                break;
            }
            Bottom = Row.Y;
            if (Back != ESubtitleBackground::None)
            {
                Out.List.FillRect(Row, BackColor);
            }
            FWidgetRect Text = Row.Inflate(-Padding);
            const auto Draw = [&](FVector2 Offset, FColor Color)
            {
                FWidgetRect Place = Text;
                Place.X += Offset.X;
                Place.Y += Offset.Y;
                if (It->Angle)
                {
                    // Vista desde arriba: hacia arriba de la pantalla es hacia delante.
                    const float Radians = FMath::DegreesToRadians(*It->Angle);
                    const FVector2 Forward(std::sin(Radians), -std::cos(Radians));
                    const FVector2 Side(-Forward.Y, Forward.X);
                    const float Half = Style.Size * 0.5f;
                    const FVector2 Center(Place.X + Half, Place.Y + Place.Height * 0.5f);
                    const FVector2 Tip = Center + Forward * Half;
                    const float Thickness = Style.Size * 0.14f;
                    Out.List.Line(Center - Forward * Half, Tip, Color, Thickness);
                    Out.List.Line(Tip, Tip - Forward * (Half * 0.8f) + Side * (Half * 0.6f), Color, Thickness);
                    Out.List.Line(Tip, Tip - Forward * (Half * 0.8f) - Side * (Half * 0.6f), Color, Thickness);
                    Place.X += Style.Size * 1.5f;
                    Place.Width -= Style.Size * 1.5f;
                }
                Out.List.Text(Place, It->Text, Style, Color);
            };
            if (Back == ESubtitleBackground::None)
            {
                // Sin fondo, un contorno negro: letra blanca sobre un cielo claro no se vería.
                const float Edge = FMath::Max(Context.Px(2.0f), 1.0f);
                for (const FVector2 Offset : {FVector2(-Edge, 0), FVector2(Edge, 0), FVector2(0, -Edge), FVector2(0, Edge), FVector2(-Edge, -Edge),
                                              FVector2(Edge, -Edge), FVector2(-Edge, Edge), FVector2(Edge, Edge)})
                {
                    Draw(Offset, FColor::Black);
                }
            }
            Draw(FVector2(), TextColor);
        }
    }
}
