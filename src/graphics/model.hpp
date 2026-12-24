#pragma once
#include "canvas.hpp"
#include "geometry.hpp"
#include <functional>

namespace castrel {
enum AlphaMode { Opaque, Mask, Blend };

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
    void validate() const;
};

struct Part {
    size_t geometry = 0;
    Matrix transform = Matrix::identity();
    Material material{};
    size_t node = SIZE_MAX;
};

struct ModelNode {
    std::string name;
    int parent = -1;
    Matrix local;
};

// CPU-only interchange. Imported texture indices start at one until publication.
struct ModelData {
    std::vector<Geometry> meshes;
    std::vector<Bitmap> images;
    std::vector<Part> parts;
    std::vector<ModelNode> nodes;
    std::vector<std::filesystem::path> dependencies;
};
// Calls `visit` before reading each resource, also when the read fails.
ModelData readModel(const std::filesystem::path& path, const std::filesystem::path& root,
                    const std::function<void(const std::filesystem::path&)>& visit = {});
} // namespace castrel
