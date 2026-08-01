#pragma once
#include "math.hpp"

namespace castrel {
constexpr int maxCascades = 4, maxLampTiles = 24, lampTilesPerRow = 6;

// Spheres around parts of the view, near ones smaller. `slope` is the size of the view one unit ahead.
inline std::array<Sphere, maxCascades> cascadeSpheres(Vec3 eye, Vec3 forward, float slopeX, float slopeY,
                                                      bool flat, float nearest, float reach, int count) {
    std::array<Sphere, maxCascades> spheres;
    const float start = std::max(nearest, reach * 0.02f);
    float from = nearest;
    for (int i = 0; i < count; ++i) {
        const float part = float(i + 1) / float(count);
        const float even = start + (reach - start) * part, logarithmic = start * std::pow(reach / start, part);
        const float to = i + 1 == count ? reach : even + (logarithmic - even) * 0.7f;
        const float k = slopeX * slopeX + slopeY * slopeY;
        float ahead = (from + to) / 2, radius = std::sqrt(k + (to - from) * (to - from) / 4);
        if (!flat) {
            ahead = std::min(to, (from + to) / 2 * (1 + k));
            radius = std::sqrt(std::max((to - ahead) * (to - ahead) + to * to * k,
                                        (ahead - from) * (ahead - from) + from * from * k));
        }
        spheres[size_t(i)] = {eye + forward * ahead, radius};
        from = to;
    }
    return spheres;
}

// Moves in whole texels, so that edges do not swim. Reaches `depth` units towards the sun and away from it.
inline Matrix cascadeMatrix(Sphere area, Vec3 sun, float depth, int size) {
    const auto turn = Matrix::view({}, sun * -1);
    auto center = turn.point(area.center);
    const float texel = 2 * area.radius / float(size);
    center.x = std::floor(center.x / texel) * texel;
    center.y = std::floor(center.y / texel) * texel;
    const float s = 1 / area.radius, d = 1 / depth;
    const Matrix box{{s, 0, 0, 0, 0, s, 0, 0, 0, 0, d, 0, -center.x * s, -center.y * s, -center.z * d, 1}};
    return box * turn;
}

// The shader uses the same directions, and the border keeps the filter inside of a tile.
inline float lampBorder(int size) {
    return 1 - 4.f / float(size);
}
inline Matrix lampLens(float scale, float radius) {
    const float close = radius * 0.01f, range = radius - close;
    return {{scale, 0, 0, 0, 0, scale, 0, 0, 0, 0, (radius + close) / range, 1, 0, 0, -2 * close * radius / range, 0}};
}
inline Matrix facing(Vec3 eye, Vec3 right, Vec3 up, Vec3 forward) {
    return {{right.x, up.x, forward.x, 0, right.y, up.y, forward.y, 0, right.z, up.z, forward.z, 0,
             -eye.dot(right), -eye.dot(up), -eye.dot(forward), 1}};
}
inline Matrix lampSide(Vec3 eye, int side) {
    const float s = side % 2 ? -1.f : 1.f;
    if (side < 2) return facing(eye, {0, 0, 1}, {0, 1, 0}, {s, 0, 0});
    if (side < 4) return facing(eye, {1, 0, 0}, {0, 0, 1}, {0, s, 0});
    return facing(eye, {1, 0, 0}, {0, 1, 0}, {0, 0, s});
}
inline Matrix lampCone(Vec3 eye, Vec3 forward) {
    const Vec3 up = std::abs(forward.y) > 0.99f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    const auto right = up.cross(forward).unit();
    return facing(eye, right, forward.cross(right), forward);
}
// Wider cones use the six sides of a cube.
constexpr float widestCone = 1.2f;
} // namespace castrel
