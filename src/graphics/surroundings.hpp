#pragma once
#include "scene.hpp"

namespace castrel {
// The sky as light: a cube whose smaller versions are blurred for rough surfaces, then all light together.
class Surroundings {
    Device& device;
    Program program;
    Layout corners;
    Framebuffer frame;
    Texture sharp, cube;
    struct {
        GLint side, stage, roughness, width, usePanorama, ranged, zenith, horizon;
    } at;
    struct Look {
        int64_t image = 0;
        const void* light = nullptr;
        uint64_t version = 0;
        Vec3 zenith, horizon;
        bool operator==(const Look& o) const {
            return image == o.image && light == o.light && version == o.version && zenith.x == o.zenith.x &&
                   zenith.y == o.zenith.y && zenith.z == o.zenith.z && horizon.x == o.horizon.x &&
                   horizon.y == o.horizon.y && horizon.z == o.horizon.z;
        }
    };
    std::optional<Look> shown;
    bool works = true;
    void paint(GLuint to, int level, int size, int stage, float roughness);

  public:
    explicit Surroundings(Device&);
    // Returns zero when the driver cannot make it.
    GLuint show(const Sky&, GLuint panorama, const void* light);
};

// Lines around objects, found in a picture of their shapes.
class Contours {
    Device& device;
    Framebuffer frame;
    Texture marks;
    Renderbuffer depth;
    int width = 0, height = 0;
    Program spread;
    Layout corners;
    GLint texel, reach;

  public:
    Program shape;
    GLint matrix, textured, alphaMode, many, skinned, mark;
    explicit Contours(Device&);
    void open();
    void draw(float widest);
};
} // namespace castrel
