#pragma once
#include "viewport.hpp"
#include <SDL3/SDL.h>

namespace rook {
// Scale the canvas onto the window surface on the CPU.
inline bool presentSurface(SDL_Window* window, SDL_Surface* canvas, ScaleMode mode) {
    auto* screen = SDL_GetWindowSurface(window);
    if (!screen) return false;
    const auto view = viewport(canvas->w, canvas->h, screen->w, screen->h, mode);
    const int right = view.x + view.w, bottom = view.y + view.h;
    const SDL_Rect bars[]{{0, 0, screen->w, view.y},
                          {0, bottom, screen->w, screen->h - bottom},
                          {0, view.y, view.x, view.h},
                          {right, view.y, screen->w - right, view.h}};
    return SDL_FillSurfaceRects(screen, bars, 4, SDL_MapSurfaceRGB(screen, 0, 0, 0)) &&
           SDL_BlitSurfaceScaled(canvas, nullptr, screen, &view, SDL_SCALEMODE_NEAREST) &&
           SDL_UpdateWindowSurface(window);
}
} // namespace rook
