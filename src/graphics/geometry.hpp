#pragma once
#include "math.hpp"
#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace castrel {
struct Vertex {
    Vec3 position;
    Vec3 normal;
    float u, v;
};
// The joints that move a vertex. The weights add up to one.
struct Influence {
    std::array<uint16_t, 4> joints;
    std::array<float, 4> weights;
};
// How far each vertex moves for a smile, a blink and the like.
struct Shape {
    std::string name;
    std::vector<Vec3> positions, normals;
};
struct Geometry {
    static constexpr size_t maxVertices = 1000000;
    static constexpr size_t maxIndices = 3000000;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Influence> influences;
    std::vector<Shape> shapes{};
    // A game can replace these buffers while playing, for example on every new decal.
    bool fromBuilder = false;
    Sphere validate();
    // Fills in normals of zero from the faces around a vertex.
    void complete();
};

Geometry readObj(const std::filesystem::path& path);
Geometry cube();
Geometry plane();
Geometry sphere(int segments, int rings);
Geometry cylinder(int segments, float top);
Geometry torus(int segments, int sides, float tube);
} // namespace castrel
