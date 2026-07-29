#pragma once
#include "../graphics/model.hpp"
#include "rook/castle.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace rook {
// Camera-space triangles face +Z. Clip before perspective division, then
// interpolate reciprocal depth at pixel centers. Both windings are visible.
class Raster {
  public:
    struct Point {
        double x, y, z, u = 0, v = 0;
    };

    struct SurfaceStyle {
        const castrel::Bitmap* image = nullptr;
        int mode = castrel::Opaque;
        double alpha = 1, cutoff = 0.5;
        bool orthographic = false, wireframe = false;
        double fog = 0;
        castrel::Vec3 haze{};
        castrel::Rules rules{};
    };

  private:
    std::vector<float> depth;
    std::vector<uint8_t> stencil;
    bool stenciled = false;
    static double edge(const Point& a, const Point& b, double x, double y) {
        return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
    }
    static bool exclusive(const Point& a, const Point& b) {
        return a.y < b.y || (a.y == b.y && a.x > b.x);
    }
    static int repeat(double uv, int size) {
        return std::min(int((uv - std::floor(uv)) * size), size - 1);
    }
    bool stamp(size_t at, const castrel::Rules& rules) {
        if (stencil.size() != depth.size()) stencil.assign(depth.size(), 0);
        stenciled = true;
        auto& value = stencil[at];
        if (!castrel::compared(rules.stencilTest, rules.stencilValue, int(value))) return false;
        switch (rules.stencilPass) {
        case 1: value = uint8_t(rules.stencilValue); break;
        case 2: value += value < 255; break;
        case 3: value -= value > 0; break;
        case 4: value = uint8_t(~value); break;
        case 5: value = 0; break;
        default: break;
        }
        return true;
    }
    // Keep the flat, camera-space path free of texture and blending work.
    template <bool styled>
    void fill(SDL_Surface& surface, Point a, Point b, Point c, uint32_t rgb,
              const SurfaceStyle& style) {
        double area = edge(a, b, c.x, c.y);
        if (std::abs(area) < 1e-8) return;
        if (area < 0) {
            std::swap(b, c);
            area = -area;
        }
        auto clamp = [](double n, int limit) { return int(std::clamp(n, 0.0, double(limit))); };
        // Only centers inside the closed bounding box can cover a pixel.
        int left = clamp(std::ceil(std::min({a.x, b.x, c.x}) - .5), surface.w);
        int top = clamp(std::ceil(std::min({a.y, b.y, c.y}) - .5), surface.h);
        int right = clamp(std::max({a.x, b.x, c.x}) + .5, surface.w);
        int bottom = clamp(std::max({a.y, b.y, c.y}) + .5, surface.h);
        if (left >= right || top >= bottom) return;
        double da = 0, db = 0, dc = 0;
        if constexpr (styled) {
            if (style.wireframe) {
                da = std::hypot(b.x - c.x, b.y - c.y);
                db = std::hypot(a.x - c.x, a.y - c.y);
                dc = std::hypot(a.x - b.x, a.y - b.y);
            }
        }
        auto* pixels = static_cast<uint8_t*>(surface.pixels);
        for (int y = top; y < bottom; ++y) {
            auto* row = pixels + y * surface.pitch;
            auto* z = depth.data() + y * surface.w;
            // Evaluate the constant part of each edge once per scanline.
            // Avoid incremental updates that accumulate error along shared edges.
            double ay = (c.x - b.x) * (y + .5 - b.y);
            double by = (a.x - c.x) * (y + .5 - c.y);
            double cy = (b.x - a.x) * (y + .5 - a.y);
            for (int x = left; x < right; ++x) {
                double wa = ay - (c.y - b.y) * (x + .5 - b.x);
                if (wa < 0) continue;
                double wb = by - (a.y - c.y) * (x + .5 - c.x);
                if (wb < 0) continue;
                double wc = cy - (b.y - a.y) * (x + .5 - a.x);
                if (wc < 0) continue;
                float inv = float((wa * a.z + wb * b.z + wc * c.z) / area);
                auto& previous = z[x];
                if constexpr (styled) {
                    // The stored values grow toward the camera.
                    if (const int test = style.rules.depthTest;
                        test ? !castrel::compared(test, -inv, -previous) : inv <= previous)
                        continue;
                } else if (inv <= previous) {
                    continue;
                }
                auto* out = row + 4 * x;
                [[maybe_unused]] const float z0 = previous;
                if constexpr (!styled) {
                    previous = inv;
                    out[0] = uint8_t(rgb >> 16);
                    out[1] = uint8_t(rgb >> 8);
                    out[2] = uint8_t(rgb);
                    out[3] = 255;
                } else {
                    if (style.wireframe && wa > da && wb > db && wc > dc) continue;
                    // Adjacent translucent triangles must not blend twice along their shared edge.
                    if (style.mode == castrel::Blend &&
                        ((wa == 0 && exclusive(b, c)) || (wb == 0 && exclusive(c, a)) ||
                         (wc == 0 && exclusive(a, b))))
                        continue;
                    double alpha = style.alpha;
                    const uint8_t* texel = nullptr;
                    if (auto* image = style.image) {
                        double u, v;
                        if (style.orthographic) {
                            u = (wa * a.u + wb * b.u + wc * c.u) / area;
                            v = (wa * a.v + wb * b.v + wc * c.v) / area;
                        } else {
                            double sum = wa * a.z + wb * b.z + wc * c.z;
                            u = (wa * a.u * a.z + wb * b.u * b.z + wc * c.u * c.z) / sum;
                            v = (wa * a.v * a.z + wb * b.v * b.z + wc * c.v * c.z) / sum;
                        }
                        auto x = repeat(u, image->width), y = repeat(v, image->height);
                        texel = image->pixels.data() + (size_t(y) * image->width + x) * 4;
                        alpha *= texel[3] / 255.;
                    }
                    if (style.mode == castrel::Mask && alpha < style.cutoff) continue;
                    if (style.mode != castrel::Blend) {
                        previous = inv;
                        alpha = 1;
                    }
                    if (!style.rules.depthWrite) previous = z0;
                    if (style.rules.stencilTest && !stamp(size_t(y) * size_t(surface.w) + size_t(x), style.rules)) {
                        previous = z0;
                        continue;
                    }
                    if (!style.rules.paint) continue;
                    const float haze[]{style.haze.x, style.haze.y, style.haze.z};
                    for (int i = 0; i < 3; ++i) {
                        double src = uint8_t(rgb >> (16 - i * 8));
                        if (texel) src *= texel[i] / 255.;
                        src += (haze[i] * 255 - src) * style.fog;
                        out[i] =
                            uint8_t(std::clamp(out[i] + (src - out[i]) * alpha + 0.5, 0., 255.));
                    }
                    out[3] = 255;
                }
            }
        }
    }

  public:
    void clear() {
        std::fill(depth.begin(), depth.end(), 0.f);
        if (std::exchange(stenciled, false)) std::fill(stencil.begin(), stencil.end(), uint8_t(0));
    }
    static void validate(const CvValue* args) {
        for (int i = 0; i < 10; ++i)
            if (!(std::abs(args[i].f) <= 1e6))
                throw std::runtime_error("invalid triangle coordinate");
        if (args[9].f <= 0) throw std::runtime_error("focal length must be positive");
    }
    void draw(SDL_Surface& surface, const CvValue* args) {
        validate(args);
        Point input[3];
        for (int i = 0; i < 3; ++i)
            input[i] = {args[3 * i].f, args[3 * i + 1].f, args[3 * i + 2].f};
        project<false>(surface, input, args[9].f, uint32_t(args[10].i), .05,
                       std::numeric_limits<double>::infinity(), {});
    }
    template <bool styled = true>
    void project(SDL_Surface& surface, const Point (&input)[3], double focal, uint32_t rgb,
                 double nearPlane, double farPlane, const SurfaceStyle& style) {
        Point clipped[5];
        int count = 0;
        for (int i = 0; i < 3; ++i) {
            Point a = input[i], b = input[(i + 1) % 3];
            if (a.z >= nearPlane) clipped[count++] = a;
            if ((a.z >= nearPlane) != (b.z >= nearPlane)) {
                double t = (nearPlane - a.z) / (b.z - a.z);
                clipped[count++] = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, nearPlane,
                                    a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
            }
        }
        if (count < 3) return;
        if (std::isfinite(farPlane)) {
            // Clipping a triangle against two parallel planes yields at most five points.
            Point back[5];
            int n = 0;
            for (int i = 0; i < count; ++i) {
                Point a = clipped[i], b = clipped[(i + 1) % count];
                if (a.z <= farPlane) back[n++] = a;
                if ((a.z <= farPlane) != (b.z <= farPlane)) {
                    double t = (farPlane - a.z) / (b.z - a.z);
                    back[n++] = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, farPlane,
                                 a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
                }
            }
            if (n < 3) return;
            std::copy_n(back, n, clipped);
            count = n;
        }
        if (depth.size() != size_t(surface.w) * surface.h)
            depth.assign(size_t(surface.w) * surface.h, 0.f);
        for (int i = 0; i < count; ++i) {
            auto& q = clipped[i];
            if constexpr (styled) {
                if (style.orthographic) {
                    q.x = surface.w * .5 + q.x * focal;
                    q.y = surface.h * .5 - q.y * focal;
                    q.z = (farPlane - q.z) / (farPlane - nearPlane);
                    continue;
                }
            }
            q.x = surface.w * .5 + q.x * focal / q.z;
            q.y = surface.h * .5 - q.y * focal / q.z;
            q.z = 1 / q.z;
        }
        for (int i = 2; i < count; ++i)
            fill<styled>(surface, clipped[0], clipped[i - 1], clipped[i], rgb, style);
    }
};
} // namespace rook
