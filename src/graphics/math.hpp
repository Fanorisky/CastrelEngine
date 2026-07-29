#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <stdexcept>

namespace castrel {
#ifdef __EMSCRIPTEN__
inline void turn(float angle, float& s, float& c) {
    sincosf(angle, &s, &c);
}
inline void turn(double angle, double& s, double& c) {
    sincos(angle, &s, &c);
}
#else
inline void turn(auto angle, auto& s, auto& c) {
    s = std::sin(angle);
    c = std::cos(angle);
}
#endif
struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator+(Vec3 v) const { return {x + v.x, y + v.y, z + v.z}; }
    Vec3 operator-(Vec3 v) const { return {x - v.x, y - v.y, z - v.z}; }
    Vec3 operator*(float f) const { return {x * f, y * f, z * f}; }
    float dot(Vec3 v) const { return x * v.x + y * v.y + z * v.z; }
    Vec3 cross(Vec3 v) const { return {y * v.z - z * v.y, z * v.x - x * v.z, x * v.y - y * v.x}; }
    float length() const { return std::sqrt(dot(*this)); }
    Vec3 unit() const {
        float n = length();
        if (!std::isfinite(n) || n < 1e-8f) throw std::runtime_error("invalid or zero direction");
        return *this * (1.f / n);
    }
    bool valid() const { return std::abs(x) <= 1e6f && std::abs(y) <= 1e6f && std::abs(z) <= 1e6f; }
};
inline Vec3 rgb(uint32_t color) {
    return {uint8_t(color >> 16) / 255.f, uint8_t(color >> 8) / 255.f, uint8_t(color) / 255.f};
}
constexpr float pi = std::numbers::pi_v<float>;

// Column-major storage matches GLSL. The view looks toward +Z with +Y up.
struct Matrix {
    std::array<float, 16> v{};
    Matrix operator*(const Matrix& b) const {
        Matrix m;
        for (int c = 0; c < 16; c += 4) {
            const float x = b.v[c], y = b.v[c + 1], z = b.v[c + 2], w = b.v[c + 3];
            for (int r = 0; r < 4; ++r)
                m.v[c + r] = 0 + v[r] * x + v[4 + r] * y + v[8 + r] * z + v[12 + r] * w;
        }
        return m;
    }
    Vec3 point(Vec3 p) const {
        return {v[0] * p.x + v[4] * p.y + v[8] * p.z + v[12],
                v[1] * p.x + v[5] * p.y + v[9] * p.z + v[13],
                v[2] * p.x + v[6] * p.y + v[10] * p.z + v[14]};
    }
    static Matrix identity() { return {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}; }
    static Matrix orthographic(float height, float aspect, float nearPlane, float farPlane) {
        return {{2 / (height * aspect), 0, 0, 0, 0, 2 / height, 0, 0, 0, 0, 2 / (farPlane - nearPlane), 0, 0,
                 0, -(farPlane + nearPlane) / (farPlane - nearPlane), 1}};
    }
    // Bound the largest singular value by the maximum absolute row sum of A^T A.
    // This is exact for orthogonal columns and conservative for scene graph shear.
    float radiusScale() const {
        Vec3 x{v[0], v[1], v[2]}, y{v[4], v[5], v[6]}, z{v[8], v[9], v[10]};
        float xy = std::abs(x.dot(y)), xz = std::abs(x.dot(z)), yz = std::abs(y.dot(z));
        return std::sqrt(std::max({x.dot(x) + xy + xz, y.dot(y) + xy + yz, z.dot(z) + xz + yz}));
    }
    // A scale of zero leaves nothing to draw.
    bool flat() const {
        Vec3 x{v[0], v[1], v[2]}, y{v[4], v[5], v[6]}, z{v[8], v[9], v[10]};
        return std::abs(x.cross(y).dot(z)) < 1.e-16f;
    }
    void affine() const {
        for (float value : v)
            if (!(std::abs(value) <= 1e6f)) throw std::runtime_error("invalid mesh transform");
        if (v[3] != 0 || v[7] != 0 || v[11] != 0 || v[15] != 1)
            throw std::runtime_error("expected an affine transform");
    }
    void validate() const {
        affine();
        if (flat()) throw std::runtime_error("expected a non-singular affine transform");
    }
    // Of an affine matrix that is not flat.
    Matrix inverse() const {
        const Vec3 x{v[0], v[1], v[2]}, y{v[4], v[5], v[6]}, z{v[8], v[9], v[10]}, t{v[12], v[13], v[14]};
        const float scale = 1 / x.cross(y).dot(z);
        const Vec3 a = y.cross(z) * scale, b = z.cross(x) * scale, c = x.cross(y) * scale;
        return {{a.x, b.x, c.x, 0, a.y, b.y, c.y, 0, a.z, b.z, c.z, 0, -a.dot(t), -b.dot(t), -c.dot(t), 1}};
    }
    bool mirrored() const {
        return Vec3{v[0], v[1], v[2]}.cross({v[4], v[5], v[6]}).dot({v[8], v[9], v[10]}) < 0;
    }
    static Matrix transform(Vec3 p, Vec3 angles, Vec3 scale) {
        float cx = 1, sx = 0, cy = 1, sy = 0, cz = 1, sz = 0;
        if (angles.x != 0) turn(angles.x, sx, cx);
        if (angles.y != 0) turn(angles.y, sy, cy);
        if (angles.z != 0) turn(angles.z, sz, cz);
        // Scale in local space, rotate about X, Y and Z, then translate.
        return {{cz * cy * scale.x, sz * cy * scale.x, -sy * scale.x, 0,
                 (cz * sy * sx - sz * cx) * scale.y, (sz * sy * sx + cz * cx) * scale.y,
                 cy * sx * scale.y, 0, (cz * sy * cx + sz * sx) * scale.z,
                 (sz * sy * cx - cz * sx) * scale.z, cy * cx * scale.z, 0, p.x, p.y, p.z, 1}};
    }
    static Matrix view(Vec3 eye, Vec3 direction) {
        auto forward = direction.unit();
        Vec3 up = std::abs(forward.y) > 0.9999f ? Vec3{0, 0, -1} : Vec3{0, 1, 0};
        auto right = up.cross(forward).unit();
        up = forward.cross(right);
        return {{right.x, up.x, forward.x, 0, right.y, up.y, forward.y, 0, right.z, up.z, forward.z,
                 0, -eye.dot(right), -eye.dot(up), -eye.dot(forward), 1}};
    }
    static Matrix perspective(float fovDegrees, float aspect, float nearPlane, float farPlane) {
        const float y = 1.f / std::tan(fovDegrees * pi / 360.f);
        return {{y / aspect, 0, 0, 0, 0, y, 0, 0, 0, 0, (farPlane + nearPlane) / (farPlane - nearPlane), 1, 0, 0,
                 -2 * nearPlane * farPlane / (farPlane - nearPlane), 0}};
    }
    static Matrix sunlight(Vec3 center, Vec3 sun, float radius) {
        float s = 1.f / radius;
        Matrix ortho{{s, 0, 0, 0, 0, s, 0, 0, 0, 0, s * 0.5f, 0, 0, 0, 0, 1}};
        return ortho * view(center, sun * -1);
    }
};

struct Sphere {
    Vec3 center;
    float radius = 0;
};

class Frustum {
    struct Plane {
        Vec3 normal;
        float distance;
    };
    std::array<Plane, 6> planes{};

  public:
    explicit Frustum(const Matrix& projection) {
        auto& m = projection.v;
        for (int i = 0; i < 6; ++i) {
            int axis = i / 2;
            float sign = i % 2 ? -1.f : 1.f;
            Vec3 n{m[3] + sign * m[axis], m[7] + sign * m[4 + axis], m[11] + sign * m[8 + axis]};
            float length = n.length();
            if (length > 0)
                planes[i] = {n * (1.f / length), (m[15] + sign * m[12 + axis]) / length};
        }
    }
    bool visible(const Sphere& s) const {
        for (auto& plane : planes)
            if (plane.normal.dot(s.center) + plane.distance < -s.radius) return false;
        return true;
    }
};
} // namespace castrel
