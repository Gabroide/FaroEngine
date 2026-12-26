// WidgetAsset.cpp — lectura y escritura de interfaces (ver WidgetAsset.h).
#include "UI/WidgetAsset.h"

#include <algorithm>
#include <unordered_set>

#include "Assets/AssetPayloads.h"
#include "Assets/AssetRegistry.h"
#include "Reflection/Registry.h"
#include "Serialization/JsonSerializer.h"
#include "UI/ControlWidgets.h"

namespace Faro
{
    namespace
    {
        constexpr int32 PayloadVersion = 1;

        struct FReader
        {
            std::unordered_set<std::string> Names;
            FString Error;

            UWidget* Read(const FJsonValue& Json, UObject* Outer, int32 Depth)
            {
                const FJsonValue* const ClassName = Json.Find("Class");
                const FJsonValue* const Name = Json.Find("Name");
                if (!Json.IsObject() || ClassName == nullptr || Name == nullptr || Name->AsString().IsEmpty())
                {
                    Error = FARO_TEXT("Widgets", "ArchivoDanado", "Los datos de la interfaz están dañados.").ToString();
                    return nullptr;
                }
                if (Depth >= MaxWidgetDepth || Names.size() >= static_cast<size_t>(MaxWidgets))
                {
                    Error = FARO_TEXT("Widgets", "Demasiados", "La interfaz tiene demasiados widgets o demasiados paneles unos dentro de otros.").ToString();
                    return nullptr;
                }
                if (!Names.insert(Name->AsString().ToLower().ToStdString()).second) // FName no distingue mayúsculas
                {
                    Error = FormatText(FARO_TEXT("Widgets", "NombreRepetido", "Hay dos widgets llamados {}."), Name->AsString());
                    return nullptr;
                }
                const UClass* const Class = FReflectionRegistry::FindClass(FName(ClassName->AsString()));
                if (Class == nullptr || !Class->IsChildOf(UWidget::StaticClass()) || !Class->CanConstruct())
                {
                    Error = FormatText(FARO_TEXT("Widgets", "ClaseDesconocida", "El widget {} es de un tipo que no existe: {}."), Name->AsString(), ClassName->AsString());
                    return nullptr;
                }
                auto* const Widget = Cast<UWidget>(NewObject(*Class, Outer, FName(Name->AsString())));
                if (Widget == nullptr)
                {
                    return nullptr;
                }
                if (const FJsonValue* const Properties = Json.Find("Properties"))
                {
                    FString PropertyError;
                    if (!FJsonSerializer::JsonToStruct(*Properties, *Class, dynamic_cast<void*>(Widget), &PropertyError))
                    {
                        Error = FormatText(FARO_TEXT("Widgets", "PropiedadDanada", "Widget {}: {}"), Name->AsString(), PropertyError);
                        return nullptr;
                    }
                }
                const FJsonValue* const Children = Json.Find("Children");
                auto* const Panel = Cast<UPanelWidget>(Widget);
                for (int32 Index = 0; Panel != nullptr && Children != nullptr && Index < Children->Num(); ++Index)
                {
                    UWidget* const Child = Read(Children->GetChild(Index), Panel, Depth + 1);
                    if (Child == nullptr)
                    {
                        return nullptr; // lo ya creado no lo alcanza nadie: se lo lleva el recolector
                    }
                    Panel->AddChild(Child);
                }
                return Widget;
            }
        };
    }

    FJsonValue WriteWidgetTree(const UWidget& Root, const FWidgetNamer& NameOf)
    {
        FJsonValue Json = FJsonValue::MakeObject();
        Json.Add("Class", FJsonValue::MakeString(Root.GetClass().GetName().ToString()));
        Json.Add("Name", FJsonValue::MakeString((NameOf ? NameOf(Root) : Root.GetName()).ToString()));
        Json.Add("Properties", FJsonSerializer::StructToJson(Root.GetClass(), dynamic_cast<const void*>(&Root), false));
        if (Root.GetChildCount() > 0)
        {
            FJsonValue Children = FJsonValue::MakeArray();
            for (int32 Index = 0; Index < Root.GetChildCount(); ++Index)
            {
                if (const UWidget* const Child = Root.GetChildAt(Index))
                {
                    Children.Add(WriteWidgetTree(*Child, NameOf));
                }
            }
            Json.Add("Children", std::move(Children));
        }
        return Json;
    }

    UWidget* ReadWidgetTree(const FJsonValue& Tree, FString& OutError)
    {
        FReader Reader;
        UWidget* const Root = Reader.Read(Tree, nullptr, 0);
        if (Root == nullptr)
        {
            OutError = Reader.Error;
        }
        return Root;
    }

    void ForEachWidget(UWidget& Root, const std::function<void(UWidget&)>& Visit)
    {
        Visit(Root);
        for (int32 Index = 0; Index < Root.GetChildCount(); ++Index)
        {
            if (UWidget* const Child = Root.GetChildAt(Index))
            {
                ForEachWidget(*Child, Visit);
            }
        }
    }

    UWidget* FindWidgetByName(UWidget& Root, FName Name)
    {
        UWidget* Found = nullptr;
        ForEachWidget(Root, [&](UWidget& Widget) { Found = Found == nullptr && Widget.GetName() == Name ? &Widget : Found; });
        return Found;
    }

    std::vector<uint8> WriteWidgetPayload(const FWidgetAssetData& Data)
    {
        FJsonValue Json = FJsonValue::MakeObject();
        Json.Add("Version", FJsonValue::MakeNumber(PayloadVersion));
        Json.Add("Graph", FJsonValue::MakeString(Data.Graph.IsValid() ? Data.Graph.ToString() : FString()));
        FJsonValue Bindings = FJsonValue::MakeArray();
        for (const FWidgetEventBinding& Binding : Data.Bindings)
        {
            FJsonValue Entry = FJsonValue::MakeObject();
            Entry.Add("Widget", FJsonValue::MakeString(Binding.Widget.ToString()));
            Entry.Add("Event", FJsonValue::MakeString(Binding.Event.ToString()));
            Entry.Add("GraphEvent", FJsonValue::MakeString(Binding.GraphEvent.ToString()));
            Bindings.Add(std::move(Entry));
        }
        Json.Add("Bindings", std::move(Bindings));
        Json.Add("Tree", Data.Tree);
        const FString Text = Json.ToString(false);
        return {Text.View().begin(), Text.View().end()};
    }

    bool ReadWidgetPayload(std::span<const uint8> Bytes, FWidgetAssetData& Out, FString& OutError)
    {
        FJsonValue Json;
        if (!FJsonValue::Parse(std::string_view(reinterpret_cast<const char*>(Bytes.data()), Bytes.size()), Json, &OutError))
        {
            return false;
        }
        const FJsonValue* const Version = Json.Find("Version");
        const FJsonValue* const Tree = Json.Find("Tree");
        if (Version == nullptr || Tree == nullptr)
        {
            OutError = FARO_TEXT("Widgets", "ArchivoDanado", "Los datos de la interfaz están dañados.").ToString();
            return false;
        }
        if (Version->AsNumber() > PayloadVersion)
        {
            OutError = FARO_TEXT("Widgets", "VersionNueva", "La interfaz se guardó con una versión más nueva del motor.").ToString();
            return false;
        }
        FWidgetAssetData Data;
        Data.Tree = *Tree;
        if (const FJsonValue* const Graph = Json.Find("Graph"); Graph != nullptr && !Graph->AsString().IsEmpty() &&
                                                                !FGuid::Parse(Graph->AsString().View(), Data.Graph))
        {
            OutError = FARO_TEXT("Widgets", "ArchivoDanado", "Los datos de la interfaz están dañados.").ToString();
            return false;
        }
        const FJsonValue* const Bindings = Json.Find("Bindings");
        for (int32 Index = 0; Bindings != nullptr && Index < Bindings->Num(); ++Index)
        {
            const FJsonValue& Entry = Bindings->GetChild(Index);
            const FJsonValue* const Parts[] = {Entry.Find("Widget"), Entry.Find("Event"), Entry.Find("GraphEvent")};
            if (std::ranges::all_of(Parts, [](const FJsonValue* Part) { return Part != nullptr && !Part->AsString().IsEmpty(); }))
            {
                Data.Bindings.push_back({FName(Parts[0]->AsString()), FName(Parts[1]->AsString()), FName(Parts[2]->AsString())});
            }
        }
        Out = std::move(Data);
        return true;
    }

    void LoadWidgetTextures(UWidget& Root, const FWidgetTextureLoader& Loader)
    {
        ForEachWidget(Root,
                      [&Loader](UWidget& Widget)
                      {
                          if (auto* const Image = Cast<UImage>(&Widget))
                          {
                              Image->Texture = Image->TexturePath.IsEmpty() ? nullptr : Loader(Image->TexturePath);
                          }
                      });
    }

    std::shared_ptr<const Renderer::FTextureData> LoadTextureAsset(const FAssetRegistry& Registry, const FString& Path)
    {
        const FAssetInfo* const Info = Registry.FindByReference(Path.View());
        FAsset Asset;
        FString Error;
        auto Texture = std::make_shared<Renderer::FTextureData>();
        if (Info == nullptr || !Registry.Load(Info->Header.Id, Asset, Error) || Asset.Header.Type != EAssetType::Texture ||
            !ReadTexturePayload(Asset.Payload, *Texture, Error))
        {
            return nullptr;
        }
        return Texture;
    }
}
