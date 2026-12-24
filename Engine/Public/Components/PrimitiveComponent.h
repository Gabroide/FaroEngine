// PrimitiveComponent.h — UPrimitiveComponent: base de los componentes con cuerpo físico.
//
// El cuerpo existe SOLO mientras se juega: se crea en BeginPlay y se quita en EndPlay. En el editor el
// componente es solo datos.
//
// Quién manda en la posición depende del tipo de cuerpo (BodyType):
//  - Static: el componente. Moverlo en juego lo recoloca de golpe.
//  - Kinematic: el componente. Al moverlo, el cuerpo RECORRE el camino y empuja a los dinámicos: así se
//    hacen ascensores y puertas.
//  - Dynamic: la física. Tras cada simulación el componente (y el actor, si es la raíz) va detrás. Si no
//    es la raíz, al empezar a jugar se desengancha de su padre, como en Unreal: no puede obedecer a los dos.
//    Moverlo a mano lo recoloca y conserva su velocidad.
//
// Los componentes de un mismo actor no chocan entre sí.
//
// EVENTOS: se emiten cuando la simulación del fotograma ha terminado, antes del grupo PostPhysics. Dentro
// de ellos se puede mover, crear o destruir cualquier cosa. Quien se suscriba con AddRaw y pueda morir
// antes que el componente debe llamar a RemoveAll (ver Delegate.h).
//
//   Moneda->Esfera->OnBeginOverlap.Add([](UPrimitiveComponent* Propio, UPrimitiveComponent* Otro) { ... });
#pragma once

#include "Components/SceneComponent.h"
#include "PhysicsWorld.h"

namespace Faro
{
    class UPrimitiveComponent;

    // Un choque, contado desde el punto de vista de Component.
    struct FComponentHit
    {
        UPrimitiveComponent* Component = nullptr;
        UPrimitiveComponent* Other = nullptr;
        FVector3 Location;
        FVector3 Normal; // De la superficie golpeada hacia Component.
        float Impulse = 0.0f; // kg·cm/s
        float ApproachSpeed = 0.0f; // cm/s; útil para graduar el volumen de un sonido.
    };

    class UPrimitiveComponent : public USceneComponent
    {
        FARO_CLASS(UPrimitiveComponent, USceneComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UPrimitiveComponent", "componente físico"),
                           FARO_TEXT("Tipos", "UPrimitiveComponent.Description",
                                     "Componente con forma de colisión. Puede chocar, detectar solapes y moverse con la física."))
    public:
        FARO_PROPERTY("Física", Physics::EBodyType, BodyType,
                      .Tooltip(FARO_TEXT("Componente", "BodyType.Tooltip",
                                         "Estático no se mueve, cinemático lo mueve el juego y dinámico lo mueve la física."))) =
            Physics::EBodyType::Static;
        FARO_PROPERTY("Física", float, MassInKg,
                      .Units(PropertyUnits::Kilograms()).Min(0).Step(1)
                      .Tooltip(FARO_TEXT("Componente", "MassInKg.Tooltip", "Masa de un cuerpo dinámico. Con 0 se calcula según su volumen."))) = 0.0f;
        FARO_PROPERTY("Física", bool, bEnableGravity,
                      .Tooltip(FARO_TEXT("Componente", "bEnableGravity.Tooltip", "Si es falso, el cuerpo dinámico flota."))) = true;
        FARO_PROPERTY("Física", float, Friction,
                      .Range(0, 2).Step(0.1f)
                      .Tooltip(FARO_TEXT("Componente", "Friction.Tooltip", "Resistencia a resbalar. 0 es hielo y 1 es goma."))) = 0.6f;
        FARO_PROPERTY("Física", float, Restitution,
                      .Range(0, 1).Step(0.1f)
                      .Tooltip(FARO_TEXT("Componente", "Restitution.Tooltip", "Cuánto rebota: 0 nada y 1 sin perder velocidad."))) = 0.0f;
        FARO_PROPERTY("Física", float, LinearDamping,
                      .Min(0).Step(0.1f)
                      .Tooltip(FARO_TEXT("Componente", "LinearDamping.Tooltip", "Cuánto se frena solo al desplazarse."))) = 0.01f;
        FARO_PROPERTY("Física", float, AngularDamping,
                      .Min(0).Step(0.1f)
                      .Tooltip(FARO_TEXT("Componente", "AngularDamping.Tooltip", "Cuánto se frena solo al girar."))) = 0.05f;
        FARO_PROPERTY("Colisión", Physics::ECollisionProfile, CollisionProfile,
                      .Tooltip(FARO_TEXT("Componente", "CollisionProfile.Tooltip",
                                         "Con qué choca, qué detecta sin chocar y qué ignora."))) = Physics::ECollisionProfile::BlockAll;

        // Ha empezado a chocar con otro cuerpo que lo bloquea. No se repite mientras sigan en contacto.
        TMulticastDelegate<const FComponentHit&> OnHit;
        // Propio, otro. También terminan los solapes si uno de los dos se destruye o cambia de forma.
        TMulticastDelegate<UPrimitiveComponent*, UPrimitiveComponent*> OnBeginOverlap;
        TMulticastDelegate<UPrimitiveComponent*, UPrimitiveComponent*> OnEndOverlap;

        // --- Colisión ---------------------------------------------------------------------------
        void SetBodyType(Physics::EBodyType NewType);
        // Descarta las respuestas cambiadas con SetCollisionResponse.
        void SetCollisionProfile(Physics::ECollisionProfile NewProfile);
        // Cambia un solo canal, sobre el perfil. Dura hasta que se cambie el perfil; no se guarda en el nivel.
        void SetCollisionResponse(Physics::ECollisionChannel Channel, Physics::ECollisionResponse Response);
        [[nodiscard]] Physics::FCollisionResponses GetCollisionResponses() const;

        [[nodiscard]] const TArray<UPrimitiveComponent*>& GetOverlappingComponents() const noexcept { return Overlapping; }
        [[nodiscard]] bool IsOverlapping(const UPrimitiveComponent* Other) const;

        // --- Dinámica ---------------------------------------------------------------------------
        // Sin efecto si el cuerpo no es dinámico o no se está jugando.
        void AddForce(const FVector3& Force);
        void AddTorque(const FVector3& Torque);
        void AddImpulse(const FVector3& Impulse);
        void AddImpulseAtLocation(const FVector3& Impulse, const FVector3& Location);
        void SetPhysicsLinearVelocity(const FVector3& Velocity);
        // Grados por segundo alrededor de cada eje del mundo.
        void SetPhysicsAngularVelocity(const FVector3& DegreesPerSecond);
        [[nodiscard]] FVector3 GetPhysicsLinearVelocity() const;
        [[nodiscard]] FVector3 GetPhysicsAngularVelocity() const;
        [[nodiscard]] float GetMass() const;
        [[nodiscard]] bool IsSimulatingPhysics() const;
        // Falso si el cuerpo está en reposo.
        [[nodiscard]] bool IsPhysicsAwake() const;

        [[nodiscard]] bool HasPhysicsBody() const noexcept { return Body.IsValid(); }
        // Para ignorarse a sí mismo en un rayo.
        [[nodiscard]] Physics::FCollisionBodyId GetBodyId() const noexcept { return Body; }

        // Forma con la escala mundial ya aplicada, también en el editor, donde no hay cuerpo. nullptr si las
        // medidas no son válidas.
        [[nodiscard]] Physics::FShapePtr BuildCollisionShape() const { return CreateCollisionShape(); }

        void PostEditChangeProperty(FName PropertyName) override;

    protected:
        // Forma con la escala mundial ya aplicada. nullptr: sin cuerpo.
        [[nodiscard]] virtual Physics::FShapePtr CreateCollisionShape() const = 0;
        // Para los derivados, al cambiar sus medidas en juego.
        void RebuildPhysicsBody();
        // Como RebuildPhysicsBody, pero sin cortar los solapes siempre que el cuerpo no sea dinámico.
        void UpdatePhysicsShape();

        void BeginPlay() override;
        void EndPlay(EEndPlayReason Reason) override;
        void OnUnregister() override;

    private:
        friend class UWorld; // Reparte los eventos y las posiciones tras simular.

        [[nodiscard]] Physics::FPhysicsWorld* GetPhysics() const;
        void CreateBody();
        void ReleaseBody(bool bNotify);
        void HandleTransformUpdated(USceneComponent* Component);
        void SyncFromPhysics();
        static void BeginOverlapBetween(UPrimitiveComponent& A, UPrimitiveComponent& B);
        static void EndOverlapBetween(UPrimitiveComponent& A, UPrimitiveComponent& B);

        Physics::FCollisionBodyId Body;
        Physics::FCollisionResponses CustomResponses;
        // Sin contar para el recolector: ReleaseBody borra las dos mitades antes de que ninguno muera.
        TArray<UPrimitiveComponent*> Overlapping;
        // Con quién se ha empezado a solapar sin que se le haya avisado todavía.
        UPrimitiveComponent* PendingBegin = nullptr;
        FVector3 BodyScale;
        bool bHasCustomResponses = false;
        bool bSyncingFromPhysics = false;
    };
}
