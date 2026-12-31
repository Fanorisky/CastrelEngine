#include "gl.hpp"
#include "input.hpp"
#include "presenter.hpp"
#include <cmath>
#include <memory>
#include <stdexcept>

using rook::ScaleMode, rook::toCanvas, rook::viewport;
constexpr ScaleMode modes[]{ScaleMode::Fit, ScaleMode::Integer, ScaleMode::Stretch};

void check(bool result, const std::string& message) {
    if (!result) throw std::runtime_error(message + ": " + SDL_GetError());
}

void place(SDL_Point canvas, SDL_Point output, rook::Scaling mode, SDL_Rect expected) {
    const auto r = viewport(canvas.x, canvas.y, output.x, output.y, mode);
    check(SDL_RectsEqual(&r, &expected), "viewport " + std::to_string(r.x) + "," +
                                             std::to_string(r.y) + " " + std::to_string(r.w) + "x" +
                                             std::to_string(r.h));
}

void testMath() {
    const auto scaled = rook::previewViewport(320, 180, {1080, 720}, {540, 360}, ScaleMode::Integer);
    const SDL_Rect wanted{30, 45, 480, 270};
    check(SDL_RectsEqual(&scaled, &wanted), "preview preserves integer zoom and bars");
    // 16:9 on a 20:9 phone, then in portrait.
    place({640, 360}, {2400, 1080}, ScaleMode::Fit, {240, 0, 1920, 1080});
    place({640, 360}, {2400, 1080}, ScaleMode::Integer, {240, 0, 1920, 1080});
    place({640, 360}, {2400, 1080}, ScaleMode::Stretch, {0, 0, 2400, 1080});
    place({640, 360}, {1080, 2400}, ScaleMode::Fit, {0, 896, 1080, 608});
    place({640, 360}, {1080, 2400}, ScaleMode::Integer, {220, 1020, 640, 360});
    place({360, 640}, {1920, 1080}, ScaleMode::Fit, {656, 0, 608, 1080});
    place({320, 180}, {1000, 700}, ScaleMode::Integer, {20, 80, 960, 540});
    // Integer falls back to Fit below 1x and no size collapses to zero.
    place({640, 360}, {400, 300}, ScaleMode::Integer, {0, 37, 400, 225});
    place({640, 360}, {1, 1}, ScaleMode::Fit, {0, 0, 1, 1});
    place({4096, 1}, {100, 100}, ScaleMode::Fit, {0, 49, 100, 1});
    place({640, 360}, {0, 0}, ScaleMode::Fit, {0, 0, 1, 1});
    place({4096, 4096}, {8192, 8192}, ScaleMode::Fit, {0, 0, 8192, 8192});
    for (auto mode : modes)
        for (int scale = 1; scale <= 16; ++scale)
            place({321, 179}, {321 * scale, 179 * scale}, mode, {0, 0, 321 * scale, 179 * scale});
    auto expand = [](SDL_Point base, SDL_Point output, SDL_Point expected) {
        const auto size = rook::expandedCanvas(base.x, base.y, output.x, output.y);
        check(size.x == expected.x && size.y == expected.y,
              "expanded " + std::to_string(size.x) + "x" + std::to_string(size.y));
        place(size, output, ScaleMode::Expand, {0, 0, output.x, output.y});
    };
    expand({384, 216}, {2400, 1080}, {480, 216});
    expand({384, 216}, {2340, 1080}, {468, 216});
    expand({384, 216}, {2316, 1080}, {463, 216});
    expand({384, 216}, {1024, 768}, {384, 288});
    expand({384, 216}, {1080, 2400}, {384, 853});
    expand({384, 216}, {384, 216}, {384, 216});
    expand({384, 216}, {239, 136}, {384, 219});
    for (int w = 60; w <= 900; w += 7)
        for (int h = 60; h <= 900; h += 11) {
            const auto size = rook::expandedCanvas(384, 216, w, h);
            if (size.x < 4096 && size.y < 4096)
                place(size, {w, h}, ScaleMode::Expand, {0, 0, w, h});
        }
    auto window = [](SDL_Point output, double unit, SDL_Point expected, SDL_Point view) {
        const auto size = rook::windowCanvas(output.x, output.y, unit);
        check(size.x == expected.x && size.y == expected.y,
              "window " + std::to_string(size.x) + "x" + std::to_string(size.y));
        place(size, output, {ScaleMode::Window, unit}, {0, 0, view.x, view.y});
        const auto at = toCanvas(float(100 * unit), float(40 * unit), size.x, size.y, output.x,
                                 output.y, {ScaleMode::Window, unit});
        check(std::abs(at.x - 100) < 0.1 && std::abs(at.y - 40) < 0.1, "window pointer");
    };
    window({1807, 910}, 1, {1807, 910}, {1807, 910});
    window({1807, 910}, 2, {904, 455}, {1808, 910});
    window({1920, 1080}, 1.25, {1536, 864}, {1920, 1080});
    window({1544, 720}, 1.5, {1030, 480}, {1545, 720});
    const auto capped = rook::expandedCanvas(4000, 4000, 8000, 1000);
    check(capped.x == 4096 && capped.y == 4000, "canvas limit");
    place({4096, 4000}, {8000, 1000}, ScaleMode::Expand, {3488, 0, 1024, 1000});
    check(rook::scaleModeNamed("fit") == ScaleMode::Fit && !rook::scaleModeNamed("Fit"), "names");
}

void testPointer() {
    constexpr int cw = 320, ch = 180;
    for (SDL_Point window :
         {SDL_Point{960, 540}, {2400, 1080}, {1080, 2400}, {1366, 768}, {90, 70}})
        for (auto mode : modes) {
            const auto r = viewport(cw, ch, window.x, window.y, mode);
            auto map = [&](float x, float y) {
                return toCanvas(x, y, cw, ch, window.x, window.y, mode);
            };
            for (int i = 0; i <= 16; ++i) {
                const float x = cw * i / 16.f, y = ch * i / 16.f;
                const auto p = map(r.x + x * r.w / cw, r.y + y * r.h / ch);
                check(std::abs(p.x - x) < 0.01 && std::abs(p.y - y) < 0.01, "round trip");
            }
            // Every drawn pixel is inside and every bar pixel is outside.
            check(map(r.x, r.y).x >= 0 && map(r.x, r.y).y >= 0, "first pixel");
            const auto last = map(r.x + r.w - 1, r.y + r.h - 1);
            check(last.x < cw && last.y < ch, "last pixel");
            if (r.x) check(map(r.x - 1, 0).x < 0 && map(r.x + r.w, 0).x >= cw, "side bars");
            if (r.y) check(map(0, r.y - 1).y < 0 && map(0, r.y + r.h).y >= ch, "top bars");
        }
    for (int x = 0; x < 960; ++x)
        check(int(std::floor(toCanvas(x, 0, cw, ch, 960, 540, ScaleMode::Fit).x)) == x / 3,
              "whole multiple");
}

using Window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
constexpr SDL_Point canvasSize{16, 9};
constexpr int windowW = 100, windowH = 80;

uint32_t source(int x, int y) {
    return uint32_t(10 + x * 15) << 16 | uint32_t(10 + y * 25) << 8 | 0x80;
}

// The rows run top down.
void checkFrame(ScaleMode mode, auto pixel, const char* path) {
    const auto r = viewport(canvasSize.x, canvasSize.y, windowW, windowH, mode);
    const SDL_Rect bounds = r;
    for (int y = 0; y < windowH; ++y)
        for (int x = 0; x < windowW; ++x) {
            const SDL_Point p{x, y};
            uint32_t expected = 0;
            if (SDL_PointInRect(&p, &bounds)) {
                const auto at = toCanvas(x + 0.5f, y + 0.5f, canvasSize.x, canvasSize.y, windowW,
                                         windowH, mode);
                // Rounding at exact texel edges is up to the backend.
                if (std::abs(at.x - std::round(at.x)) < 0.02 ||
                    std::abs(at.y - std::round(at.y)) < 0.02)
                    continue;
                expected = source(int(at.x), int(at.y));
            }
            if (const auto got = pixel(x, y); got != expected)
                throw std::runtime_error(std::string(path) + " pixel " + std::to_string(x) + "," +
                                         std::to_string(y) + " is " + std::to_string(got));
        }
}

void testPresenter(bool accelerated, bool available) {
    Window window(SDL_CreateWindow("surface", windowW, windowH, 0), SDL_DestroyWindow);
    check(window != nullptr, "window");
    Surface canvas(SDL_CreateSurface(canvasSize.x, canvasSize.y, SDL_PIXELFORMAT_RGBA32),
                   SDL_DestroySurface);
    check(SDL_SetSurfaceBlendMode(canvas.get(), SDL_BLENDMODE_NONE), "blend mode");
    for (int y = 0; y < canvas->h; ++y)
        for (int x = 0; x < canvas->w; ++x) {
            auto c = source(x, y);
            SDL_WriteSurfacePixel(canvas.get(), x, y, Uint8(c >> 16), Uint8(c >> 8), Uint8(c), 255);
        }
    // A new canvas size replaces the uploaded texture.
    Surface wide(SDL_CreateSurface(canvasSize.x * 2, canvasSize.y, SDL_PIXELFORMAT_RGBA32),
                 SDL_DestroySurface);
    rook::Presenter resized(accelerated);
    check(resized.present(window.get(), wide.get(), ScaleMode::Fit), "first size");
    check(resized.present(window.get(), canvas.get(), ScaleMode::Fit), "second size");
    check(resized.reset(window.get()), "release the resized presenter");
    // Switching from stretch must erase what is now under the bars.
    rook::Presenter presenter(accelerated);
    for (auto mode : {ScaleMode::Stretch, ScaleMode::Fit, ScaleMode::Integer}) {
        check(presenter.reset(window.get()), "reset");
        check(presenter.present(window.get(), canvas.get(), mode), "present after a reset");
        check(presenter.present(window.get(), canvas.get(), mode), "present");
        auto* renderer = SDL_GetRenderer(window.get());
        check(available == (renderer && !SDL_WindowHasSurface(window.get())), "backend");
        Surface shot(available ? SDL_RenderReadPixels(renderer, nullptr) : nullptr,
                     SDL_DestroySurface);
        auto* screen = available ? shot.get() : SDL_GetWindowSurface(window.get());
        check(screen && screen->w == windowW && screen->h == windowH, "window pixels");
        checkFrame(
            mode,
            [&](int x, int y) {
                Uint8 r = 0, g = 0, b = 0;
                SDL_ReadSurfacePixel(screen, x, y, &r, &g, &b, nullptr);
                return uint32_t(r) << 16 | uint32_t(g) << 8 | b;
            },
            "surface");
    }
}

void testOpenGL() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    Window window(SDL_CreateWindow("gl", windowW, windowH, SDL_WINDOW_OPENGL), SDL_DestroyWindow);
    check(window != nullptr, "OpenGL window");
    castrel::Device device(window.get(), canvasSize.x, canvasSize.y);
    for (int y = 0; y < canvasSize.y; ++y)
        for (int x = 0; x < canvasSize.x; ++x)
            device.rectangle(x, y, 1, 1, source(x, y));
    // Mesa's software swap copies the back buffer, so it still holds the frame.
    for (auto mode : {ScaleMode::Stretch, ScaleMode::Fit, ScaleMode::Integer})
        for (int buffer = 0; buffer < 3; ++buffer) {
            device.present(true, mode);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            glReadBuffer(GL_BACK);
            std::vector<uint8_t> data(size_t(windowW) * windowH * 4);
            glReadPixels(0, 0, windowW, windowH, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
            castrel::checkGL("reading the window");
            device.bindCanvas();
            checkFrame(
                mode,
                [&](int x, int y) {
                    auto* p = &data[(size_t(windowH - 1 - y) * windowW + x) * 4];
                    return uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2];
                },
                "OpenGL");
        }
}

void testMouse() {
    Window window(SDL_CreateWindow("mouse", windowW, windowH, 0), SDL_DestroyWindow);
    check(window != nullptr, "window");
    rook::Input input({});
    bool live = true;
    uint64_t tick = 0;
    for (auto mode : modes) {
        input.scaling = mode;
        SDL_WarpMouseInWindow(window.get(), 70, 3);
        input.poll(window.get(), canvasSize.x, canvasSize.y, tick++, live);
        float x = 0, y = 0;
        SDL_GetMouseState(&x, &y);
        check(x == 70 && y == 3, "warped mouse");
        const auto p = toCanvas(x, y, canvasSize.x, canvasSize.y, windowW, windowH, mode);
        check(input.x == int(std::floor(p.x)) && input.y == int(std::floor(p.y)), "mouse");
    }
}

int main() {
    testMath();
    testPointer();
    check(SDL_Init(SDL_INIT_VIDEO), "SDL init");
    testPresenter(false, false);
    testPresenter(true, true);
    // Without a usable renderer the window surface takes over.
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, SDL_SOFTWARE_RENDERER);
    testPresenter(true, false);
    SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
    testOpenGL();
    testMouse();
    SDL_Quit();
}
