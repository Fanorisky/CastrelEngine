#include "geometry.hpp"
#include <fstream>
#include <iostream>
#include <string_view>

using namespace castrel;
namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
template <class Operation> void reject(Operation operation, std::string_view expected) {
    try {
        operation();
    } catch (const std::runtime_error& e) {
        if (std::string_view(e.what()).find(expected) != std::string::npos) return;
        throw;
    }
    throw std::runtime_error("expected failure: " + std::string(expected));
}
void near(Vec3 actual, Vec3 expected) {
    check((actual - expected).length() < 1e-4f, "incorrect transformation");
}
void camera() {
    auto model = Matrix::transform({2, 3, 4}, {0, pi / 2, 0}, {2, 3, 1});
    near(model.point({1, 0, 0}), {2, 3, 2});
    near(model.point({0, 1, 0}), {2, 6, 4});
    auto view = Matrix::view({2, 3, 4}, {0, 0, 1});
    near(view.point({4, 2, 6}), {2, -1, 2});
    near((view * model).point({1, 0, 0}), {0, 0, -2});
    near(Matrix::view({}, {0, -1, 0}).point({0, -3, 0}), {0, 0, 3});
    reject([] { Matrix::view({}, {}); }, "zero direction");
    Frustum frustum(Matrix::perspective(90, 2, 0.25f, 50));
    check(frustum.visible({{0, 0, 2}, 1}), "visible center");
    check(frustum.visible({{4.5f, 0, 2}, 0.5f}), "intersects right plane");
    for (auto center : {Vec3{0, 0, -2}, Vec3{0, 0, 0.1f}, Vec3{0, 0, 51}, Vec3{0, 4, 2},
                        Vec3{0, -4, 2}, Vec3{6, 0, 2}, Vec3{-6, 0, 2}})
        check(!frustum.visible({center, 0.05f}), "frustum rejection");
    auto sun = Matrix::sunlight({1, 1, 0}, {0, 1, 0}, 10);
    near(sun.point({1, 1, 0}), {});
    check(Frustum(sun).visible({{1, 10, 0}, 1}), "overhead shadow caster");
}
void primitives() {
    for (auto mesh : {cube(), plane(), sphere(12, 6), torus(16, 8, 0.1f), cylinder(12, 0),
                      cylinder(12, 0.3f), cylinder(12, 1)}) {
        Sphere bound = mesh.validate();
        for (auto v : mesh.vertices) {
            check((v.position - bound.center).length() <= bound.radius + 1e-5f, "mesh bounds");
            check(std::abs(v.normal.length() - 1) < 1e-5f, "normal length");
        }
        for (size_t i = 0; i < mesh.indices.size(); i += 3) {
            auto a = mesh.vertices[mesh.indices[i]], b = mesh.vertices[mesh.indices[i + 1]],
                 c = mesh.vertices[mesh.indices[i + 2]];
            auto n = (b.position - a.position).cross(c.position - a.position);
            check(n.dot(a.normal + b.normal + c.normal) > 0,
                  "primitive winding or degenerate face");
        }
    }
    reject([] { sphere(1, 3); }, "subdivisions");
    reject([] { torus(16, 8, 0.3f); }, "tube radius");
    reject([] { cylinder(10, -1); }, "radius ratio");
    auto bad = cube();
    bad.indices[0] = 1234;
    reject([&] { bad.validate(); }, "index out of range");
    bad.indices[0] = 0;
    bad.vertices[0].position.x = std::numeric_limits<float>::quiet_NaN();
    reject([&] { bad.validate(); }, "invalid mesh vertex");
}

void files() {
    const std::string vertices = "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n";
    auto parse = [&](const std::string& contents) {
        std::ofstream("test-mesh.obj") << vertices << contents;
        return readObj("test-mesh.obj");
    };
    auto mesh = parse("usemtl stone\nf -4 -3 -2 -1 # quad\n");
    mesh.validate();
    check(mesh.vertices.size() == 4 && mesh.indices.size() == 6, "flat quad");
    near(mesh.vertices[0].normal, {0, 0, 1});
    mesh = parse("vn 0 0 -5\nvt 0.5 0.25\nf 1/1/1 2//1 3//1\nf 1/1/1 3//1 4//1\n");
    mesh.validate();
    check(mesh.vertices.size() == 4 && mesh.indices.size() == 6, "indexed OBJ");
    near(mesh.vertices[0].normal, {0, 0, -1});
    check(mesh.vertices[0].v == 0.75f, "OBJ UV origin");
    reject([&] { parse("f 0 2 3"); }, "test-mesh.obj:5: invalid OBJ index");
    reject([&] { parse("f 1 2 5"); }, "index out of range");
    reject([&] { parse("f 1//1 2 3"); }, "index out of range");
    reject([&] { parse("f -2147483648 2 3"); }, "index out of range");
    reject([&] { parse("f 1 1 1"); }, "zero direction");
    reject([&] { parse("f 1 2"); }, "corners");
    reject([&] { parse("v NaN 2 3"); }, "invalid OBJ position");
    reject([&] { parse(""); }, "no faces");
    std::filesystem::remove("test-mesh.obj");
}
} // namespace

int main() {
    try {
        camera();
        primitives();
        files();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
