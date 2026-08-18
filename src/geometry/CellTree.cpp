#include "geometry/CellTree.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace keff {

bool rayHitsBox(const Aabb& box, const Vec3& r, const Vec3& u, double maxDistance) {
    double t0 = 0.0, t1 = maxDistance;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(u[i]) < 1e-300) {
            if (r[i] < box.lo[i] - 1e-9 || r[i] > box.hi[i] + 1e-9) return false;
            continue;
        }
        double a = (box.lo[i] - 1e-9 - r[i]) / u[i];
        double b = (box.hi[i] + 1e-9 - r[i]) / u[i];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        if (t0 > t1) return false;
    }
    return true;
}

void CellTree::build(const std::vector<Aabb>& boxes) {
    nodes_.clear();
    items_.resize(boxes.size());
    std::iota(items_.begin(), items_.end(), 0);
    if (boxes.empty()) return;
    nodes_.reserve(2 * boxes.size());
    split(boxes, 0, static_cast<int>(boxes.size()));
}

int CellTree::split(const std::vector<Aabb>& boxes, int first, int count) {
    const int index = static_cast<int>(nodes_.size());
    nodes_.emplace_back();
    Node node;
    node.minIndex = kNone;
    Aabb centres;
    for (int i = first; i < first + count; ++i) {
        const int item = items_[static_cast<std::size_t>(i)];
        node.box.merge(boxes[static_cast<std::size_t>(item)]);
        centres.expand(boxes[static_cast<std::size_t>(item)].center());
        node.minIndex = std::min(node.minIndex, item);
    }
    if (count <= 2) {
        node.first = first;
        node.count = count;
    } else {
        const Vec3 size = centres.size();
        int axis = 0;
        if (size.y > size[axis]) axis = 1;
        if (size.z > size[axis]) axis = 2;
        const int half = count / 2;
        std::nth_element(items_.begin() + first, items_.begin() + first + half, items_.begin() + first + count, [&](int a, int b) {
            const double ca = boxes[static_cast<std::size_t>(a)].center()[axis];
            const double cb = boxes[static_cast<std::size_t>(b)].center()[axis];
            return ca != cb ? ca < cb : a < b;
        });
        node.left = split(boxes, first, half);
        node.right = split(boxes, first + half, count - half);
    }
    nodes_[static_cast<std::size_t>(index)] = node;
    return index;
}

void CellTree::rayCandidates(const Vec3& r, const Vec3& u, double maxDistance, std::vector<int>& out) const {
    out.clear();
    int stack[64];
    int top = 0;
    stack[top++] = 0;
    while (top > 0) {
        const Node& node = nodes_[static_cast<std::size_t>(stack[--top])];
        if (!rayHitsBox(node.box, r, u, maxDistance)) continue;
        if (node.count > 0) {
            for (int i = node.first; i < node.first + node.count; ++i) out.push_back(items_[static_cast<std::size_t>(i)]);
            continue;
        }
        stack[top++] = node.left;
        stack[top++] = node.right;
    }
    std::sort(out.begin(), out.end());
}

}
