#include "../../src/rksl/rksl.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

namespace fs = std::filesystem;
namespace rksl = castrel::rksl;

namespace {
constexpr auto usage = R"(Usage: rkslc FILE.rksl [options]

Checks a Rook shader. Without other options it only reports errors.

  -o FILE           Write an artifact with the interface and the GLSL of every profile.
                    A file that is already current stays untouched.
  --reflect         Print the interface.
  --emit PROFILE STAGE
                    Print GLSL. PROFILE is glsl330 or gles300, STAGE is vertex, fragment or depth.
  --version         Print the version.
)";

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(file), {}};
    if (!file.is_open() || file.bad()) throw std::runtime_error("cannot read " + path.string());
    return text;
}
void reflect(const rksl::Shader& shader) {
    std::cout << rksl::name(shader.kind) << " shader " << shader.name << '\n';
    if (shader.texture) std::cout << "  reads the engine texture\n";
    for (const auto& u : shader.uniforms) {
        std::cout << "  uniform " << u.name << ": " << rksl::name(u.type);
        for (size_t i = 0; i < u.value.size(); ++i)
            std::cout << (i ? ", " : " = ") << u.value[i];
        if (!u.vertex && !u.fragment) std::cout << " (unused)";
        std::cout << '\n';
    }
    for (const auto& v : shader.varyings)
        std::cout << "  varying " << v.name << ": " << rksl::name(v.type) << '\n';
}
int run(const std::vector<std::string>& args) {
    std::string input, output, profile, stage;
    bool interface = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const auto& arg = args[i];
        auto value = [&] {
            if (++i >= args.size()) throw std::runtime_error(arg + " needs a value");
            return args[i];
        };
        if (arg == "-h" || arg == "--help") {
            std::cout << usage;
            return 0;
        }
        if (arg == "--version") {
            std::cout << "rkslc " CASTREL_VERSION " (RKSL " << rksl::version << ")\n";
            return 0;
        }
        if (arg == "-o") output = value();
        else if (arg == "--reflect") interface = true;
        else if (arg == "--emit") {
            profile = value();
            stage = value();
        } else if (arg.starts_with('-') || !input.empty())
            throw std::runtime_error("unexpected argument '" + arg + "'");
        else input = arg;
    }
    if (input.empty()) {
        std::cerr << usage;
        return 2;
    }
    const auto source = read(input);
    if (!output.empty() && fs::is_regular_file(output)) {
        std::error_code ignored;
        if (fs::equivalent(input, output, ignored)) throw std::runtime_error("the output is the input");
    }
    const auto shader = rksl::load(source, input);
    if (!output.empty()) {
        const auto text = rksl::artifact(shader);
        if (!fs::exists(output) || read(output) != text) {
            std::ofstream file(output, std::ios::binary);
            if (!(file << text).flush()) throw std::runtime_error("cannot write " + output);
        }
    }
    if (interface) reflect(shader);
    if (!profile.empty()) {
        if (profile != "glsl330" && profile != "gles300")
            throw std::runtime_error("unknown profile '" + profile + "'");
        const auto& code = profile == "glsl330" ? shader.glsl330 : shader.gles300;
        if (stage != "vertex" && stage != "fragment" && stage != "depth")
            throw std::runtime_error("unknown stage '" + stage + "'");
        const auto& text = stage == "vertex" ? code.vertex : stage == "fragment" ? code.fragment : code.depth;
        if (text.empty()) throw std::runtime_error("only surface shaders have a depth stage");
        std::cout << text;
    }
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        return run({argv + 1, argv + argc});
    } catch (const rksl::Error& e) {
        std::cerr << e.what() << '\n';
    } catch (const std::exception& e) {
        std::cerr << "rkslc: " << e.what() << '\n';
    }
    return 1;
}
