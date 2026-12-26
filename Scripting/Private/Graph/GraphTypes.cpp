// GraphTypes.cpp — tipos y valores de los grafos (ver GraphTypes.h).
#include "Graph/GraphTypes.h"

#include "Reflection/Registry.h"

FARO_DEFINE_LOG_CATEGORY(LogGraph, Log);

namespace Faro::Scripting
{
    FGraphType FGraphType::Object(FName InClassName)
    {
        FGraphType Type(EGraphType::Object);
        Type.ClassName = InClassName;
        return Type;
    }

    FString FGraphType::Describe() const
    {
        switch (Kind)
        {
        case EGraphType::Exec: return FARO_TEXT("Grafo", "Tipo.Ejecucion", "ejecución").ToString();
        case EGraphType::Bool: return GetPropertyTypeDisplayName(EPropertyType::Bool).ToString();
        case EGraphType::Integer: return GetPropertyTypeDisplayName(EPropertyType::Int64).ToString();
        case EGraphType::Number: return GetPropertyTypeDisplayName(EPropertyType::Double).ToString();
        case EGraphType::String: return GetPropertyTypeDisplayName(EPropertyType::String).ToString();
        case EGraphType::Name: return GetPropertyTypeDisplayName(EPropertyType::Name).ToString();
        case EGraphType::Text: return GetPropertyTypeDisplayName(EPropertyType::Text).ToString();
        case EGraphType::Vector: return GetPropertyTypeDisplayName(EPropertyType::Vector3).ToString();
        case EGraphType::Rotator: return GetPropertyTypeDisplayName(EPropertyType::Rotator).ToString();
        case EGraphType::Color: return GetPropertyTypeDisplayName(EPropertyType::LinearColor).ToString();
        case EGraphType::Object: break;
        }
        const UClass* Class = FReflectionRegistry::FindClass(ClassName);
        const FString ClassText = Class != nullptr ? Class->GetDisplayName().ToString() : ClassName.ToString();
        return FormatText(FARO_TEXT("Grafo", "Tipo.Objeto", "objeto de tipo {}"), ClassText);
    }

    bool CanAssign(const FGraphType& From, const FGraphType& To)
    {
        if (From.Kind == EGraphType::Object && To.Kind == EGraphType::Object)
        {
            const UClass* FromClass = FReflectionRegistry::FindClass(From.ClassName);
            const UClass* ToClass = FReflectionRegistry::FindClass(To.ClassName);
            return FromClass != nullptr && ToClass != nullptr && FromClass->IsChildOf(*ToClass);
        }
        return From.Kind == To.Kind || (From.Kind == EGraphType::Integer && To.Kind == EGraphType::Number);
    }

    bool ToGraphType(EPropertyType Type, FGraphType& OutType)
    {
        switch (Type)
        {
        case EPropertyType::Bool: OutType = EGraphType::Bool; return true;
        case EPropertyType::Int32:
        case EPropertyType::Int64:
        case EPropertyType::Enum: OutType = EGraphType::Integer; return true;
        case EPropertyType::Float:
        case EPropertyType::Double: OutType = EGraphType::Number; return true;
        case EPropertyType::String: OutType = EGraphType::String; return true;
        case EPropertyType::Name: OutType = EGraphType::Name; return true;
        case EPropertyType::Text: OutType = EGraphType::Text; return true;
        case EPropertyType::Vector3: OutType = EGraphType::Vector; return true;
        case EPropertyType::Rotator: OutType = EGraphType::Rotator; return true;
        case EPropertyType::LinearColor: OutType = EGraphType::Color; return true;
        case EPropertyType::Struct:
        case EPropertyType::Array: break;
        }
        return false;
    }

    FGraphValue::FGraphValue(const FValue& InValue) : Value(InValue)
    {
        if (const int32* Integer = std::get_if<int32>(&InValue))
        {
            Value = static_cast<int64>(*Integer);
        }
        else if (const float* Number = std::get_if<float>(&InValue))
        {
            Value = static_cast<double>(*Number);
        }
    }

    FGraphValue FGraphValue::FromObject(UObject* InObject)
    {
        FGraphValue Result;
        Result.Object = InObject;
        Result.bIsObject = true;
        return Result;
    }

    FGraphValue FGraphValue::MakeDefault(EGraphType Type)
    {
        switch (Type)
        {
        case EGraphType::Exec: break;
        case EGraphType::Bool: return FGraphValue(FValue(false));
        case EGraphType::Integer: return FGraphValue(FValue(int64{0}));
        case EGraphType::Number: return FGraphValue(FValue(0.0));
        case EGraphType::String: return FGraphValue(FValue(FString()));
        case EGraphType::Name: return FGraphValue(FValue(FName()));
        case EGraphType::Text: return FGraphValue(FValue(FText()));
        case EGraphType::Vector: return FGraphValue(FValue(FVector3::Zero));
        case EGraphType::Rotator: return FGraphValue(FValue(FRotator::Zero));
        case EGraphType::Color: return FGraphValue(FValue(FLinearColor()));
        case EGraphType::Object: return FromObject(nullptr);
        }
        return {};
    }

    EGraphType FGraphValue::GetType() const noexcept
    {
        if (bIsObject)
        {
            return EGraphType::Object;
        }
        struct FVisitor
        {
            EGraphType operator()(std::monostate) const noexcept { return EGraphType::Exec; }
            EGraphType operator()(bool) const noexcept { return EGraphType::Bool; }
            EGraphType operator()(int32) const noexcept { return EGraphType::Integer; }
            EGraphType operator()(int64) const noexcept { return EGraphType::Integer; }
            EGraphType operator()(float) const noexcept { return EGraphType::Number; }
            EGraphType operator()(double) const noexcept { return EGraphType::Number; }
            EGraphType operator()(const FString&) const noexcept { return EGraphType::String; }
            EGraphType operator()(FName) const noexcept { return EGraphType::Name; }
            EGraphType operator()(const FText&) const noexcept { return EGraphType::Text; }
            EGraphType operator()(const FVector3&) const noexcept { return EGraphType::Vector; }
            EGraphType operator()(const FRotator&) const noexcept { return EGraphType::Rotator; }
            EGraphType operator()(const FLinearColor&) const noexcept { return EGraphType::Color; }
        };
        return std::visit(FVisitor{}, Value);
    }

    bool FGraphValue::AsBool() const noexcept
    {
        const bool* Stored = std::get_if<bool>(&Value);
        return Stored != nullptr && *Stored;
    }

    int64 FGraphValue::AsInteger() const noexcept
    {
        const int64* Stored = std::get_if<int64>(&Value);
        return Stored != nullptr ? *Stored : 0;
    }

    double FGraphValue::AsNumber() const noexcept
    {
        double Number = 0.0;
        return Reflection::TryGetDouble(Value, Number) ? Number : 0.0;
    }

    bool FGraphValue::ConvertTo(EGraphType Type)
    {
        if (GetType() == EGraphType::Integer && Type == EGraphType::Number)
        {
            Value = static_cast<double>(AsInteger());
        }
        return GetType() == Type;
    }

    FString FGraphValue::ToString() const
    {
        if (!bIsObject)
        {
            return ValueToString(Value);
        }
        const UObject* Target = Object.Get();
        return Target != nullptr ? Target->GetName().ToString() : FARO_TEXT("Grafo", "NingunObjeto", "ningún objeto").ToString();
    }
}
