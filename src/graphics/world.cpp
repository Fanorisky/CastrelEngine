#include "pipeline.hpp"
#include "scene.hpp"
#include "shaders.hpp"
#include <set>

namespace castrel {
namespace {
Vec3 lift(const Matrix& m, Vec3 n) {
    const auto& v = m.v;
    const Vec3 x{v[0], v[1], v[2]}, y{v[4], v[5], v[6]}, z{v[8], v[9], v[10]};
    const auto out = y.cross(z) * n.x + z.cross(x) * n.y + x.cross(y) * n.z;
    const float length = out.length();
    return length > 0 ? out * ((m.mirrored() ? -1 : 1) / length) : n;
}
} // namespace

// The parts of a model inside of a flat box, as vertices with eight numbers in the space of `group`.
std::vector<float> Scene::decal(int64_t handle, const Matrix& place, const Matrix& group, Vec3 point, Vec3 normal,
                                float turn, Vec3 size) {
    if (!point.valid() || !normal.valid() || normal.length() < 1e-6f || !size.valid() || !std::isfinite(turn) ||
        !(size.x > 0 && size.y > 0 && size.z > 0))
        throw std::runtime_error("invalid place or size of a decal");
    const auto z = normal.unit();
    const auto side = (std::abs(z.y) > 0.99f ? Vec3{0, 0, 1} : Vec3{0, 1, 0}).cross(z).unit();
    const auto above = z.cross(side);
    const auto x = side * std::cos(turn) + above * std::sin(turn), y = z.cross(x);
    const auto half = size * 0.5f;
    const auto& loaded = exact(handle);
    std::vector<float> result;
    if (group.flat()) return result;
    const auto back = group.inverse();
    struct Corner {
        Vec3 position, normal, box;
    };
    for (const auto& part : loaded.parts) {
        const auto world = loaded.nodes.empty() ? place : place * part.transform;
        if (!part.visible || world.flat()) continue;
        const auto inside = world.inverse();
        const auto& mesh = *loaded.meshes[part.geometry];
        std::optional<Tree> temporary;
        tree(mesh, part.rest != SIZE_MAX, temporary)
            .around(inside.point(point), half.length() * inside.radiusScale(), [&](const std::array<Vec3, 3>& corners, size_t at) {
                std::vector<Corner> shape;
                for (size_t i = 0; i < 3; ++i) {
                    const auto spot = world.point(corners[i]);
                    const auto off = spot - point;
                    shape.push_back({spot, lift(world, mesh.cpu->vertices[mesh.cpu->indices[at * 3 + i]].normal),
                                     {off.dot(x) / half.x, off.dot(y) / half.y, off.dot(z) / half.z}});
                }
                auto face = (shape[1].position - shape[0].position).cross(shape[2].position - shape[0].position);
                if (world.mirrored()) face = face * -1;
                // Sides and backs would show stripes.
                if (!(face.dot(z) > face.length() * 0.2f)) return;
                for (int plane = 0; plane < 6 && !shape.empty(); ++plane) {
                    const auto gap = [plane](const Corner& c) {
                        const float value = plane / 2 == 0 ? c.box.x : plane / 2 == 1 ? c.box.y : c.box.z;
                        return 1 - (plane % 2 ? value : -value);
                    };
                    std::vector<Corner> kept;
                    for (size_t i = 0; i < shape.size(); ++i) {
                        const auto &a = shape[i], &b = shape[(i + 1) % shape.size()];
                        const float from = gap(a), to = gap(b);
                        if (from >= 0) kept.push_back(a);
                        if ((from > 0 && to < 0) || (from < 0 && to > 0)) {
                            const float t = from / (from - to);
                            const auto mix = [t](Vec3 p, Vec3 q) { return p + (q - p) * t; };
                            kept.push_back({mix(a.position, b.position), mix(a.normal, b.normal), mix(a.box, b.box)});
                        }
                    }
                    shape = std::move(kept);
                }
                for (size_t i = 2; i < shape.size(); ++i)
                    for (const auto* c : {&shape[0], &shape[world.mirrored() ? i : i - 1], &shape[world.mirrored() ? i - 1 : i]}) {
                        const auto p = back.point(c->position + z * (0.004f * std::min({size.x, size.y, 1.f})));
                        const auto n = lift(back, c->normal);
                        for (const float value : {p.x, p.y, p.z, n.x, n.y, n.z, c->box.x * 0.5f + 0.5f, 0.5f - c->box.y * 0.5f})
                            result.push_back(value);
                    }
                if (result.size() > 8000000) throw std::runtime_error("a decal covers too many triangles");
            });
    }
    return result;
}

// Joins models that never move, so that each material takes one draw call.
int64_t Scene::merge(std::span<const int64_t> handles, std::span<const Matrix> places) {
    if (handles.empty() || handles.size() != places.size()) throw std::runtime_error("nothing to merge");
    ModelData data;
    std::set<int64_t> used;
    const auto same = [](const Material& a, const Material& b) {
        const auto key = [](const Material& m) {
            return std::tuple{m.albedo.x, m.albedo.y, m.albedo.z, m.emission, m.roughness, m.metallic, m.repeat, m.texture,
                              m.castsShadow, m.surfaceMap, m.normalMap, m.emissiveMap, m.occlusionMap,
                              std::tuple{m.emissive.x, m.emissive.y, m.emissive.z, m.opacity, m.cutoff, m.alphaMode,
                                         m.normalScale, m.occlusionStrength, m.wireframe, m.unlit, m.shader, m.nearest, m.rules}};
        };
        return key(a) == key(b);
    };
    for (size_t i = 0; i < handles.size(); ++i) {
        const auto& model = exact(handles[i]);
        used.insert(handles[i]);
        for (const auto& part : model.parts) {
            const auto place = model.nodes.empty() ? places[i] : places[i] * part.transform;
            place.affine();
            if (!part.visible || place.flat()) continue;
            const auto& from = *model.meshes[part.geometry]->cpu;
            size_t to = 0;
            while (to < data.parts.size() &&
                   (!same(data.parts[to].material, part.material) ||
                    data.meshes[to].vertices.size() + from.vertices.size() > Geometry::maxVertices ||
                    data.meshes[to].indices.size() + from.indices.size() > Geometry::maxIndices))
                ++to;
            if (to == data.parts.size()) {
                data.meshes.emplace_back();
                Part fresh;
                fresh.geometry = to;
                fresh.material = part.material;
                fresh.name = part.name;
                data.parts.push_back(std::move(fresh));
            }
            auto& mesh = data.meshes[to];
            const auto first = uint32_t(mesh.vertices.size());
            for (auto vertex : from.vertices) {
                vertex.position = place.point(vertex.position);
                vertex.normal = lift(place, vertex.normal);
                mesh.vertices.push_back(vertex);
            }
            for (size_t j = 0; j < from.indices.size(); j += 3) {
                const bool turned = place.mirrored();
                mesh.indices.push_back(first + from.indices[j]);
                mesh.indices.push_back(first + from.indices[j + (turned ? 2 : 1)]);
                mesh.indices.push_back(first + from.indices[j + (turned ? 1 : 2)]);
            }
        }
    }
    if (data.parts.empty()) throw std::runtime_error("nothing to merge");
    const auto result = upload(std::move(data));
    // The materials still use the pictures of the models.
    for (const auto handle : used) {
        retain(handle);
        find(result).holds.push_back(handle);
    }
    return result;
}

int64_t Scene::veil(int64_t id, Vec3 low, Vec3 high) {
    requirePass();
    if (!low.valid() || !high.valid() || low.x > high.x || low.y > high.y || low.z > high.z)
        throw std::runtime_error("invalid box");
    if (!id) id = ++nextVeil;
    const auto& place = current();
    if (!pipeline || frame.pass != Pass::Color || place.flat()) return id;
    const auto middle = (low + high) * 0.5f, half = (high - low) * 0.5f;
    if (!cameraVolume->visible({place.point(middle), half.length() * place.radiusScale()})) {
        pipeline->reveal(id);
        return id;
    }
    const auto eye = place.inverse().point(frame.camera.eye) - middle;
    // Near planes cut boxes open, which would hide what is right in front of the camera.
    const float gap = frame.camera.nearPlane * 2 * place.inverse().radiusScale();
    if (frame.camera.orthoHeight == 0 && std::abs(eye.x) < half.x + gap && std::abs(eye.y) < half.y + gap &&
        std::abs(eye.z) < half.z + gap) {
        pipeline->reveal(id);
        return id;
    }
    frame.veils.push_back({id, place * Matrix{{half.x, 0, 0, 0, 0, half.y, 0, 0, 0, 0, half.z, 0, middle.x, middle.y, middle.z, 1}}});
    if (pipeline->seen(id)) return id;
    ++veiled;
    return -id;
}
void Scene::unveil() {
    if (veiled > 0) --veiled;
}

void Pipeline::reveal(int64_t id) {
    if (const auto known = veils.find(id); known != veils.end()) known->second.seen = true;
}
bool Pipeline::seen(int64_t id) {
    const auto known = veils.find(id);
    return known == veils.end() || known->second.seen || frames - known->second.used > 2;
}
// Asks the graphics card whether anything of a box shows. The answer arrives some frames later.
void Pipeline::ask(const View& frame) {
    if (frame.veils.empty()) return;
    auto& state = device.state;
    if (!box) box.emplace(shader::boxVertex, shader::boxFragment);
    state.use(*box);
    state.bind(boxes);
    state.apply(0, 0, false, false, 0, 0, 0);
    state.depthMask(false);
    const auto look = frame.projection * frame.view;
    const GLint matrix = glGetUniformLocation(box->name(), "matrix");
    for (const auto& [id, place] : frame.veils) {
        auto& veil = veils[id];
        veil.used = frames;
        if (veil.waiting) {
            GLuint ready = 0, any = 1;
            glGetQueryObjectuiv(veil.query, GL_QUERY_RESULT_AVAILABLE, &ready);
            if (!ready) continue;
            glGetQueryObjectuiv(veil.query, GL_QUERY_RESULT, &any);
            veil.seen = any != 0;
        }
        glUniformMatrix4fv(matrix, 1, GL_FALSE, (look * place).v.data());
        glBeginQuery(GL_ANY_SAMPLES_PASSED, veil.query);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 14);
        glEndQuery(GL_ANY_SAMPLES_PASSED);
        veil.waiting = true;
    }
    std::erase_if(veils, [&](const auto& entry) { return frames - entry.second.used > 600; });
    state.usual();
}
} // namespace castrel
