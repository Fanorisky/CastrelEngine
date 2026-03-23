#pragma once
#include <SDL3/SDL_rect.h>
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>

namespace rook {
enum class ScaleMode { Fit, Integer, Stretch, Expand };

inline std::optional<ScaleMode> scaleModeNamed(std::string_view name) {
    if (name == "fit") return ScaleMode::Fit;
    if (name == "integer") return ScaleMode::Integer;
    if (name == "stretch") return ScaleMode::Stretch;
    if (name == "expand") return ScaleMode::Expand;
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

// Where the canvas lands in an output, with the origin at the top left.
// Integer mode falls back to Fit when the canvas is larger than the output.
inline SDL_Rect viewport(int canvasW, int canvasH, int outputW, int outputH, ScaleMode mode) {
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

// Map a window position to the canvas. Positions over the bars are outside
// 0..canvas on purpose, so round down rather than towards zero. The window
// size must match the presented output: integer zoom depends on its units.
inline SDL_FPoint toCanvas(float x, float y, int canvasW, int canvasH, int windowW, int windowH,
                           ScaleMode mode) {
    const auto view = viewport(canvasW, canvasH, windowW, windowH, mode);
    return {float((double(x) - view.x) * canvasW / view.w),
            float((double(y) - view.y) * canvasH / view.h)};
}
} // namespace rook
