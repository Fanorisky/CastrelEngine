#include "shading.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace castrel {
namespace {
rksl::Profile nativeProfile() {
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    return rksl::Profile::GLSLES300;
#else
    // Tests compare both profiles on drivers that accept them.
    const char* profile = SDL_GetHint("CASTREL_SHADER_PROFILE");
    return profile && std::string_view(profile) == "gles300" ? rksl::Profile::GLSLES300
                                                             : rksl::Profile::GLSL330;
#endif
}
} // namespace

Shading::Samplers::Samplers() {
    for (auto [id, filter] : {std::pair{GLuint(sharp), GL_NEAREST}, {GLuint(smooth), GL_LINEAR}}) {
        glSamplerParameteri(id, GL_TEXTURE_MIN_FILTER, filter);
        glSamplerParameteri(id, GL_TEXTURE_MAG_FILTER, filter);
        glSamplerParameteri(id, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glSamplerParameteri(id, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
}
Shading::~Shading() {
    if (!device) return;
    try {
        device->activate();
    } catch (...) {
        SDL_Log("Castrel could not reactivate the OpenGL context during shutdown");
    }
}
void Shading::open(Device* gpu) {
    device = gpu;
}

void Shading::link(Program& p) const {
    static uint64_t generations = 0;
    p.generation = ++generations;
    p.applied = p.depthApplied = 0;
    if (!device) return;
    device->activate();
    const auto& source = p.info.source(nativeProfile());
    const char* engine = p.info.kind == rksl::Kind::Sprite    ? "atlas"
                         : p.info.kind == rksl::Kind::Surface ? "baseMap"
                                                              : "source";
    auto prepare = [&](std::optional<castrel::Program>& program, const std::string& fragment,
                       std::vector<GLint>& locations) {
        program.emplace(source.vertex.c_str(), fragment.c_str());
        program->use();
        // A driver may drop what a stage does not need.
        glUniform1i(glGetUniformLocation(program->name(), engine), 0);
        GLint unit = GLint(firstUnit);
        locations.clear();
        for (const auto& uniform : p.info.uniforms) {
            const auto at = glGetUniformLocation(program->name(), rksl::symbol(uniform.name).c_str());
            locations.push_back(at);
            if (uniform.type == rksl::Type::Sampler2D) glUniform1i(at, unit++);
        }
    };
    try {
        prepare(p.main, source.fragment, p.locations);
        p.area = glGetUniformLocation(
            p.main->name(), p.info.kind == rksl::Kind::Sprite ? "scale" : "canvasSize");
        if (!source.depth.empty()) prepare(p.depth, source.depth, p.depthLocations);
        checkGL("linking a shader");
    } catch (const std::exception& e) {
        device->state.forget();
        throw std::runtime_error(p.file + ": the graphics driver rejected the shader: " + e.what());
    }
    device->state.forget();
}

void Shading::restore() {
    {
        LostNames lost;
        samplers.reset();
        for (auto& [id, instance] : instances) {
            instance.program->main.reset();
            instance.program->depth.reset();
        }
        for (auto& [id, program] : programs) {
            program->main.reset();
            program->depth.reset();
        }
    }
    for (auto& [id, program] : programs)
        link(*program);
    for (auto& [id, instance] : instances)
        if (!instance.program->main) link(*instance.program);
}

int64_t Shading::store(rksl::Shader info, std::string file, int64_t replace) {
    Program next{std::move(info), std::move(file)};
    if (!replace) {
        link(next);
        programs.emplace(nextProgram, std::make_shared<Program>(std::move(next)));
        return nextProgram++;
    }
    auto& current = *programs.at(replace);
    if (current.info.key == next.info.key) return replace;
    if (current.info.kind != next.info.kind)
        throw std::runtime_error(next.file + ": the shader changed from " + rksl::name(current.info.kind) +
                                 " to " + rksl::name(next.info.kind));
    if (device) device->flush();
    // The old program stays until the new one links.
    link(next);
    current = std::move(next);
    return replace;
}
void Shading::release(int64_t program) {
    if (device) device->activate();
    programs.erase(program);
}
Shading::Instance& Shading::get(int64_t id) {
    const auto it = instances.find(id);
    if (it == instances.end()) throw std::runtime_error("invalid shader handle");
    return it->second;
}
const Shading::Instance& Shading::get(int64_t id) const {
    return const_cast<Shading*>(this)->get(id);
}
int64_t Shading::create(int64_t program) {
    const auto it = programs.find(program);
    if (it == programs.end()) throw std::runtime_error("invalid shader handle");
    instances.emplace(nextInstance, Instance{it->second, {}, ++revisions});
    return nextInstance++;
}
int64_t Shading::copy(int64_t source) {
    auto instance = get(source);
    instance.revision = ++revisions;
    instances.emplace(nextInstance, std::move(instance));
    return nextInstance++;
}
void Shading::dispose(int64_t id) {
    get(id);
    if (device) {
        device->activate();
        if (device->draws(id)) device->flush();
    }
    instances.erase(id);
}
void Shading::require(int64_t id, rksl::Kind kind) const {
    const auto& p = program(id);
    if (p.info.kind != kind)
        throw std::runtime_error(p.file + " is a " + rksl::name(p.info.kind) + " shader, not a " +
                                 rksl::name(kind) + " shader");
}

void Shading::change(int64_t id, Instance& instance, std::string_view name, Value value) {
    const auto& p = *instance.program;
    const auto* uniform = p.info.find(name);
    if (!uniform || uniform->type != value.type) {
        const auto text = p.file + ": " +
                          (uniform ? "uniform '" + std::string(name) + "' is " + rksl::name(uniform->type) +
                                         ", not " + rksl::name(value.type)
                                   : "no uniform '" + std::string(name) + "'");
        // An edited shader may be ahead of the running game.
        const auto known = instance.values.find(name);
        if (known == instance.values.end() || known->second.type != value.type)
            throw std::runtime_error(text);
        return;
    }
    auto& slot = instance.values[std::string(name)];
    if (slot.type == value.type && slot.numbers == value.numbers && slot.image == value.image &&
        slot.smooth == value.smooth && (value.image || !value.numbers.empty()))
        return;
    // Earlier draws keep the earlier value.
    if (device && device->draws(id)) {
        device->activate();
        device->flush();
    }
    instance.values[std::string(name)] = std::move(value);
    instance.revision = ++revisions;
}
void Shading::set(int64_t id, std::string_view name, rksl::Type type, std::vector<double> numbers) {
    if (int(numbers.size()) != rksl::components(type))
        throw std::runtime_error("uniform '" + std::string(name) + "' has the wrong number of values");
    for (double number : numbers)
        if (!std::isfinite(float(number)))
            throw std::runtime_error("uniform '" + std::string(name) + "' needs finite numbers");
    change(id, get(id), name, {type, std::move(numbers)});
}
void Shading::set(int64_t id, std::string_view name, int64_t image, bool smooth) {
    if (device && image) device->texture(image);
    change(id, get(id), name, {rksl::Type::Sampler2D, {}, image, smooth});
}

Shading::Program& Shading::bind(int64_t id, bool depth) {
    using rksl::Type;
    auto& instance = get(id);
    auto& p = *instance.program;
    auto& state = device->state;
    if (!samplers) samplers.emplace();
    state.use(depth ? *p.depth : *p.main);
    const auto& locations = depth ? p.depthLocations : p.locations;
    auto& applied = depth ? p.depthApplied : p.applied;
    const bool stale = applied != instance.revision;
    applied = instance.revision;
    GLuint unit = firstUnit;
    for (size_t i = 0; i < p.info.uniforms.size(); ++i) {
        const auto& uniform = p.info.uniforms[i];
        const auto found = instance.values.find(uniform.name);
        const auto* value =
            found != instance.values.end() && found->second.type == uniform.type ? &found->second : nullptr;
        if (uniform.type == Type::Sampler2D) {
            state.sampler(unit, value && value->smooth ? samplers->smooth : samplers->sharp);
            state.texture(unit++, value && value->image ? device->texture(value->image) : device->white());
            continue;
        }
        if (!stale || locations[i] < 0) continue;
        const auto& numbers = value ? value->numbers : uniform.value;
        std::array<GLfloat, 16> data{};
        std::ranges::transform(numbers, data.begin(), [](double n) { return GLfloat(n); });
        switch (uniform.type) {
        case Type::Bool:
        case Type::Int: glUniform1i(locations[i], GLint(numbers[0])); break;
        case Type::Float: glUniform1f(locations[i], data[0]); break;
        case Type::Vec2: glUniform2fv(locations[i], 1, data.data()); break;
        case Type::Vec3: glUniform3fv(locations[i], 1, data.data()); break;
        case Type::Vec4: glUniform4fv(locations[i], 1, data.data()); break;
        case Type::Mat2: glUniformMatrix2fv(locations[i], 1, GL_FALSE, data.data()); break;
        case Type::Mat3: glUniformMatrix3fv(locations[i], 1, GL_FALSE, data.data()); break;
        case Type::Mat4: glUniformMatrix4fv(locations[i], 1, GL_FALSE, data.data()); break;
        default: break;
        }
    }
    return p;
}
} // namespace castrel
