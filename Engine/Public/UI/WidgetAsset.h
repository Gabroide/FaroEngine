// WidgetAsset.h — una interfaz diseñada en el editor, guardada como asset (etapa 12C).
//
// Se guarda como JSON y no como binario: son unas decenas de widgets, así que el tamaño no importa, y a
// cambio las propiedades que aparezcan o desaparezcan con el tiempo no rompen los archivos antiguos.
//
// El mismo JSON sirve para tres cosas: el disco, los pasos de deshacer del diseñador y crear copias de la
// interfaz (la que se prueba nunca es la que se edita).
//
// Los eventos se enlazan POR NOMBRE con los del grafo: así sobreviven a guardar, a deshacer y a recargar el
// código del juego. Quien los conecta es Scripting (WidgetGraphBinding.h); aquí solo son datos.
#pragma once

#include <functional>
#include <memory>
#include <span>
#include <vector>

#include "Guid.h"
#include "Json/Json.h"
#include "UI/PanelWidgets.h"

namespace Faro
{
    class FAssetRegistry;

    // «Al pulsar BotonJugar, ejecuta el evento Empezar del grafo.»
    struct FWidgetEventBinding
    {
        FName Widget;
        FName Event;      // "OnClicked"
        FName GraphEvent; // evento personalizado del grafo
        friend bool operator==(const FWidgetEventBinding&, const FWidgetEventBinding&) = default;
    };

    struct FWidgetAssetData
    {
        FJsonValue Tree;
        FGuid Graph; // sin valor = ninguno
        TArray<FWidgetEventBinding> Bindings;
    };

    // Límites de lo que se lee: un archivo dañado no debe agotar la pila ni la memoria.
    inline constexpr int32 MaxWidgetDepth = 32;
    inline constexpr int32 MaxWidgets = 2000;

    // NameOf cambia los nombres en la copia (renombrar, duplicar); sin él, los que tienen.
    using FWidgetNamer = std::function<FName(const UWidget&)>;
    [[nodiscard]] FJsonValue WriteWidgetTree(const UWidget& Root, const FWidgetNamer& NameOf = {});
    // Los nombres no se repiten: identifican al widget en los enlaces y al deshacer. Nulo si algo no vale.
    // Quien lo recibe lo pone en la raíz del recolector antes de la próxima recolección.
    [[nodiscard]] UWidget* ReadWidgetTree(const FJsonValue& Tree, FString& OutError);

    // En orden de lectura: cada panel antes que sus hijos.
    void ForEachWidget(UWidget& Root, const std::function<void(UWidget&)>& Visit);
    [[nodiscard]] UWidget* FindWidgetByName(UWidget& Root, FName Name);

    [[nodiscard]] std::vector<uint8> WriteWidgetPayload(const FWidgetAssetData& Data);
    // Comprueba el formato; el árbol lo comprueba ReadWidgetTree. Out no cambia si falla.
    bool ReadWidgetPayload(std::span<const uint8> Bytes, FWidgetAssetData& Out, FString& OutError);

    // --- Imágenes -------------------------------------------------------------------------------
    using FWidgetTextureLoader = std::function<std::shared_ptr<const Renderer::FTextureData>(const FString& Path)>;
    // Pone a cada UImage la textura de su TexturePath, o ninguna si no se puede leer.
    void LoadWidgetTextures(UWidget& Root, const FWidgetTextureLoader& Loader);
    [[nodiscard]] std::shared_ptr<const Renderer::FTextureData> LoadTextureAsset(const FAssetRegistry& Registry, const FString& Path);
}
