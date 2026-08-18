#pragma once

#include <vector>

#include "core/Math.h"

namespace keff {

class CellTree {
public:
    void build(const std::vector<Aabb>& boxes);
    bool empty() const { return nodes_.empty(); }
    void rayCandidates(const Vec3& r, const Vec3& u, double maxDistance, std::vector<int>& out) const;

    template <class Accept>
    int firstContaining(const Vec3& r, int notFound, Accept&& accept) const {
        int best = notFound < 0 ? kNone : notFound;
        int stack[64];
        int top = 0;
        stack[top++] = 0;
        while (top > 0) {
            const Node& node = nodes_[static_cast<std::size_t>(stack[--top])];
            if (node.minIndex >= best || !inside(node.box, r)) continue;
            if (node.count > 0) {
                for (int i = node.first; i < node.first + node.count; ++i) {
                    const int item = items_[static_cast<std::size_t>(i)];
                    if (item < best && accept(item)) best = item;
                }
                continue;
            }
            const bool leftFirst = nodes_[static_cast<std::size_t>(node.left)].minIndex < nodes_[static_cast<std::size_t>(node.right)].minIndex;
            stack[top++] = leftFirst ? node.right : node.left;
            stack[top++] = leftFirst ? node.left : node.right;
        }
        return best == kNone ? notFound : best;
    }

private:
    static constexpr int kNone = 2147483647;
    struct Node {
        Aabb box;
        int minIndex = 0;
        int left = -1;
        int right = -1;
        int first = 0;
        int count = 0;
    };

    static bool inside(const Aabb& box, const Vec3& r) {
        for (int i = 0; i < 3; ++i)
            if (r[i] < box.lo[i] - 1e-9 || r[i] > box.hi[i] + 1e-9) return false;
        return true;
    }

    int split(const std::vector<Aabb>& boxes, int first, int count);

    std::vector<Node> nodes_;
    std::vector<int> items_;
};

bool rayHitsBox(const Aabb& box, const Vec3& r, const Vec3& u, double maxDistance);

}
