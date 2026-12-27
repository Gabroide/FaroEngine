// EffectModel.cpp — ver EffectModel.h.
#include "Effects/EffectModel.h"

#include <algorithm>
#include <cmath>

#include "Details/ColorText.h"
#include "Details/DetailsModel.h"

namespace Faro::Editor
{
    FARO_IMPLEMENT_CLASS(UParticleEmitterObject);

    namespace
    {
        FString Num(double Value) { return FormatPropertyNumber(std::round(Value * 100.0) / 100.0); }
        // "de 0,6 a 1,1", o "0,6" si son iguales.
        FString Range(float A, float B)
        {
            const float Low = std::min(A, B);
            const float High = std::max(A, B);
            return Low == High ? Num(Low) : FormatText(FARO_TEXT("Particulas", "DescRango", "de {} a {}"), Num(Low), Num(High));
        }
        FString Join(const FString& A, const FString& B) { return A.IsEmpty() ? B : B.IsEmpty() ? A : FString::Printf("{} {}", A, B); }

        FString DescribeSpawn(const FParticleSpawnModule& Module)
        {
            FString Text;
            if (Module.Rate > 0.0f)
            {
                Text = FormatText(FARO_TEXT("Particulas", "DescRitmo", "Nacen {} partículas por segundo."), Num(Module.Rate));
            }
            if (Module.BurstCount > 0)
            {
                Text = Join(Text, Module.BurstInterval > 0.0f
                                      ? FormatText(FARO_TEXT("Particulas", "DescRafagas", "Ráfagas de {} cada {} segundos."), Module.BurstCount,
                                                   Num(std::max(Module.BurstInterval, FFlashLimiter::MinFlashSeconds)))
                                      : FormatText(FARO_TEXT("Particulas", "DescRafaga", "Una ráfaga de {} al empezar."), Module.BurstCount));
            }
            if (Text.IsEmpty())
            {
                return FARO_TEXT("Particulas", "DescNada", "No nace ninguna partícula.").ToString();
            }
            Text = Join(Text, FormatText(FARO_TEXT("Particulas", "DescVida", "Viven {} segundos."), Range(Module.MinLifetime, Module.MaxLifetime)));
            switch (Module.Shape)
            {
            case EParticleShape::Point: return Join(Text, FARO_TEXT("Particulas", "DescPunto", "Salen de un punto.").ToString());
            case EParticleShape::Sphere: return Join(Text, FormatText(FARO_TEXT("Particulas", "DescEsfera", "Salen de una esfera de {} centímetros de radio."), Num(Module.Radius)));
            case EParticleShape::Disc: break;
            }
            return Join(Text, FormatText(FARO_TEXT("Particulas", "DescDisco", "Salen de un disco de {} centímetros de radio."), Num(Module.Radius)));
        }

        FString DescribeVelocity(const FParticleVelocityModule& Module)
        {
            FString Text;
            if (Module.MinSpeed <= 0.0f && Module.MaxSpeed <= 0.0f)
            {
                Text = FARO_TEXT("Particulas", "DescQuietas", "Nacen quietas.").ToString();
            }
            else
            {
                const FVector3& Way = Module.Direction;
                const float Side = std::sqrt(Way.X * Way.X + Way.Y * Way.Y);
                const FText Where = Module.ConeAngle >= 150.0f                ? FARO_TEXT("Particulas", "HaciaTodas", "en todas direcciones")
                                    : Way.Z >= Side * 2.0f                    ? FARO_TEXT("Particulas", "HaciaArriba", "hacia arriba") // también sin dirección: es la de serie
                                    : Way.Z <= -Side * 2.0f                   ? FARO_TEXT("Particulas", "HaciaAbajo", "hacia abajo")
                                    : Way.Z > Side * 0.5f                     ? FARO_TEXT("Particulas", "HaciaLadoArriba", "de lado y hacia arriba")
                                    : Way.Z < -Side * 0.5f                    ? FARO_TEXT("Particulas", "HaciaLadoAbajo", "de lado y hacia abajo")
                                                                              : FARO_TEXT("Particulas", "HaciaLado", "de lado");
                Text = FormatText(FARO_TEXT("Particulas", "DescSalen", "Salen {}, con velocidad {} centímetros por segundo y una apertura de {} grados."), Where.ToString(),
                                  Range(Module.MinSpeed, Module.MaxSpeed), Num(Module.ConeAngle));
            }
            if (Module.Gravity != 0.0f)
            {
                Text = Join(Text, (Module.Gravity > 0.0f ? FARO_TEXT("Particulas", "DescCaen", "La gravedad las hace caer.") : FARO_TEXT("Particulas", "DescFlotan", "Flotan hacia arriba."))
                                      .ToString());
            }
            return Module.Drag > 0.0f ? Join(Text, FARO_TEXT("Particulas", "DescFrenan", "El aire las frena.").ToString()) : Text;
        }

        FString DescribeColors(const FParticleColorModule& Module)
        {
            const FString Start = DescribeColor(Module.StartColor);
            const FString Middle = DescribeColor(Module.MiddleColor);
            const FString End = DescribeColor(Module.EndColor);
            // Dos tonos parecidos se llaman igual: «nacen de color naranja, pasan a naranja» no diría nada.
            FString Text = Start == Middle && Middle == End ? FormatText(FARO_TEXT("Particulas", "DescUnColor", "Son de color {}."), Start)
                           : Start == Middle || Middle == End
                               ? FormatText(FARO_TEXT("Particulas", "DescDosColores", "Nacen de color {} y mueren de color {}."), Start, End)
                               : FormatText(FARO_TEXT("Particulas", "DescColores", "Nacen de color {}, pasan a {} y mueren de color {}."), Start, Middle, End);
            Text = Join(Text, FormatText(FARO_TEXT("Particulas", "DescOpacidad", "Opacidad del {} %."), static_cast<int32>(std::lround(Module.Opacity * 100.0f))));
            return Join(Text, (Module.Blend == EParticleBlend::Additive ? FARO_TEXT("Particulas", "DescAditiva", "Suma luz a lo de detrás.")
                                                                        : FARO_TEXT("Particulas", "DescNormal", "Tapa lo de detrás."))
                                  .ToString());
        }

        FString DescribeSize(const FParticleSizeModule& Module)
        {
            const FText Pattern = Module.StartSize == Module.EndSize  ? FARO_TEXT("Particulas", "DescTamano", "Miden {} centímetros.")
                                  : Module.StartSize < Module.EndSize ? FARO_TEXT("Particulas", "DescCrecen", "Crecen de {} a {} centímetros.")
                                                                      : FARO_TEXT("Particulas", "DescEncogen", "Encogen de {} a {} centímetros.");
            const FString Text = FormatText(Pattern, Num(Module.StartSize), Num(Module.EndSize));
            return Module.Trail > 0.0f ? Join(Text, FARO_TEXT("Particulas", "DescEstela", "Dejan estela.").ToString()) : Text;
        }
    }

    FText GetEffectModuleName(EEffectModule Module)
    {
        switch (Module)
        {
        case EEffectModule::Spawn: return FARO_TEXT("Particulas", "ModAparicion", "Aparición");
        case EEffectModule::Velocity: return FARO_TEXT("Particulas", "ModVelocidad", "Velocidad");
        case EEffectModule::Color: return FARO_TEXT("Particulas", "ModColor", "Color");
        case EEffectModule::Size: return FARO_TEXT("Particulas", "ModTamano", "Tamaño");
        case EEffectModule::General: break;
        }
        return FARO_TEXT("Particulas", "ModGeneral", "General");
    }

    FString DescribeEffectModule(const FParticleEmitter& Emitter, EEffectModule Module)
    {
        switch (Module)
        {
        case EEffectModule::Spawn: return DescribeSpawn(Emitter.Spawn);
        case EEffectModule::Velocity: return DescribeVelocity(Emitter.Velocity);
        case EEffectModule::Color: return DescribeColors(Emitter.Color);
        case EEffectModule::Size: return DescribeSize(Emitter.Size);
        case EEffectModule::General: break;
        }
        FString Text = Emitter.bEnabled ? FString::Printf("{}.", Emitter.Name) : FormatText(FARO_TEXT("Particulas", "DescDesactivado", "{}, desactivado."), Emitter.Name);
        for (int32 Index = 1; Index < EffectModuleCount; ++Index)
        {
            Text = Join(Text, DescribeEffectModule(Emitter, static_cast<EEffectModule>(Index)));
        }
        return Text;
    }

    FString DescribeEffectPreview(const FParticleSystemInstance& Instance)
    {
        TArray<Renderer::FParticleSprite> Sprites;
        Instance.AppendSprites(Sprites);
        if (Instance.GetSystem() == nullptr || Sprites.empty())
        {
            return FARO_TEXT("Particulas", "VistaVacia", "Ahora no hay ninguna partícula.").ToString();
        }
        FString Text = FormatText(FARO_TEXT("Particulas", "VistaCuenta", "Partículas ahora: {}."), Sprites.size());
        const TArray<FParticleEmitter>& Emitters = Instance.GetSystem()->Emitters;
        for (size_t Index = 0; Index < Emitters.size() && Emitters.size() > 1; ++Index)
        {
            Text = Join(Text, FString::Printf("{}: {}.", Emitters[Index].Name, Instance.GetParticleCount(static_cast<int32>(Index))));
        }
        FVector3 Low = Sprites[0].Position;
        FVector3 High = Low;
        for (const Renderer::FParticleSprite& Sprite : Sprites)
        {
            const float Half = Sprite.Size * 0.5f;
            Low = {std::min(Low.X, Sprite.Position.X - Half), std::min(Low.Y, Sprite.Position.Y - Half), std::min(Low.Z, Sprite.Position.Z - Half)};
            High = {std::max(High.X, Sprite.Position.X + Half), std::max(High.Y, Sprite.Position.Y + Half), std::max(High.Z, Sprite.Position.Z + Half)};
        }
        const auto Whole = [](float Value) { return static_cast<int32>(std::lround(Value)); };
        Text = Join(Text, FormatText(FARO_TEXT("Particulas", "VistaMedidas", "Ocupan {} centímetros de ancho y {} de alto."), Whole(std::max(High.X - Low.X, High.Y - Low.Y)),
                                     Whole(High.Z - Low.Z)));
        // Respecto al origen del efecto: un humo que sube mucho y unas chispas que caen no se colocan igual.
        Text = Join(Text, FormatText(FARO_TEXT("Particulas", "VistaAltura", "Van de {} a {} centímetros de altura sobre el origen."), Whole(Low.Z), Whole(High.Z)));
        return Text;
    }

    void UParticleEmitterObject::Set(const FParticleEmitter& Emitter)
    {
        EmitterName = Emitter.Name;
        bEnabled = Emitter.bEnabled;
        Spawn = Emitter.Spawn;
        Velocity = Emitter.Velocity;
        Color = Emitter.Color;
        Size = Emitter.Size;
    }

    FParticleEmitter UParticleEmitterObject::Get() const
    {
        FParticleEmitter Emitter;
        Emitter.Name = EmitterName;
        Emitter.bEnabled = bEnabled;
        Emitter.Spawn = Spawn;
        Emitter.Velocity = Velocity;
        Emitter.Color = Color;
        Emitter.Size = Size;
        Emitter.Sanitize();
        return Emitter;
    }

    // --- Documento --------------------------------------------------------------------------------

    UParticleEmitterObject* FEffectModel::MakeObject(const FParticleEmitter& Emitter)
    {
        auto* const Object = NewObject<UParticleEmitterObject>();
        Object->AddToRoot();
        Object->Set(Emitter);
        return Object;
    }

    void FEffectModel::Clear()
    {
        for (const FEntry& Entry : Emitters)
        {
            Entry.Object->RemoveFromRoot();
        }
        Emitters.clear();
    }

    void FEffectModel::SetSystem(const FParticleSystem& System)
    {
        Clear();
        History.clear();
        Cursor = 0;
        bCanMerge = false;
        Pending.reset();
        for (const FParticleEmitter& Emitter : System.Emitters)
        {
            Emitters.push_back({++LastId, MakeObject(Emitter)});
        }
        Selection = {Emitters.empty() ? 0 : Emitters.front().Id, EEffectModule::General};
        ++Revision;
        ++Structure;
        MarkSaved();
    }

    FParticleSystem FEffectModel::GetSystem() const
    {
        FParticleSystem System;
        for (const FEntry& Entry : Emitters)
        {
            System.Emitters.push_back(Entry.Object->Get());
        }
        return System;
    }

    UParticleEmitterObject* FEffectModel::Find(int32 Id) const
    {
        const auto Found = std::ranges::find(Emitters, Id, &FEntry::Id);
        return Found != Emitters.end() ? Found->Object : nullptr;
    }

    bool FEffectModel::Select(const FEffectRef& Ref)
    {
        if (Ref.Emitter == 0 ? Ref.Module != EEffectModule::General : Find(Ref.Emitter) == nullptr)
        {
            return false;
        }
        Selection = Ref;
        bCanMerge = false;
        return true;
    }

    int32 FEffectModel::GetSelectedIndex() const
    {
        const auto Found = std::ranges::find(Emitters, Selection.Emitter, &FEntry::Id);
        return Found != Emitters.end() ? static_cast<int32>(Found - Emitters.begin()) : INDEX_NONE;
    }

    // --- Historial --------------------------------------------------------------------------------

    FEffectModel::FSnapshot FEffectModel::Capture() const
    {
        FSnapshot Snapshot;
        for (const FEntry& Entry : Emitters)
        {
            Snapshot.Emitters.emplace_back(Entry.Id, Entry.Object->Get());
        }
        Snapshot.Selection = Selection;
        return Snapshot;
    }

    void FEffectModel::Restore(const FSnapshot& Snapshot)
    {
        TArray<FEntry> Old = std::exchange(Emitters, {});
        const auto SameId = [](const FEntry& Entry, const std::pair<int32, FParticleEmitter>& Saved) { return Entry.Id == Saved.first; };
        const bool bSameList = std::ranges::equal(Old, Snapshot.Emitters, SameId);
        for (const auto& [Id, Emitter] : Snapshot.Emitters)
        {
            // El mismo objeto si sigue existiendo: Detalles no pierde el foco al deshacer un valor.
            const auto Found = std::ranges::find(Old, Id, &FEntry::Id);
            if (Found != Old.end())
            {
                Found->Object->Set(Emitter);
                Emitters.push_back(*Found);
                Old.erase(Found);
            }
            else
            {
                Emitters.push_back({Id, MakeObject(Emitter)});
            }
        }
        for (const FEntry& Entry : Old)
        {
            Entry.Object->RemoveFromRoot();
        }
        Selection = Snapshot.Selection;
        ++Revision;
        Structure += bSameList ? 0 : 1;
        bCanMerge = false;
    }

    void FEffectModel::Record(const FString& Label, FSnapshot Before, bool bMerge)
    {
        ++Revision;
        if (bMerge && bCanMerge && Cursor > 0 && Cursor == History.size() && History.back().Label == Label)
        {
            History.back().After = Capture();
            return;
        }
        History.resize(Cursor); // lo que se podía rehacer ya no encaja
        History.push_back({Label, std::move(Before), Capture()});
        if (History.size() > MaxSteps)
        {
            History.erase(History.begin());
        }
        Cursor = History.size();
        bCanMerge = true;
    }

    void FEffectModel::BeginChange(const FString& Label, bool bMerge)
    {
        Pending = Capture();
        PendingLabel = Label;
        bPendingMerge = bMerge;
    }

    bool FEffectModel::EndChange()
    {
        if (!Pending)
        {
            return false;
        }
        FSnapshot Before = *std::exchange(Pending, std::nullopt);
        for (const FEntry& Entry : Emitters)
        {
            if (Entry.Object->EmitterName.TrimStartAndEnd().IsEmpty())
            {
                Entry.Object->EmitterName = MakeUniqueName({}); // sin nombre, su fila no diría nada
            }
        }
        FParticleSystem Old;
        for (auto& [Id, Emitter] : Before.Emitters)
        {
            Old.Emitters.push_back(Emitter);
        }
        if (WriteParticlePayload(Old) == WriteParticlePayload(GetSystem()))
        {
            return false;
        }
        Record(PendingLabel, std::move(Before), bPendingMerge);
        return true;
    }

    bool FEffectModel::Undo()
    {
        if (Cursor == 0)
        {
            return false;
        }
        Restore(FSnapshot(History[--Cursor].Before));
        return true;
    }

    bool FEffectModel::Redo()
    {
        if (Cursor >= History.size())
        {
            return false;
        }
        Restore(FSnapshot(History[Cursor++].After));
        return true;
    }

    // --- Lista de emisores ------------------------------------------------------------------------

    FString FEffectModel::MakeUniqueName(const FString& Base) const
    {
        FString Name = Base.IsEmpty() ? FARO_TEXT("Particulas", "NombreEmisor", "Emisor").ToString() : Base;
        const FString First = Name;
        for (int32 Number = 2; std::ranges::any_of(Emitters, [&Name](const FEntry& Entry) { return Entry.Object->EmitterName == Name; }); ++Number)
        {
            Name = FString::Printf("{} {}", First, Number);
        }
        return Name;
    }

    bool FEffectModel::Add(FParticleEmitter Emitter)
    {
        if (GetEmitterCount() >= MaxParticleEmitters)
        {
            return false;
        }
        FSnapshot Before = Capture();
        Emitter.Name = MakeUniqueName(Emitter.Name);
        // Detrás del elegido; sin ninguno, al final.
        const int32 Index = GetSelectedIndex();
        const auto Where = Index != INDEX_NONE ? Emitters.begin() + Index + 1 : Emitters.end();
        Emitters.insert(Where, {++LastId, MakeObject(Emitter)});
        Selection = {LastId, EEffectModule::General};
        ++Structure;
        Record(FormatText(FARO_TEXT("Particulas", "HistAnadir", "Añadir {}"), Emitter.Name), std::move(Before));
        return true;
    }

    bool FEffectModel::Duplicate() { return GetSelected() != nullptr && Add(GetSelected()->Get()); }

    bool FEffectModel::Delete()
    {
        const int32 Index = GetSelectedIndex();
        if (Index == INDEX_NONE)
        {
            return false;
        }
        FSnapshot Before = Capture();
        const auto It = Emitters.begin() + Index;
        const FString Name = It->Object->EmitterName;
        It->Object->RemoveFromRoot();
        Emitters.erase(It);
        // El que ocupa su sitio o, si era el último, el anterior.
        Selection = Emitters.empty() ? FEffectRef{} : FEffectRef{Emitters[static_cast<size_t>(std::min(Index, GetEmitterCount() - 1))].Id, EEffectModule::General};
        ++Structure;
        Record(FormatText(FARO_TEXT("Particulas", "HistEliminar", "Eliminar {}"), Name), std::move(Before));
        return true;
    }

    bool FEffectModel::Move(int32 Direction)
    {
        const int32 Index = GetSelectedIndex();
        const int32 Target = Index + Direction;
        if (Index == INDEX_NONE || Target < 0 || Target >= GetEmitterCount())
        {
            return false;
        }
        FSnapshot Before = Capture();
        std::swap(Emitters[static_cast<size_t>(Index)], Emitters[static_cast<size_t>(Target)]);
        ++Structure;
        Record(FormatText(FARO_TEXT("Particulas", "HistMover", "Mover {}"), GetSelected()->EmitterName), std::move(Before));
        return true;
    }

    bool FEffectModel::ToggleEnabled()
    {
        UParticleEmitterObject* const Object = GetSelected();
        if (Object == nullptr)
        {
            return false;
        }
        FSnapshot Before = Capture();
        Object->bEnabled = !Object->bEnabled;
        Record(FormatText(Object->bEnabled ? FARO_TEXT("Particulas", "HistActivar", "Activar {}") : FARO_TEXT("Particulas", "HistDesactivar", "Desactivar {}"), Object->EmitterName),
               std::move(Before));
        return true;
    }

    // --- Textos -----------------------------------------------------------------------------------

    TArray<FEffectRow> FEffectModel::BuildRows() const
    {
        TArray<FEffectRow> Rows;
        Rows.push_back({{}, 0, FormatText(FARO_TEXT("Particulas", "FilaEfecto", "Efecto completo, emisores: {}"), Emitters.size())});
        for (const FEntry& Entry : Emitters)
        {
            const FParticleEmitter Emitter = Entry.Object->Get();
            Rows.push_back({{Entry.Id, EEffectModule::General}, 1,
                            Emitter.bEnabled ? Emitter.Name : FormatText(FARO_TEXT("Particulas", "FilaDesactivado", "{}, desactivado"), Emitter.Name)});
            for (int32 Index = 1; Index < EffectModuleCount; ++Index)
            {
                const auto Module = static_cast<EEffectModule>(Index);
                Rows.push_back({{Entry.Id, Module}, 2, FString::Printf("{}. {}", GetEffectModuleName(Module), DescribeEffectModule(Emitter, Module))});
            }
        }
        return Rows;
    }

    FString FEffectModel::DescribeSelection() const
    {
        const UParticleEmitterObject* const Object = GetSelected();
        if (Object == nullptr)
        {
            return DescribeSystem();
        }
        const FString Text = DescribeEffectModule(Object->Get(), Selection.Module);
        return Selection.Module == EEffectModule::General ? Text : FString::Printf("{}, {}. {}", Object->EmitterName, GetEffectModuleName(Selection.Module), Text);
    }

    FString FEffectModel::DescribeSystem() const
    {
        FString Text = FormatText(FARO_TEXT("Particulas", "DescEfecto", "Emisores: {}."), Emitters.size());
        for (const FEntry& Entry : Emitters)
        {
            Text = Join(Text, DescribeEffectModule(Entry.Object->Get(), EEffectModule::General));
        }
        return Text;
    }

    TArray<FString> FEffectModel::Check() const
    {
        TArray<FString> Problems;
        if (Emitters.empty())
        {
            Problems.push_back(FARO_TEXT("Particulas", "ErrSinEmisores", "El efecto no tiene emisores: no se verá nada.").ToString());
        }
        for (const FEntry& Entry : Emitters)
        {
            const FParticleEmitter Emitter = Entry.Object->Get();
            const auto Add = [&](const FText& Pattern) { Problems.push_back(FormatText(Pattern, Emitter.Name)); };
            if (!Emitter.bEnabled)
            {
                Add(FARO_TEXT("Particulas", "ErrDesactivado", "{}: está desactivado y no se ve."));
                continue;
            }
            if (Emitter.Spawn.Rate <= 0.0f && Emitter.Spawn.BurstCount <= 0)
            {
                Add(FARO_TEXT("Particulas", "ErrSinNacer", "{}: no nace ninguna partícula. Sube el ritmo o el tamaño de la ráfaga."));
            }
            if (Emitter.Spawn.BurstCount > 0 && Emitter.Spawn.BurstInterval > 0.0f && Emitter.Spawn.BurstInterval < FFlashLimiter::MinFlashSeconds)
            {
                Add(FARO_TEXT("Particulas", "ErrRafagas", "{}: las ráfagas irán cada 0,7 segundos y no tan seguidas como pides, para no provocar destellos peligrosos."));
            }
            if (Emitter.Color.Opacity <= 0.0f)
            {
                Add(FARO_TEXT("Particulas", "ErrTransparente", "{}: es del todo transparente."));
            }
            if (Emitter.Size.StartSize <= 0.0f && Emitter.Size.EndSize <= 0.0f)
            {
                Add(FARO_TEXT("Particulas", "ErrSinTamano", "{}: su tamaño es cero."));
            }
            // Las que caben a la vez frente a las que harían falta para mantener el ritmo.
            const float Average = (Emitter.Spawn.MinLifetime + Emitter.Spawn.MaxLifetime) * 0.5f;
            const float Needed = Emitter.Spawn.Rate * Average + static_cast<float>(Emitter.Spawn.BurstCount);
            if (Needed > static_cast<float>(Emitter.Spawn.MaxParticles) * 1.1f)
            {
                Problems.push_back(FormatText(FARO_TEXT("Particulas", "ErrTope", "{}: harían falta unas {} partículas a la vez y el tope es {}. Saldrán a tirones."), Emitter.Name,
                                              static_cast<int32>(Needed), Emitter.Spawn.MaxParticles));
            }
        }
        return Problems;
    }
}
