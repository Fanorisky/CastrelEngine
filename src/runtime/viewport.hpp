#pragma once
#include <SDL3/SDL_rect.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

namespace rook {
enum class ScaleMode { Fit, Integer, Stretch, Expand, Window };
struct Scaling {
    ScaleMode mode = ScaleMode::Fit;
    // Output pixels for one unit of the canvas in Window mode.
    double unit = 1;
    constexpr Scaling(ScaleMode mode = ScaleMode::Fit, double unit = 1) : mode(mode), unit(unit) {}
};

inline std::optional<ScaleMode> scaleModeNamed(std::string_view name) {
    if (name == "fit") return ScaleMode::Fit;
    if (name == "integer") return ScaleMode::Integer;
    if (name == "stretch") return ScaleMode::Stretch;
    if (name == "expand") return ScaleMode::Expand;
    if (name == "window") return ScaleMode::Window;
    return std::nullopt;
}

// Grow one side of the base canvas until it has the shape of the output.
inline SDL_Point expandedCanvas(int baseW, int baseH, int outputW, int outputH) {
    const int64_t cw = std::max(1, baseW), ch = std::max(1, baseH);
    const int64_t ow = std::max(1, outputW), oh = std::max(1, outputH);
    constexpr int64_t limit = 4096;
    if (ow * ch >= oh * cw)
        return {int(std::clamp((2 * ch * ow + oh) / (2 * oh), cw, std::max(cw, limit))), int(ch)};
    return {int(cw), int(std::clamp((2 * cw * oh + ow) / (2 * ow), ch, std::max(ch, limit)))};
}

// As many units as the output holds, with a cut one at the far edges.
inline SDL_Point windowCanvas(int outputW, int outputH, double unit) {
    auto units = [&](int size) {
        return std::clamp(int(std::ceil(std::max(1, size) / unit - 1e-6)), 1, 4096);
    };
    return {units(outputW), units(outputH)};
}

// Where the canvas lands in an output, with the origin at the top left.
// Integer mode falls back to Fit when the canvas is larger than the output.
inline SDL_Rect viewport(int canvasW, int canvasH, int outputW, int outputH, Scaling scaling) {
    if (scaling.mode == ScaleMode::Window)
        return {0, 0, int(std::lround(canvasW * scaling.unit)),
                int(std::lround(canvasH * scaling.unit))};
    const auto mode = scaling.mode;
    const int64_t cw = std::max(1, canvasW), ch = std::max(1, canvasH);
    const int64_t ow = std::max(1, outputW), oh = std::max(1, outputH);
    int64_t w = ow, h = oh;
    const int64_t zoom = std::min(ow / cw, oh / ch);
    if (mode == ScaleMode::Integer && zoom >= 1) {
        w = cw * zoom;
        h = ch * zoom;
    } else if (mode != ScaleMode::Stretch) {
        if (ow * ch <= oh * cw)
            h = std::clamp<int64_t>((2 * ow * ch + cw) / (2 * cw), 1, oh);
        else
            w = std::clamp<int64_t>((2 * oh * cw + ch) / (2 * ch), 1, ow);
        // Both the canvas and this size are rounded to whole pixels, so absorb the remainder.
        if (mode == ScaleMode::Expand && (ow - w - 1) * ch <= oh && (oh - h - 1) * cw <= ow) {
            w = ow;
            h = oh;
        }
    }
    return {int((ow - w) / 2), int((oh - h) / 2), int(w), int(h)};
}

// Scale the final viewport, including its bars. Recomputing integer zoom on a smaller
// picture would move the game relative to the pointer.
inline SDL_Rect previewViewport(int canvasW, int canvasH, SDL_Point screen, SDL_Point picture, Scaling mode) {
    const auto v = viewport(canvasW, canvasH, screen.x, screen.y, mode);
    if (screen.x == picture.x && screen.y == picture.y) return v;
    const auto x = [&](int n) { return int(std::lround(double(n) * picture.x / screen.x)); };
    const auto y = [&](int n) { return int(std::lround(double(n) * picture.y / screen.y)); };
    return {x(v.x), y(v.y), std::max(1, x(v.x + v.w) - x(v.x)), std::max(1, y(v.y + v.h) - y(v.y))};
}

// Map a window position to the canvas. Positions over the bars are outside
// 0..canvas on purpose, so round down rather than towards zero. The window
// size must match the presented output: integer zoom depends on its units.
inline SDL_FPoint toCanvas(float x, float y, int canvasW, int canvasH, int windowW, int windowH,
                           Scaling scaling) {
    const auto view = viewport(canvasW, canvasH, windowW, windowH, scaling);
    return {float((double(x) - view.x) * canvasW / view.w),
            float((double(y) - view.y) * canvasH / view.h)};
}
} // namespace rook
