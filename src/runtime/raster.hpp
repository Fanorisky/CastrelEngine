#pragma once
#include "rook/castle.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace rook {
// Camera-space triangles face +Z. Clip before perspective division, then
// interpolate reciprocal depth at pixel centers. Both windings are visible.
class Raster {
  public:
    struct Point {
        double x, y, z, u = 0, v = 0;
    };

  private:
    std::vector<float> depth;
    static double edge(Point a, Point b, double x, double y) {
        return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
    }
    void fill(SDL_Surface& surface, Point a, Point b, Point c, uint32_t rgb, const uint8_t* texture,
              int textureWidth, int textureHeight) {
        double area = edge(a, b, c.x, c.y);
        if (std::abs(area) < 1e-8) return;
        if (area < 0) {
            std::swap(b, c);
            area = -area;
        }
        auto clamp = [](double n, int limit) { return int(std::clamp(n, 0.0, double(limit))); };
        int left = clamp(std::min({a.x, b.x, c.x}), surface.w);
        int top = clamp(std::min({a.y, b.y, c.y}), surface.h);
        int right = clamp(std::ceil(std::max({a.x, b.x, c.x})), surface.w);
        int bottom = clamp(std::ceil(std::max({a.y, b.y, c.y})), surface.h);
        auto* pixels = static_cast<uint8_t*>(surface.pixels);
        for (int y = top; y < bottom; ++y) {
            auto* row = pixels + y * surface.pitch;
            for (int x = left; x < right; ++x) {
                double wa = edge(b, c, x + .5, y + .5);
                double wb = edge(c, a, x + .5, y + .5);
                double wc = edge(a, b, x + .5, y + .5);
                if (wa < 0 || wb < 0 || wc < 0) continue;
                float inv = float((wa * a.z + wb * b.z + wc * c.z) / area);
                auto& previous = depth[y * surface.w + x];
                if (inv <= previous) continue;
                previous = inv;
                uint8_t red = uint8_t(rgb >> 16), green = uint8_t(rgb >> 8), blue = uint8_t(rgb),
                        alpha = 255;
                if (texture && textureWidth > 0 && textureHeight > 0) {
                    double z = (wa * a.z + wb * b.z + wc * c.z) / area;
                    double u = (wa * a.u * a.z + wb * b.u * b.z + wc * c.u * c.z) / (area * z);
                    double v = (wa * a.v * a.z + wb * b.v * b.z + wc * c.v * c.z) / (area * z);
                    int tx = std::clamp(int(std::floor(u * textureWidth)), 0, textureWidth - 1);
                    int ty = std::clamp(int(std::floor(v * textureHeight)), 0, textureHeight - 1);
                    auto* texel = texture + (size_t(ty) * textureWidth + tx) * 4;
                    red = uint8_t(unsigned(red) * texel[0] / 255);
                    green = uint8_t(unsigned(green) * texel[1] / 255);
                    blue = uint8_t(unsigned(blue) * texel[2] / 255);
                    alpha = texel[3];
                    if (!alpha) continue;
                }
                row[4 * x] = red;
                row[4 * x + 1] = green;
                row[4 * x + 2] = blue;
                row[4 * x + 3] = alpha;
            }
        }
    }

  public:
    void clear() { std::fill(depth.begin(), depth.end(), 0.f); }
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
        project(surface, input, args[9].f, uint32_t(args[10].i), .05,
                std::numeric_limits<double>::infinity());
    }
    void project(SDL_Surface& surface, const Point (&input)[3], double focal, uint32_t rgb,
                 double near, double far, const uint8_t* texture = nullptr, int textureWidth = 0,
                 int textureHeight = 0) {
        Point clipped[5];
        int count = 0;
        for (int i = 0; i < 3; ++i) {
            Point a = input[i], b = input[(i + 1) % 3];
            if (a.z >= near) clipped[count++] = a;
            if ((a.z >= near) != (b.z >= near)) {
                double t = (near - a.z) / (b.z - a.z);
                clipped[count++] = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, near,
                                    a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
            }
        }
        if (count < 3) return;
        if (std::isfinite(far)) {
            // Clipping a triangle against two parallel planes yields at most five points.
            Point back[5];
            int n = 0;
            for (int i = 0; i < count; ++i) {
                Point a = clipped[i], b = clipped[(i + 1) % count];
                if (a.z <= far) back[n++] = a;
                if ((a.z <= far) != (b.z <= far)) {
                    double t = (far - a.z) / (b.z - a.z);
                    back[n++] = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, far,
                                 a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
                }
            }
            if (n < 3) return;
            std::copy_n(back, n, clipped);
            count = n;
        }
        if (depth.empty()) depth.resize(surface.w * surface.h);
        for (int i = 0; i < count; ++i) {
            auto& q = clipped[i];
            q.x = surface.w * .5 + q.x * focal / q.z;
            q.y = surface.h * .5 - q.y * focal / q.z;
            q.z = 1 / q.z;
        }
        for (int i = 2; i < count; ++i)
            fill(surface, clipped[0], clipped[i - 1], clipped[i], rgb, texture, textureWidth,
                 textureHeight);
    }
};
} // namespace rook
