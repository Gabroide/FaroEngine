// ProjectValidator.cpp — ver ProjectValidator.h.
#include "Accessibility/ProjectValidator.h"

#include <algorithm>
#include <cmath>

#include "Assets/AssetRegistry.h"
#include "Components/AudioComponent.h"
#include "Components/PrimitiveComponent.h"
#include "FileSystem/VirtualFileSystem.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/World.h"
#include "Input/InputRemapping.h"
#include "Json/Json.h"
#include "Project/ProjectActors.h"
#include "Project/ProjectFile.h"
#include "UI/ControlWidgets.h"
#include "UI/PanelWidgets.h"
#include "UI/WidgetAsset.h"

namespace Faro
{
    namespace
    {
        constexpr float LargeText = 24.0f;
        constexpr float LargeBoldText = 18.66f;

        // Se mezcla sobre los valores sRGB, sin pasar a lineal, porque así lo hace el dibujo de la interfaz.
        [[nodiscard]] FColor Blend(FColor Over, FColor Under)
        {
            const auto Mix = [&Over](uint8 A, uint8 B) { return static_cast<uint8>((A * Over.A + B * (255 - Over.A) + 127) / 255); };
            return FColor(Mix(Over.R, Under.R), Mix(Over.G, Under.G), Mix(Over.B, Under.B));
        }

        // «4,6:1», redondeado hacia abajo: un 4,49 no debe leerse como 4,5.
        [[nodiscard]] FString DescribeRatio(float Ratio)
        {
            const int32 Tenths = static_cast<int32>(std::floor(Ratio * 10.0f));
            return FormatText(FARO_TEXT("Validador", "Relacion", "{},{} a 1"), Tenths / 10, Tenths % 10);
        }

        // La letra que un widget pinta directamente sobre el panel que lo contiene.
        void CheckContrast(const UWidget& Widget, FColor Letter, float Size, bool bBold, const FString& Where, FValidationReport& Out)
        {
            const FWidgetTheme Theme;
            const UPanelWidget* Panel = Widget.GetParent();
            while (Panel != nullptr && !Panel->bDrawBackground)
            {
                Panel = Panel->GetParent();
            }
            if (Panel == nullptr)
            {
                Out.Issues.push_back({.bError = false,
                                      .Where = Where,
                                      .Problem = FARO_TEXT("Validador", "SinFondo", "El texto no tiene ningún fondo detrás: según la escena, puede no leerse.").ToString(),
                                      .Fix = FARO_TEXT("Validador", "SinFondoArreglo", "Mételo en un panel con «Dibujar el fondo» activado.").ToString()});
                return;
            }
            const FColor Back = Panel->bCustomBackground ? Panel->BackgroundColor.ToFColor() : Theme.Panel;
            const float Needed = Size >= LargeText || (bBold && Size >= LargeBoldText) ? MinLargeTextContrast : MinTextContrast;
            if (const float Ratio = ComputeWorstContrast(Letter, Back); Ratio < Needed)
            {
                Out.Issues.push_back(
                    {.Where = Where,
                     .Problem = FormatText(FARO_TEXT("Validador", "PocoContraste", "La letra y su fondo contrastan {}, y hace falta {}."), DescribeRatio(Ratio),
                                           DescribeRatio(Needed)),
                     .Fix = Back.A < 255 || Letter.A < 255
                                ? FARO_TEXT("Validador", "PocoContrasteOpaco", "Haz opacos los dos colores, o aclara uno y oscurece el otro.").ToString()
                                : FARO_TEXT("Validador", "PocoContrasteArreglo", "Aclara uno de los dos colores y oscurece el otro, o quita los colores propios.")
                                      .ToString()});
            }
        }

        // Las direcciones de un eje que tienen tecla: +X, -X, +Y, -Y.
        struct FDirections
        {
            bool Covered[4] = {};
            bool bAny = false;

            void Add(const FInputBindingDesc& Binding, FKey Key)
            {
                bAny = true;
                const size_t Axis = Binding.Modifiers.bToYAxis ? 2 : 0;
                const bool bNegative = Binding.Modifiers.bInvert != (Binding.Modifiers.Scale < 0.0f);
                const bool bTrigger = Key == EKeys::GamepadLeftTrigger || Key == EKeys::GamepadRightTrigger;
                const bool bBoth = Key.IsAxis() && !bTrigger; // una palanca va a los dos lados
                Covered[Axis] = Covered[Axis] || bBoth || !bNegative;
                Covered[Axis + 1] = Covered[Axis + 1] || bBoth || bNegative;
            }
            // Un dispositivo sin ninguna tecla es otro problema, que ya se dice aparte.
            [[nodiscard]] bool IsIncomplete(EInputValueType Type) const
            {
                const int32 Needed = Type == EInputValueType::Axis2D ? 4 : 2;
                return bAny && !std::all_of(Covered, Covered + Needed, [](bool bCovered) { return bCovered; });
            }
        };
    }

    // --- Informe --------------------------------------------------------------------------------

    int32 FValidationReport::GetErrorCount() const { return static_cast<int32>(std::ranges::count(Issues, true, &FValidationIssue::bError)); }
    int32 FValidationReport::GetWarningCount() const { return static_cast<int32>(Issues.size()) - GetErrorCount(); }

    FString FValidationReport::Summarize() const
    {
        const FString Checked =
            FormatText(FARO_TEXT("Validador", "Mirado", "Interfaces: {}. Widgets: {}. Acciones: {}. Niveles: {}."), InterfaceCount, WidgetCount, ActionCount, LevelCount);
        const FString Found = Issues.empty() ? FARO_TEXT("Validador", "TodoBien", "No se ha encontrado ningún problema.").ToString()
                                             : FormatText(FARO_TEXT("Validador", "Encontrado", "Errores: {}. Avisos: {}."), GetErrorCount(), GetWarningCount());
        return FString::Printf("{} {}", Found, Checked);
    }

    FString FValidationReport::ToText() const
    {
        FString Text = FString::Printf("# {}\n\n{}\n", FARO_TEXT("Validador", "Titulo", "Informe de accesibilidad"), Summarize());
        for (const bool bErrors : {true, false})
        {
            if ((bErrors ? GetErrorCount() : GetWarningCount()) == 0)
            {
                continue;
            }
            Text += FString::Printf("\n## {}\n", bErrors ? FARO_TEXT("Validador", "Errores", "Errores") : FARO_TEXT("Validador", "Avisos", "Avisos"));
            int32 Number = 0;
            for (const FValidationIssue& Issue : Issues)
            {
                if (Issue.bError == bErrors)
                {
                    Text += FString::Printf("\n{}. {}.\n   {}\n   {} {}\n", ++Number, Issue.Where, Issue.Problem,
                                            FARO_TEXT("Validador", "Arreglo", "Solución:"), Issue.Fix);
                }
            }
        }
        if (!Exceptions.empty())
        {
            Text += FString::Printf("\n## {}\n\n", FARO_TEXT("Validador", "Excepciones", "Excepciones que el proyecto da por buenas"));
            for (const FString& Exception : Exceptions)
            {
                Text += FString::Printf("- {}\n", Exception);
            }
        }
        Text += FString::Printf("\n{}\n", FARO_TEXT("Validador", "NoBasta",
                                                    "Esta comprobación no sustituye a jugar con el teclado, con el mando y con un lector de pantalla."));
        return Text;
    }

    // --- Interfaces -----------------------------------------------------------------------------

    float ComputeWorstContrast(FColor Text, FColor Background)
    {
        // Entre negro y blanco, el contraste con un fondo translúcido cambia siempre en el mismo sentido o cruza la letra:
        // con los grises intermedios se ve también ese cruce.
        float Worst = 21.0f;
        for (int32 Gray = 0; Gray <= 255; Gray += 15)
        {
            const uint8 Level = static_cast<uint8>(Gray);
            const FColor Back = Blend(Background, FColor(Level, Level, Level));
            Worst = FMath::Min(Worst, FLinearColor::ContrastRatio(Blend(Text, Back).ToLinear(), Back.ToLinear()));
            if (Background.A == 255)
            {
                break;
            }
        }
        return Worst;
    }

    void ValidateWidgets(const UWidget& Root, const FString& Where, FValidationReport& Out)
    {
        ++Out.WidgetCount;
        const FString Here = FString::Printf("{}, {}", Where, Root.GetName());
        if (const FString Problem = GetWidgetAccessibilityProblem(Root); !Problem.IsEmpty())
        {
            Out.Issues.push_back(
                {.Where = Here,
                 .Problem = Problem,
                 .Fix = Root.bDecorative
                            ? FARO_TEXT("Validador", "AdornoArreglo", "Desactiva «Solo es un adorno» en Detalles y dale un nombre.").ToString()
                            : FARO_TEXT("Validador", "SinNombreArreglo", "Escribe su texto o su «Nombre accesible» en Detalles. Si no aporta nada, márcalo como adorno.")
                                  .ToString()});
        }
        else if (Root.bDecorative && !Root.GetAccessibleName().IsEmpty() && (Root.GetRole() == EWidgetRole::Text || Root.GetRole() == EWidgetRole::ProgressBar))
        {
            // Puede ser a propósito (una letra suelta de un dibujo), pero si informa de algo, solo se entera quien ve.
            Out.Issues.push_back({.bError = false,
                                  .Where = Here,
                                  .Problem = FARO_TEXT("Validador", "AdornoConTexto", "Enseña un texto, pero está marcado como adorno: un lector no lo dirá.").ToString(),
                                  .Fix = FARO_TEXT("Validador", "AdornoConTextoArreglo", "Desactiva «Solo es un adorno» en Detalles, salvo que el texto se repita en otro sitio.")
                                             .ToString()});
        }
        const FWidgetTheme Theme;
        if (const UTextBlock* const Text = Cast<const UTextBlock>(&Root))
        {
            if (!Text->Text.IsEmpty())
            {
                CheckContrast(Root, Text->bCustomColor ? Text->Color.ToFColor() : Theme.Text, Text->TextSize > 0.0f ? Text->TextSize : Theme.TextSize, Text->bBold, Here, Out);
            }
        }
        else if (const ULabeledWidget* const Labeled = Cast<const ULabeledWidget>(&Root); Labeled != nullptr && Root.GetRole() != EWidgetRole::Button)
        {
            // El botón escribe en su propio marco; los demás, su etiqueta va directamente sobre el panel.
            if (!Labeled->Label.IsEmpty())
            {
                CheckContrast(Root, Theme.Text, Theme.TextSize, false, Here, Out);
            }
        }
        for (int32 Index = 0; Index < Root.GetChildCount(); ++Index)
        {
            if (const UWidget* const Child = Root.GetChildAt(Index))
            {
                ValidateWidgets(*Child, Here, Out);
            }
        }
    }

    // --- Controles ------------------------------------------------------------------------------

    void ValidateInputConfig(const FInputConfig& Config, FValidationReport& Out)
    {
        struct FUse
        {
            const FInputContextDesc* Context;
            const FInputBindingDesc* Binding;
            FKey Key;
        };
        TArray<FUse> Uses;
        const auto Report = [&Out](const FString& Where, const FText& Problem, const FText& Fix)
        { Out.Issues.push_back({.Where = Where, .Problem = Problem.ToString(), .Fix = Fix.ToString()}); };

        for (const FInputContextDesc& Context : Config.Contexts)
        {
            for (const FInputBindingDesc& Binding : Context.Bindings)
            {
                const FKey Key = FKey::FromName(Binding.Key.View());
                const FString Where = FormatText(FARO_TEXT("Validador", "DondeTecla", "Controles, {}, tecla {}"), Binding.Action, Binding.Key);
                if (Config.FindAction(Binding.Action) == nullptr)
                {
                    Report(Where, FARO_TEXT("Validador", "AccionNoExiste", "La acción no está en la lista de acciones: la tecla no hace nada."),
                           FARO_TEXT("Validador", "AccionNoExisteArreglo", "Corrige el nombre de la acción o añádela."));
                }
                if (!Key.IsValid())
                {
                    Report(Where, FARO_TEXT("Validador", "TeclaNoExiste", "Esa tecla no existe."),
                           FARO_TEXT("Validador", "TeclaNoExisteArreglo", "Usa un nombre de tecla conocido, como «SpaceBar» o «Gamepad_A»."));
                    continue;
                }
                if (Config.IsReserved(Key))
                {
                    Report(Where, FARO_TEXT("Validador", "TeclaReservada", "Esa tecla se la queda el sistema o la ventana del juego: la acción no la recibirá siempre."),
                           FARO_TEXT("Validador", "TeclaReservadaArreglo", "Elige otra que no esté en «ReservedKeys», en el archivo de controles."));
                }
                else if (IsScreenReaderKey(Key))
                {
                    Out.Issues.push_back(
                        {.bError = false,
                         .Where = Where,
                         .Problem = FARO_TEXT("Validador", "TeclaDelLector", "Los lectores de pantalla usan esa tecla: quien juegue con uno la pulsará para otra cosa.").ToString(),
                         .Fix = FARO_TEXT("Validador", "TeclaDelLectorArreglo", "Elige otra que no sea Control, Insertar ni Bloqueo de mayúsculas.").ToString()});
                }
                // Dentro del juego o dentro de los menús: nunca se usan a la vez.
                const auto Same = std::ranges::find_if(Uses, [&](const FUse& Use) { return Use.Key == Key && Use.Context->bInterface == Context.bInterface; });
                if (Same != Uses.end() && Same->Binding->Action != Binding.Action)
                {
                    Out.Issues.push_back({.Where = Where,
                                          .Problem = FormatText(FARO_TEXT("Validador", "TeclaRepetida", "La misma tecla hace también {}."), Same->Binding->Action),
                                          .Fix = FARO_TEXT("Validador", "TeclaRepetidaArreglo", "Da otra tecla a una de las dos.").ToString()});
                }
                Uses.push_back({&Context, &Binding, Key});
            }
        }

        for (const FInputActionDesc& Action : Config.Actions)
        {
            ++Out.ActionCount;
            const FString Name = Action.DisplayName.IsEmpty() ? Action.Name.ToString() : Action.DisplayName.ToString();
            const FString Where = FormatText(FARO_TEXT("Validador", "DondeAccion", "Controles, acción {}"), Name);
            if (Action.DisplayName.IsEmpty())
            {
                Report(Where, FARO_TEXT("Validador", "AccionSinNombre", "La acción no tiene un nombre que enseñar en las opciones."),
                       FARO_TEXT("Validador", "AccionSinNombreArreglo", "Rellena DisplayName en el archivo de controles."));
            }
            bool bUsed = false;
            bool bKeyboard = false;
            bool bGamepad = false;
            bool bMouse = false;
            FDirections Keyboard;
            FDirections Gamepad;
            bool bFixed = false;
            for (const FUse& Use : Uses)
            {
                if (Use.Binding->Action != Action.Name)
                {
                    continue;
                }
                bUsed = true;
                bKeyboard = bKeyboard || Use.Key.GetDevice() == EKeyDevice::Keyboard;
                bGamepad = bGamepad || Use.Key.GetDevice() == EKeyDevice::Gamepad;
                // En los menús, el ratón señala y pulsa: no necesita una tecla para cada cosa.
                bMouse = bMouse || Use.Key.GetDevice() == EKeyDevice::Mouse || Use.Context->bInterface;
                bFixed = bFixed || !Use.Binding->bRemappable;
                if (Use.Key.GetDevice() != EKeyDevice::Mouse)
                {
                    (Use.Key.GetDevice() == EKeyDevice::Keyboard ? Keyboard : Gamepad).Add(*Use.Binding, Use.Key);
                }
            }
            if (!bUsed)
            {
                Report(Where, FARO_TEXT("Validador", "AccionSinTeclas", "No tiene ninguna tecla, y sin ella el jugador no puede ponerle otra."),
                       FARO_TEXT("Validador", "AccionSinTeclasArreglo", "Asígnale una tecla en algún contexto, o quita la acción."));
                continue;
            }
            // Antes de las excepciones: «hay otra manera» no explica que falte media acción.
            if (Action.Type != EInputValueType::Digital && (Keyboard.IsIncomplete(Action.Type) || Gamepad.IsIncomplete(Action.Type)))
            {
                Report(Where,
                       Keyboard.IsIncomplete(Action.Type) ? FARO_TEXT("Validador", "FaltanDireccionesTeclado", "Con el teclado no se puede ir en todas las direcciones.")
                                                          : FARO_TEXT("Validador", "FaltanDireccionesMando", "Con el mando no se puede ir en todas las direcciones."),
                       FARO_TEXT("Validador", "FaltanDireccionesArreglo", "Asigna una tecla a cada dirección: «bInvert» da la contraria y «bToYAxis», las verticales."));
            }
            const bool bComplete = bKeyboard && bGamepad && bMouse && !bFixed;
            if (!Action.Exception.IsEmpty())
            {
                if (!bComplete)
                {
                    Out.Exceptions.push_back(FString::Printf("{}: {}", Name, Action.Exception));
                }
                continue;
            }
            const FText Explain =
                FARO_TEXT("Validador", "OExcepcion", "Si hay otra manera de hacerlo, explícala en «Exception» en el archivo de controles.");
            if (bFixed)
            {
                Out.Issues.push_back({.Where = Where,
                                      .Problem = FARO_TEXT("Validador", "NoRemapeable", "El jugador no puede cambiar su tecla.").ToString(),
                                      .Fix = FString::Printf("{} {}", FARO_TEXT("Validador", "NoRemapeableArreglo", "Quita «bRemappable: false»."), Explain)});
            }
            if (!bKeyboard)
            {
                Out.Issues.push_back({.Where = Where,
                                      .Problem = FARO_TEXT("Validador", "SinTeclado", "No se puede hacer con el teclado.").ToString(),
                                      .Fix = FString::Printf("{} {}", FARO_TEXT("Validador", "SinTecladoArreglo", "Asígnale también una tecla."), Explain)});
            }
            if (!bMouse)
            {
                Out.Issues.push_back({.Where = Where,
                                      .Problem = FARO_TEXT("Validador", "SinRaton", "No se puede hacer con el ratón.").ToString(),
                                      .Fix = FString::Printf("{} {}", FARO_TEXT("Validador", "SinRatonArreglo", "Asígnale también un botón del ratón."), Explain)});
            }
            if (!bGamepad)
            {
                Out.Issues.push_back({.Where = Where,
                                      .Problem = FARO_TEXT("Validador", "SinMando", "No se puede hacer con el mando.").ToString(),
                                      .Fix = FString::Printf("{} {}", FARO_TEXT("Validador", "SinMandoArreglo", "Asígnale también un botón del mando."), Explain)});
            }
        }
    }

    // --- Niveles --------------------------------------------------------------------------------

    void ValidateLevel(const UWorld& World, const FString& Where, bool bStartLevel, FValidationReport& Out)
    {
        ++Out.LevelCount;
        const auto Report = [&Out](bool bError, const FString& Place, const FString& Problem, const FText& Fix)
        { Out.Issues.push_back({.bError = bError, .Where = Place, .Problem = Problem, .Fix = Fix.ToString()}); };
        const auto InLevel = [&Where](const AActor& Actor) { return FString::Printf("{}, {}", Where, Actor.GetActorLabel()); };

        // Igual que FProjectGame: mandan las primeras reglas y el primer inicio, y las metas van por su número.
        const ALevelRules* Rules = nullptr;
        const APlayerStart* Start = nullptr;
        TArray<const AGoalPoint*> Goals;
        TArray<FString> Unnamed;
        for (const AActor* const Actor : World.GetAllActors())
        {
            const auto* const FoundRules = Cast<const ALevelRules>(Actor);
            const auto* const FoundStart = Cast<const APlayerStart>(Actor);
            Rules = Rules == nullptr ? FoundRules : Rules;
            Start = Start == nullptr ? FoundStart : Start;
            if (const auto* const Goal = Cast<const AGoalPoint>(Actor))
            {
                Goals.push_back(Goal); // lo suyo se mira después, en orden
                continue;
            }
            bool bBlocks = false;
            for (const UActorComponent* const Component : Actor->GetComponents())
            {
                if (const auto* const Body = Cast<const UPrimitiveComponent>(Component))
                {
                    bBlocks = bBlocks || Body->CollisionProfile == Physics::ECollisionProfile::BlockAll ||
                              Body->CollisionProfile == Physics::ECollisionProfile::BlockAllDynamic ||
                              Body->CollisionProfile == Physics::ECollisionProfile::PhysicsActor;
                }
                const auto* const Sound = Cast<const UAudioComponent>(Component);
                if (Sound == nullptr)
                {
                    continue;
                }
                const auto* const Beacon = Cast<const UAudioBeaconComponent>(Component);
                if (Beacon != nullptr && Beacon->BeaconName.IsEmpty())
                {
                    Report(false, InLevel(*Actor), FARO_TEXT("Validador", "BalizaAnonima", "La baliza sonora no tiene nombre: no se puede decir qué señala.").ToString(),
                           FARO_TEXT("Validador", "BalizaAnonimaArreglo", "Escribe BeaconName en Detalles, por ejemplo «Salida»."));
                }
                // La música no informa de nada que haya que leer. Una baliza suena aunque no tenga sonido elegido.
                if (Sound->SubtitleText.IsEmpty() && Sound->Group != Audio::EAudioGroup::Music && (Beacon != nullptr || !Sound->SoundPath.IsEmpty()))
                {
                    const bool bVoice = Sound->Group == Audio::EAudioGroup::Voice || !Sound->bSubtitleIsSound;
                    Report(bVoice, InLevel(*Actor),
                           bVoice ? FARO_TEXT("Validador", "VozSinSubtitulo", "La voz no tiene subtítulo: quien no oye se pierde lo que dice.").ToString()
                                  : FARO_TEXT("Validador", "SonidoSinSubtitulo", "El sonido no tiene subtítulo: si informa de algo, quien no oye no se entera.").ToString(),
                           FARO_TEXT("Validador", "SubtituloArreglo", "Escribe lo que se oye en SubtitleText, en Detalles."));
                }
            }
            if (bBlocks && Actor->ActorLabel.IsEmpty())
            {
                Unnamed.push_back(Actor->GetActorLabel());
            }
        }
        std::ranges::stable_sort(Goals, {}, [](const AGoalPoint* Goal) { return Goal->Order; });

        if (bStartLevel && Goals.empty())
        {
            Report(false, Where, FARO_TEXT("Validador", "SinMetas", "El nivel no tiene ninguna baliza de meta: sin ver, no hay forma de saber adónde ir.").ToString(),
                   FARO_TEXT("Validador", "SinMetasArreglo", "Añade una baliza de meta en cada sitio al que haya que llegar."));
        }
        if (bStartLevel && (Rules == nullptr || Rules->IntroText.IsEmpty()))
        {
            Report(false, Where, FARO_TEXT("Validador", "SinIntro", "Al empezar no se dice qué hay que hacer ni con qué teclas.").ToString(),
                   FARO_TEXT("Validador", "SinIntroArreglo", "Escribe IntroText en las reglas del nivel."));
        }
        if (Rules != nullptr && Rules->View == EGameView::SideScroller && !Rules->bGroundPlane && !Rules->bStopAtEdges)
        {
            Report(false, InLevel(*Rules), FARO_TEXT("Validador", "FososSinParada", "Andar tira al jugador por los fosos: sin verlos, es fácil caer una y otra vez.").ToString(),
                   FARO_TEXT("Validador", "FososSinParadaArreglo", "Activa bStopAtEdges en las reglas del nivel."));
        }
        if (!Unnamed.empty())
        {
            // Un solo aviso por nivel: con uno por objeto no se vería nada más. Los primeros bastan para encontrarlos.
            constexpr size_t MaxShown = 5;
            const size_t Shown = std::min(Unnamed.size(), MaxShown);
            FString Names = FString::Join(TArray<FString>(Unnamed.begin(), Unnamed.begin() + static_cast<std::ptrdiff_t>(Shown)), ", ");
            Names = Shown < Unnamed.size() ? FString::Printf("{}...", Names) : Names;
            Report(false, Where,
                   FormatText(FARO_TEXT("Validador", "ObstaculosSinNombre", "Objetos con los que se choca y que no tienen nombre: {}. Al chocar se dirá su nombre técnico: {}."),
                              Unnamed.size(), Names),
                   FARO_TEXT("Validador", "ObstaculosSinNombreArreglo", "Cámbiales el nombre en el World Outliner por lo que son: «pared», «mesa»."));
        }

        const AActor* Previous = Start;
        for (size_t Index = 0; Index < Goals.size(); ++Index)
        {
            const AGoalPoint& Goal = *Goals[Index];
            const UAudioBeaconComponent& Beacon = *Goal.GetBeacon();
            const FString Here = InLevel(Goal);
            if (Goal.ActorLabel.IsEmpty())
            {
                Report(true, Here, FARO_TEXT("Validador", "MetaSinNombre", "La meta no tiene nombre: se dirá el técnico, que no significa nada para quien juega.").ToString(),
                       FARO_TEXT("Validador", "MetaSinNombreArreglo", "Cámbiale el nombre en el World Outliner, por ejemplo «salida»."));
            }
            else if (std::any_of(Goals.begin(), Goals.begin() + static_cast<std::ptrdiff_t>(Index),
                                 [&Goal](const AGoalPoint* Other) { return Other->ActorLabel == Goal.ActorLabel; }))
            {
                Report(false, Here, FARO_TEXT("Validador", "MetaRepetida", "Otra meta se llama igual: de oído no se distinguen.").ToString(),
                       FARO_TEXT("Validador", "MetaRepetidaArreglo", "Da a cada meta un nombre distinto en el World Outliner."));
            }
            if (Beacon.Volume <= 0.0f)
            {
                Report(true, Here, FARO_TEXT("Validador", "MetaMuda", "La meta no se oye: su volumen es 0.").ToString(),
                       FARO_TEXT("Validador", "MetaMudaArreglo", "Sube Volume en el sonido de la meta."));
            }
            else if (!Beacon.bSpatial)
            {
                Report(true, Here, FARO_TEXT("Validador", "MetaSinSitio", "La meta suena igual en todas partes: de oído no se sabe hacia dónde ir.").ToString(),
                       FARO_TEXT("Validador", "MetaSinSitioArreglo", "Activa bSpatial en el sonido de la meta."));
            }
            else if (Previous != nullptr &&
                     FVector3::Distance(Previous->GetActorLocation(), Beacon.GetComponentLocation()) > Beacon.InnerRadius + Beacon.FalloffDistance)
            {
                // Aviso y no error: F7 sigue diciendo dónde está.
                Report(false, Here,
                       FormatText(FARO_TEXT("Validador", "MetaLejos", "La meta no se oye desde donde se empieza a buscarla: {}."), Previous->GetActorLabel()),
                       FARO_TEXT("Validador", "MetaLejosArreglo", "Sube FalloffDistance en el sonido de la meta, o pon otra meta por el camino."));
            }
            if (Beacon.SubtitleText.IsEmpty())
            {
                Report(false, Here, FARO_TEXT("Validador", "SonidoSinSubtitulo", "El sonido no tiene subtítulo: si informa de algo, quien no oye no se entera.").ToString(),
                       FARO_TEXT("Validador", "SubtituloArreglo", "Escribe lo que se oye en SubtitleText, en Detalles."));
            }
            Previous = &Goal;
        }
    }

    // --- Proyecto -------------------------------------------------------------------------------

    FValidationReport ValidateProject(const FAssetRegistry& Registry, const std::filesystem::path& InputConfigFile, const FProjectFile* Project)
    {
        FValidationReport Report;
        const auto AddUnreadable = [&Report](const FString& Where, const FString& Error)
        {
            Report.Issues.push_back({.Where = Where,
                                     .Problem = Error,
                                     .Fix = FARO_TEXT("Validador", "IlegibleArreglo", "No se ha podido comprobar. Ábrelo y guárdalo de nuevo, o recupera una copia.").ToString()});
        };
        for (const FAssetInfo* const Info : Registry.GetAssets(EAssetType::Widget))
        {
            ++Report.InterfaceCount;
            const FString Where = FormatText(FARO_TEXT("Validador", "DondeInterfaz", "Interfaz {}"), Info->Path);
            FAsset Asset;
            FWidgetAssetData Data;
            FString Error;
            UWidget* const Root = Registry.Load(Info->Header.Id, Asset, Error) && ReadWidgetPayload(Asset.Payload, Data, Error) ? ReadWidgetTree(Data.Tree, Error) : nullptr;
            if (Root == nullptr)
            {
                AddUnreadable(Where, Error);
                continue;
            }
            Root->AddToRoot();
            ValidateWidgets(*Root, Where, Report);
            Root->RemoveFromRoot();
        }
        FInputConfig Config;
        FString Error;
        if (LoadInputConfig(InputConfigFile, Config, Error))
        {
            ValidateInputConfig(Config, Report);
        }
        else
        {
            AddUnreadable(FARO_TEXT("Validador", "DondeControles", "Controles").ToString(), Error);
        }
        if (Project == nullptr)
        {
            return Report;
        }
        FVirtualFileSystem Files; // uno propio: así da igual qué proyecto esté abierto
        Project->Mount(Files);
        for (const FString& Path : FindProjectLevels(*Project))
        {
            const FString Where = FormatText(FARO_TEXT("Validador", "DondeNivel", "Nivel {}"), Path);
            FString Text;
            FString Problem = FormatText(FARO_TEXT("Validador", "NivelIlegible", "No se puede leer {}."), Path);
            FJsonValue Level;
            UWorld* const World = UWorld::CreateWorld("MundoDelValidador"); // no juega: solo se mira
            if (Files.ReadTextFile(Path.View(), Text) && FJsonValue::Parse(Text.View(), Level, &Problem) &&
                World->LoadLevelFromJson(*World->GetPersistentLevel(), Level, &Problem))
            {
                ValidateLevel(*World, Where, Path.EqualsIgnoreCase(Project->StartLevel.View()), Report);
            }
            else
            {
                AddUnreadable(Where, Problem);
            }
            World->DestroyWorld();
        }
        return Report;
    }
}
