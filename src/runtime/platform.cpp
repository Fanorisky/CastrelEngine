#include "../graphics/canvas.hpp"
#include "../graphics/effects.hpp"
#include "../graphics/scene.hpp"
#include "assets.hpp"
#include "audio.hpp"
#include "castrel/frame.h"
#include "device.hpp"
#include "documents.hpp"
#include "font.hpp"
#include "input.hpp"
#include "presenter.hpp"
#include "raster.hpp"
#include "rook/runtime.hpp"
#if defined(__linux__)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// Resolves with the display timestamp of the next frame to draw. Displays faster
// than the interval skip refreshes, and a hidden page only ticks a few times a second.
EM_ASYNC_JS(double, castrelWebWaitFrame, (double interval), {
    let pace = Module.castrelPace;
    if (!pace) {
        pace = Module.castrelPace = {next : 0, interval : 0, resolve : null};
        const finish = (time) => {
            const resolve = pace.resolve;
            pace.resolve = null;
            if (resolve) resolve(time);
        };
        const idle = () => setTimeout(() => {
            if (!pace.resolve) return;
            if (document.hidden) finish(performance.now());
            else requestAnimationFrame(refresh);
        }, 250);
        const refresh = (time) => {
            if (!pace.resolve) return;
            if (time < pace.next - 2) {
                requestAnimationFrame(refresh);
                return;
            }
            pace.next = Math.max(pace.next, time - pace.interval) + pace.interval;
            finish(time);
        };
        pace.wait = () => document.hidden ? idle() : requestAnimationFrame(refresh);
        // A pending refresh never fires once the page is hidden.
        document.addEventListener('visibilitychange', () => {
            if (document.hidden && pace.resolve) idle();
        });
    }
    pace.interval = interval;
    return await new Promise((resolve) => {
        pace.resolve = resolve;
        pace.wait();
    });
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
#include <iostream>
#include <png.h>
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
int dim(int64_t n, int lo = 1, int hi = 4096) {
    if (n < lo || n > hi)
        throw std::runtime_error("expected dimension in " + std::to_string(lo) + ".." +
                                 std::to_string(hi));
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
struct Image {
    png_image img{};
    Image() { img.version = PNG_IMAGE_VERSION; }
    ~Image() { png_image_free(&img); }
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
    void switchTarget(int64_t id, bool open) {
        auto& manager = filters();
        if (drawing.active())
            throw std::runtime_error("restore canvas state before switching targets");
        if (open)
            manager.begin(id);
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
        std::vector<double> numbers;
        for (const auto& value : static_cast<HeapObject*>(a[3].obj)->values) {
            if (value.tag != CV_FLOAT) throw std::runtime_error("invalid uniform value");
            numbers.push_back(value.f);
        }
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
        for (const auto& value : static_cast<HeapObject*>(a[2].obj)->values) {
            const auto& image = drawing.image(value.i);
            if (images.empty()) size = image.width;
            if (image.width != size || image.height != size)
                throw std::runtime_error("the images of a cube are squares of one size");
            images.push_back(value.i);
        }
        if (gpu) gpu->activate();
        shading.setCube(a[0].i, cv_chars(a[1]), images, size, a[3].i);
    }
    void writeBuffer(const CvValue* a) {
        std::vector<double> numbers;
        const auto& values = static_cast<HeapObject*>(a[2].obj)->values;
        numbers.reserve(values.size());
        for (const auto& value : values)
            numbers.push_back(value.f);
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
        std::vector<double> numbers;
        for (const auto& value : static_cast<HeapObject*>(a[2].obj)->values)
            numbers.push_back(value.f);
        shading.setOwn(a[0].i, cv_chars(a[1]), std::move(numbers));
    }
    int64_t stackShaders(const CvValue* a) {
        std::vector<int64_t> ids;
        for (const auto& value : static_cast<HeapObject*>(a[0].obj)->values)
            ids.push_back(value.i);
        return shading.stack(ids);
    }
    static int64_t copyTiles(const CvValue* a) {
        auto& cells = static_cast<HeapObject*>(a[0].obj)->values;
        const auto& source = static_cast<HeapObject*>(a[1].obj)->values;
        if (cells.size() != source.size()) return -1;
        for (size_t i = 0; i < source.size(); ++i)
            if (source[i].tag != CV_INT || source[i].i < 0 || source[i].i > a[2].i) return int64_t(i) + 1;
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
    static castrel::Material surface(const CvValue* a) {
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
        return material;
    }
    void drawSurface(const CvValue* a, int64_t shader = 0) {
        auto material = surface(a + 1);
        material.shader = shader;
        if (shader) shading.require(shader, castrel::rksl::Kind::Surface);
        scene().draw(a[0].i, scene().current(), &material);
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
        scene().begin(view, sky);
    }
    const castrel::ModelNode& modelNode(int64_t id, int64_t index) {
        auto& nodes = scene().model(id).nodes;
        if (index < 0 || size_t(index) >= nodes.size())
            throw std::runtime_error("invalid model node");
        return nodes[size_t(index)];
    }
    static CvValue floats(CvContext* ctx, std::span<const float> numbers) {
        std::array<CvValue, 16> values;
        if (numbers.size() > values.size()) throw std::runtime_error("invalid vector length");
        for (size_t i = 0; i < numbers.size(); ++i)
            values[i] = cv_float(numbers[i]);
        return cv_array(ctx, int(numbers.size()), values.data());
    }
    CvValue modelBounds(CvContext* ctx, int64_t handle) {
        const auto& b = scene().model(handle).bounds;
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
        if (drawing.active())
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
    // Returns how many cells of the view hold a tile.
    int64_t tiles(const CvValue* a) {
        const auto& cells = static_cast<HeapObject*>(a[0].obj)->values;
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
        tileCells.clear();
        int64_t count = 0, largest = 0;
        for (auto row = top; row < bottom; ++row) {
            for (auto col = left; col < right; ++col) {
                const auto& value = cells[size_t(row * cols + col)];
                if (value.tag != CV_INT) throw std::runtime_error("invalid tile");
                const int64_t id = std::max<int64_t>(value.i, 0);
                count += id > 0;
                largest = std::max(largest, id);
                if (shader)
                    tileCells.push_back(uint32_t(id));
                else if (id)
                    stamp(image, source(id), offsetX + col * tileW, offsetY + row * tileH, 1, false);
            }
        }
        if (!shader || !count) return count;
        source(largest);
        source(std::min<int64_t>(largest, imageCols));
        const castrel::TileGrid grid{a[0].obj, int(right - left), int(bottom - top), tileCells, image,
                                     tileW, tileH, imageCols};
        const double startX = offsetX + double(left * tileW), startY = offsetY + double(top * tileH);
        if (drawing.active())
            drawing.tiles(grid, startX, startY);
        else
            gpu->tiles(grid, {float(pixel(startX - camX)), float(pixel(startY - camY)), 1, 0, 0, 1},
                       1, 1, {-1, -1, -1, -1});
        return count;
    }
    // Particles are stored as position, velocity, lifetime and age in one array.
    template <int axes> static std::vector<CvValue>& particles(const CvValue& array) {
        auto& values = static_cast<HeapObject*>(array.obj)->values;
        if (values.size() % (2 * axes + 2) ||
            !std::ranges::all_of(values, [](const CvValue& v) { return v.tag == CV_FLOAT; }))
            throw std::runtime_error("invalid particles");
        return values;
    }
    template <int axes> static void move(const CvValue* a) {
        constexpr size_t stride = 2 * axes + 2;
        auto& values = particles<axes>(a[0]);
        const double dt = a[1].f, gravity = a[2].f;
        size_t keep = 0;
        for (size_t i = 0; i < values.size(); i += stride) {
            auto* p = &values[i];
            p[stride - 1].f += dt;
            if (!(p[stride - 1].f < p[stride - 2].f)) continue;
            for (int axis = 0; axis < axes; ++axis)
                p[axis].f += p[axes + axis].f * dt + (axis == 1 ? gravity * dt * dt * 0.5 : 0);
            p[axes + 1].f += gravity * dt;
            if (keep != i) std::copy_n(p, stride, &values[keep]);
            keep += stride;
        }
        values.resize(keep);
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
            uint32_t result = 0;
            for (int shift : {16, 8, 0}) {
                const double from = color >> shift & 255, to = endColor >> shift & 255;
                result = result << 8 | uint32_t(std::clamp(from * (1 - t) + to * t + 0.5, 0., 255.));
            }
            return result;
        }
    };
    void particles2D(const CvValue* a) {
        const auto& values = particles<2>(a[0]);
        const Fade fade(a + 1);
        for (size_t i = 0; i < values.size(); i += 6) {
            const auto* p = &values[i];
            const double t = std::clamp(p[5].f / p[4].f, 0., 1.), size = fade.sizeAt(t);
            drawing.rect(p[0].f - size / 2, p[1].f - size / 2, size, size, 0, fade.colorAt(t),
                         fade.alphaAt(t));
        }
    }
    void particles3D(const CvValue* a) {
        const auto& values = particles<3>(a[0]);
        const Fade fade(a + 1);
        auto& world = scene();
        for (size_t i = 0; i < values.size(); i += 8) {
            const auto* p = &values[i];
            const double t = std::clamp(p[7].f / p[6].f, 0., 1.), size = fade.sizeAt(t),
                         alpha = fade.alphaAt(t);
            if (size > 0.0001 && alpha > 0)
                world.billboard(vector(p), float(size), glow(fade.colorAt(t), alpha, a[7].i));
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
    CvValue touches(CvContext* ctx) const {
        std::vector<CvValue> values;
        for (size_t i = 0; i < input.touches.size(); ++i) {
            auto& t = input.touches[i];
            if (!t.active()) continue;
            for (double n : {double(i), double(t.position.x), double(t.position.y),
                             double(t.start.x), double(t.start.y),
                             double(t.held + 2 * t.pressed + 4 * t.released)})
                values.push_back(cv_float(n));
        }
        return cv_array(ctx, int(values.size()), values.data());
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
    int targetFPS = 60, fixedHz = 60;
    double accumulator = 0;
#ifdef __EMSCRIPTEN__
    Clock::time_point presented;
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
    Clock::time_point nextRefresh;
    int refreshAssets() { return assets.refresh(watch ? &std::cerr : nullptr); }
    void configure(int64_t fps, int64_t hz, bool fullscreen,
                   [[maybe_unused]] bool vsync, bool resizable) {
        resizable |= rotates();
        targetFPS = dim(fps, 0, 1000);
        fixedHz = dim(hz, 1, 1000);
        if (!opts.headless) {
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
    bool setVsync(bool on) {
        if (opts.headless) return false;
#ifndef __EMSCRIPTEN__
        if (gpu) gpu->activate();
        if (gpu ? SDL_GL_SetSwapInterval(on ? 1 : 0) : presenter.setVsync(win.get(), on))
            synced = on;
#endif
        return synced == on;
    }
    bool setWindowSize(int64_t w, int64_t h) {
        [[maybe_unused]] const int nextWidth = dim(w, 1, 8192), nextHeight = dim(h, 1, 8192);
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
        return false;
#else
        if (opts.headless || !SDL_SetWindowSize(win.get(), nextWidth, nextHeight)) return false;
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
        if (!mode) throw std::runtime_error("expected scale mode fit, integer, stretch or expand");
        if (!width) throw std::runtime_error("call window() before using the game API");
        const auto previousMode = std::exchange(input.scaleMode, *mode);
        try {
            fitCanvas();
        } catch (...) {
            input.scaleMode = previousMode;
            throw;
        }
        input.remap(opts.headless ? nullptr : win.get(), width, height);
    }
    void createCanvas(int w, int h, Surface& surface, Renderer& software) {
        surface.reset(SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32));
        sdlCheck(surface != nullptr);
        sdlCheck(SDL_SetSurfaceBlendMode(surface.get(), SDL_BLENDMODE_NONE));
        software.reset(SDL_CreateSoftwareRenderer(surface.get()));
        sdlCheck(software != nullptr);
    }
    void fitCanvas() {
        const auto size = input.canvasFor(baseWidth, baseHeight);
        if (size.x == width && size.y == height) return;
        requireScreen();
        if (gpu) {
            gpu->resize(size.x, size.y);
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
        if (opts.headless) return false;
        // The window manager may refuse or apply the change later.
        if (!SDL_SetWindowFullscreen(win.get(), on)) return false;
        SDL_SyncWindow(win.get());
        return fullscreen() == on;
    }
    CvValue safeArea(CvContext* ctx) const {
        SDL_Rect area;
        SDL_FPoint from{0, 0}, to{float(width), float(height)};
        bool known = !opts.headless && SDL_GetWindowSafeArea(win.get(), &area);
#ifdef __EMSCRIPTEN__
        if (known) castrelWebSafeArea(&area);
#endif
        if (known && area.w > 0 && area.h > 0) {
            // The window may have changed since the last poll.
            int w = 0, h = 0;
            SDL_GetWindowSize(win.get(), &w, &h);
            const float scale = input.density;
            auto map = [&](int x, int y) {
                return toCanvas(x * scale, y * scale, width, height, int(std::lround(w * scale)),
                                int(std::lround(h * scale)), input.scaleMode);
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
        // A display close to the simulation rate would otherwise drift between zero and two
        // steps per frame, which is visible as stutter.
        if (const double whole = std::round(due); whole > 0 && std::abs(due - whole) < 0.05 * whole)
            due = whole;
        accumulator += due;
        previous = now;
        int count = int(std::min(8., accumulator));
        accumulator -= std::floor(accumulator);
        preserveEdges = count == 0;
        return count;
    }
    explicit Game(const Options& o)
        : opts(o), device(o.headless || !o.input.empty()), audio(o.headless), assets(o.assets, drawing, audio, fonts, documents, shading,
                                             [this]() -> castrel::Scene& { return scene(); }),
          input(o.input) {
        if (o.renderer != "auto" && o.renderer != "gl" && o.renderer != "software")
            throw std::runtime_error("expected --renderer auto, gl or software");
    }
    CvNative resolve(std::string_view name) override;
    void cursor(bool visible, bool relative) {
        if (opts.headless || !opts.input.empty()) return;
        sdlCheck(SDL_SetWindowRelativeMouseMode(win.get(), relative));
        sdlCheck(visible ? SDL_ShowCursor() : SDL_HideCursor());
    }
    double measure(const CvValue* a) {
        auto result = fonts.layout(a[0].i, a[1].i, cv_chars(a[2]), a[3].f);
        if (a[4].i == 0) return result.width;
        if (a[4].i == 1) return result.height;
        return result.lines;
    }
    void typeset(const CvValue* a) {
        fonts.layout(a[0].i, a[1].i, cv_chars(a[2]), a[3].f, true, a[4].f, a[5].f, a[6].i,
                     uint32_t(a[7].i), a[8].f);
    }
    void polygon(CvValue coords, uint32_t rgb, double alpha) {
        auto& values = static_cast<HeapObject*>(coords.obj)->values;
        if (values.size() < 6 || values.size() > 2048 || values.size() % 2)
            throw std::runtime_error("expected 3..1024 pairs of coordinates");
        std::vector<castrel::Point2> points;
        points.reserve(values.size() / 2);
        for (size_t i = 0; i < values.size(); i += 2) {
            if (values[i].tag != CV_FLOAT || values[i + 1].tag != CV_FLOAT ||
                !(std::abs(values[i].f) <= 1.e7 && std::abs(values[i + 1].f) <= 1.e7))
                throw std::runtime_error("invalid polygon coordinate");
            points.push_back({values[i].f, values[i + 1].f});
        }
        drawing.polygon(points, rgb, alpha);
    }
    void sprite(const CvValue* a) {
        SDL_Rect source{dim(a[1].i, 0, 8192), dim(a[2].i, 0, 8192), dim(a[3].i, 1, 8192),
                        dim(a[4].i, 1, 8192)};
        drawing.sprite(a[0].i, source, a[5].f, a[6].f, a[7].f, a[8].f, a[9].f, a[10].f, a[11].f,
                       a[12].i, a[13].i, a[14].i, a[15].f);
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
        gpu->recover();
        drawing.restore();
        shading.restore();
        if (scene3d) scene3d->restore();
        if (effects) effects->restore();
        SDL_GL_SetSwapInterval(synced ? 1 : 0);
    }
    void poll() {
        interrupted = false;
        if (std::exchange(leaving, false)) return;
        if (gpu) gpu->attach();
        const bool wasSuspended = input.suspended();
        auto read = [&] {
            input.poll(opts.headless ? nullptr : win.get(), baseWidth, baseHeight, frame, live, preserveEdges);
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
        if (live) fitCanvas();
        if (input.resumed) {
            // SDL may have blocked the entire game thread during the pause.
            previous = lastPresent = deadline = now();
            accumulator = elapsedMillis = 0;
            preserveEdges = false;
        }
        if (watch && Clock::now() >= nextRefresh) {
            refreshAssets();
            nextRefresh = Clock::now() + std::chrono::milliseconds(250);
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
        Uint32 flags = SDL_WINDOW_OPENGL | (opts.headless ? SDL_WINDOW_HIDDEN : 0) |
                       (rotates() ? SDL_WINDOW_RESIZABLE : 0);
#ifdef __EMSCRIPTEN__
        flags |= SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#endif
        win.reset(SDL_CreateWindow(title, width * zoom, height * zoom, flags));
        sdlCheck(win != nullptr);
        if (!opts.headless)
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
            if (!opts.headless) {
                win.reset(SDL_CreateWindow(cv_chars(a[2]), width * scale, height * scale,
                                           rotates() ? SDL_WINDOW_RESIZABLE : 0));
                sdlCheck(win != nullptr);
                SDL_SetWindowPosition(win.get(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
            }
            createCanvas(width, height, canvas, render);
        }
#ifdef __ANDROID__
        // Keep the system bars off the game canvas in landscape.
        if (win) sdlCheck(SDL_SetWindowFullscreen(win.get(), true));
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
        if (!opts.headless) input.attach(win.get());
        live = true;
#ifdef __EMSCRIPTEN__
        presented = Clock::now();
#endif
        lastPresent = deadline = now();
        poll();
    }
    void present() {
        requireScreen();
        if (gpu) {
#ifdef __ANDROID__
            // Swapping blocks in the background, before the game could save its progress.
            if (!gpu->detached()) {
                SDL_PumpEvents();
                leaving = input.enteredBackground() && gpu->detach();
            }
#endif
            gpu->present(!opts.headless && !gpu->detached(), input.scaleMode);
        } else {
            sdlCheck(SDL_RenderPresent(render.get()));
#ifdef __ANDROID__
            if (win && !input.paused) {
                if (input.surfaceReset) {
                    sdlCheck(presenter.reset(win.get()));
                    input.surfaceReset = false;
                }
                if (presenter.present(win.get(), canvas.get(), input.scaleMode)) {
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
            if (win) sdlCheck(presenter.present(win.get(), canvas.get(), input.scaleMode));
#endif
        }
#ifdef __EMSCRIPTEN__
        const auto s = stats();
        if (!frame) castrelWebReportDriver(gpu ? gpu->driver().c_str() : "software", baseWidth,
                                           baseHeight);
        castrelWebReportFrame(int(frame + 1), width, height, double(s.draws), double(s.triangles));
        const double time = castrelWebWaitFrame(targetFPS > 0 ? 1000. / targetFPS : 0);
        presented = Clock::time_point(std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double, std::milli>(time)));
#else
        if (!opts.headless && targetFPS > 0) {
            deadline += std::chrono::nanoseconds(1000000000 / targetFPS);
            std::this_thread::sleep_until(deadline);
            if (Clock::now() - deadline > std::chrono::milliseconds(100)) deadline = Clock::now();
        }
#endif
        const auto now = this->now();
        elapsedMillis = std::chrono::duration<double, std::milli>(now - lastPresent).count();
        lastPresent = now;
        const double step = opts.headless || !opts.input.empty() ? 1.0 / fixedHz : elapsedMillis / 1000;
        shading.clock(shaderTime += step, step);
        shading.width = baseWidth;
        shading.height = baseHeight;
        audio.advance(1.0 / fixedHz);
        ++frame;
        poll();
    }
    std::vector<uint8_t> canvasPNG() {
        Image png;
        auto& img = png.img;
        img.width = width;
        img.height = height;
        img.format = PNG_FORMAT_RGBA;
        std::vector<uint8_t> pixels;
        if (gpu)
            pixels = gpu->pixels();
        else
            sdlCheck(SDL_FlushRenderer(render.get()));
        auto* data = gpu ? pixels.data() : canvas->pixels;
        const int pitch = gpu ? width * 4 : canvas->pitch;
        std::vector<uint8_t> file;
        png_alloc_size_t size = 0;
        if (png_image_write_to_memory(&img, nullptr, &size, 0, data, pitch, nullptr)) {
            file.resize(size);
            if (png_image_write_to_memory(&img, file.data(), &size, 0, data, pitch, nullptr)) {
                file.resize(size);
                return file;
            }
        }
        throw std::runtime_error(std::string("cannot encode screenshot: ") + img.message);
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
    void box(int x, int y, int w, int h) {
        if (w <= 0 || h <= 0) return;
        if (drawing.active()) return drawing.rect(x + camX, y + camY, w, h, 0, ink, 1);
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
            auto rows = glyph(*s);
            for (int j = 0; j < 7; ++j)
                for (int i = 0; i < 5; ++i)
                    if (rows[j] & (16 >> i)) box(x + size * i, y + size * j, size, size);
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
            return cv_bool(input.keys.contains(keyName(cv_chars(a[0]))));
        case CV_Pressed:
            return cv_bool(input.hit.contains(keyName(cv_chars(a[0]))));
        case CV_Released:
            return cv_bool(input.up.contains(keyName(cv_chars(a[0]))));
        case CV_MouseX:
            return cv_int(input.x);
        case CV_MouseY:
            return cv_int(input.y);
        case CV_MouseWheelX:
            return cv_int(input.wheelX);
        case CV_MouseWheelY:
            return cv_int(input.wheelY);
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
            if (gpu) {
                gpu->clear(uint32_t(a[0].i));
                break;
            }
            raster.clear();
            color(a[0].i);
            SDL_RenderClear(render.get());
            break;
        case CV_Pixel:
            if (drawing.active()) {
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
            if (drawing.active()) {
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
            scene3d->illuminate({{float(a[0].f), float(a[1].f), float(a[2].f)},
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
Game& checkedGame(CvContext* c, const CvValue* args, int count, std::string_view signature,
                  std::string_view name) {
    auto* game = dynamic_cast<Game*>(c->platform.get());
    // Only this one changes how the window opens.
    if (!game || (!game->width && std::string_view(name) != "castrelShaderCompute"))
        throw std::runtime_error("call window() before using the game API");
    bool valid = size_t(count) == signature.size();
    for (int i = 0; valid && i < count; ++i) {
        auto tag = args[i].tag;
        switch (signature[i]) {
        case 'i':
            valid = tag == CV_INT;
            break;
        case 'b':
            valid = tag == CV_BOOL;
            break;
        case 's':
            valid = tag == CV_STRING;
            break;
        case 'f':
            valid = tag == CV_FLOAT && std::isfinite(args[i].f) && std::abs(args[i].f) <= 1.e30;
            break;
        case 'a':
            valid = tag == CV_ARRAY;
            break;
        default:
            valid = false;
        }
    }
    if (!valid) throw std::runtime_error("invalid arguments for " + std::string(name));
    return *game;
}
} // namespace

// Both the native linker and the bytecode resolver use this list.
// The contract test reads result and optional array tags; dispatch uses the existing runtime signature.
#define EXT(name, signature, resultTag, expression, ...)                                           \
    extern "C" CvValue rook_##name(CvContext* c, const CvValue* a, int n, void*) {                 \
        auto& g = checkedGame(c, a, n, signature, #name);                                          \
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
