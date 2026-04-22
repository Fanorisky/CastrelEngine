#pragma once
#include "gl.hpp"
#include <map>
#include <memory>

namespace castrel {
struct Grade {
    float bloom, threshold, vignette, exposure, contrast, saturation;
    bool fxaa;
    uint32_t tint;
};

// All intermediate images remain on the GPU. A pass never samples its own attachment.
class Effects {
    struct Target {
        int width, height;
        Framebuffer frame;
        Texture color;
        std::optional<Renderbuffer> depth;
        Target(int width, int height, bool depth);
    };
    struct Filter;
    Device& device;
    int screenWidth = 0, screenHeight = 0;
    int64_t next = 1, active = 0;
    std::map<int64_t, Target> targets;
    std::unique_ptr<Filter> filter;
    std::unique_ptr<Target> copy, bright, blur;
    std::optional<Layout> corners;
    Target& get(int64_t id);
    void copyCanvas(bool flipped);

  public:
    explicit Effects(Device&);
    ~Effects();
    // Recreate every target, now black, after the device recovered from a lost context.
    void restore();
    int64_t create(int width, int height);
    void begin(int64_t id);
    void end();
    bool drawing() const { return active != 0; }
    void blit(int64_t id, int x, int y, int width, int height);
    void release(int64_t id);
    void apply(const Grade& settings);
    // Redraws the canvas through a screen shader.
    void apply(int64_t shader);
};
} // namespace castrel
