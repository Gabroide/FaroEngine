// WidgetGraphBinding.h — conecta los eventos de una interfaz (UI/WidgetAsset.h) con los de un grafo (etapa 12C).
//
// Cada evento de widget puede lanzar un evento personalizado del grafo. El evento del grafo recibe los datos que
// pida, en orden: uno sin parámetros vale para todo; uno con un parámetro recibe el valor nuevo.
//
// Todo va por nombre. Si el grafo cambia y un enlace deja de valer, CheckWidgetBindings lo dice con palabras.
#pragma once

#include <functional>
#include <span>

#include "Graph/Graph.h"
#include "UI/WidgetAsset.h"

namespace Faro::Scripting
{
    struct FWidgetEventInfo
    {
        FName Name;       // "OnClicked"
        FText Label;      // «Al pulsar»
        FString Suffix;   // para proponer nombre: «Pulsado»
        TArray<FGraphParameter> Parameters;
    };

    // Los que puede lanzar este tipo de widget. Vacío si ninguno.
    [[nodiscard]] TArray<FWidgetEventInfo> GetWidgetEvents(const UWidget& Widget);
    [[nodiscard]] const FWidgetEventInfo* FindWidgetEvent(const TArray<FWidgetEventInfo>& Events, FName Name);

    // ¿Puede ese evento del grafo atender al del widget? OutError dice por qué no.
    [[nodiscard]] bool CanHandleWidgetEvent(const FGraph& Graph, FName GraphEvent, const FWidgetEventInfo& Event, FString* OutError = nullptr);
    // Los eventos personalizados del grafo que lo pueden atender.
    [[nodiscard]] TArray<FName> GetCompatibleGraphEvents(const FGraph& Graph, const FWidgetEventInfo& Event);
    // «BotonJugar_Pulsado», o con un número si ya existe en el grafo.
    [[nodiscard]] FName SuggestGraphEventName(const FGraph& Graph, FName Widget, const FWidgetEventInfo& Event);

    struct FWidgetBindingProblem
    {
        FName Widget;
        FString Text;
    };
    // Graph nulo: la interfaz no tiene grafo o no se ha podido leer.
    [[nodiscard]] TArray<FWidgetBindingProblem> CheckWidgetBindings(UWidget& Root, std::span<const FWidgetEventBinding> Bindings, const FGraph* Graph);

    // Conecta los delegados de los widgets. Run lanza un evento del grafo con todos los datos del widget; se llama
    // desde dentro del delegado y debe seguir valiendo mientras exista el árbol. Devuelve cuántos ha conectado.
    using FRunGraphEvent = std::function<void(FName GraphEvent, std::span<const FGraphValue> Arguments)>;
    int32 ConnectWidgetEvents(UWidget& Root, std::span<const FWidgetEventBinding> Bindings, const FRunGraphEvent& Run);
}
