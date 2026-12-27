// SequenceTimeline.h — la cinemática que se está editando y su línea de tiempo (etapa 13D). Lógica pura, sin ventanas.
//
// Lo elegido es una PISTA, y el CURSOR es un instante. La clave elegida no se guarda aparte: es la que tenga esa pista
// justo en el cursor. Así no puede haber una clave elegida lejos de lo que se está viendo, y da igual cómo se llegue a
// ella: con las flechas, con un clic o escribiendo el tiempo.
//
// Ratón y teclado acaban en las mismas funciones. Los gestos devuelven qué ha pasado y el panel lo enseña y lo dice.
//
// Medidas: píxeles de la ventana. Scale es lo que crece la letra (ppp y tamaño elegido).
#pragma once

#include "Cinematics/LevelSequence.h"
#include "Graph/GraphCanvas.h" // FGraphRect
#include "Math/Vector2.h"

namespace Faro::Editor
{
    enum class ESequenceGesture : uint8
    {
        None,
        Selected, // otra pista, otra clave u otro instante
        KeyMoved,
        EditKey,
        AddKey, // en el cursor, que ya está donde se ha pulsado
        EditTrack,
    };

    class FSequenceTimeline
    {
    public:
        static constexpr float NominalFontSize = 14.0f;
        static constexpr float RulerHeight = 30.0f;
        static constexpr float RowHeight = 36.0f;
        static constexpr float HeaderWidth = 210.0f;
        static constexpr float KeySize = 24.0f; // el mínimo para acertar con el ratón (WCAG 2.5.8)
        static constexpr float MinPixelsPerFrame = 0.05f;
        static constexpr float MaxPixelsPerFrame = 24.0f;

        // Otra cinemática: historial vacío, sin cambios y el cursor al principio.
        void SetSequence(FLevelSequence InSequence);
        [[nodiscard]] const FLevelSequence& GetSequence() const noexcept { return Sequence; }
        [[nodiscard]] uint64 GetRevision() const noexcept { return Revision; } // cambia con el contenido, no con la selección
        [[nodiscard]] bool IsModified() const { return WriteSequencePayload(Sequence) != Saved; }
        void MarkSaved() { Saved = WriteSequencePayload(Sequence); }
        void SetActorNamer(FSequenceActorNamer InNamer) { Namer = std::move(InNamer); }

        // --- Selección y recorrido: verdadero si algo ha cambiado -----------------------------------
        [[nodiscard]] int32 GetTrackIndex() const noexcept { return TrackIndex; } // INDEX_NONE sin pistas
        [[nodiscard]] const FSequenceTrack* GetTrack() const noexcept;
        [[nodiscard]] const FSequenceKey* GetKey() const noexcept; // la de la pista elegida en el cursor
        [[nodiscard]] int32 GetCursor() const noexcept { return Cursor; }
        bool SelectTrack(int32 Index);
        bool StepTrack(int32 Direction) { return SelectTrack(TrackIndex + Direction); }
        // A la clave anterior o siguiente del cursor, en la pista elegida.
        bool StepKey(int32 Direction);
        bool GoToEndKey(bool bLast);
        bool SetCursor(int32 Frame); // lo ajusta a la duración
        // Elige lo que tenga ese identificador, pista o clave.
        bool SelectId(int32 Id);

        // --- Cambios: cada uno es un paso del historial ----------------------------------------------
        // Vacío = hecho; si no, por qué no se puede.
        FString AddTrack(ESequenceTrackType Type, const FString& Actor);
        FString SetTrackActor(const FString& Actor);
        FString SetDuration(int32 Frames);
        // Con Id 0 la añade; si no, la sustituye, también si cambia de instante. El cursor va a ella.
        FString SaveKey(FSequenceKey Key);
        // Falso si no hay qué o a dónde.
        bool DeleteTrack();
        bool MoveTrack(int32 Direction);
        bool ToggleTrack();
        bool DeleteKey();
        // La copia en el primer hueco a partir de un segundo después, o del final hacia atrás.
        bool DuplicateKey();
        // Si el sitio está ocupado, pasa por encima. bMerge: es la repetición de una tecla y amplía el paso anterior.
        bool MoveKey(int32 Frames, bool bMerge = false);
        // Para una clave nueva en el cursor: en una pista de transformación, el valor que ya había en ese instante.
        [[nodiscard]] FSequenceKey MakeKey() const;

        [[nodiscard]] FString GetUndoLabel() const { return Position > 0 ? History[Position - 1].Label : FString(); }
        [[nodiscard]] FString GetRedoLabel() const { return Position < History.size() ? History[Position].Label : FString(); }
        bool Undo();
        bool Redo();

        // --- Vista --------------------------------------------------------------------------------------
        void SetScale(float NewScale);
        [[nodiscard]] float GetScale() const noexcept { return Scale; }
        void SetViewSize(const FVector2& Size);
        [[nodiscard]] const FVector2& GetViewSize() const noexcept { return ViewSize; }
        [[nodiscard]] float GetPixelsPerFrame() const noexcept { return PixelsPerFrame; }
        // El instante que hay en X se queda donde está.
        void Zoom(float Factor, float X);
        void ZoomAtCursor(float Factor) { Zoom(Factor, FrameToX(static_cast<float>(Cursor))); }
        void Pan(const FVector2& Pixels);
        void FrameAll();
        void Reveal(); // lo justo para que se vean la pista elegida y el cursor
        [[nodiscard]] float FrameToX(float Frame) const noexcept;
        [[nodiscard]] float XToFrame(float X) const noexcept;
        // Cada cuántos fotogramas va un número en la regla, para que no se pisen.
        [[nodiscard]] int32 GetRulerStep() const noexcept;
        [[nodiscard]] FGraphRect GetRowRect(int32 Index) const noexcept; // de lado a lado, con su cabecera
        [[nodiscard]] FGraphRect GetHeaderRect(int32 Index) const noexcept;
        [[nodiscard]] FGraphRect GetKeyRect(int32 Index, const FSequenceKey& Key) const noexcept; // si se arrastra, donde está el ratón
        [[nodiscard]] FGraphRect GetLaneArea() const noexcept; // donde van las claves, sin regla ni cabeceras

        // --- Ratón ----------------------------------------------------------------------------------------
        ESequenceGesture MouseDown(const FVector2& Point);
        ESequenceGesture MouseMove(const FVector2& Point);
        ESequenceGesture MouseUp(const FVector2& Point);
        ESequenceGesture DoubleClick(const FVector2& Point);
        void SelectUnderMouse(const FVector2& Point); // antes del menú contextual
        bool CancelGesture();
        [[nodiscard]] bool IsDraggingKey() const noexcept { return DraggedKey != 0; }
        [[nodiscard]] bool IsMouseActive() const noexcept { return DraggedKey != 0 || bScrubbing; }
        [[nodiscard]] int32 GetDragFrame() const noexcept { return DragFrame; }

        // --- Textos ---------------------------------------------------------------------------------------
        [[nodiscard]] FString GetTrackName(const FSequenceTrack& Track) const { return DescribeSequenceTrack(Track, Namer); }
        // "Transformación de Faro_1. Pista 1 de 3, 4 claves."
        [[nodiscard]] FString DescribeTrack(int32 Index) const;
        // "2 segundos: posición X 0, Y 0, Z 50. Clave 2 de 4 de Transformación de Faro_1."
        [[nodiscard]] FString DescribeKey(const FSequenceTrack& Track, const FSequenceKey& Key) const;
        // Dónde se está: la clave o, sin ella, el instante y la pista.
        [[nodiscard]] FString DescribePosition() const;
        // Todo, en líneas y en el orden en que ocurre.
        [[nodiscard]] FString DescribeAll() const;

    private:
        struct FSnapshot
        {
            FLevelSequence Sequence;
            int32 TrackIndex = INDEX_NONE;
            int32 Cursor = 0;
        };
        struct FStep
        {
            FString Label;
            FSnapshot Before;
            FSnapshot After;
        };
        [[nodiscard]] FSnapshot Capture() const { return {Sequence, TrackIndex, Cursor}; }
        void Restore(const FSnapshot& Snapshot);
        void Record(const FString& Label, FSnapshot Before, bool bMerge = false);
        [[nodiscard]] FSequenceTrack* GetMutableTrack() noexcept { return const_cast<FSequenceTrack*>(GetTrack()); }
        [[nodiscard]] int32 NextId() noexcept { return ++LastId; }
        [[nodiscard]] int32 FindRow(float Y) const noexcept;
        [[nodiscard]] const FSequenceKey* HitKey(const FVector2& Point, int32& OutRow) const noexcept;
        void ClampView();
        // Cambia de fotograma la clave Id de la pista elegida.
        bool PlaceKey(int32 Id, int32 Frame, bool bMerge);

        static constexpr size_t MaxSteps = 200;

        FLevelSequence Sequence;
        FSequenceActorNamer Namer;
        int32 TrackIndex = INDEX_NONE;
        int32 Cursor = 0;
        int32 LastId = 0;
        uint64 Revision = 0;
        std::vector<uint8> Saved;
        TArray<FStep> History;
        size_t Position = 0;
        bool bCanMerge = false;

        float Scale = 1.0f;
        FVector2 ViewSize{0.0f, 0.0f};
        float PixelsPerFrame = 4.0f;
        float FirstFrame = 0.0f; // el del borde izquierdo
        float ScrollY = 0.0f;

        bool bScrubbing = false;
        int32 CursorBefore = 0; // Esc vuelve aquí
        int32 DraggedKey = 0;
        int32 DragFrame = 0;
        FVector2 DragFrom{0.0f, 0.0f};
        bool bDragMoved = false;
    };
}
