// DetailsModel.cpp — ver DetailsModel.h.
#include "Details/DetailsModel.h"

#include <windows.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <string>

#include "Components/ActorComponent.h"
#include "Details/ColorText.h"
#include "Object/GarbageCollector.h"

namespace Faro::Editor
{
    namespace
    {
        // Los float y el paso por cuaterniones dejan restos como 1e-6: no son cambios del usuario.
        constexpr double CompareTolerance = 1.0e-4;

        template <typename... TArgs>
        FString Format(const FText& Pattern, const TArgs&... Args)
        {
            const FString PatternText = Pattern.ToString();
            try
            {
                return FString(std::vformat(PatternText.View(), std::make_format_args(Args...)));
            }
            catch (const std::format_error&)
            {
                return PatternText; // traducción con marcadores incorrectos
            }
        }

        bool IsInteger(EPropertyType Type) { return Type == EPropertyType::Int32 || Type == EPropertyType::Int64; }

        FString ComponentName(const FString& Base, EPropertyType Type, int32 Component)
        {
            if (Type == EPropertyType::Rotator)
            {
                const FText Names[3] = {FARO_TEXT("Editor", "DetCabeceo", "{}, cabeceo"), FARO_TEXT("Editor", "DetGuinada", "{}, guiñada"),
                                        FARO_TEXT("Editor", "DetAlabeo", "{}, alabeo")};
                return Format(Names[Component], Base);
            }
            const char* const Axes[3] = {"X", "Y", "Z"};
            return FString::Printf("{} {}", Base, Axes[Component]);
        }

        // Componente (0..2) de un vector o una rotación guardados en un FValue; nulo si no lo es.
        float* ComponentOf(FValue& Value, int32 Component)
        {
            if (FVector3* Vector = std::get_if<FVector3>(&Value))
            {
                float* const Slots[3] = {&Vector->X, &Vector->Y, &Vector->Z};
                return Slots[Component];
            }
            if (FRotator* Rotator = std::get_if<FRotator>(&Value))
            {
                float* const Slots[3] = {&Rotator->Pitch, &Rotator->Yaw, &Rotator->Roll};
                return Slots[Component];
            }
            return nullptr;
        }

        bool NearlyEqual(double A, double B)
        {
            // Absoluta para valores pequeños y relativa (la precisión de un float) para los grandes.
            return std::fabs(A - B) <= std::max(CompareTolerance, std::max(std::fabs(A), std::fabs(B)) * 1.0e-6);
        }

        bool ValuesEqual(FValue A, FValue B)
        {
            if (A.index() != B.index())
            {
                return false;
            }
            if (ComponentOf(A, 0) != nullptr)
            {
                for (int32 Component = 0; Component < 3; ++Component)
                {
                    if (!NearlyEqual(*ComponentOf(A, Component), *ComponentOf(B, Component)))
                    {
                        return false;
                    }
                }
                return true;
            }
            if (const FLinearColor* Color = std::get_if<FLinearColor>(&A))
            {
                return Color->Equals(std::get<FLinearColor>(B));
            }
            if (const FText* Text = std::get_if<FText>(&A))
            {
                return Text->ToString() == std::get<FText>(B).ToString();
            }
            if (const FString* Text = std::get_if<FString>(&A))
            {
                return *Text == std::get<FString>(B);
            }
            if (const FName* Name = std::get_if<FName>(&A))
            {
                return *Name == std::get<FName>(B);
            }
            if (const bool* Bool = std::get_if<bool>(&A))
            {
                return *Bool == std::get<bool>(B);
            }
            if (const int32* Integer = std::get_if<int32>(&A))
            {
                return *Integer == std::get<int32>(B);
            }
            if (const int64* Integer = std::get_if<int64>(&A))
            {
                return *Integer == std::get<int64>(B);
            }
            double NumberA = 0.0;
            double NumberB = 0.0;
            return Reflection::TryGetDouble(A, NumberA) && Reflection::TryGetDouble(B, NumberB) && NearlyEqual(NumberA, NumberB);
        }

        // Compara una propiedad entera, con sus campos y elementos. A y B son contenedores.
        bool PropertyEquals(const FProperty& Property, void* A, void* B)
        {
            void* const ValueA = Property.GetValuePtr(A);
            void* const ValueB = Property.GetValuePtr(B);
            if (Property.GetType() == EPropertyType::Struct)
            {
                const FObjectRef RefA(ValueA, *Property.GetStructType());
                const FObjectRef RefB(ValueB, *Property.GetStructType());
                const std::vector<const FProperty*> Fields = Property.GetStructType()->GetProperties();
                return std::all_of(Fields.begin(), Fields.end(), [&](const FProperty* Field) {
                    return PropertyEquals(*Field, RefA.GetContainerFor(*Field), RefB.GetContainerFor(*Field));
                });
            }
            if (Property.GetType() == EPropertyType::Array)
            {
                const int32 Count = Property.GetArrayNum(ValueA);
                if (Count != Property.GetArrayNum(ValueB))
                {
                    return false;
                }
                for (int32 Index = 0; Index < Count; ++Index)
                {
                    if (!PropertyEquals(*Property.GetInner(), Property.GetArrayElementPtr(ValueA, Index),
                                        Property.GetArrayElementPtr(ValueB, Index)))
                    {
                        return false;
                    }
                }
                return true;
            }
            return ValuesEqual(Property.GetValue(A), Property.GetValue(B));
        }

        void CopyProperty(const FProperty& Property, void* To, void* From)
        {
            void* const ValueTo = Property.GetValuePtr(To);
            void* const ValueFrom = Property.GetValuePtr(From);
            if (Property.GetType() == EPropertyType::Struct)
            {
                const FObjectRef RefTo(ValueTo, *Property.GetStructType());
                const FObjectRef RefFrom(ValueFrom, *Property.GetStructType());
                for (const FProperty* Field : Property.GetStructType()->GetProperties())
                {
                    CopyProperty(*Field, RefTo.GetContainerFor(*Field), RefFrom.GetContainerFor(*Field));
                }
            }
            else if (Property.GetType() == EPropertyType::Array)
            {
                const int32 Count = Property.GetArrayNum(ValueFrom);
                Property.ResizeArray(ValueTo, Count);
                for (int32 Index = 0; Index < Count; ++Index)
                {
                    CopyProperty(*Property.GetInner(), Property.GetArrayElementPtr(ValueTo, Index),
                                 Property.GetArrayElementPtr(ValueFrom, Index));
                }
            }
            else
            {
                Property.LoadValue(To, Property.GetValue(From));
            }
        }

        FString ListCountText(int32 Count)
        {
            if (Count == 0)
            {
                return FARO_TEXT("Editor", "DetListaVacia", "sin elementos").ToString();
            }
            return Count == 1 ? FARO_TEXT("Editor", "DetListaUno", "1 elemento").ToString()
                              : Format(FARO_TEXT("Editor", "DetListaVarios", "{} elementos"), Count);
        }

        FString EmptyText() { return FARO_TEXT("Editor", "DetVacio", "vacío").ToString(); }

        FDetailsEditResult Failure(FString Message)
        {
            FDetailsEditResult Result;
            Result.Message = std::move(Message);
            return Result;
        }

        FDetailsEditResult Failure(EReflectionResult Reason) { return Failure(GetResultDescription(Reason).ToString()); }

        FDetailsEditResult GoneFailure()
        {
            return Failure(FARO_TEXT("Editor", "DetYaNoExiste", "El objeto que se estaba editando ya no existe.").ToString());
        }
    }

    // --- Textos y números ----------------------------------------------------------------------------

    FString FoldForSearch(const FString& Text)
    {
        // Descompone cada letra acentuada en letra + tilde y quita las tildes (U+0300 a U+036F).
        const std::wstring Wide = Text.ToLower().ToWide();
        if (Wide.empty())
        {
            return FString();
        }
        const int Length = FoldStringW(MAP_COMPOSITE, Wide.c_str(), static_cast<int>(Wide.size()), nullptr, 0);
        std::wstring Folded(static_cast<size_t>(std::max(Length, 0)), L'\0');
        FoldStringW(MAP_COMPOSITE, Wide.c_str(), static_cast<int>(Wide.size()), Folded.data(), Length);
        std::erase_if(Folded, [](wchar_t Character) { return Character >= 0x0300 && Character <= 0x036F; });
        return FString::FromWide(Folded);
    }

    FString FormatPropertyNumber(double Value)
    {
        std::string Text = std::format("{:.4f}", Value);
        Text.erase(Text.find_last_not_of('0') + 1);
        if (Text.back() == '.')
        {
            Text.pop_back();
        }
        if (Text == "-0")
        {
            Text = "0";
        }
        return FString(std::move(Text)).Replace(".", FARO_TEXT("Editor", "SeparadorDecimal", ",").ToString().View());
    }

    bool TryParsePropertyNumber(const FString& Text, const FText& Unit, double& OutValue)
    {
        std::string Clean(Text.TrimStartAndEnd().View());
        std::replace(Clean.begin(), Clean.end(), ',', '.');
        const char* Begin = Clean.data();
        const char* const End = Begin + Clean.size();
        if (Begin != End && *Begin == '+')
        {
            ++Begin; // from_chars no admite el signo más
        }
        double Value = 0.0;
        const auto [Rest, Error] = std::from_chars(Begin, End, Value);
        if (Error != std::errc() || !std::isfinite(Value))
        {
            return false;
        }
        const FString Suffix = FoldForSearch(FString(std::string(Rest, End)).TrimStartAndEnd());
        if (!Suffix.IsEmpty())
        {
            // La unidad entera, su principio ("cent") o su símbolo habitual.
            struct FSymbol
            {
                std::string_view UnitKey;
                std::string_view Symbol;
            };
            constexpr FSymbol Symbols[] = {{"Centimetros", "cm"},
                                           {"Grados", "°"},
                                           {"Grados", "º"},
                                           {"GradosPorSegundo", "°/s"},
                                           {"CentimetrosPorSegundo", "cm/s"},
                                           {"CentimetrosPorSegundoCuadrado", "cm/s²"},
                                           {"CentimetrosPorSegundoCuadrado", "cm/s2"}};
            bool bKnown = !Unit.IsEmpty() && FoldForSearch(Unit.ToString()).StartsWith(Suffix.View());
            for (const FSymbol& Symbol : Symbols)
            {
                bKnown = bKnown || (Unit.GetKey().View() == Symbol.UnitKey && Suffix.View() == Symbol.Symbol);
            }
            if (!bKnown)
            {
                return false;
            }
        }
        OutValue = Value;
        return true;
    }

    // --- Valores de serie ----------------------------------------------------------------------------

    UObject* FDetailsDefaults::Find(const UClass& Class)
    {
        if (const auto Found = Objects.find(&Class); Found != Objects.end())
        {
            return Found->second;
        }
        UObject* Object = nullptr;
        if (Class.CanConstruct() && Class.IsChildOf(UObject::StaticClass()))
        {
            Object = NewObject(Class);
            if (Object != nullptr)
            {
                Object->AddToRoot();
            }
        }
        Objects.emplace(&Class, Object);
        return Object;
    }

    UObject* FDetailsDefaults::FindFor(const UObject& Object)
    {
        if (const auto* Component = dynamic_cast<const UActorComponent*>(&Object))
        {
            const AActor* const Owner = Component->GetOwner();
            const AActor* const DefaultOwner = Owner != nullptr ? dynamic_cast<const AActor*>(Find(Owner->GetClass())) : nullptr;
            UActorComponent* const Match = DefaultOwner != nullptr ? DefaultOwner->FindComponentByName(Component->GetName()) : nullptr;
            if (Match != nullptr && &Match->GetClass() == &Component->GetClass())
            {
                return Match;
            }
        }
        return Find(Object.GetClass());
    }

    void FDetailsDefaults::Reset()
    {
        if (Objects.empty())
        {
            return;
        }
        for (const auto& [Class, Object] : Objects)
        {
            if (Object == nullptr)
            {
                continue;
            }
            if (const AActor* DefaultActor = dynamic_cast<const AActor*>(Object))
            {
                for (UActorComponent* Component : DefaultActor->GetComponents())
                {
                    Component->MarkPendingKill();
                }
            }
            Object->RemoveFromRoot();
            Object->MarkPendingKill();
        }
        Objects.clear();
        CollectGarbage();
    }

    // --- Construcción de las filas ---------------------------------------------------------------------

    const FProperty& FDetailsRow::GetLeaf() const
    {
        const FPropertyStep& Last = Path.back();
        return Last.ArrayIndex == INDEX_NONE ? *Last.Property : *Last.Property->GetInner();
    }

    void FDetailsModel::Clear()
    {
        Actors.clear();
        Single = nullptr;
        bSingle = false;
        Rows.clear();
        Categories.clear();
        KnownComponents.clear();
        ListCounts.clear();
        Signature = FString();
        bLocked = false;
    }

    void FDetailsModel::SetObject(UObject* NewObject, const FRowFilter& Accepts)
    {
        Clear();
        if (!IsValid(NewObject))
        {
            return;
        }
        Single = NewObject;
        bSingle = true;
        Filtering = Accepts;
        AddObject(*NewObject, {}, FString(), NewObject->GetClass().GetName().ToString());
        Filtering = {};
        FinishRows(false);
    }

    void FDetailsModel::SetActors(const TArray<AActor*>& NewActors)
    {
        Clear();
        for (AActor* NewActor : NewActors)
        {
            if (IsValid(NewActor))
            {
                Actors.push_back(NewActor);
            }
        }
        AActor* const Primary = GetActor();
        if (Primary == nullptr)
        {
            return;
        }
        bLocked = IsAnyLocked();
        const TArray<AActor*> All = GetActors();
        const TArray<AActor*> OtherActors(All.begin(), All.end() - 1);
        AddObject(*Primary, FOthers(OtherActors.begin(), OtherActors.end()), FString(), Primary->GetClass().GetName().ToString());
        for (UActorComponent* Component : Primary->GetComponents())
        {
            FOthers Others;
            for (const AActor* Other : OtherActors)
            {
                UActorComponent* const Match = Other->FindComponentByName(Component->GetName());
                if (Match != nullptr && &Match->GetClass() == &Component->GetClass())
                {
                    Others.push_back(Match);
                }
            }
            if (Others.size() != OtherActors.size())
            {
                continue; // no lo tienen todos: no se puede editar a la vez
            }
            // "Representación, malla estática Malla": qué componente es y cuál, si hay dos iguales. La
            // categoría va delante para que se distinga aunque el panel estrecho corte el texto.
            const FString Title = FString::Printf(", {} {}", Component->GetClass().GetDisplayName().ToString(), Component->GetName().ToString());
            AddObject(*Component, Others, Title,
                      FString::Printf("{}.{}", Component->GetClass().GetName().ToString(), Component->GetName().ToString()));
        }
        KnownComponents = GatherComponents();
        FinishRows(!OtherActors.empty());
    }

    void FDetailsModel::FinishRows(bool bSeveral)
    {
        ListCounts = GatherListCounts();
        // Con varios actores las casillas tienen un tercer estado, y las filas de solo lectura no llevan
        // botones: son otros controles, así que forman parte de la firma.
        std::string NewSignature(bSeveral ? "+" : "");
        for (const FDetailsCategory& Category : Categories)
        {
            NewSignature += std::format("[{}|{}]", Category.Key.View(), Category.Title.View());
        }
        for (const FDetailsRow& Row : Rows)
        {
            NewSignature += std::format("{}:{}:{}:{};", Row.Category, Row.Name.View(), static_cast<int>(Row.Editor), Row.bReadOnly ? 1 : 0);
        }
        Signature = FString(std::move(NewSignature));
    }

    TArray<AActor*> FDetailsModel::GetActors() const
    {
        TArray<AActor*> Result;
        for (const TWeakObjectPtr<AActor>& Weak : Actors)
        {
            if (AActor* const Alive = Weak.Get())
            {
                Result.push_back(Alive);
            }
        }
        return Result;
    }

    bool FDetailsModel::IsAnyLocked() const
    {
        const TArray<AActor*> All = GetActors();
        return std::any_of(All.begin(), All.end(), [](const AActor* Each) { return Each->bLockedInEditor; });
    }

    TArray<const void*> FDetailsModel::GatherComponents() const
    {
        TArray<const void*> Result;
        for (const AActor* Each : GetActors())
        {
            Result.push_back(Each);
            Result.insert(Result.end(), Each->GetComponents().begin(), Each->GetComponents().end());
        }
        return Result;
    }

    TArray<int32> FDetailsModel::GatherListCounts() const
    {
        TArray<int32> Result;
        for (const FDetailsRow& Row : Rows)
        {
            if (Row.Editor == EDetailsEditor::List)
            {
                for (const FDetailsRow& One : Split(Row))
                {
                    Result.push_back(GetListCount(One));
                }
            }
        }
        return Result;
    }

    void FDetailsModel::AddObject(UObject& Object, const FOthers& Others, const FString& TitleSuffix, const FString& KeyPrefix)
    {
        const size_t FirstCategory = Categories.size();
        for (const FProperty* Property : Object.GetClass().GetProperties())
        {
            // La misma propiedad (no otra que se llame igual): las clases pueden ser distintas y
            // compartir solo las de su base.
            const bool bShared = std::all_of(Others.begin(), Others.end(), [Property](const TWeakObjectPtr<UObject>& Other) {
                const std::vector<const FProperty*> Theirs = Other.Get()->GetClass().GetProperties();
                return std::find(Theirs.begin(), Theirs.end(), Property) != Theirs.end();
            });
            if (Property->GetMeta().bHiddenInDetails || !bShared)
            {
                continue;
            }
            const FString Key = FString::Printf("{}/{}", KeyPrefix, Property->GetCategory().ToString());
            size_t Category = FirstCategory;
            while (Category < Categories.size() && Categories[Category].Key != Key)
            {
                ++Category;
            }
            if (Category == Categories.size())
            {
                Categories.push_back({Key, FString::Printf("{}{}", Property->GetCategoryDisplayName().ToString(), TitleSuffix)});
            }
            AddProperty(Object, Others, {{Property, INDEX_NONE}}, Property->GetDisplayName().ToString(), static_cast<int32>(Category),
                        Property->IsReadOnly() || bLocked);
        }
        // Una clase derivada puede añadir propiedades a una categoría de su base: se juntan todas
        // las filas de cada categoría (stable_sort conserva el orden de declaración dentro de ella).
        std::stable_sort(Rows.begin(), Rows.end(), [](const FDetailsRow& A, const FDetailsRow& B) { return A.Category < B.Category; });
    }

    void FDetailsModel::AddProperty(UObject& Object, const FOthers& Others, TArray<FPropertyStep> Path, const FString& Name, int32 Category,
                                    bool bReadOnly)
    {
        FDetailsRow Row;
        Row.Object = &Object;
        Row.Others = Others;
        Row.Path = std::move(Path);
        Row.Category = Category;
        Row.Name = Name;
        Row.bReadOnly = bReadOnly;
        const FProperty& Leaf = Row.GetLeaf();
        const FPropertyMeta& Meta = Leaf.GetMeta();
        Row.Unit = Meta.UnitsText;
        Row.Min = Meta.MinValue;
        Row.Max = Meta.MaxValue;
        Row.Step = Meta.StepValue.value_or(1.0);

        const auto Push = [this](FDetailsRow NewRow, EDetailsEditor Editor) {
            if (Filtering && !Filtering(NewRow.Path))
            {
                return;
            }
            NewRow.Editor = Editor;
            // También se encuentra por su categoría y por su nombre en el código.
            NewRow.SearchText = FoldForSearch(FString::Printf("{} {} {}", NewRow.Name, Categories[static_cast<size_t>(NewRow.Category)].Title,
                                                              NewRow.Path.front().Property->GetName().ToString()));
            if (NewRow.Path.front().Property->GetMeta().bFieldCategories)
            {
                // De los ajustes se recuerda lo que hacen, no cómo se llaman: también vale la explicación.
                NewRow.SearchText = FString::Printf("{} {}", NewRow.SearchText,
                                                    FoldForSearch(FString::Printf("{} {}", NewRow.GetLeaf().GetName().ToString(), NewRow.GetLeaf().GetTooltip().ToString())));
            }
            Rows.push_back(std::move(NewRow));
        };

        switch (Leaf.GetType())
        {
        case EPropertyType::Bool:
            Push(Row, EDetailsEditor::Checkbox);
            break;
        case EPropertyType::Int32:
        case EPropertyType::Int64:
        case EPropertyType::Float:
        case EPropertyType::Double:
            Push(Row, EDetailsEditor::Number);
            break;
        case EPropertyType::Vector3:
        case EPropertyType::Rotator:
            for (int32 Component = 0; Component < 3; ++Component)
            {
                Row.Component = Component;
                Row.Name = ComponentName(Name, Leaf.GetType(), Component);
                Push(Row, EDetailsEditor::Number);
            }
            break;
        case EPropertyType::String:
            Push(Row, Meta.AssetExtensionList.IsEmpty() ? EDetailsEditor::Text : EDetailsEditor::Asset);
            break;
        case EPropertyType::Name:
        case EPropertyType::Text:
            Push(Row, EDetailsEditor::Text);
            break;
        case EPropertyType::LinearColor:
            Push(Row, EDetailsEditor::Color);
            break;
        case EPropertyType::Enum:
            Push(Row, EDetailsEditor::Choice);
            break;
        case EPropertyType::Struct:
            for (const FProperty* Field : Leaf.GetStructType()->GetProperties())
            {
                if (Field->GetMeta().bHiddenInDetails)
                {
                    continue;
                }
                int32 FieldCategory = Category;
                if (Meta.bFieldCategories)
                {
                    const FString Key = FString::Printf("/{}", Field->GetCategory().ToString());
                    const auto Found = std::find_if(Categories.begin(), Categories.end(), [&Key](const FDetailsCategory& Other) { return Other.Key == Key; });
                    FieldCategory = static_cast<int32>(Found - Categories.begin());
                    if (Found == Categories.end())
                    {
                        Categories.push_back({Key, Field->GetCategoryDisplayName().ToString()});
                    }
                }
                TArray<FPropertyStep> FieldPath = Row.Path;
                FieldPath.push_back({Field, INDEX_NONE});
                AddProperty(Object, Others, std::move(FieldPath), Meta.bInlineInDetails ? Field->GetDisplayName().ToString()
                                                   : FString::Printf("{}, {}", Name, Field->GetDisplayName().ToString()),
                            FieldCategory,
                            bReadOnly || Field->IsReadOnly());
            }
            break;
        case EPropertyType::Array:
        {
            Push(Row, EDetailsEditor::List);
            const int32 Count = GetListCount(Row);
            const TArray<FDetailsRow> Lists = Split(Row);
            if (std::any_of(Lists.begin(), Lists.end(), [&](const FDetailsRow& One) { return GetListCount(One) != Count; }))
            {
                break; // listas de distinto tamaño: solo el recuento; los elementos no se corresponden
            }
            for (int32 Index = 0; Index < Count; ++Index)
            {
                TArray<FPropertyStep> ElementPath = Row.Path;
                if (ElementPath.back().ArrayIndex != INDEX_NONE)
                {
                    break; // lista dentro de lista: la reflexión no la admite; por si algún día sí
                }
                ElementPath.back().ArrayIndex = Index;
                AddProperty(Object, Others, std::move(ElementPath), FString::Printf("{} {}", Name, Index + 1), Category, bReadOnly);
            }
            break;
        }
        }
    }

    bool FDetailsModel::IsCurrent() const
    {
        if (bSingle)
        {
            return Single.Get() != nullptr && GatherListCounts() == ListCounts;
        }
        if (GetActor() == nullptr)
        {
            return Rows.empty();
        }
        return GatherComponents() == KnownComponents && IsAnyLocked() == bLocked && GatherListCounts() == ListCounts;
    }

    // --- Varios actores --------------------------------------------------------------------------------

    TArray<FDetailsRow> FDetailsModel::Split(const FDetailsRow& Row)
    {
        struct FEntry
        {
            int32 Depth;
            TWeakObjectPtr<UObject> Object;
        };
        TArray<FEntry> Entries;
        const auto Add = [&Entries](const TWeakObjectPtr<UObject>& Object) {
            int32 Depth = 0;
            const UObject* const Alive = Object.Get();
            const auto* const Component = dynamic_cast<const UActorComponent*>(Alive);
            const AActor* Owner = Component != nullptr ? Component->GetOwner() : dynamic_cast<const AActor*>(Alive);
            while (Owner != nullptr)
            {
                ++Depth;
                Owner = Owner->GetAttachParentActor();
            }
            Entries.push_back({Depth, Object});
        };
        Add(Row.Object);
        for (const TWeakObjectPtr<UObject>& Other : Row.Others)
        {
            Add(Other);
        }
        std::stable_sort(Entries.begin(), Entries.end(), [](const FEntry& A, const FEntry& B) { return A.Depth < B.Depth; });
        TArray<FDetailsRow> Result;
        for (const FEntry& Entry : Entries)
        {
            FDetailsRow& One = Result.emplace_back(Row);
            One.Object = Entry.Object;
            One.Others.clear();
        }
        return Result;
    }

    // Write(fila de un actor) -> resultado. Se valida igual para todos, así que si uno falla fallan
    // todos, y el primero ya explica por qué.
    template <typename TWrite>
    FDetailsEditResult FDetailsModel::WriteAll(const FDetailsRow& Row, const TWrite& Write) const
    {
        bool bChanged = false;
        bool bAdjusted = false;
        for (const FDetailsRow& One : Split(Row))
        {
            FDetailsEditResult Result = Write(One);
            if (!Result.bSuccess)
            {
                return Result;
            }
            bChanged = bChanged || Result.bChanged;
            bAdjusted = bAdjusted || Result.bAdjusted;
        }
        FDetailsEditResult Result = MakeResult(Row, bChanged, bAdjusted);
        Result.Message = Format(FARO_TEXT("Editor", "DetEnVarios", "En {} actores. {}"), Row.Others.size() + 1, Result.Message);
        return Result;
    }

    bool FDetailsModel::IsMixed(const FDetailsRow& Row) const
    {
        const void* const First = Resolve(Row.Object.Get(), Row.Path);
        return std::any_of(Row.Others.begin(), Row.Others.end(), [&](const TWeakObjectPtr<UObject>& Other) {
            const void* const Second = Resolve(Other.Get(), Row.Path);
            if (First == nullptr || Second == nullptr)
            {
                return First != Second;
            }
            if (Row.Editor == EDetailsEditor::Number)
            {
                // Como se leen: un resto de 1e-5 no hace distintos a dos actores alineados.
                return FormatValue(Row, First) != FormatValue(Row, Second);
            }
            return !PropertyEquals(Row.GetLeaf(), const_cast<void*>(First), const_cast<void*>(Second));
        });
    }

    // --- Lectura ---------------------------------------------------------------------------------------

    void* FDetailsModel::Resolve(UObject* Object, const TArray<FPropertyStep>& Path)
    {
        if (Object == nullptr)
        {
            return nullptr;
        }
        void* Container = FObjectRef::From(*Object).GetContainerFor(*Path.front().Property);
        for (size_t Index = 0; Index < Path.size() && Container != nullptr; ++Index)
        {
            const FPropertyStep& Step = Path[Index];
            const FProperty* Property = Step.Property;
            if (Step.ArrayIndex != INDEX_NONE)
            {
                void* const List = Property->GetValuePtr(Container);
                if (Step.ArrayIndex >= Property->GetArrayNum(List))
                {
                    return nullptr;
                }
                Container = Property->GetArrayElementPtr(List, Step.ArrayIndex);
                Property = Property->GetInner();
            }
            if (Index + 1 < Path.size())
            {
                // Solo se sigue hacia dentro de una estructura.
                Container = FObjectRef(Property->GetValuePtr(Container), *Property->GetStructType()).GetContainerFor(*Path[Index + 1].Property);
            }
        }
        return Container;
    }

    FValue FDetailsModel::GetValue(const FDetailsRow& Row) const
    {
        const void* const Container = Resolve(Row.Object.Get(), Row.Path);
        return Container != nullptr ? Row.GetLeaf().GetValue(Container) : FValue();
    }

    FString FDetailsModel::FormatValue(const FDetailsRow& Row, const void* Container) const
    {
        if (Container == nullptr)
        {
            return FString();
        }
        const FProperty& Leaf = Row.GetLeaf();
        FValue Value = Leaf.GetValue(Container);
        switch (Row.Editor)
        {
        case EDetailsEditor::Number:
        {
            FString Text;
            int64 Integer = 0;
            double Number = 0.0;
            if (Row.Component != INDEX_NONE)
            {
                Text = FormatPropertyNumber(*ComponentOf(Value, Row.Component));
            }
            else if (IsInteger(Leaf.GetType()) && Reflection::TryGetInteger(Value, Integer))
            {
                Text = FString::Printf("{}", Integer); // sin pasar por double: un int64 grande perdería cifras
            }
            else if (Reflection::TryGetDouble(Value, Number))
            {
                Text = FormatPropertyNumber(Number);
            }
            return Row.Unit.IsEmpty() ? Text : FString::Printf("{} {}", Text, Row.Unit.ToString());
        }
        case EDetailsEditor::Checkbox:
            return (std::get<bool>(Value) ? FARO_TEXT("Editor", "DetSi", "activada") : FARO_TEXT("Editor", "DetNo", "desactivada")).ToString();
        case EDetailsEditor::Choice:
        {
            int64 Integer = 0;
            const int32 Index = Reflection::TryGetInteger(Value, Integer) ? Leaf.GetEnumType()->FindIndexByValue(Integer) : INDEX_NONE;
            return Index != INDEX_NONE ? Leaf.GetEnumType()->GetEntryDisplayName(Index).ToString() : FString();
        }
        case EDetailsEditor::Color:
            return FormatHexColor(std::get<FLinearColor>(Value));
        case EDetailsEditor::List:
            return ListCountText(Leaf.GetArrayNum(Leaf.GetValuePtr(Container)));
        case EDetailsEditor::Text:
        case EDetailsEditor::Asset:
            break;
        }
        if (const FName* Name = std::get_if<FName>(&Value))
        {
            return Name->IsNone() ? FString() : Name->ToString();
        }
        if (const FText* Text = std::get_if<FText>(&Value))
        {
            return Text->ToString();
        }
        const FString* const Text = std::get_if<FString>(&Value);
        return Text != nullptr ? *Text : FString();
    }

    FString FDetailsModel::GetValueText(const FDetailsRow& Row) const
    {
        return IsMixed(Row) ? FARO_TEXT("Editor", "DetMultiples", "Valores múltiples").ToString()
                            : FormatValue(Row, Resolve(Row.Object.Get(), Row.Path));
    }

    bool FDetailsModel::GetBool(const FDetailsRow& Row) const
    {
        const FValue Value = GetValue(Row);
        const bool* const Stored = std::get_if<bool>(&Value);
        return Stored != nullptr && *Stored;
    }

    int32 FDetailsModel::GetChoice(const FDetailsRow& Row) const
    {
        int64 Integer = 0;
        const UEnum* const Enum = Row.GetLeaf().GetEnumType();
        return Enum != nullptr && !IsMixed(Row) && Reflection::TryGetInteger(GetValue(Row), Integer) ? Enum->FindIndexByValue(Integer) : INDEX_NONE;
    }

    TArray<FString> FDetailsModel::GetChoiceNames(const FDetailsRow& Row) const
    {
        TArray<FString> Names;
        if (const UEnum* Enum = Row.GetLeaf().GetEnumType())
        {
            for (int32 Index = 0; Index < Enum->Num(); ++Index)
            {
                Names.push_back(Enum->GetEntryDisplayName(Index).ToString());
            }
        }
        return Names;
    }

    FLinearColor FDetailsModel::GetColor(const FDetailsRow& Row) const
    {
        const FValue Value = GetValue(Row);
        const FLinearColor* const Color = std::get_if<FLinearColor>(&Value);
        return Color != nullptr ? *Color : FLinearColor::White;
    }

    int32 FDetailsModel::GetListCount(const FDetailsRow& Row) const
    {
        const void* const Container = Resolve(Row.Object.Get(), Row.Path);
        const FProperty& Leaf = Row.GetLeaf();
        return Container != nullptr && Leaf.GetType() == EPropertyType::Array ? Leaf.GetArrayNum(Leaf.GetValuePtr(Container)) : 0;
    }

    FString FDetailsModel::DescribeRow(const FDetailsRow& Row) const
    {
        FText Role = FARO_TEXT("Editor", "DetRolEdicion", "cuadro de edición");
        if (Row.bReadOnly)
        {
            Role = FARO_TEXT("Editor", "DetRolSoloLectura", "cuadro de edición de solo lectura");
        }
        else if (Row.Editor == EDetailsEditor::Checkbox)
        {
            Role = FARO_TEXT("Editor", "DetRolCasilla", "casilla");
        }
        else if (Row.Editor == EDetailsEditor::Choice)
        {
            Role = FARO_TEXT("Editor", "DetRolCombo", "cuadro combinado");
        }
        else if (Row.Editor == EDetailsEditor::List)
        {
            Role = FARO_TEXT("Editor", "DetRolLista", "lista");
        }
        FString Value = GetValueText(Row);
        if (Row.Editor == EDetailsEditor::Color && !IsMixed(Row))
        {
            Value = FString::Printf("{}, {}", DescribeColor(GetColor(Row)), Value);
        }
        return FString::Printf("{}, {}, {}", Row.Name, Value.IsEmpty() ? EmptyText() : Value, Role.ToString());
    }

    FString FDetailsModel::GetHelp(const FDetailsRow& Row) const
    {
        std::string Help(DescribeRow(Row).View());
        Help += '.';
        const auto Append = [&Help](const FString& Sentence) {
            if (!Sentence.IsEmpty())
            {
                Help += ' ';
                Help += Sentence.View();
            }
        };
        Append(Row.Path.front().Property->GetTooltip().ToString());
        if (Row.Path.size() > 1)
        {
            Append(Row.GetLeaf().GetTooltip().ToString());
        }
        if (Row.Editor == EDetailsEditor::Number)
        {
            if (Row.Min.has_value())
            {
                Append(Format(FARO_TEXT("Editor", "DetMinimo", "Mínimo: {}."), FormatPropertyNumber(*Row.Min)));
            }
            if (Row.Max.has_value())
            {
                Append(Format(FARO_TEXT("Editor", "DetMaximo", "Máximo: {}."), FormatPropertyNumber(*Row.Max)));
            }
            if (!Row.bReadOnly)
            {
                Append(Format(FARO_TEXT("Editor", "DetPaso",
                                        "Flechas arriba y abajo cambian {}; con Ctrl, la décima parte; Re Pág y Av Pág, diez veces más. "
                                        "Intro aplica lo escrito y Esc lo descarta."),
                              FormatPropertyNumber(Row.Step)));
            }
        }
        if (IsMixed(Row) && !Row.bReadOnly)
        {
            Append(Format(FARO_TEXT("Editor", "DetMultiplesAyuda", "El valor no es el mismo en los {} actores seleccionados; el que pongas se aplicará a todos."),
                          Row.Others.size() + 1));
        }
        if (bLocked)
        {
            Append(FARO_TEXT("Editor", "DetBloqueadoAyuda", "No se puede cambiar porque el actor está bloqueado.").ToString());
        }
        if (IsModified(Row) && Row.Others.empty())
        {
            UObject* const Object = Row.Object.Get();
            const void* const Default = Object != nullptr ? Resolve(Defaults.FindFor(*Object), Row.Path) : nullptr;
            const FString DefaultText = FormatValue(Row, Default);
            Append(Default != nullptr ? Format(FARO_TEXT("Editor", "DetModificada", "Modificada; su valor de serie es: {}."),
                                               DefaultText.IsEmpty() ? EmptyText() : DefaultText)
                                      : FARO_TEXT("Editor", "DetAnadida", "Añadida: no está en el objeto de serie.").ToString());
        }
        return FString(std::move(Help));
    }

    // --- Escritura -------------------------------------------------------------------------------------

    FDetailsEditResult FDetailsModel::MakeResult(const FDetailsRow& Row, bool bChanged, bool bAdjusted) const
    {
        FDetailsEditResult Result;
        Result.bSuccess = true;
        Result.bChanged = bChanged;
        Result.bAdjusted = bAdjusted;
        FString Value = GetValueText(Row);
        if (Row.Editor == EDetailsEditor::Color && !IsMixed(Row))
        {
            Value = FString::Printf("{}, {}", DescribeColor(GetColor(Row)), Value);
        }
        if (Value.IsEmpty())
        {
            Value = EmptyText();
        }
        Result.Message = bAdjusted ? Format(FARO_TEXT("Editor", "DetAjustado", "Fuera de rango: {} se queda en {}."), Row.Name, Value)
                                   : FString::Printf("{}: {}.", Row.Name, Value);
        return Result;
    }

    FDetailsEditResult FDetailsModel::WriteValue(const FDetailsRow& Row, const FValue& Value, bool bAdjusted)
    {
        UObject* const Object = Row.Object.Get();
        void* const Container = Resolve(Object, Row.Path);
        if (Container == nullptr)
        {
            return GoneFailure();
        }
        if (Row.bReadOnly)
        {
            return Failure(EReflectionResult::ReadOnly);
        }
        const FProperty& Leaf = Row.GetLeaf();
        const FValue Before = Leaf.GetValue(Container);
        const EReflectionResult Written = Leaf.SetValue(Container, Value);
        if (!Succeeded(Written))
        {
            return Failure(Written);
        }
        // Una diferencia menor que la tolerancia no se ve ni se anuncia como cambio.
        const bool bChanged = !ValuesEqual(Before, Leaf.GetValue(Container));
        Object->PostEditChangeProperty(Row.Path.front().Property->GetName());
        return MakeResult(Row, bChanged, bAdjusted || Written == EReflectionResult::Clamped);
    }

    FDetailsEditResult FDetailsModel::WriteNumber(const FDetailsRow& Row, double Number)
    {
        double Clamped = Number;
        if (Row.Min.has_value())
        {
            Clamped = std::max(Clamped, *Row.Min);
        }
        if (Row.Max.has_value())
        {
            Clamped = std::min(Clamped, *Row.Max);
        }
        const bool bAdjusted = Clamped != Number;
        if (Row.Component == INDEX_NONE)
        {
            return WriteValue(Row, FValue(Clamped), bAdjusted);
        }
        FValue Value = GetValue(Row);
        float* const Slot = ComponentOf(Value, Row.Component);
        if (Slot == nullptr)
        {
            return GoneFailure();
        }
        *Slot = static_cast<float>(Clamped);
        return WriteValue(Row, Value, bAdjusted);
    }

    FDetailsEditResult FDetailsModel::SetFromText(const FDetailsRow& Row, const FString& Text)
    {
        if (!Row.Others.empty())
        {
            return WriteAll(Row, [&](const FDetailsRow& One) { return SetFromText(One, Text); });
        }
        const EPropertyType Type = Row.GetLeaf().GetType();
        switch (Row.Editor)
        {
        case EDetailsEditor::Number:
        {
            int64 Integer = 0;
            if (IsInteger(Type) && Text.TrimStartAndEnd().ToInt64(Integer))
            {
                if (Type == EPropertyType::Int32 && !std::in_range<int32>(Integer))
                {
                    return Failure(Format(FARO_TEXT("Editor", "DetEnteroGrande", "{} es demasiado grande para {}."), Integer, Row.Name));
                }
                return WriteValue(Row, FValue(Integer));
            }
            double Number = 0.0;
            if (!TryParsePropertyNumber(Text, Row.Unit, Number) || std::fabs(Number) > std::numeric_limits<float>::max())
            {
                return Failure(Format(FARO_TEXT("Editor", "DetNoNumero", "«{}» no es un número válido para {}. Escribe, por ejemplo, 150 o 2,5."),
                                      Text, Row.Name));
            }
            if (IsInteger(Type) && Number != std::floor(Number))
            {
                return Failure(Format(FARO_TEXT("Editor", "DetNoEntero", "{} solo admite números enteros."), Row.Name));
            }
            return WriteNumber(Row, Number);
        }
        case EDetailsEditor::Color:
        {
            FLinearColor Color = GetColor(Row);
            if (!TryParseHexColor(Text, Color))
            {
                return Failure(Format(FARO_TEXT("Editor", "DetNoColor", "«{}» no es un color. Escribe seis cifras hexadecimales, por ejemplo #FF8000."),
                                      Text));
            }
            return WriteValue(Row, FValue(Color));
        }
        case EDetailsEditor::Text:
        case EDetailsEditor::Asset:
        {
            const FString Trimmed = Text.TrimStartAndEnd();
            if (Type == EPropertyType::Name)
            {
                return WriteValue(Row, FValue(Trimmed.IsEmpty() ? FName() : FName(Trimmed.View())));
            }
            if (Type == EPropertyType::Text)
            {
                return WriteValue(Row, FValue(FText::AsCultureInvariant(Text)));
            }
            return WriteValue(Row, FValue(Row.Editor == EDetailsEditor::Asset ? Trimmed : Text));
        }
        default:
            return Failure(EReflectionResult::TypeMismatch);
        }
    }

    FDetailsEditResult FDetailsModel::SetBool(const FDetailsRow& Row, bool bValue)
    {
        if (!Row.Others.empty())
        {
            return WriteAll(Row, [&](const FDetailsRow& One) { return SetBool(One, bValue); });
        }
        return WriteValue(Row, FValue(bValue));
    }

    FDetailsEditResult FDetailsModel::SetChoice(const FDetailsRow& Row, int32 Index)
    {
        const UEnum* const Enum = Row.GetLeaf().GetEnumType();
        if (Enum == nullptr || Index < 0 || Index >= Enum->Num())
        {
            return Failure(EReflectionResult::TypeMismatch);
        }
        if (!Row.Others.empty())
        {
            return WriteAll(Row, [&](const FDetailsRow& One) { return SetChoice(One, Index); });
        }
        return WriteValue(Row, FValue(Enum->GetEntries()[static_cast<size_t>(Index)].Value));
    }

    FDetailsEditResult FDetailsModel::SetColor(const FDetailsRow& Row, const FLinearColor& Color)
    {
        if (!Row.Others.empty())
        {
            return WriteAll(Row, [&](const FDetailsRow& One) { return SetColor(One, Color); });
        }
        return WriteValue(Row, FValue(Color));
    }

    FDetailsEditResult FDetailsModel::StepNumber(const FDetailsRow& Row, double Steps)
    {
        if (!Row.Others.empty())
        {
            // Si uno cuelga de otro, el paso del padre ya mueve al hijo. El valor de partida de cada uno
            // se toma antes de escribir ninguno, para que todos avancen exactamente un paso.
            TArray<std::pair<const UObject*, FValue>> Starts;
            for (const FDetailsRow& One : Split(Row))
            {
                Starts.emplace_back(One.Object.Get(), GetValue(One));
            }
            return WriteAll(Row, [&](const FDetailsRow& One) {
                const auto Start = std::find_if(Starts.begin(), Starts.end(), [&](const auto& Pair) { return Pair.first == One.Object.Get(); });
                return Start != Starts.end() && Start->first != nullptr ? StepFrom(One, Start->second, Steps) : GoneFailure();
            });
        }
        return StepFrom(Row, GetValue(Row), Steps);
    }

    FDetailsEditResult FDetailsModel::StepFrom(const FDetailsRow& Row, FValue Value, double Steps)
    {
        if (IsInteger(Row.GetLeaf().GetType()))
        {
            int64 Integer = 0;
            if (!Reflection::TryGetInteger(Value, Integer))
            {
                return GoneFailure();
            }
            const int64 Amount = std::max<int64>(1, std::llround(std::fabs(Steps) * Row.Step));
            // Sin desbordar en los extremos del tipo.
            const bool bIs32 = Row.GetLeaf().GetType() == EPropertyType::Int32;
            const int64 Highest = bIs32 ? std::numeric_limits<int32>::max() : std::numeric_limits<int64>::max();
            const int64 Lowest = bIs32 ? std::numeric_limits<int32>::min() : std::numeric_limits<int64>::min();
            if (Steps > 0.0)
            {
                Integer = Integer > Highest - Amount ? Highest : Integer + Amount;
            }
            else
            {
                Integer = Integer < Lowest + Amount ? Lowest : Integer - Amount;
            }
            return WriteValue(Row, FValue(Integer));
        }
        double Number = 0.0;
        if (Row.Component != INDEX_NONE)
        {
            const float* const Slot = ComponentOf(Value, Row.Component);
            if (Slot == nullptr)
            {
                return GoneFailure();
            }
            Number = *Slot;
        }
        else if (!Reflection::TryGetDouble(Value, Number))
        {
            return GoneFailure();
        }
        // Cuatro decimales, los que se muestran: sumar 0,1 diez veces da 1, no 1,0000001.
        return WriteNumber(Row, std::round((Number + Steps * Row.Step) * 10000.0) / 10000.0);
    }

    FDetailsEditResult FDetailsModel::ResizeList(const FDetailsRow& Row, int32 Delta)
    {
        if (!Row.Others.empty())
        {
            const TArray<FDetailsRow> Lists = Split(Row);
            // Si a alguno no le queda nada que quitar no se toca ninguno: el cambio es de todos o de nadie.
            if (std::any_of(Lists.begin(), Lists.end(), [&](const FDetailsRow& One) { return GetListCount(One) + Delta < 0; }))
            {
                return Failure(Format(FARO_TEXT("Editor", "DetListaYaVacia", "{}: no hay ningún elemento que quitar."), Row.Name));
            }
            return WriteAll(Row, [&](const FDetailsRow& One) { return ResizeList(One, Delta); });
        }
        UObject* const Object = Row.Object.Get();
        void* const Container = Resolve(Object, Row.Path);
        if (Container == nullptr)
        {
            return GoneFailure();
        }
        if (Row.bReadOnly)
        {
            return Failure(EReflectionResult::ReadOnly);
        }
        const FProperty& Leaf = Row.GetLeaf();
        void* const List = Leaf.GetValuePtr(Container);
        const int32 Count = Leaf.GetArrayNum(List);
        if (Count + Delta < 0)
        {
            return Failure(Format(FARO_TEXT("Editor", "DetListaYaVacia", "{}: no hay ningún elemento que quitar."), Row.Name));
        }
        Leaf.ResizeArray(List, Count + Delta);
        Object->PostEditChangeProperty(Row.Path.front().Property->GetName());
        return MakeResult(Row, true, false);
    }

    // --- Valores de serie y filtro -----------------------------------------------------------------------

    bool FDetailsModel::IsModified(const FDetailsRow& Row) const
    {
        if (!Row.Others.empty())
        {
            const TArray<FDetailsRow> Each = Split(Row);
            return std::any_of(Each.begin(), Each.end(), [this](const FDetailsRow& One) { return IsModified(One); });
        }
        UObject* const Object = Row.Object.Get();
        void* const Container = Resolve(Object, Row.Path);
        UObject* const DefaultObject = Container != nullptr ? Defaults.FindFor(*Object) : nullptr;
        if (DefaultObject == nullptr)
        {
            return false; // ya no existe, o su clase no tiene valores de serie conocidos
        }
        void* const DefaultContainer = Resolve(DefaultObject, Row.Path);
        if (DefaultContainer == nullptr)
        {
            return true; // elemento de lista que el objeto de serie no tiene
        }
        const FProperty& Leaf = Row.GetLeaf();
        if (Row.Component != INDEX_NONE)
        {
            FValue Value = Leaf.GetValue(Container);
            FValue Default = Leaf.GetValue(DefaultContainer);
            return !NearlyEqual(*ComponentOf(Value, Row.Component), *ComponentOf(Default, Row.Component));
        }
        return !PropertyEquals(Leaf, Container, DefaultContainer);
    }

    FDetailsEditResult FDetailsModel::ResetToDefault(const FDetailsRow& Row)
    {
        if (!Row.Others.empty() && IsModified(Row))
        {
            return WriteAll(Row, [&](const FDetailsRow& One) { return IsModified(One) ? ResetToDefault(One) : MakeResult(One, false, false); });
        }
        UObject* const Object = Row.Object.Get();
        void* const Container = Resolve(Object, Row.Path);
        if (Container == nullptr)
        {
            return GoneFailure();
        }
        if (Row.bReadOnly)
        {
            return Failure(EReflectionResult::ReadOnly);
        }
        void* const DefaultContainer = Resolve(Defaults.FindFor(*Object), Row.Path);
        if (DefaultContainer == nullptr)
        {
            return Failure(Format(FARO_TEXT("Editor", "DetSinSerie", "{} no tiene valor de serie."), Row.Name));
        }
        if (!IsModified(Row))
        {
            return Failure(Format(FARO_TEXT("Editor", "DetYaDeSerie", "{} ya tiene su valor de serie."), Row.Name));
        }
        const FProperty& Leaf = Row.GetLeaf();
        if (Row.Component != INDEX_NONE)
        {
            FValue Value = Leaf.GetValue(Container);
            FValue Default = Leaf.GetValue(DefaultContainer);
            *ComponentOf(Value, Row.Component) = *ComponentOf(Default, Row.Component);
            Leaf.LoadValue(Container, Value);
        }
        else
        {
            CopyProperty(Leaf, Container, DefaultContainer);
        }
        Object->PostEditChangeProperty(Row.Path.front().Property->GetName());
        FDetailsEditResult Result = MakeResult(Row, true, false);
        Result.Message = Format(FARO_TEXT("Editor", "DetRestablecida", "Valor de serie. {}"), Result.Message);
        return Result;
    }

    TArray<int32> FDetailsModel::Filter(const FString& Query, bool bOnlyModified) const
    {
        const std::vector<FString> Words = FoldForSearch(Query).Split(" ", true);
        TArray<int32> Result;
        for (size_t Index = 0; Index < Rows.size(); ++Index)
        {
            const FDetailsRow& Row = Rows[Index];
            const bool bMatches =
                std::all_of(Words.begin(), Words.end(), [&Row](const FString& Word) {
                    // Una letra suelta es un eje: "escala z" no debe encontrar la "z" de "luz".
                    return Word.View().size() == 1 ? (" " + Row.SearchText.ToStdString()).find(" " + Word.ToStdString()) != std::string::npos
                                                   : Row.SearchText.Contains(Word.View());
                });
            if (bMatches && (!bOnlyModified || IsModified(Row)))
            {
                Result.push_back(static_cast<int32>(Index));
            }
        }
        return Result;
    }
}
