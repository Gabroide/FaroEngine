// SequenceTimeline.cpp — ver SequenceTimeline.h.
#include "Sequencer/SequenceTimeline.h"

#include <algorithm>
#include <cmath>

namespace Faro::Editor
{
    namespace
    {
        constexpr float SideMargin = 14.0f;   // media clave: la del fotograma 0 se ve entera
        constexpr float DragThreshold = 4.0f; // menos es un clic con el pulso temblando

        FText MakeKeyCount(size_t Count)
        {
            return Count == 1 ? FARO_TEXT("Cinematica", "UnaClave", "1 clave") : FText::AsCultureInvariant(FormatText(FARO_TEXT("Cinematica", "VariasClaves", "{} claves"), Count));
        }
    }

    void FSequenceTimeline::SetSequence(FLevelSequence InSequence)
    {
        InSequence.Sanitize();
        Sequence = std::move(InSequence);
        LastId = 0;
        for (const FSequenceTrack& Track : Sequence.Tracks)
        {
            LastId = std::max(LastId, Track.Id);
            for (const FSequenceKey& Key : Track.Keys)
            {
                LastId = std::max(LastId, Key.Id);
            }
        }
        CancelGesture();
        History.clear();
        Position = 0;
        bCanMerge = false;
        TrackIndex = Sequence.Tracks.empty() ? INDEX_NONE : 0;
        Cursor = 0;
        ScrollY = 0.0f;
        ++Revision;
        MarkSaved();
        FrameAll();
    }

    // --- Historial --------------------------------------------------------------------------------

    void FSequenceTimeline::Restore(const FSnapshot& Snapshot)
    {
        CancelGesture();
        Sequence = Snapshot.Sequence;
        TrackIndex = Snapshot.TrackIndex;
        Cursor = Snapshot.Cursor;
        bCanMerge = false;
        ++Revision;
        Reveal();
    }

    void FSequenceTimeline::Record(const FString& Label, FSnapshot Before, bool bMerge)
    {
        ++Revision;
        if (bMerge && bCanMerge && Position == History.size() && Position > 0)
        {
            History.back().After = Capture();
        }
        else
        {
            History.resize(Position);
            History.push_back({Label, std::move(Before), Capture()});
            if (History.size() > MaxSteps)
            {
                History.erase(History.begin());
            }
            Position = History.size();
        }
        bCanMerge = true;
        Reveal();
    }

    bool FSequenceTimeline::Undo()
    {
        if (Position == 0)
        {
            return false;
        }
        Restore(History[--Position].Before);
        return true;
    }
    bool FSequenceTimeline::Redo()
    {
        if (Position == History.size())
        {
            return false;
        }
        Restore(History[Position++].After);
        return true;
    }

    // --- Selección --------------------------------------------------------------------------------

    const FSequenceTrack* FSequenceTimeline::GetTrack() const noexcept
    {
        return TrackIndex >= 0 && static_cast<size_t>(TrackIndex) < Sequence.Tracks.size() ? &Sequence.Tracks[static_cast<size_t>(TrackIndex)] : nullptr;
    }

    const FSequenceKey* FSequenceTimeline::GetKey() const noexcept
    {
        const FSequenceTrack* const Track = GetTrack();
        if (Track == nullptr)
        {
            return nullptr;
        }
        const auto Found = std::ranges::find(Track->Keys, Cursor, &FSequenceKey::Frame);
        return Found != Track->Keys.end() ? &*Found : nullptr;
    }

    bool FSequenceTimeline::SelectTrack(int32 Index)
    {
        if (Index < 0 || static_cast<size_t>(Index) >= Sequence.Tracks.size() || Index == TrackIndex)
        {
            return false;
        }
        TrackIndex = Index;
        bCanMerge = false;
        Reveal();
        return true;
    }

    bool FSequenceTimeline::SetCursor(int32 Frame)
    {
        Frame = std::clamp(Frame, 0, Sequence.Duration);
        if (Frame == Cursor)
        {
            return false;
        }
        Cursor = Frame;
        bCanMerge = false;
        Reveal();
        return true;
    }

    bool FSequenceTimeline::StepKey(int32 Direction)
    {
        const FSequenceTrack* const Track = GetTrack();
        if (Track == nullptr)
        {
            return false;
        }
        if (Direction > 0)
        {
            const auto Next = std::ranges::find_if(Track->Keys, [this](const FSequenceKey& Key) { return Key.Frame > Cursor; });
            return Next != Track->Keys.end() && SetCursor(Next->Frame);
        }
        const auto After = std::ranges::find_if(Track->Keys, [this](const FSequenceKey& Key) { return Key.Frame >= Cursor; });
        return After != Track->Keys.begin() && SetCursor(std::prev(After)->Frame);
    }

    bool FSequenceTimeline::GoToEndKey(bool bLast)
    {
        const FSequenceTrack* const Track = GetTrack();
        return Track != nullptr && !Track->Keys.empty() && SetCursor(bLast ? Track->Keys.back().Frame : Track->Keys.front().Frame);
    }

    bool FSequenceTimeline::SelectId(int32 Id)
    {
        for (size_t Index = 0; Index < Sequence.Tracks.size(); ++Index)
        {
            const FSequenceTrack& Track = Sequence.Tracks[Index];
            const auto Key = std::ranges::find(Track.Keys, Id, &FSequenceKey::Id);
            if (Track.Id == Id || Key != Track.Keys.end())
            {
                const int32 Frame = Key != Track.Keys.end() ? Key->Frame : Cursor;
                const bool bTrack = SelectTrack(static_cast<int32>(Index));
                return SetCursor(Frame) || bTrack;
            }
        }
        return false;
    }

    // --- Cambios ----------------------------------------------------------------------------------

    FString FSequenceTimeline::AddTrack(ESequenceTrackType Type, const FString& Actor)
    {
        if (Sequence.Tracks.size() >= static_cast<size_t>(MaxSequenceTracks))
        {
            return FormatText(FARO_TEXT("Cinematica", "NoMasPistas", "Una cinemática tiene {} pistas como mucho."), MaxSequenceTracks);
        }
        const bool bCamera = Type == ESequenceTrackType::Camera;
        if (Actor.IsEmpty() && (Type == ESequenceTrackType::Transform || Type == ESequenceTrackType::Event))
        {
            return FARO_TEXT("Cinematica", "FaltaActor", "Elige el actor de la pista.").ToString();
        }
        const auto Same = std::ranges::find_if(Sequence.Tracks, [&](const FSequenceTrack& Track)
                                               { return Track.Type == Type && (bCamera || (Type == ESequenceTrackType::Transform && Track.Actor == Actor)); });
        if (Same != Sequence.Tracks.end())
        {
            // Dos a la vez se pisarían. De sonido o de eventos sí puede haber varias.
            return FormatText(FARO_TEXT("Cinematica", "PistaRepetida", "Ya hay una pista así: {}."), GetTrackName(*Same));
        }
        FSnapshot Before = Capture();
        FSequenceTrack Track;
        Track.Id = NextId();
        Track.Type = Type;
        Track.Actor = bCamera ? FString() : Actor;
        const FString Label = FormatText(FARO_TEXT("Cinematica", "HistPista", "Añadir la pista {}"), GetTrackName(Track));
        Sequence.Tracks.push_back(std::move(Track));
        TrackIndex = static_cast<int32>(Sequence.Tracks.size()) - 1;
        Record(Label, std::move(Before));
        return {};
    }

    FString FSequenceTimeline::SetTrackActor(const FString& Actor)
    {
        FSequenceTrack* const Track = GetMutableTrack();
        if (Track == nullptr || Track->Type == ESequenceTrackType::Camera)
        {
            return FARO_TEXT("Cinematica", "SinActorQueElegir", "La pista de cámara no tiene actor: cada clave dice qué cámara usa.").ToString();
        }
        if (Actor.IsEmpty() && Track->Type != ESequenceTrackType::Audio)
        {
            return FARO_TEXT("Cinematica", "FaltaActor", "Elige el actor de la pista.").ToString();
        }
        const auto Same = std::ranges::find_if(Sequence.Tracks, [&](const FSequenceTrack& Other)
                                               { return &Other != Track && Track->Type == ESequenceTrackType::Transform && Other.Type == Track->Type && Other.Actor == Actor; });
        if (Same != Sequence.Tracks.end())
        {
            return FormatText(FARO_TEXT("Cinematica", "PistaRepetida", "Ya hay una pista así: {}."), GetTrackName(*Same));
        }
        if (Track->Actor != Actor)
        {
            FSnapshot Before = Capture();
            Track->Actor = Actor;
            Record(FormatText(FARO_TEXT("Cinematica", "HistActor", "Cambiar el actor a {}"), GetTrackName(*Track)), std::move(Before));
        }
        return {};
    }

    FString FSequenceTimeline::SetDuration(int32 Frames)
    {
        if (Frames < 1 || Frames > MaxSequenceFrames)
        {
            return FormatText(FARO_TEXT("Cinematica", "DuracionMala", "La duración va de 1 fotograma a {} minutos."), MaxSequenceFrames / SequenceFramesPerSecond / 60);
        }
        for (const FSequenceTrack& Track : Sequence.Tracks)
        {
            if (!Track.Keys.empty() && Track.Keys.back().Frame > Frames)
            {
                // Acortar no borra nada sin decirlo.
                return FormatText(FARO_TEXT("Cinematica", "DuracionCorta", "{} tiene una clave en {}, después de ese final. Muévela o elimínala antes."), GetTrackName(Track),
                                  DescribeSequenceTime(Track.Keys.back().Frame));
            }
        }
        if (Frames != Sequence.Duration)
        {
            FSnapshot Before = Capture();
            Sequence.Duration = Frames;
            Cursor = std::min(Cursor, Frames);
            Record(FormatText(FARO_TEXT("Cinematica", "HistDuracion", "Cambiar la duración a {}"), DescribeSequenceTime(Frames)), std::move(Before));
            FrameAll();
        }
        return {};
    }

    FString FSequenceTimeline::SaveKey(FSequenceKey Key)
    {
        FSequenceTrack* const Track = GetMutableTrack();
        if (Track == nullptr)
        {
            return FARO_TEXT("Cinematica", "SinPista", "Añade antes una pista.").ToString();
        }
        if (Key.Frame < 0 || Key.Frame > Sequence.Duration)
        {
            return FormatText(FARO_TEXT("Cinematica", "FueraDeTiempo", "La cinemática termina en {}. Alárgala antes o elige un momento anterior."), DescribeSequenceTime(Sequence.Duration));
        }
        if (Key.Id == 0 && Track->Keys.size() >= static_cast<size_t>(MaxSequenceKeys))
        {
            return FormatText(FARO_TEXT("Cinematica", "NoMasClaves", "Una pista tiene {} claves como mucho."), MaxSequenceKeys);
        }
        if (std::ranges::any_of(Track->Keys, [&Key](const FSequenceKey& Other) { return Other.Id != Key.Id && Other.Frame == Key.Frame; }))
        {
            return FormatText(FARO_TEXT("Cinematica", "Ocupado", "Ya hay otra clave en {}."), DescribeSequenceTime(Key.Frame));
        }
        FSnapshot Before = Capture();
        const FString Time = DescribeSequenceTime(Key.Frame);
        const bool bNew = Key.Id == 0;
        Cursor = Key.Frame;
        if (bNew)
        {
            Key.Id = NextId();
            Track->Keys.push_back(std::move(Key));
        }
        else
        {
            const auto Found = std::ranges::find(Track->Keys, Key.Id, &FSequenceKey::Id);
            if (Found == Track->Keys.end())
            {
                Cursor = Before.Cursor;
                return FARO_TEXT("Cinematica", "ClaveNoEsta", "Esa clave ya no existe.").ToString();
            }
            *Found = std::move(Key);
        }
        Sequence.Sanitize(); // ordena y ajusta los valores
        if (!bNew && WriteSequencePayload(Sequence) == WriteSequencePayload(Before.Sequence))
        {
            return {}; // aceptar sin cambiar nada no es un paso
        }
        Record(FormatText(bNew ? FARO_TEXT("Cinematica", "HistClave", "Añadir la clave de {}") : FARO_TEXT("Cinematica", "HistEditar", "Editar la clave de {}"), Time), std::move(Before));
        return {};
    }

    bool FSequenceTimeline::DeleteTrack()
    {
        const FSequenceTrack* const Track = GetTrack();
        if (Track == nullptr)
        {
            return false;
        }
        FSnapshot Before = Capture();
        const FString Label = FormatText(FARO_TEXT("Cinematica", "HistQuitarPista", "Eliminar la pista {}"), GetTrackName(*Track));
        Sequence.Tracks.erase(Sequence.Tracks.begin() + TrackIndex);
        TrackIndex = std::min(TrackIndex, static_cast<int32>(Sequence.Tracks.size()) - 1); // sin ninguna, -1 = INDEX_NONE
        Record(Label, std::move(Before));
        return true;
    }

    bool FSequenceTimeline::MoveTrack(int32 Direction)
    {
        const int32 Other = TrackIndex + Direction;
        if (GetTrack() == nullptr || Other < 0 || static_cast<size_t>(Other) >= Sequence.Tracks.size())
        {
            return false;
        }
        FSnapshot Before = Capture();
        std::swap(Sequence.Tracks[static_cast<size_t>(TrackIndex)], Sequence.Tracks[static_cast<size_t>(Other)]);
        TrackIndex = Other;
        Record(FormatText(FARO_TEXT("Cinematica", "HistOrden", "Cambiar de sitio la pista {}"), GetTrackName(*GetTrack())), std::move(Before));
        return true;
    }

    bool FSequenceTimeline::ToggleTrack()
    {
        FSequenceTrack* const Track = GetMutableTrack();
        if (Track == nullptr)
        {
            return false;
        }
        FSnapshot Before = Capture();
        const FString Name = GetTrackName(FSequenceTrack{.Type = Track->Type, .Actor = Track->Actor});
        Track->bEnabled = !Track->bEnabled;
        Record(FormatText(Track->bEnabled ? FARO_TEXT("Cinematica", "HistActivar", "Activar la pista {}") : FARO_TEXT("Cinematica", "HistDesactivar", "Desactivar la pista {}"), Name),
               std::move(Before));
        return true;
    }

    bool FSequenceTimeline::DeleteKey()
    {
        const FSequenceKey* const Key = GetKey();
        if (Key == nullptr)
        {
            return false;
        }
        FSnapshot Before = Capture();
        const int32 Id = Key->Id;
        std::erase_if(GetMutableTrack()->Keys, [Id](const FSequenceKey& Other) { return Other.Id == Id; });
        Record(FormatText(FARO_TEXT("Cinematica", "HistQuitarClave", "Eliminar la clave de {}"), DescribeSequenceTime(Cursor)), std::move(Before));
        return true;
    }

    bool FSequenceTimeline::DuplicateKey()
    {
        const FSequenceKey* const Key = GetKey();
        FSequenceTrack* const Track = GetMutableTrack();
        if (Key == nullptr || Track->Keys.size() >= static_cast<size_t>(MaxSequenceKeys))
        {
            return false;
        }
        const auto IsFree = [Track](int32 Frame) { return std::ranges::find(Track->Keys, Frame, &FSequenceKey::Frame) == Track->Keys.end(); };
        int32 Frame = std::min(Cursor + SequenceFramesPerSecond, Sequence.Duration);
        while (Frame <= Sequence.Duration && !IsFree(Frame))
        {
            ++Frame;
        }
        for (Frame = Frame > Sequence.Duration ? Sequence.Duration : Frame; Frame > Cursor && !IsFree(Frame);)
        {
            --Frame;
        }
        if (Frame <= Cursor)
        {
            return false;
        }
        FSnapshot Before = Capture();
        FSequenceKey Copy = *Key;
        Copy.Id = NextId();
        Copy.Frame = Frame;
        Track->Keys.push_back(std::move(Copy));
        std::ranges::sort(Track->Keys, {}, &FSequenceKey::Frame);
        Cursor = Frame;
        Record(FormatText(FARO_TEXT("Cinematica", "HistDuplicar", "Duplicar la clave en {}"), DescribeSequenceTime(Frame)), std::move(Before));
        return true;
    }

    bool FSequenceTimeline::PlaceKey(int32 Id, int32 Frame, bool bMerge)
    {
        FSequenceTrack* const Track = GetMutableTrack();
        const auto Key = std::ranges::find(Track->Keys, Id, &FSequenceKey::Id);
        if (Key == Track->Keys.end() || Key->Frame == Frame || Frame < 0 || Frame > Sequence.Duration ||
            std::ranges::find(Track->Keys, Frame, &FSequenceKey::Frame) != Track->Keys.end())
        {
            return false;
        }
        FSnapshot Before = Capture();
        Key->Frame = Frame;
        std::ranges::sort(Track->Keys, {}, &FSequenceKey::Frame);
        Cursor = Frame;
        Record(FARO_TEXT("Cinematica", "HistMover", "Mover la clave").ToString(), std::move(Before), bMerge);
        return true;
    }

    bool FSequenceTimeline::MoveKey(int32 Frames, bool bMerge)
    {
        const FSequenceKey* const Key = GetKey();
        if (Key == nullptr || Frames == 0)
        {
            return false;
        }
        const int32 Id = Key->Id;
        const int32 Direction = Frames > 0 ? 1 : -1;
        // Un paso largo que se saldría se queda en el extremo.
        for (int32 Frame = std::clamp(Cursor + Frames, 0, Sequence.Duration); Frame >= 0 && Frame <= Sequence.Duration && Frame != Cursor; Frame += Direction)
        {
            if (PlaceKey(Id, Frame, bMerge))
            {
                return true;
            }
        }
        return false;
    }

    FSequenceKey FSequenceTimeline::MakeKey() const
    {
        FSequenceKey Key;
        const FSequenceTrack* const Track = GetTrack();
        if (Track != nullptr)
        {
            // Parte de la anterior: lo normal es cambiar una cosa y no empezar de cero.
            if (const FSequenceKey* const Previous = FindSequenceShot(*Track, static_cast<float>(Cursor)))
            {
                Key = *Previous;
                Key.Description = FString();
                Key.Subtitle = FString();
            }
            FTransform Transform;
            if (Track->Type == ESequenceTrackType::Transform && EvaluateSequenceTransform(*Track, static_cast<float>(Cursor), Transform))
            {
                Key.Location = Transform.Translation;
                Key.Rotation = Transform.Rotation.Rotator();
                Key.Scale = Transform.Scale3D;
            }
        }
        Key.Id = 0;
        Key.Frame = Cursor;
        return Key;
    }

    // --- Vista ------------------------------------------------------------------------------------

    void FSequenceTimeline::SetScale(float NewScale)
    {
        const float Ratio = NewScale / Scale;
        Scale = NewScale;
        PixelsPerFrame *= Ratio;
        ClampView();
    }

    void FSequenceTimeline::SetViewSize(const FVector2& Size)
    {
        const bool bFirst = ViewSize.X <= HeaderWidth * Scale;
        ViewSize = Size;
        bFirst ? FrameAll() : ClampView(); // hasta tener ancho no se podía encuadrar
    }

    FGraphRect FSequenceTimeline::GetLaneArea() const noexcept
    {
        // En una ventana estrecha los nombres no pueden dejar sin sitio a las claves.
        const float Header = std::min(HeaderWidth * Scale, ViewSize.X * 0.4f);
        const float Ruler = RulerHeight * Scale;
        return {Header, Ruler, std::max(1.0f, ViewSize.X - Header), std::max(1.0f, ViewSize.Y - Ruler)};
    }

    float FSequenceTimeline::FrameToX(float Frame) const noexcept { return GetLaneArea().X + SideMargin * Scale + (Frame - FirstFrame) * PixelsPerFrame; }
    float FSequenceTimeline::XToFrame(float X) const noexcept { return FirstFrame + (X - GetLaneArea().X - SideMargin * Scale) / PixelsPerFrame; }

    void FSequenceTimeline::ClampView()
    {
        PixelsPerFrame = std::clamp(PixelsPerFrame, MinPixelsPerFrame * Scale, MaxPixelsPerFrame * Scale);
        const FGraphRect Lane = GetLaneArea();
        const float Visible = (Lane.Width - 2.0f * SideMargin * Scale) / PixelsPerFrame;
        FirstFrame = std::clamp(FirstFrame, 0.0f, std::max(0.0f, static_cast<float>(Sequence.Duration) - Visible));
        ScrollY = std::clamp(ScrollY, 0.0f, std::max(0.0f, static_cast<float>(Sequence.Tracks.size()) * RowHeight * Scale - Lane.Height));
    }

    void FSequenceTimeline::Zoom(float Factor, float X)
    {
        const float Frame = XToFrame(X);
        PixelsPerFrame = std::clamp(PixelsPerFrame * Factor, MinPixelsPerFrame * Scale, MaxPixelsPerFrame * Scale);
        FirstFrame += Frame - XToFrame(X);
        ClampView();
    }

    void FSequenceTimeline::Pan(const FVector2& Pixels)
    {
        FirstFrame -= Pixels.X / PixelsPerFrame;
        ScrollY -= Pixels.Y;
        ClampView();
    }

    void FSequenceTimeline::FrameAll()
    {
        PixelsPerFrame = (GetLaneArea().Width - 2.0f * SideMargin * Scale) / static_cast<float>(Sequence.Duration);
        FirstFrame = 0.0f;
        ClampView();
    }

    void FSequenceTimeline::Reveal()
    {
        const FGraphRect Lane = GetLaneArea();
        const float Visible = (Lane.Width - 2.0f * SideMargin * Scale) / PixelsPerFrame;
        const auto At = static_cast<float>(Cursor);
        FirstFrame = At < FirstFrame ? At : At > FirstFrame + Visible ? At - Visible : FirstFrame;
        if (TrackIndex >= 0)
        {
            const float Top = static_cast<float>(TrackIndex) * RowHeight * Scale;
            const float Bottom = Top + RowHeight * Scale;
            ScrollY = Top < ScrollY ? Top : Bottom > ScrollY + Lane.Height ? Bottom - Lane.Height : ScrollY;
        }
        ClampView();
    }

    int32 FSequenceTimeline::GetRulerStep() const noexcept
    {
        constexpr int32 Second = SequenceFramesPerSecond;
        constexpr int32 Steps[] = {5, 10, 15, Second, 2 * Second, 5 * Second, 10 * Second, 30 * Second, 60 * Second, 120 * Second, 300 * Second};
        for (const int32 Step : Steps)
        {
            if (static_cast<float>(Step) * PixelsPerFrame >= 76.0f * Scale)
            {
                return Step;
            }
        }
        return 600 * Second;
    }

    FGraphRect FSequenceTimeline::GetRowRect(int32 Index) const noexcept
    {
        return {0.0f, GetLaneArea().Y + static_cast<float>(Index) * RowHeight * Scale - ScrollY, ViewSize.X, RowHeight * Scale};
    }
    FGraphRect FSequenceTimeline::GetHeaderRect(int32 Index) const noexcept
    {
        FGraphRect Rect = GetRowRect(Index);
        Rect.Width = GetLaneArea().X;
        return Rect;
    }
    FGraphRect FSequenceTimeline::GetKeyRect(int32 Index, const FSequenceKey& Key) const noexcept
    {
        const float Size = KeySize * Scale;
        const int32 Frame = DraggedKey == Key.Id && bDragMoved ? DragFrame : Key.Frame;
        const FGraphRect Row = GetRowRect(Index);
        return {FrameToX(static_cast<float>(Frame)) - Size * 0.5f, Row.Center().Y - Size * 0.5f, Size, Size};
    }

    // --- Ratón ------------------------------------------------------------------------------------

    int32 FSequenceTimeline::FindRow(float Y) const noexcept
    {
        const float Top = GetLaneArea().Y;
        const auto Row = static_cast<int32>(std::floor((Y - Top + ScrollY) / (RowHeight * Scale)));
        return Y >= Top && Row >= 0 && static_cast<size_t>(Row) < Sequence.Tracks.size() ? Row : INDEX_NONE;
    }

    const FSequenceKey* FSequenceTimeline::HitKey(const FVector2& Point, int32& OutRow) const noexcept
    {
        OutRow = FindRow(Point.Y);
        if (OutRow == INDEX_NONE || Point.X < GetLaneArea().X)
        {
            return nullptr;
        }
        // Si se pisan, la más cercana al ratón.
        const FSequenceKey* Best = nullptr;
        float BestDistance = 0.0f;
        for (const FSequenceKey& Key : Sequence.Tracks[static_cast<size_t>(OutRow)].Keys)
        {
            const FGraphRect Rect = GetKeyRect(OutRow, Key);
            const float Distance = std::abs(Rect.Center().X - Point.X);
            if (Rect.Contains(Point) && (Best == nullptr || Distance < BestDistance))
            {
                Best = &Key;
                BestDistance = Distance;
            }
        }
        return Best;
    }

    ESequenceGesture FSequenceTimeline::MouseDown(const FVector2& Point)
    {
        CancelGesture();
        int32 Row = INDEX_NONE;
        const FSequenceKey* const Key = HitKey(Point, Row);
        const int32 KeyId = Key != nullptr ? Key->Id : 0;
        const int32 KeyFrame = Key != nullptr ? Key->Frame : 0;
        bool bChanged = SelectTrack(Row);
        if (Point.X < GetLaneArea().X)
        {
            return bChanged ? ESequenceGesture::Selected : ESequenceGesture::None;
        }
        CursorBefore = Cursor;
        if (KeyId != 0)
        {
            bChanged = SetCursor(KeyFrame) || bChanged;
            DraggedKey = KeyId;
            DragFrame = KeyFrame;
            DragFrom = Point;
            bDragMoved = false;
        }
        else
        {
            bScrubbing = true;
            bChanged = SetCursor(static_cast<int32>(std::lround(XToFrame(Point.X)))) || bChanged;
        }
        return bChanged ? ESequenceGesture::Selected : ESequenceGesture::None;
    }

    ESequenceGesture FSequenceTimeline::MouseMove(const FVector2& Point)
    {
        if (bScrubbing)
        {
            return SetCursor(static_cast<int32>(std::lround(XToFrame(Point.X)))) ? ESequenceGesture::Selected : ESequenceGesture::None;
        }
        if (DraggedKey != 0)
        {
            bDragMoved = bDragMoved || std::abs(Point.X - DragFrom.X) >= DragThreshold * Scale;
            if (bDragMoved)
            {
                // Desde donde se cogió: la clave no da un salto hasta el ratón al empezar.
                DragFrame = std::clamp(Cursor + static_cast<int32>(std::lround((Point.X - DragFrom.X) / PixelsPerFrame)), 0, Sequence.Duration);
            }
        }
        return ESequenceGesture::None;
    }

    ESequenceGesture FSequenceTimeline::MouseUp(const FVector2& Point)
    {
        MouseMove(Point);
        const int32 Id = std::exchange(DraggedKey, 0);
        const bool bMoved = std::exchange(bDragMoved, false);
        const bool bScrubbed = std::exchange(bScrubbing, false);
        if (Id != 0 && bMoved)
        {
            // Sobre otra clave no se suelta encima: se queda donde estaba, y el panel lo dice.
            return PlaceKey(Id, DragFrame, false) ? ESequenceGesture::KeyMoved : ESequenceGesture::Selected;
        }
        return bScrubbed ? ESequenceGesture::Selected : ESequenceGesture::None;
    }

    ESequenceGesture FSequenceTimeline::DoubleClick(const FVector2& Point)
    {
        CancelGesture();
        int32 Row = INDEX_NONE;
        const FSequenceKey* const Key = HitKey(Point, Row);
        if (Row == INDEX_NONE)
        {
            return ESequenceGesture::None;
        }
        const int32 Frame = Key != nullptr ? Key->Frame : static_cast<int32>(std::lround(XToFrame(Point.X)));
        const bool bKey = Key != nullptr;
        SelectTrack(Row);
        if (Point.X < GetLaneArea().X)
        {
            return ESequenceGesture::EditTrack;
        }
        SetCursor(Frame);
        return bKey || GetKey() != nullptr ? ESequenceGesture::EditKey : ESequenceGesture::AddKey;
    }

    void FSequenceTimeline::SelectUnderMouse(const FVector2& Point)
    {
        int32 Row = INDEX_NONE;
        const FSequenceKey* const Key = HitKey(Point, Row);
        const int32 Frame = Key != nullptr ? Key->Frame : Cursor;
        SelectTrack(Row);
        SetCursor(Frame);
    }

    bool FSequenceTimeline::CancelGesture()
    {
        const bool bActive = DraggedKey != 0 || bScrubbing;
        DraggedKey = 0;
        bDragMoved = false;
        if (std::exchange(bScrubbing, false))
        {
            SetCursor(CursorBefore);
        }
        return bActive;
    }

    // --- Textos -----------------------------------------------------------------------------------

    FString FSequenceTimeline::DescribeTrack(int32 Index) const
    {
        const FSequenceTrack& Track = Sequence.Tracks[static_cast<size_t>(Index)];
        return FormatText(FARO_TEXT("Cinematica", "PistaDetalle", "{}. Pista {} de {}, {}."), GetTrackName(Track), Index + 1, Sequence.Tracks.size(), MakeKeyCount(Track.Keys.size()));
    }

    FString FSequenceTimeline::DescribeKey(const FSequenceTrack& Track, const FSequenceKey& Key) const
    {
        const auto Index = std::ranges::find(Track.Keys, Key.Id, &FSequenceKey::Id) - Track.Keys.begin();
        return FormatText(FARO_TEXT("Cinematica", "ClaveDetalle", "{}: {}. Clave {} de {} de {}."), DescribeSequenceTime(Key.Frame), DescribeSequenceKey(Track, Key, Namer), Index + 1,
                          Track.Keys.size(), GetTrackName(Track));
    }

    FString FSequenceTimeline::DescribePosition() const
    {
        const FSequenceTrack* const Track = GetTrack();
        if (Track == nullptr)
        {
            return FormatText(FARO_TEXT("Cinematica", "PosicionVacia", "{}. Sin pistas."), DescribeSequenceTime(Cursor));
        }
        const FSequenceKey* const Key = GetKey();
        return Key != nullptr ? DescribeKey(*Track, *Key)
                              : FormatText(FARO_TEXT("Cinematica", "PosicionSinClave", "{}, sin clave. {}"), DescribeSequenceTime(Cursor), DescribeTrack(TrackIndex));
    }

    FString FSequenceTimeline::DescribeAll() const
    {
        FString Text = FormatText(FARO_TEXT("Cinematica", "ResumenDuracion", "Dura {}. Pistas: {}."), DescribeSequenceTime(Sequence.Duration), Sequence.Tracks.size());
        TArray<std::pair<const FSequenceTrack*, const FSequenceKey*>> Keys;
        for (const FSequenceTrack& Track : Sequence.Tracks)
        {
            for (const FSequenceKey& Key : Track.Keys)
            {
                Keys.emplace_back(&Track, &Key);
            }
        }
        std::ranges::stable_sort(Keys, {}, [](const auto& Entry) { return Entry.second->Frame; });
        for (const auto& [Track, Key] : Keys)
        {
            Text = FString::Printf("{}\r\n{}", Text,
                                   FormatText(FARO_TEXT("Cinematica", "ResumenClave", "{}. {}: {}."), DescribeSequenceTime(Key->Frame), GetTrackName(*Track),
                                              DescribeSequenceKey(*Track, *Key, Namer)));
        }
        return Text;
    }
}
