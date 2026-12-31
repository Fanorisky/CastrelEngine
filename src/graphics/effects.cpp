#include "effects.hpp"
#include "shaders.hpp"
#include "shading.hpp"
#include <stdexcept>

namespace castrel {
namespace {
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
#define CASTREL_EFFECT_HEADER "#version 300 es\nprecision highp float;\n"
#else
#define CASTREL_EFFECT_HEADER "#version 330 core\n"
#endif
constexpr auto blurFragment = CASTREL_EFFECT_HEADER R"glsl(
in vec2 screen;
out vec4 pixel;
uniform sampler2D source;
uniform vec2 axis;
uniform float threshold;
vec3 sampleLight(vec2 uv) {
    vec3 rgb = texture(source, uv).rgb;
    if (threshold < 0.0) return rgb;
    float value = max(max(rgb.x, rgb.y), rgb.z);
    return rgb * smoothstep(threshold, threshold + 0.15, value);
}
void main() {
    vec2 uv = screen * 0.5 + 0.5;
    vec3 color = sampleLight(uv) * 0.227027;
    color += (sampleLight(uv + axis * 1.384615) + sampleLight(uv - axis * 1.384615)) * 0.316216;
    color += (sampleLight(uv + axis * 3.230769) + sampleLight(uv - axis * 3.230769)) * 0.070270;
    pixel = vec4(color, 1.0);
}
)glsl";

constexpr auto composite = CASTREL_EFFECT_HEADER R"glsl(
in vec2 screen;
out vec4 pixel;
uniform sampler2D source;
uniform sampler2D highlights;
uniform bool fxaa;
uniform vec2 stepSize;
uniform vec3 grade;
uniform vec3 tint;
uniform float bloom;
uniform float vignette;
const vec3 luma = vec3(0.299, 0.587, 0.114);

// Find the dominant edge in the luminance neighborhood. Reject longer samples
// when they move outside the local range and would blur an adjacent edge.
vec3 antialias(vec2 uv, vec3 center) {
    float nw = dot(texture(source, uv + stepSize * vec2(-1, 1)).rgb, luma);
    float ne = dot(texture(source, uv + stepSize * vec2( 1, 1)).rgb, luma);
    float sw = dot(texture(source, uv + stepSize * vec2(-1,-1)).rgb, luma);
    float se = dot(texture(source, uv + stepSize * vec2( 1,-1)).rgb, luma);
    float mid = dot(center, luma);
    float low = min(mid, min(min(nw, ne), min(sw, se)));
    float high = max(mid, max(max(nw, ne), max(sw, se)));
    if (high - low < max(0.0312, high * 0.125)) return center;
    vec2 dir = vec2((nw + ne) - (sw + se), (nw + sw) - (ne + se));
    float reduce = max((nw + ne + sw + se) / 32.0, 1.0 / 128.0);
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + reduce), -8.0, 8.0) * stepSize;
    vec3 a = 0.5 * (texture(source, uv - dir / 6.0).rgb + texture(source, uv + dir / 6.0).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(source, uv - dir * 0.5).rgb +
                                 texture(source, uv + dir * 0.5).rgb);
    float level = dot(b, luma);
    return level < low || level > high ? a : b;
}
void main() {
    vec2 uv = screen * 0.5 + 0.5;
    vec4 original = texture(source, uv);
    vec3 color = fxaa ? antialias(uv, original.rgb) : original.rgb;
    if (bloom > 0.0) color += bloom * texture(highlights, uv).rgb;
    color = (color * grade.x - 0.5) * grade.y + 0.5;
    color = mix(vec3(dot(color,luma)), color, grade.z) * tint;
    float radial = smoothstep(0.1, 1.9, dot(screen,screen));
    pixel = vec4(color * (1.0 - vignette * radial), original.a);
}
)glsl";
#undef CASTREL_EFFECT_HEADER

void sample(Device& d, GLuint unit, GLuint texture) {
    d.state.sampler(unit, 0);
    d.state.texture(unit, texture);
}
void draw(Device& d) {
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++d.stats.draws;
    ++d.stats.triangles;
}
} // namespace

struct Effects::Filter {
    Layout layout;
    Program soften{shader::skyVertex, blurFragment};
    Program finish{shader::skyVertex, composite};
    GLint axis = soften.uniform("axis"), threshold = soften.uniform("threshold");
    GLint fxaa = finish.uniform("fxaa"), stepSize = finish.uniform("stepSize");
    GLint grade = finish.uniform("grade"), tint = finish.uniform("tint");
    GLint bloom = finish.uniform("bloom"), vignette = finish.uniform("vignette");

    Filter() {
        soften.use();
        glUniform1i(soften.uniform("source"), 0);
        finish.use();
        glUniform1i(finish.uniform("source"), 0);
        glUniform1i(finish.uniform("highlights"), 1);
    }
};

Effects::Target::Target(int w, int h, bool useDepth) : width(w), height(h) {
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    if (useDepth) {
        depth.emplace();
        glBindRenderbuffer(GL_RENDERBUFFER, *depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, *depth);
    }
    checkTarget("post-processing buffer");
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    checkGL("creating render target");
}
Effects::Effects(Device& d) : device(d) {}
Effects::~Effects() = default;
Effects::Target& Effects::get(int64_t id) {
    auto it = targets.find(id);
    if (it == targets.end()) throw std::runtime_error("invalid render target");
    return it->second;
}
void Effects::restore() {
    auto lost = std::exchange(targets, {});
    for (const auto& [id, target] : lost)
        targets.try_emplace(id, target.width, target.height, true).first->second.image = target.image;
    LostNames names;
    lost.clear();
    filter.reset();
    corners.reset();
    copy.reset();
    bright.reset();
    blur.reset();
    device.state.forget();
    device.bindCanvas();
}
int64_t Effects::create(int w, int h) {
    if (targets.size() >= 64) throw std::runtime_error("render target limit exceeded");
    device.flush();
    auto id = next++;
    targets.try_emplace(id, w, h, true);
    device.state.forget();
    device.bindCanvas();
    return id;
}
void Effects::begin(int64_t id, int w, int h) {
    if (active) throw std::runtime_error("render targets cannot be nested");
    auto& target = get(id);
    screenWidth = device.width;
    screenHeight = device.height;
    screenWide = device.wide;
    screenHigh = device.high;
    device.setTarget(target.frame, w ? w : target.width, h ? h : target.height,
                     target.width, target.height);
    active = id;
}
void Effects::end() {
    if (!active) throw std::runtime_error("no active render target");
    device.setTarget(0, screenWidth, screenHeight, screenWide, screenHigh);
    if (auto& target = get(std::exchange(active, 0)); target.image) publish(target);
}
std::pair<int, int> Effects::size(int64_t id) {
    const auto& target = get(id);
    return {target.width, target.height};
}
std::vector<uint8_t> Effects::pixels(int64_t id) {
    const auto& target = get(id);
    device.flush();
    glBindFramebuffer(GL_FRAMEBUFFER, target.frame);
    const size_t stride = size_t(target.width) * 4;
    std::vector<uint8_t> data(stride * size_t(target.height));
    glReadPixels(0, 0, target.width, target.height, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    device.bindCanvas();
    checkGL("reading a render target");
    ++device.stats.readbacks;
    for (size_t top = 0, bottom = size_t(target.height) - 1; top < bottom; ++top, --bottom)
        std::swap_ranges(data.begin() + ptrdiff_t(top * stride), data.begin() + ptrdiff_t((top + 1) * stride),
                         data.begin() + ptrdiff_t(bottom * stride));
    return data;
}
void Effects::publish(int64_t id, int64_t image) {
    device.flush();
    auto& target = get(id);
    target.image = image;
    publish(target);
}
void Effects::publish(Target& target) {
    const int w = target.width, h = target.height;
    if (!target.published) {
        target.published.emplace();
        glBindFramebuffer(GL_FRAMEBUFFER, *target.published);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                               device.texture(target.image), 0);
        checkTarget("image of a render target");
    }
    device.changed(target.image);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, target.frame);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, *target.published);
    device.state.toggle(GL_SCISSOR_TEST, false);
    // Images start at the top left, unlike the target.
    glBlitFramebuffer(0, 0, w, h, 0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    device.bindCanvas();
    checkFrame("finishing a render target");
}
void Effects::blit(int64_t id, int x, int y, int w, int h) {
    auto& target = get(id);
    if (active == id) throw std::runtime_error("cannot read the active render target");
    device.flush();
    // Only shapes can go to several samples or between the pixels of a canvas.
    if (device.smooth()) {
        device.picture(target.color, x, y, w, h);
        return;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, target.frame);
    glBlitFramebuffer(0, 0, target.width, target.height, x, device.height - y - h, x + w,
                      device.height - y, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    ++device.stats.draws;
    device.bindCanvas();
    checkFrame("drawing render target");
}
void Effects::release(int64_t id) {
    if (!id || !targets.contains(id)) throw std::runtime_error("invalid render target");
    if (id == active) throw std::runtime_error("finish the render target before releasing it");
    targets.erase(id);
}
void Effects::copyCanvas(bool flipped) {
    const int w = device.wide, h = device.high;
    if (!copy || copy->width != w || copy->height != h) {
        copy = std::make_unique<Target>(w, h, false);
        bright.reset();
        blur.reset();
        device.state.forget();
    }
    device.state.toggle(GL_SCISSOR_TEST, false);
    device.readCanvas();
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, copy->frame);
    glBlitFramebuffer(0, 0, w, h, 0, flipped ? h : 0, w, flipped ? 0 : h, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    device.state.toggle(GL_DEPTH_TEST, false);
    device.state.blend(0);
    device.state.toggle(GL_CULL_FACE, false);
}
void Effects::apply(int64_t shader) {
    device.shading->require(shader, rksl::Kind::Screen);
    device.flush();
    const Gauge::Scope measured(device.gauge, Gauge::Effects);
    for (size_t pass = 0, count = device.shading->passes(shader); pass < count; ++pass) {
        // Images start at the top left, unlike the canvas.
        copyCanvas(true);
        if (!corners) {
            corners.emplace();
            device.state.forget();
        }
        device.bindCanvas();
        device.state.bind(*corners);
        glUniform2f(device.shading->bind(shader, Shading::Stage::Main, pass).main.area, float(device.width),
                    float(device.height));
        sample(device, 0, copy->color);
        draw(device);
    }
    checkFrame("applying a screen shader");
}
void Effects::apply(const Grade& settings) {
    if (!(settings.bloom >= 0 && settings.bloom <= 8 && settings.threshold >= 0 &&
          settings.threshold <= 1 && settings.vignette >= 0 && settings.vignette <= 1 &&
          settings.exposure >= 0 && settings.exposure <= 16 && settings.contrast >= 0 &&
          settings.contrast <= 4 && settings.saturation >= 0 && settings.saturation <= 4))
        throw std::runtime_error("invalid post-processing settings");
    device.flush();
    const Gauge::Scope measured(device.gauge, Gauge::Effects);
    auto& state = device.state;
    if (!filter) {
        filter = std::make_unique<Filter>();
        state.forget();
    }
    auto& pass = *filter;
    int w = device.wide, h = device.high;
    copyCanvas(false);
    if (settings.bloom > 0 && !bright) {
        int bw = (device.width + 1) / 2, bh = (device.height + 1) / 2;
        bright = std::make_unique<Target>(bw, bh, false);
        blur = std::make_unique<Target>(bw, bh, false);
        state.forget();
    }
    state.bind(pass.layout);
    if (settings.bloom > 0) {
        state.use(pass.soften);
        glViewport(0, 0, bright->width, bright->height);
        glBindFramebuffer(GL_FRAMEBUFFER, bright->frame);
        sample(device, 0, copy->color);
        glUniform2f(pass.axis, 1.f / bright->width, 0);
        glUniform1f(pass.threshold, settings.threshold);
        draw(device);
        glBindFramebuffer(GL_FRAMEBUFFER, blur->frame);
        sample(device, 0, bright->color);
        glUniform2f(pass.axis, 0, 1.f / bright->height);
        glUniform1f(pass.threshold, -1);
        draw(device);
    }
    device.bindCanvas();
    state.use(pass.finish);
    sample(device, 0, copy->color);
    sample(device, 1, settings.bloom > 0 ? GLuint(blur->color) : 0);
    glUniform2f(pass.stepSize, 1.f / w, 1.f / h);
    glUniform1i(pass.fxaa, settings.fxaa);
    glUniform1f(pass.bloom, settings.bloom);
    glUniform1f(pass.vignette, settings.vignette);
    glUniform3f(pass.grade, settings.exposure, settings.contrast, settings.saturation);
    auto c = settings.tint;
    glUniform3f(pass.tint, uint8_t(c >> 16) / 255.f, uint8_t(c >> 8) / 255.f, uint8_t(c) / 255.f);
    draw(device);
    checkFrame("applying post-processing");
}
} // namespace castrel
