#pragma once
#include "geometry.hpp"
#include <optional>

namespace castrel {
struct TriangleHit {
    size_t triangle;
    // The distance along the ray, and the weights of the second and third corner.
    float distance, b, c;
};
// Boxes inside boxes around the triangles of a mesh.
class Tree {
    struct Box {
        Vec3 low, high;
        // Two boxes start at `first`, or `count` triangles do.
        uint32_t first, count;
    };
    std::vector<Box> boxes;
    std::vector<uint32_t> order;
    const Geometry* mesh;
    void split(size_t box, std::vector<Vec3>& centers);
    std::array<Vec3, 3> corners(size_t triangle) const;

  public:
    explicit Tree(const Geometry&);
    std::optional<TriangleHit> cast(Vec3 origin, Vec3 direction, float limit) const;
    // Calls `visit` with the corners of each triangle whose box is within the radius, and its number.
    template <class Visit> void around(Vec3 center, float radius, Visit visit) const {
        std::array<uint32_t, 64> stack;
        size_t depth = 0;
        stack[depth++] = 0;
        while (depth) {
            const auto& box = boxes[stack[--depth]];
            const auto away = [](float value, float low, float high) {
                return std::max({low - value, value - high, 0.f});
            };
            const Vec3 gap{away(center.x, box.low.x, box.high.x), away(center.y, box.low.y, box.high.y),
                           away(center.z, box.low.z, box.high.z)};
            if (gap.dot(gap) > radius * radius) continue;
            if (!box.count) {
                stack[depth++] = box.first;
                stack[depth++] = box.first + 1;
                continue;
            }
            for (uint32_t i = box.first; i < box.first + box.count; ++i)
                visit(corners(order[i]), order[i]);
        }
    }
};
// The place on a triangle that is nearest to a point.
Vec3 nearest(const std::array<Vec3, 3>& triangle, Vec3 point);
} // namespace castrel
