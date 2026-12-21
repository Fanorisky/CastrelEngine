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
Matrix nodeTransform(const Model& model, int index, int depth = 0) {
    if (index < 0) return Matrix::identity();
    if (depth >= 256 || size_t(index) >= model.nodes.size())
        throw std::runtime_error("invalid or deeply nested model node");
    auto& node = model.nodes[index];
    return nodeTransform(model, node.parent, depth + 1) * node.local;
}
} // namespace

Scene::Scene(Device* gpu, SDL_Surface* surface, SDL_Renderer* software, rook::Raster& depth,
             Canvas& sprites)
    : device(gpu), surface(surface), renderer(software), raster(depth), canvas(sprites) {
    if (device) pipeline = std::make_unique<Pipeline>(*device);
}
Scene::~Scene() {
    if (!device) return;
    try {
        device->activate();
    } catch (...) {
        SDL_Log("Castrel could not reactivate the OpenGL context during shutdown");
    }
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
    model.parts = std::move(source.parts);
    model.meshes.reserve(source.meshes.size());
    model.textures.reserve(source.images.size());
    try {
        for (auto& bitmap : source.images) {
            auto handle = canvas.upload(std::move(bitmap));
            model.textures.push_back(handle);
        }
        for (auto& geometry : source.meshes) {
            Mesh mesh;
            mesh.bounds = geometry.validate();
            if (pipeline)
                mesh.gpu = pipeline->upload(geometry);
            else
                mesh.cpu = std::make_unique<Geometry>(std::move(geometry));
            model.meshes.push_back(std::move(mesh));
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
        for (auto& part : model.parts) {
            Matrix transform = part.transform;
            if (part.node != std::numeric_limits<size_t>::max())
                transform = nodeTransform(model, int(part.node)) * transform;
            transform.validate();
            part.transform = transform;
            auto center = transform.point(model.meshes[part.geometry].bounds.center);
            float radius = model.meshes[part.geometry].bounds.radius * transform.radiusScale();
            float distance = (center - Vec3{}).length() + radius;
            if (model.parts.size() == 1)
                model.bounds = {center, radius};
            else
                model.bounds.radius = std::max(model.bounds.radius, distance);
        }
    } catch (...) {
        clearTextures(model);
        throw;
    }
    if (replace) {
        auto old = std::move(models.at(replace));
        models.at(replace) = std::move(model);
        for (auto texture : old.textures)
            canvas.release(texture);
        return replace;
    }
    models.emplace(++next, std::move(model));
    return next;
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
const Model& Scene::model(int64_t handle) const {
    auto found = models.find(handle);
    if (found == models.end()) throw std::runtime_error("invalid mesh handle");
    return found->second;
}
void Scene::clearTextures(Model& model) {
    for (auto handle : model.textures)
        canvas.release(handle);
}
void Scene::release(int64_t handle) {
    if (active) throw std::runtime_error("finish the scene before releasing a mesh");
    auto found = models.find(handle);
    if (found == models.end()) throw std::runtime_error("invalid mesh handle");
    clearTextures(found->second);
    models.erase(found);
}

void Scene::begin(const Camera& camera, const Sky& sky) {
    if (active) throw std::runtime_error("a 3D scene is already open");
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
    frame.camera = camera;
    frame.sky = sky;
    frame.sky.sun = sky.sun.unit();
    frame.count = 0;
    frame.draws.clear();
    frame.view = Matrix::view(camera.eye, camera.target - camera.eye);
    frame.projection = camera.orthoHeight > 0
                           ? Matrix::orthographic(camera.orthoHeight, float(width) / height,
                                                  camera.nearPlane, camera.farPlane)
                           : Matrix::perspective(camera.fov, float(width) / height,
                                                 camera.nearPlane, camera.farPlane);
    cameraVolume.emplace(frame.projection * frame.view);
    sunVolume.reset();
    if (device && sky.shadowSize) {
        frame.sun = Matrix::sunlight(camera.target, frame.sky.sun, sky.shadowRadius);
        sunVolume.emplace(frame.sun);
    }
    active = true;
}
void Scene::requirePass() const {
    if (!active) throw std::runtime_error("begin a 3D scene before submitting commands");
}
void Scene::illuminate(const Light& light) {
    requirePass();
    if (frame.count >= int(frame.lights.size()))
        throw std::runtime_error("a scene supports up to 16 local lights");
    if (!light.position.valid() || !light.direction.valid())
        throw std::runtime_error("invalid light");
    range(light.radius, 0.001f, 1e6f, "invalid light radius");
    range(light.power, 0, 1e6f, "invalid light power");
    if (light.outer >= 0) {
        range(light.outer, 0.001f, pi * 0.5f, "spotlight outer angle must be below 90 degrees");
        range(light.inner, 0, light.outer, "spotlight inner angle must be within the outer cone");
        (void)light.direction.unit();
    }
    frame.lights[frame.count++] = light;
}
void Scene::queue(int64_t handle, size_t partIndex, const Mesh& mesh, const Matrix& transform,
                  const Material& material) {
    material.validate();
    transform.validate();
    auto center = transform.point(mesh.bounds.center);
    auto radius = mesh.bounds.radius * transform.radiusScale();
    bool visible = cameraVolume->visible({center, radius});
    bool shadow = material.castsShadow && material.alphaMode != Blend && sunVolume &&
                  sunVolume->visible({center, radius});
    if (!visible && device) ++device->stats.culled;
    if (!visible && !shadow) return;
    if (frame.draws.size() >= 1000000) throw std::runtime_error("scene instance limit exceeded");
    Maps maps{material.texture,      material.surfaceMap, material.normalMap, material.emissiveMap,
              material.occlusionMap, material.alphaMode,  material.wireframe, material.unlit};
    frame.draws.push_back({&mesh,
                           handle,
                           partIndex,
                           maps,
                           visible,
                           shadow,
                           (center - frame.camera.eye).length(),
                           {transform, material.albedo, material.emission, material.roughness,
                            material.metallic, material.repeat, material.emissive, material.opacity,
                            material.cutoff, material.normalScale, material.occlusionStrength}});
}
void Scene::draw(int64_t handle, const Matrix& root, const Material* overrideMaterial,
                 bool wireframe) {
    requirePass();
    const auto& loaded = model(handle);
    for (size_t i = 0; i < loaded.parts.size(); ++i) {
        const auto& part = loaded.parts[i];
        auto transform = root * part.transform;
        auto material = overrideMaterial ? *overrideMaterial : part.material;
        material.wireframe = material.wireframe || wireframe;
        queue(handle, part.geometry, loaded.meshes[part.geometry], transform, material);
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
    // Use stable IDs rather than pointer addresses to keep replay order reproducible.
    // Opaque surfaces write depth before translucent surfaces are drawn back to front.
    std::stable_sort(frame.draws.begin(), frame.draws.end(), [](const Draw& a, const Draw& b) {
        bool transparent = a.maps.alphaMode == Blend;
        if (transparent != (b.maps.alphaMode == Blend)) return !transparent;
        if (transparent) return a.distance > b.distance;
        return std::tie(a.id, a.part, a.maps) < std::tie(b.id, b.part, b.maps);
    });
    if (pipeline)
        pipeline->render(frame);
    else
        preview();
    frame.draws.clear();
    active = false;
}
void Scene::preview() {
    auto& sky = frame.sky;
    if (sky.background) {
        for (int y = 0; y < surface->h; ++y) {
            float t = std::clamp(1 - 2.f * y / surface->h, 0.f, 1.f);
            auto color = sky.horizon * (1 - t) + sky.zenith * t;
            SDL_SetRenderDrawColor(renderer, channel(color.x), channel(color.y), channel(color.z),
                                   255);
            SDL_RenderDrawLine(renderer, 0, y, surface->w - 1, y);
        }
    }
    if (SDL_RenderFlush(renderer) < 0) throw std::runtime_error(SDL_GetError());
    raster.clear();
    float focal = frame.projection.v[5] * surface->h * 0.5f;
    for (auto& draw : frame.draws) {
        if (!draw.visible) continue;
        const auto& geometry = *draw.mesh->cpu;
        auto& item = draw.instance;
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
            auto center = (vertices[0] + vertices[1] + vertices[2]) * (1.f / 3);
            float direct = std::max(0.f, normal.dot(sky.sun)) * sky.intensity / pi;
            float base = sky.ambient + item.emission;
            Vec3 brightness = sky.light * direct + Vec3{base, base, base} + item.emissive;
            for (int j = 0; j < frame.count; ++j) {
                const auto& light = frame.lights[j];
                auto diff = light.position - center;
                float distance = diff.length();
                if (distance < 1e-5f || distance >= light.radius) continue;
                float falloff = 1 - distance * distance / (light.radius * light.radius);
                float cone = 1;
                if (light.outer >= 0) {
                    float c = light.direction.unit().dot(diff * (-1.f / distance));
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
            float visibility = std::exp(-sky.fog * (vertices[0] - frame.camera.eye).length());
            color = color * visibility + sky.horizon * (1 - visibility);
            const uint8_t* texels = nullptr;
            int textureWidth = 0, textureHeight = 0;
            if (draw.maps.base) {
                const auto& image = canvas.image(draw.maps.base);
                if (!image.pixels.empty()) {
                    texels = image.pixels.data();
                    textureWidth = image.width;
                    textureHeight = image.height;
                }
            }
            raster.project(*surface, points, focal, packed(color), frame.camera.nearPlane,
                           frame.camera.farPlane, texels, textureWidth, textureHeight);
        }
    }
}
} // namespace castrel
