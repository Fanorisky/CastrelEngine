#pragma once
#include "../rksl/rksl.hpp"
#include "gl.hpp"
#include <map>
#include <memory>

namespace castrel {
// Shaders written in RKSL. An asset holds a compiled program, and instances hold the
// uniform values of its users. Without a device, shaders are only checked.
class Shading {
  public:
    struct Program {
        rksl::Shader info;
        std::string file;
        // Changes with every link, so that pipelines notice a replacement.
        uint64_t generation = 0;
        std::optional<castrel::Program> main{}, depth{};
        std::vector<GLint> locations{}, depthLocations{};
        GLint area = -1; // The canvas scale of sprites or the canvas size of screens.
        // Whose values the GL programs hold.
        uint64_t applied = 0, depthApplied = 0;
    };

  private:
    struct Value {
        rksl::Type type;
        std::vector<double> numbers;
        int64_t image = 0;
        bool smooth = false;
    };
    struct Instance {
        std::shared_ptr<Program> program;
        std::map<std::string, Value, std::less<>> values;
        uint64_t revision = 0;
    };
    Device* device = nullptr;
    std::map<int64_t, std::shared_ptr<Program>> programs;
    std::map<int64_t, Instance> instances;
    int64_t nextProgram = 1, nextInstance = 1;
    uint64_t revisions = 0;
    struct Samplers {
        Name<glGenSamplers, glDeleteSamplers> sharp, smooth;
        Samplers();
    };
    std::optional<Samplers> samplers;

    void link(Program&) const;
    Instance& get(int64_t id);
    const Instance& get(int64_t id) const;
    void change(int64_t id, Instance&, std::string_view name, Value);

  public:
    static constexpr GLuint firstUnit = 6;
    ~Shading();
    void open(Device*);
    // Links every program again after the device recovered from a lost context.
    void restore();
    int64_t store(rksl::Shader, std::string file, int64_t replace = 0);
    void release(int64_t program);
    int64_t create(int64_t program);
    int64_t copy(int64_t instance);
    void dispose(int64_t instance);
    const Program& program(int64_t instance) const { return *get(instance).program; }
    void require(int64_t instance, rksl::Kind) const;
    void set(int64_t instance, std::string_view name, rksl::Type, std::vector<double>);
    void set(int64_t instance, std::string_view name, int64_t image, bool smooth);
    // Selects the GL program with the values and textures of an instance.
    Program& bind(int64_t instance, bool depth = false);
};
} // namespace castrel
