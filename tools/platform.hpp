// Helpers shared by the platform tools that `rook --target NAME` starts.
#pragma once
#include "../src/rksl/rksl.hpp"
#include <SDL3/SDL.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <string>

namespace castrel::tools {
namespace fs = std::filesystem;
using Json = nlohmann::json;

inline std::string text(const fs::path& path) {
    const auto value = path.u8string();
    return {value.begin(), value.end()};
}
inline fs::path file(const std::string& utf8) {
    return fs::path(std::u8string(utf8.begin(), utf8.end()));
}
inline std::string env(const char* name) {
    const char* value = SDL_getenv(name);
    return value ? value : "";
}
inline std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + text(path));
    return {std::istreambuf_iterator<char>(in), {}};
}
inline void write(const fs::path& path, const std::string& data) {
    std::ofstream out(path, std::ios::binary);
    if (!(out << data).flush()) throw std::runtime_error("cannot write " + text(path));
}

// The prebuilt runtime sits in the SDK, at a path relative to the tool, unless the variable
// names another directory.
inline fs::path runtimePath(const char* variable, const char* data) {
    if (!env(variable).empty()) return file(env(variable));
    const char* base = SDL_GetBasePath();
    return (file(base ? base : "") / data).lexically_normal();
}
inline std::string runtimeVersion(const fs::path& runtime) {
    try {
        return Json::parse(read(runtime / "runtime.json")).at("castrel").get<std::string>();
    } catch (const std::exception&) {
        return {};
    }
}

// A PNG named by rook.json must stay inside the project. Returns an empty path if it does not.
inline fs::path projectIcon(const Json& project, const std::string& name) {
    const auto root = fs::weakly_canonical(file(project.at("root").get<std::string>()));
    const auto icon = fs::weakly_canonical(root / file(name));
    const auto inside = icon.lexically_relative(root);
    if (inside.empty() || *inside.begin() == ".." || !fs::is_regular_file(icon) ||
        !read(icon).starts_with("\x89PNG\r\n\x1a\n"))
        return {};
    return icon;
}

// Relative names of every asset, with forward slashes. Symlinks are skipped.
inline std::set<std::string> assetNames(const fs::path& from) {
    std::set<std::string> names;
    if (!fs::is_directory(from)) return names;
    for (fs::recursive_directory_iterator it(from), end; it != end; ++it) {
        if (it->is_symlink())
            it.disable_recursion_pending();
        else if (it->is_regular_file())
            names.insert(text(it->path().lexically_relative(from).generic_u8string()));
    }
    return names;
}
// A packaged game gets compiled shaders, so an invalid shader fails the build.
// Shaders carry what they import. The modules only stay for games that read them as text.
inline std::string shaderArtifact(const fs::path& path, const std::string& name) {
    const auto source = read(path);
    // The names of imports start where the name of the shader starts.
    auto root = path;
    for ([[maybe_unused]] const auto& part : fs::path(name))
        root = root.parent_path();
    const auto import = [&](const std::string& file) { return read(root / file); };
    if (!rksl::isArtifact(source) && rksl::isModule(source)) {
        rksl::checkModule(source, name, import);
        return source;
    }
    return rksl::artifact(rksl::load(source, name, import));
}
inline bool isShader(const fs::path& path) {
    return path.extension() == ".rksl";
}
} // namespace castrel::tools
