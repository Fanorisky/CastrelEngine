#pragma once
#include "model.hpp"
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
    float orthoHeight = 0;
};
struct Sky {
    Vec3 sun, light;
    float intensity, ambient;
    Vec3 zenith, horizon;
    float fog, shadowRadius;
    int shadowSize;
    bool background;
    int64_t panorama = 0;
    float fogStart = 0, fogEnd = 0;
    float shadowBias = 0.35f;
};
struct Light {
    Vec3 position;
    float radius;
    Vec3 color;
    float power;
    Vec3 direction{};
    float outer = -1, inner = -1;
};
struct Pose {
    Vec3 position, rotation, scale;
};

struct Instance {
    Matrix model;
    Vec3 albedo;
    float emission;
    float roughness, metallic, repeat;
    Vec3 emissive;
    float opacity;
    float cutoff, normalScale, occlusionStrength;
};
enum class Pass { Color, Albedo, Normal, Depth, MaterialId };
struct GpuMesh {
    Layout layout;
    Buffer vertices, indices;
    GLsizei count;
    GpuMesh(const Geometry&, GLuint instances, GLuint own);
    void update(const std::vector<Vertex>&) const;
};
struct Mesh {
    Sphere bounds;
    std::unique_ptr<GpuMesh> gpu;
    std::unique_ptr<Geometry> cpu;
};
// Two clips that blend into each other. Without a clip, a model rests.
struct Stance {
    std::string clip, other;
    float time = 0, otherTime = 0, amount = 0;
};
struct Model {
    uint64_t references = 1;
    std::vector<std::shared_ptr<Mesh>> meshes;
    std::vector<int64_t> textures;
    std::vector<Part> parts;
    std::vector<ModelNode> nodes;
    std::shared_ptr<const Motion> motion;
    // The transform of every node inside the model.
    std::vector<Matrix> places;
    Sphere bounds;
    // The model whose meshes and textures this copy uses, or zero.
    int64_t source = 0;
    Stance stance;
    bool moved = false;
};
struct Maps {
    int64_t shader;
    int64_t base, surface, normal, emission, occlusion;
    int alphaMode;
    bool wireframe, unlit, nearest;
    auto operator<=>(const Maps&) const = default;
};
struct Draw {
    const Mesh* mesh;
    int64_t id;
    size_t part;
    Maps maps;
    bool visible, shadow;
    float distance;
    Instance instance;
    // The values of a shader for this object in the list of the view.
    int own = -1;
    // How many copies the shader places, or zero for one object.
    int many = 0;
};
struct View {
    Camera camera;
    Sky sky;
    Matrix view, projection, sun;
    std::array<Light, 16> lights{};
    int count = 0;
    std::vector<Draw> draws;
    std::vector<std::array<float, 16>> own;
    Pass pass = Pass::Color;
    bool nearest = false;
};

class Pipeline;
class Scene {
    Device* device;
    SDL_Surface* surface;
    SDL_Renderer* renderer;
    rook::Raster& raster;
    Canvas& canvas;
    std::unique_ptr<Pipeline> pipeline;
    std::unordered_map<int64_t, Model> models;
    int64_t next = 0;
    View frame;
    std::optional<Frustum> cameraVolume, sunVolume;
    bool active = false;
    std::vector<Matrix> transforms;
    std::optional<Mesh> particle;
    int copies = 0;

    void preview();
    void requirePass() const;
    void queue(int64_t handle, size_t part, const Mesh&, const Matrix&, const Material&);
    void clearTextures(Model&);
    void store(Mesh&, Geometry);
    // The first number of the materials that the next objects show in Pass::MaterialId.
    int64_t look = 0;
    Model& find(int64_t handle);
    void separate(Model&);
    void settle(Model&);
    Model copy(int64_t handle);

  public:
    void retarget(SDL_Surface* pixels, SDL_Renderer* software) {
        surface = pixels;
        renderer = software;
    }
    Scene(Device*, SDL_Surface*, SDL_Renderer*, rook::Raster&, Canvas&);
    ~Scene();
    // Upload every mesh again after the device recovered from a lost context.
    void restore();
    int64_t upload(Geometry, int64_t replace = 0);
    int64_t upload(ModelData, int64_t replace = 0);
    int64_t primitive(int64_t kind, int64_t segments, int64_t rings, double radius);
    const Model& model(int64_t handle);
    // A copy with its own pose. It keeps the original alive.
    int64_t rig(int64_t handle);
    void pose(int64_t handle, Stance);
    Sphere partBounds(int64_t handle, size_t part);
    void show(int64_t handle, size_t part, bool visible);
    void filter(int64_t handle, bool nearest);
    void only(Pass, bool nearest);
    void number(int64_t first) { look = first; }
    void retain(int64_t handle);
    void release(int64_t handle);
    bool drawing() const { return active; }
    void begin(const Camera&, const Sky&);
    void illuminate(const Light&);
    // Each copy takes a position, a rotation, a scale and a tint.
    static constexpr size_t copyStride = 10;
    void each(int64_t handle, std::span<const double> items, const Material&);
    float push(const Pose&);
    void pop();
    // The next objects are copies that their shader places. Zero ends that.
    void many(int count);
    const Matrix& current() const;
    void billboard(Vec3 position, float size, const Material&);
    void submit(int64_t handle, const Pose&, const Material&);
    void drawModel(int64_t handle, const Pose&);
    void draw(int64_t handle, const Matrix&, const Material* overrideMaterial,
              bool wireframe = false);
    void end();
    RenderStats previewStats{};
};
} // namespace castrel
