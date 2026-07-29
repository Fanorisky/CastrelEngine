#include "geometry.hpp"
#include "../runtime/files.hpp"
#include <charconv>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>

namespace castrel {
Sphere Geometry::validate() {
    if (vertices.empty() || vertices.size() > maxVertices)
        throw std::runtime_error("mesh needs 1..1000000 vertices");
    if (indices.empty() || indices.size() % 3 || indices.size() > maxIndices)
        throw std::runtime_error("mesh needs 1..1000000 indexed triangles");
    Vec3 lo = vertices.front().position, hi = lo;
    for (auto& v : vertices) {
        const auto& p = v.position;
        if (!p.valid() || !v.normal.valid() || !(std::abs(v.u) <= 1e6f && std::abs(v.v) <= 1e6f))
            throw std::runtime_error("invalid mesh vertex");
        v.normal = v.normal.unit();
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    for (auto index : indices)
        if (index >= vertices.size()) throw std::runtime_error("mesh index out of range");
    auto center = (lo + hi) * 0.5f;
    float radius = 0;
    for (auto& v : vertices) {
        Vec3 delta = v.position - center;
        radius = std::max(radius, delta.dot(delta));
    }
    return {center, std::sqrt(radius)};
}

void Geometry::complete() {
    const auto missing = [](const Vertex& v) { return v.normal.dot(v.normal) < 1e-16f; };
    if (std::ranges::none_of(vertices, missing)) return;
    std::vector<Vec3> sums(vertices.size());
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const auto a = indices[i], b = indices[i + 1], c = indices[i + 2];
        if (std::max({a, b, c}) >= vertices.size()) throw std::runtime_error("mesh index out of range");
        const auto origin = vertices[a].position;
        const auto face = (vertices[b].position - origin).cross(vertices[c].position - origin);
        for (const auto corner : {a, b, c})
            sums[corner] = sums[corner] + face;
    }
    for (size_t i = 0; i < vertices.size(); ++i)
        if (missing(vertices[i]))
            vertices[i].normal = sums[i].length() > 1e-12f ? sums[i].unit() : Vec3{0, 1, 0};
}

namespace {
void subdivisions(int n, int low = 3) {
    if (n < low || n > 512) throw std::runtime_error("invalid mesh subdivisions");
}
void quad(Geometry& g, Vec3 origin, Vec3 u, Vec3 v) {
    auto n = u.cross(v).unit();
    uint32_t i = uint32_t(g.vertices.size());
    g.vertices.insert(g.vertices.end(), {{origin, n, 0, 1},
                                         {origin + u, n, 1, 1},
                                         {origin + u + v, n, 1, 0},
                                         {origin + v, n, 0, 0}});
    g.indices.insert(g.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
}

template <class Sample>
Geometry surface(int segments, int rows, Sample sample, bool pole0 = false, bool pole1 = false) {
    Geometry g;
    g.vertices.reserve(size_t(segments + 1) * (rows + 1));
    g.indices.reserve(size_t(segments) * rows * 6);
    for (int j = 0; j <= rows; ++j) {
        float v = float(j) / rows;
        for (int i = 0; i <= segments; ++i) {
            float u = float(i) / segments;
            float theta = i == segments ? 0.f : 2 * pi * u;
            auto vertex = sample(std::cos(theta), std::sin(theta), v);
            vertex.u = u;
            vertex.v = 1 - v;
            uint32_t a = uint32_t(g.vertices.size());
            g.vertices.push_back(vertex);
            if (i == segments || j == rows) continue;
            uint32_t b = a + segments + 1;
            if (!pole0 || j != 0) g.indices.insert(g.indices.end(), {a, b, a + 1});
            if (!pole1 || j + 1 != rows) g.indices.insert(g.indices.end(), {b, b + 1, a + 1});
        }
    }
    return g;
}

struct Corner {
    int p, t, n;
    bool operator==(const Corner&) const = default;
};
struct Hash {
    size_t operator()(const Corner& k) const {
        return (size_t(k.p) * 1000003 + size_t(k.t + 1)) * 1000033 + size_t(k.n + 1);
    }
};

int indexOf(std::string_view part, size_t count) {
    int n = 0;
    auto result = std::from_chars(part.data(), part.data() + part.size(), n);
    if (result.ec != std::errc{} || result.ptr != part.data() + part.size() || n == 0)
        throw std::runtime_error("invalid OBJ index");
    int index = n < 0 ? int(count) + n : n - 1;
    if (index < 0 || size_t(index) >= count) throw std::runtime_error("OBJ index out of range");
    return index;
}

struct ObjReader {
    std::vector<Vec3> positions, normals;
    std::vector<std::array<float, 2>> uv;
    std::unordered_map<Corner, uint32_t, Hash> shared;
    std::vector<Corner> face;
    Geometry g;

    Corner parse(std::string_view text) const {
        auto slash = text.find('/');
        Corner c{indexOf(text.substr(0, slash), positions.size()), -1, -1};
        if (slash == text.npos) return c;
        text.remove_prefix(slash + 1);
        slash = text.find('/');
        if (slash != 0) c.t = indexOf(text.substr(0, slash), uv.size());
        if (slash != text.npos) c.n = indexOf(text.substr(slash + 1), normals.size());
        return c;
    }
    uint32_t vertex(Corner c, Vec3 normal) {
        uint32_t i = uint32_t(g.vertices.size());
        if (c.n >= 0) {
            auto [it, inserted] = shared.emplace(c, i);
            if (!inserted) return it->second;
            normal = normals[c.n];
        }
        if (i >= Geometry::maxVertices) throw std::runtime_error("too many OBJ vertices");
        auto tex = c.t >= 0 ? uv[c.t] : std::array<float, 2>{};
        g.vertices.push_back({positions[c.p], normal, tex[0], tex[1]});
        return i;
    }
    void line(std::istringstream& row) {
        std::string kind;
        if (!(row >> kind)) return;
        if (kind == "v" || kind == "vn") {
            auto& list = kind == "v" ? positions : normals;
            Vec3 p;
            if (!(row >> p.x >> p.y >> p.z) || !p.valid() || list.size() >= Geometry::maxVertices)
                throw std::runtime_error("invalid OBJ position or normal");
            list.push_back(p);
        } else if (kind == "vt") {
            float u, v;
            if (!(row >> u >> v) || uv.size() >= Geometry::maxVertices)
                throw std::runtime_error("invalid OBJ texture coordinate");
            uv.push_back({u, 1 - v});
        } else if (kind == "f") {
            face.clear();
            std::string part;
            while (row >> part)
                face.push_back(parse(part));
            if (face.size() < 3 || face.size() > 4096)
                throw std::runtime_error("OBJ faces require 3..4096 corners");
            if (g.indices.size() + (face.size() - 2) * 3 > Geometry::maxIndices)
                throw std::runtime_error("too many OBJ triangles");
            // Convex polygons use one flat normal unless the file supplies normals.
            Vec3 normal{};
            auto origin = positions[face[0].p];
            for (size_t i = 2; i < face.size(); ++i)
                normal = normal +
                         (positions[face[i - 1].p] - origin).cross(positions[face[i].p] - origin);
            normal = normal.unit();
            auto first = vertex(face[0], normal);
            auto previous = vertex(face[1], normal);
            for (size_t i = 2; i < face.size(); ++i) {
                auto next = vertex(face[i], normal);
                g.indices.insert(g.indices.end(), {first, previous, next});
                previous = next;
            }
        }
    }
};
} // namespace

Geometry readObj(const std::filesystem::path& path) {
    if (!files::exists(path)) throw std::runtime_error("cannot open OBJ: " + path.string());
    if (files::size(path) > 64 * 1024 * 1024) throw std::runtime_error("OBJ exceeds 64 MiB");
    std::istringstream in(files::read(path));
    ObjReader reader;
    std::string line;
    size_t number = 0;
    while (std::getline(in, line)) {
        ++number;
        try {
            if (line.size() > 65536) throw std::runtime_error("OBJ line too long");
            std::istringstream row(line.substr(0, line.find('#')));
            reader.line(row);
        } catch (const std::runtime_error& e) {
            throw std::runtime_error(path.filename().string() + ":" + std::to_string(number) +
                                     ": " + e.what());
        }
    }
    if (in.bad()) throw std::runtime_error("error reading OBJ");
    if (reader.g.indices.empty()) throw std::runtime_error("OBJ contains no faces");
    return std::move(reader.g);
}

Geometry cube() {
    Geometry g;
    Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    Vec3 low{-0.5f, -0.5f, -0.5f}, high{0.5f, 0.5f, 0.5f};
    quad(g, low, z, y);
    quad(g, low, x, z);
    quad(g, low, y, x);
    quad(g, high, y * -1, z * -1);
    quad(g, high, z * -1, x * -1);
    quad(g, high, x * -1, y * -1);
    return g;
}
Geometry plane() {
    Geometry g;
    quad(g, {-0.5f, 0, 0.5f}, {1, 0, 0}, {0, 0, -1});
    return g;
}
Geometry sphere(int segments, int rings) {
    subdivisions(segments);
    subdivisions(rings, 2);
    return surface(
        segments, rings,
        [](float x, float z, float t) {
            float a = pi * (t - 0.5f);
            float r = (t == 0 || t == 1) ? 0.f : std::cos(a);
            Vec3 n{x * r, std::sin(a), z * r};
            return Vertex{n * 0.5f, n, 0, 0};
        },
        true, true);
}
Geometry cylinder(int segments, float top) {
    subdivisions(segments);
    if (!(top >= 0 && top <= 1)) throw std::runtime_error("top radius ratio must be in 0..1");
    auto g = surface(
        segments, 1,
        [=](float x, float z, float t) {
            float r = (t == 0 ? 1.f : top) * 0.5f;
            return Vertex{{x * r, t - 0.5f, z * r}, {x, (1 - top) * 0.5f, z}, 0, 0};
        },
        false, top == 0);
    for (int end = 0; end < 2; ++end) {
        if (end && top == 0) continue;
        float y = end ? 0.5f : -0.5f;
        auto center = uint32_t(g.vertices.size());
        Vec3 normal{0, y * 2, 0};
        g.vertices.push_back({{0, y, 0}, normal, 0.5f, 0.5f});
        for (int i = 0; i < segments; ++i) {
            float a = 2 * pi * i / segments;
            float x = 0.5f * std::cos(a), z = 0.5f * std::sin(a), r = end ? top : 1.f;
            g.vertices.push_back({{x * r, y, z * r}, normal, x + 0.5f, z + 0.5f});
            uint32_t a1 = center + 1 + i, b = center + 1 + (i + 1) % segments;
            if (end) std::swap(a1, b);
            g.indices.insert(g.indices.end(), {center, a1, b});
        }
    }
    return g;
}
Geometry torus(int segments, int sides, float tube) {
    subdivisions(segments);
    subdivisions(sides);
    if (!(tube > 0 && tube < 0.25f)) throw std::runtime_error("tube radius must be in (0, 0.25)");
    return surface(segments, sides, [=](float x, float z, float t) {
        float a = t == 1 ? 0.f : 2 * pi * t;
        Vec3 n{x * std::cos(a), std::sin(a), z * std::cos(a)};
        return Vertex{Vec3{x, 0, z} * (0.5f - tube) + n * tube, n, 0, 0};
    });
}
} // namespace castrel
