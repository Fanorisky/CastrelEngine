#include "scene.hpp"
#include "../runtime/raster.hpp"
#include "pipeline.hpp"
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

Scene::Scene(Device* gpu, SDL_Surface* canvas, SDL_Renderer* software, rook::Raster& depth)
    : device(gpu), surface(canvas), renderer(software), raster(depth) {
    if (device) pipeline = std::make_unique<Pipeline>(*device);
}

Scene::~Scene() {
    if (!device) return;
    try {
        device->activate();
    } catch (...) {
        SDL_Log("Castrel could not reactivate the mesh context during shutdown");
    }
}

int64_t Scene::upload(Geometry data, int64_t replace) {
    if (replace && !meshes.contains(replace)) throw std::runtime_error("invalid mesh handle");
    if (active) throw std::runtime_error("finish the scene before uploading a mesh");
    if (meshes.size() >= 65536 || next == std::numeric_limits<int64_t>::max())
        throw std::runtime_error("mesh limit exceeded");
    Model model;
    model.bounds = data.validate();
    if (pipeline)
        model.gpu = pipeline->upload(data);
    else
        model.cpu = std::make_unique<Geometry>(std::move(data));
    if (replace) {
        meshes.at(replace) = std::move(model);
        return replace;
    }
    meshes.emplace(++next, std::move(model));
    return next;
}
void Scene::release(int64_t handle) {
    if (active) throw std::runtime_error("finish the scene before releasing a mesh");
    if (!meshes.erase(handle)) throw std::runtime_error("invalid mesh handle");
}

void Scene::begin(const Camera& cam, const Sky& sky) {
    if (active) throw std::runtime_error("a 3D scene is already open");
    if (!cam.eye.valid() || !cam.target.valid())
        throw std::runtime_error("invalid camera position");
    range(cam.fov, 1, 175, "vertical field of view must be in 1..175 degrees");
    range(cam.nearPlane, 0.001f, 1e5f, "invalid near plane");
    range(cam.farPlane, cam.nearPlane * 1.001f, 1e6f, "far plane must exceed the near plane");
    range(sky.intensity, 0, 1000, "invalid sunlight intensity");
    range(sky.ambient, 0, 100, "invalid ambient intensity");
    range(sky.fog, 0, 100, "invalid fog density");
    if (sky.shadowSize &&
        (sky.shadowSize < 128 || sky.shadowSize > 4096 || (sky.shadowSize & (sky.shadowSize - 1))))
        throw std::runtime_error("shadow size must be zero or a power of two from 128 to 4096");
    if (sky.shadowSize) range(sky.shadowRadius, 0.01f, 1e5f, "invalid shadow radius");

    const auto w = device ? device->width : surface->w;
    const auto h = device ? device->height : surface->h;
    frame.camera = cam;
    frame.sky = sky;
    frame.sky.sun = sky.sun.unit();
    frame.count = 0;
    frame.draws.clear();
    frame.view = Matrix::view(cam.eye, cam.target - cam.eye);
    frame.projection = Matrix::perspective(cam.fov, float(w) / h, cam.nearPlane, cam.farPlane);
    cameraVolume.emplace(frame.projection * frame.view);
    sunVolume.reset();
    if (device && sky.shadowSize) {
        frame.sun = Matrix::sunlight(cam.target, frame.sky.sun, sky.shadowRadius);
        sunVolume.emplace(frame.sun);
    }
    active = true;
}

void Scene::requirePass() const {
    if (!active) throw std::runtime_error("begin a 3D scene before submitting commands");
}
void Scene::illuminate(const Light& light) {
    requirePass();
    if (size_t(frame.count) >= frame.lights.size())
        throw std::runtime_error("a scene supports up to four point lights");
    if (!light.position.valid()) throw std::runtime_error("invalid light position");
    range(light.radius, 0.001f, 1e6f, "invalid light radius");
    range(light.power, 0, 1e6f, "invalid light power");
    frame.lights[frame.count++] = light;
}

void Scene::submit(int64_t handle, const Pose& pose, const Material& material) {
    requirePass();
    auto it = meshes.find(handle);
    if (it == meshes.end()) throw std::runtime_error("invalid mesh handle");
    if (!pose.position.valid() || !pose.rotation.valid() || !pose.scale.valid() ||
        std::min({pose.scale.x, pose.scale.y, pose.scale.z}) < 0.00001f)
        throw std::runtime_error("invalid mesh transform");
    range(material.emission, 0, 1000, "invalid emission");
    range(material.metallic, 0, 1, "metallic must be in 0..1");
    range(material.roughness, 0, 1, "roughness must be in 0..1");
    range(material.repeat, 0.0001f, 1e5f, "invalid UV repeat");
    GLuint image = device && material.texture ? device->texture(material.texture) : 0;
    const auto& model = it->second;
    auto transform = Matrix::transform(pose.position, pose.rotation, pose.scale);
    float scale = std::max({pose.scale.x, pose.scale.y, pose.scale.z});
    Sphere bound{transform.point(model.bounds.center), model.bounds.radius * scale};
    bool visible = cameraVolume->visible(bound);
    bool shadow = material.castsShadow && sunVolume && sunVolume->visible(bound);
    if (!visible && device) ++device->stats.culled;
    if (!visible && !shadow) return;
    if (frame.draws.size() >= 1000000) throw std::runtime_error("scene instance limit exceeded");
    frame.draws.push_back({&model,
                           handle,
                           image,
                           visible,
                           shadow,
                           {transform, material.albedo, material.emission, material.roughness,
                            material.metallic, material.repeat}});
}

void Scene::end() {
    requirePass();
    if (pipeline) {
        std::sort(frame.draws.begin(), frame.draws.end(), [](const Draw& a, const Draw& b) {
            return std::tie(a.id, a.image) < std::tie(b.id, b.image);
        });
        pipeline->render(frame);
    } else
        preview();
    frame.draws.clear();
    active = false;
}

// Software previews share mesh, camera, clipping and depth rules. Lighting is
// flat and deliberately inexpensive so a replay needs no GL driver.
void Scene::preview() {
    auto& sky = frame.sky;
    if (sky.background) {
        for (int y = 0; y < surface->h; ++y) {
            float t = std::clamp(1 - 2.f * y / surface->h, 0.f, 1.f);
            auto c = sky.horizon * (1 - t) + sky.zenith * t;
            SDL_SetRenderDrawColor(renderer, channel(c.x), channel(c.y), channel(c.z), 255);
            SDL_RenderDrawLine(renderer, 0, y, surface->w - 1, y);
        }
    }
    if (SDL_RenderFlush(renderer) < 0) throw std::runtime_error(SDL_GetError());
    raster.clear();
    float focal = frame.projection.v[5] * surface->h * 0.5f;
    for (auto& draw : frame.draws) {
        const auto& g = *draw.mesh->cpu;
        const auto& item = draw.instance;
        for (size_t i = 0; i < g.indices.size(); i += 3) {
            Vec3 vertices[3];
            rook::Raster::Point points[3];
            for (int j = 0; j < 3; ++j) {
                auto& v = g.vertices[g.indices[i + j]];
                vertices[j] = item.model.point(v.position);
                auto p = frame.view.point(vertices[j]);
                points[j] = {p.x, p.y, p.z};
            }
            auto normal = (vertices[1] - vertices[0]).cross(vertices[2] - vertices[0]);
            float length = normal.length();
            if (!(length > 1e-12f) || !std::isfinite(length)) continue;
            normal = normal * (1.f / length);
            auto center = (vertices[0] + vertices[1] + vertices[2]) * (1.f / 3);
            float sun = std::max(0.f, normal.dot(sky.sun)) * sky.intensity / pi;
            float base = sky.ambient + item.emission;
            Vec3 brightness = sky.light * sun + Vec3{base, base, base};
            for (int j = 0; j < frame.count; ++j) {
                const auto& l = frame.lights[j];
                auto diff = l.position - center;
                float d = diff.length();
                if (d < 1e-5f || d >= l.radius) continue;
                float edge = 1 - d * d / (l.radius * l.radius);
                float power = std::max(0.f, normal.dot(diff) / d) * l.power * edge * edge;
                brightness = brightness + l.color * (power / (pi * (1 + d * d)));
            }
            auto tint = item.albedo;
            Vec3 color{tint.x * std::sqrt(brightness.x), tint.y * std::sqrt(brightness.y),
                       tint.z * std::sqrt(brightness.z)};
            float visibility = std::exp(-sky.fog * (center - frame.camera.eye).length());
            auto pixel = packed(color * visibility + sky.horizon * (1 - visibility));
            raster.project(*surface, points, focal, pixel, frame.camera.nearPlane,
                           frame.camera.farPlane);
        }
    }
}
} // namespace castrel
