// PhysicsWorld.h — simulación de cuerpos rígidos: gravedad, choques, fricción, rebote y reposo.
//
// Unidades: centímetros, kilogramos, segundos y RADIANES por segundo.
//
// PASO FIJO: Simulate acumula el tiempo del fotograma y avanza en pasos de 1/60 s. Con un paso variable,
// la misma pila se sostendría a 60 FPS y se caería a 25. Como el dibujo va a otro ritmo, GetInterpolatedPose
// da la posición intermedia entre los dos últimos pasos; por eso va hasta un paso por detrás de GetPose.
//
// REPOSO: un grupo de cuerpos en contacto que lleva medio segundo casi quieto se duerme entero y deja de
// costar tiempo. Despierta si algo lo toca, si se le aplica una fuerza o si desaparece lo que lo sostiene.
//
// Los eventos se guardan durante la simulación y se leen después: quien los atiende puede quitar o mover
// cuerpos sin estropear un paso a medias. No es seguro entre hilos.
#pragma once

#include <memory>

#include "CollisionProfile.h"
#include "CollisionWorld.h"

namespace Faro::Physics
{
    // Static: no se mueve; dos estáticos no se detectan entre sí.
    // Kinematic: lo mueve el juego; empuja a los dinámicos y nada lo empuja a él.
    // Dynamic: lo mueve la física. Su forma debe ser convexa.
    FARO_ENUM(EBodyType, uint8, Static, Kinematic, Dynamic);

    struct FRigidBodyDesc
    {
        FShapePtr Shape;
        FPose Pose;
        EBodyType Type = EBodyType::Dynamic;
        FCollisionFilter Filter;
        // Kilogramos. 0: según el volumen, con la densidad del agua.
        float Mass = 0.0f;
        float Friction = 0.6f;
        float Restitution = 0.0f;
        float LinearDamping = 0.01f;
        float AngularDamping = 0.05f;
        bool bEnableGravity = true;
        FVector3 LinearVelocity;
        FVector3 AngularVelocity;
        // Los cuerpos con el mismo dueño (no nulo) se ignoran entre sí.
        const void* Owner = nullptr;
        void* UserData = nullptr;
    };

    // Dos cuerpos que se bloquean han empezado a tocarse. No se repite mientras sigan en contacto.
    struct FHitEvent
    {
        FCollisionBodyId BodyA;
        FCollisionBodyId BodyB;
        FVector3 Position;
        FVector3 Normal; // De A hacia B.
        float Impulse = 0.0f; // kg·cm/s
        float ApproachSpeed = 0.0f; // cm/s
    };

    struct FOverlapEvent
    {
        FCollisionBodyId BodyA;
        FCollisionBodyId BodyB;
        bool bBegin = true;
    };

    class FPhysicsWorld
    {
    public:
        static constexpr float FixedStep = 1.0f / 60.0f;
        // Si un fotograma tarda más que esto, el juego va más lento en lugar de pedir cada vez más pasos.
        static constexpr int32 MaxStepsPerFrame = 4;

        FPhysicsWorld();
        ~FPhysicsWorld();
        FPhysicsWorld(const FPhysicsWorld&) = delete;
        FPhysicsWorld& operator=(const FPhysicsWorld&) = delete;

        // Devuelve un identificador no válido si no hay forma o si es dinámico y la forma no es convexa.
        FCollisionBodyId AddBody(const FRigidBodyDesc& Desc);
        // No genera OnEndOverlap: quien quita el cuerpo sabe que lo quita. Despierta a sus vecinos.
        bool RemoveBody(FCollisionBodyId Id);

        // Devuelve cuántos pasos ha dado. Vacía los eventos del fotograma anterior.
        int32 Simulate(float DeltaSeconds);

        void SetGravity(const FVector3& NewGravity);
        [[nodiscard]] const FVector3& GetGravity() const noexcept;

        // Las funciones que reciben un cuerpo no hacen nada (o devuelven ceros) si ya no existe.
        // Coloca el cuerpo sin recorrer el camino. Conserva su velocidad.
        void SetPose(FCollisionBodyId Id, const FPose& Pose);
        // Solo cinemáticos: llegará a Target en la próxima simulación, empujando lo que encuentre.
        void SetKinematicTarget(FCollisionBodyId Id, const FPose& Target);
        void SetFilter(FCollisionBodyId Id, const FCollisionFilter& Filter);
        // Cambia la forma conservando los solapes en curso: quien se agacha dentro de una zona no sale y vuelve
        // a entrar. Solo estáticos y cinemáticos (la masa de un dinámico depende de su forma); si no, false.
        bool SetShape(FCollisionBodyId Id, const FShapePtr& Shape);
        void SetLinearVelocity(FCollisionBodyId Id, const FVector3& Velocity);
        void SetAngularVelocity(FCollisionBodyId Id, const FVector3& Velocity);
        // Se mantienen durante la próxima simulación y luego se olvidan.
        void AddForce(FCollisionBodyId Id, const FVector3& Force);
        void AddTorque(FCollisionBodyId Id, const FVector3& Torque);
        // Cambio instantáneo de velocidad, repartido según la masa.
        void AddImpulse(FCollisionBodyId Id, const FVector3& Impulse);
        void AddImpulseAtLocation(FCollisionBodyId Id, const FVector3& Impulse, const FVector3& Location);
        void WakeBody(FCollisionBodyId Id);

        [[nodiscard]] FPose GetPose(FCollisionBodyId Id) const;
        [[nodiscard]] FPose GetInterpolatedPose(FCollisionBodyId Id) const;
        [[nodiscard]] FVector3 GetLinearVelocity(FCollisionBodyId Id) const;
        [[nodiscard]] FVector3 GetAngularVelocity(FCollisionBodyId Id) const;
        // 0 si no es dinámico.
        [[nodiscard]] float GetMass(FCollisionBodyId Id) const;
        [[nodiscard]] bool IsAwake(FCollisionBodyId Id) const;
        [[nodiscard]] int32 GetAwakeBodyCount() const;

        // De la última llamada a Simulate, en orden.
        [[nodiscard]] const TArray<FHitEvent>& GetHitEvents() const noexcept;
        [[nodiscard]] const TArray<FOverlapEvent>& GetOverlapEvents() const noexcept;

        // Para rayos, barridos y solapes. Las consultas ven la posición del último paso.
        [[nodiscard]] const FCollisionWorld& GetCollisionWorld() const noexcept;

    private:
        struct FImpl;
        std::unique_ptr<FImpl> Impl;
    };
}
