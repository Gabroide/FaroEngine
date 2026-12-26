// Struct.cpp — UStruct, UClass y FFunction (ver Struct.h y Function.h).
#include "Reflection/Struct.h"

#include <algorithm>

#include "Assert.h"
#include "Reflection/Registry.h"

namespace Faro
{
    // --- FFunction ------------------------------------------------------------------------------

    FFunction::FFunction(FName InName, FName InCategory, FInvokeFunction InInvoke, bool bInHasReturnValue,
                         EPropertyType InReturnType, std::vector<EPropertyType> InParameterTypes, bool bInIsConst,
                         FFunctionMeta InMeta)
        : Name(InName)
        , Category(InCategory)
        , InvokeFunction(InInvoke)
        , bHasReturnValue(bInHasReturnValue)
        , ReturnType(InReturnType)
        , ParameterTypes(std::move(InParameterTypes))
        , bIsConst(bInIsConst)
        , Meta(std::move(InMeta))
    {
    }

    FText FFunction::GetDisplayName() const
    {
        if (!Meta.DisplayNameText.IsEmpty())
        {
            return Meta.DisplayNameText;
        }
        const FString Namespace = Owner != nullptr ? Owner->GetName().ToString() : FString();
        return FText::FromKey(Namespace, Name.ToString(), MakeDisplayNameFromIdentifier(Name.ToString().View(), false));
    }

    FText FFunction::GetParameterDisplayName(int32 Index) const
    {
        if (Index >= 0 && static_cast<size_t>(Index) < Meta.ParameterNames.size())
        {
            const FString& ParameterName = Meta.ParameterNames[static_cast<size_t>(Index)].ToString();
            const FString Namespace = Owner != nullptr ? Owner->GetName().ToString() : FString();
            return FText::FromKey(Namespace, Name.ToString() + "." + ParameterName,
                                  MakeDisplayNameFromIdentifier(ParameterName.View(), false));
        }
        return FText::AsCultureInvariant(FString::Printf("{} {}", FARO_TEXT("Reflexion", "Parametro", "Parámetro"), Index + 1));
    }

    // --- UStruct --------------------------------------------------------------------------------

    UStruct::UStruct(const char* InName, const UStruct* InSuperStruct, FCastToSuperFunction InCastToSuper, size_t InSize,
                     FRegisterMembersFunction InRegisterMembers, const char* InIdentity)
        : UStruct(InName, InSuperStruct, InCastToSuper, InSize, InRegisterMembers, InIdentity, false)
    {
    }

    UStruct::UStruct(const char* InName, const UStruct* InSuperStruct, FCastToSuperFunction InCastToSuper, size_t InSize,
                     FRegisterMembersFunction InRegisterMembers, const char* InIdentity, bool bInIsClass)
        : bIsClass(bInIsClass)
        , Name(InName)
        , Identity(InIdentity)
        , SuperStruct(InSuperStruct)
        , CastToSuper(InCastToSuper)
        , Size(InSize)
    {
        // Los miembros se registran dentro del constructor: cuando StaticClass() devuelve el
        // objeto, ya está completo (y la inicialización de estáticas locales es segura entre hilos).
        if (InRegisterMembers != nullptr)
        {
            InRegisterMembers(*this);
        }
        FReflectionRegistry::RegisterStruct(*this);
    }

    UStruct::~UStruct() { FReflectionRegistry::Unregister(*this); }

    void UStruct::SetAccessibilityMetadata(FText InDisplayName, FText InDescription)
    {
        DisplayNameOverride = std::move(InDisplayName);
        Description = std::move(InDescription);
    }

    FText UStruct::GetDisplayName() const
    {
        if (!DisplayNameOverride.IsEmpty())
        {
            return DisplayNameOverride;
        }
        return FText::FromKey("Tipos", Name.ToString(), Name.ToString());
    }

    bool UStruct::IsChildOf(const UStruct& Other) const noexcept
    {
        for (const UStruct* Current = this; Current != nullptr; Current = Current->SuperStruct)
        {
            if (Current == &Other)
            {
                return true;
            }
        }
        return false;
    }

    std::vector<const FProperty*> UStruct::GetProperties() const
    {
        // Se recoge la cadena de herencia y se recorre desde la raíz: las propiedades de la base
        // primero, como en el panel de detalles de Unreal.
        std::vector<const UStruct*> Chain;
        for (const UStruct* Current = this; Current != nullptr; Current = Current->SuperStruct)
        {
            Chain.push_back(Current);
        }
        std::vector<const FProperty*> Result;
        for (auto Iterator = Chain.rbegin(); Iterator != Chain.rend(); ++Iterator)
        {
            for (const FProperty& Property : (*Iterator)->Properties)
            {
                Result.push_back(&Property);
            }
        }
        return Result;
    }

    std::vector<const FFunction*> UStruct::GetFunctions() const
    {
        std::vector<const UStruct*> Chain;
        for (const UStruct* Current = this; Current != nullptr; Current = Current->SuperStruct)
        {
            Chain.push_back(Current);
        }
        std::vector<const FFunction*> Result;
        for (auto Iterator = Chain.rbegin(); Iterator != Chain.rend(); ++Iterator)
        {
            for (const FFunction& Function : (*Iterator)->Functions)
            {
                // Una redefinición en la derivada sustituye a la de la base en el listado.
                const auto Existing = std::find_if(Result.begin(), Result.end(), [&Function](const FFunction* Other)
                                                   { return Other->GetName() == Function.GetName(); });
                if (Existing != Result.end())
                {
                    *Existing = &Function;
                }
                else
                {
                    Result.push_back(&Function);
                }
            }
        }
        return Result;
    }

    const FProperty* UStruct::FindProperty(FName PropertyName) const
    {
        for (const UStruct* Current = this; Current != nullptr; Current = Current->SuperStruct)
        {
            for (const FProperty& Property : Current->Properties)
            {
                if (Property.GetName() == PropertyName)
                {
                    return &Property;
                }
            }
        }
        return nullptr;
    }

    const FFunction* UStruct::FindFunction(FName FunctionName) const
    {
        for (const UStruct* Current = this; Current != nullptr; Current = Current->SuperStruct)
        {
            for (const FFunction& Function : Current->Functions)
            {
                if (Function.GetName() == FunctionName)
                {
                    return &Function;
                }
            }
        }
        return nullptr;
    }

    void* UStruct::CastToAncestor(void* Instance, const UStruct& Ancestor) const
    {
        const UStruct* Current = this;
        void* Pointer = Instance;
        while (Current != nullptr && Current != &Ancestor)
        {
            if (Current->SuperStruct == nullptr)
            {
                return nullptr;
            }
            Pointer = Current->CastToSuper(Pointer);
            Current = Current->SuperStruct;
        }
        return Current != nullptr ? Pointer : nullptr;
    }

    void UStruct::AddProperty(FProperty Property)
    {
        if (FindProperty(Property.GetName()) != nullptr)
        {
            FARO_LOG(LogReflection, Warning, "La propiedad {} ya existe en {} o en una de sus bases; la nueva la ocultará.",
                     Property.GetName(), Name);
        }
        Property.Owner = this;
        Properties.push_back(std::move(Property));
    }

    void UStruct::AddFunction(FFunction Function)
    {
        Function.Owner = this;
        Functions.push_back(std::move(Function));
    }

    // --- UClass ---------------------------------------------------------------------------------

    UClass::UClass(const char* InName, const UClass* InSuperClass, FCastToSuperFunction InCastToSuper, size_t InSize,
                   FRegisterMembersFunction InRegisterMembers, FConstructFunction InConstruct, const char* InIdentity)
        : UStruct(InName, InSuperClass, InCastToSuper, InSize, InRegisterMembers, InIdentity, true)
        , Construct(InConstruct)
    {
    }
}
