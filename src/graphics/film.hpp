#pragma once
#include "scene.hpp"

namespace castrel {
// Collects the light of a scene with more range than the canvas has, and develops it into a picture.
class Film {
    struct Sheet {
        int width, height;
        Framebuffer frame;
        Texture color;
        Sheet(int width, int height, bool& complete);
    };
    struct Reel {
        int width, height, samples;
        Sheet light;
        Texture depth;
        std::optional<Framebuffer> frame;
        std::optional<Renderbuffer> color, deep;
        // Smaller and smaller pictures for the glow of bright places.
        std::vector<Sheet> glow;
        uint64_t used = 0;
        Reel(int width, int height, int samples, bool& complete);
    };
    Device& device;
    std::vector<std::unique_ptr<Reel>> reels;
    Reel* current = nullptr;
    uint64_t clock = 0;
    bool works = true;
    Layout corners;
    Program spread, lens;
    struct {
        GLint texel, range, stage, exposure, bloom, curve;
    } at;
    void draw();
    GLuint glow(const Lens&);

  public:
    explicit Film(Device&);
    // Binds an empty picture of the size of the canvas. Returns false when the driver has no such pictures.
    bool open(const Lens&);
    void develop(const Lens&);
};
} // namespace castrel
