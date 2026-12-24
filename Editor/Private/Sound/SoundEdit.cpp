// SoundEdit.cpp — ver SoundEdit.h.
#include "Sound/SoundEdit.h"

#include "Assets/AssetRegistry.h"
#include "Components/SonarComponent.h"
#include "Viewport/CollisionView.h"
#include "Viewport/KeyboardEdit.h"

namespace Faro::Editor
{
    namespace
    {
        [[nodiscard]] TArray<UAudioComponent*> GetRemovable(const AActor& Actor)
        {
            TArray<UAudioComponent*> Result = Actor.GetComponentsByClass<UAudioComponent>();
            std::erase_if(Result, [&Actor](const UAudioComponent* Component) { return Component == Actor.GetRootComponent(); });
            return Result;
        }
    }

    UAudioComponent* AddAudio(AActor& Actor, bool bBeacon, const FString& SoundPath)
    {
        const std::string Prefix = bBeacon ? "Baliza" : "Sonido";
        int32 Number = 1;
        while (Actor.FindComponentByName(FName(FString::Printf("{}_{}", Prefix, Number))) != nullptr)
        {
            ++Number;
        }
        auto* const Component = Cast<UAudioComponent>(
            Actor.AddComponent(bBeacon ? UAudioBeaconComponent::StaticClass() : UAudioComponent::StaticClass(), FName(FString::Printf("{}_{}", Prefix, Number))));
        if (Component == nullptr)
        {
            return nullptr;
        }
        if (Actor.GetRootComponent() != nullptr && static_cast<USceneComponent*>(Component) != Actor.GetRootComponent())
        {
            Component->AttachToComponent(Actor.GetRootComponent(), EAttachmentRule::KeepRelative);
        }
        Component->SoundPath = SoundPath;
        if (auto* const Beacon = Cast<UAudioBeaconComponent>(Component))
        {
            Beacon->BeaconName = Actor.GetActorLabel();
        }
        return Component;
    }

    bool HasRemovableAudio(const AActor& Actor) { return !GetRemovable(Actor).empty(); }

    int32 RemoveAudio(AActor& Actor)
    {
        const TArray<UAudioComponent*> Removable = GetRemovable(Actor);
        for (UAudioComponent* const Component : Removable)
        {
            Component->DestroyComponent();
        }
        return static_cast<int32>(Removable.size());
    }

    void CopyAudio(const AActor& Source, AActor& Target)
    {
        for (const UAudioComponent* const Component : GetRemovable(Source))
        {
            CopyComponent(*Component, Target);
        }
    }

    FString DescribeAudio(const UAudioComponent& Component)
    {
        const FString Sound = GetPathName(StripAssetExtension(Component.SoundPath.View()));
        FString Text;
        if (const auto* const Beacon = Cast<const UAudioBeaconComponent>(&Component))
        {
            const FString Seconds = FormatEditorNumber(Beacon->Interval);
            Text = Sound.IsEmpty() ? FormatText(FARO_TEXT("Editor", "BalizaPitido", "Baliza sonora {}: pitido de {} hercios cada {} segundos"),
                                                Beacon->BeaconName, FormatEditorNumber(Beacon->ToneFrequency), Seconds)
                                   : FormatText(FARO_TEXT("Editor", "BalizaSonido", "Baliza sonora {}: {} cada {} segundos"), Beacon->BeaconName, Sound, Seconds);
        }
        else
        {
            Text = Sound.IsEmpty() ? FARO_TEXT("Editor", "SonidoSinElegir", "Sonido sin elegir").ToString()
                   : Component.bLoop ? FormatText(FARO_TEXT("Editor", "SonidoBucle", "Sonido {}, en bucle"), Sound)
                                     : FormatText(FARO_TEXT("Editor", "SonidoSuelto", "Sonido {}"), Sound);
        }
        return Component.bSpatial ? FormatText(FARO_TEXT("Editor", "SonidoAlcance", "{}, se oye hasta a {}"), Text,
                                               DescribeMeters(Component.InnerRadius + Component.FalloffDistance))
                                  : FormatText(FARO_TEXT("Editor", "SonidoSinSitio", "{}, igual en todas partes"), Text);
    }
}
