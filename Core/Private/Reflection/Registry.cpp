// Registry.cpp — catálogo de tipos reflejados (ver Registry.h).
#include "Reflection/Registry.h"

#include <algorithm>
#include <mutex>
#include <string_view>

#include "Assert.h"
#include "Reflection/Enum.h"
#include "Reflection/Struct.h"

FARO_DEFINE_LOG_CATEGORY(LogReflection, Log);

namespace Faro
{
    namespace
    {
        struct FRegistryState
        {
            std::mutex Mutex;
            std::vector<const UStruct*> Structs; // Clases y structs.
            std::vector<const UEnum*> Enums;
        };

        // Estática local: existe antes que cualquier UClass que se registre en ella, aunque las
        // clases se construyan durante la inicialización de variables globales.
        FRegistryState& GetState()
        {
            static FRegistryState State;
            return State;
        }

        template <typename T>
        void SortByName(std::vector<const T*>& Items)
        {
            std::sort(Items.begin(), Items.end(),
                      [](const T* A, const T* B) { return A->GetName().ToString() < B->GetName().ToString(); });
        }
    }

    void FReflectionRegistry::RegisterStruct(const UStruct& Struct)
    {
        FRegistryState& State = GetState();
        std::scoped_lock Lock(State.Mutex);
        for (const UStruct* Existing : State.Structs)
        {
            if (Existing->GetName() == Struct.GetName())
            {
                FARO_LOG(LogReflection, Warning,
                         "Hay dos tipos reflejados con el nombre {}; las búsquedas por nombre solo encontrarán el primero.",
                         Struct.GetName());
            }
        }
        State.Structs.push_back(&Struct);
    }

    void FReflectionRegistry::RegisterEnum(const UEnum& Enum)
    {
        FRegistryState& State = GetState();
        std::scoped_lock Lock(State.Mutex);
        State.Enums.push_back(&Enum);
    }

    // El catálogo se construyó antes que cualquier tipo (el constructor del tipo lo usa), así que
    // también se destruye después: al cerrar el programa sigue siendo válido aquí.
    void FReflectionRegistry::Unregister(const UStruct& Struct)
    {
        FRegistryState& State = GetState();
        std::scoped_lock Lock(State.Mutex);
        std::erase(State.Structs, &Struct);
    }

    void FReflectionRegistry::Unregister(const UEnum& Enum)
    {
        FRegistryState& State = GetState();
        std::scoped_lock Lock(State.Mutex);
        std::erase(State.Enums, &Enum);
    }

    const UStruct* FReflectionRegistry::FindSharedStruct(const char* Identity)
    {
        FRegistryState& State = GetState();
        std::scoped_lock Lock(State.Mutex);
        for (const UStruct* Struct : State.Structs)
        {
            if (std::string_view(Struct->GetIdentity()) == Identity)
            {
                return Struct;
            }
        }
        return nullptr;
    }

    const UClass* FReflectionRegistry::FindSharedClass(const char* Identity)
    {
        const UStruct* Struct = FindSharedStruct(Identity);
        return Struct != nullptr && Struct->IsClass() ? static_cast<const UClass*>(Struct) : nullptr;
    }

    const UEnum* FReflectionRegistry::FindSharedEnum(const char* Identity)
    {
        FRegistryState& State = GetState();
        std::scoped_lock Lock(State.Mutex);
        for (const UEnum* Enum : State.Enums)
        {
            if (std::string_view(Enum->GetIdentity()) == Identity)
            {
                return Enum;
            }
        }
        return nullptr;
    }

    std::vector<const UClass*> FReflectionRegistry::GetAllClasses()
    {
        std::vector<const UClass*> Result;
        {
            FRegistryState& State = GetState();
            std::scoped_lock Lock(State.Mutex);
            for (const UStruct* Struct : State.Structs)
            {
                if (Struct->IsClass())
                {
                    Result.push_back(static_cast<const UClass*>(Struct));
                }
            }
        }
        SortByName(Result);
        return Result;
    }

    std::vector<const UStruct*> FReflectionRegistry::GetAllStructs()
    {
        std::vector<const UStruct*> Result;
        {
            FRegistryState& State = GetState();
            std::scoped_lock Lock(State.Mutex);
            for (const UStruct* Struct : State.Structs)
            {
                if (!Struct->IsClass())
                {
                    Result.push_back(Struct);
                }
            }
        }
        SortByName(Result);
        return Result;
    }

    std::vector<const UEnum*> FReflectionRegistry::GetAllEnums()
    {
        std::vector<const UEnum*> Result;
        {
            FRegistryState& State = GetState();
            std::scoped_lock Lock(State.Mutex);
            Result = State.Enums;
        }
        SortByName(Result);
        return Result;
    }

    const UClass* FReflectionRegistry::FindClass(FName Name)
    {
        FRegistryState& State = GetState();
        std::scoped_lock Lock(State.Mutex);
        for (const UStruct* Struct : State.Structs)
        {
            if (Struct->IsClass() && Struct->GetName() == Name)
            {
                return static_cast<const UClass*>(Struct);
            }
        }
        return nullptr;
    }

    const UStruct* FReflectionRegistry::FindStruct(FName Name)
    {
        FRegistryState& State = GetState();
        std::scoped_lock Lock(State.Mutex);
        for (const UStruct* Struct : State.Structs)
        {
            if (!Struct->IsClass() && Struct->GetName() == Name)
            {
                return Struct;
            }
        }
        return nullptr;
    }

    const UEnum* FReflectionRegistry::FindEnum(FName Name)
    {
        FRegistryState& State = GetState();
        std::scoped_lock Lock(State.Mutex);
        for (const UEnum* Enum : State.Enums)
        {
            if (Enum->GetName() == Name)
            {
                return Enum;
            }
        }
        return nullptr;
    }

    std::vector<const UClass*> FReflectionRegistry::GetDerivedClasses(const UClass& Base, bool bRecursive)
    {
        std::vector<const UClass*> Result;
        for (const UClass* Class : GetAllClasses())
        {
            if (Class == &Base)
            {
                continue;
            }
            const bool bDerives = bRecursive ? Class->IsChildOf(Base) : Class->GetSuperStruct() == &Base;
            if (bDerives)
            {
                Result.push_back(Class);
            }
        }
        return Result;
    }
}
