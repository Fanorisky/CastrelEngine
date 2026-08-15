#include "../runtime/files.hpp"
#include "../runtime/images.hpp"
#include "model.hpp"
#define CGLTF_IMPLEMENTATION
#include "../../deps/cgltf/cgltf.h"
#include <cctype>
#include <cstring>
#include <map>
#include <span>
#include <tuple>

namespace castrel {
namespace {
namespace fs = std::filesystem;
constexpr size_t maxBytes = 512ull << 20;
struct Parsed {
    cgltf_data* data = nullptr;
    ~Parsed() { cgltf_free(data); }
};

std::vector<uint8_t> fileBytes(const fs::path& path, size_t limit) {
    const auto length = castrel::files::size(path);
    if (!length || length > limit) throw std::runtime_error("invalid glTF resource size");
    const auto bytes = castrel::files::read(path);
    return {bytes.begin(), bytes.end()};
}

struct Resources {
    fs::path root, directory;
    ModelData& model;
    const std::function<void(const fs::path&)>& visit;
    size_t remaining = maxBytes;

    fs::path relative(std::string uri) {
        uri.resize(cgltf_decode_uri(uri.data()));
        if (root.empty()) throw std::runtime_error("a model from bytes cannot read other files");
        if (uri.empty() || uri.find('\0') != std::string::npos ||
            uri.find(':') != std::string::npos || fs::path(uri).is_absolute())
            throw std::runtime_error("expected a relative glTF resource path");
        auto path = fs::weakly_canonical(directory / uri);
        auto rel = path.lexically_relative(root);
        const bool inside = !rel.empty() && *rel.begin() != "..";
        if (inside && visit) visit(path);
        if (!inside || !castrel::files::exists(path))
            throw std::runtime_error("glTF resource unavailable in assets: " + uri);
        model.dependencies.push_back(path);
        return path;
    }

    void consume(size_t bytes) {
        if (bytes > remaining) throw std::runtime_error("glTF model exceeds 512 MiB");
        remaining -= bytes;
    }
};

std::vector<uint8_t> resource(const char* name, Resources& files) {
    std::string_view uri(name);
    if (!uri.starts_with("data:")) return fileBytes(files.relative(name), files.remaining);
    auto split = uri.find(',');
    if (split == std::string_view::npos || !uri.substr(0, split).ends_with(";base64"))
        throw std::runtime_error("glTF data URIs must use base64");
    auto input = uri.substr(split + 1);
    if (input.empty() || input.size() % 4 != 0)
        throw std::runtime_error("invalid base64 glTF resource");
    size_t size = input.size() / 4 * 3 - input.ends_with("=") - input.ends_with("==");
    if (size > files.remaining) throw std::runtime_error("oversized glTF resource");
    std::vector<uint8_t> output;
    output.reserve(size);
    unsigned accumulator = 0, bits = 0;
    for (unsigned char c : input) {
        if (c == '=') break;
        int value = c >= 'A' && c <= 'Z'   ? c - 'A'
                    : c >= 'a' && c <= 'z' ? c - 'a' + 26
                    : c >= '0' && c <= '9' ? c - '0' + 52
                    : c == '+'             ? 62
                    : c == '/'             ? 63
                                           : -1;
        if (value < 0) throw std::runtime_error("invalid base64 glTF resource");
        accumulator = (accumulator << 6) | unsigned(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            output.push_back(uint8_t(accumulator >> bits));
        }
    }
    if (output.size() != size) throw std::runtime_error("truncated glTF data URI");
    return output;
}
uint32_t readIndex(const cgltf_accessor* accessor, size_t index) {
    if (!accessor) return uint32_t(index);
    cgltf_uint value = 0;
    if (!cgltf_accessor_read_uint(accessor, index, &value, 1))
        throw std::runtime_error("cannot read glTF index");
    return value;
}
std::array<float, 4> attribute(const cgltf_accessor* accessor, size_t index) {
    std::array<float, 4> values{};
    if (accessor && !cgltf_accessor_read_float(accessor, index, values.data(), values.size()))
        throw std::runtime_error("cannot read glTF attribute");
    return values;
}
std::vector<Influence> influences(const cgltf_primitive& prim, size_t count, size_t joints) {
    auto* indices = cgltf_find_accessor(&prim, cgltf_attribute_type_joints, 0);
    auto* weights = cgltf_find_accessor(&prim, cgltf_attribute_type_weights, 0);
    if (cgltf_find_accessor(&prim, cgltf_attribute_type_joints, 1))
        throw std::runtime_error("glTF supports up to four joints for each vertex");
    if (!indices || !weights || indices->type != cgltf_type_vec4 || indices->count != count ||
        weights->type != cgltf_type_vec4 || weights->count != count)
        throw std::runtime_error("invalid glTF joints or weights");
    std::vector<Influence> result(count);
    for (size_t i = 0; i < count; ++i) {
        cgltf_uint joint[4]{};
        if (!cgltf_accessor_read_uint(indices, i, joint, 4))
            throw std::runtime_error("cannot read glTF joints");
        const auto weight = attribute(weights, i);
        float sum = 0;
        for (float value : weight) {
            if (!(value >= 0 && value <= 1e3f)) throw std::runtime_error("invalid glTF weight");
            sum += value;
        }
        for (size_t j = 0; j < 4; ++j) {
            const float value = sum > 0 ? weight[j] / sum : j == 0 ? 1.f : 0.f;
            if (value > 0 && joint[j] >= joints) throw std::runtime_error("glTF joint out of range");
            result[i].joints[j] = value > 0 ? uint16_t(joint[j]) : uint16_t(0);
            result[i].weights[j] = value;
        }
    }
    return result;
}
Geometry primitive(const cgltf_primitive& prim) {
    if (prim.type != cgltf_primitive_type_triangles &&
        prim.type != cgltf_primitive_type_triangle_strip &&
        prim.type != cgltf_primitive_type_triangle_fan)
        throw std::runtime_error("glTF supports triangle, strip and fan primitives");
    auto* positions = cgltf_find_accessor(&prim, cgltf_attribute_type_position, 0);
    auto* normals = cgltf_find_accessor(&prim, cgltf_attribute_type_normal, 0);
    auto* uv = cgltf_find_accessor(&prim, cgltf_attribute_type_texcoord, 0);
    if (!positions || positions->type != cgltf_type_vec3 || positions->count < 3 ||
        positions->count > Geometry::maxVertices)
        throw std::runtime_error("invalid glTF positions");
    if (normals && (normals->type != cgltf_type_vec3 || normals->count != positions->count))
        throw std::runtime_error("invalid glTF normals");
    if (uv && (uv->type != cgltf_type_vec2 || uv->count != positions->count))
        throw std::runtime_error("invalid glTF texture coordinates");
    size_t n = prim.indices ? prim.indices->count : positions->count;
    if ((prim.indices && prim.indices->type != cgltf_type_scalar) ||
        (prim.indices && prim.indices->component_type == cgltf_component_type_r_32f) ||
        n > Geometry::maxIndices)
        throw std::runtime_error("invalid glTF indices");
    std::vector<uint32_t> source(n);
    for (size_t i = 0; i < n; ++i) {
        source[i] = readIndex(prim.indices, i);
        if (source[i] >= positions->count) throw std::runtime_error("glTF index out of range");
    }
    std::vector<uint32_t> indices;
    indices.reserve(n * (prim.type == cgltf_primitive_type_triangles ? 1 : 3));
    if (prim.type == cgltf_primitive_type_triangles) {
        if (n % 3) throw std::runtime_error("glTF triangle index count is not divisible by three");
        indices = std::move(source);
    } else if (prim.type == cgltf_primitive_type_triangle_strip) {
        for (size_t i = 2; i < n; ++i) {
            uint32_t a = source[i - 2], b = source[i - 1], c = source[i];
            if (i & 1) std::swap(a, b);
            if (a != b && b != c && c != a) indices.insert(indices.end(), {a, b, c});
        }
    } else {
        for (size_t i = 2; i < n; ++i) {
            if (source[0] != source[i - 1] && source[i - 1] != source[i] && source[i] != source[0])
                indices.insert(indices.end(), {source[0], source[i - 1], source[i]});
        }
    }
    if (indices.empty() || indices.size() > Geometry::maxIndices)
        throw std::runtime_error("empty or oversized glTF primitive");
    Geometry result;
    result.vertices.reserve(positions->count);
    for (size_t i = 0; i < positions->count; ++i) {
        auto p = attribute(positions, i), n = attribute(normals, i), t = attribute(uv, i);
        result.vertices.push_back({{p[0], p[1], p[2]}, {n[0], n[1], n[2]}, t[0], t[1]});
    }
    result.indices = std::move(indices);
    if (!normals) {
        std::vector<Vec3> sums(result.vertices.size());
        for (size_t i = 0; i < result.indices.size(); i += 3) {
            auto a = result.indices[i], b = result.indices[i + 1], c = result.indices[i + 2];
            auto normal = (result.vertices[b].position - result.vertices[a].position)
                              .cross(result.vertices[c].position - result.vertices[a].position);
            sums[a] = sums[a] + normal;
            sums[b] = sums[b] + normal;
            sums[c] = sums[c] + normal;
        }
        for (size_t i = 0; i < sums.size(); ++i) {
            if (sums[i].length() < 1e-12f) throw std::runtime_error("glTF has a degenerate normal");
            result.vertices[i].normal = sums[i].unit();
        }
    }
    result.validate();
    return result;
}
Bitmap image(const cgltf_image& source, Resources& files) {
    if (source.buffer_view) {
        auto* first = cgltf_buffer_view_data(source.buffer_view);
        if (!first || source.buffer_view->size > 256ull << 20)
            throw std::runtime_error("invalid embedded glTF image");
        return decodeTexture({first, source.buffer_view->size});
    }
    if (!source.uri) throw std::runtime_error("glTF image has no data");
    return decodeTexture(resource(source.uri, files));
}

int64_t imageIndex(const cgltf_texture_view& view, const cgltf_data& data,
                   std::vector<int64_t>& remap, ModelData& result, Resources& files) {
    if (!view.texture) return 0;
    if (view.texcoord != 0 || view.has_transform)
        throw std::runtime_error("glTF supports texture coordinates set zero without transforms");
    auto* source = view.texture->image;
    if (!source) throw std::runtime_error("unsupported glTF texture source");
    auto index = size_t(source - data.images);
    if (index >= data.images_count) throw std::runtime_error("invalid glTF texture");
    if (!remap[index]) {
        if (result.images.size() >= 1024) throw std::runtime_error("glTF image limit exceeded");
        remap[index] = result.images.size() + 1;
        result.images.push_back(image(*source, files));
        const auto& added = result.images.back();
        files.consume(added.packed ? added.packed->data.size() : added.pixels.size());
    }
    return remap[index];
}

Material material(const cgltf_material* source, const cgltf_data& data, std::vector<int64_t>& remap,
                  ModelData& result, Resources& files) {
    Material out;
    if (!source) {
        out.alphaMode = Opaque;
        out.roughness = out.metallic = 1;
        return out;
    }
    const auto& pbr = source->pbr_metallic_roughness;
    // glTF factors are linear. Castrel stores tint in display space.
    auto tint = [](float value) { return std::pow(value, 1.f / 2.2f); };
    out.albedo = {tint(pbr.base_color_factor[0]), tint(pbr.base_color_factor[1]),
                  tint(pbr.base_color_factor[2])};
    out.emissive = {source->emissive_factor[0], source->emissive_factor[1],
                    source->emissive_factor[2]};
    out.opacity = pbr.base_color_factor[3];
    out.metallic = pbr.metallic_factor;
    out.roughness = pbr.roughness_factor;
    out.alphaMode = int(source->alpha_mode);
    out.castsShadow = out.alphaMode != Blend;
    out.cutoff = source->alpha_cutoff;
    out.unlit = source->unlit;
    if (source->has_emissive_strength)
        out.emissive = out.emissive * source->emissive_strength.emissive_strength;
    out.texture = imageIndex(pbr.base_color_texture, data, remap, result, files);
    out.surfaceMap = imageIndex(pbr.metallic_roughness_texture, data, remap, result, files);
    out.normalMap = imageIndex(source->normal_texture, data, remap, result, files);
    out.normalScale = source->normal_texture.scale;
    out.emissiveMap = imageIndex(source->emissive_texture, data, remap, result, files);
    out.occlusionMap = imageIndex(source->occlusion_texture, data, remap, result, files);
    out.occlusionStrength = source->occlusion_texture.scale;
    out.validate();
    return out;
}
} // namespace

void Material::validate() const {
    auto color = [](Vec3 v) {
        return v.valid() && v.x >= 0 && v.y >= 0 && v.z >= 0 && v.x <= 1.e5f && v.y <= 1.e5f &&
               v.z <= 1.e5f;
    };
    if (!color(albedo) || !color(emissive) || !(opacity >= 0 && opacity <= 1) ||
        !(cutoff >= 0 && cutoff <= 1) || !(normalScale >= 0 && normalScale <= 1e3f) ||
        !(occlusionStrength >= 0 && occlusionStrength <= 1) || !(metallic >= 0 && metallic <= 1) ||
        !(roughness >= 0 && roughness <= 1) || !(emission >= 0 && emission <= 1e5f) ||
        !(repeat > 0 && repeat <= 1e5f) || alphaMode < Opaque || alphaMode > Blend)
        throw std::runtime_error("invalid PBR material");
    const auto within = [](int value, int most) { return value >= 0 && value <= most; };
    if (!within(rules.cull, 2) || !within(rules.depthTest, 7) || !within(rules.stencilTest, 7) ||
        !within(rules.stencilValue, 255) || !within(rules.stencilPass, 5) || std::abs(rules.order) > 1000000)
        throw std::runtime_error("invalid drawing rules of a material");
}
namespace {
void inside(const cgltf_buffer_view* view, size_t offset, size_t bytes) {
    if (!view || offset > view->size || bytes > view->size - offset) throw std::runtime_error("unsupported or invalid glTF accessor");
}
// Only the shapes of a mesh may leave out values that are zero.
void sparse(const cgltf_accessor& a) {
    const auto& s = a.sparse;
    if (!a.count || a.count > Geometry::maxVertices || s.count > a.count || a.type != cgltf_type_vec3 ||
        a.component_type != cgltf_component_type_r_32f ||
        (s.indices_component_type != cgltf_component_type_r_8u && s.indices_component_type != cgltf_component_type_r_16u &&
         s.indices_component_type != cgltf_component_type_r_32u))
        throw std::runtime_error("unsupported or invalid glTF accessor");
    if (a.buffer_view) {
        if (a.stride < 12) throw std::runtime_error("unsupported or invalid glTF accessor");
        inside(a.buffer_view, a.offset, a.stride * (a.count - 1) + 12);
    }
    inside(s.indices_buffer_view, s.indices_byte_offset, cgltf_component_size(s.indices_component_type) * s.count);
    inside(s.values_buffer_view, s.values_byte_offset, 12 * s.count);
}
// Keep the document and external buffers alive until all accessors have been read.
// cgltf owns the parsed metadata. The vectors own the actual bytes.
void loadBuffers(cgltf_data& data, Resources& files, std::vector<std::vector<uint8_t>>& storage) {
    storage.resize(data.buffers_count);
    for (size_t i = 0; i < data.buffers_count; ++i) {
        auto& b = data.buffers[i];
        if (!b.uri) {
            if (i || !data.bin || data.bin_size < b.size)
                throw std::runtime_error("GLB buffer is missing or too short");
            b.data = const_cast<void*>(data.bin);
        } else {
            storage[i] = resource(b.uri, files);
            if (storage[i].size() < b.size) throw std::runtime_error("short glTF buffer");
            b.data = storage[i].data();
            files.consume(storage[i].size());
        }
    }
    for (size_t i = 0; i < data.buffer_views_count; ++i) {
        auto& view = data.buffer_views[i];
        if (view.has_meshopt_compression || !view.buffer || view.offset > view.buffer->size ||
            view.size > view.buffer->size - view.offset)
            throw std::runtime_error("unsupported or invalid glTF buffer view");
    }
    for (size_t i = 0; i < data.accessors_count; ++i) {
        const auto& a = data.accessors[i];
        const auto* view = a.buffer_view;
        if (a.is_sparse) {
            sparse(a);
            continue;
        }
        size_t component = cgltf_component_size(a.component_type);
        size_t bytes = cgltf_calc_size(a.type, a.component_type);
        if (!bytes || !component || !a.count || !view || a.stride < bytes ||
            a.stride % component || a.offset > view->size ||
            (view->offset + a.offset) % component || bytes > view->size - a.offset ||
            a.count - 1 > (view->size - a.offset - bytes) / a.stride)
            throw std::runtime_error("unsupported or invalid glTF accessor");
    }
    if (cgltf_validate(&data) != cgltf_result_success)
        throw std::runtime_error("glTF validation failed");
}

struct Import {
    using Key = std::tuple<int, size_t, size_t, size_t, size_t, size_t, size_t, const void*>;
    const cgltf_data& data;
    ModelData& result;
    Resources& files;
    std::vector<int64_t> images;
    std::map<Key, size_t> geometry;
    std::vector<bool> visited;
    // Where the nodes of the document are in the model.
    std::vector<size_t> places;

    Import(const cgltf_data& data, ModelData& result, Resources& files)
        : data(data), result(result), files(files), images(data.images_count),
          visited(data.nodes_count), places(data.nodes_count, SIZE_MAX) {}

    std::vector<Vec3> moves(const cgltf_accessor& source, size_t count) {
        if (source.type != cgltf_type_vec3 || source.count != count) throw std::runtime_error("invalid glTF shape");
        std::vector<Vec3> result(count);
        files.consume(count * sizeof(Vec3));
        const auto take = [&](size_t index, const uint8_t* bytes) {
            if (index >= count) throw std::runtime_error("invalid glTF shape");
            std::memcpy(&result[index], bytes, sizeof(Vec3));
        };
        if (!source.is_sparse) {
            for (size_t i = 0; i < count; ++i) {
                const auto v = attribute(&source, i);
                result[i] = {v[0], v[1], v[2]};
            }
        } else {
            if (source.buffer_view)
                for (size_t i = 0; i < count; ++i)
                    take(i, cgltf_buffer_view_data(source.buffer_view) + source.offset + i * source.stride);
            const auto& s = source.sparse;
            const auto* indices = cgltf_buffer_view_data(s.indices_buffer_view) + s.indices_byte_offset;
            const auto* values = cgltf_buffer_view_data(s.values_buffer_view) + s.values_byte_offset;
            for (size_t i = 0; i < s.count; ++i) {
                const size_t size = cgltf_component_size(s.indices_component_type);
                size_t index = 0;
                for (size_t j = 0; j < size; ++j)
                    index |= size_t(indices[i * size + j]) << (8 * j);
                take(index, values + i * 12);
            }
        }
        for (const auto& v : result)
            if (!v.valid()) throw std::runtime_error("invalid glTF shape");
        return result;
    }
    void shapes(const cgltf_primitive& source, const cgltf_mesh& mesh, Geometry& to) {
        if (source.targets_count > 256) throw std::runtime_error("a glTF mesh has up to 256 shapes");
        for (size_t i = 0; i < source.targets_count; ++i) {
            Shape shape;
            if (i < mesh.target_names_count && mesh.target_names[i]) shape.name = mesh.target_names[i];
            if (shape.name.empty()) shape.name = "shape" + std::to_string(i);
            for (size_t j = 0; j < source.targets[i].attributes_count; ++j) {
                const auto& item = source.targets[i].attributes[j];
                if (item.type == cgltf_attribute_type_position) shape.positions = moves(*item.data, to.vertices.size());
                if (item.type == cgltf_attribute_type_normal) shape.normals = moves(*item.data, to.vertices.size());
            }
            to.shapes.push_back(std::move(shape));
        }
    }
    size_t shape(const cgltf_primitive& source, const cgltf_skin* skin, const cgltf_mesh& mesh) {
        if (source.has_draco_mesh_compression) throw std::runtime_error("Draco-compressed meshes are unsupported");
        auto index = [&](const cgltf_accessor* p) {
            return p ? size_t(p - data.accessors) + 1 : 0;
        };
        Key key{int(source.type), index(source.indices),
                  index(cgltf_find_accessor(&source, cgltf_attribute_type_position, 0)),
                  index(cgltf_find_accessor(&source, cgltf_attribute_type_normal, 0)),
                  index(cgltf_find_accessor(&source, cgltf_attribute_type_texcoord, 0)),
                  skin ? index(cgltf_find_accessor(&source, cgltf_attribute_type_joints, 0)) : 0,
                  skin ? index(cgltf_find_accessor(&source, cgltf_attribute_type_weights, 0)) : 0,
                source.targets_count ? source.targets : nullptr};
        auto [it, added] = geometry.try_emplace(key, result.meshes.size());
        if (added) {
            if (geometry.size() > 4096) throw std::runtime_error("glTF primitive limit exceeded");
            auto g = primitive(source);
            if (skin) g.influences = influences(source, g.vertices.size(), skin->joints_count);
            shapes(source, mesh, g);
            files.consume(g.vertices.size() * sizeof(Vertex) + g.indices.size() * sizeof(uint32_t) +
                          g.influences.size() * sizeof(Influence));
            result.meshes.push_back(std::move(g));
        } else if (skin) {
            for (auto& item : result.meshes[it->second].influences)
                for (size_t i = 0; i < 4; ++i)
                    if (item.joints[i] >= skin->joints_count)
                        throw std::runtime_error("glTF joint out of range");
        }
        return it->second;
    }

    void visit(const cgltf_node* node, int parent = -1, int depth = 0) {
        auto index = size_t(node - data.nodes);
        if (depth >= 256 || visited.at(index))
            throw std::runtime_error("invalid or deeply nested glTF hierarchy");
        visited[index] = true;
        if (node->has_mesh_gpu_instancing)
            throw std::runtime_error("glTF instancing extensions are unsupported");
        ModelNode copy;
        copy.name = node->name ? node->name : "";
        copy.parent = parent;
        cgltf_node_transform_local(node, copy.local.v.data());
        copy.local.validate();
        if (!node->has_matrix) {
            if (node->has_translation) copy.place.position = triple(node->translation);
            if (node->has_rotation) {
                std::copy_n(node->rotation, 4, copy.place.rotation.begin());
                turn(copy.place.rotation);
            }
            if (node->has_scale) copy.place.scale = triple(node->scale);
        }
        auto current = result.nodes.size();
        places[index] = current;
        result.nodes.push_back(std::move(copy));
        if (node->mesh) {
            for (size_t i = 0; i < node->mesh->primitives_count; ++i) {
                if (result.parts.size() >= 65536)
                    throw std::runtime_error("glTF mesh part limit exceeded");
                const auto& source = node->mesh->primitives[i];
                Part part;
                part.geometry = shape(source, node->skin, *node->mesh);
                part.weights.resize(source.targets_count);
                const bool own = node->weights_count != 0;
                const auto* weights = own ? node->weights : node->mesh->weights;
                for (size_t j = 0; j < std::min(part.weights.size(), own ? node->weights_count : node->mesh->weights_count); ++j) {
                    if (!(std::abs(weights[j]) <= 100)) throw std::runtime_error("invalid weight of a glTF shape");
                    part.weights[j] = weights[j];
                }
                part.node = current;
                part.name = node->mesh->name ? node->mesh->name : "";
                if (node->skin) part.skin = size_t(node->skin - data.skins);
                if (source.material) part.look = size_t(source.material - data.materials);
                part.material = material(source.material, data, images, result, files);
                result.parts.push_back(part);
            }
        }
        for (size_t i = 0; i < node->children_count; ++i)
            visit(node->children[i], int(current), depth + 1);
    }

    static Vec3 triple(const float* v) { return {v[0], v[1], v[2]}; }
    static void turn(std::span<float, 4> q) {
        const float length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        if (!(length > 1e-6f)) throw std::runtime_error("invalid glTF rotation");
        for (auto& value : q)
            value /= length;
    }
    std::vector<float> numbers(const cgltf_accessor& source, size_t width) {
        std::vector<float> values(source.count * width);
        files.consume(values.size() * sizeof(float));
        for (size_t i = 0; i < source.count; ++i)
            if (!cgltf_accessor_read_float(&source, i, &values[i * width], width))
                throw std::runtime_error("cannot read glTF numbers");
        for (float value : values)
            if (!(std::abs(value) <= 1e6f)) throw std::runtime_error("invalid glTF number");
        return values;
    }
    Skin skin(const cgltf_skin& source) {
        Skin result;
        if (!source.joints_count || source.joints_count > 65535)
            throw std::runtime_error("invalid glTF skin");
        for (size_t i = 0; i < source.joints_count; ++i) {
            const auto place = places.at(size_t(source.joints[i] - data.nodes));
            if (place == SIZE_MAX) throw std::runtime_error("a glTF skin leaves its scene");
            result.joints.push_back(place);
        }
        result.inverse.assign(source.joints_count, Matrix::identity());
        if (const auto* matrices = source.inverse_bind_matrices) {
            if (matrices->type != cgltf_type_mat4 || matrices->count < source.joints_count)
                throw std::runtime_error("invalid glTF skin matrices");
            const auto values = numbers(*matrices, 16);
            for (size_t i = 0; i < source.joints_count; ++i) {
                std::copy_n(&values[i * 16], 16, result.inverse[i].v.begin());
                result.inverse[i].affine();
            }
        }
        return result;
    }
    Clip clip(const cgltf_animation& source, size_t index) {
        Clip result;
        result.name = source.name && *source.name ? source.name : "clip" + std::to_string(index);
        for (size_t i = 0; i < source.channels_count; ++i) {
            const auto& from = source.channels[i];
            if (!from.target_node) continue;
            const bool face = from.target_path == cgltf_animation_path_type_weights;
            const auto* mesh = from.target_node->mesh;
            const size_t many = face && mesh && mesh->primitives_count ? mesh->primitives[0].targets_count : 0;
            if (face && !many) continue;
            const auto place = places.at(size_t(from.target_node - data.nodes));
            if (place == SIZE_MAX) continue;
            if (!face && from.target_node->has_matrix)
                throw std::runtime_error("an animated glTF node cannot have a matrix");
            Channel channel;
            channel.node = place;
            channel.target = from.target_path == cgltf_animation_path_type_translation ? Channel::Position
                             : from.target_path == cgltf_animation_path_type_rotation  ? Channel::Rotation
                             : face ? Channel::Weights
                             : from.target_path == cgltf_animation_path_type_scale
                                 ? Channel::Scale
                                 : throw std::runtime_error("unsupported glTF animation");
            const auto& sampler = *from.sampler;
            channel.curve = sampler.interpolation == cgltf_interpolation_type_step     ? Channel::Step
                            : sampler.interpolation == cgltf_interpolation_type_linear ? Channel::Linear
                                                                                       : Channel::Cubic;
            const bool turns = channel.target == Channel::Rotation;
            const size_t width = face ? many : turns ? 4 : 3, group = channel.curve == Channel::Cubic ? 3 : 1;
            if (!sampler.input || !sampler.output || sampler.input->type != cgltf_type_scalar ||
                sampler.output->type != (face ? cgltf_type_scalar : turns ? cgltf_type_vec4 : cgltf_type_vec3) ||
                sampler.output->count != sampler.input->count * group * (face ? many : 1))
                throw std::runtime_error("invalid glTF animation");
            channel.times = numbers(*sampler.input, 1);
            channel.values = numbers(*sampler.output, face ? 1 : width);
            for (size_t j = 0; j < channel.times.size(); ++j)
                if (channel.times[j] < 0 || (j && channel.times[j] < channel.times[j - 1]))
                    throw std::runtime_error("glTF animation times must not go back");
            if (turns)
                for (size_t j = 0; j < channel.times.size(); ++j)
                    turn(std::span<float, 4>(&channel.values[(j * group + group / 2) * 4], 4));
            result.duration = std::max(result.duration, channel.times.back());
            result.channels.push_back(std::move(channel));
        }
        return result;
    }
    void motion() {
        auto& motion = result.motion;
        for (size_t i = 0; i < data.materials_count; ++i)
            motion.looks.push_back(data.materials[i].name ? data.materials[i].name : "");
        // Skins that no visible mesh uses may leave the scene.
        motion.skins.resize(data.skins_count);
        for (const auto& part : result.parts)
            if (part.skin != SIZE_MAX && motion.skins[part.skin].joints.empty())
                motion.skins[part.skin] = skin(data.skins[part.skin]);
        for (size_t i = 0; i < data.animations_count; ++i)
            motion.clips.push_back(clip(data.animations[i], i));
    }
};
void parse(std::vector<uint8_t> document, Resources& files, const std::string& name) {
    auto& result = files.model;
    files.consume(document.size());
    std::vector<std::vector<uint8_t>> storage;
    cgltf_options options{};
    Parsed parsed;
    if (cgltf_parse(&options, document.data(), document.size(), &parsed.data) !=
        cgltf_result_success)
        throw std::runtime_error("invalid glTF or GLB document: " + name);
    auto& data = *parsed.data;
    if (!data.asset.version || std::string_view(data.asset.version) != "2.0")
        throw std::runtime_error("glTF 2.0 is required");
    if (data.nodes_count > 65536 || data.animations_count > 4096 ||
        data.skins_count > 4096 || data.materials_count > 65536 || data.images_count > 1024 || data.buffers_count > 4096)
        throw std::runtime_error("glTF resource limit exceeded");
    for (size_t i = 0; i < data.extensions_required_count; ++i) {
        std::string_view extension(data.extensions_required[i]);
        if (extension != "KHR_materials_unlit" && extension != "KHR_materials_emissive_strength" &&
            extension != "KHR_mesh_quantization")
            throw std::runtime_error("unsupported required glTF extension: " +
                                     std::string(extension));
    }
    loadBuffers(data, files, storage);
    Import loader(data, result, files);
    auto* scene = data.scene ? data.scene : data.scenes;
    if (scene && data.scenes_count) {
        for (size_t i = 0; i < scene->nodes_count; ++i)
            loader.visit(scene->nodes[i]);
    } else {
        for (size_t i = 0; i < data.nodes_count; ++i)
            if (!data.nodes[i].parent) loader.visit(&data.nodes[i]);
    }
    if (result.parts.empty()) throw std::runtime_error("glTF scene has no meshes");
    loader.motion();
}
} // namespace

ModelData readModel(const fs::path& name, const fs::path& directory,
                    const std::function<void(const fs::path&)>& visit) {
    auto root =
        fs::weakly_canonical(fs::absolute(directory.empty() ? fs::path("assets") : directory));
    auto path = fs::weakly_canonical(root / name);
    auto relative = path.lexically_relative(root);
    if (relative.empty() || *relative.begin() == ".." || !castrel::files::exists(path))
        throw std::runtime_error("model unavailable in assets");
    ModelData result;
    auto extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    if (extension == ".obj") {
        result.meshes.push_back(readObj(path));
        result.parts.emplace_back();
        return result;
    }
    Resources files{root, path.parent_path(), result, visit};
    parse(fileBytes(path, maxBytes), files, path.filename().string());
    return result;
}
ModelData parseModel(std::vector<uint8_t> document) {
    ModelData result;
    const std::function<void(const fs::path&)> visit;
    Resources files{{}, {}, result, visit};
    parse(std::move(document), files, "data");
    return result;
}
} // namespace castrel
