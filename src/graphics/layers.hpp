#pragma once
#include "gl.hpp"
#include <functional>
#include <memory>
#include <span>

namespace castrel {
// A list of filters is a row of records: the kind, how many values follow, and the values.
namespace filter {
enum Kind { Blur = 1, Glow, Shadow, Outline, Displace, Colors, Path, Picture };
struct Record {
    int kind;
    std::span<const double> values;
};
// Throws if the list is not complete.
std::vector<Record> parse(std::span<const double> list);
// How far it draws beyond the shapes, in units of the canvas.
double reach(const Record&);

// Colors are multiplied with their alpha.
struct Pixels {
    SDL_Rect area;
    std::vector<float> data;
};
struct Source {
    int width, height;
    const uint8_t* pixels;
};
// Applies the filters without a graphics card. Masks come from `mask`, with one alpha per pixel.
void apply(Pixels&, std::span<const Record>, const std::function<Source(int64_t)>& image,
           const std::function<std::vector<float>(const Record&, const SDL_Rect&)>& mask);
} // namespace filter

// Pictures of a group of shapes, which filters change before they reach the canvas.
class Layers {
    struct Surface {
        Framebuffer frame;
        Texture color;
        Surface(int width, int height);
    };
    struct Smooth {
        Framebuffer frame;
        Renderbuffer color;
    };
    struct Stage {
        Surface picture;
        std::optional<Smooth> soft;
        GLuint below = 0;
        Stage(int width, int height) : picture(width, height) {}
    };
    struct Pass;
    Device& device;
    int wide = 0, high = 0, samples = 1;
    std::vector<std::unique_ptr<Stage>> stages;
    std::unique_ptr<Surface> first, second;
    std::array<std::unique_ptr<Pass>, 8> passes;
    std::optional<Layout> corners;
    std::optional<Sampler> repeating;
    size_t open = 0;
    Pass& pass(int mode);
    void target(Stage&);
    void resolve(Stage&, const Surface&);

  public:
    explicit Layers(Device&);
    ~Layers();
    void begin();
    // Draws the masks of the filters with `shape`, into the target that is open then.
    void end(std::span<const filter::Record>, SDL_Rect area, SDL_Rect clip, int blend, float opacity,
             const std::function<void(const filter::Record&)>& shape);
};
} // namespace castrel
