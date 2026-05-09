#include "canvas.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace castrel {
namespace {
void check(bool ok) {
    if (!ok) throw std::runtime_error(std::string("SDL canvas: ") + SDL_GetError());
}
double area(Point2 a, Point2 b, Point2 c) {
    return (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
}
float coordinate(double value) {
    if (!(std::abs(value) <= 1e7)) throw std::runtime_error("canvas coordinate outside range");
    return float(value);
}
} // namespace

Point2 Affine::apply(Point2 p) const {
    return {a * p.x + c * p.y + x, b * p.x + d * p.y + y};
}
Affine Affine::compose(Affine l) const {
    auto origin = apply({l.x, l.y});
    return {a * l.a + c * l.b, b * l.a + d * l.b, a * l.c + c * l.d,
            b * l.c + d * l.d, origin.x,          origin.y};
}

void Canvas::open(Device* device, SDL_Renderer* software, int w, int h) {
    gpu = device;
    renderer = software;
    width = w;
    height = h;
}

SoftwareTexture Canvas::createTexture(SDL_Renderer* software, const Sprite& sprite) const {
    const int w = sprite.width, h = sprite.height;
    SoftwareTexture texture{
        SDL_CreateTexture(software, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h),
        SDL_DestroyTexture};
    check(texture && SDL_UpdateTexture(texture.get(), nullptr, sprite.pixels.data(), w * 4));
    check(SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_BLEND));
    return texture;
}

void Canvas::resize(SDL_Renderer* software, int w, int h) {
    std::vector<SoftwareTexture> textures;
    if (!gpu)
        for (auto& sprite : images)
            textures.push_back(sprite.width ? createTexture(software, sprite)
                                            : SoftwareTexture{nullptr, SDL_DestroyTexture});
    for (size_t i = 0; i < textures.size(); ++i)
        images[i].texture = std::move(textures[i]);
    open(gpu, software, w, h);
}

const Sprite& Canvas::image(int64_t handle) const {
    if (handle <= 0 || uint64_t(handle) > images.size() || !images[handle - 1].width)
        throw std::runtime_error("invalid texture handle");
    return images[handle - 1];
}

void Canvas::restore() {
    for (size_t i = 0; i < images.size(); ++i)
        if (images[i].width)
            gpu->restore(int64_t(i + 1), images[i].width, images[i].height,
                         images[i].pixels.data());
}

int64_t Canvas::upload(Bitmap bitmap, int64_t replace) {
    if (replace) image(replace);
    Sprite sprite;
    auto w = bitmap.width, h = bitmap.height;
    if (w <= 0 || w > 8192 || h <= 0 || h > 8192 || bitmap.pixels.size() != size_t(w) * h * 4)
        throw std::runtime_error("invalid texture dimensions");
    if (gpu) {
        gpu->activate();
        gpu->upload(w, h, bitmap.pixels.data(), replace);
        if (gpu->recoverable) sprite.pixels = std::move(bitmap.pixels);
        sprite.width = w;
        sprite.height = h;
    } else {
        static_cast<Bitmap&>(sprite) = std::move(bitmap);
        sprite.texture = createTexture(renderer, sprite);
        ++uploads;
        uploadBytes += sprite.pixels.size();
    }
    if (replace) {
        images[replace - 1] = std::move(sprite);
        return replace;
    }
    images.push_back(std::move(sprite));
    return int64_t(images.size());
}

void Canvas::update(int64_t handle, const Bitmap& bitmap, SDL_Rect area) {
    const auto& dest = image(handle);
    if (bitmap.width != dest.width || bitmap.height != dest.height ||
        bitmap.pixels.size() != size_t(dest.width) * dest.height * 4 || area.x < 0 || area.y < 0 ||
        area.w <= 0 || area.h <= 0 || area.x > dest.width - area.w || area.y > dest.height - area.h)
        throw std::runtime_error("invalid texture update region");
    int pitch = dest.width * 4;
    int offset = area.y * pitch + area.x * 4;
    auto* data = bitmap.pixels.data() + offset;
    if (gpu) {
        gpu->activate();
        gpu->update(handle, area, data, dest.width);
        if (!gpu->recoverable) return;
    } else {
        check(SDL_UpdateTexture(dest.texture.get(), &area, data, pitch));
        ++uploads;
        uploadBytes += uint64_t(area.w) * area.h * 4;
    }
    auto* pixels = images[handle - 1].pixels.data() + offset;
    for (int row = 0; row < area.h; ++row)
        std::copy_n(data + row * pitch, area.w * 4, pixels + row * pitch);
}

void Canvas::release(int64_t handle) {
    image(handle);
    if (gpu) {
        gpu->activate();
        gpu->release(handle);
    }
    images[handle - 1] = {};
}

void Canvas::push(Affine local) {
    if (stack.size() >= 256) throw std::runtime_error("canvas state stack overflow");
    stack.push_back(state);
    state.transform = state.transform.compose(local);
}
void Canvas::pop() {
    if (stack.empty()) throw std::runtime_error("unbalanced canvas pop");
    state = stack.back();
    stack.pop_back();
}
void Canvas::clip(double x, double y, double w, double h) {
    // Clip bounds are in logical screen pixels, independent of the current camera.
    SDL_Rect next{int(coordinate(x)), int(coordinate(y)), int(coordinate(w)), int(coordinate(h))};
    SDL_Rect parent = state.clip.w >= 0 ? state.clip : SDL_Rect{0, 0, width, height};
    if (!SDL_GetRectIntersection(&parent, &next, &state.clip)) state.clip = {0, 0, 0, 0};
}
void Canvas::blend(int64_t mode) {
    if (mode < 1 || mode > 4) throw std::runtime_error("invalid blend mode");
    state.blend = int(mode);
}
void Canvas::opacity(double alpha) {
    state.opacity = std::clamp(alpha, 0., 1.);
}

SDL_Vertex Canvas::vertex(Point2 point, SDL_FColor color, float u, float v) const {
    auto p = state.transform.apply(point);
    return {{coordinate(p.x - cameraX), coordinate(p.y - cameraY)}, color, {u, v}};
}
SDL_FColor Canvas::tint(uint32_t rgb, double alpha) const {
    return {float((rgb >> 16) & 255) / 255.f, float((rgb >> 8) & 255) / 255.f,
            float(rgb & 255) / 255.f, float(state.opacity * std::clamp(alpha, 0., 1.))};
}
void Canvas::triangles(std::span<const SDL_Vertex> vertices, int64_t handle) {
    if (vertices.empty() || !state.clip.w || !state.clip.h) return;
    ++calls;
    triangleCount += vertices.size() / 3;
    if (gpu) {
        gpu->activate();
        gpu->geometry(vertices, handle, state.blend, state.clip, state.shader);
        return;
    }
    static constexpr SDL_BlendMode modes[] = {SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND,
                                              SDL_BLENDMODE_ADD, SDL_BLENDMODE_MUL,
                                              SDL_BLENDMODE_NONE};
    auto* texture = handle ? image(handle).texture.get() : nullptr;
    if (state.clip.w >= 0) check(SDL_SetRenderClipRect(renderer, &state.clip));
    if (texture)
        check(SDL_SetTextureBlendMode(texture, modes[state.blend]));
    else
        check(SDL_SetRenderDrawBlendMode(renderer, modes[state.blend]));
    check(SDL_RenderGeometry(renderer, texture, vertices.data(), int(vertices.size()), nullptr, 0));
    if (texture)
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    else
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    if (state.clip.w >= 0) SDL_SetRenderClipRect(renderer, nullptr);
}

void Canvas::solidQuad(Point2 a, Point2 b, Point2 c, Point2 d, SDL_FColor ink) {
    auto v = vertex(a, ink), w = vertex(c, ink);
    triangles(std::array{v, vertex(b, ink), w, v, w, vertex(d, ink)});
}

void Canvas::rect(double x, double y, double w, double h, double r, uint32_t rgb, double alpha) {
    if (w <= 0 || h <= 0) return;
    auto ink = tint(rgb, alpha);
    r = std::clamp(r, 0., 0.5 * std::min(w, h));
    if (!r) return solidQuad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, ink);
    std::array<Point2, 4> corners{
        {{x + w - r, y + r}, {x + w - r, y + h - r}, {x + r, y + h - r}, {x + r, y + r}}};
    auto center = vertex({x + w / 2, y + h / 2}, ink);
    auto first = vertex({x + w - r, y}, ink);
    auto previous = first;
    int segments = int(std::clamp(std::ceil(std::sqrt(r) * 1.5), 3., 32.));
    buffer.clear();
    for (int corner = 0; corner < 4; ++corner) {
        auto p = corners[corner];
        for (int i = corner ? 0 : 1; i <= segments; ++i) {
            double angle = (corner - 1 + double(i) / segments) * std::numbers::pi / 2;
            auto point = vertex({p.x + std::cos(angle) * r, p.y + std::sin(angle) * r}, ink);
            buffer.insert(buffer.end(), {center, previous, point});
            previous = point;
        }
    }
    buffer.insert(buffer.end(), {center, previous, first});
    triangles(buffer);
}
void Canvas::segment(Point2 a, Point2 b, double thickness, uint32_t rgb, double alpha) {
    double dx = b.x - a.x, dy = b.y - a.y, length = std::hypot(dx, dy);
    if (!length || thickness <= 0) return;
    double nx = -dy * thickness / (length * 2), ny = dx * thickness / (length * 2);
    solidQuad({a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny},
              {a.x - nx, a.y - ny}, tint(rgb, alpha));
}

void Canvas::tiles(const TileGrid& grid, double x, double y) {
    if (!state.clip.w || !state.clip.h) return;
    const auto origin = vertex({x, y}, {}).position;
    const auto& t = state.transform;
    // Match the eight-bit alpha of other canvas colors.
    const float alpha = std::round(float(state.opacity) * 255) / 255;
    gpu->activate();
    gpu->tiles(grid, {origin.x, origin.y, float(t.a), float(t.b), float(t.c), float(t.d)}, alpha,
               state.blend, state.clip);
}

void Canvas::many(int64_t shader, int64_t handle, int count, double w, double h, uint32_t rgb,
                  double alpha) {
    if (handle) image(handle);
    if (!gpu || !count || w <= 0 || h <= 0 || !state.clip.w || !state.clip.h) return;
    const auto origin = vertex({}, {}).position;
    const auto& t = state.transform;
    const auto color = tint(rgb, alpha);
    auto byte = [](float c) { return uint8_t(std::lround(c * 255)); };
    gpu->activate();
    gpu->many(shader, handle, count, float(w), float(h),
              {byte(color.r), byte(color.g), byte(color.b), byte(color.a)},
              {origin.x, origin.y, float(t.a), float(t.b), float(t.c), float(t.d)}, state.blend,
              state.clip);
}

void Canvas::polygon(std::span<const Point2> points, uint32_t rgb, double alpha) {
    if (points.size() < 3 || points.size() > 1024)
        throw std::runtime_error("expected 3..1024 polygon points");
    std::vector<size_t> ring(points.size());
    std::iota(ring.begin(), ring.end(), 0);
    double winding = 0;
    for (size_t i = 0; i < points.size(); ++i)
        winding += area({}, points[i], points[(i + 1) % points.size()]);
    if (winding < 0) std::reverse(ring.begin(), ring.end());
    auto ink = tint(rgb, alpha);
    buffer.clear();
    // Ear clipping handles concave polygons without overlapping translucent triangles.
    while (ring.size() >= 3) {
        size_t n = ring.size();
        for (size_t i = 0; i < n; ++i) {
            auto a = points[ring[(i + n - 1) % n]], b = points[ring[i]],
                 c = points[ring[(i + 1) % n]];
            if (area(a, b, c) <= 0) continue;
            bool empty = true;
            for (size_t j = 2; j < n - 1; ++j) {
                auto p = points[ring[(i + j) % n]];
                if (area(a, b, p) >= 0 && area(b, c, p) >= 0 && area(c, a, p) >= 0) {
                    empty = false;
                    break;
                }
            }
            if (!empty) continue;
            buffer.insert(buffer.end(), {vertex(a, ink), vertex(b, ink), vertex(c, ink)});
            ring.erase(ring.begin() + i);
            break;
        }
        if (ring.size() == n) throw std::runtime_error("degenerate or intersecting polygon");
    }
    triangles(buffer);
}
void Canvas::sprite(int64_t handle, SDL_Rect src, double x, double y, double w, double h,
                    double rotation, double px, double py, bool flipX, bool flipY, uint32_t rgb,
                    double alpha) {
    auto& bitmap = image(handle);
    if (src.x < 0 || src.y < 0 || src.w <= 0 || src.h <= 0 || src.x > bitmap.width - src.w ||
        src.y > bitmap.height - src.h)
        throw std::runtime_error("sprite outside texture");
    if (w <= 0 || h <= 0) return;
    auto ink = tint(rgb, alpha);
    float u0 = float(src.x) / bitmap.width, u1 = float(src.x + src.w) / bitmap.width;
    float v0 = float(src.y) / bitmap.height, v1 = float(src.y + src.h) / bitmap.height;
    if (flipX) std::swap(u0, u1);
    if (flipY) std::swap(v0, v1);
    const double c = std::cos(rotation), s = std::sin(rotation);
    auto point = [&](double dx, double dy, float u, float v) {
        dx -= px * w;
        dy -= py * h;
        return vertex({x + c * dx - s * dy, y + s * dx + c * dy}, ink, u, v);
    };
    auto a = point(0, 0, u0, v0), b = point(w, 0, u1, v0), d = point(w, h, u1, v1),
         e = point(0, h, u0, v1);
    triangles(std::array{a, b, d, a, d, e}, handle);
}
} // namespace castrel
