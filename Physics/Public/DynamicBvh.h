// DynamicBvh.h — árbol dinámico de cajas (Bounding Volume Hierarchy) para la fase amplia.
//
// Cada hoja es un objeto y cada nodo interior guarda la caja que envuelve a sus dos hijos. Si una
// consulta no toca la caja de un nodo, se descarta de golpe todo lo que cuelga de él: buscar entre
// miles de objetos cuesta unas decenas de comparaciones.
//
// Es "dinámico" porque admite insertar, mover y quitar sin reconstruirlo. Dos ideas lo hacen barato:
//   - Margen: la hoja guarda una caja algo mayor que el objeto. Mientras este se mueva dentro de
//     ella, el árbol no cambia.
//   - Rotaciones, como en un árbol AVL: tras cada cambio se reequilibran los antepasados, de modo
//     que insertar objetos ordenados (una fila de cajas) no degenera en una lista.
#pragma once

#include <array>

#include "Aabb.h"
#include "Assert.h"
#include "Containers/Array.h"
#include "CoreTypes.h"

namespace Faro::Physics
{
    // Dos objetos cuyas cajas se solapan: candidatos a colisión, aún sin confirmar. A < B.
    struct FProxyPair
    {
        int32 ProxyA = -1;
        int32 ProxyB = -1;

        [[nodiscard]] constexpr auto operator<=>(const FProxyPair&) const noexcept = default;
    };

    class FDynamicBvh
    {
    public:
        static constexpr int32 InvalidIndex = -1;

        // Margin: centímetros que se añaden por cada lado. 0 para datos que no se mueven.
        explicit FDynamicBvh(float InMargin = 5.0f) noexcept : Margin(InMargin) {}

        // Devuelve el identificador de la hoja, estable hasta que se quite.
        int32 Insert(const FAabb& Bounds, int32 UserData);
        void Remove(int32 Proxy);
        // Devuelve true si hubo que recolocar la hoja (el objeto salió de su caja con margen).
        bool Move(int32 Proxy, const FAabb& Bounds);

        [[nodiscard]] int32 GetUserData(int32 Proxy) const { return Nodes[static_cast<size_t>(Proxy)].UserData; }
        [[nodiscard]] const FAabb& GetFatBounds(int32 Proxy) const { return Nodes[static_cast<size_t>(Proxy)].Bounds; }
        [[nodiscard]] int32 GetProxyCount() const noexcept { return ProxyCount; }
        [[nodiscard]] int32 GetHeight() const noexcept { return Root == InvalidIndex ? 0 : Node(Root).Height; }

        // Todos los pares de hojas con cajas solapadas, sin repetir y en orden: la simulación debe
        // dar el mismo resultado en cada ejecución.
        void FindPairs(TArray<FProxyPair>& OutPairs) const;

        // Comprueba enlaces, alturas y cajas. Para las pruebas.
        [[nodiscard]] bool Validate() const;

        // Llama a Callback(Proxy) por cada hoja que toca Bounds; si devuelve false, para.
        template <typename TCallback>
        void Query(const FAabb& Bounds, TCallback&& Callback) const
        {
            Traverse([&](const FAabb& NodeBounds) { return NodeBounds.Overlaps(Bounds); }, Callback);
        }

        // Recorre las hojas que toca una caja de semitamaño HalfExtent (cero = un rayo) al moverse de
        // Origin a Origin + Delta. Callback(Proxy) devuelve el nuevo tiempo máximo, entre 0 y 1: al
        // encontrar un impacto se acorta el recorrido y se descarta todo lo que queda más lejos.
        template <typename TCallback>
        void Cast(const FVector3& Origin, const FVector3& Delta, const FVector3& HalfExtent, TCallback&& Callback) const
        {
            float MaxTime = 1.0f;
            // Barrer una caja contra otra equivale a lanzar un rayo contra la segunda agrandada.
            Traverse(
                [&](const FAabb& NodeBounds)
                {
                    const FAabb Grown{NodeBounds.Min - HalfExtent, NodeBounds.Max + HalfExtent};
                    return Grown.IntersectsSegment(Origin, Delta, MaxTime);
                },
                [&](int32 Proxy)
                {
                    MaxTime = Callback(Proxy);
                    return MaxTime >= 0.0f;
                });
        }

    private:
        struct FNode
        {
            FAabb Bounds;
            int32 Parent = InvalidIndex; // En los nodos libres, el siguiente libre.
            int32 Left = InvalidIndex;
            int32 Right = InvalidIndex;
            int32 Height = 0; // 0 = hoja, -1 = libre.
            int32 UserData = 0;

            [[nodiscard]] bool IsLeaf() const noexcept { return Left == InvalidIndex; }
        };

        template <typename TTest, typename TCallback>
        void Traverse(TTest&& Test, TCallback&& Callback) const
        {
            if (Root == InvalidIndex)
            {
                return;
            }
            // Pila fija: el recorrido en profundidad guarda como mucho un nodo por nivel, y el
            // equilibrado mantiene la altura en unas decenas incluso con millones de hojas.
            std::array<int32, 256> Stack;
            size_t Count = 0;
            Stack[Count++] = Root;
            while (Count > 0)
            {
                const int32 Index = Stack[--Count];
                const FNode& Current = Node(Index);
                if (!Test(Current.Bounds))
                {
                    continue;
                }
                if (Current.IsLeaf())
                {
                    if (!Callback(Index))
                    {
                        return;
                    }
                    continue;
                }
                check(Count + 2 <= Stack.size());
                Stack[Count++] = Current.Right;
                Stack[Count++] = Current.Left;
            }
        }

        [[nodiscard]] FNode& Node(int32 Index) { return Nodes[static_cast<size_t>(Index)]; }
        [[nodiscard]] const FNode& Node(int32 Index) const { return Nodes[static_cast<size_t>(Index)]; }
        int32 AllocateNode();
        void FreeNode(int32 Index);
        void InsertLeaf(int32 Leaf);
        void RemoveLeaf(int32 Leaf);
        // Sube desde Index hasta la raíz equilibrando y recalculando cajas y alturas.
        void Refit(int32 Index);
        // Devuelve el nodo que queda arriba tras la posible rotación.
        int32 Balance(int32 Index);
        void RecomputeNode(int32 Index);
        // Sustituye a OldChild por NewChild en Parent (o en la raíz).
        void ReplaceChild(int32 Parent, int32 OldChild, int32 NewChild);

        TArray<FNode> Nodes;
        int32 Root = InvalidIndex;
        int32 FreeList = InvalidIndex;
        int32 ProxyCount = 0;
        float Margin = 0.0f;
    };
}
