#include "model.hpp"
#include <algorithm>

namespace castrel {
namespace {
using Quaternion = std::array<float, 4>;
Quaternion unit(Quaternion q) {
    const float length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(length > 1e-6f)) return {0, 0, 0, 1};
    for (auto& value : q)
        value /= length;
    return q;
}
// Follows the shorter arc.
Quaternion slerp(const Quaternion& a, Quaternion b, float t) {
    float cosine = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (cosine < 0) {
        cosine = -cosine;
        for (auto& value : b)
            value = -value;
    }
    float from = 1 - t, to = t;
    if (cosine < 0.9995f) {
        const float angle = std::acos(cosine), sine = std::sin(angle);
        from = std::sin(from * angle) / sine;
        to = std::sin(to * angle) / sine;
    }
    Quaternion result;
    for (size_t i = 0; i < 4; ++i)
        result[i] = a[i] * from + b[i] * to;
    return unit(result);
}
Vec3 lerp(Vec3 a, Vec3 b, float t) {
    return a * (1 - t) + b * t;
}
} // namespace

Matrix Transform::matrix() const {
    const auto [x, y, z, w] = rotation;
    return {{(1 - 2 * (y * y + z * z)) * scale.x, 2 * (x * y + z * w) * scale.x,
             2 * (x * z - y * w) * scale.x, 0, 2 * (x * y - z * w) * scale.y,
             (1 - 2 * (x * x + z * z)) * scale.y, 2 * (y * z + x * w) * scale.y, 0,
             2 * (x * z + y * w) * scale.z, 2 * (y * z - x * w) * scale.z,
             (1 - 2 * (x * x + y * y)) * scale.z, 0, position.x, position.y, position.z, 1}};
}
Transform Transform::mix(const Transform& other, float amount) const {
    return {lerp(position, other.position, amount), slerp(rotation, other.rotation, amount),
            lerp(scale, other.scale, amount)};
}

void Channel::apply(float time, Transform& to) const {
    const size_t width = target == Rotation ? 4 : 3, group = curve == Cubic ? 3 : 1;
    const auto next = size_t(std::upper_bound(times.begin(), times.end(), time) - times.begin());
    const size_t b = std::min(next, times.size() - 1), a = next ? next - 1 : 0;
    // In a cubic curve, each key is an incoming tangent, a value and an outgoing tangent.
    const auto key = [&](size_t index, size_t part, size_t axis) {
        return values[(index * group + part) * width + axis];
    };
    std::array<float, 4> result{};
    if (a == b || curve == Step) {
        for (size_t i = 0; i < width; ++i)
            result[i] = key(a, group / 2, i);
    } else {
        const float span = times[b] - times[a], t = (time - times[a]) / span;
        if (curve == Cubic) {
            const float t2 = t * t, t3 = t2 * t;
            for (size_t i = 0; i < width; ++i)
                result[i] = (2 * t3 - 3 * t2 + 1) * key(a, 1, i) + (t3 - 2 * t2 + t) * span * key(a, 2, i) +
                            (3 * t2 - 2 * t3) * key(b, 1, i) + (t3 - t2) * span * key(b, 0, i);
            if (target == Rotation) result = unit(result);
        } else if (target == Rotation) {
            result = slerp({key(a, 0, 0), key(a, 0, 1), key(a, 0, 2), key(a, 0, 3)},
                           {key(b, 0, 0), key(b, 0, 1), key(b, 0, 2), key(b, 0, 3)}, t);
        } else {
            for (size_t i = 0; i < width; ++i)
                result[i] = key(a, 0, i) * (1 - t) + key(b, 0, i) * t;
        }
    }
    if (target == Rotation)
        to.rotation = result;
    else
        (target == Position ? to.position : to.scale) = Vec3{result[0], result[1], result[2]};
}

const Clip& Motion::clip(const std::string& name) const {
    for (const auto& clip : clips)
        if (clip.name == name) return clip;
    std::string names;
    for (const auto& clip : clips)
        names += (names.empty() ? "" : ", ") + clip.name;
    throw std::runtime_error("unknown animation clip: " + name +
                             (names.empty() ? ". The model has none" : ". The model has " + names));
}

Sphere deform(const Geometry& rest, const std::vector<Matrix>& joints, std::vector<Vertex>& result) {
    Vec3 low{1e30f, 1e30f, 1e30f}, high = low * -1;
    for (size_t i = 0; i < rest.vertices.size(); ++i) {
        const auto& from = rest.vertices[i];
        const auto& influence = rest.influences[i];
        std::array<float, 16> m{};
        for (size_t j = 0; j < 4; ++j) {
            const float weight = influence.weights[j];
            if (weight == 0) continue;
            const auto& joint = joints[influence.joints[j]].v;
            for (size_t k = 0; k < 16; ++k)
                m[k] += joint[k] * weight;
        }
        auto& to = result[i];
        to.position = Matrix{m}.point(from.position);
        // The cofactors keep normals upright under uneven scales.
        const Vec3 x{m[0], m[1], m[2]}, y{m[4], m[5], m[6]}, z{m[8], m[9], m[10]};
        const Vec3 normal = y.cross(z) * from.normal.x + z.cross(x) * from.normal.y + x.cross(y) * from.normal.z;
        const float length = normal.length();
        to.normal = length > 1e-20f ? normal * ((x.cross(y).dot(z) < 0 ? -1.f : 1.f) / length) : from.normal;
        low = {std::min(low.x, to.position.x), std::min(low.y, to.position.y), std::min(low.z, to.position.z)};
        high = {std::max(high.x, to.position.x), std::max(high.y, to.position.y), std::max(high.z, to.position.z)};
    }
    if (!low.valid() || !high.valid()) throw std::runtime_error("the pose moves a model too far");
    const auto center = (low + high) * 0.5f;
    float radius = 0;
    for (const auto& vertex : result) {
        const auto delta = vertex.position - center;
        radius = std::max(radius, delta.dot(delta));
    }
    return {center, std::sqrt(radius)};
}
} // namespace castrel
