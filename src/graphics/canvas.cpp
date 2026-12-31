#include "canvas.hpp"
#include "math.hpp"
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
    {
        LostNames names;
        layers.reset();
    }
    for (size_t i = 0; i < images.size(); ++i)
        if (images[i].width)
            gpu->compressed(int64_t(i + 1))
                ? gpu->repeat(int64_t(i + 1))
                : gpu->restore(int64_t(i + 1), images[i].width, images[i].height, images[i].pixels.data());
    for (const auto& known : gradients)
        gpu->smooth(known.image);
    for (const auto handle : filtered)
        gpu->smooth(handle);
}
void Canvas::smooth(int64_t handle) {
    if (!gpu) return;
    filtered.push_back(handle);
    gpu->smooth(handle);
}

int64_t Canvas::memory() const {
    if (gpu) return int64_t(gpu->memory());
    size_t bytes = 0;
    for (const auto& sprite : images)
        bytes += sprite.pixels.size();
    return int64_t(bytes);
}
void Canvas::steps(int64_t bytes) {
    if (bytes < 0) throw std::runtime_error("a frame loads 0 or more bytes of textures");
    if (gpu) gpu->hurry(uint64_t(bytes));
}
void Canvas::limit(int64_t side) {
    if (side < 0 || side > 8192) throw std::runtime_error("the limit for the side of textures is from 0 to 8192");
    if (gpu) gpu->limit(int(side));
}

int64_t Canvas::upload(Bitmap bitmap, int64_t replace) {
    if (replace) image(replace);
    settle();
    Sprite sprite;
    sprite.light = bitmap.light;
    auto w = bitmap.width, h = bitmap.height;
    if (gpu && bitmap.packed) {
        gpu->activate();
        gpu->upload(std::move(bitmap.packed), replace, bitmap.deep);
        sprite.width = w;
        sprite.height = h;
        if (replace) return images[size_t(replace - 1)] = std::move(sprite), replace;
        images.push_back(std::move(sprite));
        return int64_t(images.size());
    }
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

int64_t Canvas::stream(int64_t handle, int width, int height, const uint8_t* rgba) {
    if (!handle || image(handle).width != width || image(handle).height != height ||
        (gpu && (gpu->recoverable || gpu->isPreview(handle)))) {
        Bitmap bitmap;
        bitmap.width = width;
        bitmap.height = height;
        bitmap.pixels.assign(rgba, rgba + size_t(width) * size_t(height) * 4);
        return upload(std::move(bitmap), handle);
    }
    settle();
    const SDL_Rect all{0, 0, width, height};
    if (gpu) {
        gpu->activate();
        gpu->update(handle, all, rgba, width);
        return handle;
    }
    auto& dest = images[size_t(handle - 1)];
    check(SDL_UpdateTexture(dest.texture.get(), &all, rgba, width * 4));
    std::copy_n(rgba, dest.pixels.size(), dest.pixels.begin());
    ++uploads;
    uploadBytes += dest.pixels.size();
    return handle;
}

void Canvas::update(int64_t handle, const Bitmap& bitmap, SDL_Rect area) {
    const auto& dest = image(handle);
    if (bitmap.width != dest.width || bitmap.height != dest.height ||
        bitmap.pixels.size() != size_t(dest.width) * dest.height * 4 || area.x < 0 || area.y < 0 ||
        area.w <= 0 || area.h <= 0 || area.x > dest.width - area.w || area.y > dest.height - area.h)
        throw std::runtime_error("invalid texture update region");
    settle();
    int pitch = dest.width * 4;
    int offset = area.y * pitch + area.x * 4;
    auto* data = bitmap.pixels.data() + offset;
    if (gpu) {
        gpu->activate();
        if (gpu->recoverable && gpu->compressed(handle))
            images[size_t(handle - 1)].pixels = gpu->read(handle, dest.width, dest.height);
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
    settle();
    if (gpu) {
        gpu->activate();
        gpu->release(handle);
    }
    std::erase(filtered, handle);
    images[handle - 1] = {};
}

void Canvas::push(Affine local) {
    if (stack.size() >= 256) throw std::runtime_error("canvas state stack overflow");
    stack.push_back(state);
    state.transform = state.transform.compose(local);
}
void Canvas::pop() {
    if (stack.empty()) throw std::runtime_error("unbalanced canvas pop");
    while (!groups.empty() && groups.back().depth == stack.size())
        finishGroup();
    state = stack.back();
    stack.pop_back();
}
void Canvas::group(std::span<const double> filters) {
    if (stack.empty()) throw std::runtime_error("a filter needs a push before it");
    const auto records = filter::parse(filters);
    for (const auto& r : records)
        if (r.kind == filter::Displace || r.kind == filter::Picture) image(int64_t(r.values[0]));
    Group next;
    next.depth = stack.size();
    next.outer = state;
    next.filters.assign(filters.begin(), filters.end());
    if (gpu) {
        gpu->activate();
        next.waits = !records.empty() && records.size() <= size_t(Tone::most) &&
                     std::ranges::all_of(records, [](const auto& r) { return r.kind == filter::Colors; });
        if (!next.waits) {
            settle();
            if (!layers) layers = std::make_unique<Layers>(*gpu);
            layers->begin();
        }
    } else {
        next.below = SDL_GetRenderTarget(renderer);
        next.texture.reset(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_TARGET, width, height));
        check(next.texture && SDL_SetRenderTarget(renderer, next.texture.get()));
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        check(SDL_RenderClear(renderer));
    }
    groups.push_back(std::move(next));
    // The group gets these as a whole.
    state.opacity = 1;
    state.blend = 1;
}
void Canvas::settle() {
    for (auto& g : groups) {
        if (!std::exchange(g.waits, false)) continue;
        gpu->activate();
        if (!layers) layers = std::make_unique<Layers>(*gpu);
        layers->begin();
        if (g.held) gpu->quad(g.held->quad, g.held->image, 1, g.held->clip);
        g.held.reset();
    }
}
Canvas::Surface Canvas::read(const SDL_Rect& area) const {
    Surface raw{SDL_RenderReadPixels(renderer, &area), SDL_DestroySurface};
    check(raw != nullptr);
    Surface result{SDL_ConvertSurface(raw.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface};
    check(result != nullptr);
    return result;
}
void Canvas::finishGroup() {
    auto group = std::move(groups.back());
    groups.pop_back();
    const auto records = filter::parse(group.filters);
    const State outer = group.outer, own = state;
    if (group.waits) {
        if (!group.held) return;
        Tone tone{int(records.size()), float(outer.opacity)};
        for (size_t i = 0; i < records.size(); ++i) {
            const auto& v = records[i].values;
            for (size_t row = 0; row < 4; ++row) {
                for (size_t column = 0; column < 4; ++column)
                    tone.turns[i][column * 4 + row] = float(v[row * 5 + column]);
                tone.moves[i][row] = float(v[row * 5 + 4]);
            }
        }
        const auto& [quad, picture, clip] = *group.held;
        if (!groups.empty()) {
            settle();
            for (const auto& p : quad.corners)
                touch(p.x, p.y);
        }
        return gpu->quad(quad, picture, outer.blend, clip, 0, &tone);
    }
    // Masks are part of the picture that filters work on, without a clip or a color.
    const auto shape = [&](const filter::Record& r) {
        state = {};
        state.transform = outer.transform;
        if (r.kind == filter::Path) return path(r.values, 0, 0xffffff, 1, {});
        const auto& v = r.values;
        const auto& picture = image(int64_t(v[0]));
        sprite(int64_t(v[0]), {0, 0, picture.width, picture.height}, v[1], v[2], v[3], v[4], 0, 0, 0,
               false, false, 0xffffff, 1);
    };
    double grown = 0;
    if (!gpu)
        for (const auto& r : records)
            grown += filter::reach(r);
    SDL_Rect area{};
    if (group.right >= group.left) {
        const auto bound = [](double v, int limit) { return int(std::clamp(v, 0., double(limit))); };
        area.x = bound(std::floor(group.left - grown), width);
        area.y = bound(std::floor(group.top - grown), height);
        area.w = bound(std::ceil(group.right + grown), width) - area.x;
        area.h = bound(std::ceil(group.bottom + grown), height) - area.y;
    }
    if (gpu) {
        gpu->activate();
        // The masks of a group do not count for the one around it.
        auto around = std::exchange(groups, {});
        layers->end(records, area, outer.clip, outer.blend, float(outer.opacity), shape);
        groups = std::move(around);
    } else {
        if (area.w > 0 && area.h > 0) {
            filter::Pixels picture{area, std::vector<float>(size_t(area.w) * size_t(area.h) * 4)};
            const auto take = [&](const SDL_Rect& from, auto&& put) {
                const auto surface = read(from);
                for (int y = 0; y < from.h; ++y) {
                    const auto* in = static_cast<const uint8_t*>(surface->pixels) + y * surface->pitch;
                    for (int x = 0; x < from.w * 4; ++x)
                        put(size_t(y) * size_t(from.w) * 4 + size_t(x), float(in[x]) / 255);
                }
            };
            take(area, [&](size_t i, float v) { picture.data[i] = v; });
            const auto mask = [&](const filter::Record& r, const SDL_Rect& from) {
                SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
                check(SDL_RenderClear(renderer));
                shape(r);
                std::vector<float> result(size_t(from.w) * size_t(from.h));
                take(from, [&](size_t i, float v) {
                    if (i % 4 == 3) result[i / 4] = v;
                });
                return result;
            };
            const auto source = [&](int64_t handle) {
                const auto& map = image(handle);
                return filter::Source{map.width, map.height, map.pixels.data()};
            };
            // Shapes of the masks must not reach a group that is still open.
            auto around = std::exchange(groups, {});
            filter::apply(picture, records, source, mask);
            groups = std::move(around);
            check(SDL_SetRenderTarget(renderer, group.below));
            blendGroup(picture, outer);
        } else {
            check(SDL_SetRenderTarget(renderer, group.below));
        }
    }
    if (!groups.empty() && area.w > 0 && area.h > 0) {
        double reach = 0;
        if (gpu)
            for (const auto& r : records)
                reach += filter::reach(r);
        touch(area.x - reach, area.y - reach);
        touch(area.x + area.w + reach, area.y + area.h + reach);
    }
    state = own;
}
void Canvas::blendGroup(filter::Pixels& picture, const State& outer) {
    SDL_Rect area = picture.area;
    if (outer.clip.w >= 0 && !SDL_GetRectIntersection(&picture.area, &outer.clip, &area)) return;
    const auto byte = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.f, 1.f) * 255)); };
    const auto below = read(area);
    for (int y = 0; y < area.h; ++y) {
        auto* out = static_cast<uint8_t*>(below->pixels) + y * below->pitch;
        for (int x = 0; x < area.w; ++x, out += 4) {
            const auto* in = &picture.data[(size_t(area.y - picture.area.y + y) * size_t(picture.area.w) +
                                            size_t(area.x - picture.area.x + x)) * 4];
            const float a = in[3] * float(outer.opacity);
            if (outer.blend == 1) {
                // Pictures of groups keep their colors multiplied, as the canvas does.
                for (size_t c = 0; c < 4; ++c)
                    out[c] = byte(in[c] * float(outer.opacity) + float(out[c]) / 255 * (1 - a));
            } else if (a > 0) {
                for (size_t c = 0; c < 3; ++c)
                    out[c] = blended(outer.blend, out[c], byte(in[c] / in[3]), byte(a));
            }
        }
    }
    SoftwareTexture mixed{SDL_CreateTextureFromSurface(renderer, below.get()), SDL_DestroyTexture};
    const SDL_FRect to{float(area.x), float(area.y), float(area.w), float(area.h)};
    check(mixed && SDL_SetTextureBlendMode(mixed.get(), SDL_BLENDMODE_NONE) &&
          SDL_RenderTexture(renderer, mixed.get(), nullptr, &to));
    check(SDL_FlushRenderer(renderer));
}
void Canvas::view(double x, double y, double zoom) {
    push({zoom, 0, 0, zoom, x, y});
    state.view = state.transform;
}
void Canvas::clip(double x, double y, double w, double h) {
    // Clip bounds are in logical screen pixels, independent of the current camera.
    SDL_Rect next;
    if (state.view) {
        const auto from = state.view->apply({x, y}), to = state.view->apply({x + w, y + h});
        next.x = int(std::floor(coordinate(from.x - cameraX) + 0.01f));
        next.y = int(std::floor(coordinate(from.y - cameraY) + 0.01f));
        next.w = int(std::ceil(coordinate(to.x - cameraX) - 0.01f)) - next.x;
        next.h = int(std::ceil(coordinate(to.y - cameraY) - 0.01f)) - next.y;
    } else {
        next = {int(coordinate(x)), int(coordinate(y)), int(coordinate(w)), int(coordinate(h))};
    }
    SDL_Rect parent = state.clip.w >= 0 ? state.clip : SDL_Rect{0, 0, width, height};
    if (!SDL_GetRectIntersection(&parent, &next, &state.clip)) state.clip = {0, 0, 0, 0};
}
void Canvas::inherit(double alpha, uint32_t rgb, int64_t mode) {
    if (mode) blend(mode);
    state.opacity *= std::clamp(alpha, 0., 1.);
    state.color = dye(rgb);
}
uint32_t Canvas::dye(uint32_t rgb) const {
    if (state.color == 0xffffff) return rgb & 0xffffff;
    uint32_t result = 0;
    for (int shift = 0; shift < 24; shift += 8)
        result |= (((rgb >> shift) & 255) * ((state.color >> shift) & 255) + 127) / 255 << shift;
    return result;
}
void Canvas::blend(int64_t mode) {
    if (mode < 1 || mode > 9) throw std::runtime_error("invalid blend mode");
    state.blend = int(mode);
}
void Canvas::opacity(double alpha) {
    state.opacity = std::clamp(alpha, 0., 1.);
}

// SDL 3.4 always blends a rectangle of one color with its alpha, so make the colors differ.
std::span<const SDL_Vertex> Canvas::varied(std::span<const SDL_Vertex> vertices) {
    softened.assign(vertices.begin(), vertices.end());
    for (size_t i = 5; i < softened.size(); i += 6)
        softened[i].color.a += softened[i].color.a > 0.5f ? -1e-6f : 1e-6f;
    return softened;
}
SDL_Vertex Canvas::vertex(Point2 point, SDL_FColor color, float u, float v) const {
    auto p = state.transform.apply(point);
    return {{coordinate(p.x - cameraX), coordinate(p.y - cameraY)}, color, {u, v}};
}
SDL_FColor Canvas::tint(uint32_t rgb, double alpha) const {
    rgb = dye(rgb);
    return {float((rgb >> 16) & 255) / 255.f, float((rgb >> 8) & 255) / 255.f,
            float(rgb & 255) / 255.f, float(state.opacity * std::clamp(alpha, 0., 1.))};
}
void Canvas::triangles(std::span<const SDL_Vertex> vertices, int64_t handle) {
    if (vertices.empty() || !state.clip.w || !state.clip.h) return;
    ++calls;
    triangleCount += vertices.size() / 3;
    settle();
    if (!groups.empty())
        for (const auto& v : vertices)
            touch(v.position.x, v.position.y);
    if (gpu) {
        gpu->activate();
        gpu->geometry(vertices, handle, state.blend, state.clip, state.shader);
        return;
    }
    static constexpr SDL_BlendMode modes[] = {SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND,
                                              SDL_BLENDMODE_ADD, SDL_BLENDMODE_MUL,
                                              SDL_BLENDMODE_NONE};
    auto* texture = handle ? image(handle).texture.get() : nullptr;
    if (state.blend > 4) return mix(vertices, texture);
    if (state.clip.w >= 0) check(SDL_SetRenderClipRect(renderer, &state.clip));
    if (texture)
        check(SDL_SetTextureBlendMode(texture, modes[state.blend]));
    else
        check(SDL_SetRenderDrawBlendMode(renderer, modes[state.blend]));
    if (state.blend != 1) vertices = varied(vertices);
    check(SDL_RenderGeometry(renderer, texture, vertices.data(), int(vertices.size()), nullptr, 0));
    if (texture)
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    else
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    if (state.clip.w >= 0) SDL_SetRenderClipRect(renderer, nullptr);
}

void Canvas::quad(const std::array<Point2, 4>& corners, uint32_t rgb, double alpha, int64_t handle,
                  float u0, float v0, float u1, float v1, float radius) {
    const auto ink = tint(rgb, alpha);
    if (!gpu || state.shader) {
        auto a = vertex(corners[0], ink, u0, v0), b = vertex(corners[1], ink, u1, v0),
             c = vertex(corners[2], ink, u1, v1), d = vertex(corners[3], ink, u0, v1);
        // SDL cuts off the fractions of an upright picture, while OpenGL takes the nearest pixel.
        if (!gpu && handle && a.position.y == b.position.y && b.position.x == c.position.x &&
            c.position.y == d.position.y && d.position.x == a.position.x)
            for (auto* corner : {&a, &b, &c, &d})
                corner->position = {std::floor(corner->position.x + 0.5f),
                                    std::floor(corner->position.y + 0.5f)};
        return triangles(std::array{a, b, c, a, c, d}, handle);
    }
    rgb = dye(rgb);
    const float opaque = ink.a * 255;
    const int whole = int(opaque);
    castrel::Quad quad{{},
                       u0,
                       v0,
                       u1,
                       v1,
                       {uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb),
                        uint8_t(whole + (opaque - float(whole) >= 0.5f))}};
    for (size_t i = 0; i < 4; ++i) {
        const auto p = state.transform.apply(corners[i]);
        quad.corners[i] = {coordinate(p.x - cameraX), coordinate(p.y - cameraY)};
        if (!groups.empty()) touch(quad.corners[i].x, quad.corners[i].y);
    }
    if (!state.clip.w || !state.clip.h) return;
    if (!groups.empty() && groups.back().waits) {
        auto& g = groups.back();
        if (!g.held && state.blend == 1 && !edgeOfLetters && !radius) {
            g.held = {quad, handle, state.clip};
            return;
        }
        settle();
    }
    gpu->quad(quad, handle, state.blend, state.clip, radius ? -radius : edgeOfLetters);
}

void Canvas::rect(double x, double y, double w, double h, double r, uint32_t rgb, double alpha) {
    if (w <= 0 || h <= 0) return;
    if (staticUI() && snap) {
        const auto from = onPixel(x, y), to = onPixel(x + w, y + h);
        w = std::max(to.x - from.x, double(gpu->width) / gpu->wide);
        h = std::max(to.y - from.y, double(gpu->height) / gpu->high);
        x = from.x;
        y = from.y;
    }
    r = std::clamp(r, 0., 0.5 * std::min(w, h));
    if (r > 0 && curves && staticUI() && !state.shader)
        return quad({{{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}}, rgb, alpha,
                    0, 0, 0, 1, 1, float(r * density()));
    if (!r) return quad({{{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}}, rgb, alpha);
    auto ink = tint(rgb, alpha);
    std::array<Point2, 4> corners{
        {{x + w - r, y + r}, {x + w - r, y + h - r}, {x + r, y + h - r}, {x + r, y + r}}};
    auto center = vertex({x + w / 2, y + h / 2}, ink);
    auto first = vertex({x + w - r, y}, ink);
    auto previous = first;
    int segments = int(std::clamp(std::ceil(std::sqrt(r * density()) * 1.5), 3., 64.));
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
    if (staticUI() && snap && (!dx || !dy)) {
        if (!dx) return rect(a.x - thickness / 2, std::min(a.y, b.y), thickness, length, 0, rgb, alpha);
        return rect(std::min(a.x, b.x), a.y - thickness / 2, length, thickness, 0, rgb, alpha);
    }
    double nx = -dy * thickness / (length * 2), ny = dx * thickness / (length * 2);
    quad({{{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}}},
         rgb, alpha);
}

void Canvas::tiles(TileWindow& window, const TileGrid& grid, double x, double y) {
    if (!state.clip.w || !state.clip.h) return;
    const auto origin = vertex({x, y}, {}).position;
    const auto& t = state.transform;
    touchAll();
    // Match the eight-bit alpha of other canvas colors.
    const float alpha = std::round(float(state.opacity) * 255) / 255;
    gpu->activate();
    gpu->tiles(window, grid, {origin.x, origin.y, float(t.a), float(t.b), float(t.c), float(t.d)},
               alpha, state.color, state.blend, state.clip);
}

void Canvas::many(int64_t shader, int64_t handle, int count, double w, double h, uint32_t rgb,
                  double alpha) {
    if (handle) image(handle);
    if (!gpu || !count || w <= 0 || h <= 0 || !state.clip.w || !state.clip.h) return;
    const auto origin = vertex({}, {}).position;
    const auto& t = state.transform;
    const auto color = tint(rgb, alpha);
    touchAll();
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
                    double alpha, bool glyph) {
    auto& bitmap = image(handle);
    if (src.x < 0 || src.y < 0 || src.w <= 0 || src.h <= 0 || src.x > bitmap.width - src.w ||
        src.y > bitmap.height - src.h)
        throw std::runtime_error("sprite outside texture");
    if (w <= 0 || h <= 0) return;
    float u0 = float(src.x) / bitmap.width, u1 = float(src.x + src.w) / bitmap.width;
    float v0 = float(src.y) / bitmap.height, v1 = float(src.y + src.h) / bitmap.height;
    if (flipX) std::swap(u0, u1);
    if (flipY) std::swap(v0, v1);
    double c = 1, s = 0;
    if (rotation) turn(rotation, s, c);
    else if (!glyph && staticUI() && snap) {
        const auto origin = onPixel(x - px * w, y - py * h);
        x = origin.x + px * w;
        y = origin.y + py * h;
    }
    const double left = 0 - px * w, right = w - px * w, top = 0 - py * h, bottom = h - py * h;
    auto point = [&](double dx, double dy) {
        return Point2{x + c * dx - s * dy, y + s * dx + c * dy};
    };
    quad({point(left, top), point(right, top), point(right, bottom), point(left, bottom)}, rgb,
         alpha, handle, u0, v0, u1, v1);
}
void Canvas::sprites(int64_t handle, std::span<const double> items,
                     std::span<const int64_t> regions, double px, double py) {
    auto& bitmap = image(handle);
    struct Cut {
        double w, h;
        float u0, v0, u1, v1;
        SDL_Rect source;
    };
    std::vector<Cut> cuts;
    for (size_t i = 0; i < regions.size(); i += 4) {
        const auto r = regions.subspan(i, 4);
        if (r[0] < 0 || r[1] < 0 || r[2] <= 0 || r[3] <= 0 || r[0] > bitmap.width - r[2] ||
            r[1] > bitmap.height - r[3])
            throw std::runtime_error("sprite outside texture");
        const SDL_Rect cut{int(r[0]), int(r[1]), int(r[2]), int(r[3])};
        cuts.push_back({double(cut.w), double(cut.h), float(cut.x) / bitmap.width,
                        float(cut.y) / bitmap.height, float(cut.x + cut.w) / bitmap.width,
                        float(cut.y + cut.h) / bitmap.height, cut});
    }
    auto cutOf = [&](const double* p) -> const Cut& {
        if (!(p[5] >= 0 && p[5] < double(cuts.size())))
            throw std::runtime_error("sprite without a region");
        return cuts[size_t(p[5])];
    };
    auto inkOf = [](const double* p) {
        if (!(p[6] >= 0 && p[6] <= 0xffffff)) throw std::runtime_error("invalid sprite color");
        return uint32_t(p[6]);
    };
    if (!gpu || state.shader) {
        for (size_t i = 0; i < items.size(); i += spriteStride) {
            const auto* p = &items[i];
            const auto& cut = cutOf(p);
            sprite(handle, cut.source, p[0], p[1], cut.w * std::abs(p[3]), cut.h * std::abs(p[4]),
                   p[2], px, py, p[3] < 0, p[4] < 0, inkOf(p), p[7]);
        }
        return;
    }
    if (!state.clip.w || !state.clip.h) return;
    settle();
    const auto t = state.transform;
    constexpr size_t portion = 4096 * spriteStride;
    for (size_t from = 0; from < items.size(); from += portion) {
        const auto part = items.subspan(from, std::min(portion, items.size() - from));
        const auto room = gpu->quads(part.size() / spriteStride, handle, state.blend, state.clip);
        auto* out = room.data();
        // Problems are reported after all vertices are filled, since the room is handed out.
        bool valid = true;
        for (size_t i = 0; i < part.size(); i += spriteStride, out += 6) {
            const auto* p = &part[i];
            if (!(p[5] >= 0 && p[5] < double(cuts.size()) && p[6] >= 0 && p[6] <= 0xffffff))
                [[unlikely]] {
                std::fill_n(out, 6, Device::Vertex{});
                valid = false;
                continue;
            }
            const auto& cut = cuts[size_t(p[5])];
            double c = 1, s = 0;
            if (p[2]) turn(p[2], s, c);
            const double w = cut.w * std::abs(p[3]), h = cut.h * std::abs(p[4]);
            // The edges of the sprite on the screen, and its first corner.
            const double rightX = (t.a * c + t.c * s) * w, rightY = (t.b * c + t.d * s) * w,
                         downX = (t.c * c - t.a * s) * h, downY = (t.d * c - t.b * s) * h;
            const double x = t.a * p[0] + t.c * p[1] + t.x - cameraX - px * rightX - py * downX,
                         y = t.b * p[0] + t.d * p[1] + t.y - cameraY - px * rightY - py * downY;
            valid &= std::abs(x) + std::abs(rightX) + std::abs(downX) <= 1e7;
            valid &= std::abs(y) + std::abs(rightY) + std::abs(downY) <= 1e7;
            const auto rgb = dye(uint32_t(p[6]));
            const auto alpha = uint8_t(state.opacity * std::clamp(p[7], 0., 1.) * 255 + 0.5);
            const std::array<uint8_t, 4> color{uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb),
                                               alpha};
            const bool flipX = p[3] < 0, flipY = p[4] < 0;
            const float u0 = flipX ? cut.u1 : cut.u0, u1 = flipX ? cut.u0 : cut.u1,
                        v0 = flipY ? cut.v1 : cut.v0, v1 = flipY ? cut.v0 : cut.v1;
            if (!groups.empty())
                for (const auto& [px, py] : {std::pair{x, y}, std::pair{x + rightX, y + rightY},
                                            std::pair{x + downX, y + downY},
                                            std::pair{x + rightX + downX, y + rightY + downY}})
                    touch(px, py);
            const Device::Vertex first{float(x), float(y), 0, u0, v0, color},
                last{float(x + rightX + downX), float(y + rightY + downY), 0, u1, v1, color};
            out[0] = first;
            out[1] = {float(x + rightX), float(y + rightY), 0, u1, v0, color};
            out[2] = last;
            out[3] = first;
            out[4] = last;
            out[5] = {float(x + downX), float(y + downY), 0, u0, v1, color};
        }
        if (valid) continue;
        for (size_t i = 0; i < part.size(); i += spriteStride) {
            cutOf(&part[i]);
            inkOf(&part[i]);
        }
        throw std::runtime_error("canvas coordinate outside range");
    }
}
} // namespace castrel
