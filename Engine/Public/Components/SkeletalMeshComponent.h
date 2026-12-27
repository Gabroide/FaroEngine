// SkeletalMeshComponent.h — USkeletalMeshComponent: una malla con esqueleto que reproduce y mezcla clips.
//
// Dos formas de mezclar, que se pueden dar a la vez:
//  - PlayBlend suena DOS clips a la vez con un peso (andar y correr según la velocidad). Comparten fase, no
//    tiempo: aunque duren distinto, el pie izquierdo pisa en los dos en el mismo momento. Mezclar un pie en
//    el suelo con el mismo pie en el aire lo haría patinar.
//  - La TRANSICIÓN al cambiar de clip va de la pose que había a la del clip nuevo. La de partida se congela:
//    así da igual que el cambio llegue a mitad de otra transición, nunca hay un salto.
//
// ACCESIBILIDAD: con «reducir animaciones» (SetReduceMotion) las transiciones son instantáneas. Los clips
// siguen, porque suelen contar algo (que se anda, que se ataca); un adorno como respirar puede pararlo el
// juego con SetPaused. Quien no ve la pantalla necesita el nombre del clip: DescribeAnimation.
#pragma once

#include <memory>

#include "Components/SceneComponent.h"
#include "Delegate.h"
#include "Math/Matrix44.h"
#include "PropertyUnits.h"
#include "SkeletalMesh.h"

namespace Faro
{
    // Lo que el renderer necesita para dibujarla en su pose actual.
    struct FSkeletalMeshRenderItem
    {
        FString MeshPath;
        FMatrix44 WorldMatrix;
        TArray<FMatrix44> SkinMatrices;
        bool bCastShadow = true;
        FName OwnerName;
        FName ComponentName;
    };

    class USkeletalMeshComponent : public USceneComponent
    {
        FARO_CLASS(USkeletalMeshComponent, USceneComponent)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "USkeletalMeshComponent", "malla con esqueleto"),
                           FARO_TEXT("Tipos", "USkeletalMeshComponent.Description",
                                     "Dibuja un modelo 3D que se mueve con animaciones, como una persona o un animal."))
    public:
        USkeletalMeshComponent();

        FARO_PROPERTY("Malla", FString, MeshPath,
                      .AssetExtensions("gltf;glb")
                      .Tooltip(FARO_TEXT("Componente", "SkeletalMeshPath.Tooltip", "Archivo glTF con esqueleto, por ejemplo Meshes/Personaje.gltf.")));
        FARO_PROPERTY("Animación", FString, AnimationName,
                      .Tooltip(FARO_TEXT("Componente", "AnimationName.Tooltip", "Clip que suena al empezar. Vacío: la pose de reposo.")));
        FARO_PROPERTY("Animación", float, PlayRate,
                      .Min(0).Tooltip(FARO_TEXT("Componente", "PlayRate.Tooltip", "Velocidad de reproducción: 1 es la normal y 2, el doble."))) = 1.0f;
        FARO_PROPERTY("Representación", bool, bCastShadow,
                      .Tooltip(FARO_TEXT("Componente", "bCastShadow.Tooltip", "Si es verdadero, la malla proyecta sombra."))) = true;

        // Carga MeshPath y empieza AnimationName. Se hace sola al registrarse; hay que llamarla si se cambian después.
        bool LoadMesh(FString& OutError);
        void SetMesh(std::shared_ptr<const Renderer::FSkeletalMeshData> InMesh);
        [[nodiscard]] const Renderer::FSkeletalMeshData* GetMeshData() const noexcept { return Mesh.get(); }
        // Un clip que no viene en el archivo, por ejemplo el de otro personaje tras RetargetClip. Falso si no
        // encaja con este esqueleto. Con un nombre repetido manda el del archivo.
        bool AddClip(Renderer::FAnimationClip Clip);
        [[nodiscard]] TArray<FString> GetClipNames() const;

        // Falso si el clip no existe. Pedir el que ya está sonando no lo reinicia: se puede llamar cada fotograma.
        bool PlayClip(std::string_view ClipName, float TransitionSeconds = 0.2f, bool bLoop = true);
        // Weight: 0 = solo A, 1 = solo B. Con la misma pareja, solo cambia el peso.
        bool PlayBlend(std::string_view NameA, std::string_view NameB, float Weight, float TransitionSeconds = 0.2f);
        // Para una máquina de estados (13B). StartBlend empieza siempre de nuevo, aunque sea lo que ya sonaba;
        // NameB vacío = un solo clip; bKeepPhase sigue en la fase en la que iba lo anterior.
        // UpdateBlend cambia los clips y el peso de lo que suena sin fundido ni tocar la fase: es el paso de una
        // pareja a la vecina en un blend space, que comparten el clip que en ese momento pesa casi todo.
        bool StartBlend(std::string_view NameA, std::string_view NameB, float Weight, float TransitionSeconds, bool bLoop, bool bKeepPhase);
        bool UpdateBlend(std::string_view NameA, std::string_view NameB, float Weight);
        void SetPaused(bool bInPaused) noexcept { bPaused = bInPaused; }
        [[nodiscard]] bool IsPaused() const noexcept { return bPaused; }

        [[nodiscard]] FString GetClipName() const; // el de más peso; vacío = reposo
        [[nodiscard]] float GetPhase() const noexcept { return Current.Phase; } // 0 a 1
        [[nodiscard]] float GetBlendWeight() const noexcept { return Current.Weight; }
        [[nodiscard]] bool IsInTransition() const noexcept { return TransitionLeft > 0.0f; }
        // Un clip sin bucle que ya ha llegado al final.
        [[nodiscard]] bool IsFinished() const noexcept { return Current.A >= 0 && !Current.bLoop && Current.Phase >= 1.0f; }
        [[nodiscard]] const Renderer::FSkeletonPose& GetPose() const noexcept { return Pose; }
        // «Animación: Andar.», para decirla o escribirla.
        [[nodiscard]] FString DescribeAnimation() const;

        // Avanza y calcula la pose. La llama el tick.
        void Advance(float DeltaSeconds);

        // Tras avanzar: fase de antes, fase de después (más de 1 si el bucle ha dado la vuelta) y si hay bucle.
        // Sirve para saber por qué instantes del clip se ha pasado (Animation/AnimStateMachine.h).
        TMulticastDelegate<float, float, bool> OnPhaseAdvanced;

        // Preferencia de todo el proceso, como la del brazo de cámara.
        static void SetReduceMotion(bool bReduce) noexcept;
        [[nodiscard]] static bool ShouldReduceMotion() noexcept;

        [[nodiscard]] bool ShouldRender() const;
        [[nodiscard]] FSkeletalMeshRenderItem MakeRenderItem() const;

        void PostEditChangeProperty(FName PropertyName) override;

    protected:
        void OnRegister() override;
        void TickComponent(float DeltaSeconds) override;

    private:
        // Lo que suena. Los clips van por número: primero los del archivo y después los añadidos.
        struct FLayer
        {
            int32 A = -1;
            int32 B = -1;
            float Weight = 0.0f;
            float Phase = 0.0f;
            bool bLoop = true;
        };
        [[nodiscard]] int32 FindClip(std::string_view ClipName) const;
        [[nodiscard]] const Renderer::FAnimationClip* GetClip(int32 Index) const;
        void StartLayer(const FLayer& Layer, float TransitionSeconds);
        void EvaluatePose();

        std::shared_ptr<const Renderer::FSkeletalMeshData> Mesh;
        TArray<Renderer::FAnimationClip> ExtraClips;
        FLayer Current;
        Renderer::FSkeletonPose Pose;
        Renderer::FSkeletonPose TransitionFrom;
        float TransitionLength = 0.0f;
        float TransitionLeft = 0.0f;
        bool bPaused = false;
    };
}
