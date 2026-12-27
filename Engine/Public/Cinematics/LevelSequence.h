// LevelSequence.h — una cinemática: qué pasa y en qué momento (etapa 13D).
//
// Una cinemática son PISTAS, y cada pista, CLAVES colocadas en fotogramas:
//   Transformación  mueve un actor: posición, giro y escala. Entre dos claves se calcula lo intermedio
//   Cámara          desde qué actor con cámara se ve; cada clave es un corte
//   Sonido          reproduce un sonido o un Sound Cue
//   Evento          ejecuta el evento del grafo (o la función de C++) de un actor que se llame así
//
// El tiempo se guarda en FOTOGRAMAS enteros, 30 por segundo, y no en segundos: dos claves «en el mismo sitio» lo están
// de verdad y no a una milésima. No es a lo que se dibuja: el movimiento se calcula para cualquier instante intermedio.
//
// Los actores se guardan por su nombre interno (GetName), que no cambia al renombrarlos en el editor.
//
// Estas funciones son las mismas en el juego, en la vista previa del editor y en las pruebas.
//
// ACCESIBILIDAD:
//  - Cada corte de cámara puede llevar una DESCRIPCIÓN: se dice a quien juega con lector de pantalla o con narrador. Es
//    la audiodescripción del cine. Cada sonido puede llevar su subtítulo.
//  - Con «reducir animaciones» la cámara no viaja: salta de clave en clave. Lo demás se mueve igual.
//  - CheckSequence avisa de los cortes demasiado seguidos (parpadean) y de lo que solo se ve o solo se oye.
#pragma once

#include <memory>
#include <span>

#include "Assets/Asset.h"
#include "Assets/AssetMesh.h" // FAssetLoader
#include "Containers/Array.h"
#include "Math/FaroMath.h"
#include "Reflection/Reflection.h"

namespace Faro
{
    class AActor;
    class UWorld;

    FARO_ENUM(ESequenceTrackType, uint8, Transform, Camera, Audio, Event);
    // Cómo se llega a la clave siguiente: arrancando y frenando, a velocidad constante o de golpe.
    FARO_ENUM(ESequenceEasing, uint8, Smooth, Linear, Hold);
    inline constexpr int32 SequenceTrackTypeCount = 4;
    inline constexpr int32 SequenceEasingCount = 3;

    inline constexpr int32 SequenceFramesPerSecond = 30;
    inline constexpr int32 MaxSequenceFrames = SequenceFramesPerSecond * 60 * 30; // media hora
    inline constexpr int32 MaxSequenceTracks = 64;
    inline constexpr int32 MaxSequenceKeys = 1000; // por pista

    [[nodiscard]] FText GetSequenceTrackTypeName(ESequenceTrackType Type);
    [[nodiscard]] FText GetSequenceEasingName(ESequenceEasing Easing);

    // Los campos de todos los tipos juntos: cada pista usa los suyos y deja los demás como están.
    struct FSequenceKey
    {
        FARO_STRUCT(FSequenceKey)

        FARO_PROPERTY("Clave", int32, Id) = 0; // único en la cinemática
        FARO_PROPERTY("Clave", int32, Frame) = 0;
        // Transformación, y el campo de visión de la cámara.
        FARO_PROPERTY("Clave", ESequenceEasing, Easing) = ESequenceEasing::Smooth;

        FARO_PROPERTY("Transformación", FVector3, Location);
        FARO_PROPERTY("Transformación", FRotator, Rotation);
        FARO_PROPERTY("Transformación", FVector3, Scale) = FVector3::One;

        FARO_PROPERTY("Cámara", FString, Camera);          // el actor; vacío = la cámara del juego
        FARO_PROPERTY("Cámara", float, FieldOfView) = 0.0f; // grados; 0 = el que tenga la cámara
        FARO_PROPERTY("Cámara", FString, Description);     // qué se ve, para quien no lo ve

        FARO_PROPERTY("Sonido", FString, Sound);
        FARO_PROPERTY("Sonido", float, Volume) = 1.0f;
        FARO_PROPERTY("Sonido", FString, Subtitle);
        FARO_PROPERTY("Sonido", bool, bVoice) = false; // una voz: su subtítulo no va entre corchetes

        FARO_PROPERTY("Evento", FString, Event);
    };

    struct FSequenceTrack
    {
        FARO_STRUCT(FSequenceTrack)

        FARO_PROPERTY("Pista", int32, Id) = 0; // único en la cinemática, también frente a las claves
        FARO_PROPERTY("Pista", ESequenceTrackType, Type) = ESequenceTrackType::Transform;
        // A quién mueve, desde dónde suena (vacío = en todas partes) o de quién es el evento. La de cámara no lo usa.
        FARO_PROPERTY("Pista", FString, Actor);
        FARO_PROPERTY("Pista", bool, bEnabled) = true;

        TArray<FSequenceKey> Keys; // en orden de fotograma, y nunca dos en el mismo
    };

    struct FLevelSequence
    {
        TArray<FSequenceTrack> Tracks;
        int32 Duration = SequenceFramesPerSecond * 5; // el último fotograma

        [[nodiscard]] const FSequenceTrack* FindTrack(int32 Id) const noexcept;
        [[nodiscard]] FSequenceTrack* FindTrack(int32 Id) noexcept;
        // Ordena las claves y devuelve a su margen lo que venga de un archivo editado a mano.
        void Sanitize();
    };

    // --- Disco ------------------------------------------------------------------------------------
    [[nodiscard]] std::vector<uint8> WriteSequencePayload(const FLevelSequence& Sequence);
    // Falso si está dañado o es de una versión posterior; entonces Out no cambia.
    bool ReadSequencePayload(std::span<const uint8> Bytes, FLevelSequence& Out, FString& OutError);
    // nullptr si no existe, no es una cinemática o está dañado.
    [[nodiscard]] std::shared_ptr<const FLevelSequence> LoadLevelSequence(const FGuid& Id, const FAssetLoader& Loader, FString& OutError);

    // --- Cálculo ----------------------------------------------------------------------------------
    // Antes de la primera clave vale la primera; después de la última, la última. Falso si no hay claves.
    // bStepped: sin nada intermedio.
    bool EvaluateSequenceTransform(const FSequenceTrack& Track, float Frame, FTransform& Out, bool bStepped = false);
    // La clave de cámara que manda en ese momento; nullptr antes de la primera.
    [[nodiscard]] const FSequenceKey* FindSequenceShot(const FSequenceTrack& Track, float Frame) noexcept;
    // El campo de visión: entre dos claves de la misma cámara se calcula lo intermedio, como un zum. 0 = el de la cámara.
    [[nodiscard]] float EvaluateSequenceFieldOfView(const FSequenceTrack& Track, float Frame, bool bStepped = false) noexcept;
    // Las claves con From < fotograma <= To. Para incluir el 0 se empieza en -1.
    [[nodiscard]] std::span<const FSequenceKey> FindSequenceKeysBetween(const FSequenceTrack& Track, float From, float To) noexcept;
    // Algún corte de la cinemática usa la cámara de ese actor.
    [[nodiscard]] bool IsSequenceCamera(const FLevelSequence& Sequence, const FString& Actor) noexcept;

    // Coloca en su sitio los actores de las pistas de transformación. Los que no existan se saltan.
    void ApplySequenceTransforms(const FLevelSequence& Sequence, const UWorld& World, float Frame, bool bReduceMotion);
    // La clave de cámara vigente en la primera pista de cámara activada; nullptr si no hay.
    [[nodiscard]] const FSequenceTrack* FindSequenceCameraTrack(const FLevelSequence& Sequence) noexcept;

    // --- Textos -----------------------------------------------------------------------------------
    // Cómo se llama a un actor al hablar; sin función, su nombre interno.
    using FSequenceActorNamer = std::function<FString(const FString& Name)>;
    // "2 segundos y 15 fotogramas". Entero y sin abreviaturas: es para oírlo.
    [[nodiscard]] FString DescribeSequenceTime(int32 Frame);
    // "00:02:15", para la regla.
    [[nodiscard]] FString FormatSequenceTime(int32 Frame);
    [[nodiscard]] FString DescribeSequenceTrack(const FSequenceTrack& Track, const FSequenceActorNamer& Namer = {});
    // Solo el valor, sin el tiempo: "posición 100, 0, 50; giro 90 grados".
    [[nodiscard]] FString DescribeSequenceKey(const FSequenceTrack& Track, const FSequenceKey& Key, const FSequenceActorNamer& Namer = {});
    // Lo que no hará lo que se espera. HasActor: si el nivel tiene ese actor (y con cámara, si bCamera); vacía, no se mira.
    using FSequenceActorTest = std::function<bool(const FString& Name, bool bCamera)>;
    [[nodiscard]] TArray<FString> CheckSequence(const FLevelSequence& Sequence, const FSequenceActorTest& HasActor = {}, const FSequenceActorNamer& Namer = {});
}
