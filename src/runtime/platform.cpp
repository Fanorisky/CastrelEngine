#include "../graphics/canvas.hpp"
#ifdef CASTREL_DMA_BUF
#include "../graphics/preview.hpp"
#endif
#include "../graphics/effects.hpp"
#include "../graphics/scene.hpp"
#include "assets.hpp"
#include "audio.hpp"
#include "bridge.hpp"
#include "castrel/frame.h"
#include "device.hpp"
#include "documents.hpp"
#include "files.hpp"
#include "font.hpp"
#include "images.hpp"
#include "input.hpp"
#include "keyboard.hpp"
#include "monitor.hpp"
#include "pacing.hpp"
#include "panel.hpp"
#include "presenter.hpp"
#include "raster.hpp"
#include "report.hpp"
#include "rook/runtime.hpp"
#if defined(__linux__)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// Keep the display timestamp for frameMillis() and shaders. Also tell steps()
// how many frame deadlines this refresh covers.
EM_ASYNC_JS(double, castrelWebWaitFrame, (double interval, int* ticks), {
    let pace = Module.castrelPace;
    if (!pace) {
        pace = Module.castrelPace = {next : null, interval : 0, resolve : null, near : false};
        let last = performance.now();
        const finish = (time, count) => {
            const resolve = pace.resolve;
            if (!resolve) return;
            pace.resolve = null;
            pace.count = count;
            last = time;
            resolve(time);
        };
        const refresh = (time) => {
            if (!pace.resolve) return;
            // A callback can predate startup or the last hidden-tab timer.
            if (time < last) return pace.wait();
            const period = pace.interval;
            if (!period) return finish(time, 0);
            // A 90 Hz display alternates short and long gaps at 60 fps. Use one
            // clock for both the decision to draw and the number of updates.
            if (pace.next === null) {
                // After a visibility or rate change, measure the first gap as usual.
                pace.next = time + period;
                return finish(time, 0);
            }
            const tolerance = Math.min(2, period / 4);
            const offset = time - pace.next;
            if (offset < -tolerance) return pace.wait();
            const count = 1 + Math.floor((offset + tolerance) / period);
            pace.next += count * period;
            // A 59.94 Hz clock drifts past a 60 Hz deadline by a whole frame
            // every 17 seconds. Follow small offsets gradually so timestamp
            // rounding does not shift the schedule by a full refresh. A display that
            // is near every deadline sets the pace, even at 60.6 Hz.
            const near = Math.abs(offset) <= tolerance;
            if (near) pace.next += offset / (pace.near ? 5 : 32);
            pace.near = near;
            finish(time, count);
        };
        pace.wait = () => {
            if (document.hidden)
                pace.timer = setTimeout(() => finish(performance.now(), 0), 250);
            else
                pace.frame = requestAnimationFrame(refresh);
        };
        // A hidden tab can keep its pending refresh until it becomes visible again.
        document.addEventListener('visibilitychange', () => {
            pace.next = null;
            if (!pace.resolve) return;
            if (document.hidden) cancelAnimationFrame(pace.frame);
            else clearTimeout(pace.timer);
            pace.wait();
        });
    }
    if (pace.interval !== interval) pace.next = null;
    pace.interval = interval;
    const time = await new Promise((resolve) => {
        pace.resolve = resolve;
        pace.wait();
    });
    HEAP32[ticks >> 2] = pace.count;
    return time;
});
// Shrinks the area by the part of the canvas under a notch or rounded corners.
EM_JS(void, castrelWebSafeArea, (SDL_Rect* area), {
    let insets = Module.castrelInsets;
    if (!insets) {
        const probe = document.createElement('div');
        probe.style.cssText = 'position:fixed;inset:0;visibility:hidden;pointer-events:none;' +
            'padding:env(safe-area-inset-top) env(safe-area-inset-right) ' +
            'env(safe-area-inset-bottom) env(safe-area-inset-left)';
        document.body.append(probe);
        const measure = () => {
            const style = getComputedStyle(probe);
            const canvas = Module.canvas.getBoundingClientRect();
            const page = probe.getBoundingClientRect();
            insets.left = Math.max(0, page.left + parseFloat(style.paddingLeft) - canvas.left);
            insets.top = Math.max(0, page.top + parseFloat(style.paddingTop) - canvas.top);
            insets.right = Math.max(0, canvas.right - page.right + parseFloat(style.paddingRight));
            insets.bottom =
                Math.max(0, canvas.bottom - page.bottom + parseFloat(style.paddingBottom));
        };
        insets = Module.castrelInsets = {};
        measure();
        addEventListener('resize', measure);
    }
    const at = area >> 2;
    HEAP32[at] += insets.left;
    HEAP32[at + 1] += insets.top;
    HEAP32[at + 2] -= insets.left + insets.right;
    HEAP32[at + 3] -= insets.top + insets.bottom;
});
EM_JS(void, castrelWebReportDriver, (const char* driver, int width, int height), {
    // SDL only follows the size of the browser window.
    new ResizeObserver(() => dispatchEvent(new Event('resize'))).observe(Module.canvas);
    globalThis.__castrel = {
        ready : true,
        frame : 0,
        width : 0,
        height : 0,
        draws : 0,
        triangles : 0,
        driver : UTF8ToString(driver),
        landscape : width > height
    };
});
EM_JS(void, castrelWebReportFrame,
      (int frame, int width, int height, double draws, double triangles), {
          const info = globalThis.__castrel;
          info.frame = frame;
          info.width = width;
          info.height = height;
          info.draws = draws;
          info.triangles = triangles;
          if (typeof Module.onCastrelFrame === 'function') Module.onCastrelFrame(info);
      });
EM_JS(void, castrelWebDownload, (const char* name, const void* data, int size), {
    const link = document.createElement('a');
    link.href = URL.createObjectURL(
        new Blob([HEAPU8.slice(data, data + size)], {type : 'image/png'}));
    link.download = UTF8ToString(name).split('/').pop();
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 60000);
});
#endif
#include <fstream>
#include <cstdio>
#include <iostream>
#include <numeric>
#include <set>
#include <sstream>
#include <thread>
#include <utility>

namespace rook {
namespace {
using Clock = std::chrono::steady_clock;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
using Window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
using Renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;
void sdlCheck(bool ok) {
    if (!ok) throw std::runtime_error(std::string("SDL: ") + SDL_GetError());
}
[[noreturn]] void rejectDimension(int lo, int hi) {
    throw std::runtime_error("expected dimension in " + std::to_string(lo) + ".." +
                             std::to_string(hi));
}
int dim(int64_t n, int lo = 1, int hi = 4096) {
    if (n < lo || n > hi) [[unlikely]]
        rejectDimension(lo, hi);
    return int(n);
}
int pixel(double x) {
    if (!std::isfinite(x)) throw std::runtime_error("invalid drawing coordinate");
    return int(std::round(std::clamp(x, -100000.0, 100000.0)));
}
struct Video {
    bool initialized = false;
    ~Video() {
        if (initialized) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
};
// SDL's offscreen driver selects the first EGL device by default. On mixed
// Mesa systems that can select a hardware device even when software rendering
// was explicitly requested, which some drivers cannot initialize safely.
struct OffscreenDevice {
#if defined(__linux__)
    static constexpr auto hint = "SDL_HINT_EGL_DEVICE";
    bool changed = false;
#endif
    OffscreenDevice() {
#if defined(__linux__)
        if (std::string_view(SDL_GetCurrentVideoDriver()) != "offscreen" ||
            !SDL_GetHintBoolean("LIBGL_ALWAYS_SOFTWARE", false) || SDL_GetHint(hint))
            return;
        std::unique_ptr<SDL_SharedObject, decltype(&SDL_UnloadObject)> lib(
            SDL_LoadObject("libEGL.so.1"), SDL_UnloadObject);
        if (!lib) return;
        auto lookup = reinterpret_cast<PFNEGLGETPROCADDRESSPROC>(
            SDL_LoadFunction(lib.get(), "eglGetProcAddress"));
        if (!lookup) return;
        auto devices = reinterpret_cast<PFNEGLQUERYDEVICESEXTPROC>(lookup("eglQueryDevicesEXT"));
        auto query =
            reinterpret_cast<PFNEGLQUERYDEVICESTRINGEXTPROC>(lookup("eglQueryDeviceStringEXT"));
        if (!devices || !query) return;
        EGLDeviceEXT ids[32]{};
        EGLint count = 0;
        if (!devices(std::size(ids), ids, &count)) return;
        for (int i = 0; i < count; ++i) {
            auto* names = query(ids[i], EGL_EXTENSIONS);
            if (names && std::string_view(names).find("EGL_MESA_device_software") !=
                             std::string_view::npos) {
                changed = SDL_SetHint(hint, std::to_string(i).c_str());
                return;
            }
        }
#endif
    }
    ~OffscreenDevice() {
#if defined(__linux__)
        if (changed) SDL_ResetHint(hint);
#endif
    }
};
struct Game final : Platform {
    const Options& opts;
    Video video;
    Window win{nullptr, SDL_DestroyWindow};
    Surface canvas{nullptr, SDL_DestroySurface};
    Renderer render{nullptr, SDL_DestroyRenderer};
#ifdef __ANDROID__
    // Scaling to a full display on the CPU every frame is slow on phones.
    Presenter presenter{true};
#else
    Presenter presenter{false};
#endif
    std::unique_ptr<castrel::Device> gpu;
    castrel::Shading shading;
    std::unique_ptr<castrel::Effects> effects;
    std::unique_ptr<castrel::Scene> scene3d;
    castrel::Canvas drawing;
    Documents documents;
    HostDevice device;
    Audio audio;
    Fonts fonts{drawing};
    Assets assets;
    int canvasWidth() const { return gpu ? gpu->width : width; }
    int canvasHeight() const { return gpu ? gpu->height : height; }
    void requireCompletePass() const {
        if (drawing.grouped()) throw std::runtime_error("finish the filter with a pop first");
        if (scene3d && scene3d->drawing()) throw std::runtime_error("finish the 3D scene first");
    }
    void requireScreen() const {
        requireCompletePass();
        if (effects && effects->drawing())
            throw std::runtime_error("finish the active render target");
    }
    castrel::Effects& filters() {
        requireCompletePass();
        if (!gpu) throw std::runtime_error("render targets require OpenGL");
        gpu->activate();
        if (!effects) effects = std::make_unique<castrel::Effects>(*gpu);
        return *effects;
    }
    void switchTarget(int64_t id, bool open, int w = 0, int h = 0) {
        auto& manager = filters();
        if (drawing.active())
            throw std::runtime_error("restore canvas state before switching targets");
        if (open)
            manager.begin(id, w, h);
        else
            manager.end();
        drawing.open(gpu.get(), nullptr, gpu->width, gpu->height);
    }
    void post(const CvValue* a) {
        if (!gpu) return;
        filters().apply({float(a[0].f), float(a[1].f), float(a[2].f), float(a[3].f), float(a[4].f),
                         float(a[5].f), bool(a[6].i), uint32_t(a[7].i)});
    }
    void useShader(int64_t id) {
        if (id) shading.require(id, castrel::rksl::Kind::Sprite);
        drawing.shader(id);
    }
    bool applyShader(int64_t id) {
        shading.require(id, castrel::rksl::Kind::Screen);
        if (gpu) filters().apply(id);
        return gpu != nullptr;
    }
    void setShader(const CvValue* a) {
        using castrel::rksl::Type;
        const std::string name = cv_chars(a[1]);
        const auto given = rook::elements<double>(a[3]);
        std::vector<double> numbers(given.begin(), given.end());
        const auto kind = dim(a[2].i, 0, int(Type::Mat4) + 1);
        if (kind > int(Type::Mat4)) return shading.setArray(a[0].i, name, std::move(numbers));
        auto type = Type(kind);
        if (type == Type::Void) {
            // A color fits both vector types.
            type = Type::Vec4;
            const auto* uniform = shading.uniform(a[0].i, name);
            if (uniform && uniform->type == Type::Vec3 && numbers.size() == 4) {
                type = Type::Vec3;
                numbers.pop_back();
            }
        }
        if (type == Type::Int && (numbers.size() != 1 || std::abs(numbers[0]) > INT32_MAX))
            throw std::runtime_error("uniform '" + name + "' must fit in 32 bits");
        shading.set(a[0].i, name, type, std::move(numbers));
    }
    void setShaderImage(const CvValue* a) {
        if (a[2].i) drawing.image(a[2].i);
        shading.set(a[0].i, cv_chars(a[1]), a[2].i, a[3].i);
    }
    void setShaderChannel(const CvValue* a) {
        if (a[2].i) drawing.image(a[2].i);
        shading.setChannel(a[0].i, cv_chars(a[1]), a[2].i, cv_chars(a[3]), a[4].i);
    }
    void setShaderCube(const CvValue* a) {
        std::vector<int64_t> images;
        int size = 0;
        for (const int64_t id : rook::elements<int64_t>(a[2])) {
            const auto& image = drawing.image(id);
            if (images.empty()) size = image.width;
            if (image.width != size || image.height != size)
                throw std::runtime_error("the images of a cube are squares of one size");
            images.push_back(id);
        }
        if (gpu) gpu->activate();
        shading.setCube(a[0].i, cv_chars(a[1]), images, size, a[3].i);
    }
    void writeBuffer(const CvValue* a) {
        const auto given = rook::elements<double>(a[2]);
        const std::vector<double> numbers(given.begin(), given.end());
        shading.buffer(a[0].i).write(a[1].i, numbers);
    }
    CvValue readBuffer(CvContext* ctx, int64_t id) {
        std::vector<CvValue> values;
        for (const double number : shading.buffer(id).read())
            values.push_back(cv_float(number));
        return cv_array(ctx, int(values.size()), values.data());
    }
    void dispatch(const CvValue* a) {
        std::array<int, 3> size;
        for (int i = 0; i < 3; ++i)
            size[size_t(i)] = int(std::clamp<int64_t>(a[i + 1].i, 0, INT32_MAX));
        shading.dispatch(a[0].i, size);
    }
    void setShaderTarget(const CvValue* a) {
        if (a[2].i) drawing.image(a[2].i);
        shading.setTarget(a[0].i, cv_chars(a[1]), a[2].i);
    }
    void drawMany(const CvValue* a) {
        shading.require(a[0].i, castrel::rksl::Kind::Sprite);
        shading.requireMany(a[0].i);
        drawing.many(a[0].i, a[1].i, dim(a[2].i, 0, 1 << 24), a[3].f, a[4].f, uint32_t(a[5].i),
                     a[6].f);
    }
    void setShaderOwn(const CvValue* a) {
        const auto given = rook::elements<double>(a[2]);
        std::vector<double> numbers(given.begin(), given.end());
        shading.setOwn(a[0].i, cv_chars(a[1]), std::move(numbers));
    }
    int64_t stackShaders(const CvValue* a) {
        const auto given = rook::elements<int64_t>(a[0]);
        return shading.stack(given);
    }
    static std::string shaderLibrary(const char* name) { return std::string(castrel::rksl::library(name)); }
    // A line with the file, the line, the column and the message for everything wrong in the first text.
    static std::string shaderProblems(const CvValue* a) {
        std::map<std::string, std::string> texts;
        const auto count = std::min(cv_length(a[0]).i, cv_length(a[1]).i);
        for (int64_t i = 0; i < count; ++i)
            texts.emplace(cv_chars(cv_get(a[0], i)), cv_chars(cv_get(a[1], i)));
        if (texts.empty()) return {};
        std::string result;
        for (const auto& problem : castrel::rksl::problems(
                 cv_chars(cv_get(a[1], 0)), cv_chars(cv_get(a[0], 0)), [&](const std::string& name) {
                     if (const auto open = texts.find(name); open != texts.end()) return open->second;
                     return castrel::files::read(
                         std::filesystem::path(std::u8string(name.begin(), name.end())));
                 })) {
            std::string text = problem.text;
            std::ranges::replace(text, '\n', ' ');
            result += problem.file + '\t' + std::to_string(problem.line) + '\t' +
                      std::to_string(problem.column) + '\t' + text + '\n';
        }
        return result;
    }
    static int64_t copyTiles(const CvValue* a) {
        const auto cells = rook::elements<int64_t>(a[0]), source = rook::elements<int64_t>(a[1]);
        if (cells.size() != source.size()) return -1;
        for (size_t i = 0; i < source.size(); ++i)
            if (source[i] < 0 || source[i] > a[2].i) return int64_t(i) + 1;
        std::ranges::copy(source, cells.begin());
        return 0;
    }
    castrel::Scene& scene() {
        if (gpu) gpu->activate();
        if (!scene3d)
            scene3d = std::make_unique<castrel::Scene>(gpu.get(), canvas.get(), render.get(),
                                                       raster, drawing);
        return *scene3d;
    }
    static castrel::Vec3 vector(const CvValue* a) {
        return {float(a[0].f), float(a[1].f), float(a[2].f)};
    }
    static castrel::Pose pose(const CvValue* a) {
        return {vector(a), vector(a + 3), vector(a + 6)};
    }
    castrel::Material surface(const CvValue* a) {
        castrel::Material material{castrel::rgb(uint32_t(a[0].i)),
                                   float(a[1].f),
                                   float(a[2].f),
                                   float(a[3].f),
                                   float(a[4].f),
                                   a[5].i,
                                   bool(a[6].i)};
        material.surfaceMap = a[7].i;
        material.normalMap = a[8].i;
        material.emissiveMap = a[9].i;
        material.occlusionMap = a[10].i;
        material.emissive = castrel::rgb(uint32_t(a[11].i)) * float(a[12].f);
        material.opacity = float(a[13].f);
        material.cutoff = float(a[14].f);
        material.alphaMode = dim(a[15].i, 0, 2);
        material.normalScale = float(a[16].f);
        material.occlusionStrength = float(a[17].f);
        material.wireframe = a[18].i;
        material.unlit = a[19].i;
        material.nearest = std::exchange(crisp, false);
        material.rules = std::exchange(rules, {});
        return material;
    }
    // Holds for the next material.
    bool crisp = false;
    castrel::Rules rules{};
    // Hold for the next scene.
    castrel::Lens lens{};
    int filtering = 0;
    struct {
        float reflections = 0;
        int cascades = 1, lampSize = 512;
        float occlusion = 0, occlusionRadius = 0.5f, mirror = 0;
    } glare{};
    // Holds for the next light.
    bool lampCasts = false;
    void illuminate(castrel::Light light) {
        light.casts = std::exchange(lampCasts, false);
        scene().illuminate(light);
    }
    void panelLight(const CvValue* a) {
        const auto ahead = vector(a + 6);
        auto up = vector(a + 9);
        const float width = float(a[12].f), height = float(a[13].f);
        if (!(width > 0 && width <= 1e5f && height > 0 && height <= 1e5f)) throw std::runtime_error("invalid size of an area light");
        if (!ahead.valid() || !up.valid() || ahead.length() < 1e-6f) throw std::runtime_error("invalid light");
        const auto forward = ahead.unit();
        if (forward.cross(up).length() < 1e-3f * up.length() || up.length() < 1e-6f)
            up = std::abs(forward.y) > 0.9f ? castrel::Vec3{0, 0, 1} : castrel::Vec3{0, 1, 0};
        const auto right = forward.cross(up).unit();
        castrel::Light light{vector(a), float(a[3].f), castrel::rgb(uint32_t(a[4].i)), float(a[5].f)};
        light.right = right * (width / 2);
        light.up = right.cross(forward) * (height / 2);
        illuminate(light);
    }
    static castrel::Matrix matrix(const CvValue& value) {
        const auto numbers = rook::elements<double>(value);
        if (numbers.size() != 16) throw std::runtime_error("a matrix has sixteen numbers");
        castrel::Matrix result;
        std::ranges::transform(numbers, result.v.begin(), [](double n) { return float(n); });
        result.affine();
        return result;
    }
    static CvValue hit(CvContext* ctx, const std::optional<castrel::RayHit>& found) {
        if (!found) return cv_array(ctx, 0, nullptr);
        const auto& [distance, p, n, u, v, part] = *found;
        return floats(ctx, std::array{distance, p.x, p.y, p.z, n.x, n.y, n.z, u, v, float(part)});
    }
    int64_t makeMesh(const CvValue* a) {
        const auto numbers = rook::elements<double>(a[0]);
        const auto corners = rook::elements<int64_t>(a[1]);
        if (numbers.size() % 8) throw std::runtime_error("a vertex has eight numbers");
        castrel::Geometry geometry;
        geometry.vertices.reserve(numbers.size() / 8);
        for (size_t i = 0; i < numbers.size(); i += 8) {
            const auto at = [&](size_t j) { return float(numbers[i + j]); };
            geometry.vertices.push_back({{at(0), at(1), at(2)}, {at(3), at(4), at(5)}, at(6), at(7)});
        }
        geometry.indices.reserve(corners.size());
        for (const auto corner : corners) {
            if (corner < 0 || size_t(corner) >= geometry.vertices.size())
                throw std::runtime_error("mesh index out of range");
            geometry.indices.push_back(uint32_t(corner));
        }
        return scene().make(std::move(geometry), a[2].i);
    }
    void drawSurface(const CvValue* a, int64_t shader = 0) {
        auto material = surface(a + 1);
        material.shader = shader;
        if (shader) shading.require(shader, castrel::rksl::Kind::Surface);
        scene().draw(a[0].i, scene().current(), &material);
    }
    void drawSurfaces(const CvValue* a) {
        const auto items = rook::elements<double>(a[0]);
        if (items.size() % castrel::Scene::copyStride) throw std::runtime_error("invalid meshes");
        auto material = surface(a + 2);
        material.shader = a[22].i;
        if (material.shader) shading.require(material.shader, castrel::rksl::Kind::Surface);
        scene().each(a[1].i, items, material);
    }
    void beginScene(const CvValue* a, bool extended) {
        if (!gpu) sdlCheck(SDL_FlushRenderer(render.get()));
        castrel::Camera view{vector(a), vector(a + 3), float(a[6].f), float(a[7].f), float(a[8].f)};
        castrel::Sky sky{vector(a + 11),
                         {1, 1, 1},
                         float(a[14].f),
                         float(a[15].f),
                         castrel::rgb(uint32_t(a[9].i)),
                         castrel::rgb(uint32_t(a[10].i)),
                         float(a[16].f),
                         float(a[18].f),
                         dim(a[17].i, 0, 4096),
                         bool(a[19].i)};
        if (extended) {
            view.orthoHeight = float(a[20].f);
            sky.light = castrel::rgb(uint32_t(a[21].i));
            sky.panorama = a[22].i;
            sky.fogStart = float(a[23].f);
            sky.fogEnd = float(a[24].f);
            sky.shadowBias = float(a[25].f);
        }
        sky.lens = std::exchange(lens, {});
        sky.filtering = std::exchange(filtering, 0);
        const auto extra = std::exchange(glare, {});
        sky.reflections = extra.reflections;
        sky.cascades = extra.cascades;
        sky.lampSize = extra.lampSize;
        sky.lens.occlusion = extra.occlusion;
        sky.lens.occlusionRadius = extra.occlusionRadius;
        sky.lens.mirror = extra.mirror;
        scene().begin(view, sky);
    }
    const castrel::ModelNode& modelNode(int64_t id, int64_t index) {
        auto& nodes = scene().model(id).nodes;
        if (index < 0 || size_t(index) >= nodes.size())
            throw std::runtime_error("invalid model node");
        return nodes[size_t(index)];
    }
    static CvValue floats(CvContext* ctx, std::span<const float> numbers) {
        std::vector<CvValue> values;
        for (const float number : numbers)
            values.push_back(cv_float(number));
        return cv_array(ctx, int(values.size()), values.data());
    }
    CvValue modelBounds(CvContext* ctx, int64_t handle) {
        const auto& b = scene().exact(handle).bounds;
        return floats(ctx, std::array{b.center.x, b.center.y, b.center.z, b.radius});
    }
    // Draw part of an image at a whole number of pixels.
    void stamp(int64_t id, const SDL_Rect& source, double left, double top, int zoom, bool flip) {
        auto& sprite = drawing.image(id);
        const int w = sprite.width, h = sprite.height;
        if (source.x + source.w > w || source.y + source.h > h)
            throw std::runtime_error("sprite outside texture");
        SDL_Rect target{pixel(left - camX), pixel(top - camY), source.w * zoom, source.h * zoom};
        if (target.w > 8192 || target.h > 8192) throw std::runtime_error("scaled sprite too large");
        if (drawing.active() || fine())
            return drawing.sprite(id, source, left, top, target.w, target.h, 0, 0, 0, flip, false,
                                  0xffffff, 1);
        if (gpu) return gpu->sprite(id, w, h, source, target, flip);
        ++software.draws;
        SDL_FRect src, dst;
        SDL_RectToFRect(&source, &src);
        SDL_RectToFRect(&target, &dst);
        sdlCheck(SDL_RenderTextureRotated(render.get(), sprite.texture.get(), &src, &dst, 0, nullptr,
                                          flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE));
    }
    std::vector<uint32_t> tileCells;
    int64_t tileVersion = 0;
    void fill(castrel::TileWindow& window, std::span<const int64_t> cells, int64_t cols, SDL_Rect area) {
        const auto width = size_t(area.w), height = size_t(area.h);
        tileCells.resize(width * height);
        window.before.resize((width + 1) * (height + 1));
        std::fill_n(window.before.begin(), width + 1, 0);
        int64_t largest = 0;
        auto* to = tileCells.data();
        auto* sum = window.before.data() + width + 1;
        for (size_t row = 0; row < height; ++row, to += width, sum += width + 1) {
            const auto* from = &cells[(size_t(area.y) + row) * size_t(cols) + size_t(area.x)];
            uint32_t count = 0;
            sum[0] = 0;
            for (size_t i = 0; i < width; ++i) {
                const int64_t id = from[i] & ~(from[i] >> 63);
                to[i] = uint32_t(id);
                count += id != 0;
                sum[i + 1] = sum[ptrdiff_t(i) - ptrdiff_t(width)] + count;
                largest = largest > id ? largest : id;
            }
        }
        if (window.columns != area.w || window.rows != area.h || window.cells != tileCells) {
            window.cells.swap(tileCells);
            window.changed = true;
        }
        window.left = area.x;
        window.top = area.y;
        window.columns = area.w;
        window.rows = area.h;
        window.largest = largest;
    }
    // Returns how many cells of the view hold a tile.
    int64_t tiles(const CvValue* a, int64_t version) {
        const auto cells = rook::elements<int64_t>(a[0]);
        const int64_t cols = a[1].i, rows = a[2].i, image = a[3].i;
        const int tileW = dim(a[4].i, 1, 8192), tileH = dim(a[5].i, 1, 8192),
                  imageCols = dim(a[6].i, 1, 8192);
        const double offsetX = a[7].f, offsetY = a[8].f, x = a[9].f - offsetX, y = a[10].f - offsetY;
        if (cols <= 0 || rows <= 0) return 0;
        auto cell = [](double n, int64_t limit) {
            return int64_t(std::clamp(n, 0., double(limit)));
        };
        const auto left = cell(std::floor(x / tileW), cols), top = cell(std::floor(y / tileH), rows);
        const auto right = cell(std::ceil((x + a[11].f) / tileW), cols);
        const auto bottom = cell(std::ceil((y + a[12].f) / tileH), rows);
        if (left >= right || top >= bottom) return 0;
        if (cols > int64_t(cells.size()) || (bottom - 1) * cols + right > int64_t(cells.size()))
            throw std::runtime_error("tile map has too few cells");
        auto source = [&](int64_t id) {
            const int64_t sx = (id - 1) % imageCols * tileW, sy = (id - 1) / imageCols * tileH;
            const auto& picture = drawing.image(image);
            if (sx + tileW > picture.width || sy + tileH > picture.height)
                throw std::runtime_error("sprite outside texture");
            return SDL_Rect{int(sx), int(sy), tileW, tileH};
        };
        // Larger windows exceed what every GPU accepts, in texture size or shader precision.
        const bool shader = gpu && !drawing.shader() && (right - left) <= 2048 && (bottom - top) <= 2048 &&
                            (right - left) * tileW <= 65536 && (bottom - top) * tileH <= 65536;
        if (!shader) {
            int64_t count = 0;
            for (auto row = top; row < bottom; ++row)
                for (auto col = left; col < right; ++col)
                    if (const int64_t id = cells[size_t(row * cols + col)]; id > 0) {
                        ++count;
                        stamp(image, source(id), offsetX + col * tileW, offsetY + row * tileH, 1,
                              false);
                    }
            return count;
        }
        auto& window = gpu->tileWindow(a[0].obj);
        if (!version || version != window.version || left < window.left || top < window.top ||
            right > window.left + window.columns || bottom > window.top + window.rows) {
            SDL_Rect area{int(left), int(top), int(right - left), int(bottom - top)};
            // A larger part of a map that tells its changes lasts while the view moves.
            if (version) {
                constexpr int64_t step = 16;
                const auto x0 = left / step * step, y0 = top / step * step;
                const auto x1 = std::min(cols, (right + step - 1) / step * step),
                           y1 = std::min(rows, (bottom + step - 1) / step * step);
                if (x1 - x0 <= 2048 && y1 - y0 <= 2048)
                    area = {int(x0), int(y0), int(x1 - x0), int(y1 - y0)};
            }
            fill(window, cells, cols, area);
            window.version = version;
        }
        const auto before = [&](int64_t col, int64_t row) {
            return int64_t(window.before[size_t((row - window.top) * (window.columns + 1) + col - window.left)]);
        };
        const int64_t count = before(right, bottom) - before(left, bottom) - before(right, top) + before(left, top);
        if (!count) return 0;
        source(window.largest);
        source(std::min<int64_t>(window.largest, imageCols));
        const castrel::TileGrid grid{int(left), int(top), int(right - left), int(bottom - top), image,
                                     tileW, tileH, imageCols};
        const double startX = offsetX + double(left * tileW), startY = offsetY + double(top * tileH);
        if (drawing.active() || fine())
            drawing.tiles(window, grid, startX, startY);
        else
            gpu->tiles(window, grid, {float(pixel(startX - camX)), float(pixel(startY - camY)), 1, 0, 0, 1},
                       1, 0xffffff, 1, {-1, -1, -1, -1});
        return count;
    }
    // Particles are stored as position, velocity, lifetime and age in one array.
    template <int axes> static std::span<double> particles(const CvValue& array) {
        const auto values = rook::elements<double>(array);
        if (values.size() % (2 * axes + 2)) throw std::runtime_error("invalid particles");
        return values;
    }
    template <int axes> static void move(const CvValue* a) {
        constexpr size_t stride = 2 * axes + 2;
        const auto values = particles<axes>(a[0]);
        const double dt = a[1].f, gravity = a[2].f;
        size_t keep = 0;
        for (size_t i = 0; i < values.size(); i += stride) {
            auto* p = &values[i];
            p[stride - 1] += dt;
            if (!(p[stride - 1] < p[stride - 2])) continue;
            for (int axis = 0; axis < axes; ++axis)
                p[axis] += p[axes + axis] * dt + (axis == 1 ? gravity * dt * dt * 0.5 : 0);
            p[axes + 1] += gravity * dt;
            if (keep != i) std::copy_n(p, stride, &values[keep]);
            keep += stride;
        }
        static_cast<CvArray*>(a[0].obj)->length = int64_t(keep);
    }
    static void moveParticles(const CvValue* a) {
        if (dim(a[3].i, 2, 3) == 2)
            move<2>(a);
        else
            move<3>(a);
    }
    struct Fade {
        double size, endSize;
        uint32_t color, endColor;
        double alpha, endAlpha;
        explicit Fade(const CvValue* a)
            : size(a[0].f), endSize(a[1].f), color(uint32_t(a[2].i)), endColor(uint32_t(a[4].i)),
              alpha(a[3].f), endAlpha(a[5].f) {}
        double sizeAt(double t) const { return size + (endSize - size) * t; }
        double alphaAt(double t) const {
            return std::clamp(alpha * (1 - t) + endAlpha * t, 0., 1.);
        }
        uint32_t colorAt(double t) const {
            if (color == endColor) return color & 0xffffff;
            uint32_t result = 0;
            for (int shift : {16, 8, 0}) {
                const double from = color >> shift & 255, to = endColor >> shift & 255;
                result = result << 8 | uint32_t(std::clamp(from * (1 - t) + to * t + 0.5, 0., 255.));
            }
            return result;
        }
    };
    void particles2D(const CvValue* a) {
        const auto values = particles<2>(a[0]);
        const Fade fade(a + 1);
        for (size_t i = 0; i < values.size(); i += 6) {
            const auto* p = &values[i];
            const double t = std::clamp(p[5] / p[4], 0., 1.), size = fade.sizeAt(t);
            drawing.rect(p[0] - size / 2, p[1] - size / 2, size, size, 0, fade.colorAt(t),
                         fade.alphaAt(t));
        }
    }
    // Particles of game.particles.Effect2D: position, velocity, lifetime, age, angle, spin, scale
    // and a number that picks a frame.
    static constexpr size_t sprayStride = 10;
    static std::span<double> sprayed(const CvValue& array) {
        const auto values = rook::elements<double>(array);
        if (values.size() % sprayStride) throw std::runtime_error("invalid particles");
        return values;
    }
    static void moveSpray(const CvValue* a) {
        const auto values = sprayed(a[0]);
        const double dt = a[1].f;
        const auto s = rook::elements<double>(a[2]);
        if (s.size() != 7 || !(dt >= 0)) throw std::runtime_error("invalid particles");
        const double slow = std::exp(-std::max(0., s[2]) * dt);
        size_t keep = 0;
        for (size_t i = 0; i < values.size(); i += sprayStride) {
            auto* p = &values[i];
            p[5] += dt;
            if (!(p[5] < p[4])) continue;
            double ax = s[0], ay = s[1];
            if (s[3] || s[4]) {
                const double dx = s[5] - p[0], dy = s[6] - p[1], away = std::hypot(dx, dy);
                if (away > 1e-9) {
                    ax += (dx * s[3] - dy * s[4]) / away;
                    ay += (dy * s[3] + dx * s[4]) / away;
                }
            }
            p[2] = (p[2] + ax * dt * 0.5) * slow;
            p[3] = (p[3] + ay * dt * 0.5) * slow;
            p[0] += p[2] * dt;
            p[1] += p[3] * dt;
            p[2] += ax * dt * 0.5;
            p[3] += ay * dt * 0.5;
            p[6] += p[7] * dt;
            if (keep != i) std::copy_n(p, sprayStride, &values[keep]);
            keep += sprayStride;
        }
        static_cast<CvArray*>(a[0].obj)->length = int64_t(keep);
    }
    // Both curves are rows of a place from 0 to 1 and what holds there.
    void drawSpray(const CvValue* a) {
        const auto values = sprayed(a[0]);
        const int64_t image = a[1].i;
        const auto s = rook::elements<double>(a[2]);
        const auto sizes = rook::elements<double>(a[3]), colors = rook::elements<double>(a[4]);
        if (s.size() != 6 || sizes.size() < 2 || sizes.size() % 2 || colors.size() < 5 || colors.size() % 5)
            throw std::runtime_error("invalid particle settings");
        const auto between = [](std::span<const double> curve, size_t stride, double t, double* out) {
            size_t i = 0;
            while (i + stride < curve.size() && curve[i + stride] <= t)
                i += stride;
            const auto* from = &curve[i];
            const auto* to = i + stride < curve.size() ? from + stride : from;
            const double span = to[0] - from[0], k = span > 0 ? std::clamp((t - from[0]) / span, 0., 1.) : 0;
            for (size_t c = 1; c < stride; ++c)
                out[c - 1] = from[c] + (to[c] - from[c]) * k;
        };
        const int columns = dim(int64_t(s[0]), 1, 1024), rows = dim(int64_t(s[1]), 1, 1024), frames = columns * rows;
        int w = 1, h = 1;
        if (image) {
            const auto& picture = drawing.image(image);
            w = picture.width / columns;
            h = picture.height / rows;
            if (!w || !h) throw std::runtime_error("particles have more frames than their image");
        }
        for (size_t i = 0; i < values.size(); i += sprayStride) {
            const auto* p = &values[i];
            const double t = std::clamp(p[5] / p[4], 0., 1.);
            double size, c[4];
            between(sizes, 2, t, &size);
            between(colors, 5, t, c);
            size *= p[8] * s[5];
            if (!(size > 0 && c[3] > 0)) continue;
            const auto byte = [](double v) { return uint32_t(std::clamp(v + 0.5, 0., 255.)); };
            const uint32_t rgb = byte(c[0]) << 16 | byte(c[1]) << 8 | byte(c[2]);
            const double angle = p[6] + (s[4] ? std::atan2(p[3], p[2]) : 0);
            if (!image) {
                const double x = std::cos(angle) * size / 2, y = std::sin(angle) * size / 2;
                drawing.quad({{{p[0] - x + y, p[1] - y - x}, {p[0] + x + y, p[1] + y - x},
                               {p[0] + x - y, p[1] + y + x}, {p[0] - x - y, p[1] - y + x}}}, rgb, c[3]);
                continue;
            }
            // Over the lifetime, one for each particle, or so many in a second.
            const int64_t index = s[2] == 0 ? int64_t(t * frames)
                                  : s[2] == 1 ? int64_t(p[9] * frames)
                                              : int64_t(p[9] * frames + p[5] * s[3]);
            const int frame = int(s[2] == 0 ? std::min<int64_t>(index, frames - 1) : index % frames);
            drawing.sprite(image, {frame % columns * w, frame / columns * h, w, h}, p[0], p[1], size,
                           size * h / w, angle, 0.5, 0.5, false, false, rgb, c[3]);
        }
    }
    // Each point is a place, half a width, a color and its alpha.
    void trail(const CvValue* a) {
        const auto points = rook::elements<double>(a[0]);
        constexpr size_t stride = 5;
        if (points.size() % stride) throw std::runtime_error("invalid trail");
        const size_t count = points.size() / stride;
        castrel::Point2 before[2]{};
        for (size_t i = 0; count > 1 && i < count; ++i) {
            const auto* p = &points[i * stride];
            const auto* from = &points[(i ? i - 1 : 0) * stride];
            const auto* to = &points[std::min(i + 1, count - 1) * stride];
            double x = to[0] - from[0], y = to[1] - from[1];
            const double length = std::hypot(x, y), half = length > 1e-9 ? p[2] / length : 0;
            x *= half;
            y *= half;
            const castrel::Point2 now[2]{{p[0] - y, p[1] + x}, {p[0] + y, p[1] - x}};
            if (i) {
                const auto* q = p - stride;
                const auto mix = [&](int shift) {
                    return ((uint32_t(p[3]) >> shift & 255) + (uint32_t(q[3]) >> shift & 255)) / 2 << shift;
                };
                drawing.quad({before[0], now[0], now[1], before[1]}, mix(16) | mix(8) | mix(0),
                             std::clamp((p[4] + q[4]) / 2, 0., 1.));
            }
            before[0] = now[0];
            before[1] = now[1];
        }
    }
    void particles3D(const CvValue* a) {
        const auto values = particles<3>(a[0]);
        const Fade fade(a + 1);
        auto& world = scene();
        for (size_t i = 0; i < values.size(); i += 8) {
            const auto* p = &values[i];
            const double t = std::clamp(p[7] / p[6], 0., 1.), size = fade.sizeAt(t),
                         alpha = fade.alphaAt(t);
            if (size > 0.0001 && alpha > 0)
                world.billboard({float(p[0]), float(p[1]), float(p[2])}, float(size),
                                glow(fade.colorAt(t), alpha, a[7].i));
        }
    }
    static castrel::Material glow(uint32_t color, double alpha, int64_t texture) {
        castrel::Material material;
        material.albedo = castrel::rgb(color);
        material.opacity = float(alpha);
        material.texture = texture;
        material.alphaMode = castrel::Blend;
        material.castsShadow = false;
        material.unlit = true;
        return material;
    }
    void drawCloud(const CvValue* a) {
        const auto s = rook::elements<double>(a[2]);
        if (s.size() != 14) throw std::runtime_error("invalid particle settings");
        castrel::CloudDraw item{};
        item.time = s[0];
        item.gravity = {float(s[1]), float(s[2]), float(s[3])};
        item.drag = float(s[4]);
        item.size = float(s[5]);
        item.brightness = float(s[6]);
        item.stretch = float(s[7]);
        item.columns = dim(int64_t(s[8]), 1, 1024);
        item.rows = dim(int64_t(s[9]), 1, 1024);
        item.frames = dim(int64_t(s[10]), 0, 2);
        item.speed = float(s[11]);
        item.additive = s[12] != 0;
        item.image = a[1].i;
        scene().drawCloud(a[0].i, std::move(item), rook::elements<double>(a[3]),
                          rook::elements<double>(a[4]), s[13] != 0);
    }
    void billboard(const CvValue* a) {
        scene().billboard(vector(a), float(a[3].f), glow(uint32_t(a[4].i), a[5].f, a[6].i));
    }
    castrel::RenderStats software{};
    castrel::RenderStats stats() const {
        if (gpu) return gpu->stats;
        auto total = scene3d ? scene3d->previewStats : castrel::RenderStats{};
        total.draws += software.draws + drawing.calls;
        total.triangles += software.triangles + drawing.triangleCount;
        total.uploads += drawing.uploads;
        total.uploadBytes += drawing.uploadBytes;
        return total;
    }
    CvValue pull(CvContext* ctx) {
        const auto [x, y, z] = input.pull();
        const CvValue values[]{cv_float(x), cv_float(y), cv_float(z)};
        return cv_array(ctx, 3, values);
    }
    CvValue touches(CvContext* ctx) const {
        std::vector<CvValue> values;
        for (size_t i = 0; i < input.touches.size(); ++i) {
            auto& t = input.touches[i];
            if (!t.active() || panel.blocksTouch(i) || monitor.blocksTouch(i)) continue;
            for (double n : {double(i), double(t.position.x), double(t.position.y),
                             double(t.start.x), double(t.start.y),
                             double(t.held + 2 * t.pressed + 4 * t.released)})
                values.push_back(cv_float(n));
        }
        return cv_array(ctx, int(values.size()), values.data());
    }
    CvValue frameTimes(CvContext* ctx) {
        const auto s = monitor.ask();
        const CvValue values[]{cv_float(s.fps()), cv_float(s.millis),       cv_float(s.slow),
                               cv_float(s.game),  cv_float(s.engine),       cv_float(s.card),
                               cv_float(s.wait),  cv_float(double(s.limit))};
        return cv_array(ctx, int(std::size(values)), values);
    }
    bool debugLook(std::string_view name) {
        static constexpr std::array<std::string_view, 4> names{"", "wireframe", "overdraw",
                                                               "batches"};
        const auto at = std::ranges::find(names, name);
        if (at == names.end())
            throw std::runtime_error(
                "debug.view knows \"wireframe\", \"overdraw\" and \"batches\"");
        if (!gpu) return false;
        gpu->flush();
        gpu->look = castrel::Look(at - names.begin());
        return true;
    }
    std::string deviceText() const {
        std::string text;
        for (const auto& [key, value] : describeDevice())
            text += key + ": " + value + "\n";
        return text;
    }
    CvValue counters(CvContext* ctx) const {
        const auto s = stats();
        const CvValue values[]{cv_int(s.draws),       cv_int(s.triangles), cv_int(s.models),
                               cv_int(s.culled),      cv_int(s.uploads),   cv_int(s.uploadBytes),
                               cv_int(s.shadowDraws), cv_int(s.readbacks)};
        return cv_array(ctx, int(std::size(values)), values);
    }
    Clock::time_point lastPresent;
#ifdef __ANDROID__
    unsigned missedPresents = 0;
#endif
    double elapsedMillis = 0, shaderTime = 0;
    Raster raster;
    Input input;
    // Set while another program shows the picture, which leaves this one without a window to show.
    std::unique_ptr<embed::Guest> guest;
#ifdef CASTREL_DMA_BUF
    std::unique_ptr<castrel::TextureLink> textures;
#endif
    bool offstage() const { return opts.headless || guest; }
    // `rook run` opens the way to the panel. Released games, tests and replays never show it.
    Panel panel{[this] {
                    if (const char* own = SDL_getenv("CASTREL_PANEL"))
                        return std::string_view(own) != "0";
                    return SDL_getenv("ROOK_RUN") && !opts.headless && opts.input.empty();
                }(),
                [this](const char* text) { return device.copy(text); }};
    CvContext* program = nullptr;
    void attach(CvContext* context) override { program = context; }
    Monitor monitor{
        panel.enabled,
        SDL_getenv("CASTREL_DEBUG_REPORT") ? SDL_getenv("CASTREL_DEBUG_REPORT") : "",
        {[this] { return describeDevice(); },
         [this] { return report::warnings(gpu ? gpu->driver() : ""); },
         [this] { return gpu ? gpu->gauge.messages() : std::vector<std::string>{}; },
         [this] { return uint64_t(drawing.memory()); },
         [this](const char* text) { return device.copy(text); },
         [this](const std::string& name, const std::string& data, const std::string& text) {
             return !offstage() && report::share(name, data, text);
         },
         [this] { return gpu.get() ? &gpu->gauge : nullptr; }, [this] { return wantedMillis(); },
         [this] { return gpu && gpu->driver().find("llvmpipe") != std::string::npos; }}};
    double refreshRate() const {
        if (guest) return guest->refresh();
        const auto* mode =
            win ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win.get())) : nullptr;
        return mode ? mode->refresh_rate : 0;
    }
    double wantedMillis() const {
        double wanted = targetFPS > 0 && !opts.headless ? 1000. / targetFPS : 0;
        const double rate = synced || guest ? refreshRate() : 0;
        if (rate > 0) wanted = std::max(wanted, 1000 / rate);
        return wanted;
    }
    std::vector<std::pair<std::string, std::string>> describeDevice() const {
        auto all = report::system();
        const char* driver = SDL_GetCurrentVideoDriver();
        char text[160];
        SDL_snprintf(text, sizeof text,
                     "%dx%d canvas, %dx%d drawn, %.0f Hz, vsync %s, limit %d fps, %s%s", width,
                     height, gpu ? gpu->wide : width, gpu ? gpu->high : height, refreshRate(),
                     synced ? "on" : "off", targetFPS, driver ? driver : "no display",
                     guest           ? ", inside another program"
                     : opts.headless ? ", headless"
                                     : "");
        all.emplace_back("display", text);
        all.emplace_back("renderer", gpu ? "OpenGL" : "software, on the CPU");
        if (gpu) {
            gpu->activate();
            all.emplace_back("GPU", gpu->driver());
            GLint side = 0, samples = 0;
            glGetIntegerv(GL_MAX_TEXTURE_SIZE, &side);
            glGetIntegerv(GL_MAX_SAMPLES, &samples);
            all.emplace_back("GPU limits", "images " + std::to_string(side) + ", samples " +
                                               std::to_string(samples) + ", timing " +
                                               gpu->gauge.reach());
        }
        return all;
    }
    int touchCount() const {
        int count = input.touchCount();
        for (size_t i = 0; i < input.touches.size(); ++i)
            count -= input.touches[i].held && (panel.blocksTouch(i) || monitor.blocksTouch(i));
        return count;
    }
#ifdef __ANDROID__
    ScreenKeyboard keyboard;
#endif
    Bridges bridges{input.messages, opts.headless || !opts.input.empty()};
    std::string bridgeText;
    bool nextMessage(const char* bridge) {
        auto next = bridges.next(bridge);
        if (next) bridgeText = std::move(*next);
        return next.has_value();
    }
    int width = 0, height = 0, scale = 1;
    // The size passed to window(), before Expand grows it.
    int baseWidth = 0, baseHeight = 0;
    uint32_t ink = 0;
    double camX = 0, camY = 0;
    bool live = false;
    uint64_t frame = 0;
    CastrelFrameV1 currentFrame{};
    const void* capability(std::string_view name, uint32_t version) override {
        if (!live || !width || name != CASTREL_FRAME_CAPABILITY ||
            version != CASTREL_FRAME_VERSION)
            return nullptr;
        currentFrame = {sizeof(currentFrame), CASTREL_FRAME_VERSION, frame, 1.0 / fixedHz};
        return &currentFrame;
    }
    Clock::time_point deadline, previous;
    rook::SwapTrust trust;
    int targetFPS = 60, fixedHz = 60, gcBudgetMicros = 250;
    double accumulator = 0;
    // Steps that the clock is ahead of a game that counts the pictures of the display.
    double strayed = 0;
#ifdef __EMSCRIPTEN__
    Clock::time_point presented;
    int webTicks = 0;
    // Display timestamps are steady, unlike the moment a frame happens to run.
    Clock::time_point now() const { return presented; }
#else
    static Clock::time_point now() { return Clock::now(); }
#endif
    bool preserveEdges = false;
    // Set by `rook run --watch`.
    const bool watch = [] {
        const char* value = SDL_getenv("ROOK_WATCH");
        return value && *value && std::string_view(value) != "0";
    }();
    const bool developing = SDL_getenv("ROOK_RUN") != nullptr;
    Clock::time_point nextRefresh;
    int refreshAssets() { return assets.refresh(watch ? &std::cerr : nullptr); }
    void configure(int64_t fps, int64_t hz, bool fullscreen,
                   [[maybe_unused]] bool vsync, bool resizable) {
        resizable |= rotates();
        targetFPS = dim(fps, 0, 1000);
        fixedHz = dim(hz, 1, 1000);
        if (!offstage()) {
#ifdef __EMSCRIPTEN__
            // The page decides the size.
            resizable = true;
#endif
            const bool currentlyResizable = SDL_GetWindowFlags(win.get()) & SDL_WINDOW_RESIZABLE;
            // Some video drivers have a fixed window.
            if (currentlyResizable != resizable) SDL_SetWindowResizable(win.get(), resizable);
            if (fullscreen)
                sdlCheck(SDL_SetWindowFullscreen(win.get(), true));
            setVsync(vsync);
        }
    }
#ifdef __EMSCRIPTEN__
    // Browsers always present on the display's refresh.
    bool synced = true;
#else
    bool synced = false;
#endif
    int swapInterval = 0, requestedInterval = 0;
    bool pacedByDisplay(double rate) const {
        return synced && swapInterval == refreshesPerFrame(rate, targetFPS);
    }
#ifndef __EMSCRIPTEN__
    void swapEvery(int interval) {
        gpu->activate();
        requestedInterval = interval;
        auto apply = [this](int frames) {
            const bool set = SDL_GL_SetSwapInterval(frames);
            int actual = 0;
            const bool known = SDL_GL_GetSwapInterval(&actual);
            if (known) swapInterval = actual;
            else if (set) swapInterval = frames;
            return set && known && swapInterval == frames;
        };
        // Some drivers only accept zero and one. Keep vsync and cap with the timer.
        if (!apply(interval) && interval > 1) apply(1);
        synced = swapInterval > 0;
    }
#endif
    bool setVsync(bool on) {
        if (offstage() || !win) return false;
#ifndef __EMSCRIPTEN__
        if (gpu) {
            swapEvery(on ? std::max(1, refreshesPerFrame(refreshRate(), targetFPS)) : 0);
        } else {
            presenter.setVsync(win.get(), canvas.get(), on);
            synced = presenter.vsync();
            swapInterval = synced ? 1 : 0;
        }
        deadline = Clock::now();
        strayed = 0;
#endif
        return synced == on;
    }
    void setTitle(const char* title) {
        if (win && !offstage()) SDL_SetWindowTitle(win.get(), title);
    }
    bool setWindowSize(int64_t w, int64_t h) {
        [[maybe_unused]] const int nextWidth = dim(w, 1, 8192), nextHeight = dim(h, 1, 8192);
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
        return false;
#else
        if (offstage() || !SDL_SetWindowSize(win.get(), nextWidth, nextHeight)) return false;
        // SDL keeps the size for when the window leaves fullscreen.
        if (fullscreen()) return true;
        SDL_SyncWindow(win.get());
        int actualWidth = 0, actualHeight = 0;
        return SDL_GetWindowSize(win.get(), &actualWidth, &actualHeight) &&
               actualWidth == nextWidth && actualHeight == nextHeight;
#endif
    }
    // SDL lets the player turn an Android window only if it can be resized.
    static bool rotates() { return SDL_GetHintBoolean("CASTREL_ANDROID_ROTATES", false); }
    void scaleMode(std::string_view name) {
        const auto mode = scaleModeNamed(name);
        if (!mode) throw std::runtime_error("expected scale mode fit, integer, stretch, expand or window");
        if (!width) throw std::runtime_error("call window() before using the game API");
        const auto previousMode = std::exchange(input.scaling.mode, *mode);
        try {
            fitCanvas();
        } catch (...) {
            input.scaling.mode = previousMode;
            throw;
        }
        input.remap(offstage() ? nullptr : win.get(), width, height);
    }
    void windowZoom(double zoom) {
        requireScreen();
        if (!(zoom >= 0.5 && zoom <= 4)) throw std::runtime_error("the zoom must be 0.5 to 4");
        input.zoom = zoom;
        input.scaling.unit = input.displayScale * zoom;
        if (input.scaling.mode != ScaleMode::Window) return;
        fitCanvas();
        input.remap(offstage() ? nullptr : win.get(), width, height);
    }
    void createCanvas(int w, int h, Surface& surface, Renderer& software) {
        surface.reset(SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32));
        sdlCheck(surface != nullptr);
        sdlCheck(SDL_SetSurfaceBlendMode(surface.get(), SDL_BLENDMODE_NONE));
        software.reset(SDL_CreateSoftwareRenderer(surface.get()));
        sdlCheck(software != nullptr);
    }
    // How many pixels one unit of the canvas may take, and samples for each pixel.
    double sharpness = 1;
    // Milliseconds that the next frame may wait for input.
    int resting = 0;
    int wantedSamples = 1, madeSamples = 1;
    double worldScale = 1;
    SDL_Point finePixels(SDL_Point size, double limit) {
        if (limit <= 1 || !gpu) return size;
        int w = size.x * scale, h = size.y * scale;
        if (opts.headless && input.scaling.mode == ScaleMode::Window) {
            w = int(std::lround(w * input.zoom));
            h = int(std::lround(h * input.zoom));
        } else if (!opts.headless) {
            if (guest)
                w = input.windowWidth, h = input.windowHeight;
            else
                SDL_GetWindowSizeInPixels(win.get(), &w, &h);
            const auto view = viewport(size.x, size.y, w, h, input.scaling);
            w = view.w;
            h = view.h;
        }
        const double most = std::min(
            {limit, 8192. / size.x, 8192. / size.y,
             std::max(1., std::max(double(w) / size.x, double(h) / size.y))});
        return {std::clamp(w, size.x, int(std::lround(size.x * most))),
                std::clamp(h, size.y, int(std::lround(size.y * most)))};
    }
    void scaleWorld(double factor) {
        if (!(factor >= 0.125 && factor <= 1))
            throw std::runtime_error("world scale must be between 0.125 and 1");
        worldScale = factor;
    }
    void beginUI(double limit, int64_t budget) {
        requireScreen();
        if (drawing.active()) throw std::runtime_error("restore graphics state before drawUI");
        if (!limit) {
            if (budget < 1) throw std::runtime_error("UI pixel budget must be positive");
            limit = std::clamp(std::sqrt(double(budget) / width / height), 1., 16.);
        }
        if (!(limit >= 1 && limit <= 16)) throw std::runtime_error("UI sharpness must be 1 to 16");
        if (!gpu) return;
        const auto fine = finePixels({width, height}, limit);
        const bool direct = !offstage() && opts.screenshot.empty() && !gpu->detached();
        gpu->beginUI(std::max(gpu->wide, fine.x), std::max(gpu->high, fine.y), direct);
        drawing.uiPixels = true;
        drawing.snap = true;
        drawing.curves = false;
    }
    void sharpen(double limit, int64_t samples) {
        requireScreen();
        if (drawing.uiPixels) throw std::runtime_error("change world sharpness before drawUI");
        // Zero keeps the current value.
        if (!limit) limit = sharpness;
        if (!samples) samples = wantedSamples;
        if (!(limit >= 1 && limit <= 16)) throw std::runtime_error("sharpness must be 1 to 16");
        if (samples != 1 && samples != 2 && samples != 4 && samples != 8)
            throw std::runtime_error("smooth edges need 1, 2, 4 or 8 samples");
        sharpness = limit;
        wantedSamples = int(samples);
        fitCanvas();
    }
    void fitCanvas() {
        // A scale mode or zoom change from drawUI takes effect at the next poll.
        if (drawing.uiPixels) return;
        drawing.aligned = input.scaling.mode == ScaleMode::Window;
        const auto size = input.canvasFor(baseWidth, baseHeight);
        auto fine = finePixels(size, sharpness);
        if (gpu && worldScale != 1) {
            fine.x = std::max(1, int(std::lround(fine.x * worldScale)));
            fine.y = std::max(1, int(std::lround(fine.y * worldScale)));
        }
        if (size.x == width && size.y == height &&
            (!gpu || (gpu->wide == fine.x && gpu->high == fine.y && wantedSamples == madeSamples)))
            return;
        requireScreen();
        if (gpu) {
            gpu->resize(size.x, size.y, fine.x, fine.y, wantedSamples);
            madeSamples = wantedSamples;
            drawing.resize(nullptr, size.x, size.y);
        } else {
            Surface surface{nullptr, SDL_DestroySurface};
            Renderer software{nullptr, SDL_DestroyRenderer};
            createCanvas(size.x, size.y, surface, software);
            drawing.resize(software.get(), size.x, size.y);
            render = std::move(software);
            canvas = std::move(surface);
            if (scene3d) scene3d->retarget(canvas.get(), render.get());
        }
        width = size.x;
        height = size.y;
    }
    bool fullscreen() const {
        return win && (SDL_GetWindowFlags(win.get()) & SDL_WINDOW_FULLSCREEN);
    }
    bool setFullscreen(bool on) {
        if (!width) throw std::runtime_error("call window() before using the game API");
        if (offstage()) return false;
        // The window manager may refuse or apply the change later.
        if (!SDL_SetWindowFullscreen(win.get(), on)) return false;
        SDL_SyncWindow(win.get());
        return fullscreen() == on;
    }
    // What the on-screen keyboard covers, without a height while it is closed.
    CvValue keyboardArea(CvContext* ctx) {
        float top = float(height);
        if (opts.headless || !opts.input.empty()) top -= float(std::min(input.keyboard, height));
#ifdef __ANDROID__
        else if (const int covered = keyboard.height(); covered > 0) {
            int w = 0, h = 0;
            SDL_GetWindowSizeInPixels(win.get(), &w, &h);
            top = std::clamp(toCanvas(0, float(h - covered), width, height, w, h, input.scaling).y, 0.f, top);
        }
#endif
        const CvValue values[]{cv_float(0), cv_float(top), cv_float(width), cv_float(float(height) - top)};
        return cv_array(ctx, 4, values);
    }
    void keyboardPan([[maybe_unused]] bool on) {
        requireScreen();
#ifdef __ANDROID__
        if (opts.input.empty()) {
            keyboard.pan(on);
            input.pans = on;
        }
#endif
    }
    CvValue safeArea(CvContext* ctx) {
        SDL_Rect area;
        SDL_FPoint from{0, 0}, to{float(width), float(height)};
        bool known = !offstage() && SDL_GetWindowSafeArea(win.get(), &area);
#ifdef __EMSCRIPTEN__
        if (known) castrelWebSafeArea(&area);
#endif
#ifdef __ANDROID__
        if (known && fullscreen()) {
            int w = 0, h = 0;
            SDL_GetWindowSize(win.get(), &w, &h);
            const auto sides = keyboard.cutout();
            auto inWindow = [&](int pixels) { return int(std::ceil(float(pixels) / input.density)); };
            area = {inWindow(sides[0]), inWindow(sides[1]), w - inWindow(sides[0]) - inWindow(sides[2]),
                    h - inWindow(sides[1]) - inWindow(sides[3])};
        }
#endif
        if (known && area.w > 0 && area.h > 0) {
            // The window may have changed since the last poll.
            int w = 0, h = 0;
            SDL_GetWindowSize(win.get(), &w, &h);
            const float scale = input.density;
            auto map = [&](int x, int y) {
                return toCanvas(x * scale, y * scale, width, height, int(std::lround(w * scale)),
                                int(std::lround(h * scale)), input.scaling);
            };
            const auto a = map(area.x, area.y), b = map(area.x + area.w, area.y + area.h);
            from = {std::clamp(a.x, 0.f, to.x), std::clamp(a.y, 0.f, to.y)};
            to = {std::clamp(b.x, from.x, to.x), std::clamp(b.y, from.y, to.y)};
        }
        const CvValue values[]{cv_float(from.x), cv_float(from.y), cv_float(to.x - from.x),
                               cv_float(to.y - from.y)};
        return cv_array(ctx, 4, values);
    }
    int steps(bool paused) {
        const auto now = this->now();
        // Replays and headless simulations use one tick per presented frame.
        bool deterministic = opts.headless || !opts.input.empty();
        if (paused || !frame || deterministic) {
            previous = deadline = now;
            accumulator = 0;
            preserveEdges = false;
            return paused ? 0 : 1;
        }
        double due = std::chrono::duration<double>(now - previous).count() * fixedHz;
#ifdef __EMSCRIPTEN__
        // An integral number of fixed steps fits each scheduled frame. Preserve
        // the elapsed-time accumulator for uncapped and fractional rates.
        if (webTicks > 0 && targetFPS > 0 && fixedHz % targetFPS == 0 && now != previous)
            due = double(webTicks) * (fixedHz / targetFPS);
#endif
#ifndef __EMSCRIPTEN__
        // The display shows its pictures more evenly than this program wakes up. So count them, and
        // let the clock only correct the difference that adds up.
        double rate = 0, pictures = 0;
        if (guest && guestTicks) {
            rate = guestRate;
            pictures = guestTicks;
        } else if (!guest && synced) {
            rate = refreshRate();
            if (pacedByDisplay(rate)) pictures = std::max(1., std::round(due / fixedHz * rate));
        }
        if (pictures > 0) {
            double counted = pictures * fixedHz / rate;
            strayed = rook::settle(strayed) + due - counted;
            if (std::abs(strayed) > 4) strayed = std::copysign(1.5, strayed);
            if (std::abs(strayed) >= 1.5 && counted + std::copysign(1., strayed) >= 0) {
                counted += std::copysign(1., strayed);
                strayed -= std::copysign(1., strayed);
            }
            due = counted;
        }
#endif
        // A display close to the simulation rate would otherwise drift between zero and two
        // steps per frame, which is visible as stutter.
        if (const double whole = std::round(due); whole > 0 && std::abs(due - whole) < 0.05 * whole)
            due = whole;
        accumulator += due;
        previous = now;
        int count = int(std::min(8., accumulator));
        accumulator -= std::floor(accumulator);
        preserveEdges = count == 0;
        stepped += uint32_t(count);
        return count;
    }
    explicit Game(const Options& o)
        : opts(o), device(o.headless || !o.input.empty()), audio(o.headless), assets(o.assets, drawing, audio, fonts, documents, shading,
                                             [this]() -> castrel::Scene& { return scene(); }),
          input(o.input) {
        if (o.renderer != "auto" && o.renderer != "gl" && o.renderer != "software")
            throw std::runtime_error("expected --renderer auto, gl or software");
        if (!o.headless && o.input.empty()) guest = embed::Guest::open();
    }
    CvNative resolve(std::string_view name) override;
    bool cursorShown = true, cursorHeld = false, panelShown = false;
    void cursor(bool visible, bool relative) {
        cursorShown = visible;
        cursorHeld = relative;
        applyCursor();
    }
    void applyCursor() {
        if (opts.headless || !opts.input.empty()) return;
        const bool visible = cursorShown || panel.visible(), relative = cursorHeld && !panel.visible();
        if (guest) {
            input.hostRelative = relative;
            guest->cursor(visible, relative);
            return;
        }
        sdlCheck(SDL_SetWindowRelativeMouseMode(win.get(), relative));
        sdlCheck(visible ? SDL_ShowCursor() : SDL_HideCursor());
    }
    double measure(const CvValue* a) {
        auto result = fonts.layout(a[0].i, a[1].i, cv_chars(a[2]), a[3].f, false, 0, 0, 0, 0, 1,
                                   {a[5].f, a[6].f}, -1, {bool(a[7].i), 0, 0, 0});
        if (a[4].i == 3) return result.ascent;
        if (a[4].i == 0) return result.width;
        if (a[4].i == 1) return result.height;
        return result.lines;
    }
    void typeset(const CvValue* a) {
        fonts.layout(a[0].i, a[1].i, cv_chars(a[2]), a[3].f, true, a[4].f, a[5].f, a[6].i,
                     uint32_t(a[7].i), a[8].f, {a[9].f, a[10].f}, a[11].i,
                     {bool(a[12].i), a[13].f, uint32_t(a[14].i), a[15].f});
    }
    void path(const CvValue* a) {
        const auto commands = rook::elements<double>(a[0]);
        const auto paint = rook::elements<double>(a[4]);
        if (!(a[1].f >= 0 && a[1].f <= 1.e6)) throw std::runtime_error("invalid line thickness");
        drawing.path(commands, a[1].f, uint32_t(a[2].i), a[3].f, paint);
    }
    // The places of children, by layer and then by height for those that ask.
    CvValue order(CvContext* ctx, const CvValue* a) {
        const auto layers = rook::elements<int64_t>(a[0]);
        const auto heights = rook::elements<double>(a[1]);
        std::vector<int64_t> places(layers.size());
        std::iota(places.begin(), places.end(), 0);
        std::ranges::stable_sort(places, [&](int64_t x, int64_t y) {
            const auto i = size_t(x), j = size_t(y);
            if (layers[i] != layers[j]) return layers[i] < layers[j];
            return i < heights.size() && j < heights.size() && heights[i] < heights[j];
        });
        std::vector<CvValue> values;
        for (const auto place : places)
            values.push_back(cv_int(place));
        return cv_array(ctx, int(values.size()), values.data());
    }
    std::unique_ptr<SDL_Cursor, decltype(&SDL_DestroyCursor)> pointer{nullptr, SDL_DestroyCursor};
    void cursorShape(const std::string& name) {
        static const std::map<std::string, SDL_SystemCursor> shapes{
            {"default", SDL_SYSTEM_CURSOR_DEFAULT},      {"text", SDL_SYSTEM_CURSOR_TEXT},
            {"wait", SDL_SYSTEM_CURSOR_WAIT},            {"cross", SDL_SYSTEM_CURSOR_CROSSHAIR},
            {"hand", SDL_SYSTEM_CURSOR_POINTER},         {"move", SDL_SYSTEM_CURSOR_MOVE},
            {"forbidden", SDL_SYSTEM_CURSOR_NOT_ALLOWED}, {"resize-x", SDL_SYSTEM_CURSOR_EW_RESIZE},
            {"resize-y", SDL_SYSTEM_CURSOR_NS_RESIZE},   {"resize-down", SDL_SYSTEM_CURSOR_NWSE_RESIZE},
            {"resize-up", SDL_SYSTEM_CURSOR_NESW_RESIZE}};
        requireScreen();
        const auto it = shapes.find(name);
        if (it == shapes.end()) throw std::runtime_error("unknown cursor: " + name);
        if (guest) guest->cursor(name);
        if (offstage() || !opts.input.empty()) return;
        decltype(pointer) next{SDL_CreateSystemCursor(it->second), SDL_DestroyCursor};
        if (!next) return;
        SDL_SetCursor(next.get());
        pointer = std::move(next);
    }
    void cursorImage(const CvValue* a) {
        requireScreen();
        if (!a[0].i) {
            if (guest) guest->cursor("default");
            if (!pointer) return;
            SDL_SetCursor(SDL_GetDefaultCursor());
            pointer.reset();
            return;
        }
        const auto& image = drawing.image(a[0].i);
        const SDL_Rect from{dim(a[1].i, 0, 8192), dim(a[2].i, 0, 8192), dim(a[3].i, 1, 256),
                            dim(a[4].i, 1, 256)};
        const int zoom = dim(a[7].i, 1, 16);
        if (from.x + from.w > image.width || from.y + from.h > image.height)
            throw std::runtime_error("cursor outside image");
        if (from.w * zoom > 256 || from.h * zoom > 256)
            throw std::runtime_error("a cursor can have up to 256 x 256 pixels");
        if (a[5].i < 0 || a[6].i < 0 || a[5].i >= from.w || a[6].i >= from.h)
            throw std::runtime_error("the point of a cursor lies outside its image");
        if (opts.headless || !opts.input.empty()) return;
        const auto pixels = image.pixels.empty() ? gpu->read(a[0].i, image.width, image.height)
                                                 : image.pixels;
        Surface picture{SDL_CreateSurface(from.w * zoom, from.h * zoom, SDL_PIXELFORMAT_RGBA32),
                        SDL_DestroySurface};
        sdlCheck(picture != nullptr);
        for (int y = 0; y < picture->h; ++y)
            for (int x = 0; x < picture->w; ++x) {
                const size_t at = (size_t(from.y + y / zoom) * size_t(image.width) + size_t(from.x + x / zoom)) * 4;
                std::copy_n(&pixels[at], 4,
                            static_cast<uint8_t*>(picture->pixels) + y * picture->pitch + x * 4);
            }
        const SDL_Point point{int(a[5].i) * zoom + zoom / 2, int(a[6].i) * zoom + zoom / 2};
        if (guest) {
            embed::Picture shape{picture->w, picture->h, point.x, point.y, {}};
            for (int y = 0; y < picture->h; ++y) {
                const auto* row = static_cast<const uint8_t*>(picture->pixels) + y * picture->pitch;
                shape.rgba.insert(shape.rgba.end(), row, row + picture->w * 4);
            }
            guest->cursor(shape);
            return;
        }
        decltype(pointer) next{SDL_CreateColorCursor(picture.get(), point.x, point.y), SDL_DestroyCursor};
        // Some systems have no pointer.
        if (!next) return;
        SDL_SetCursor(next.get());
        pointer = std::move(next);
    }
    void polygon(CvValue coords, uint32_t rgb, double alpha) {
        const auto values = rook::elements<double>(coords);
        if (values.size() < 6 || values.size() > 2048 || values.size() % 2)
            throw std::runtime_error("expected 3..1024 pairs of coordinates");
        std::vector<castrel::Point2> points;
        points.reserve(values.size() / 2);
        for (size_t i = 0; i < values.size(); i += 2) {
            if (!(std::abs(values[i]) <= 1.e7 && std::abs(values[i + 1]) <= 1.e7))
                throw std::runtime_error("invalid polygon coordinate");
            points.push_back({values[i], values[i + 1]});
        }
        drawing.polygon(points, rgb, alpha);
    }
    void sprite(const CvValue* a) {
        SDL_Rect source{dim(a[1].i, 0, 8192), dim(a[2].i, 0, 8192), dim(a[3].i, 1, 8192),
                        dim(a[4].i, 1, 8192)};
        drawing.sprite(a[0].i, source, a[5].f, a[6].f, a[7].f, a[8].f, a[9].f, a[10].f, a[11].f,
                       a[12].i, a[13].i, a[14].i, a[15].f);
    }
    void sprites(const CvValue* a) {
        const auto items = rook::elements<double>(a[1]);
        const auto regions = rook::elements<int64_t>(a[2]);
        if (items.size() % castrel::Canvas::spriteStride || regions.size() % 4)
            throw std::runtime_error("invalid sprites");
        drawing.sprites(a[0].i, items, regions, a[3].f, a[4].f);
    }
    // Whether a pause ended before the game could see it, or began during present().
    bool interrupted = false, leaving = false;
    void recoverGraphics() {
        if (!gpu || !gpu->recoverable) return;
        if (const char* at = SDL_GetHint("CASTREL_LOSE_CONTEXT");
            at && frame && std::to_string(frame) == at)
            gpu->loseContext();
        if (!gpu->lost()) return;
        SDL_Log("Castrel: restoring graphics after losing the OpenGL context");
#ifdef CASTREL_DMA_BUF
        for (auto& [id, entry] : embeddings) {
            if (!entry->textures) continue;
            entry->host.offerTextures(false);
            entry->host.release();
            if (entry->image) drawing.release(std::exchange(entry->image, 0));
            castrel::LostNames names;
            entry->textures.reset();
        }
#endif
        gpu->recover();
        drawing.restore();
        shading.restore();
        if (scene3d) scene3d->restore();
        if (effects) effects->restore();
#ifndef __EMSCRIPTEN__
        swapInterval = 0;
        setVsync(requestedInterval > 0);
#endif
        restored = true;
        ++generation;
    }
    int64_t generation = 0;
    bool restored = false;
    void poll() {
        interrupted = false;
        if (std::exchange(leaving, false)) {
            if (gpu) gpu->resumeWorld();
            drawing.uiPixels = false;
            return;
        }
        restored = false;
        if (gpu) gpu->attach();
        const bool wasSuspended = input.suspended();
        auto read = [&] {
            input.poll(offstage() ? nullptr : win.get(), baseWidth, baseHeight, frame, live, preserveEdges);
            // The game still has to hear of a pause that ended inside the poll.
            interrupted |= input.resumed && !wasSuspended;
        };
        read();
        // Run one more frame for the game's pause handlers. The next poll blocks until the
        // surface is back. Without a usable context, wait here and report the pause late.
        while (gpu && input.suspended() && !gpu->detach() && live)
            read();
        recoverGraphics();
        if (opts.frames && frame >= opts.frames) live = false;
        // Keep the last frame for the screenshot when no other will be drawn.
        if (live) {
            if (gpu) gpu->resumeWorld();
            drawing.uiPixels = false;
            fitCanvas();
        }
        if (width) panel.update(input, width, height, preserveEdges);
        if (width) monitor.update(input, width, height, preserveEdges);
        if (panel.visible() != panelShown) {
            panelShown = panel.visible();
            applyCursor();
        }
        if (panelShown && cursorHeld) input.dx = input.dy = 0;
        if (input.resumed) {
            // SDL may have blocked the entire game thread during the pause.
            previous = lastPresent = deadline = now();
            accumulator = elapsedMillis = 0;
            preserveEdges = false;
            monitor.skip();
        }
        if (watch && Clock::now() >= nextRefresh) {
            assets.refresh(&std::cerr, true);
            nextRefresh = Clock::now() + std::chrono::milliseconds(125);
        }
    }
    bool wantsCompute = false;
    void enableCompute() {
        if (width) throw std::runtime_error("call shader.enableCompute() before window()");
        wantsCompute = true;
    }
    bool supports(const std::string& feature) const {
        if (feature == "kernels") return true;
        if (feature == "compute") return shading.computes();
        throw std::runtime_error("unknown shader feature '" + feature +
                                 "'. There are kernels and compute");
    }
    int64_t createImage(int64_t w, int64_t h) {
        castrel::Bitmap bitmap;
        bitmap.width = dim(w, 1, 8192);
        bitmap.height = dim(h, 1, 8192);
        bitmap.pixels.resize(size_t(w) * size_t(h) * 4);
        return drawing.upload(std::move(bitmap));
    }
    // A round spot that fades to its edge.
    int64_t soft = 0;
    int64_t softSpot() {
        if (soft) return soft;
        castrel::Bitmap spot;
        spot.width = spot.height = 64;
        spot.pixels.assign(64 * 64 * 4, 255);
        for (int i = 0; i < 64 * 64; ++i) {
            const double x = (i % 64 - 31.5) / 32, y = (i / 64 - 31.5) / 32, k = std::max(0., 1 - x * x - y * y);
            spot.pixels[size_t(i) * 4 + 3] = uint8_t(k * k * 255 + 0.5);
        }
        return soft = drawing.upload(std::move(spot));
    }
    bool pathHas(const CvValue* a) const {
        return castrel::inPath(rook::elements<double>(a[0]), {a[1].f, a[2].f});
    }
    std::string dropped(int64_t index) const {
        return index >= 0 && size_t(index) < input.dropped.size() ? input.dropped[size_t(index)] : std::string{};
    }
    CvValue dropRead(CvContext* ctx, int64_t index) {
        const auto path = dropped(index);
        size_t size = 0;
        void* data = path.empty() ? nullptr : SDL_LoadFile(path.c_str(), &size);
        if (!data) throw std::runtime_error("cannot read the dropped file: " + path);
        const auto result = cv_bytes(ctx, size, static_cast<const uint8_t*>(data));
        SDL_free(data);
        return result;
    }
    CvValue encodeImage(CvContext* ctx, const CvValue* a) {
        const auto file = castrel::encodePng(int(a[0].i), int(a[1].i), picture(a));
        return cv_bytes(ctx, file.size(), file.data());
    }
    // A width, a height and as many pixels.
    static const uint8_t* picture(const CvValue* a) {
        const auto need = size_t(dim(a[0].i, 1, 8192)) * size_t(dim(a[1].i, 1, 8192)) * 4;
        if (cv_bytes_size(a[2]) != need) throw std::runtime_error("an image needs four bytes for each pixel");
        return cv_bytes_data(a[2]);
    }
    int64_t pictureImage(const CvValue* a, int64_t replace) {
        const auto* pixels = picture(a);
        castrel::Bitmap bitmap{int(a[0].i), int(a[1].i), {pixels, pixels + cv_bytes_size(a[2])}};
        return drawing.upload(std::move(bitmap), replace);
    }
    // The size as two numbers and the pixels, or only the problem.
    static CvValue decodeImage(CvContext* ctx, CvValue data) {
        std::vector<uint8_t> reply;
        try {
            const auto image = castrel::decodeImage({cv_bytes_data(data), cv_bytes_size(data)});
            for (const int side : {image.width, image.height})
                for (int shift = 0; shift < 32; shift += 8)
                    reply.push_back(uint8_t(side >> shift));
            reply.insert(reply.end(), image.pixels.begin(), image.pixels.end());
        } catch (const std::exception& error) {
            const std::string_view text = error.what();
            reply.assign(4, 0);
            reply.insert(reply.end(), text.begin(), text.end());
        }
        return cv_bytes(ctx, reply.size(), reply.data());
    }
    CvValue targetPixels(CvContext* ctx, int64_t id) {
        const auto pixels = filters().pixels(id);
        return cv_bytes(ctx, pixels.size(), pixels.data());
    }
    int64_t modelBytes(CvValue data) {
        const auto* bytes = cv_bytes_data(data);
        return scene().upload(castrel::parseModel({bytes, bytes + cv_bytes_size(data)}));
    }
    size_t part(int64_t id, int64_t index) {
        if (index < 0 || size_t(index) >= scene().model(id).parts.size())
            throw std::runtime_error("invalid model part");
        return size_t(index);
    }
    CvValue partBounds(CvContext* ctx, int64_t id, int64_t index) {
        const auto b = scene().partBounds(id, part(id, index));
        return floats(ctx, std::array{b.center.x, b.center.y, b.center.z, b.radius});
    }
    std::string look(int64_t id, int64_t index) {
        const auto& looks = scene().model(id).motion->looks;
        return index >= 0 && size_t(index) < looks.size() ? looks[size_t(index)] : "";
    }
    const castrel::Clip& clip(int64_t id, int64_t index) {
        const auto clips = scene().clips(id);
        if (index < 0 || size_t(index) >= clips.size()) throw std::runtime_error("invalid animation clip");
        return *clips[size_t(index)];
    }
    void stand(const CvValue* a) {
        std::vector<castrel::Layer> layers;
        const float amount = float(a[5].f);
        if (*cv_chars(a[1])) {
            layers.push_back({cv_chars(a[1]), float(a[2].f), 1 - amount});
            if (amount > 0) layers.push_back({cv_chars(a[3]), float(a[4].f), amount});
        }
        scene().pose(a[0].i, std::move(layers));
    }
    // A name on each line, with a time, a weight and a node or -1 for each.
    void poses(const CvValue* a) {
        const auto numbers = rook::elements<double>(a[2]);
        std::string_view names = cv_chars(a[1]);
        std::vector<castrel::Layer> layers;
        for (size_t i = 0; i + 2 < numbers.size(); i += 3) {
            const auto end = names.find('\n');
            if (end == names.npos) throw std::runtime_error("invalid layers of a pose");
            layers.push_back({std::string(names.substr(0, end)), float(numbers[i]), float(numbers[i + 1]), int(numbers[i + 2])});
            names.remove_prefix(end + 1);
        }
        scene().pose(a[0].i, std::move(layers));
    }
    std::string shapes(int64_t id) {
        std::string result;
        for (const auto& name : scene().shapes(id))
            result += name + '\n';
        return result;
    }
    int64_t merge(const CvValue* a) {
        const auto numbers = rook::elements<double>(a[1]);
        std::vector<castrel::Matrix> places(numbers.size() / 16);
        for (size_t i = 0; i < places.size() * 16; ++i)
            places[i / 16].v[i % 16] = float(numbers[i]);
        return scene().merge(rook::elements<int64_t>(a[0]), places);
    }
    void sway(const CvValue* a) {
        const auto place = rook::elements<double>(a[2]);
        if (place.size() != 16) throw std::runtime_error("a transform has sixteen numbers");
        castrel::Matrix matrix;
        std::ranges::transform(place, matrix.v.begin(), [](double v) { return float(v); });
        scene().sway(a[0].i, a[1].i, matrix, float(a[3].f), rook::elements<double>(a[4]));
    }
    CvValue nodePlace(CvContext* ctx, int64_t id, int64_t index) {
        modelNode(id, index);
        return floats(ctx, scene().model(id).places[size_t(index)].v);
    }
    int64_t targetImage(int64_t id) {
        if (!filters().image(id)) {
            const auto [w, h] = filters().size(id);
            const auto image = createImage(w, h);
            filters().publish(id, image);
        }
        return filters().image(id);
    }
    void openGL(const char* title) {
#ifndef __EMSCRIPTEN__
        if (wantsCompute) {
            try {
                return openGL(title, true);
            } catch (const std::runtime_error& error) {
                gpu.reset();
                win.reset();
                if (opts.renderStats)
                    std::cerr << "Castrel without compute shaders: " << error.what() << "\n";
            }
        }
#endif
        openGL(title, false);
    }
    void openGL(const char* title, bool compute) {
        OffscreenDevice device;
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
        sdlCheck(SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES));
        sdlCheck(SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3));
        sdlCheck(SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, compute ? 1 : 0));
#ifdef __EMSCRIPTEN__
        // Yield explicitly via requestAnimationFrame in present() instead of SDL's setTimeout(0).
        SDL_SetHint(SDL_HINT_EMSCRIPTEN_ASYNCIFY, "0");
        sdlCheck(SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0));
        sdlCheck(SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0));
#endif
#else
        sdlCheck(SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE));
        sdlCheck(SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, compute ? 4 : 3));
        sdlCheck(SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3));
#endif
        sdlCheck(SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1));
        int zoom = opts.headless ? 1 : scale;
        Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_HIGH_PIXEL_DENSITY | (offstage() ? SDL_WINDOW_HIDDEN : 0) |
                       (rotates() ? SDL_WINDOW_RESIZABLE : 0);
#ifdef __EMSCRIPTEN__
        flags |= SDL_WINDOW_RESIZABLE;
#endif
        // Fields show the words that an input method puts together.
        SDL_SetHint(SDL_HINT_IME_IMPLEMENTED_UI, "composition");
        win.reset(SDL_CreateWindow(title, width * zoom, height * zoom, flags));
        sdlCheck(win != nullptr);
        if (!offstage())
            SDL_SetWindowPosition(win.get(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        gpu = std::make_unique<castrel::Device>(win.get(), width, height, compute);
#ifdef __ANDROID__
        SDL_Log("CastrelAndroid: OpenGL renderer: %s", gpu->driver().c_str());
#endif
        if (opts.renderStats) std::cerr << "Castrel OpenGL: " << gpu->driver() << "\n";
    }
    void open(const CvValue* a) {
        if (width) throw std::runtime_error("window already open");
        width = baseWidth = dim(a[0].i);
        height = baseHeight = dim(a[1].i);
        scale = dim(a[3].i, 1, 16);
        if (width * scale > 8192 || height * scale > 8192)
            throw std::runtime_error("scaled window exceeds 8192 pixels");
        const bool tryGL = opts.renderer == "gl" || (opts.renderer == "auto" && !opts.headless);
        if (!opts.headless || tryGL) {
            // SDL's offscreen driver can create a desktop GL context with EGL.
            // Respect a host's video driver selection and any active SDL window.
            const bool offscreen = opts.headless && !SDL_WasInit(SDL_INIT_VIDEO) &&
                                   !SDL_GetHint(SDL_HINT_VIDEO_DRIVER) && !SDL_getenv("DISPLAY") &&
                                   !SDL_getenv("WAYLAND_DISPLAY");
            if (offscreen)
                SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_DEFAULT);
            bool result = SDL_InitSubSystem(SDL_INIT_VIDEO);
            if (offscreen) SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
            if (!result)
                throw std::runtime_error("video unavailable, try --headless --renderer software: " +
                                         std::string(SDL_GetError()));
            video.initialized = true;
        }
        if (guest) {
            // Its window never has the focus, and the host says when gamepads belong to the game.
            SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
            input.guest = guest.get();
        }
        if (!opts.headless) input.start();
        if (tryGL) {
            try {
                openGL(cv_chars(a[2]));
            } catch (const std::runtime_error& error) {
                win.reset();
                if (opts.renderer == "gl")
                    throw std::runtime_error(std::string("OpenGL 3.3 unavailable: ") +
                                             error.what());
#ifdef __ANDROID__
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "CastrelAndroid: using the software renderer: %s", error.what());
#endif
                if (opts.renderStats)
                    std::cerr << "Castrel using the software renderer: " << error.what() << '\n';
            }
        }
        if (!gpu) {
            if (!offstage()) {
                win.reset(SDL_CreateWindow(cv_chars(a[2]), width * scale, height * scale,
                                           rotates() ? SDL_WINDOW_RESIZABLE : 0));
                sdlCheck(win != nullptr);
                SDL_SetWindowPosition(win.get(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
            }
            createCanvas(width, height, canvas, render);
        }
#ifdef __ANDROID__
        // Keep the system bars off the game canvas in landscape.
        if (win && !offstage()) sdlCheck(SDL_SetWindowFullscreen(win.get(), true));
#endif
        shading.open(
            gpu.get(),
            [this](int64_t id) {
                const auto& image = drawing.image(id);
                return castrel::rksl::Picture{image.width, image.height, image.pixels.data()};
            },
            [this](int64_t id, const std::vector<uint8_t>& rgba) {
                const auto& image = drawing.image(id);
                castrel::Bitmap bitmap;
                bitmap.width = image.width;
                bitmap.height = image.height;
                bitmap.pixels = rgba;
                drawing.update(id, bitmap, {0, 0, image.width, image.height});
            });
        if (gpu) gpu->shading = &shading;
        drawing.open(gpu.get(), render.get(), width, height);
        if (!offstage()) {
            input.attach(win.get());
            // A custom loop may never call configure().
            setVsync(true);
        }
        if (guest) {
            guest->describe(cv_chars(a[2]), width, height);
#ifdef CASTREL_DMA_BUF
            if (gpu) textures = castrel::TextureLink::connect(*gpu, *guest);
#endif
        }
        live = true;
#ifdef __EMSCRIPTEN__
        presented = Clock::now();
#endif
        lastPresent = deadline = now();
        poll();
    }
    double heldFor(const char* name) const {
        const auto key = keyName(name);
        return blocked(key) ? 0 : double(input.heldSteps(key)) / fixedHz;
    }
    std::set<std::string> misspelled;
    void checkKey(const std::string& name) {
        if (!knownKey(name) && misspelled.insert(name).second)
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Castrel: no key is named \"%s\", so this binding never fires", name.c_str());
    }
    bool blocked(const std::string& key) const {
        return panel.blocks(input, key) || monitor.blocks(input, key);
    }
    uint64_t guestTag() const { return uint64_t(guest->began()) << 32 | stepped; }
    SDL_Rect previewArea(SDL_Point picture) const {
        return previewViewport(width, height, {input.windowWidth, input.windowHeight}, picture, input.scaling);
    }
    void stageGuest() {
        const auto picture = guest->pictureSize();
        const auto view = previewArea(picture);
#ifdef CASTREL_DMA_BUF
        if (textures) {
            if (textures->stage(*guest, picture, view, guestTag())) return;
            textures.reset();
        }
#endif
        gpu->stage(picture.x, picture.y, view, guestTag());
    }
    void publish(std::chrono::nanoseconds patience) {
        const auto room = [this](int w, int h) { return guest->draw(w, h); };
        if (gpu) {
#ifdef CASTREL_DMA_BUF
            if (textures) {
                if (textures->publish(*guest, patience)) return;
                textures.reset();
                guest->retryPicture();
            }
#endif
            gpu->collect(uint64_t(std::max<int64_t>(0, patience.count())), room, [this](int w, int h, uint64_t tag) {
                guest->publish(w, h, uint32_t(tag >> 32), uint32_t(tag));
            });
            return;
        }
        if (!guest->wantsPicture(Clock::now())) return;
        const auto [w, h] = guest->pictureSize();
        auto* rows = room(w, h);
        if (!rows) return;
        Surface frame{SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, rows, w * 4), SDL_DestroySurface};
        sdlCheck(frame && Presenter::blit(frame.get(), canvas.get(), previewArea({w, h})));
        for (size_t i = 3; i < size_t(w) * size_t(h) * 4; i += 4)
            rows[i] = 255;
        guest->publish(w, h, guest->began(), stepped);
    }
    bool guestMuted = false;
    uint32_t stepped = 0, guestTicks = 0;
    double guestRate = 0;
    void showGuest() {
        using namespace std::chrono;
        if (guest->muted() != guestMuted) audio.mute(guestMuted = !guestMuted);
        guest->describe("", width, height);
        const nanoseconds period(targetFPS > 0 ? 1000000000 / targetFPS : 0);
        // Whole pictures of the host for each frame, such as two on a display with 120 Hz.
        guestRate = guest->refresh();
        const int pictures = refreshesPerFrame(guestRate, targetFPS);
        guest->pace(uint32_t(pictures));
        guestTicks = 0;
        const auto early = frameDeadline(deadline, Clock::now(), rook::ahead(period));
        deadline = frameDeadline(deadline, Clock::now(), period);
        // Drawing the next frame can start before the GPU has finished this one.
        publish(targetFPS > 0 ? duration_cast<nanoseconds>(deadline - Clock::now()) : nanoseconds(0));
        if (pictures > 0) {
            const auto ticks = guest->follow(lastPresent + period * 2, uint32_t(pictures));
            const auto now = Clock::now();
            if (followsHost(guestRate, ticks, now - lastPresent, early - now, period)) {
                guestTicks = ticks;
                // Keep the timer running even when the editor wakes us slightly early.
                deadline = std::max(early, now);
            } else {
                deadline = std::max(deadline, now);
            }
        }
        if (!guestTicks) {
            if (targetFPS > 0) std::this_thread::sleep_until(deadline);
            // Discard ticks that came in during the sleep.
            guest->follow(Clock::now(), 0);
        }
        if (!guest->held()) return;
        const auto heldAt = Clock::now();
        audio.hold(true);
        while (live && guest->held()) {
            if (gpu) publish(nanoseconds(0));
            SDL_Event event;
            while (SDL_PollEvent(&event))
                if (event.type == SDL_EVENT_QUIT) live = false;
            if (guest->gone()) live = false;
            const auto size = guest->size();
            if (guest->wantsPicture(Clock::now(), true)) {
                input.windowWidth = size.x;
                input.windowHeight = size.y;
                if (gpu) stageGuest();
                publish(milliseconds(100));
            }
            std::this_thread::sleep_for(milliseconds(4));
        }
        audio.hold(false);
        monitor.skip(Clock::now() - heldAt);
        // One step after another takes as long as usual for the game.
        deadline = lastPresent = Clock::now() - period;
        previous = Clock::now() - nanoseconds(1000000000 / fixedHz);
        accumulator = strayed = 0;
        guestTicks = 0;
    }
    // Programs that show the pictures of other games.
    struct Embedding {
        embed::Host host;
#ifdef CASTREL_DMA_BUF
        std::unique_ptr<castrel::TextureLink> textures;
#endif
        bool shared = false;
        int64_t image = 0;
        int width = 0, height = 0, age = 0;
        int displayWidth = 0, displayHeight = 0;
        uint32_t number = 0, steps = 0;
        std::unique_ptr<SDL_Cursor, decltype(&SDL_DestroyCursor)> pointer{nullptr, SDL_DestroyCursor};
    };
    std::map<int64_t, std::unique_ptr<Embedding>> embeddings;
    int64_t nextEmbedding = 0;
    int64_t createEmbedding() {
        auto entry = std::make_unique<Embedding>();
#ifdef CASTREL_DMA_BUF
        if (gpu) entry->textures = castrel::TextureLink::listen(*gpu, entry->host);
#endif
        embeddings.emplace(++nextEmbedding, std::move(entry));
        return nextEmbedding;
    }
    static void launchedEmbedding() { embed::Host::launched(); }
    Embedding& embedding(int64_t id) {
        const auto found = embeddings.find(id);
        if (found == embeddings.end()) throw std::runtime_error("this game is no longer shown here");
        return *found->second;
    }
    void freeEmbedding(int64_t id) {
        auto& it = embedding(id);
        if (it.image) drawing.release(it.image);
        if (it.pointer) SDL_SetCursor(SDL_GetDefaultCursor());
        embeddings.erase(id);
    }
    int64_t embeddingImage(int64_t id) {
        return embedding(id).image;
    }
    void takeEmbeddings() {
        for (auto& [id, entry] : embeddings) {
            auto& it = *entry;
#ifdef CASTREL_DMA_BUF
            if (it.textures && it.textures->waiting(it.host)) continue;
#endif
            const auto frame = it.host.frame();
            if (!frame) continue;
            if (frame->texture) {
#ifdef CASTREL_DMA_BUF
                if (!it.textures || !it.textures->take(it.host, *frame, drawing, it.image)) {
                    // The last good image still belongs to this link until the pixels arrive.
                    it.host.rejectTexture();
                    continue;
                }
#else
                it.host.rejectTexture();
                continue;
#endif
            } else {
                it.image = drawing.stream(it.image, frame->width, frame->height, frame->pixels);
#ifdef CASTREL_DMA_BUF
                it.textures.reset();
#endif
                it.host.release();
            }
            it.shared = frame->texture != 0;
            it.width = frame->width;
            it.height = frame->height;
            it.displayWidth = frame->displayWidth;
            it.displayHeight = frame->displayHeight;
            it.age = frame->age;
            it.number = frame->number;
            it.steps = frame->steps;
        }
    }
    void sendEmbedding(const CvValue* a) {
        std::set<std::string> kept;
        const std::string names = cv_chars(a[5]);
        for (size_t from = 0; from < names.size();) {
            const auto to = std::min(names.find('\n', from), names.size());
            kept.insert(names.substr(from, to - from));
            from = to + 1;
        }
        embed::Host::Input sent{input.keys, input.hit, input.up, input.edits, input.composing, input.composingAt,
                                input.dx, input.dy, input.wheelX, input.wheelY, cursorHeld};
        // The pointer tells where the game lies on this canvas.
        const double dense = drawing.density();
        for (size_t i = 0; i < input.touches.size(); ++i) {
            const auto& t = input.touches[i];
            if (t.active())
                sent.touches.push_back({int(i), float(a[3].f + (t.position.x - input.x) * dense),
                                        float(a[4].f + (t.position.y - input.y) * dense), t.held, t.pressed});
        }
        embedding(a[0].i).host.send(sent, a[1].i, a[2].i, float(a[3].f), float(a[4].f), kept);
    }
    void setEmbedding(int64_t id, int64_t what, bool on) {
        auto& host = embedding(id).host;
        if (what == 0) host.hold(on);
        if (what == 1) host.step();
        if (what == 2) host.mute(on);
        if (what == 3) host.watch(on);
        if (what == 4) host.record();
    }
    CvValue embeddingTimes(CvContext* ctx, int64_t id) {
        std::vector<CvValue> values;
        for (const float value : embedding(id).host.timings().values)
            values.push_back(cv_float(value));
        return cv_array(ctx, int(values.size()), values.data());
    }
    CvValue embeddingState(CvContext* ctx, int64_t id) {
        auto& it = embedding(id);
        const auto size = it.host.canvas();
        const CvValue values[]{cv_int(it.host.attached()), cv_int(int64_t(it.host.frames())), cv_int(size.x),
                               cv_int(size.y), cv_int(it.width), cv_int(it.height), cv_int(it.age),
                               cv_int(it.host.cursorVisible()), cv_int(it.host.relative()), cv_int(it.number), cv_int(it.steps), cv_int(it.host.seen()),
                               cv_int(it.host.repeated()), cv_int(it.displayWidth), cv_int(it.displayHeight),
                               cv_int(it.shared)};
        return cv_array(ctx, int(std::size(values)), values);
    }
    // Gives the pointer the picture that the game chose, and says whether it has one.
    bool embeddingCursor(int64_t id) {
        auto& it = embedding(id);
        if (it.host.cursor() != "picture" || offstage() || !opts.input.empty()) return false;
        if (auto shape = it.host.cursorPicture()) {
            Surface picture{SDL_CreateSurfaceFrom(shape->width, shape->height, SDL_PIXELFORMAT_RGBA32,
                                                  shape->rgba.data(), shape->width * 4),
                            SDL_DestroySurface};
            decltype(it.pointer) next{SDL_CreateColorCursor(picture.get(), shape->x, shape->y), SDL_DestroyCursor};
            if (next) SDL_SetCursor(next.get());
            it.pointer = std::move(next);
        }
        if (it.pointer) SDL_SetCursor(it.pointer.get());
        return it.pointer != nullptr;
    }
    void followEmbeddings() {
        if (embeddings.empty()) return;
        double rate = targetFPS;
        if (synced && win)
            if (const auto* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win.get()));
                mode && mode->refresh_rate > 0)
                rate = targetFPS > 0 ? std::min(rate, double(mode->refresh_rate)) : mode->refresh_rate;
        for (auto& [id, it] : embeddings) {
            it->host.refresh(rate);
            it->host.next();
        }
    }
    void present() {
        requireScreen();
        if (guest) {
            monitor.watched = guest->watched();
            if (guest->recordingAsked() && !monitor.busy()) monitor.record(10);
        }
        monitor.leave();
        // Tools read what the game prints through a pipe, which would keep it until the end.
        if (developing) std::fflush(stdout), std::cout.flush();
        followEmbeddings();
        const auto look = gpu ? gpu->look : castrel::Look::Picture;
        if (gpu && look != castrel::Look::Picture) {
            gpu->flush();
            gpu->look = castrel::Look::Picture;
        }
        if (panel.visible()) drawing.overlay([this] { panel.draw(drawing); });
        if (monitor.visible() || monitor.busy()) drawing.overlay([this] { monitor.draw(drawing); });
        Clock::duration swapped{};
        if (gpu) {
#ifdef __ANDROID__
            // Swapping blocks in the background, before the game could save its progress.
            if (!gpu->detached()) {
                SDL_PumpEvents();
                leaving = input.enteredBackground() && gpu->detach();
            }
#endif
            if (guest && guest->wantsPicture(Clock::now())) stageGuest();
#ifndef __EMSCRIPTEN__
            // A window can move to a display with a different refresh rate.
            if (requestedInterval && !gpu->detached()) {
                const int interval = std::max(1, refreshesPerFrame(refreshRate(), targetFPS));
                if (requestedInterval != interval) swapEvery(interval);
            }
#endif
            gpu->present(!offstage() && !gpu->detached(), input.scaling);
            swapped = gpu->swapping;
            gpu->look = look;
        } else {
            sdlCheck(SDL_RenderPresent(render.get()));
#ifdef __ANDROID__
            if (win && !input.paused) {
                if (input.surfaceReset) {
                    sdlCheck(presenter.reset(win.get()));
                    input.surfaceReset = false;
                }
                if (presenter.present(win.get(), canvas.get(), input.scaling)) {
                    missedPresents = 0;
                } else {
                    // Android can replace the surface between blit and present.
                    // Retry after poll(), with diagnostics for persistent failures.
                    input.surfaceReset = true;
                    if (++missedPresents == 1 || missedPresents % 60 == 0)
                        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                    "CastrelAndroid: surface unavailable (%u frames): %s",
                                    missedPresents, SDL_GetError());
                }
            }
#else
            if (win) sdlCheck(presenter.present(win.get(), canvas.get(), input.scaling));
#endif
#ifndef __EMSCRIPTEN__
            if (win && !input.paused) {
                synced = presenter.vsync();
                swapInterval = synced ? 1 : 0;
                swapped = presenter.swapping;
            }
#endif
        }
        monitor.swapped(swapped);
        // Sweep dead storage after submission, while the GPU can work on this frame.
        const double slice = program ? program->heap.step(std::chrono::microseconds(gcBudgetMicros)) : 0;
        const auto waiting = Clock::now();
#ifdef __EMSCRIPTEN__
        const auto s = stats();
        if (!frame) castrelWebReportDriver(gpu ? gpu->driver().c_str() : "software", baseWidth,
                                           baseHeight);
        castrelWebReportFrame(int(frame + 1), width, height, double(s.draws), double(s.triangles));
        const double time = castrelWebWaitFrame(targetFPS > 0 ? 1000. / targetFPS : 0, &webTicks);
        presented = Clock::time_point(std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double, std::milli>(time)));
#else
        if (const int wait = std::exchange(resting, 0); wait && win && !guest && opts.input.empty())
            SDL_WaitEventTimeout(nullptr, wait);
        if (guest) {
            showGuest();
        } else if (!opts.headless && targetFPS > 0) {
            const std::chrono::nanoseconds period(1000000000 / targetFPS);
            const bool paced = synced && pacedByDisplay(refreshRate());
            deadline = frameDeadline(deadline, waiting, paced ? trust.wait(period) : period,
                                     paced ? swapped : Clock::duration{});
            if (paced) trust.saw(deadline - waiting, swapped);
            std::this_thread::sleep_until(deadline);
            if (Clock::now() - deadline >= period) deadline = Clock::now();
        }
#endif
        monitor.idle(Clock::now() - waiting);
        const auto now = this->now();
        elapsedMillis = std::chrono::duration<double, std::milli>(now - lastPresent).count();
        lastPresent = now;
        const double step = opts.headless || !opts.input.empty() ? 1.0 / fixedHz
                            : guest && guestTicks                ? guestTicks / guestRate
                                                                 : elapsedMillis / 1000;
        shading.clock(shaderTime += step, step);
        shading.width = baseWidth;
        shading.height = baseHeight;
        audio.advance(1.0 / fixedHz);
        ++frame;
        takeEmbeddings();
        poll();
        if (monitor.active()) {
            const auto s = stats();
            monitor.arrive({s.draws, s.triangles, s.uploads, s.uploadBytes, s.readbacks,
                            s.previewReadbacks, s.previewBytes},
                           program, slice);
            if (monitor.watched) guest->tell({monitor.numbers(), monitor.labels()});
        }
    }
    std::vector<uint8_t> canvasPNG() {
        if (gpu) {
            const auto pixels = gpu->pixels();
            return castrel::encodePng(gpu->wide, gpu->high, pixels.data());
        }
        sdlCheck(SDL_FlushRenderer(render.get()));
        return castrel::encodePng(width, height, static_cast<const uint8_t*>(canvas->pixels), canvas->pitch);
    }
    bool screenshot(const char* path) {
        requireScreen();
        if (gpu) gpu->activate();
        const auto png = canvasPNG();
#ifdef __EMSCRIPTEN__
        castrelWebDownload(path, png.data(), int(png.size()));
        return true;
#else
        return SDL_SaveFile(path, png.data(), png.size());
#endif
    }
    void capture() {
        if (!width) throw std::runtime_error("no window to capture");
        const auto png = canvasPNG();
        std::ofstream file(opts.screenshot, std::ios::binary);
        file.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
        if (!file.flush())
            throw std::runtime_error("cannot save screenshot: " + opts.screenshot.string());
    }
    void finish() override {
        requireScreen();
        if (gpu) gpu->activate();
        if (!opts.screenshot.empty()) capture();
        monitor.finish();
        if (opts.renderStats) {
            std::cerr << "Castrel renderer=" << (gpu ? "gl" : "software") << " frames=" << frame;
            {
                const auto s = stats();
                std::cerr << " draws=" << s.draws << " triangles=" << s.triangles
                          << " instances=" << s.models << " culled=" << s.culled
                          << " uploads=" << s.uploads << " upload_bytes=" << s.uploadBytes
                          << " shadow_draws=" << s.shadowDraws << " readbacks=" << s.readbacks;
            }
            std::cerr << '\n';
        }
    }
    void color(int64_t rgb) {
        uint32_t value = uint32_t(rgb);
        ink = value;
        if (gpu) return;
        SDL_SetRenderDrawColor(render.get(), Uint8(value >> 16), Uint8(value >> 8), Uint8(value),
                               255);
    }
    bool fine() const { return gpu && gpu->smooth(); }
    void box(int x, int y, int w, int h) {
        if (w <= 0 || h <= 0) return;
        if (drawing.active() || fine()) return drawing.rect(x + camX, y + camY, w, h, 0, ink, 1);
        if (gpu) return gpu->rectangle(x, y, w, h, ink);
        ++software.draws;
        SDL_FRect dst{float(x), float(y), float(w), float(h)};
        SDL_RenderFillRect(render.get(), &dst);
    }
    void text(const char* s, int x, int y, int size) {
        int start = x;
        for (; *s; ++s) {
            if (*s == '\n') {
                x = start;
                y += size * 9;
                continue;
            }
            if (!drawing.active() && y >= canvasHeight()) return;
            if (!drawing.active() && x >= canvasWidth()) continue;
            for (const auto& b : glyphBoxes(uint8_t(*s)))
                box(x + size * b.x, y + size * b.y, size * b.w, size * b.h);
            x += 6 * size;
        }
    }
    CvValue call(CvBuiltin op, const CvValue* a) override {
        if (op == CV_Window) {
            open(a);
            return cv_void();
        }
        if (op == CV_Delta) return cv_float(1.0 / fixedHz);
        if (!width) throw std::runtime_error("call window() before using the game API");
        if (gpu) gpu->activate();
        auto x = [&](int i) { return pixel(a[i].f - camX); };
        auto y = [&](int i) { return pixel(a[i].f - camY); };
        const auto has = [&](const std::set<std::string>& keys, CvValue name) {
            const auto key = keyName(cv_chars(name));
            return keys.contains(key) && !blocked(key);
        };
        switch (op) {
        case CV_Running:
            return cv_bool(live);
        case CV_Quit:
            live = false;
            break;
        case CV_Present:
            present();
            break;
        case CV_Frame:
            return cv_int(frame);
        case CV_Down:
            return cv_bool(has(input.keys, a[0]));
        case CV_Pressed:
            return cv_bool(has(input.hit, a[0]));
        case CV_Released:
            return cv_bool(has(input.up, a[0]));
        case CV_MouseX:
            return cv_int(input.x);
        case CV_MouseY:
            return cv_int(input.y);
        case CV_MouseWheelX:
            return cv_int(panel.blocksWheel() ? 0 : input.wheelX);
        case CV_MouseWheelY:
            return cv_int(panel.blocksWheel() ? 0 : input.wheelY);
        case CV_GamepadCount:
            return cv_int(input.count());
        case CV_GamepadDown:
        case CV_GamepadPressed:
            return cv_bool(
                input.button(a[0].i, cv_chars(a[1]),
                             op == CV_GamepadDown ? Input::Edge::Held : Input::Edge::Press));
        case CV_GamepadAxis:
            return cv_float(input.axis(a[0].i, cv_chars(a[1])));
        case CV_Camera:
            drawing.cameraX = camX = a[0].f;
            drawing.cameraY = camY = a[1].f;
            break;
        case CV_ClearScreen:
            drawing.touchAll();
            if (gpu) {
                gpu->clear(uint32_t(a[0].i));
                break;
            }
            raster.clear();
            color(a[0].i);
            SDL_RenderClear(render.get());
            break;
        case CV_Pixel:
            if (drawing.active() || fine()) {
                drawing.rect(a[0].f, a[1].f, 1, 1, 0, a[2].i, 1);
                break;
            }
            color(a[2].i);
            if (gpu)
                gpu->rectangle(x(0), y(1), 1, 1, ink);
            else {
                ++software.draws;
                SDL_RenderPoint(render.get(), x(0), y(1));
            }
            break;
        case CV_Rect:
            if (drawing.active() || fine()) {
                drawing.rect(a[0].f, a[1].f, a[2].f, a[3].f, 0, a[4].i, 1);
                break;
            }
            color(a[4].i);
            box(x(0), y(1), pixel(a[2].f), pixel(a[3].f));
            break;
        case CV_Line:
            if (drawing.active()) {
                drawing.segment({a[0].f, a[1].f}, {a[2].f, a[3].f}, 1, a[4].i, 1);
                break;
            }
            if (fine()) {
                // Both ends belong to the line, as on a coarse canvas.
                const double dx = a[2].f - a[0].f, dy = a[3].f - a[1].f, reach = std::hypot(dx, dy);
                const double ex = reach ? dx / reach / 2 : 0.5, ey = reach ? dy / reach / 2 : 0;
                drawing.segment({a[0].f + 0.5 - ex, a[1].f + 0.5 - ey},
                                {a[2].f + 0.5 + ex, a[3].f + 0.5 + ey}, 1, a[4].i, 1);
                break;
            }
            color(a[4].i);
            if (gpu)
                gpu->line(x(0), y(1), x(2), y(3), ink);
            else {
                ++software.draws;
                SDL_RenderLine(render.get(), x(0), y(1), x(2), y(3));
            }
            break;
        case CV_Circle: {
            if (drawing.active()) {
                double r = a[2].f;
                drawing.rect(a[0].f - r, a[1].f - r, 2 * r, 2 * r, r, a[3].i, 1);
                break;
            }
            if (fine()) {
                // The same area as the rows of pixels below.
                const double r = a[2].f, size = 2 * r + 1;
                drawing.rect(a[0].f - r, a[1].f - r, size, size, size / 2, a[3].i, 1);
                break;
            }
            color(a[3].i);
            int cx = x(0), cy = y(1), r = dim(pixel(a[2].f), 0, 8192);
            for (int j = std::max(-r, -cy); j <= std::min(r, canvasHeight() - 1 - cy); ++j) {
                int d = int(std::sqrt(double(r * r - j * j)));
                if (gpu)
                    gpu->rectangle(cx - d, cy + j, 2 * d + 1, 1, ink);
                else {
                    ++software.draws;
                    SDL_RenderLine(render.get(), cx - d, cy + j, cx + d, cy + j);
                }
            }
            break;
        }
        case CV_Text:
            color(a[3].i);
            text(cv_chars(a[0]), x(1), y(2), dim(a[4].i, 1, 128));
            break;
        case CV_Texture:
            return cv_int(assets.permanent(Assets::Texture, cv_chars(a[0])));
        case CV_Blit:
            stamp(a[0].i, {dim(a[1].i, 0, 8192), dim(a[2].i, 0, 8192), dim(a[3].i, 1, 8192),
                           dim(a[4].i, 1, 8192)},
                  a[5].f, a[6].f, dim(a[7].i, 1, 32), a[8].i);
            break;
        case CV_Triangle3D:
            if (gpu) {
                Raster::validate(a);
                std::array<float, 9> points;
                for (int i = 0; i < 9; ++i)
                    points[i] = float(a[i].f);
                gpu->triangle(points, float(a[9].f), uint32_t(a[10].i));
            } else {
                sdlCheck(SDL_FlushRenderer(render.get()));
                ++software.draws;
                ++software.triangles;
                raster.draw(*canvas, a);
            }
            break;
        case CV_MeshLoad:
            return cv_int(
                scene().upload(castrel::readModel(assets.resolve(cv_chars(a[0])), assets.root())));
        case CV_MeshFree:
            if (!scene3d) throw std::runtime_error("no mesh has been loaded");
            scene3d->release(a[0].i);
            break;
        case CV_SceneBegin3D:
            beginScene(a, false);
            break;
        case CV_SceneLight3D:
            if (!scene3d) throw std::runtime_error("begin a 3D scene before adding a light");
            illuminate({{float(a[0].f), float(a[1].f), float(a[2].f)},
                                 float(a[3].f),
                                 castrel::rgb(uint32_t(a[4].i)),
                                 float(a[5].f)});
            break;
        case CV_SceneDraw3D: {
            if (!scene3d) throw std::runtime_error("load a mesh before drawing it");
            castrel::Material material{castrel::rgb(uint32_t(a[10].i)),
                                       float(a[11].f),
                                       float(a[12].f),
                                       float(a[13].f),
                                       float(a[14].f),
                                       a[15].i,
                                       bool(a[16].i)};
            scene3d->submit(a[0].i,
                            {{float(a[1].f), float(a[2].f), float(a[3].f)},
                             {float(a[4].f), float(a[5].f), float(a[6].f)},
                             {float(a[7].f), float(a[8].f), float(a[9].f)}},
                            material);
            break;
        }
        case CV_SceneEnd3D:
            if (!scene3d) throw std::runtime_error("begin a 3D scene before ending it");
            scene3d->end();
            break;
        case CV_Tone:
            audio.tone(a[0].f, a[1].f);
            break;
        case CV_Sound:
            return cv_int(assets.permanent(Assets::Sound, cv_chars(a[0])));
        case CV_Play:
            audio.play(a[0].i, a[1].f);
            break;
        default:
            throw std::runtime_error("unknown platform call");
        }
        return cv_void();
    }
};

// Bytecode can declare its own extern signatures. Validate before reading a union member.
struct Signature {
    std::array<CvTag, 32> tags{};
    int count = 0;
    consteval explicit Signature(std::string_view text) {
        for (char c : text)
            tags[size_t(count++)] = c == 'i'   ? CV_INT
                                    : c == 'b' ? CV_BOOL
                                    : c == 's' ? CV_STRING
                                    : c == 'f' ? CV_FLOAT
                                    : c == 'a' ? CV_ARRAY
                                    : c == 'y' ? CV_BYTES
                                               : throw "unknown type";
    }
};
[[noreturn]] void rejectCall(bool open, const char* name) {
    if (!open) throw std::runtime_error("call window() before using the game API");
    throw std::runtime_error(std::string("invalid arguments for ") + name);
}
template <Signature signature>
Game& checkedGame(CvContext* c, const CvValue* args, int count, const char* name) {
    auto* const platform = c->platform.get();
    auto* game = platform && typeid(*platform) == typeid(Game) ? static_cast<Game*>(platform) : nullptr;
    // Only this one changes how the window opens.
    if (!game || (!game->width && std::string_view(name) != "castrelShaderCompute")) [[unlikely]]
        rejectCall(false, name);
    // Infinities and values that are not a number are rejected as well.
    const bool valid = [&]<size_t... i>(std::index_sequence<i...>) {
        return count == signature.count &&
               ((args[i].tag == signature.tags[i] &&
                 (signature.tags[i] != CV_FLOAT || std::abs(args[i].f) <= 1.e30)) &&
                ...);
    }(std::make_index_sequence<size_t(signature.count)>());
    if (!valid) [[unlikely]]
        rejectCall(true, name);
    return *game;
}
} // namespace

// Both the native linker and the bytecode resolver use this list.
// The contract test reads result and optional array tags; dispatch uses the existing runtime signature.
#define EXT(name, signature, resultTag, expression, ...)                                           \
    extern "C" CvValue rook_##name(CvContext* c, const CvValue* a, int n, void*) {                 \
        [[maybe_unused]] auto& g = checkedGame<Signature(signature)>(c, a, n, #name);                        \
        return expression;                                                                         \
    }
#include "extensions.inc"
#undef EXT

CvNative Game::resolve(std::string_view name) {
#define EXT(symbol, signature, resultTag, expression, ...)                                         \
    if (name == #symbol) return rook_##symbol;
#include "extensions.inc"
#undef EXT
    return nullptr;
}

std::unique_ptr<Platform> makePlatform(const Options& o) {
    return std::make_unique<Game>(o);
}
} // namespace rook
