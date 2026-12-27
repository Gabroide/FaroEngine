// CameraActor.cpp — ver CameraActor.h.
#include "GameFramework/CameraActor.h"

#include "Components/CameraComponent.h"

namespace Faro
{
    FARO_IMPLEMENT_CLASS(ACameraActor);

    ACameraActor::ACameraActor()
    {
        Camera = CreateDefaultSubobject<UCameraComponent>("Camara");
        SetRootComponent(Camera);
    }
}
