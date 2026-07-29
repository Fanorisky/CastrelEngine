#include "collide.hpp"
#include <algorithm>
#include <limits>
#include <numeric>

namespace castrel {
Tree::Tree(const Geometry& geometry) : mesh(&geometry) {
    const size_t count = geometry.indices.size() / 3;
    order.resize(count);
    std::iota(order.begin(), order.end(), 0u);
    std::vector<Vec3> centers;
    centers.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const auto [a, b, c] = corners(i);
        centers.push_back((a + b + c) * (1.f / 3));
    }
    boxes.reserve(count / 2 + 2);
    boxes.push_back({{}, {}, 0, uint32_t(count)});
    // Splitting appends boxes, so this reaches every one.
    for (size_t i = 0; i < boxes.size(); ++i)
        split(i, centers);
}
std::array<Vec3, 3> Tree::corners(size_t triangle) const {
    const auto at = [&](size_t corner) {
        return mesh->vertices[mesh->indices[triangle * 3 + corner]].position;
    };
    return {at(0), at(1), at(2)};
}
void Tree::split(size_t index, std::vector<Vec3>& centers) {
    auto box = boxes[index];
    constexpr float huge = std::numeric_limits<float>::max();
    Vec3 low{huge, huge, huge}, high{-huge, -huge, -huge}, from = low, to = high;
    const auto grow = [](Vec3& least, Vec3& most, Vec3 p) {
        least = {std::min(least.x, p.x), std::min(least.y, p.y), std::min(least.z, p.z)};
        most = {std::max(most.x, p.x), std::max(most.y, p.y), std::max(most.z, p.z)};
    };
    for (uint32_t i = box.first; i < box.first + box.count; ++i) {
        for (const auto& corner : corners(order[i]))
            grow(low, high, corner);
        grow(from, to, centers[order[i]]);
    }
    box.low = low;
    box.high = high;
    if (box.count > 6) {
        const auto size = to - from;
        const auto axis = size.x > size.y && size.x > size.z ? &Vec3::x : size.y > size.z ? &Vec3::y : &Vec3::z;
        const auto start = order.begin() + box.first;
        const uint32_t half = box.count / 2;
        // Halving by count keeps the depth below the stack of a search.
        std::nth_element(start, start + half, start + box.count,
                         [&](uint32_t a, uint32_t b) { return centers[a].*axis < centers[b].*axis; });
        const auto next = uint32_t(boxes.size());
        boxes.push_back({{}, {}, box.first, half});
        boxes.push_back({{}, {}, box.first + half, box.count - half});
        box.first = next;
        box.count = 0;
    }
    boxes[index] = box;
}
std::optional<TriangleHit> Tree::cast(Vec3 origin, Vec3 direction, float limit) const {
    std::optional<TriangleHit> best;
    const Vec3 inverse{1 / direction.x, 1 / direction.y, 1 / direction.z};
    // Where the ray enters a box, or beyond the limit.
    const auto enter = [&](const Box& box) {
        float first = 0, last = limit;
        for (const auto axis : {&Vec3::x, &Vec3::y, &Vec3::z}) {
            if (direction.*axis == 0) {
                if (origin.*axis < box.low.*axis || origin.*axis > box.high.*axis) return std::numeric_limits<float>::infinity();
                continue;
            }
            const float a = (box.low.*axis - origin.*axis) * inverse.*axis,
                        b = (box.high.*axis - origin.*axis) * inverse.*axis;
            first = std::max(first, std::min(a, b));
            last = std::min(last, std::max(a, b));
        }
        return first <= last * 1.00001f ? first : std::numeric_limits<float>::infinity();
    };
    std::array<std::pair<uint32_t, float>, 64> stack;
    size_t depth = 0;
    if (const float start = enter(boxes[0]); start <= limit) stack[depth++] = {0, start};
    while (depth) {
        const auto [index, start] = stack[--depth];
        if (start > limit) continue;
        const auto& box = boxes[index];
        if (!box.count) {
            std::pair<uint32_t, float> a{box.first, enter(boxes[box.first])},
                b{box.first + 1, enter(boxes[box.first + 1])};
            if (a.second < b.second) std::swap(a, b);
            if (a.second <= limit) stack[depth++] = a;
            if (b.second <= limit) stack[depth++] = b;
            continue;
        }
        for (uint32_t i = box.first; i < box.first + box.count; ++i) {
            const auto [a, b, c] = corners(order[i]);
            const auto u = b - a, v = c - a, p = direction.cross(v);
            const float area = u.dot(p);
            if (area == 0) continue;
            const auto t = origin - a;
            const float second = t.dot(p) / area;
            if (!(second >= -1e-6f && second <= 1.000001f)) continue;
            const auto q = t.cross(u);
            const float third = direction.dot(q) / area;
            if (!(third >= -1e-6f && second + third <= 1.000001f)) continue;
            const float distance = v.dot(q) / area;
            if (!(distance >= 0 && distance <= limit)) continue;
            limit = distance;
            best = {order[i], distance, second, third};
        }
    }
    return best;
}
Vec3 nearest(const std::array<Vec3, 3>& triangle, Vec3 p) {
    const auto [a, b, c] = triangle;
    const auto ab = b - a, ac = c - a, ap = p - a;
    const float d1 = ab.dot(ap), d2 = ac.dot(ap);
    if (d1 <= 0 && d2 <= 0) return a;
    const auto bp = p - b;
    const float d3 = ab.dot(bp), d4 = ac.dot(bp);
    if (d3 >= 0 && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    const auto cp = p - c;
    const float d5 = ab.dot(cp), d6 = ac.dot(cp);
    if (d6 >= 0 && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0)
        return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float scale = 1 / (va + vb + vc);
    return a + ab * (vb * scale) + ac * (vc * scale);
}
} // namespace castrel
