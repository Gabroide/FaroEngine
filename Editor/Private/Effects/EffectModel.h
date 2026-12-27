// EffectModel.h — el efecto de partículas que se está editando (etapa 13C). Lógica pura, sin ventanas.
//
// Aquí están los emisores, lo elegido y el historial. El panel Efectos lo enseña y el panel Detalles edita las
// propiedades: por eso cada emisor es un UObject, que es lo que Detalles sabe editar.
//
// Lo elegido es un emisor entero o uno de sus módulos; con un módulo, Detalles enseña solo sus propiedades. El
// historial es propio, como el del grafo: deshacer aquí no toca el nivel.
#pragma once

#include <optional>

#include "Effects/ParticleSystem.h"
#include "Object/Object.h"

namespace Faro::Editor
{
    // Los módulos, en el orden de FParticleEmitter. General: el emisor entero.
    enum class EEffectModule : uint8
    {
        General,
        Spawn,
        Velocity,
        Color,
        Size,
    };
    inline constexpr int32 EffectModuleCount = 5;

    // Un emisor tal como lo ve Detalles: los mismos módulos, cada uno en su categoría.
    class UParticleEmitterObject : public UObject
    {
        FARO_CLASS(UParticleEmitterObject, UObject)
        FARO_ACCESSIBILITY(FARO_TEXT("Tipos", "UParticleEmitterObject", "emisor"),
                           FARO_TEXT("Tipos", "UParticleEmitterObject.Description", "Suelta partículas según sus módulos: aparición, velocidad, color y tamaño."))
    public:
        FARO_PROPERTY("General", FString, EmitterName, .Tooltip(FARO_TEXT("Particulas", "EmitterName.Tooltip", "Cómo se llama en la lista de emisores.")));
        FARO_PROPERTY("General", bool, bEnabled, .Tooltip(FARO_TEXT("Particulas", "bEnabled.Tooltip", "Si se desactiva, no suelta partículas, pero no se pierde."))) = true;
        FARO_PROPERTY("Aparición", FParticleSpawnModule, Spawn, .Inline());
        FARO_PROPERTY("Velocidad", FParticleVelocityModule, Velocity, .Inline());
        FARO_PROPERTY("Color", FParticleColorModule, Color, .Inline());
        FARO_PROPERTY("Tamaño", FParticleSizeModule, Size, .Inline());

        void Set(const FParticleEmitter& Emitter);
        [[nodiscard]] FParticleEmitter Get() const;
    };

    struct FEffectRef
    {
        int32 Emitter = 0; // identificador; 0 = el efecto entero
        EEffectModule Module = EEffectModule::General;
        friend bool operator==(const FEffectRef&, const FEffectRef&) = default;
    };

    // Una fila del árbol: el efecto, sus emisores y, debajo de cada uno, sus módulos.
    struct FEffectRow
    {
        FEffectRef Ref;
        int32 Depth = 0;
        FString Text; // se entiende sola: el lector lee una cada vez
        [[nodiscard]] bool IsSameAs(const FEffectRow& Other) const noexcept { return Ref == Other.Ref && Depth == Other.Depth; }
    };

    [[nodiscard]] FText GetEffectModuleName(EEffectModule Module);
    // Qué hace un módulo, o el emisor entero con General, en una o varias frases.
    [[nodiscard]] FString DescribeEffectModule(const FParticleEmitter& Emitter, EEffectModule Module);
    // Lo que se ve ahora: partículas por emisor y lo que ocupa. System: el efecto que corre en Instance.
    [[nodiscard]] FString DescribeEffectPreview(const FParticleSystemInstance& Instance);

    class FEffectModel
    {
    public:
        FEffectModel() = default;
        ~FEffectModel() { Clear(); }
        FEffectModel(const FEffectModel&) = delete;
        FEffectModel& operator=(const FEffectModel&) = delete;

        // Otro efecto: historial vacío y sin cambios.
        void SetSystem(const FParticleSystem& System);
        [[nodiscard]] FParticleSystem GetSystem() const;
        [[nodiscard]] int32 GetEmitterCount() const noexcept { return static_cast<int32>(Emitters.size()); }
        // Cambia con cada cambio del contenido, también al deshacer. Structure, solo si cambia la lista de emisores.
        [[nodiscard]] uint64 GetRevision() const noexcept { return Revision; }
        [[nodiscard]] uint64 GetStructure() const noexcept { return Structure; }

        [[nodiscard]] bool IsModified() const { return WriteParticlePayload(GetSystem()) != Saved; }
        void MarkSaved() { Saved = WriteParticlePayload(GetSystem()); }

        // --- Selección ---------------------------------------------------------------------------
        [[nodiscard]] const FEffectRef& GetSelection() const noexcept { return Selection; }
        bool Select(const FEffectRef& Ref); // falso si no existe
        // El emisor elegido o al que pertenece el módulo elegido; nulo si es el efecto entero.
        [[nodiscard]] UParticleEmitterObject* GetSelected() const { return Find(Selection.Emitter); }
        [[nodiscard]] int32 GetSelectedIndex() const; // INDEX_NONE si es el efecto entero

        // --- Cambios de la lista: apuntan el paso en el historial y dejan elegido el resultado ---------
        // Falso si no se puede: tope de emisores, nada elegido o ya está en el extremo.
        bool Add(FParticleEmitter Emitter);
        bool Duplicate();
        bool Delete();
        bool Move(int32 Direction);
        bool ToggleEnabled();
        // Lo que Detalles escriba en un emisor entre las dos llamadas es un paso. bMerge: continúa el anterior.
        void BeginChange(const FString& Label, bool bMerge);
        bool EndChange(); // falso si no ha cambiado nada

        [[nodiscard]] FString GetUndoLabel() const { return Cursor > 0 ? History[Cursor - 1].Label : FString(); }
        [[nodiscard]] FString GetRedoLabel() const { return Cursor < History.size() ? History[Cursor].Label : FString(); }
        bool Undo();
        bool Redo();

        // --- Textos ------------------------------------------------------------------------------
        [[nodiscard]] TArray<FEffectRow> BuildRows() const;
        // Lo elegido: el efecto, un emisor o un módulo.
        [[nodiscard]] FString DescribeSelection() const;
        [[nodiscard]] FString DescribeSystem() const;
        // Motivos por los que algo no se verá o no será como se ha escrito. Vacía si todo encaja.
        [[nodiscard]] TArray<FString> Check() const;

    private:
        struct FEntry
        {
            int32 Id = 0;
            UParticleEmitterObject* Object = nullptr; // raíz del recolector mientras esté aquí
        };
        struct FSnapshot
        {
            TArray<std::pair<int32, FParticleEmitter>> Emitters;
            FEffectRef Selection;
        };
        struct FStep
        {
            FString Label;
            FSnapshot Before;
            FSnapshot After;
        };

        void Clear();
        [[nodiscard]] UParticleEmitterObject* Find(int32 Id) const;
        [[nodiscard]] FSnapshot Capture() const;
        void Restore(const FSnapshot& Snapshot);
        void Record(const FString& Label, FSnapshot Before, bool bMerge = false);
        [[nodiscard]] FString MakeUniqueName(const FString& Base) const;
        [[nodiscard]] static UParticleEmitterObject* MakeObject(const FParticleEmitter& Emitter);

        static constexpr size_t MaxSteps = 200;

        TArray<FEntry> Emitters;
        FEffectRef Selection;
        int32 LastId = 0;
        uint64 Revision = 0;
        uint64 Structure = 0;
        std::vector<uint8> Saved;
        TArray<FStep> History;
        size_t Cursor = 0; // cuántos pasos están hechos
        bool bCanMerge = false;
        // Cambio en curso entre BeginChange y EndChange.
        std::optional<FSnapshot> Pending;
        FString PendingLabel;
        bool bPendingMerge = false;
    };
}
