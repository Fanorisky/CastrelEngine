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
        // For what reads the picture while it grows: its color without the depth, copies and surfaces.
        std::optional<Framebuffer> bare;
        std::vector<Sheet> dark;
        std::optional<Sheet> still;
        struct Traits {
            Framebuffer frame;
            Texture facing, shine;
            Renderbuffer manyFacing, manyShine;
        };
        std::optional<Traits> traits;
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
    struct Space {
        GLint space, flat, haze;
    };
    struct Dark {
        Program program;
        GLint stage, texel, amount;
        Space space;
        Dark();
    };
    struct Mirror {
        Program program;
        GLint reflections, strength, view;
        Space space;
        Mirror();
    };
    std::optional<Dark> dark;
    std::optional<Mirror> mirror;
    void prepare(const Lens&);
    void set(const Space&, const View&) const;
    void shade(const View&);
    void reflect(const View&, GLuint surroundings);
    void draw();
    GLuint glow(const Lens&);

  public:
    explicit Film(Device&);
    // Binds an empty picture of the size of the canvas. Returns false when the driver has no such pictures.
    bool open(const Lens&);
    // The next objects also write how they reflect.
    void surfaces(bool on) const;
    // Works on the solid objects before anything transparent covers them.
    void touch(const View&, GLuint surroundings);
    void develop(const Lens&);
};
} // namespace castrel
