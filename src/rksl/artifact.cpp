#include "ir.hpp"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace castrel::rksl {
using Json = nlohmann::ordered_json;

namespace {
struct TypeInfo {
    const char* name;
    int size;
};
constexpr TypeInfo types[] = {
    {"Void", 0},         {"Bool", 1},        {"Int", 1},           {"Float", 1},
    {"Vec2", 2},         {"Vec3", 3},        {"Vec4", 4},          {"Mat2", 4},
    {"Mat3", 9},         {"Mat4", 16},       {"Sampler2D", 0},     {"SamplerCube", 0},
    {"Channel", 0},      {"Channel2", 0},    {"Channel3", 0},      {"image mut", 0},
    {"SpriteVertex", 0}, {"SpriteInput", 0}, {"SurfaceVertex", 0}, {"SurfaceInput", 0},
    {"ScreenInput", 0},  {"Surface", 0},     {"ComputeInput", 0},
};
} // namespace
const char* name(Type type) {
    return types[size_t(type)].name;
}
const char* name(Kind kind) {
    return kind == Kind::Sprite    ? "sprite"
           : kind == Kind::Surface ? "surface"
           : kind == Kind::Screen  ? "screen"
                                   : "kernel";
}
int components(Type type) {
    return size_t(type) < std::size(types) ? types[size_t(type)].size : 0;
}
int width(Type t) {
    return isMatrix(t) ? (t == Type::Mat2 ? 2 : t == Type::Mat3 ? 3 : 4) : components(t);
}
Type vectorOf(int size) {
    return size == 1 ? Type::Float : size == 2 ? Type::Vec2 : size == 3 ? Type::Vec3 : Type::Vec4;
}
int swizzle(char c) {
    const auto at = std::string_view("xyzwrgba").find(c);
    return int(at % 4);
}
std::optional<Type> typeNamed(std::string_view text) {
    for (size_t i = 0; i < std::size(types); ++i)
        if (text == types[i].name) return Type(i);
    return {};
}

Error::Error(const std::string& file, int at, int col, const std::string& message)
    : std::runtime_error(file + ":" + std::to_string(at) + ":" + std::to_string(col) + ": " + message),
      file(file), text(message), line(at), column(col) {}

const Uniform* Shader::find(std::string_view uniform) const {
    const auto it = std::ranges::find(uniforms, uniform, &Uniform::name);
    return it == uniforms.end() ? nullptr : &*it;
}

const Option* Shader::option(std::string_view option) const {
    const auto it = std::ranges::find(options, option, &Option::name);
    return it == options.end() ? nullptr : &*it;
}
const Instance* Shader::instance(std::string_view instance) const {
    const auto it = std::ranges::find(instances, instance, &Instance::name);
    return it == instances.end() ? nullptr : &*it;
}

const Buffer* Shader::buffer(std::string_view buffer) const {
    const auto it = std::ranges::find(buffers, buffer, &Buffer::name);
    return it == buffers.end() ? nullptr : &*it;
}

std::string misfit(std::array<int, 3> group, std::array<int, 3> size, bool barriers) {
    static constexpr const char* names[] = {"width", "height", "depth"};
    for (size_t i = 0; i < 3; ++i) {
        const std::string name = names[i];
        if (size[i] < 1) return "the " + name + " has to be above zero";
        // Every ES 3.1 driver starts this many groups.
        if ((size[i] - 1) / group[i] >= 65535)
            return "the " + name + " needs more than 65535 workgroups";
        if (barriers && size[i] % group[i])
            return "a kernel with barrier() needs whole workgroups, so the " + name +
                   " is a multiple of " + std::to_string(group[i]);
    }
    return {};
}
std::string key(std::string_view source) {
    // Two FNV-1a passes with different seeds.
    std::string result;
    for (uint64_t hash : {0xcbf29ce484222325ull, 0x9ae16a3b2f90404full}) {
        auto add = [&](unsigned char byte) { hash = (hash ^ byte) * 0x100000001b3ull; };
        add(static_cast<unsigned char>(version));
        for (char c : source)
            add(static_cast<unsigned char>(c));
        for (int shift = 60; shift >= 0; shift -= 4)
            result += "0123456789abcdef"[hash >> shift & 15];
    }
    return result;
}

namespace {
Json write(const Source& source) {
    Json out{{"vertex", source.vertex}, {"fragment", source.fragment}};
    if (!source.depth.empty()) out["depth"] = source.depth;
    return out;
}
} // namespace

std::string artifact(const Shader& shader) {
    Json uniforms = Json::array(), varyings = Json::array(), options = Json::array(),
         instances = Json::array(), buffers = Json::array(), sources = Json::object();
    for (const auto& u : shader.uniforms) {
        Json stages = Json::array();
        if (u.vertex) stages.push_back("vertex");
        if (u.fragment) stages.push_back("fragment");
        Json item{{"name", u.name}, {"type", name(u.type)}, {"stages", stages}, {"line", u.line}};
        if (u.count) item["count"] = u.count;
        if (!isSampler(u.type)) item["default"] = u.value;
        uniforms.push_back(std::move(item));
    }
    for (const auto& v : shader.varyings)
        varyings.push_back({{"name", v.name}, {"type", name(v.type)}});
    for (const auto& o : shader.options)
        options.push_back({{"name", o.name}, {"type", name(o.type)}, {"default", o.value},
                           {"low", o.low}, {"high", o.high}});
    for (const auto& i : shader.instances)
        instances.push_back({{"name", i.name}, {"type", name(i.type)}, {"default", i.value}});
    for (const auto& b : shader.buffers)
        buffers.push_back({{"name", b.name}, {"layout", b.layout}, {"mutable", b.mutates}});
    // Options and stacks are compiled where the game runs, so the sources travel along.
    const auto& program = *shader.program;
    for (const auto& [path, text] : program.sources)
        if (path != program.files[0] && !path.starts_with('<')) sources[path] = text;
    return Json{{"rksl", version},
                {"key", shader.key},
                {"name", shader.name},
                {"kind", name(shader.kind)},
                {"texture", shader.texture},
                {"vertexStage", shader.vertexStage},
                {"cutout", shader.cutout},
                {"uniforms", uniforms},
                {"varyings", varyings},
                {"options", options},
                {"instances", instances},
                {"buffers", buffers},
                {"element", shader.element},
                {"workgroup", shader.group},
                {"file", program.files[0]},
                {"source", program.sources.at(program.files[0])},
                {"modules", sources},
                {"glsl330", write(shader.glsl330)},
                {"gles300", write(shader.gles300)}}
               .dump(1) +
           "\n";
}
bool isArtifact(std::string_view text) {
    return text.starts_with('{');
}
Shader readArtifact(std::string_view text, const std::string& file) {
    try {
        const auto in = Json::parse(text);
        if (in.at("rksl") != version)
            throw std::runtime_error("another compiler version wrote it");
        const std::string source = in.at("source"), origin = in.at("file");
        const auto modules = in.at("modules").get<std::map<std::string, std::string>>();
        auto shader = compile(source, origin, [&](const std::string& path) { return modules.at(path); });
        if (in.at("key") != shader.key) throw std::runtime_error("the source does not match");
        return shader;
    } catch (const std::exception& e) {
        throw std::runtime_error(file + ": invalid shader artifact: " + e.what());
    }
}
Shader load(std::string_view text, const std::string& file, const Reader& read) {
    return isArtifact(text) ? readArtifact(text, file) : compile(text, file, read);
}
} // namespace castrel::rksl
