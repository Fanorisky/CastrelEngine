#pragma once
#include "film.hpp"
#include "shading.hpp"
#include "surroundings.hpp"
#include <unordered_map>

namespace castrel {
class Pipeline {
    Device& device;
    Clouds clouds;
    Buffer instances, own;
    // Whole and with single pixels, first as they are and then with smaller versions for the distance.
    std::array<Name<glGenSamplers, glDeleteSamplers>, 4> samplers;
    int filtering = 0;
    Layout fullscreen;
    struct DepthMap {
        Framebuffer frame;
        Texture map;
        int width = 0, height = 0;
    };
    DepthMap sunMap, lampMap;
    std::optional<Surroundings> surroundings;
    std::optional<Contours> contours;
    struct Panorama {
        std::shared_ptr<const std::vector<uint16_t>> light;
        Texture image;
    };
    std::optional<Panorama> panorama;
    // The cube with the light of the sky in this frame, or zero.
    GLuint around = 0;
    bool rich = false;
    Program lit, depth, sky;
    struct Pass {
        GLint matrix, textured, alphaMode, many, skinned;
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
        // Only in rich programs.
        GLint cascades, cascadeMatrix, cascadeBias, lampShadow, lampGrid, reflections, lampCount, lampView, lampDepth;
        Lit(const Program&, bool complete);
    } surfaces;
    Pass shadowPass;
    Atmosphere background;
    GLint view, slope, usePanorama, skyFilm, ranged_;
    std::optional<Program> richProgram;
    std::optional<Lit> richSurfaces;
    uint64_t richFrame = 0;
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
        std::optional<Lit> color, shadow, rich;
        // The frames whose uniforms the programs hold.
        uint64_t colorFrame = 0, shadowFrame = 0, richFrame = 0, used = 0;
    };
    std::unordered_map<uint64_t, Custom> customs;
    uint64_t frames = 0, surfacesFrame = 0;
    std::vector<Instance> staging;
    std::vector<std::array<float, 16>> ownStaging;

    // A pass that only writes depth, for objects with one of these bits.
    struct Cast {
        Matrix matrix;
        uint32_t bits;
    };
    struct Bones {
        Texture map;
        int rows = 0;
    };
    std::optional<Bones> bones;
    void carry(const View&);
    // The lights in the inputs of the programs, and those that the programs look up.
    std::vector<size_t> close, more;
    struct Lamps {
        Buffer data, cells;
    };
    std::optional<Lamps> lamps;
    float lampStart = 0, lampSteps = 0;
    // Boxes that something may hide, and whether the last answer was that they show.
    struct Veil {
        Query query;
        bool waiting = false, seen = true;
        uint64_t used = 0;
    };
    std::unordered_map<int64_t, Veil> veils;
    std::optional<Program> box;
    Layout boxes;
    void ask(const View&);
    void sort(const View&);
    void share(const View&);
    void open(DepthMap&, int width, int height);
    void castShadows(const View&);
    void illuminate(const Lit&, const View&, const Matrix&) const;
    const Lit& select(int64_t shader, const View&, const Cast*);
    void batches(const View& frame, const Cast*);
    void maps(const View&);
    void between(const View&);
    void outline(const View&);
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
    void reveal(int64_t veil);
    bool seen(int64_t veil);
    explicit Pipeline(Device&);
    std::unique_ptr<GpuMesh> upload(const Geometry& data);
    void update(const GpuMesh&, const std::vector<Vertex>&);
    void render(const View& frame);
    // Whether the driver can collect light with more range than the canvas.
    bool ranged();
};
} // namespace castrel
