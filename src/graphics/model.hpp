#pragma once
#include "canvas.hpp"
#include "geometry.hpp"
#include <functional>
#include <span>

namespace castrel {
enum AlphaMode { Opaque, Mask, Blend };

// How a surface meets what is already in the picture. The comparisons are the ones of `compared`.
struct Rules {
    int order = 0;
    // Which faces to leave out: none, the back or the front.
    int cull = 0;
    int depthTest = 0;
    bool depthWrite = true, paint = true;
    int stencilTest = 0, stencilValue = 0, stencilPass = 0;
    auto operator<=>(const Rules&) const = default;
};
enum Comparison { Usual, Always, Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };
template <class T> bool compared(int how, T value, T stored) {
    switch (how) {
    case Equal: return value == stored;
    case NotEqual: return value != stored;
    case Less: return value < stored;
    case LessEqual: return value <= stored;
    case Greater: return value > stored;
    case GreaterEqual: return value >= stored;
    default: return true;
    }
}
struct Material {
    Vec3 albedo{1, 1, 1};
    float emission = 0, roughness = 0.65f, metallic = 0, repeat = 1;
    int64_t texture = 0;
    bool castsShadow = true;
    int64_t surfaceMap = 0, normalMap = 0, emissiveMap = 0, occlusionMap = 0;
    Vec3 emissive{};
    float opacity = 1, cutoff = 0.5f;
    int alphaMode = Mask;
    float normalScale = 1, occlusionStrength = 1;
    bool wireframe = false, unlit = false;
    int64_t shader = 0;
    bool nearest = false;
    Rules rules{};
    void validate() const;
};

struct Part {
    size_t geometry = 0;
    Matrix transform = Matrix::identity();
    Material material{};
    size_t node = SIZE_MAX, skin = SIZE_MAX, look = SIZE_MAX;
    // The mesh before a skin moves it.
    size_t rest = SIZE_MAX;
    std::string name;
    bool visible = true;
    // How strongly each shape of the mesh shows in the file.
    std::vector<float> weights{};
};

struct Transform {
    Vec3 position{};
    std::array<float, 4> rotation{0, 0, 0, 1};
    Vec3 scale{1, 1, 1};
    Matrix matrix() const;
    Transform mix(const Transform& other, float amount) const;
};

struct ModelNode {
    std::string name;
    int parent = -1;
    Matrix local;
    Transform place;
};

struct Skin {
    std::vector<size_t> joints;
    std::vector<Matrix> inverse;
};
struct Channel {
    enum Target { Position, Rotation, Scale, Weights } target;
    enum Curve { Step, Linear, Cubic } curve;
    size_t node;
    std::vector<float> times, values;
    // The number of values that the curve moves.
    size_t width() const;
    void sample(float time, std::span<float> to) const;
    void apply(float time, Transform& to) const;
};
struct Clip {
    std::string name;
    float duration = 0;
    std::vector<Channel> channels;
};
// What the copies of a model share.
struct Motion {
    std::vector<Skin> skins;
    std::vector<Clip> clips;
    std::vector<std::string> looks;
};
std::array<float, 4> times(const std::array<float, 4>& a, const std::array<float, 4>& b);
Vec3 lerp(Vec3 a, Vec3 b, float t);
// Moves the vertices of `rest` into `result`, which already has their texture coordinates.
Sphere deform(const std::vector<Vertex>& rest, const std::vector<Influence>&, const std::vector<Matrix>& joints,
              std::vector<Vertex>& result);

// CPU-only interchange. Imported texture indices start at one until publication.
struct ModelData {
    std::vector<Geometry> meshes;
    std::vector<Bitmap> images;
    std::vector<Part> parts;
    std::vector<ModelNode> nodes;
    Motion motion;
    std::vector<std::filesystem::path> dependencies;
};
// Calls `visit` before reading each resource, also when the read fails.
ModelData readModel(const std::filesystem::path& path, const std::filesystem::path& root,
                    const std::function<void(const std::filesystem::path&)>& visit = {});
// A glTF or GLB document that holds all of its data.
ModelData parseModel(std::vector<uint8_t> document);
} // namespace castrel
