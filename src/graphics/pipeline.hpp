#pragma once
#include "film.hpp"
#include "shading.hpp"
#include <unordered_map>

namespace castrel {
class Pipeline {
    Device& device;
    Buffer instances, own;
    // Whole and with single pixels, first as they are and then with smaller versions for the distance.
    std::array<Name<glGenSamplers, glDeleteSamplers>, 4> samplers;
    int filtering = 0;
    Layout fullscreen;
    Framebuffer target;
    Texture shadow;
    int resolution = 0;
    Program lit, depth, sky;
    struct Pass {
        GLint matrix, textured, alphaMode, many;
        Pass(const Program&, bool complete);
    };
    struct Atmosphere {
        GLint zenith, horizon, sun, radiance;
        Atmosphere(const Program&, bool complete);
        void set(const Sky&) const;
    };
    // The inputs of a program that lights surfaces.
    struct Lit {
        Pass pass;
        Atmosphere colors;
        GLint eye, lightCount, positions, powers, directions, shadows, lightMatrix, ambient, fog;
        GLint surfaceMapEnabled, normalMapEnabled, emissionMapEnabled, occlusionMapEnabled;
        GLint unlit, inner, fogRange, shadowBias, film;
        Lit(const Program&, bool complete);
    } surfaces;
    Pass shadowPass;
    Atmosphere background;
    GLint view, slope, usePanorama, skyFilm;
    std::optional<Film> film;
    // What the surfaces of this frame write: finished colors, light, or light for the soft curve.
    int exposing = 0;
    struct Lines {
        Program program;
        Layout layout;
        Buffer data;
        GLint matrix, area, eye, horizon, fog, fogRange, film;
        Lines();
    };
    std::optional<Lines> lines;
    void draw(const std::vector<Segment>&, const View&, bool hidden);
    GLuint picture(int64_t handle) {
        return filtering ? device.mipmapped(handle) : device.texture(handle);
    }
    struct Custom {
        std::optional<Lit> color, shadow;
        // The frames whose uniforms the programs hold.
        uint64_t colorFrame = 0, shadowFrame = 0, used = 0;
    };
    std::unordered_map<uint64_t, Custom> customs;
    uint64_t frames = 0, surfacesFrame = 0;
    std::vector<Instance> staging;
    std::vector<std::array<float, 16>> ownStaging;

    void setupShadow(int size);
    void illuminate(const Lit&, const View&, const Matrix&) const;
    const Lit& select(int64_t shader, const View&, bool shadowPass);
    void batches(const View& frame, bool shadowPass);
    void filter(int amount);
    // What a scene draws instead of its colors, compiled with the first use.
    struct Extract {
        Program program;
        Pass pass;
        GLint view, kind, range, normalMapEnabled;
        Extract();
    };
    std::optional<Extract> extract;
    const Pass& select(const View&);

  public:
    explicit Pipeline(Device&);
    std::unique_ptr<GpuMesh> upload(const Geometry& data);
    void update(const GpuMesh&, const std::vector<Vertex>&);
    void render(const View& frame);
    // Whether the driver can collect light with more range than the canvas.
    bool ranged();
};
} // namespace castrel
