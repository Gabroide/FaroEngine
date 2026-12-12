// DelegateTests.cpp — TDelegate (uno), TMulticastDelegate (varios) y los delegados dinámicos
// enlazados por nombre a funciones reflejadas de un UObject.
#include <string>
#include <vector>

#include "Delegate.h"
#include "Delegates/DynamicDelegate.h"
#include "Object/GarbageCollector.h"
#include "TestFramework.h"

using namespace Faro;

namespace DelegateTestTypes
{
    struct FCounter
    {
        int32 Total = 0;
        void Add(int32 Value) { Total += Value; }
        int32 Twice(int32 Value) const { return Value * 2; }
    };

    class UDelegateTarget : public UObject
    {
        FARO_CLASS(UDelegateTarget, UObject)
    public:
        int32 Received = 0;
        float Speed = 0.0f;
        FString LastLabel;
        int32 Calls = 0;

        FARO_FUNCTION("Prueba", Receive)
        void Receive(int32 Value)
        {
            Received += Value;
            ++Calls;
        }

        FARO_FUNCTION("Prueba", Configure)
        void Configure(float NewSpeed, const FString& Label)
        {
            Speed = NewSpeed;
            LastLabel = Label;
            ++Calls;
        }
    };
    FARO_IMPLEMENT_CLASS(UDelegateTarget);
}

using namespace DelegateTestTypes;

FARO_TEST(Delegate, SingleBindExecuteUnbind)
{
    TDelegate<int32(int32)> Doubler;
    FARO_EXPECT(!Doubler.IsBound());
    Doubler.BindLambda([](int32 X) { return X * 2; });
    FARO_EXPECT(Doubler.IsBound() && Doubler.Execute(21) == 42);

    // Enlazar otro sustituye al anterior.
    FCounter Counter;
    Doubler.BindRaw(&Counter, &FCounter::Twice);
    FARO_EXPECT(Doubler.IsBoundToObject(&Counter) && Doubler.Execute(5) == 10);

    Doubler.Unbind();
    FARO_EXPECT(!Doubler.IsBound() && !Doubler.IsBoundToObject(&Counter));

    TDelegate<void(int32)> Adder = TDelegate<void(int32)>::CreateRaw(&Counter, &FCounter::Add);
    FARO_EXPECT(Adder.ExecuteIfBound(3) && Counter.Total == 3);
    Adder.Unbind();
    FARO_EXPECT(!Adder.ExecuteIfBound(3) && Counter.Total == 3);
}

FARO_TEST(Delegate, MulticastOrderAndRemoval)
{
    TMulticastDelegate<int32> Event;
    std::vector<std::string> Calls;
    FDelegateHandle First = Event.Add([&Calls](int32 V) { Calls.push_back("A" + std::to_string(V)); });
    FDelegateHandle Second;
    // El primero da de baja al segundo durante el Broadcast: el segundo ya no debe recibirlo.
    Event.Remove(First);
    First = Event.Add(
        [&](int32 V)
        {
            Calls.push_back("A" + std::to_string(V));
            Event.Remove(Second);
        });
    Second = Event.Add([&Calls](int32 V) { Calls.push_back("B" + std::to_string(V)); });
    FCounter Counter;
    Event.AddRaw(&Counter, &FCounter::Add);
    FARO_EXPECT(Event.Num() == 3);

    Event.Broadcast(7);
    FARO_EXPECT(Calls.size() == 1 && Calls[0] == "A7");
    FARO_EXPECT(Counter.Total == 7);
    FARO_EXPECT(Event.Num() == 2);

    // Alta durante el Broadcast: espera al siguiente.
    int32 LateCalls = 0;
    TMulticastDelegate<> Simple;
    Simple.Add([&] { Simple.Add([&] { ++LateCalls; }); });
    Simple.Broadcast();
    FARO_EXPECT(LateCalls == 0 && Simple.Num() == 2);
    Simple.Broadcast();
    FARO_EXPECT(LateCalls == 1);

    FARO_EXPECT(Event.RemoveAll(&Counter) == 1);
    FARO_EXPECT(Event.RemoveAll(&Counter) == 0);
    Event.Broadcast(1);
    FARO_EXPECT(Counter.Total == 7);
    FARO_EXPECT(!Event.Remove(Second));
}

FARO_TEST(Delegate, DynamicBindValidatesSignature)
{
    UDelegateTarget* Target = NewObject<UDelegateTarget>(nullptr, "Destino");
    Target->AddToRoot();

    TDynamicDelegate<int32> Single;
    FARO_EXPECT(!Single.BindUFunction(Target, "NoExiste"));
    FARO_EXPECT(!Single.BindUFunction(Target, "Configure")); // Otro número de parámetros.
    TDynamicDelegate<float> WrongType;
    FARO_EXPECT(!WrongType.BindUFunction(Target, "Receive")); // float no es int32.
    FARO_EXPECT(!Single.BindUFunction(nullptr, "Receive"));

    FARO_EXPECT(Single.BindUFunction(Target, "Receive"));
    FARO_EXPECT(Single.IsBound() && Single.Describe() == FString("Destino.Receive"));
    FARO_EXPECT(Single.ExecuteIfBound(5) && Target->Received == 5);

    TDynamicDelegate<float, FString> TwoArgs;
    FARO_EXPECT(TwoArgs.BindUFunction(Target, "Configure"));
    FARO_EXPECT(TwoArgs.ExecuteIfBound(2.5f, FString("rápido")));
    FARO_EXPECT_NEAR(Target->Speed, 2.5f);
    FARO_EXPECT(Target->LastLabel == FString("rápido"));

    Target->RemoveFromRoot();
    Target->MarkPendingKill();
    FGarbageCollector::Collect();
    // El objeto ya no existe: el delegado no está enlazado y no llama a nadie.
    FARO_EXPECT(!Single.IsBound());
    FARO_EXPECT(!Single.ExecuteIfBound(1));
    FARO_EXPECT(Single.Describe().StartsWith("(objeto destruido)"));
}

FARO_TEST(Delegate, DynamicMulticastSkipsDestroyedObjects)
{
    UDelegateTarget* A = NewObject<UDelegateTarget>(nullptr, "DestinoA");
    UDelegateTarget* B = NewObject<UDelegateTarget>(nullptr, "DestinoB");
    A->AddToRoot();
    B->AddToRoot();

    TDynamicMulticastDelegate<int32> Event;
    FARO_EXPECT(Event.AddUFunction(A, "Receive"));
    FARO_EXPECT(Event.AddUFunction(B, "Receive"));
    FARO_EXPECT(!Event.AddUFunction(B, "Receive")); // No se duplica.
    FARO_EXPECT(!Event.AddUFunction(B, "Configure"));
    FARO_EXPECT(Event.Num() == 2);

    FARO_EXPECT(Event.Broadcast(3) == 2);
    FARO_EXPECT(A->Received == 3 && B->Received == 3);

    // B se destruye: el siguiente Broadcast solo llama a A y purga el enlace muerto.
    B->RemoveFromRoot();
    B->MarkPendingKill();
    FGarbageCollector::Collect();
    FARO_EXPECT(Event.Num() == 1);
    FARO_EXPECT(Event.Broadcast(4) == 1);
    FARO_EXPECT(A->Received == 7);
    FARO_EXPECT(Event.GetBindings().size() == 1);

    FARO_EXPECT(Event.RemoveUFunction(A, "Receive"));
    FARO_EXPECT(!Event.IsBound() && Event.Broadcast(1) == 0);
    A->RemoveFromRoot();
    A->MarkPendingKill();
    FGarbageCollector::Collect();
}
