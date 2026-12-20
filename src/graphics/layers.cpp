#include "layers.hpp"
#include "shaders.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace castrel {
namespace filter {
std::vector<Record> parse(std::span<const double> list) {
    static constexpr std::array<size_t, 9> sizes{0, 1, 4, 5, 3, 7, 20, 0, 5};
    std::vector<Record> result;
    while (!list.empty()) {
        const double wanted = list[0], count = list.size() > 1 ? list[1] : -1;
        const int kind = wanted >= 1 && wanted <= 8 ? int(wanted) : 0;
        if (!(kind && count >= 0 && count + 2 <= double(list.size())) ||
            (sizes[size_t(kind)] && sizes[size_t(kind)] != size_t(count)))
            throw std::runtime_error("invalid filter");
        result.push_back({kind, list.subspan(2, size_t(count))});
        list = list.subspan(2 + size_t(count));
        for (double v : result.back().values)
            if (!(std::abs(v) <= 1e8)) throw std::runtime_error("invalid filter value");
        const auto& v = result.back().values;
        const double radius = kind == Blur || kind == Glow || kind == Outline ? v[0] : kind == Shadow ? v[2] : 0;
        if (radius < 0 || radius > 256) throw std::runtime_error("a filter reaches 0 to 256 units");
        if ((kind == Displace && !(v[3] > 0 && v[4] > 0)) || (kind == Picture && !(v[3] > 0 && v[4] > 0)))
            throw std::runtime_error("the image of a filter needs a size above zero");
    }
    return result;
}
double reach(const Record& r) {
    const auto& v = r.values;
    switch (r.kind) {
    case Blur:
    case Glow:
    case Outline:
        return v[0] + 1;
    case Shadow:
        return std::max(std::abs(v[0]), std::abs(v[1])) + v[2] + 1;
    case Displace:
        return std::max(std::abs(v[1]), std::abs(v[2])) + 1;
    default:
        return 0;
    }
}
namespace {
std::array<float, 3> color(double rgb) {
    const auto c = uint32_t(rgb);
    return {float(c >> 16 & 255) / 255, float(c >> 8 & 255) / 255, float(c & 255) / 255};
}
// Fades to nothing at the radius. The weights belong to whole pixels.
std::vector<float> weights(double radius) {
    const int n = int(std::ceil(radius));
    std::vector<float> result;
    float total = 0;
    const double sigma = std::max(radius / 2, 1e-3);
    for (int i = -n; i <= n; ++i) {
        result.push_back(float(std::exp(-i * i / (2 * sigma * sigma))));
        total += result.back();
    }
    for (auto& w : result)
        w /= total;
    return result;
}
void soften(std::vector<float>& data, int w, int h, size_t channels, double radius) {
    if (radius <= 0) return;
    const auto kernel = weights(radius);
    const int n = int(kernel.size() / 2);
    std::vector<float> line;
    const auto run = [&](size_t start, size_t step, int length) {
        line.assign(size_t(length) * channels, 0);
        for (int i = 0; i < length; ++i)
            for (int k = std::max(-n, -i); k <= std::min(n, length - 1 - i); ++k)
                for (size_t c = 0; c < channels; ++c)
                    line[size_t(i) * channels + c] +=
                        kernel[size_t(k + n)] * data[start + size_t(i + k) * step + c];
        for (int i = 0; i < length; ++i)
            for (size_t c = 0; c < channels; ++c)
                data[start + size_t(i) * step + c] = line[size_t(i) * channels + c];
    };
    for (int y = 0; y < h; ++y)
        run(size_t(y) * size_t(w) * channels, channels, w);
    for (int x = 0; x < w; ++x)
        run(size_t(x) * channels, size_t(w) * channels, h);
}
} // namespace

void apply(Pixels& picture, std::span<const Record> filters,
           const std::function<Source(int64_t)>& image,
           const std::function<std::vector<float>(const Record&, const SDL_Rect&)>& mask) {
    const int w = picture.area.w, h = picture.area.h;
    auto& data = picture.data;
    const auto at = [&](int x, int y) { return (size_t(y) * size_t(w) + size_t(x)) * 4; };
    // Between four pixels, and nothing outside.
    const auto look = [&](const std::vector<float>& from, size_t channels, double x, double y, size_t c) {
        const int left = int(std::floor(x)), top = int(std::floor(y));
        const float fx = float(x - left), fy = float(y - top);
        const auto pick = [&](int px, int py) {
            return px < 0 || py < 0 || px >= w || py >= h
                       ? 0.f
                       : from[(size_t(py) * size_t(w) + size_t(px)) * channels + c];
        };
        return (pick(left, top) * (1 - fx) + pick(left + 1, top) * fx) * (1 - fy) +
               (pick(left, top + 1) * (1 - fx) + pick(left + 1, top + 1) * fx) * fy;
    };
    const auto alphas = [&] {
        std::vector<float> result(size_t(w) * size_t(h));
        for (size_t i = 0; i < result.size(); ++i)
            result[i] = data[i * 4 + 3];
        return result;
    };
    const auto behind = [&](const std::vector<float>& shape, double rgb, double alpha) {
        const auto ink = color(rgb);
        for (size_t i = 0; i < shape.size(); ++i) {
            const float a = std::clamp(shape[i], 0.f, 1.f) * float(alpha) * (1 - data[i * 4 + 3]);
            for (size_t c = 0; c < 3; ++c)
                data[i * 4 + c] += ink[c] * a;
            data[i * 4 + 3] += a;
        }
    };
    for (const auto& r : filters) {
        const auto& v = r.values;
        switch (r.kind) {
        case Blur:
            soften(data, w, h, 4, v[0]);
            break;
        case Glow: {
            auto shape = alphas();
            soften(shape, w, h, 1, v[0]);
            for (auto& a : shape)
                a *= float(v[3]);
            behind(shape, v[1], v[2]);
            break;
        }
        case Shadow: {
            auto shape = alphas();
            soften(shape, w, h, 1, v[2]);
            std::vector<float> moved(shape.size());
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    moved[at(x, y) / 4] = look(shape, 1, x - v[0], y - v[1], 0);
            behind(moved, v[3], v[4]);
            break;
        }
        case Outline: {
            const auto from = alphas();
            auto shape = from;
            const int rings = std::clamp(int(std::ceil(v[0] / 2)), 1, 4);
            for (int ring = 1; ring <= rings; ++ring)
                for (int i = 0; i < 24; ++i) {
                    const double angle = i * 0.2617993877991494, length = v[0] * ring / rings,
                                 dx = std::cos(angle) * length, dy = std::sin(angle) * length;
                    for (int y = 0; y < h; ++y)
                        for (int x = 0; x < w; ++x) {
                            auto& a = shape[at(x, y) / 4];
                            if (a < 1) a = std::max(a, look(from, 1, x + dx, y + dy, 0));
                        }
                }
            behind(shape, v[1], v[2]);
            break;
        }
        case Displace: {
            const auto map = image(int64_t(v[0]));
            const auto from = data;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const double u = (picture.area.x + x + 0.5) / v[3] + v[5],
                                 t = (picture.area.y + y + 0.5) / v[4] + v[6];
                    const int mx = std::min(int((u - std::floor(u)) * map.width), map.width - 1),
                              my = std::min(int((t - std::floor(t)) * map.height), map.height - 1);
                    const auto* m = map.pixels + (size_t(my) * size_t(map.width) + size_t(mx)) * 4;
                    const double dx = (m[0] / 255. - 0.5) * 2 * v[1], dy = (m[1] / 255. - 0.5) * 2 * v[2];
                    for (size_t c = 0; c < 4; ++c)
                        data[at(x, y) + c] = look(from, 4, x + dx, y + dy, c);
                }
            break;
        }
        case Colors:
            for (size_t i = 0; i < data.size(); i += 4) {
                if (data[i + 3] <= 0) continue;
                std::array<float, 4> in, out;
                for (size_t c = 0; c < 4; ++c)
                    in[c] = c < 3 ? data[i + c] / data[i + 3] : data[i + 3];
                for (size_t row = 0; row < 4; ++row) {
                    double sum = v[row * 5 + 4];
                    for (size_t c = 0; c < 4; ++c)
                        sum += v[row * 5 + c] * in[c];
                    out[row] = float(std::clamp(sum, 0., 1.));
                }
                for (size_t c = 0; c < 4; ++c)
                    data[i + c] = c < 3 ? out[c] * out[3] : out[3];
            }
            break;
        default: {
            const auto shape = mask(r, picture.area);
            for (size_t i = 0; i < data.size(); ++i)
                data[i] *= shape[i / 4];
        }
        }
    }
}
} // namespace filter

namespace {
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
constexpr auto header = "#version 300 es\nprecision highp float;\n";
#else
constexpr auto header = "#version 330 core\n";
#endif
constexpr auto body = R"glsl(
in vec2 screen;
out vec4 pixel;
uniform sampler2D source;
uniform sampler2D other;
// The part of the picture that holds something.
uniform vec4 region;
// The part that this pass draws, which the other picture fills.
uniform vec4 reach;
uniform vec4 a;
uniform vec4 b;
uniform mat4 turn;
bool inside(vec2 uv, vec4 part) {
    return all(greaterThanEqual(uv, part.xy)) && all(lessThanEqual(uv, part.zw));
}
vec4 take(vec2 uv) { return inside(uv, region) ? texture(source, uv) : vec4(0.0); }
void main() {
    vec2 uv = screen * 0.5 + 0.5;
#if MODE == 0
    vec4 sum = take(uv);
    float total = 1.0;
    for (int i = 1; i <= 12; ++i) {
        float w = exp(-float(i * i) / (2.0 * a.z * a.z));
        sum += w * (take(uv + a.xy * float(i)) + take(uv - a.xy * float(i)));
        total += 2.0 * w;
    }
    pixel = sum / total;
#elif MODE == 1
    vec4 front = take(uv);
    vec2 from = uv - a.xy;
    float shape = inside(from, reach) ? clamp(texture(other, from).a * a.z, 0.0, 1.0) * b.a : 0.0;
    pixel = front + vec4(b.rgb, 1.0) * shape * (1.0 - front.a);
#elif MODE == 2
    vec4 front = take(uv);
    float shape = front.a;
    int rings = int(a.z);
    for (int ring = 1; ring <= rings; ++ring)
        for (int i = 0; i < 24; ++i) {
            float angle = float(i) * 0.2617993878;
            vec2 there = vec2(cos(angle), sin(angle)) * a.xy * float(ring) / a.z;
            shape = max(shape, take(uv + there).a);
        }
    pixel = front + vec4(b.rgb, 1.0) * shape * b.a * (1.0 - front.a);
#elif MODE == 3
    vec2 place = vec2(uv.x, 1.0 - uv.y) * b.xy + b.zw;
    vec2 move = (texture(other, place).rg - 0.5) * 2.0;
    pixel = take(uv + move * a.xy);
#elif MODE == 4
    pixel = take(uv);
    if (pixel.a > 0.0) {
        pixel.rgb /= pixel.a;
        pixel = clamp(turn * pixel + b, 0.0, 1.0);
        pixel.rgb *= pixel.a;
    }
#elif MODE == 5
    pixel = take(uv) * texture(other, uv).a;
#elif MODE == 6
    pixel = take(uv) * a.x;
#else
    pixel = take(uv);
    if (pixel.a <= 0.0) discard;
    pixel.rgb /= pixel.a;
    pixel.a *= a.x;
    if (a.y > 1.5) pixel.rgb = mix(vec3(1.0), pixel.rgb, pixel.a);
    else if (a.y > 0.5) pixel.rgb *= pixel.a;
#endif
}
)glsl";
void clean(GLuint texture, int w, int h, GLint filter) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    sampling(filter);
}
} // namespace

struct Layers::Pass {
    Program program;
    GLint region, reach, a, b, turn;
    static std::string source(int mode) {
        return std::string(header) + "#define MODE " + std::to_string(mode) + body;
    }
    explicit Pass(int mode) : program(shader::skyVertex, source(mode).c_str()) {
        program.use();
        const auto find = [&](const char* name) { return glGetUniformLocation(program.name(), name); };
        glUniform1i(find("source"), 0);
        glUniform1i(find("other"), 1);
        region = find("region");
        reach = find("reach");
        a = find("a");
        b = find("b");
        turn = find("turn");
    }
};

Layers::Surface::Surface(int w, int h) {
    clean(color, w, h, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    checkTarget("picture of a filter");
}
Layers::Layers(Device& d) : device(d) {}
Layers::~Layers() = default;

Layers::Pass& Layers::pass(int mode) {
    auto& result = passes[size_t(mode)];
    if (!result) {
        result = std::make_unique<Pass>(mode);
        device.state.forget();
    }
    device.state.use(result->program);
    return *result;
}
void Layers::target(Stage& stage) {
    const GLuint frame = stage.soft ? stage.soft->frame : stage.picture.frame;
    device.setTarget(frame, device.width, device.height, device.wide, device.high);
    device.state.toggle(GL_SCISSOR_TEST, false);
    device.clear(0, 0);
}
void Layers::resolve(Stage& stage, const Surface& to) {
    device.flush();
    if (!stage.soft) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, stage.soft->frame);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to.frame);
    device.state.toggle(GL_SCISSOR_TEST, false);
    glBlitFramebuffer(0, 0, wide, high, 0, 0, wide, high, GL_COLOR_BUFFER_BIT, GL_NEAREST);
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    // Without this, a clear right after can also empty the copy in some browsers.
    const GLenum attachment = GL_COLOR_ATTACHMENT0;
    glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 1, &attachment);
#endif
}
void Layers::begin() {
    device.flush();
    if (open >= 8) throw std::runtime_error("filters can be nested eight times");
    if (wide != device.wide || high != device.high || samples != device.sampling()) {
        if (open) throw std::runtime_error("the canvas changed inside a filter");
        stages.clear();
        first.reset();
        second.reset();
        wide = device.wide;
        high = device.high;
        samples = device.sampling();
        device.state.forget();
    }
    if (stages.size() <= open) {
        auto stage = std::make_unique<Stage>(wide, high);
        if (samples > 1) {
            stage->soft.emplace();
            glBindFramebuffer(GL_FRAMEBUFFER, stage->soft->frame);
            glBindRenderbuffer(GL_RENDERBUFFER, stage->soft->color);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, wide, high);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                                      stage->soft->color);
            checkTarget("smooth picture of a filter");
        }
        device.state.forget();
        stages.push_back(std::move(stage));
    }
    auto& stage = *stages[open++];
    stage.below = device.targetName();
    target(stage);
}
void Layers::end(std::span<const filter::Record> filters, SDL_Rect area, SDL_Rect clip, int blend,
                 float opacity, const std::function<void(const filter::Record&)>& shape) {
    const Gauge::Scope measured(device.gauge, Gauge::Effects);
    auto& stage = *stages[--open];
    resolve(stage, stage.picture);
    const auto leave = [&] {
        device.setTarget(stage.below, device.width, device.height, device.wide, device.high);
    };
    const SDL_Rect all{0, 0, device.width, device.height};
    if (!SDL_GetRectIntersection(&area, &all, &area)) return leave();
    if (!first) {
        first = std::make_unique<Surface>(wide, high);
        second = std::make_unique<Surface>(wide, high);
        corners.emplace();
        repeating.emplace();
        glSamplerParameteri(*repeating, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glSamplerParameteri(*repeating, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        device.state.forget();
    }
    const Surface *now = &stage.picture, *spare = first.get(), *extra = second.get();
    const float w = float(device.width), h = float(device.height);
    SDL_Rect filled = area;
    const auto run = [&](int mode, const Surface& from, GLuint other, GLuint to, std::array<float, 4> a,
                         std::array<float, 4> b = {}, const std::array<float, 16>* turn = nullptr) {
        auto& p = pass(mode);
        device.state.bind(*corners);
        device.state.sampler(0, 0);
        device.state.sampler(1, mode == 3 ? GLuint(*repeating) : 0);
        device.state.texture(0, from.color);
        if (other) device.state.texture(1, other);
        glBindFramebuffer(GL_FRAMEBUFFER, to);
        for (const auto& [place, part] : {std::pair{p.region, filled}, std::pair{p.reach, area}})
            glUniform4f(place, float(part.x) / w, 1 - float(part.y + part.h) / h,
                        float(part.x + part.w) / w, 1 - float(part.y) / h);
        glUniform4fv(p.a, 1, a.data());
        glUniform4fv(p.b, 1, b.data());
        if (turn) glUniformMatrix4fv(p.turn, 1, GL_FALSE, turn->data());
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++device.stats.draws;
        ++device.stats.triangles;
    };
    const auto ready = [&] {
        auto& s = device.state;
        s.toggle(GL_DEPTH_TEST, false);
        s.toggle(GL_CULL_FACE, false);
        s.blend(0);
        glViewport(0, 0, wide, high);
        device.scissor(area);
    };
    // Leaves the result in `extra`, and uses `spare`.
    const auto blur = [&](double radius) {
        const double pixels = radius * device.density(), step = std::max(1., pixels / 12);
        const auto twice = [&](const Surface& from, double stride, double sigma) {
            run(0, from, 0, spare->frame, {float(stride / wide), 0, float(sigma), 0});
            filled = area;
            run(0, *spare, 0, extra->frame, {0, float(stride / high), float(sigma), 0});
        };
        const auto before = filled;
        // A wide step would show single copies of an edge, so fill the gaps first.
        if (step > 1.5) {
            twice(*now, 1, std::min(step * 0.75, 6.));
            twice(*extra, step, 6);
        } else {
            twice(*now, step, std::max(pixels / 2 / step, 0.05));
        }
        filled = before;
    };
    for (const auto& r : filters) {
        const auto& v = r.values;
        if (r.kind == filter::Path || r.kind == filter::Picture) {
            // The masks of a smooth canvas are smooth too.
            const auto frame = stage.soft ? GLuint(stage.soft->frame) : GLuint(spare->frame);
            device.setTarget(frame, device.width, device.height, device.wide, device.high);
            device.state.toggle(GL_SCISSOR_TEST, false);
            device.clear(0, 0);
            shape(r);
            resolve(stage, *spare);
            ready();
            run(5, *now, spare->color, extra->frame, {});
            std::swap(now, extra);
            continue;
        }
        const int grown = int(std::ceil(filter::reach(r)));
        area = {area.x - grown, area.y - grown, area.w + 2 * grown, area.h + 2 * grown};
        SDL_GetRectIntersection(&area, &all, &area);
        ready();
        const auto ink = [&](double rgb, double alpha) {
            const auto c = filter::color(rgb);
            return std::array<float, 4>{c[0], c[1], c[2], float(alpha)};
        };
        switch (r.kind) {
        case filter::Blur:
            blur(v[0]);
            std::swap(now, extra);
            break;
        case filter::Glow:
            blur(v[0]);
            run(1, *now, extra->color, spare->frame, {0, 0, float(v[3]), 0}, ink(v[1], v[2]));
            std::swap(now, spare);
            break;
        case filter::Shadow:
            blur(v[2]);
            run(1, *now, extra->color, spare->frame, {float(v[0]) / w, -float(v[1]) / h, 1, 0},
                ink(v[3], v[4]));
            std::swap(now, spare);
            break;
        case filter::Outline:
            run(2, *now, 0, spare->frame,
                {float(v[0]) / w, float(v[0]) / h,
                 float(std::clamp(int(std::ceil(v[0] * device.density() / 2)), 1, 4)), 0},
                ink(v[1], v[2]));
            std::swap(now, spare);
            break;
        case filter::Displace:
            run(3, *now, device.texture(int64_t(v[0])), spare->frame,
                {float(v[1]) / w, -float(v[2]) / h, 0, 0},
                {float(w / v[3]), float(h / v[4]), float(v[5]), float(v[6])});
            std::swap(now, spare);
            break;
        default: {
            std::array<float, 16> turn;
            for (size_t row = 0; row < 4; ++row)
                for (size_t column = 0; column < 4; ++column)
                    turn[column * 4 + row] = float(v[row * 5 + column]);
            run(4, *now, 0, spare->frame, {},
                {float(v[4]), float(v[9]), float(v[14]), float(v[19])}, &turn);
            std::swap(now, spare);
        }
        }
        filled = area;
    }
    leave();
    ready();
    SDL_Rect shown = area;
    if (clip.w >= 0 && !SDL_GetRectIntersection(&area, &clip, &shown)) return;
    device.scissor(shown);
    device.state.blend(blend == 1 ? 10 : blend);
    if (blend == 1)
        run(6, *now, 0, stage.below ? stage.below : device.canvasName(), {opacity, 0, 0, 0});
    else
        run(7, *now, 0, stage.below ? stage.below : device.canvasName(),
            {opacity, float(blend == 5 || blend == 7 ? 1 : blend == 8 ? 2 : 0), 0, 0});
    device.state.toggle(GL_SCISSOR_TEST, false);
    device.bindCanvas();
}
} // namespace castrel
