// GraphTree.h — el grafo contado como un árbol (etapa 11D). Lógica pura, sin ventanas.
//
// El lienzo reparte los nodos en un plano, y un plano no se puede escuchar. Un árbol sí: cada evento es una
// raíz y debajo van, en orden, los nodos que ejecuta.
//
//   Evento Al entrar algo en la zona
//     Salida Después, ejecución, conectado con Ejecutar de Bifurcación
//     Bifurcación
//       Entrada Condición, sí o no, vale Sí
//       Salida Si se cumple, ejecución, conectado con...
//         Llamar a Abrir
//       Salida Si no se cumple, ejecución, sin conectar
//   Sin conectar a ningún evento
//     Espera
//
//  - Lo que va seguido (una sola salida de ejecución) son hermanos: cien nodos en fila no son cien niveles.
//    Solo se baja de nivel donde el camino se divide.
//  - Un nodo que solo calcula un valor cuelga de la entrada que lo usa.
//  - Cada nodo sale una vez. Si se vuelve a llegar a él (un bucle, dos caminos que se juntan), ahí va una fila
//    que lleva al nodo: el árbol siempre termina y no parece que haya dos.
//
// No tiene selección propia: es la del lienzo (ApplyTreeRow y FindTreeRow la traducen en los dos sentidos).
#pragma once

#include <optional>
#include <set>

#include "Graph/GraphCanvas.h"

namespace Faro::Editor
{
    enum class EGraphRowKind : uint8
    {
        Node,
        Reference, // a un nodo que ya está en otro sitio
        Pin,
        Group,
        Comment,
    };

    // Qué representa una fila. Sirve para reconocerla después de rehacer el árbol.
    struct FGraphTreeRef
    {
        EGraphRowKind Kind = EGraphRowKind::Group;
        int32 Id = 0;     // nodo, comentario o grupo
        FGraphPinEnd Pin; // Pin; en Reference, el pin desde el que se llega
        friend bool operator==(const FGraphTreeRef&, const FGraphTreeRef&) = default;
    };

    struct FGraphTreeRow
    {
        FGraphTreeRef Ref;
        int32 Depth = 0;
        FString Text;
        bool bExpanded = false; // cómo aparece la primera vez
    };

    // Lo que se señala en un nodo, igual en el árbol y en el lienzo.
    struct FGraphMarks
    {
        std::set<int32> Faulty; // con un problema
        std::set<int32> Breakpoints;
        int32 Paused = 0; // el nodo en el que está detenida la prueba
    };

    [[nodiscard]] TArray<FGraphTreeRow> BuildGraphTree(const FGraphCanvas& Canvas, const FGraphMarks& Marks);

    // ¿Es esta fila lo que está elegido en el lienzo?
    [[nodiscard]] bool IsTreeRowSelected(const FGraphTreeRow& Row, const FGraphCanvas& Canvas);
    // La fila de lo elegido, o INDEX_NONE. La de un nodo, antes que las que llevan a él.
    [[nodiscard]] int32 FindTreeRow(const TArray<FGraphTreeRow>& Rows, const FGraphCanvas& Canvas);
    // Elige en el lienzo lo que representa la fila.
    void ApplyTreeRow(const FGraphTreeRow& Row, FGraphCanvas& Canvas);

    // «punto de ruptura, en pausa aquí». Vacío si no hay nada que señalar.
    [[nodiscard]] FString DescribeMarks(const FGraphMarks& Marks, int32 Node);
    // «Nodo Imprimir, ejecución conectada a Evento Al empezar a jugar, pin Texto sin conectar, valor Hola.»
    // Sin nombre, para cuando el lector acaba de decirlo al llegar a la fila.
    [[nodiscard]] FString DescribeNodeFlow(const FGraphCanvas& Canvas, int32 Node, bool bWithName);

    // La salida de ejecución por la que seguiría un nodo añadido «después»: la elegida, si lo es; si no, la
    // que continúa el camino. Sin valor si el nodo no ejecuta nada.
    [[nodiscard]] std::optional<FGraphPinEnd> FindContinuationPin(const Scripting::FGraph& Graph, int32 Node, const std::optional<FGraphPinEnd>& Current);
    // Los pines a los que se puede conectar From y aún no lo está, en el orden de las flechas del lienzo.
    [[nodiscard]] TArray<FGraphPinEnd> FindConnectablePins(const FGraphCanvas& Canvas, const FGraphPinEnd& From);
    // Los que están al otro lado de sus cables.
    [[nodiscard]] TArray<FGraphPinEnd> FindConnectedPins(const Scripting::FGraph& Graph, const FGraphPinEnd& End);
}
