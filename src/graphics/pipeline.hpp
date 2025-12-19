#pragma once
#include "scene.hpp"

namespace castrel {
class Pipeline {
    Device& device;
    Buffer instances;
    Name<glGenSamplers, glDeleteSamplers> tile;
    Layout fullscreen;
    Framebuffer target;
    Texture shadow;
    int resolution = 0;
    Program lit, depth, sky;
    struct Pass {
        GLint matrix, textured;
        explicit Pass(const Program&);
    } colorPass, shadowPass;
    struct Atmosphere {
        GLint zenith, horizon, sun, radiance;
        explicit Atmosphere(const Program&);
        void set(const Sky&) const;
    } colors, background;
    GLint eye, lightCount, positions, powers, directions, shadows, lightMatrix, ambient, fog, view;
    GLint baseMapEnabled, surfaceMapEnabled, normalMapEnabled, emissionMapEnabled,
        occlusionMapEnabled;
    GLint alphaMode, alphaCutoff, normalScale, occlusionStrength, unlit, slope;
    std::vector<Instance> staging;

    void setupShadow(int size);
    void batches(const View& frame, bool shadowPass);

  public:
    explicit Pipeline(Device&);
    std::unique_ptr<GpuMesh> upload(const Geometry& data);
    void render(const View& frame);
};
} // namespace castrel
