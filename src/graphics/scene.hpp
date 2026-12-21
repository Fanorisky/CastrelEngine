#pragma once
#include "geometry.hpp"
#include "gl.hpp"
#include <memory>
#include <optional>
#include <unordered_map>

namespace rook {
class Raster;
}
namespace castrel {
struct Camera {
    Vec3 eye, target;
    float fov, nearPlane, farPlane;
};
struct Sky {
    Vec3 sun, light;
    float intensity, ambient;
    Vec3 zenith, horizon;
    float fog, shadowRadius;
    int shadowSize;
    bool background;
};
struct Light {
    Vec3 position;
    float radius;
    Vec3 color;
    float power;
};
struct Material {
    Vec3 albedo;
    float emission;
    float roughness;
    float metallic;
    float repeat;
    int64_t texture;
    bool castsShadow;
};
struct Pose {
    Vec3 position, rotation, scale;
};

struct Instance {
    Matrix model;
    Vec3 albedo;
    float emission;
    float roughness, metallic, repeat;
};
struct GpuMesh {
    Layout layout;
    Buffer vertices, indices;
    GLsizei count;
    GpuMesh(const Geometry&, GLuint instances);
};
struct Model {
    Sphere bounds;
    std::unique_ptr<GpuMesh> gpu;
    std::unique_ptr<Geometry> cpu;
};
struct Draw {
    const Model* mesh;
    int64_t id;
    GLuint image;
    bool visible, shadow;
    Instance instance;
};
struct View {
    Camera camera;
    Sky sky;
    Matrix view, projection, sun;
    std::array<Light, 4> lights{};
    int count = 0;
    std::vector<Draw> draws;
};

class Pipeline;
class Scene {
    Device* device;
    SDL_Surface* surface;
    SDL_Renderer* renderer;
    rook::Raster& raster;
    std::unique_ptr<Pipeline> pipeline;
    std::unordered_map<int64_t, Model> meshes;
    int64_t next = 0;
    View frame;
    std::optional<Frustum> cameraVolume, sunVolume;
    bool active = false;

    void preview();
    void requirePass() const;

  public:
    Scene(Device*, SDL_Surface*, SDL_Renderer*, rook::Raster&);
    ~Scene();
    int64_t upload(Geometry, int64_t replace = 0);
    void release(int64_t handle);
    bool drawing() const { return active; }
    void begin(const Camera&, const Sky&);
    void illuminate(const Light&);
    void submit(int64_t handle, const Pose&, const Material&);
    void end();
};
} // namespace castrel
