#include "scene.hpp"
#include "../runtime/raster.hpp"
#include "pipeline.hpp"
#include "shading.hpp"
#include <limits>
#include <tuple>

namespace castrel {
namespace {
void range(float n, float low, float high, const char* message) {
    if (!(n >= low && n <= high)) throw std::runtime_error(message);
}
uint8_t channel(float value) {
    return uint8_t(std::clamp(value, 0.f, 1.f) * 255 + 0.5f);
}
uint32_t packed(Vec3 c) {
    return (uint32_t(channel(c.x)) << 16) | (uint32_t(channel(c.y)) << 8) | channel(c.z);
}
} // namespace

Scene::Scene(Device* gpu, SDL_Surface* surface, SDL_Renderer* software, rook::Raster& depth,
             Canvas& sprites)
    : device(gpu), surface(surface), renderer(software), raster(depth), canvas(sprites) {
    if (device) pipeline = std::make_unique<Pipeline>(*device);
}
bool Scene::ranged() {
    return pipeline && !active && pipeline->ranged();
}
Scene::~Scene() {
    if (!device) return;
    try {
        device->activate();
    } catch (...) {
        SDL_Log("Castrel could not reactivate the OpenGL context during shutdown");
    }
}

void Scene::store(Mesh& mesh, Geometry geometry) {
    if (pipeline) mesh.gpu = pipeline->upload(geometry);
    mesh.reach.clear();
    mesh.cpu = std::make_unique<Geometry>(std::move(geometry));
    mesh.tree.reset();
}

void Scene::restore() {
    {
        LostNames lost;
        pipeline.reset();
        for (auto& [id, cloud] : clouds)
            cloud->forget();
        for (auto& [id, model] : models)
            for (auto& mesh : model.meshes)
                mesh->gpu.reset();
        if (particle) particle->gpu.reset();
    }
    pipeline = std::make_unique<Pipeline>(*device);
    for (auto& [id, model] : models) {
        for (auto& mesh : model.meshes)
            if (!mesh->gpu && mesh->cpu) mesh->gpu = pipeline->upload(*mesh->cpu);
        for (auto& part : model.parts)
            if (part.rest != SIZE_MAX) model.meshes[part.geometry]->gpu.reset(), model.meshes[part.geometry]->weights.clear();
        if (std::ranges::any_of(model.parts, [](const Part& p) { return p.rest != SIZE_MAX; })) model.moved = true;
    }
    if (particle) particle->gpu = pipeline->upload(*particle->cpu);
}

int64_t Scene::upload(Geometry data, int64_t replace) {
    ModelData model;
    model.meshes.push_back(std::move(data));
    model.parts.emplace_back();
    return upload(std::move(model), replace);
}

int64_t Scene::upload(ModelData source, int64_t replace) {
    if (active) throw std::runtime_error("finish the scene before uploading a mesh");
    if (replace && !models.contains(replace)) throw std::runtime_error("invalid mesh handle");
    if (!replace && models.size() >= 65536) throw std::runtime_error("mesh limit exceeded");
    if (source.meshes.empty() || source.parts.empty() || source.parts.size() > 65536)
        throw std::runtime_error("model needs 1..65536 mesh parts");
    Model model;
    model.nodes = std::move(source.nodes);
    model.motion = std::make_shared<Motion>(std::move(source.motion));
    model.parts = std::move(source.parts);
    model.meshes.reserve(source.meshes.size());
    model.textures.reserve(source.images.size());
    try {
        for (auto& bitmap : source.images) {
            bitmap.deep = true;
            auto handle = canvas.upload(std::move(bitmap));
            model.textures.push_back(handle);
        }
        for (auto& geometry : source.meshes) {
            auto stored = std::make_shared<Mesh>();
            auto& mesh = *stored;
            mesh.bounds = geometry.validate();
            if (!pipeline) {
                ++previewStats.uploads;
                previewStats.uploadBytes += geometry.vertices.size() * sizeof(Vertex) +
                                            geometry.indices.size() * sizeof(uint32_t);
            }
            store(mesh, std::move(geometry));
            model.meshes.push_back(std::move(stored));
        }
        for (auto& part : model.parts) {
            if (part.geometry >= source.meshes.size() ||
                (part.node != std::numeric_limits<size_t>::max() &&
                 part.node >= model.nodes.size()))
                throw std::runtime_error("invalid model part");
            part.material.validate();
            auto mapTexture = [&](int64_t& index) {
                if (!index) return;
                if (index < 0 || size_t(index) > model.textures.size())
                    throw std::runtime_error("model texture index out of range");
                index = model.textures[size_t(index - 1)];
            };
            mapTexture(part.material.texture);
            mapTexture(part.material.surfaceMap);
            mapTexture(part.material.normalMap);
            mapTexture(part.material.emissiveMap);
            mapTexture(part.material.occlusionMap);
        }
        for (size_t i = 0; i < model.nodes.size(); ++i)
            if (model.nodes[i].parent >= int64_t(i))
                throw std::runtime_error("a model node comes before its parent");
        separate(model);
        settle(model);
        for (const auto& part : model.parts)
            part.transform.validate();
    } catch (...) {
        clearTextures(model);
        throw;
    }
    if (replace) {
        const auto keep = [](const Model& before, Model& after) {
            for (auto& part : after.parts)
                part.material.nearest = before.parts.front().material.nearest;
            if (after.parts.size() == before.parts.size())
                for (size_t i = 0; i < after.parts.size(); ++i)
                    after.parts[i].visible = before.parts[i].visible;
        };
        auto old = std::move(models.at(replace));
        keep(old, model);
        model.references = old.references;
        models.at(replace) = std::move(model);
        for (auto& [id, other] : models) {
            if (other.source != replace) continue;
            auto fresh = copy(replace);
            fresh.references = other.references;
            keep(other, fresh);
            fresh.stance = std::move(other.stance);
            fresh.shapes = std::move(other.shapes);
            fresh.moved = true;
            try {
                for (const auto& lent : other.lent)
                    fresh.lent.push_back(lend(fresh, lent.source));
                if (fresh.nodes.size() == other.nodes.size()) {
                    fresh.turned = std::move(other.turned);
                    fresh.swung = std::move(other.swung);
                    fresh.swings = std::move(other.swings);
                }
                settle(fresh);
            } catch (const std::exception& error) {
                SDL_Log("Castrel resets a pose: %s", error.what());
                fresh = copy(replace);
                fresh.references = other.references;
                keep(other, fresh);
                settle(fresh);
            }
            other = std::move(fresh);
        }
        for (auto texture : old.textures)
            canvas.release(texture);
        return replace;
    }
    models.emplace(++next, std::move(model));
    return next;
}
int64_t Scene::make(Geometry geometry, int64_t replace) {
    if (active) throw std::runtime_error("finish the scene before changing a mesh");
    geometry.fromBuilder = true;
    geometry.complete();
    if (replace) {
        auto& model = find(replace);
        auto& mesh = *model.meshes.front();
        // Copies of a model share its meshes, so they see the change as well.
        if (model.meshes.size() == 1 && model.parts.size() == 1 && model.nodes.empty() &&
            mesh.cpu->vertices.size() == geometry.vertices.size() && mesh.cpu->indices == geometry.indices) {
            mesh.bounds = geometry.validate();
            if (mesh.gpu) pipeline->update(*mesh.gpu, geometry.vertices);
            *mesh.cpu = std::move(geometry);
            mesh.tree.reset();
            for (auto& [id, other] : models)
                if (id == replace || other.source == replace) other.moved = true;
            return replace;
        }
    }
    return upload(std::move(geometry), replace);
}
const Tree& Scene::tree(const Mesh& mesh, bool moving, std::optional<Tree>& temporary) const {
    if (moving) return temporary.emplace(*mesh.cpu);
    auto& stored = const_cast<Mesh&>(mesh).tree;
    if (!stored) stored = std::make_unique<Tree>(*mesh.cpu);
    return *stored;
}
std::optional<RayHit> Scene::cast(int64_t handle, const Matrix& place, Vec3 origin, Vec3 direction,
                                  float limit) {
    if (!origin.valid() || !direction.valid()) throw std::runtime_error("invalid ray");
    const auto& loaded = exact(handle);
    std::optional<RayHit> best;
    for (size_t i = 0; i < loaded.parts.size(); ++i) {
        const auto& part = loaded.parts[i];
        const auto world = loaded.nodes.empty() ? place : place * part.transform;
        if (!part.visible || world.flat()) continue;
        const auto back = world.inverse();
        const auto from = back.point(origin), along = back.point(origin + direction) - from;
        const auto& mesh = *loaded.meshes[part.geometry];
        // Skip a mesh whose sphere the ray does not reach.
        const auto gap = mesh.bounds.center - from;
        const float square = along.dot(along), middle = square > 0 ? gap.dot(along) / square : 0;
        const auto miss = gap - along * std::clamp(middle, 0.f, limit);
        if (miss.dot(miss) > mesh.bounds.radius * mesh.bounds.radius * 1.0001f + 1e-12f) continue;
        std::optional<Tree> temporary;
        const auto hit = tree(mesh, part.rest != SIZE_MAX, temporary).cast(from, along, limit);
        if (!hit) continue;
        limit = hit->distance;
        const auto& geometry = *mesh.cpu;
        const auto& a = geometry.vertices[geometry.indices[hit->triangle * 3]];
        const auto& b = geometry.vertices[geometry.indices[hit->triangle * 3 + 1]];
        const auto& c = geometry.vertices[geometry.indices[hit->triangle * 3 + 2]];
        const auto p = world.point(a.position);
        auto normal = (world.point(b.position) - p).cross(world.point(c.position) - p);
        if (world.mirrored()) normal = normal * -1;
        const float length = normal.length();
        const float w = 1 - hit->b - hit->c;
        best = {limit, origin + direction * limit, length > 0 ? normal * (1 / length) : Vec3{0, 1, 0},
                a.u * w + b.u * hit->b + c.u * hit->c, a.v * w + b.v * hit->b + c.v * hit->c, i};
    }
    return best;
}
std::optional<RayHit> Scene::touch(int64_t handle, const Matrix& place, Vec3 center, float radius) {
    if (!center.valid()) throw std::runtime_error("invalid position");
    range(radius, 0, 1e6f, "invalid radius");
    const auto& loaded = exact(handle);
    std::optional<RayHit> best;
    for (size_t i = 0; i < loaded.parts.size(); ++i) {
        const auto& part = loaded.parts[i];
        const auto world = loaded.nodes.empty() ? place : place * part.transform;
        if (!part.visible || world.flat()) continue;
        const auto back = world.inverse();
        const auto& mesh = *loaded.meshes[part.geometry];
        std::optional<Tree> temporary;
        tree(mesh, part.rest != SIZE_MAX, temporary)
            .around(back.point(center), radius * back.radiusScale(), [&](std::array<Vec3, 3> corners, size_t) {
                for (auto& corner : corners)
                    corner = world.point(corner);
                const auto point = nearest(corners, center);
                const float distance = (center - point).length();
                if (distance > radius) return;
                auto normal = (corners[1] - corners[0]).cross(corners[2] - corners[0]);
                if (world.mirrored()) normal = normal * -1;
                const float length = normal.length();
                if (!(length > 0)) return;
                radius = distance;
                best = {distance, point, normal * (1 / length), 0, 0, i};
            });
    }
    return best;
}
void Scene::lines(std::span<const double> items, float width, float alpha, bool onTop) {
    requirePass();
    if (items.size() % 7) throw std::runtime_error("a line has seven numbers");
    range(width, 0, 1e4f, "invalid line width");
    range(alpha, 0, 1, "invalid opacity");
    auto& to = onTop ? frame.marks : frame.lines;
    if (to.size() + items.size() / 7 > 1000000) throw std::runtime_error("scene line limit exceeded");
    const auto& place = current();
    for (size_t i = 0; i < items.size(); i += 7) {
        const auto* p = &items[i];
        const auto at = [&](size_t j) { return place.point({float(p[j]), float(p[j + 1]), float(p[j + 2])}); };
        if (!(p[6] >= 0 && p[6] <= 0xffffff)) throw std::runtime_error("invalid line color");
        const auto color = rgb(uint32_t(p[6]));
        const Segment segment{at(0), at(3), {color.x, color.y, color.z, alpha}, width};
        if (!segment.from.valid() || !segment.to.valid()) throw std::runtime_error("invalid line");
        to.push_back(segment);
    }
}
int64_t Scene::primitive(int64_t kind, int64_t segments, int64_t rings, double radius) {
    if (segments < 0 || segments > 512 || rings < 0 || rings > 512)
        throw std::runtime_error("invalid mesh subdivisions");
    if (kind == 0) return upload(cube());
    if (kind == 1) return upload(plane());
    if (kind == 2) return upload(sphere(int(segments), int(rings)));
    if (kind == 3) return upload(cylinder(int(segments), float(radius)));
    if (kind == 4) return upload(torus(int(segments), int(rings), float(radius)));
    throw std::runtime_error("unknown mesh primitive");
}
Model& Scene::find(int64_t handle) {
    auto found = models.find(handle);
    if (found == models.end()) throw std::runtime_error("invalid mesh handle");
    return found->second;
}
const Model& Scene::model(int64_t handle) {
    auto& found = find(handle);
    settle(found);
    return found;
}
Sphere Scene::partBounds(int64_t handle, size_t index) {
    const auto& loaded = exact(handle);
    const auto& part = loaded.parts.at(index);
    const auto& bounds = loaded.meshes[part.geometry]->bounds;
    return {part.transform.point(bounds.center), bounds.radius * part.transform.radiusScale()};
}
void Scene::show(int64_t handle, size_t part, bool visible) {
    find(handle).parts.at(part).visible = visible;
}
void Scene::filter(int64_t handle, bool nearest) {
    for (auto& part : find(handle).parts)
        part.material.nearest = nearest;
}
void Scene::only(Pass pass, bool nearest) {
    requirePass();
    if (!device) throw std::runtime_error("render passes need the OpenGL renderer");
    frame.pass = pass;
    frame.nearest = nearest;
}
void Scene::clearTextures(Model& model) {
    for (auto handle : model.textures)
        canvas.release(handle);
}
void Scene::retain(int64_t handle) {
    auto it = models.find(handle);
    if (it == models.end()) throw std::runtime_error("invalid mesh handle");
    ++it->second.references;
}
void Scene::release(int64_t handle) {
    if (active) throw std::runtime_error("finish the scene before releasing a mesh");
    auto found = models.find(handle);
    if (found == models.end()) throw std::runtime_error("invalid mesh handle");
    if (--found->second.references) return;
    clearTextures(found->second);
    const auto source = found->second.source;
    const auto holds = std::move(found->second.holds);
    models.erase(found);
    for (const auto held : holds)
        release(held);
    if (source) release(source);
}

void Scene::begin(const Camera& camera, const Sky& sky) {
    if (active) throw std::runtime_error("a 3D scene is already open");
    if (canvas.grouped()) throw std::runtime_error("a 3D scene cannot be inside a filter");
    if (!camera.eye.valid() || !camera.target.valid())
        throw std::runtime_error("invalid camera position");
    range(camera.fov, 1, 175, "vertical field of view must be in 1..175 degrees");
    range(camera.nearPlane, 0.001f, 1e5f, "invalid near plane");
    range(camera.farPlane, camera.nearPlane * 1.001f, 1e6f, "far plane must exceed the near plane");
    range(sky.intensity, 0, 1000, "invalid sunlight intensity");
    range(sky.ambient, 0, 100, "invalid ambient intensity");
    range(sky.fog, 0, 100, "invalid fog density");
    if (sky.shadowSize &&
        (sky.shadowSize < 128 || sky.shadowSize > 4096 || (sky.shadowSize & (sky.shadowSize - 1))))
        throw std::runtime_error("shadow size must be zero or a power of two from 128 to 4096");
    if (sky.shadowSize) range(sky.shadowRadius, 0.01f, 1e5f, "invalid shadow radius");
    int width = device ? device->width : surface->w, height = device ? device->height : surface->h;
    if (camera.orthoHeight != 0)
        range(camera.orthoHeight, 0.0001f, 1.e6f, "invalid orthographic height");
    if (sky.fogStart != 0 || sky.fogEnd != 0) {
        if (!(sky.fogStart >= 0 && sky.fogEnd > sky.fogStart && sky.fogEnd <= 1.e6f))
            throw std::runtime_error("invalid linear fog range");
    }
    range(sky.shadowBias, 0, 128, "invalid shadow bias");
    range(sky.lens.exposure, 0, 1000, "invalid exposure");
    range(sky.lens.bloom, 0, 100, "invalid bloom");
    range(sky.lens.threshold, 0, 1000, "invalid bloom threshold");
    range(sky.lens.occlusion, 0, 10, "invalid occlusion");
    range(sky.lens.occlusionRadius, 0.001f, 1000, "invalid occlusion radius");
    range(sky.lens.mirror, 0, 10, "invalid screen reflections");
    range(sky.reflections, 0, 100, "invalid reflections");
    if (sky.cascades < 1 || sky.cascades > maxCascades) throw std::runtime_error("a sun has 1 to 4 shadow cascades");
    if (sky.lampSize < 64 || sky.lampSize > 1024 || (sky.lampSize & (sky.lampSize - 1)))
        throw std::runtime_error("the shadow size of lamps must be a power of two from 64 to 1024");
    if (sky.lens.curve < 0 || sky.lens.curve > 3) throw std::runtime_error("invalid tone curve");
    if (sky.filtering < 0 || sky.filtering > 16) throw std::runtime_error("texture filtering must be in 0..16");
    frame.panorama = nullptr;
    if (sky.panorama) {
        const auto& picture = canvas.image(sky.panorama);
        frame.panorama = picture.light;
        frame.panoramaWidth = picture.width;
        frame.panoramaHeight = picture.height;
    }
    frame.camera = camera;
    frame.sky = sky;
    frame.sky.sun = sky.sun.unit();
    frame.lights.clear();
    frame.veils.clear();
    veiled = 0;
    frame.lamps.clear();
    transforms.clear();
    transforms.push_back(Matrix::identity());
    frame.draws.clear();
    frame.own.clear();
    frame.bones.clear();
    ++frames;
    frame.lines.clear();
    frame.marks.clear();
    frame.clouds.clear();
    for (auto& list : frame.ribbons)
        list.clear();
    frame.tiles.clear();
    frame.contours.clear();
    lampVolumes.clear();
    contour = -1;
    outerContours.clear();
    frame.pass = Pass::Color;
    frame.nearest = false;
    look = 0;
    frame.view = Matrix::view(camera.eye, camera.target - camera.eye);
    frame.projection = camera.orthoHeight > 0
                           ? Matrix::orthographic(camera.orthoHeight, float(width) / height,
                                                  camera.nearPlane, camera.farPlane)
                           : Matrix::perspective(camera.fov, float(width) / height,
                                                 camera.nearPlane, camera.farPlane);
    cameraVolume.emplace(frame.projection * frame.view);
    sunVolumes.clear();
    if (device && sky.shadowSize) {
        if (sky.cascades == 1) {
            frame.suns[0] = Matrix::sunlight(camera.target, frame.sky.sun, sky.shadowRadius);
            frame.sunBias[0] = 1;
        } else {
            const float aspect = float(width) / height;
            const bool flat = camera.orthoHeight > 0;
            const float slope = flat ? camera.orthoHeight / 2 : std::tan(camera.fov * pi / 360.f);
            const auto spheres =
                cascadeSpheres(camera.eye, (camera.target - camera.eye).unit(), slope * aspect, slope, flat,
                               camera.nearPlane, std::min(sky.shadowRadius, camera.farPlane), sky.cascades);
            for (size_t i = 0; i < size_t(sky.cascades); ++i) {
                // Tall objects outside of a small area still throw shadows into it.
                const float depth = 2 * std::max(spheres[i].radius, sky.shadowRadius);
                frame.suns[i] = cascadeMatrix(spheres[i], frame.sky.sun, depth, sky.shadowSize);
                frame.sunBias[i] = 2 * spheres[i].radius / depth;
            }
        }
        for (size_t i = 0; i < size_t(sky.cascades); ++i)
            sunVolumes.emplace_back(frame.suns[i]);
    }
    active = true;
}
void Scene::requirePass() const {
    if (!active) throw std::runtime_error("begin a 3D scene before submitting commands");
}
const Matrix& Scene::current() const {
    requirePass();
    return transforms.back();
}
float Scene::push(const Pose& pose) {
    if (transforms.size() >= 256) throw std::runtime_error("node hierarchy too deep");
    auto matrix = Matrix::transform(pose.position, pose.rotation, pose.scale);
    if (const auto& parent = current(); transforms.size() > 1) matrix = parent * matrix;
    matrix.affine();
    transforms.push_back(matrix);
    return (matrix.point({}) - frame.camera.eye).length();
}
void Scene::pop() {
    requirePass();
    if (transforms.size() <= 1) throw std::runtime_error("unbalanced scene transform");
    transforms.pop_back();
}
void Scene::many(int count) {
    requirePass();
    copies = count;
}
void Scene::billboard(Vec3 position, float size, const Material& material) {
    requirePass();
    if (!position.valid() || !(size > 0 && size <= 1.e5f))
        throw std::runtime_error("invalid particle size or position");
    if (!particle) {
        // A single camera-facing quad serves every emitter in this context.
        Geometry quad{{{{-.5f, .5f, 0}, {0, 0, -1}, 0, 0},
                       {{.5f, .5f, 0}, {0, 0, -1}, 1, 0},
                       {{.5f, -.5f, 0}, {0, 0, -1}, 1, 1},
                       {{-.5f, -.5f, 0}, {0, 0, -1}, 0, 1}},
                      {0, 1, 2, 0, 2, 3},
                      {}};
        Mesh mesh;
        mesh.bounds = quad.validate();
        store(mesh, std::move(quad));
        particle.emplace(std::move(mesh));
    }
    const auto& v = frame.view.v;
    auto origin = current().point(position);
    float s = size * current().radiusScale();
    Matrix transform{{v[0] * s, v[4] * s, v[8] * s, 0, v[1] * s, v[5] * s, v[9] * s, 0, v[2], v[6],
                      v[10], 0, origin.x, origin.y, origin.z, 1}};
    queue(0, 0, *particle, particle->bounds, transform, material);
}
// The light of a panel that a surface gets, as in the shader.
static float panelShare(const Light& light, Vec3 place, Vec3 normal) {
    const auto middle = light.position - place;
    auto ahead = light.up.cross(light.right);
    const float area = ahead.length();
    if (middle.dot(ahead) >= 0) return 0;
    const std::array<Vec3, 4> corners{(middle - light.right - light.up).unit(), (middle + light.right - light.up).unit(),
                                      (middle + light.right + light.up).unit(), (middle - light.right + light.up).unit()};
    Vec3 flow{};
    for (size_t i = 0; i < 4; ++i) {
        const auto across = corners[i].cross(corners[(i + 1) % 4]);
        const float sine = across.length();
        flow = flow + across * (sine > 1e-4f ? std::atan2(sine, corners[i].dot(corners[(i + 1) % 4])) / sine : 1);
    }
    flow = flow * ((flow.dot(middle) < 0 ? -1.f : 1.f) / (2 * pi));
    const float size = flow.length();
    return std::max(0.f, (size * size + flow.dot(normal)) / (size + 1)) / (area * 4);
}
void Scene::illuminate(const Light& light) {
    requirePass();
    if (frame.lights.size() >= 256) throw std::runtime_error("a scene supports up to 256 local lights");
    if (!light.position.valid() || !light.direction.valid() || !light.right.valid() || !light.up.valid())
        throw std::runtime_error("invalid light");
    range(light.radius, 0.001f, 1e6f, "invalid light radius");
    range(light.power, 0, 1e6f, "invalid light power");
    if (light.outer != -1) {
        range(light.outer, 0.001f, pi * 0.5f, "spotlight outer angle must be below 90 degrees");
        range(light.inner, 0, light.outer, "spotlight inner angle must be within the outer cone");
    }
    auto& stored = frame.lights.emplace_back(light);
    if (light.outer >= 0) stored.direction = light.direction.unit();
    auto& [first, cone] = frame.lamps.emplace_back();
    first = -1;
    cone = 0;
    if (light.panel()) {
        size_t panels = 0;
        for (const auto& other : frame.lights)
            panels += other.panel();
        if (light.casts) throw std::runtime_error("an area light casts no shadows");
        if (panels > 128) throw std::runtime_error("a scene supports up to 128 area lights");
    }
    if (!light.casts || !device || light.power == 0) return;
    const bool narrow = light.outer >= 0 && light.outer <= widestCone;
    first = int(frame.tiles.size());
    if (first + (narrow ? 1 : 6) > maxLampTiles)
        throw std::runtime_error("the lamps of a scene cast up to 24 shadows: 6 for a point light and 1 for a spotlight");
    const float border = lampBorder(frame.sky.lampSize);
    if (narrow) {
        cone = border / std::tan(light.outer);
        frame.tiles.push_back(lampLens(cone, light.radius) * lampCone(light.position, stored.direction));
    } else {
        for (int side = 0; side < 6; ++side)
            frame.tiles.push_back(lampLens(border, light.radius) * lampSide(light.position, side));
    }
    for (size_t i = size_t(first); i < frame.tiles.size(); ++i)
        lampVolumes.emplace_back(frame.tiles[i]);
}
uint32_t Scene::shadows(const Material& material, const Sphere& bounds) const {
    if (!material.castsShadow || material.alphaMode == Blend) return 0;
    uint32_t bits = 0;
    for (size_t i = 0; i < sunVolumes.size(); ++i)
        if (copies || sunVolumes[i].visible(bounds)) bits |= 1u << i;
    for (size_t i = 0; i < lampVolumes.size(); ++i)
        if (copies || lampVolumes[i].visible(bounds)) bits |= 1u << (i + maxCascades);
    return bits;
}
void Scene::outline(Vec3 color, float width, bool onTop) {
    requirePass();
    range(width, 0, 64, "an outline is up to 64 units wide");
    if (width <= 0) {
        contour = outerContours.empty() ? -1 : outerContours.back();
        if (!outerContours.empty()) outerContours.pop_back();
        return;
    }
    outerContours.push_back(contour);
    contour = -1;
    if (!device || frame.pass != Pass::Color) return;
    const Contour next{color, width, onTop};
    const auto found = std::ranges::find_if(frame.contours, [&](const Contour& c) {
        return c.width == next.width && c.onTop == next.onTop && c.color.x == next.color.x &&
               c.color.y == next.color.y && c.color.z == next.color.z;
    });
    contour = int(found - frame.contours.begin());
    if (found == frame.contours.end()) frame.contours.push_back(next);
}
void Scene::disguise() {
    const auto look = device->look;
    frame.sky.background = false;
    frame.sky.fog = 0;
    frame.sky.reflections = 0;
    frame.sky.lens = {};
    for (auto& draw : frame.draws) {
        // Only its own shader knows the places of many copies.
        if (draw.many) continue;
        const auto& m = draw.maps;
        size_t mix = std::hash<const void*>{}(draw.mesh) >> 4;
        for (const int64_t value :
             {m.shader, m.base, m.surface, m.normal, m.emission, m.occlusion, int64_t(m.alphaMode)})
            mix = mix * 31 + size_t(value);
        const auto color = batchColor(mix ^ mix >> 7);
        const auto rules = m.rules;
        draw.maps = {};
        draw.maps.unlit = true;
        draw.maps.wireframe = look == Look::Wireframe;
        draw.maps.mirrored = m.mirrored;
        draw.own = -1;
        auto& copy = draw.instance;
        copy.emission = 0;
        copy.emissive = {};
        copy.opacity = 1;
        copy.albedo = {1, 1, 1};
        if (look == Look::Batches) {
            draw.maps.rules = rules;
            copy.albedo = {float(color >> 16 & 255) / 255, float(color >> 8 & 255) / 255,
                           float(color & 255) / 255};
        } else if (look == Look::Overdraw) {
            draw.maps.alphaMode = Blend;
            draw.maps.rules.depthTest = Always;
            draw.maps.rules.depthWrite = false;
            copy.opacity = 0.12f;
        }
    }
}
void Scene::queue(int64_t handle, size_t partIndex, const Mesh& mesh, const Sphere& bounds, const Matrix& transform,
                  const Material& material, int bones) {
    material.validate();
    transform.affine();
    if (transform.flat()) return;
    // The other passes cannot run a shader, so nothing would place its copies.
    if (copies && frame.pass != Pass::Color) return;
    if (material.shader && device) device->shading->require(material.shader, rksl::Kind::Surface);
    // The software renderer cannot place the copies.
    if (copies && !device) return;
    if (copies) {
        if (!material.shader) throw std::runtime_error("copies need a material with a shader");
        device->shading->requireMany(material.shader);
    }
    auto center = transform.point(bounds.center);
    auto radius = bounds.radius * transform.radiusScale();
    bool visible = !veiled && (copies || cameraVolume->visible({center, radius}));
    const auto shadow = shadows(material, {center, radius});
    if (!visible) ++(device ? device->stats : previewStats).culled;
    if (!visible && !shadow) return;
    if (frame.draws.size() >= 1000000) throw std::runtime_error("scene instance limit exceeded");
    Maps maps{frame.pass == Pass::Color ? material.shader : 0, material.texture,      material.surfaceMap, material.normalMap, material.emissiveMap,
              material.occlusionMap, material.alphaMode,  material.wireframe, material.unlit, material.nearest || frame.nearest,
              material.rules.cull != 0 && transform.mirrored(), material.rules};
    int own = -1;
    if (maps.shader && device)
        if (const auto extra = device->shading->own(material.shader); extra.vectors) {
            own = int(frame.own.size());
            frame.own.push_back(extra.values);
        }
    frame.draws.push_back({&mesh,
                           handle,
                           partIndex,
                           maps,
                           visible,
                           shadow,
                           (center - frame.camera.eye).length(),
                           {transform, material.albedo, material.emission, material.roughness,
                            material.metallic, material.repeat, material.emissive, material.opacity,
                            material.cutoff, material.normalScale, material.occlusionStrength},
                           own,
                           copies,
                           contour});
    // The row that is always zero tells the shader where the joints are.
    frame.draws.back().instance.model.v[3] = float(bones);
}
void Scene::draw(int64_t handle, const Matrix& root, const Material* overrideMaterial,
                 bool wireframe) {
    requirePass();
    auto& loaded = find(handle);
    settle(loaded);
    for (size_t i = 0; i < loaded.parts.size(); ++i) {
        const auto& part = loaded.parts[i];
        if (!part.visible) continue;
        auto transform = loaded.nodes.empty() ? root : root * part.transform;
        auto material = overrideMaterial ? *overrideMaterial : part.material;
        material.wireframe = material.wireframe || wireframe;
        if (frame.pass == Pass::MaterialId)
            material.emission = float(look + (overrideMaterial || part.look == SIZE_MAX ? 1 : int64_t(part.look) + 1));
        const auto& own = *loaded.meshes[part.geometry];
        if (light(loaded, part)) {
            // Copies with the same vertices share a draw call.
            const bool shaped = own.gpu != nullptr;
            queue(shaped || !loaded.source ? handle : loaded.source, shaped ? part.geometry : part.rest,
                  shaped ? own : *loaded.meshes[part.rest], own.bounds, transform, material, boneRow(loaded, part.skin));
        } else {
            queue(handle, part.geometry, own, own.bounds, transform, material);
        }
    }
}
void Scene::each(int64_t handle, std::span<const double> items, const Material& material) {
    const auto root = current();
    const bool nested = transforms.size() > 1;
    auto& loaded = find(handle);
    settle(loaded);
    const size_t count = items.size() / copyStride;
    if (count > 1000000 - std::min<size_t>(1000000, frame.draws.size()))
        throw std::runtime_error("scene instance limit exceeded");
    frame.draws.reserve(std::max(frame.draws.capacity(), frame.draws.size() + count));
    for (size_t i = 0; i < loaded.parts.size(); ++i) {
        const auto& part = loaded.parts[i];
        if (!part.visible) continue;
        // Only what differs between the copies is calculated again.
        size_t first = SIZE_MAX;
        const auto& placed = *loaded.meshes[part.geometry];
        const bool skinned = light(loaded, part);
        const auto& mesh = skinned && !placed.gpu ? *loaded.meshes[part.rest] : placed;
        const auto& around = placed.bounds;
        const int bones = skinned ? boneRow(loaded, part.skin) : 0;
        for (size_t j = 0; j < items.size(); j += copyStride) {
            const auto* p = &items[j];
            const auto vector = [&](size_t at) {
                return Vec3{float(p[at]), float(p[at + 1]), float(p[at + 2])};
            };
            if (!(p[9] >= 0 && p[9] <= 0xffffff)) throw std::runtime_error("invalid mesh color");
            auto transform = Matrix::transform(vector(0), vector(3), vector(6));
            if (nested) transform = root * transform;
            if (!loaded.nodes.empty()) transform = transform * part.transform;
            const auto tint = rgb(uint32_t(p[9]));
            const Vec3 albedo{material.albedo.x * tint.x, material.albedo.y * tint.y,
                              material.albedo.z * tint.z};
            if (first == SIZE_MAX || material.shader || copies) {
                auto own = material;
                own.albedo = albedo;
                if (frame.pass == Pass::MaterialId) own.emission = float(look + 1);
                const auto before = frame.draws.size();
                queue(handle, part.geometry, mesh, around, transform, own, bones);
                if (frame.draws.size() > before) first = before;
                continue;
            }
            transform.affine();
            if (transform.flat()) continue;
            const Sphere bounds{transform.point(around.center), around.radius * transform.radiusScale()};
            const bool visible = !veiled && cameraVolume->visible(bounds);
            const auto shadow = shadows(material, bounds);
            if (!visible) ++(device ? device->stats : previewStats).culled;
            if (!visible && !shadow) continue;
            auto& draw = frame.draws.emplace_back(frame.draws[first]);
            draw.visible = visible;
            draw.shadow = shadow;
            draw.distance = (bounds.center - frame.camera.eye).length();
            draw.instance.model = transform;
            draw.instance.model.v[3] = float(bones);
            draw.instance.albedo = albedo;
            draw.maps.mirrored = material.rules.cull != 0 && transform.mirrored();
        }
    }
}
int64_t Scene::makeCloud(int64_t capacity) {
    if (capacity < 1 || capacity > 1000000) throw std::runtime_error("a cloud holds 1 to 1000000 particles");
    clouds.emplace(nextCloud, std::make_shared<Cloud>(size_t(capacity)));
    return nextCloud++;
}
Cloud& Scene::cloud(int64_t id) {
    const auto found = clouds.find(id);
    if (found == clouds.end()) throw std::runtime_error("invalid particle cloud");
    return *found->second;
}
void Scene::releaseCloud(int64_t id) {
    cloud(id);
    if (device) device->activate();
    clouds.erase(id);
}
void Scene::drawCloud(int64_t id, CloudDraw item, std::span<const double> sizes,
                      std::span<const double> colors, bool local) {
    requirePass();
    auto& source = cloud(id);
    if (!source.used || item.time >= source.last) return;
    constexpr auto most = CloudDraw::stops;
    if (sizes.empty() || sizes.size() % 2 || sizes.size() > most * 2 || colors.empty() || colors.size() % 5 ||
        colors.size() > most * 5)
        throw std::runtime_error("particles take up to eight sizes and colors");
    if (!(item.size >= 0 && item.size <= 1e5f && item.drag >= 0 && item.brightness >= 0 &&
          item.stretch >= 0 && item.gravity.valid()))
        throw std::runtime_error("invalid particle settings");
    if (item.image) canvas.image(item.image);
    item.sizeCount = int(sizes.size() / 2);
    for (size_t i = 0; i < sizes.size(); ++i)
        item.sizes[i / 2][i % 2] = float(sizes[i]);
    item.colorCount = int(colors.size() / 5);
    for (size_t i = 0; i < colors.size(); ++i)
        if (i % 5)
            item.colors[i / 5][i % 5 - 1] = float(colors[i]);
        else
            item.places[i / 5] = float(colors[i]);
    item.place = local ? current() : Matrix::identity();
    item.cloud = clouds.at(id);
    if (device) {
        if (frame.pass == Pass::Color) frame.clouds.push_back(std::move(item));
        return;
    }
    // Without a graphics card, every particle is an object with the whole image.
    transforms.push_back(item.place);
    for (size_t i = 0; i < source.used; ++i) {
        const auto& spark = source.sparks[i];
        const float age = float(item.time - source.epoch) - spark.birth;
        if (age < 0 || age >= spark.life) continue;
        Vec3 position, velocity;
        item.at(spark, age, position, velocity);
        const float size = item.sizeAt(age / spark.life) * item.size * spark.scale;
        const auto color = item.colorAt(age / spark.life);
        if (size < 1e-4f || color[3] <= 0.002f) continue;
        Material material;
        material.albedo = {color[0], color[1], color[2]};
        material.opacity = std::min(color[3], 1.f);
        material.texture = item.image;
        material.alphaMode = Blend;
        material.castsShadow = false;
        material.unlit = true;
        billboard(position, size, material);
    }
    transforms.pop_back();
}
void Scene::ribbon(std::span<const double> points, bool additive) {
    requirePass();
    constexpr size_t stride = 6;
    if (points.size() % stride) throw std::runtime_error("invalid trail");
    if (points.size() < 2 * stride) return;
    auto& to = frame.ribbons[additive];
    const size_t count = points.size() / stride;
    const auto place = [&](size_t i) {
        const auto* p = &points[i * stride];
        const Vec3 v{float(p[0]), float(p[1]), float(p[2])};
        if (!v.valid()) throw std::runtime_error("invalid trail");
        return v;
    };
    std::array<RibbonVertex, 2> before;
    for (size_t i = 0; i < count; ++i) {
        const auto* p = &points[i * stride];
        const Vec3 here = place(i);
        const Vec3 way = place(std::min(i + 1, count - 1)) - place(i ? i - 1 : 0);
        const Vec3 toEye = frame.camera.orthoHeight > 0 ? frame.camera.eye - frame.camera.target
                                                        : frame.camera.eye - here;
        Vec3 side = way.cross(toEye);
        const float length = side.length();
        side = length > 1e-12f ? side * (float(p[3]) / length) : Vec3{};
        if (!(p[4] >= 0 && p[4] <= 0xffffff)) throw std::runtime_error("invalid trail color");
        const auto color = rgb(uint32_t(p[4]));
        const std::array<float, 4> dye{color.x, color.y, color.z, float(std::clamp(p[5], 0., 1.))};
        const std::array<RibbonVertex, 2> now{{{here + side, dye}, {here - side, dye}}};
        if (i) to.insert(to.end(), {before[0], before[1], now[0], now[0], before[1], now[1]});
        before = now;
    }
}
void Scene::previewRibbons() {
    const float focal = frame.projection.v[5] * surface->h * 0.5f;
    Rules rules;
    rules.depthWrite = false;
    for (const auto& list : frame.ribbons)
        for (size_t i = 0; i < list.size(); i += 3) {
            rook::Raster::Point points[3];
            std::array<float, 4> color{};
            for (size_t j = 0; j < 3; ++j) {
                const auto p = frame.view.point(list[i + j].position);
                points[j] = {p.x, p.y, p.z};
                for (size_t c = 0; c < 4; ++c)
                    color[c] += list[i + j].color[c] / 3;
            }
            const rook::Raster::SurfaceStyle style{nullptr, Blend, color[3], 0, frame.camera.orthoHeight > 0,
                                                   false, 0, frame.sky.horizon, rules};
            raster.project(*surface, points, focal, packed({color[0], color[1], color[2]}),
                           frame.camera.nearPlane, frame.camera.farPlane, style);
        }
}
void Scene::submit(int64_t handle, const Pose& pose, const Material& material) {
    draw(handle, Matrix::transform(pose.position, pose.rotation, pose.scale), &material);
}
void Scene::drawModel(int64_t handle, const Pose& pose) {
    draw(handle, Matrix::transform(pose.position, pose.rotation, pose.scale), nullptr);
}
void Scene::end() {
    requirePass();
    if (transforms.size() != 1) throw std::runtime_error("unbalanced scene transform");
    // Use stable IDs rather than pointer addresses to keep replay order reproducible.
    // Opaque surfaces write depth before translucent surfaces are drawn back to front.
    auto order = [](const Draw& a, const Draw& b) {
        if (a.maps.rules.order != b.maps.rules.order) return a.maps.rules.order < b.maps.rules.order;
        bool transparent = a.maps.alphaMode == Blend;
        if (transparent != (b.maps.alphaMode == Blend)) return !transparent;
        if (transparent) return a.distance > b.distance;
        return std::tie(a.id, a.part, a.maps) < std::tie(b.id, b.part, b.maps);
    };
    if (!std::is_sorted(frame.draws.begin(), frame.draws.end(), order))
        std::stable_sort(frame.draws.begin(), frame.draws.end(), order);
    if (pipeline) {
        if (device->look != Look::Picture && frame.pass == Pass::Color) disguise();
        pipeline->render(frame);
    } else
        preview();
    frame.draws.clear();
    copies = 0;
    active = false;
}
void Scene::preview() {
    auto& sky = frame.sky;
    if (sky.background && sky.panorama) {
        if (!SDL_FlushRenderer(renderer)) throw std::runtime_error(SDL_GetError());
        const auto& map = canvas.image(sky.panorama);
        auto& v = frame.view.v;
        for (int y = 0; y < surface->h; ++y) {
            auto* row = static_cast<uint8_t*>(surface->pixels) + y * surface->pitch;
            float py = (1 - 2 * (float(y) + .5f) / surface->h) / frame.projection.v[5];
            for (int x = 0; x < surface->w; ++x) {
                float px = (2 * (float(x) + .5f) / surface->w - 1) / frame.projection.v[0];
                Vec3 ray{v[0] * px + v[1] * py + v[2], v[4] * px + v[5] * py + v[6],
                         v[8] * px + v[9] * py + v[10]};
                float u = .5f + std::atan2(ray.x, ray.z) / (2 * pi);
                float t = .5f - std::asin(std::clamp(ray.y / ray.length(), -1.f, 1.f)) / pi;
                int tx = std::clamp(int(u * map.width), 0, map.width - 1);
                int ty = std::clamp(int(t * map.height), 0, map.height - 1);
                std::copy_n(map.pixels.data() + 4 * (ty * map.width + tx), 3, row + x * 4);
                row[x * 4 + 3] = 255;
            }
        }
    } else if (sky.background) {
        for (int y = 0; y < surface->h; ++y) {
            float t = std::clamp(1 - 2.f * y / surface->h, 0.f, 1.f);
            auto color = sky.horizon * (1 - t) + sky.zenith * t;
            SDL_SetRenderDrawColor(renderer, channel(color.x), channel(color.y), channel(color.z),
                                   255);
            SDL_RenderLine(renderer, 0, y, surface->w - 1, y);
        }
    }
    if (!SDL_FlushRenderer(renderer)) throw std::runtime_error(SDL_GetError());
    raster.clear();
    float focal = frame.projection.v[5] * surface->h * 0.5f;
    bool outlined = false;
    for (auto& draw : frame.draws) {
        if (!outlined && draw.maps.alphaMode == Blend) {
            outlined = true;
            previewLines(frame.lines, true);
        }
        if (!draw.visible) continue;
        const auto& geometry = *draw.mesh->cpu;
        auto& item = draw.instance;
        ++previewStats.models;
        ++previewStats.draws;
        previewStats.triangles += geometry.indices.size() / 3;
        rook::Raster::SurfaceStyle style{draw.maps.base ? &canvas.image(draw.maps.base) : nullptr,
                                         draw.maps.alphaMode,
                                         item.opacity,
                                         item.cutoff,
                                         frame.camera.orthoHeight > 0,
                                         draw.maps.wireframe,
                                         0,
                                         sky.horizon,
                                         draw.maps.rules};
        for (size_t i = 0; i < geometry.indices.size(); i += 3) {
            Vec3 vertices[3];
            rook::Raster::Point points[3];
            for (int j = 0; j < 3; ++j) {
                auto& vertex = geometry.vertices[geometry.indices[i + j]];
                vertices[j] = item.model.point(vertex.position);
                auto p = frame.view.point(vertices[j]);
                points[j] = {p.x, p.y, p.z, vertex.u * item.repeat, vertex.v * item.repeat};
            }
            auto normal = (vertices[1] - vertices[0]).cross(vertices[2] - vertices[0]);
            float length = normal.length();
            if (!(length > 1e-12f) || !std::isfinite(length)) continue;
            normal = normal * (1.f / length);
            if (const int cull = draw.maps.rules.cull) {
                const auto toEye = frame.camera.orthoHeight > 0 ? frame.camera.eye - frame.camera.target
                                                                : frame.camera.eye - vertices[0];
                if ((normal.dot(toEye) < 0) != draw.maps.mirrored ? cull == 1 : cull == 2) continue;
            }
            auto center = (vertices[0] + vertices[1] + vertices[2]) * (1.f / 3);
            float direct = std::max(0.f, normal.dot(sky.sun)) * sky.intensity / pi;
            float base = sky.ambient + item.emission;
            Vec3 brightness = sky.light * direct + Vec3{base, base, base};
            for (const auto& light : frame.lights) {
                auto diff = light.position - center;
                float distance = diff.length();
                if (distance < 1e-5f || distance >= light.radius) continue;
                float falloff = 1 - distance * distance / (light.radius * light.radius);
                if (light.panel()) {
                    brightness = brightness + light.color * (panelShare(light, center, normal) * light.power * falloff * falloff);
                    continue;
                }
                float cone = 1;
                if (light.outer != -1) {
                    float c = light.direction.dot(diff * (-1.f / distance));
                    cone = std::clamp(
                        (c - std::cos(light.outer)) /
                            std::max(1.e-5f, std::cos(light.inner) - std::cos(light.outer)),
                        0.f, 1.f);
                }
                float power = std::max(0.f, normal.dot(diff * (1.f / distance))) * light.power *
                              falloff * falloff * cone;
                brightness = brightness + light.color * (power / (pi * (1 + distance * distance)));
            }
            auto tint = item.albedo;
            Vec3 color{tint.x * std::sqrt(std::max(0.f, brightness.x)),
                       tint.y * std::sqrt(std::max(0.f, brightness.y)),
                       tint.z * std::sqrt(std::max(0.f, brightness.z))};
            if (draw.maps.unlit) color = tint;
            color = color + item.emissive;
            float distance = (center - frame.camera.eye).length();
            style.fog =
                sky.fogEnd > sky.fogStart
                    ? std::clamp((distance - sky.fogStart) / (sky.fogEnd - sky.fogStart), 0.f, 1.f)
                    : 1 - std::exp(-sky.fog * distance);
            raster.project(*surface, points, focal, packed(color), frame.camera.nearPlane,
                           frame.camera.farPlane, style);
        }
    }
    if (!outlined) previewLines(frame.lines, true);
    previewRibbons();
    previewLines(frame.marks, false);
}
void Scene::previewLines(const std::vector<Segment>& segments, bool hidden) {
    const float focal = frame.projection.v[5] * surface->h * 0.5f;
    const bool flat = frame.camera.orthoHeight > 0;
    Rules rules;
    rules.depthWrite = false;
    if (!hidden) rules.depthTest = Always;
    for (const auto& line : segments) {
        auto a = frame.view.point(line.from), b = frame.view.point(line.to);
        const float edge = frame.camera.nearPlane;
        if (a.z < edge && b.z < edge) continue;
        if (a.z < edge) a = a + (b - a) * ((edge - a.z) / (b.z - a.z));
        if (b.z < edge) b = b + (a - b) * ((edge - b.z) / (a.z - b.z));
        const float da = flat ? 1 : a.z, db = flat ? 1 : b.z;
        float x = b.x / db - a.x / da, y = b.y / db - a.y / da;
        const float length = std::sqrt(x * x + y * y);
        x = length > 1e-9f ? x / length : 1;
        y = length > 1e-9f ? y / length : 0;
        const float half = line.width * 0.5f / focal;
        const auto corner = [&](const Vec3& p, float depth, float end, float side) {
            const float z = p.z * 0.99995f;
            return rook::Raster::Point{p.x + (x * end - y * side) * half * depth, p.y + (y * end + x * side) * half * depth, z};
        };
        const auto p = corner(a, da, -1, -1), q = corner(a, da, -1, 1), r = corner(b, db, 1, -1), s = corner(b, db, 1, 1);
        const float distance = ((line.from + line.to) * 0.5f - frame.camera.eye).length();
        const auto& sky = frame.sky;
        rook::Raster::SurfaceStyle style{nullptr, Blend, line.color[3], 0, flat, false, 0, sky.horizon, rules};
        style.fog = sky.fogEnd > sky.fogStart
                        ? std::clamp((distance - sky.fogStart) / (sky.fogEnd - sky.fogStart), 0.f, 1.f)
                        : 1 - std::exp(-sky.fog * distance);
        const auto color = packed({line.color[0], line.color[1], line.color[2]});
        const rook::Raster::Point first[3]{p, q, r}, second[3]{r, q, s};
        raster.project(*surface, first, focal, color, edge, frame.camera.farPlane, style);
        raster.project(*surface, second, focal, color, edge, frame.camera.farPlane, style);
    }
}
} // namespace castrel
