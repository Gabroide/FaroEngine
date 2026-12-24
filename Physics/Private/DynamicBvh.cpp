// DynamicBvh.cpp — inserción, borrado y equilibrado del árbol de cajas (ver DynamicBvh.h).
#include "DynamicBvh.h"

#include <algorithm>

namespace Faro::Physics
{
    int32 FDynamicBvh::AllocateNode()
    {
        if (FreeList == InvalidIndex)
        {
            Nodes.emplace_back();
            return static_cast<int32>(Nodes.size()) - 1;
        }
        const int32 Index = FreeList;
        FreeList = Node(Index).Parent;
        Node(Index) = FNode{};
        return Index;
    }

    void FDynamicBvh::FreeNode(int32 Index)
    {
        Node(Index) = FNode{};
        Node(Index).Height = -1;
        Node(Index).Parent = FreeList;
        FreeList = Index;
    }

    int32 FDynamicBvh::Insert(const FAabb& Bounds, int32 UserData)
    {
        const int32 Leaf = AllocateNode();
        Node(Leaf).Bounds = Bounds.Expand(Margin);
        Node(Leaf).UserData = UserData;
        InsertLeaf(Leaf);
        ++ProxyCount;
        return Leaf;
    }

    void FDynamicBvh::Remove(int32 Proxy)
    {
        check(Proxy >= 0 && Proxy < static_cast<int32>(Nodes.size()) && Node(Proxy).Height == 0);
        RemoveLeaf(Proxy);
        FreeNode(Proxy);
        --ProxyCount;
    }

    bool FDynamicBvh::Move(int32 Proxy, const FAabb& Bounds)
    {
        check(Proxy >= 0 && Proxy < static_cast<int32>(Nodes.size()) && Node(Proxy).Height == 0);
        const FAabb Fat = Bounds.Expand(Margin);
        // También se recoloca si el objeto encogió mucho: una caja enorme daría pares falsos siempre.
        if (Node(Proxy).Bounds.Contains(Bounds) && Fat.Expand(4.0f * Margin).Contains(Node(Proxy).Bounds))
        {
            return false;
        }
        RemoveLeaf(Proxy);
        Node(Proxy).Bounds = Fat;
        InsertLeaf(Proxy);
        return true;
    }

    void FDynamicBvh::RecomputeNode(int32 Index)
    {
        FNode& Current = Node(Index);
        const FNode& Left = Node(Current.Left);
        const FNode& Right = Node(Current.Right);
        Current.Bounds = Left.Bounds.Union(Right.Bounds);
        Current.Height = 1 + FMath::Max(Left.Height, Right.Height);
    }

    void FDynamicBvh::ReplaceChild(int32 Parent, int32 OldChild, int32 NewChild)
    {
        if (Parent == InvalidIndex)
        {
            Root = NewChild;
        }
        else if (Node(Parent).Left == OldChild)
        {
            Node(Parent).Left = NewChild;
        }
        else
        {
            Node(Parent).Right = NewChild;
        }
        if (NewChild != InvalidIndex)
        {
            Node(NewChild).Parent = Parent;
        }
    }

    void FDynamicBvh::InsertLeaf(int32 Leaf)
    {
        if (Root == InvalidIndex)
        {
            Root = Leaf;
            Node(Leaf).Parent = InvalidIndex;
            return;
        }

        // Se baja hacia el hermano que menos superficie añade al árbol. En cada nodo se compara
        // quedarse ahí con el coste mínimo de seguir por cada hijo.
        const FAabb LeafBounds = Node(Leaf).Bounds;
        int32 Sibling = Root;
        while (!Node(Sibling).IsLeaf())
        {
            const FNode& Current = Node(Sibling);
            const float CombinedArea = Current.Bounds.Union(LeafBounds).GetSurfaceArea();
            const float StopCost = 2.0f * CombinedArea;
            // Bajar agranda este nodo pase lo que pase: ese coste lo heredan los dos hijos.
            const float InheritedCost = 2.0f * (CombinedArea - Current.Bounds.GetSurfaceArea());
            const auto DescendCost = [&](int32 Child)
            {
                const FNode& ChildNode = Node(Child);
                const float Area = ChildNode.Bounds.Union(LeafBounds).GetSurfaceArea();
                return InheritedCost + (ChildNode.IsLeaf() ? Area : Area - ChildNode.Bounds.GetSurfaceArea());
            };
            const float LeftCost = DescendCost(Current.Left);
            const float RightCost = DescendCost(Current.Right);
            if (StopCost < LeftCost && StopCost < RightCost)
            {
                break;
            }
            Sibling = LeftCost <= RightCost ? Current.Left : Current.Right;
        }

        // Un nodo nuevo ocupa el sitio del hermano y los adopta a los dos.
        const int32 NewParent = AllocateNode();
        ReplaceChild(Node(Sibling).Parent, Sibling, NewParent);
        Node(NewParent).Left = Sibling;
        Node(NewParent).Right = Leaf;
        Node(Sibling).Parent = NewParent;
        Node(Leaf).Parent = NewParent;
        Refit(NewParent);
    }

    void FDynamicBvh::RemoveLeaf(int32 Leaf)
    {
        const int32 Parent = Node(Leaf).Parent;
        if (Parent == InvalidIndex)
        {
            Root = InvalidIndex;
            return;
        }
        // El padre sobra al quedarse con un solo hijo: el hermano ocupa su lugar.
        const int32 Sibling = Node(Parent).Left == Leaf ? Node(Parent).Right : Node(Parent).Left;
        const int32 Grandparent = Node(Parent).Parent;
        ReplaceChild(Grandparent, Parent, Sibling);
        FreeNode(Parent);
        Node(Leaf).Parent = InvalidIndex;
        Refit(Grandparent);
    }

    void FDynamicBvh::Refit(int32 Index)
    {
        while (Index != InvalidIndex)
        {
            RecomputeNode(Index);
            Index = Balance(Index);
            Index = Node(Index).Parent;
        }
    }

    int32 FDynamicBvh::Balance(int32 Index)
    {
        if (Node(Index).Height < 2)
        {
            return Index;
        }
        const int32 Left = Node(Index).Left;
        const int32 Right = Node(Index).Right;
        const int32 Difference = Node(Right).Height - Node(Left).Height;
        if (Difference >= -1 && Difference <= 1)
        {
            return Index;
        }

        // El hijo alto (Up) sube al lugar de Index; Index baja y se queda con el nieto más bajo, y
        // el nieto más alto se queda arriba, un nivel más cerca de la raíz.
        const int32 Up = Difference > 1 ? Right : Left;
        const int32 GrandA = Node(Up).Left;
        const int32 GrandB = Node(Up).Right;
        const bool bKeepA = Node(GrandA).Height > Node(GrandB).Height;
        const int32 Keep = bKeepA ? GrandA : GrandB;
        const int32 Give = bKeepA ? GrandB : GrandA;

        ReplaceChild(Node(Index).Parent, Index, Up);
        Node(Up).Left = Index;
        Node(Up).Right = Keep;
        Node(Index).Parent = Up;
        if (Up == Right)
        {
            Node(Index).Right = Give;
        }
        else
        {
            Node(Index).Left = Give;
        }
        Node(Give).Parent = Index;
        RecomputeNode(Index);
        RecomputeNode(Up);
        return Up;
    }

    void FDynamicBvh::FindPairs(TArray<FProxyPair>& OutPairs) const
    {
        OutPairs.clear();
        for (int32 Proxy = 0; Proxy < static_cast<int32>(Nodes.size()); ++Proxy)
        {
            if (Node(Proxy).Height != 0)
            {
                continue;
            }
            Query(Node(Proxy).Bounds,
                  [&](int32 Other)
                  {
                      // Cada par se encuentra dos veces, una desde cada hoja: vale solo la primera.
                      if (Other > Proxy)
                      {
                          OutPairs.push_back({Proxy, Other});
                      }
                      return true;
                  });
        }
        std::sort(OutPairs.begin(), OutPairs.end());
    }

    bool FDynamicBvh::Validate() const
    {
        if (Root != InvalidIndex && Node(Root).Parent != InvalidIndex)
        {
            return false;
        }
        int32 Leaves = 0;
        for (int32 Index = 0; Index < static_cast<int32>(Nodes.size()); ++Index)
        {
            const FNode& Current = Node(Index);
            if (Current.Height < 0)
            {
                continue;
            }
            if (Current.IsLeaf())
            {
                ++Leaves;
                continue;
            }
            const FNode& Left = Node(Current.Left);
            const FNode& Right = Node(Current.Right);
            if (Left.Parent != Index || Right.Parent != Index || Current.Height != 1 + FMath::Max(Left.Height, Right.Height) ||
                !Current.Bounds.Contains(Left.Bounds) || !Current.Bounds.Contains(Right.Bounds))
            {
                return false;
            }
        }
        return Leaves == ProxyCount;
    }
}
