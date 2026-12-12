// ObjectTests.cpp — UObject y recolector de basura: alcanzabilidad desde raíces, ciclos, objetos
// marcados para destruir, punteros débiles, creación por clase y ausencia de fugas.
//
// Cada prueba comprueba al final que el número de objetos vivos vuelve al de partida y que el
// contador de instancias de las clases de prueba llega a cero: lo primero demuestra que las
// ranuras se liberan, lo segundo que de verdad se llamó al destructor (memoria devuelta).
#include "Object/GarbageCollector.h"
#include "Object/Object.h"
#include "Object/WeakObjectPtr.h"
#include "Reflection/Registry.h"
#include "TestFramework.h"

using namespace Faro;

namespace ObjectTestTypes
{
    int32 GLiveNodes = 0;
    int32 GBeginDestroyCalls = 0;

    // Nodo de grafo: una referencia suelta y una lista.
    class UGcTestNode : public UObject
    {
        FARO_CLASS(UGcTestNode, UObject)
    public:
        FARO_PROPERTY("Prueba", int32, Value) = 0;

        UGcTestNode() { ++GLiveNodes; }
        ~UGcTestNode() override { --GLiveNodes; }

        void AddReferencedObjects(FReferenceCollector& Collector) override
        {
            Super::AddReferencedObjects(Collector);
            Collector.AddReferencedObject(Next);
            Collector.AddReferencedObjects(Children);
        }

        UGcTestNode* Next = nullptr;
        TArray<UGcTestNode*> Children;

    protected:
        void BeginDestroy() override { ++GBeginDestroyCalls; }
    };

    // Abstracta: no se puede crear por clase.
    class UGcTestAbstract : public UObject
    {
        FARO_CLASS(UGcTestAbstract, UObject)
    public:
        virtual void MustImplement() = 0;
    };

    FARO_IMPLEMENT_CLASS(UGcTestNode);
}

using namespace ObjectTestTypes;

FARO_TEST(Object, NewObjectRegistersAndNames)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UGcTestNode* Named = NewObject<UGcTestNode>(nullptr, FName("Raiz"));
    UGcTestNode* Child = NewObject<UGcTestNode>(Named);
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline + 2);
    FARO_EXPECT(Named->GetName() == FName("Raiz"));
    FARO_EXPECT(Child->GetOuter() == Named);
    FARO_EXPECT(Child->GetName().ToString().View().starts_with("UGcTestNode_"));
    FARO_EXPECT(Child->GetPathName().View().starts_with("Raiz.UGcTestNode_"));
    FARO_EXPECT(Child->GetTypedOuter<UGcTestNode>() == Named);
    FARO_EXPECT(Child->IsA<UObject>() && Child->IsA<UGcTestNode>());
    FARO_EXPECT(Cast<UGcTestNode>(static_cast<UObject*>(Child)) == Child);

    FGarbageCollector::Collect();
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
    FARO_EXPECT(GLiveNodes == 0);
}

FARO_TEST(Object, NewObjectByClass)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    const UClass* Class = FReflectionRegistry::FindClass("UGcTestNode");
    FARO_EXPECT(Class != nullptr && Class->CanConstruct());
    UObject* Object = Class != nullptr ? NewObject(*Class) : nullptr;
    FARO_EXPECT(Cast<UGcTestNode>(Object) != nullptr);
    FARO_EXPECT(Object != nullptr && &Object->GetClass() == Class);

    // Abstracta o que no deriva de UObject: no se crea nada y no se fuga nada.
    FARO_EXPECT(!UGcTestAbstract::StaticClass().CanConstruct());
    FARO_EXPECT(NewObject(UGcTestAbstract::StaticClass()) == nullptr);

    FGarbageCollector::Collect();
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
    FARO_EXPECT(GLiveNodes == 0);
}

FARO_TEST(Object, RootsKeepReachableGraphAlive)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UGcTestNode* Root = NewObject<UGcTestNode>();
    Root->AddToRoot();
    Root->Next = NewObject<UGcTestNode>();
    Root->Next->Value = 7;
    Root->Children.push_back(NewObject<UGcTestNode>());
    Root->Children.push_back(NewObject<UGcTestNode>());
    UGcTestNode* Orphan = NewObject<UGcTestNode>();
    TWeakObjectPtr<UGcTestNode> WeakOrphan = Orphan;
    TWeakObjectPtr<UGcTestNode> WeakNext = Root->Next;

    const FGarbageCollectionStats Stats = FGarbageCollector::Collect();
    FARO_EXPECT(Stats.NumFreed == 1);
    FARO_EXPECT(GLiveNodes == 4);
    FARO_EXPECT(!WeakOrphan.IsValid() && WeakOrphan.IsStale());
    FARO_EXPECT(WeakNext.IsValid() && WeakNext->Value == 7);

    // Sin raíz, cae todo el grafo de una vez.
    Root->RemoveFromRoot();
    FGarbageCollector::Collect();
    FARO_EXPECT(!WeakNext.IsValid());
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
    FARO_EXPECT(GLiveNodes == 0);
}

FARO_TEST(Object, UnreachableCyclesAreFreed)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    GBeginDestroyCalls = 0;
    // A → B → C → A: con conteo de referencias fugaría; con marcado no.
    UGcTestNode* A = NewObject<UGcTestNode>();
    UGcTestNode* B = NewObject<UGcTestNode>();
    UGcTestNode* C = NewObject<UGcTestNode>();
    A->Next = B;
    B->Next = C;
    C->Next = A;
    A->Children.push_back(A); // Y una referencia a sí mismo.

    const FGarbageCollectionStats Stats = FGarbageCollector::Collect();
    FARO_EXPECT(Stats.NumFreed == 3);
    FARO_EXPECT(GBeginDestroyCalls == 3);
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
    FARO_EXPECT(GLiveNodes == 0);
}

FARO_TEST(Object, PendingKillClearsStrongReferences)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UGcTestNode* Holder = NewObject<UGcTestNode>();
    Holder->AddToRoot();
    UGcTestNode* Victim = NewObject<UGcTestNode>();
    Holder->Next = Victim;
    Holder->Children = {Victim, NewObject<UGcTestNode>(), Victim};
    TWeakObjectPtr<UGcTestNode> Weak = Victim;

    Victim->MarkPendingKill();
    // Antes de recolectar: IsValid y el puntero débil ya lo dan por muerto (salvo que se pida).
    FARO_EXPECT(!IsValid(Victim));
    FARO_EXPECT(Weak.Get() == nullptr);
    FARO_EXPECT(Weak.Get(true) == Victim);

    const FGarbageCollectionStats Stats = FGarbageCollector::Collect();
    FARO_EXPECT(Stats.NumFreed == 1);
    FARO_EXPECT(Stats.NumClearedReferences == 3);
    // Ningún puntero colgante: las tres referencias fuertes quedaron a nulo.
    FARO_EXPECT(Holder->Next == nullptr);
    FARO_EXPECT(Holder->Children.size() == 3 && Holder->Children[0] == nullptr && Holder->Children[2] == nullptr);
    FARO_EXPECT(Holder->Children[1] != nullptr);
    FARO_EXPECT(Weak.Get(true) == nullptr && Weak.IsStale());

    // Una raíz marcada para destruir también se libera.
    Holder->MarkPendingKill();
    FGarbageCollector::Collect();
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
    FARO_EXPECT(GLiveNodes == 0);
}

FARO_TEST(Object, WeakPointerSurvivesSlotReuse)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UGcTestNode* First = NewObject<UGcTestNode>();
    const int32 Slot = First->GetObjectIndex();
    TWeakObjectPtr<UGcTestNode> Weak = First;
    FGarbageCollector::Collect();

    // El siguiente objeto reutiliza la ranura libre, pero con otra serie: el débil no "revive".
    UGcTestNode* Second = NewObject<UGcTestNode>();
    FARO_EXPECT(Second->GetObjectIndex() == Slot);
    FARO_EXPECT(Weak.Get() == nullptr);
    TWeakObjectPtr<UGcTestNode> Empty;
    FARO_EXPECT(!Empty.IsValid() && !Empty.IsStale());

    FGarbageCollector::Collect();
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
}

FARO_TEST(Object, LongChainDoesNotOverflow)
{
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    // Marcado iterativo: una cadena larga no desborda la pila. (2000 y no más porque en Debug
    // cada referencia se valida contra toda la tabla.)
    UGcTestNode* Head = NewObject<UGcTestNode>();
    Head->AddToRoot();
    UGcTestNode* Tail = Head;
    for (int32 Index = 0; Index < 2000; ++Index)
    {
        Tail->Next = NewObject<UGcTestNode>();
        Tail = Tail->Next;
    }
    FARO_EXPECT(FGarbageCollector::Collect().NumReachable >= 2001);
    FARO_EXPECT(GLiveNodes == 2001);

    Head->RemoveFromRoot();
    FARO_EXPECT(FGarbageCollector::Collect().NumFreed == 2001);
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == Baseline);
    FARO_EXPECT(GLiveNodes == 0);
}

FARO_TEST(Object, DestroyAllObjectsFreesRoots)
{
    // Solo objetos de esta prueba: se parte de una tabla sin objetos de otras pruebas.
    FGarbageCollector::Collect();
    const int32 Baseline = FUObjectArray::Get().GetNumLiveObjects();
    UGcTestNode* Root = NewObject<UGcTestNode>();
    Root->AddToRoot();
    Root->Next = NewObject<UGcTestNode>();
    FARO_EXPECT(FGarbageCollector::DestroyAllObjects() == Baseline + 2);
    FARO_EXPECT(FUObjectArray::Get().GetNumLiveObjects() == 0);
    FARO_EXPECT(GLiveNodes == 0);
}
