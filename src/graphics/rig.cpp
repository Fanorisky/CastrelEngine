#include "pipeline.hpp"
#include "scene.hpp"
#include <limits>

namespace castrel {
namespace {
constexpr size_t mostBones = 1023;
Matrix aim(Vec3 from, Vec3 to) {
    auto axis = from.cross(to);
    float sine = axis.length();
    const float cosine = from.dot(to);
    if (sine < 1e-6f) {
        if (cosine > 0) return Matrix::identity();
        // Any axis across turns it around.
        axis = from.cross(std::abs(from.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0});
        sine = axis.length();
        const auto [x, y, z] = axis * (1 / sine);
        return {{2 * x * x - 1, 2 * x * y, 2 * x * z, 0, 2 * x * y, 2 * y * y - 1, 2 * y * z, 0, 2 * x * z,
                 2 * y * z, 2 * z * z - 1, 0, 0, 0, 0, 1}};
    }
    const auto [x, y, z] = axis * (1 / sine);
    const float k = 1 - cosine;
    return {{x * x * k + cosine, x * y * k + z * sine, x * z * k - y * sine, 0, x * y * k - z * sine,
             y * y * k + cosine, y * z * k + x * sine, 0, x * z * k + y * sine, y * z * k - x * sine,
             z * z * k + cosine, 0, 0, 0, 0, 1}};
}
Vec3 origin(const Matrix& m) {
    return {m.v[12], m.v[13], m.v[14]};
}
std::vector<std::pair<size_t, Sphere>> reachOf(const Geometry& rest) {
    std::map<size_t, std::pair<Vec3, Vec3>> boxes;
    for (size_t i = 0; i < rest.vertices.size(); ++i)
        for (size_t j = 0; j < 4; ++j) {
            if (rest.influences[i].weights[j] == 0) continue;
            const auto& p = rest.vertices[i].position;
            auto [box, added] = boxes.try_emplace(rest.influences[i].joints[j], p, p);
            auto& [low, high] = box->second;
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        }
    std::vector<std::pair<size_t, Sphere>> result;
    for (const auto& [joint, box] : boxes)
        result.push_back({joint, {(box.first + box.second) * 0.5f, (box.second - box.first).length() / 2}});
    return result;
}
// A sphere around every vertex, without a look at the vertices.
Sphere enclose(const std::vector<std::pair<size_t, Sphere>>& reach, const std::vector<Matrix>& joints, float slack) {
    Vec3 low{1e30f, 1e30f, 1e30f}, high = low * -1;
    std::vector<Sphere> moved;
    for (const auto& [joint, sphere] : reach) {
        const float scale = joints[joint].radiusScale();
        const Sphere s{joints[joint].point(sphere.center), (sphere.radius + slack) * scale};
        low = {std::min(low.x, s.center.x - s.radius), std::min(low.y, s.center.y - s.radius), std::min(low.z, s.center.z - s.radius)};
        high = {std::max(high.x, s.center.x + s.radius), std::max(high.y, s.center.y + s.radius), std::max(high.z, s.center.z + s.radius)};
        moved.push_back(s);
    }
    if (!low.valid() || !high.valid()) throw std::runtime_error("the pose moves a model too far");
    Sphere result{(low + high) * 0.5f, 0};
    for (const auto& s : moved)
        result.radius = std::max(result.radius, (s.center - result.center).length() + s.radius);
    return result;
}
float slackOf(const Geometry& rest, const std::vector<float>& weights) {
    float slack = 0;
    for (size_t i = 0; i < weights.size(); ++i) {
        if (weights[i] == 0) continue;
        float most = 0;
        for (const auto& p : rest.shapes[i].positions)
            most = std::max(most, p.dot(p));
        slack += std::sqrt(most) * std::abs(weights[i]);
    }
    return slack;
}
} // namespace

bool Scene::light(const Model& model, const Part& part) const {
    return pipeline && part.skin != SIZE_MAX && model.motion->skins[part.skin].joints.size() <= mostBones;
}
// Gives every part with a skin or shapes a mesh of its own.
void Scene::separate(Model& model) {
    for (auto& part : model.parts) {
        const auto& source = *model.meshes[part.rest == SIZE_MAX ? part.geometry : part.rest]->cpu;
        if (part.skin == SIZE_MAX && source.shapes.empty()) continue;
        if (part.skin != SIZE_MAX && (part.skin >= model.motion->skins.size() || source.influences.empty()))
            throw std::runtime_error("invalid model skin");
        part.weights.resize(source.shapes.size());
        if (part.rest == SIZE_MAX) part.rest = part.geometry;
        part.geometry = model.meshes.size();
        model.meshes.push_back(std::make_shared<Mesh>());
    }
    model.moved = true;
}
std::pair<const Clip*, const Lent*> Scene::clip(const Model& model, std::string_view name) {
    for (const auto& clip : model.motion->clips)
        if (clip.name == name) return {&clip, nullptr};
    for (const auto& lent : model.lent)
        for (const auto& clip : lent.motion->clips)
            if (clip.name == name) return {&clip, &lent};
    std::string names;
    const auto list = [&](const Motion& motion) {
        for (const auto& clip : motion.clips)
            names += (names.empty() ? "" : ", ") + clip.name;
    };
    list(*model.motion);
    for (const auto& lent : model.lent)
        list(*lent.motion);
    throw std::runtime_error("unknown animation clip: " + std::string(name) +
                             (names.empty() ? ". The model has none" : ". The model has " + names));
}
// The transform of every node below its parent, and the weights of the shapes of every part.
std::vector<Matrix> Scene::stand(const Model& model, std::vector<std::vector<float>>* weights) const {
    const size_t count = model.nodes.size();
    std::vector<Transform> pose(count);
    std::vector<bool> changed(count);
    for (size_t i = 0; i < count; ++i)
        pose[i] = model.nodes[i].place;
    std::map<size_t, std::vector<float>> faces;
    for (const auto& part : model.parts)
        if (part.node != SIZE_MAX && !part.weights.empty()) faces.try_emplace(part.node, part.weights);
    float total = 0;
    for (const auto& layer : model.stance) {
        if (!(layer.weight > 0)) continue;
        const auto [clip, lent] = Scene::clip(model, layer.clip);
        auto to = pose;
        auto shown = faces;
        if (layer.node < 0) {
            total += layer.weight;
            for (size_t i = 0; i < count; ++i)
                to[i] = model.nodes[i].place;
            for (auto& [node, values] : shown)
                for (const auto& part : model.parts)
                    if (part.node == node && !part.weights.empty()) values = part.weights;
        }
        std::vector<bool> covered(count, layer.node < 0);
        if (layer.node >= 0)
            for (size_t i = size_t(layer.node); i < count; ++i)
                covered[i] = int(i) == layer.node || (model.nodes[i].parent >= 0 && covered[size_t(model.nodes[i].parent)]);
        for (const auto& channel : clip->channels) {
            const int node = lent ? lent->to[channel.node] : int(channel.node);
            if (node < 0 || !covered[size_t(node)]) continue;
            if (channel.target == Channel::Weights) {
                const auto face = shown.find(size_t(node));
                if (face != shown.end() && face->second.size() == channel.width()) channel.sample(layer.time, face->second);
                continue;
            }
            changed[size_t(node)] = true;
            if (!lent) {
                channel.apply(layer.time, to[size_t(node)]);
                continue;
            }
            const auto& before = lent->nodes[channel.node].place;
            const auto& rest = model.nodes[size_t(node)].place;
            auto there = before;
            channel.apply(layer.time, there);
            auto& here = to[size_t(node)];
            if (channel.target == Channel::Rotation) {
                const auto& r = before.rotation;
                here.rotation = r == rest.rotation
                                    ? there.rotation
                                    : times(rest.rotation, times({-r[0], -r[1], -r[2], r[3]}, there.rotation));
            } else if (channel.target == Channel::Position) {
                const float length = before.position.length(), own = rest.position.length();
                here.position = rest.position + (there.position - before.position) * (length > 1e-5f && own > 1e-5f ? own / length : 1);
            } else {
                here.scale = there.scale;
            }
        }
        const float amount = layer.node < 0 ? layer.weight / total : std::min(layer.weight, 1.f);
        for (size_t i = 0; i < count; ++i)
            if (covered[i]) pose[i] = amount == 1 ? to[i] : pose[i].mix(to[i], amount);
        for (auto& [node, values] : faces)
            if (covered[node])
                for (size_t i = 0; i < values.size(); ++i)
                    values[i] = amount == 1 ? shown[node][i] : values[i] * (1 - amount) + shown[node][i] * amount;
    }
    std::vector<Matrix> local(count);
    for (size_t i = 0; i < count; ++i)
        local[i] = changed[i] ? pose[i].matrix() : model.nodes[i].local;
    for (const auto& [node, turn] : model.turned)
        local[node] = local[node] * turn;
    if (weights)
        for (const auto& part : model.parts) {
            const auto face = part.node == SIZE_MAX ? faces.end() : faces.find(part.node);
            auto values = face == faces.end() || face->second.size() != part.weights.size() ? part.weights : face->second;
            if (!values.empty() && !model.shapes.empty()) {
                const auto& names = model.meshes[part.rest]->cpu->shapes;
                for (size_t i = 0; i < values.size(); ++i)
                    if (const auto own = model.shapes.find(names[i].name); own != model.shapes.end()) values[i] = own->second;
            }
            weights->push_back(std::move(values));
        }
    return local;
}
void Scene::reshape(Mesh& own, const Mesh& rest, const std::vector<float>& weights) {
    if (own.weights == weights && !own.shaped.empty()) return;
    const auto& from = *rest.cpu;
    own.shaped = from.vertices;
    own.weights = weights;
    bool any = false;
    for (size_t i = 0; i < weights.size(); ++i) {
        const float weight = weights[i];
        if (weight == 0) continue;
        any = true;
        const auto& shape = from.shapes[i];
        for (size_t j = 0; j < own.shaped.size(); ++j) {
            if (!shape.positions.empty()) own.shaped[j].position = own.shaped[j].position + shape.positions[j] * weight;
            if (!shape.normals.empty()) own.shaped[j].normal = own.shaped[j].normal + shape.normals[j] * weight;
        }
    }
    if (any)
        for (size_t j = 0; j < own.shaped.size(); ++j) {
            auto& normal = own.shaped[j].normal;
            const float length = normal.length();
            normal = length > 1e-6f ? normal * (1 / length) : from.vertices[j].normal;
            if (!own.shaped[j].position.valid()) throw std::runtime_error("a shape moves a model too far");
        }
}
void Scene::settle(Model& model) {
    if (!model.moved) return;
    const auto& motion = *model.motion;
    std::vector<std::vector<float>> weights;
    auto local = stand(model, &weights);
    for (const auto& [node, matrix] : model.swung)
        local[node] = matrix;
    std::vector<Matrix> places;
    places.reserve(local.size());
    for (size_t i = 0; i < local.size(); ++i) {
        const int parent = model.nodes[i].parent;
        places.push_back((parent < 0 ? Matrix::identity() : places[size_t(parent)]) * local[i]);
        places.back().affine();
    }
    model.joints.assign(motion.skins.size(), {});
    model.bones.assign(motion.skins.size(), 0);
    for (const auto& part : model.parts) {
        if (part.skin == SIZE_MAX || !model.joints[part.skin].empty()) continue;
        const auto& skin = motion.skins[part.skin];
        for (size_t i = 0; i < skin.joints.size(); ++i)
            model.joints[part.skin].push_back(places.at(skin.joints[i]) * skin.inverse[i]);
    }
    bool all = false;
    for (size_t i = 0; i < model.parts.size(); ++i) {
        auto& part = model.parts[i];
        if (part.skin == SIZE_MAX && part.node != SIZE_MAX) part.transform = places[part.node];
        if (part.rest == SIZE_MAX) continue;
        auto& own = *model.meshes[part.geometry];
        auto& rest = *model.meshes[part.rest];
        const bool shapes = !rest.cpu->shapes.empty(), moves = light(model, part);
        if (shapes && (own.weights != weights[i] || own.shaped.empty())) {
            reshape(own, rest, weights[i]);
            if (part.skin == SIZE_MAX) {
                if (!own.cpu) own.cpu = std::make_unique<Geometry>(Geometry{{}, rest.cpu->indices, {}, {}});
                own.cpu->vertices = own.shaped;
                own.bounds = own.cpu->validate();
                own.tree.reset();
            }
            if (moves || (pipeline && part.skin == SIZE_MAX)) {
                if (own.gpu)
                    pipeline->update(*own.gpu, own.shaped);
                else
                    own.gpu = pipeline->upload({own.shaped, rest.cpu->indices, moves ? rest.cpu->influences : std::vector<Influence>{}, {}});
            }
        }
        if (part.skin == SIZE_MAX) continue;
        model.stale = true;
        if (!moves) {
            all = true;
            continue;
        }
        if (rest.reach.empty()) rest.reach = reachOf(*rest.cpu);
        own.bounds = enclose(rest.reach, model.joints[part.skin], shapes ? slackOf(*rest.cpu, weights[i]) : 0);
    }
    if (all) bend(model);
    measure(model);
    model.places = std::move(places);
    model.moved = false;
}
void Scene::bend(Model& model) {
    if (!model.stale) return;
    for (auto& part : model.parts) {
        if (part.skin == SIZE_MAX) continue;
        auto& own = *model.meshes[part.geometry];
        const auto& rest = *model.meshes[part.rest]->cpu;
        if (!own.cpu) own.cpu = std::make_unique<Geometry>(Geometry{rest.vertices, rest.indices, {}, {}});
        own.bounds = deform(own.shaped.empty() ? rest.vertices : own.shaped, rest.influences, model.joints[part.skin],
                            own.cpu->vertices);
        own.tree.reset();
        if (!pipeline || light(model, part)) continue;
        if (own.gpu)
            pipeline->update(*own.gpu, own.cpu->vertices);
        else
            own.gpu = pipeline->upload(*own.cpu);
    }
    model.stale = false;
}
void Scene::measure(Model& model) {
    model.bounds = {};
    for (const auto& part : model.parts) {
        const auto& bounds = model.meshes[part.geometry]->bounds;
        const auto center = part.transform.point(bounds.center);
        const float radius = bounds.radius * part.transform.radiusScale();
        if (model.parts.size() == 1)
            model.bounds = {center, radius};
        else
            model.bounds.radius = std::max(model.bounds.radius, (center - Vec3{}).length() + radius);
    }
}
const Model& Scene::exact(int64_t handle) {
    auto& found = find(handle);
    settle(found);
    if (found.stale) {
        bend(found);
        measure(found);
    }
    return found;
}
int Scene::boneRow(Model& model, size_t skin) {
    if (model.bonesFrame != frames) {
        model.bonesFrame = frames;
        std::ranges::fill(model.bones, 0);
    }
    auto& row = model.bones[skin];
    if (row) return row;
    row = int(frame.bones.size()) + 1;
    for (const auto& joint : model.joints[skin]) {
        const auto& v = joint.v;
        frame.bones.push_back({v[0], v[4], v[8], v[12], v[1], v[5], v[9], v[13], v[2], v[6], v[10], v[14]});
    }
    if (frame.bones.size() > 1000000) throw std::runtime_error("scene joint limit exceeded");
    return row;
}
Model Scene::copy(int64_t handle) {
    const auto& from = find(handle);
    Model model;
    model.meshes.assign(from.meshes.begin(), from.meshes.end());
    model.parts = from.parts;
    model.nodes = from.nodes;
    model.motion = from.motion;
    model.source = handle;
    separate(model);
    return model;
}
int64_t Scene::rig(int64_t handle) {
    if (active) throw std::runtime_error("finish the scene before copying a model");
    if (models.size() >= 65536) throw std::runtime_error("mesh limit exceeded");
    if (const auto source = find(handle).source) handle = source;
    auto model = copy(handle);
    retain(handle);
    models.emplace(++next, std::move(model));
    return next;
}
Model& Scene::rigged(int64_t handle) {
    if (active) throw std::runtime_error("finish the scene before changing a pose");
    auto& model = find(handle);
    if (!model.source) throw std::runtime_error("only a rig has a pose");
    return model;
}
size_t Scene::nodeOf(const Model& model, int64_t node) const {
    if (node < 0 || size_t(node) >= model.nodes.size()) throw std::runtime_error("invalid model node");
    return size_t(node);
}
void Scene::pose(int64_t handle, std::vector<Layer> layers) {
    auto& model = rigged(handle);
    for (const auto& layer : layers) {
        clip(model, layer.clip);
        if (layer.node >= 0) nodeOf(model, layer.node);
        if (!(std::abs(layer.time) <= 1e6f) || !(layer.weight >= 0 && layer.weight <= 1e6f))
            throw std::runtime_error("invalid time or weight of a pose");
    }
    model.stance = std::move(layers);
    model.moved = true;
}
Lent Scene::lend(const Model& to, int64_t from) {
    const auto& source = find(from);
    Lent lent{from, source.motion, source.nodes, std::vector<int>(source.nodes.size(), -1)};
    std::map<std::string_view, int> names;
    for (size_t i = 0; i < to.nodes.size(); ++i)
        if (!to.nodes[i].name.empty()) names.try_emplace(to.nodes[i].name, int(i));
    bool any = false;
    for (size_t i = 0; i < source.nodes.size(); ++i)
        if (const auto same = names.find(source.nodes[i].name); same != names.end()) {
            lent.to[i] = same->second;
            any = true;
        }
    if (!any) throw std::runtime_error("the models have no node with the same name");
    return lent;
}
void Scene::learn(int64_t handle, int64_t from) {
    auto& model = rigged(handle);
    if (const auto source = find(from).source) from = source;
    if (from == model.source) return;
    std::erase_if(model.lent, [&](const Lent& l) { return l.source == from; });
    model.lent.push_back(lend(model, from));
}
std::vector<const Clip*> Scene::clips(int64_t handle) {
    const auto& model = find(handle);
    std::vector<const Clip*> result;
    for (const auto& clip : model.motion->clips)
        result.push_back(&clip);
    for (const auto& lent : model.lent)
        for (const auto& clip : lent.motion->clips)
            result.push_back(&clip);
    return result;
}
std::vector<std::string> Scene::shapes(int64_t handle) {
    const auto& model = find(handle);
    std::vector<std::string> names;
    for (const auto& part : model.parts)
        if (part.rest != SIZE_MAX)
            for (const auto& shape : model.meshes[part.rest]->cpu->shapes)
                if (std::ranges::find(names, shape.name) == names.end()) names.push_back(shape.name);
    return names;
}
void Scene::shape(int64_t handle, const std::string& name, float weight) {
    auto& model = rigged(handle);
    if (!(std::abs(weight) <= 100)) throw std::runtime_error("invalid weight of a shape");
    if (const auto known = model.shapes.find(name); known != model.shapes.end()) {
        if (known->second == weight) return;
    } else {
        const auto names = shapes(handle);
        if (std::ranges::find(names, name) == names.end()) {
            std::string list;
            for (const auto& item : names)
                list += (list.empty() ? "" : ", ") + item;
            throw std::runtime_error("unknown shape: " + name + (list.empty() ? ". The model has none" : ". The model has " + list));
        }
    }
    model.shapes[name] = weight;
    model.moved = true;
}
void Scene::turn(int64_t handle, int64_t node, Vec3 angles) {
    auto& model = rigged(handle);
    const auto bone = nodeOf(model, node);
    if (!angles.valid()) throw std::runtime_error("invalid rotation");
    if (angles.dot(angles) == 0)
        model.turned.erase(bone);
    else
        model.turned[bone] = Matrix::transform({}, angles, {1, 1, 1});
    model.moved = true;
}
int64_t Scene::swing(int64_t handle, int64_t node) {
    auto& model = rigged(handle);
    Swing swing;
    auto bone = nodeOf(model, node);
    while (bone != SIZE_MAX) {
        swing.bones.push_back(bone);
        size_t child = SIZE_MAX;
        for (size_t i = bone + 1; i < model.nodes.size() && child == SIZE_MAX; ++i)
            if (model.nodes[i].parent == int(bone)) child = i;
        bone = child;
    }
    model.swings.push_back(std::move(swing));
    return int64_t(model.swings.size()) - 1;
}
void Scene::sway(int64_t handle, int64_t index, const Matrix& place, float dt, std::span<const double> settings) {
    auto& model = rigged(handle);
    if (index < 0 || size_t(index) >= model.swings.size()) throw std::runtime_error("invalid swing");
    if (settings.size() < 3 || settings.size() % 2 == 0) throw std::runtime_error("invalid swing settings");
    place.affine();
    auto& swing = model.swings[size_t(index)];
    const float stiffness = float(settings[0]), damping = float(settings[1]), gravity = float(settings[2]);
    if (!(stiffness >= 0 && stiffness <= 1e4f && damping >= 0 && damping <= 200 && std::abs(gravity) <= 1e4f))
        throw std::runtime_error("a swing has a stiffness up to 10000 and a damping up to 200");
    auto local = stand(model, nullptr);
    for (const auto& [node, matrix] : model.swung)
        if (std::ranges::find(swing.bones, node) == swing.bones.end()) local[node] = matrix;
    std::vector<Matrix> places;
    for (size_t i = 0; i < local.size(); ++i) {
        const int parent = model.nodes[i].parent;
        places.push_back((parent < 0 ? place : places[size_t(parent)]) * local[i]);
    }
    std::vector<Sphere> balls;
    for (size_t i = 3; i < settings.size(); i += 2) {
        const auto& at = places[nodeOf(model, int64_t(settings[i]))];
        balls.push_back({origin(at), float(settings[i + 1]) * at.radiusScale()});
    }
    dt = std::clamp(dt, 0.f, 0.1f);
    const int steps = std::max(1, int(std::ceil(dt * 120)));
    const float h = dt / float(steps);
    const bool fresh = swing.tips.size() != swing.bones.size();
    swing.tips.resize(swing.bones.size());
    swing.speeds.resize(swing.bones.size());
    const int first = model.nodes[swing.bones.front()].parent;
    auto parent = first < 0 ? place : places[size_t(first)];
    for (size_t i = 0; i < swing.bones.size(); ++i) {
        const auto bone = swing.bones[i];
        auto axis = origin(local[i + 1 < swing.bones.size() ? swing.bones[i + 1] : bone]);
        if (axis.length() < 1e-6f) axis = {0, 0.1f, 0};
        const auto still = parent * local[bone];
        const auto head = origin(still), wanted = still.point(axis);
        const float length = (wanted - head).length();
        auto &tip = swing.tips[i], &speed = swing.speeds[i];
        if (parent.flat() || length < 1e-6f) {
            parent = still;
            continue;
        }
        if (fresh || !((tip - wanted).length() <= length * 8)) tip = wanted, speed = {};
        const auto hold = [&] {
            auto way = tip - head;
            const float size = way.length();
            way = size > 1e-6f ? way * (1 / size) : (wanted - head) * (1 / length);
            tip = head + way * length;
            speed = speed - way * speed.dot(way);
        };
        hold();
        for (int step = 0; step < steps && h > 0; ++step) {
            speed = (speed + ((wanted - tip) * stiffness - Vec3{0, gravity, 0}) * h) * (1 / (1 + damping * h));
            tip = tip + speed * h;
            hold();
            for (const auto& ball : balls) {
                const auto out = tip - ball.center;
                const float gap = out.length();
                if (gap >= ball.radius || gap < 1e-6f) continue;
                tip = ball.center + out * (ball.radius / gap);
                hold();
            }
        }
        auto turned = aim((wanted - head) * (1 / length), (tip - head) * (1 / length)) * still;
        turned.v[12] = head.x, turned.v[13] = head.y, turned.v[14] = head.z;
        model.swung[bone] = parent.inverse() * turned;
        parent = turned;
    }
    model.moved = true;
}
} // namespace castrel
