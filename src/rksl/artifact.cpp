#include "syntax.hpp"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace castrel::rksl {
using Json = nlohmann::ordered_json;

Error::Error(const std::string& file, int at, int col, const std::string& message)
    : std::runtime_error(file + ":" + std::to_string(at) + ":" + std::to_string(col) + ": " + message),
      line(at), column(col) {}

const Uniform* Shader::find(std::string_view uniform) const {
    const auto it = std::ranges::find(uniforms, uniform, &Uniform::name);
    return it == uniforms.end() ? nullptr : &*it;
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

Shader compile(std::string_view source, const std::string& file) {
    auto module = parse(source, file);
    check(module);
    emit(module);
    module.info.name = module.name;
    module.info.key = key(source);
    return std::move(module.info);
}

namespace {
Json write(const Source& source) {
    Json out{{"vertex", source.vertex}, {"fragment", source.fragment}};
    if (!source.depth.empty()) out["depth"] = source.depth;
    return out;
}
Source read(const Json& in) {
    return {in.at("vertex"), in.at("fragment"), in.value("depth", std::string())};
}
Type typeOf(const Json& in) {
    const auto type = typeNamed(in.at("type").get<std::string>());
    if (!type) throw std::runtime_error("unknown type");
    return *type;
}
} // namespace

std::string artifact(const Shader& shader) {
    Json uniforms = Json::array(), varyings = Json::array();
    for (const auto& u : shader.uniforms) {
        Json stages = Json::array();
        if (u.vertex) stages.push_back("vertex");
        if (u.fragment) stages.push_back("fragment");
        Json item{{"name", u.name}, {"type", name(u.type)}, {"stages", stages}, {"line", u.line}};
        if (u.type != Type::Sampler2D) item["default"] = u.value;
        uniforms.push_back(std::move(item));
    }
    for (const auto& v : shader.varyings)
        varyings.push_back({{"name", v.name}, {"type", name(v.type)}});
    return Json{{"rksl", version},
                {"key", shader.key},
                {"name", shader.name},
                {"kind", name(shader.kind)},
                {"texture", shader.texture},
                {"vertexStage", shader.vertexStage},
                {"cutout", shader.cutout},
                {"uniforms", uniforms},
                {"varyings", varyings},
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
        Shader shader;
        shader.key = in.at("key");
        shader.name = in.at("name");
        const std::string kind = in.at("kind");
        bool known = false;
        for (auto candidate : {Kind::Sprite, Kind::Surface, Kind::Screen})
            if (kind == name(candidate)) {
                shader.kind = candidate;
                known = true;
            }
        if (!known) throw std::runtime_error("unknown shader kind");
        shader.texture = in.at("texture");
        shader.vertexStage = in.at("vertexStage");
        shader.cutout = in.at("cutout");
        for (const auto& item : in.at("uniforms")) {
            Uniform u{item.at("name"), typeOf(item), {}};
            if (u.type != Type::Sampler2D) item.at("default").get_to(u.value);
            if (int(u.value.size()) != components(u.type) ||
                (!components(u.type) && u.type != Type::Sampler2D))
                throw std::runtime_error("invalid uniform '" + u.name + "'");
            for (const auto& stage : item.at("stages"))
                (stage == "vertex" ? u.vertex : u.fragment) = true;
            u.line = item.at("line");
            shader.uniforms.push_back(std::move(u));
        }
        for (const auto& item : in.at("varyings"))
            shader.varyings.push_back({item.at("name"), typeOf(item)});
        shader.glsl330 = read(in.at("glsl330"));
        shader.gles300 = read(in.at("gles300"));
        return shader;
    } catch (const std::exception& e) {
        throw std::runtime_error(file + ": invalid shader artifact: " + e.what());
    }
}
Shader load(std::string_view text, const std::string& file) {
    return isArtifact(text) ? readArtifact(text, file) : compile(text, file);
}
} // namespace castrel::rksl
