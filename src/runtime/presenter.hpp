#pragma once
#include "viewport.hpp"
#include <SDL3/SDL.h>
#include <memory>
#include <string_view>

namespace rook {
// Show the software canvas in a window. An SDL_Renderer uploads the canvas once
// and scales it on the GPU. Without one, the window surface is scaled on the CPU.
class Presenter {
    bool accelerated, unavailable = false, vsync = false;
    // The texture must be destroyed before its renderer.
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer{nullptr,
                                                                           SDL_DestroyRenderer};
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture{nullptr,
                                                                        SDL_DestroyTexture};

    void release() {
        texture.reset();
        renderer.reset();
    }
    bool create(SDL_Window* window, SDL_Surface* canvas) {
        renderer.reset(SDL_CreateRenderer(window, nullptr));
        // SDL's software renderer would only add another CPU copy.
        const char* name = renderer ? SDL_GetRendererName(renderer.get()) : nullptr;
        if (name && std::string_view(name) != SDL_SOFTWARE_RENDERER)
            texture.reset(SDL_CreateTexture(renderer.get(), canvas->format,
                                            SDL_TEXTUREACCESS_STREAMING, canvas->w, canvas->h));
        if (texture && SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST) &&
            SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_NONE)) {
            SDL_SetRenderVSync(renderer.get(), vsync ? 1 : 0);
            return true;
        }
        release();
        return false;
    }
    bool render(SDL_Surface* canvas, Scaling mode) {
        auto* target = renderer.get();
        int w = 0, h = 0;
        if (!SDL_GetRenderOutputSize(target, &w, &h)) return false;
        SDL_FRect area;
        const auto view = viewport(canvas->w, canvas->h, w, h, mode);
        SDL_RectToFRect(&view, &area);
        return SDL_UpdateTexture(texture.get(), nullptr, canvas->pixels, canvas->pitch) &&
               SDL_SetRenderDrawColor(target, 0, 0, 0, 255) && SDL_RenderClear(target) &&
               SDL_RenderTexture(target, texture.get(), nullptr, &area) &&
               SDL_RenderPresent(target);
    }
    static bool blit(SDL_Window* window, SDL_Surface* canvas, Scaling mode) {
        auto* screen = SDL_GetWindowSurface(window);
        return screen && blit(screen, canvas, mode) && SDL_UpdateWindowSurface(window);
    }

  public:
    static bool blit(SDL_Surface* screen, SDL_Surface* canvas, Scaling mode) {
        return blit(screen, canvas, viewport(canvas->w, canvas->h, screen->w, screen->h, mode));
    }
    static bool blit(SDL_Surface* screen, SDL_Surface* canvas, SDL_Rect view) {
        const int right = view.x + view.w, bottom = view.y + view.h;
        const SDL_Rect bars[]{{0, 0, screen->w, view.y},
                              {0, bottom, screen->w, screen->h - bottom},
                              {0, view.y, view.x, view.h},
                              {right, view.y, screen->w - right, view.h}};
        return SDL_FillSurfaceRects(screen, bars, 4, SDL_MapSurfaceRGB(screen, 0, 0, 0)) &&
               SDL_BlitSurfaceScaled(canvas, nullptr, screen, &view, SDL_SCALEMODE_NEAREST);
    }

    explicit Presenter(bool gpu) : accelerated(gpu) {}
    // Drop everything tied to the old window surface. The next present rebuilds it.
    bool reset(SDL_Window* window) {
        release();
        unavailable = false;
        return SDL_DestroyWindowSurface(window);
    }
    bool setVsync(SDL_Window* window, bool on) {
        const int interval = on ? 1 : 0;
        if (renderer) {
            if (!SDL_SetRenderVSync(renderer.get(), interval)) return false;
        } else if (!accelerated || unavailable) {
            // The window surface must exist before it accepts the setting.
            if (!SDL_GetWindowSurface(window) || !SDL_SetWindowSurfaceVSync(window, interval))
                return false;
        }
        vsync = on;
        return true;
    }
    bool present(SDL_Window* window, SDL_Surface* canvas, Scaling mode) {
        if (texture && (texture->w != canvas->w || texture->h != canvas->h)) release();
        if (accelerated && !renderer && !unavailable) unavailable = !create(window, canvas);
        return renderer ? render(canvas, mode) : blit(window, canvas, mode);
    }
};
} // namespace rook
