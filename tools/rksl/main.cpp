#include "../../src/rksl/rksl.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>

namespace fs = std::filesystem;
namespace rksl = castrel::rksl;

namespace {
constexpr auto usage = R"(Usage: rkslc FILE.rksl [options]
       rkslc test FILE.rksl...
       rkslc cost FILE.rksl [--option NAME=VALUE]... [--max-samples N]
       rkslc stack FILE.rksl... [--emit PROFILE STAGE]
       rkslc bind FILE.rksl... [--assets DIR] -o FILE.rook [--check]

Checks a Rook shader or module. Without other options it only reports errors.

  -o FILE           Write an artifact with the interface and the GLSL of every profile.
                    A file that is already current stays untouched.
  --reflect         Print the interface.
  --emit PROFILE STAGE
                    Print GLSL. PROFILE is glsl330 or gles300, STAGE is vertex, fragment, depth or compute.
  --library NAME    Print a module that comes with RKSL: noise, color, sdf or easing.
  --version         Print the version.

test runs the test blocks on the CPU, without a graphics driver.

cost counts the samples and arithmetic operations of each stage.
  --option NAME=VALUE
                    Count another variant than the default one.
  --max-samples N   Fail when the fragment stage reads more pixels.

stack checks that shaders work together in this order, and prints the passes they need.

bind writes a Rook module with a class for every shader, so that the compiler
checks the names and types of uniforms and options.
  --assets DIR      The asset directory that the paths in the module start from.
  --check           Fail when the module is not current instead of writing it.
)";

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(file), {}};
    if (!file.is_open() || file.bad()) throw std::runtime_error("cannot read " + path.generic_string());
    return text;
}
std::string import(const std::string& path) {
    return read(path);
}
// Keeps the time of a file that is already current.
void write(const std::string& path, const std::string& text) {
    if (fs::exists(path) && read(path) == text) return;
    std::ofstream file(path, std::ios::binary);
    if (!(file << text).flush()) throw std::runtime_error("cannot write " + path);
}
std::string shown(const rksl::Uniform& u) {
    return rksl::name(u.type) + (u.count ? "[" + std::to_string(u.count) + "]" : std::string());
}
void values(const std::vector<double>& list) {
    for (size_t i = 0; i < list.size(); ++i)
        std::cout << (i ? ", " : " = ") << list[i];
}
void reflect(const rksl::Shader& shader) {
    std::cout << rksl::name(shader.kind) << " shader " << shader.name << '\n';
    if (shader.texture) std::cout << "  reads the engine texture\n";
    for (const auto& u : shader.uniforms) {
        std::cout << "  uniform " << u.name << ": " << shown(u);
        values(u.value);
        if (!u.vertex && !u.fragment) std::cout << " (unused)";
        std::cout << '\n';
    }
    for (const auto& o : shader.options) {
        std::cout << "  option " << o.name << ": " << rksl::name(o.type) << " = " << o.value;
        if (o.type == rksl::Type::Int) std::cout << " in " << o.low << ".." << o.high + 1;
        std::cout << '\n';
    }
    for (const auto& i : shader.instances) {
        std::cout << "  instance " << i.name << ": " << rksl::name(i.type);
        values(i.value);
        std::cout << '\n';
    }
    for (const auto& b : shader.buffers)
        std::cout << "  buffer " << (b.mutates ? "mut " : "") << b.name << ": " << b.layout << '\n';
    for (const auto& v : shader.varyings)
        std::cout << "  varying " << v.name << ": " << rksl::name(v.type) << '\n';
}

int number(const std::string& text, const std::string& what) {
    size_t used = 0;
    int result = 0;
    try {
        result = std::stoi(text, &used);
    } catch (const std::exception&) {
    }
    if (text.empty() || used != text.size()) throw std::runtime_error(what + " needs a whole number");
    return result;
}

int test(const std::vector<std::string>& files) {
    if (files.empty()) throw std::runtime_error("test needs a file");
    size_t passed = 0, failed = 0;
    for (const auto& file : files)
        for (const auto& result : rksl::test(read(file), file, import)) {
            if (result.error.empty()) {
                ++passed;
                continue;
            }
            ++failed;
            std::cout << result.file << ':' << result.line << ':' << result.column << ": " << result.error
                      << " in \"" << result.name << "\"\n";
        }
    std::cout << passed << " passed, " << failed << " failed\n";
    return failed ? 1 : 0;
}

int cost(const std::vector<std::string>& args) {
    std::string input;
    std::optional<int> limit;
    std::vector<std::pair<std::string, std::string>> chosen;
    for (size_t i = 0; i < args.size(); ++i) {
        const auto& arg = args[i];
        if ((arg == "--option" || arg == "--max-samples") && i + 1 == args.size())
            throw std::runtime_error(arg + " needs a value");
        if (arg == "--option") {
            const auto& text = args[++i];
            const auto at = text.find('=');
            if (at == std::string::npos) throw std::runtime_error("write --option NAME=VALUE");
            chosen.emplace_back(text.substr(0, at), text.substr(at + 1));
        } else if (arg == "--max-samples")
            limit = number(args[++i], arg);
        else if (arg.starts_with('-') || !input.empty())
            throw std::runtime_error("unexpected argument '" + arg + "'");
        else
            input = arg;
    }
    if (input.empty()) throw std::runtime_error("cost needs a file");
    const auto shader = rksl::load(read(input), input, import);
    rksl::Options options;
    for (const auto& [name, text] : chosen) {
        const auto* option = shader.option(name);
        if (!option) throw std::runtime_error(input + " has no option '" + name + "'");
        const int value = text == "true" ? 1 : text == "false" ? 0 : number(text, "'" + name + "'");
        if (value < option->low || value > option->high)
            throw std::runtime_error("the option '" + name + "' goes from " + std::to_string(option->low) +
                                     " to " + std::to_string(option->high));
        options[name] = value;
    }
    const auto result = rksl::cost(shader, options);
    auto line = [](const char* stage, const rksl::Cost& c) {
        std::cout << stage << ": " << c.samples << " samples, " << c.operations << " operations"
                  << (c.open ? " or more, because a loop has no fixed limit" : "") << '\n';
    };
    if (shader.vertexStage) line("vertex", result.vertex);
    line("fragment", result.fragment);
    if (limit && (result.fragment.samples > *limit || result.fragment.open))
        throw std::runtime_error(input + " can read more than " + std::to_string(*limit) + " samples");
    return 0;
}

// The words of a name, joined the way Rook writes them.
std::string camel(const std::string& name, bool upper) {
    std::string result;
    for (char c : name) {
        if (c == '_') {
            upper = true;
            continue;
        }
        result += upper && c >= 'a' && c <= 'z' ? char(c - 32) : c;
        upper = false;
    }
    return result;
}
void bindClass(const rksl::Shader& shader, const std::string& path, std::string& out) {
    using rksl::Type;
    const auto type = camel(shader.name, true);
    std::map<std::string, std::string> used;
    auto method = [&](const std::string& name, const std::string& params, const std::string& body) {
        const auto [it, added] = used.emplace(name.substr(0, name.find('(')), name);
        if (!added) throw std::runtime_error(path + ": two names become " + it->first + "() in Rook");
        out += "    fn " + name + "(" + params + ") { " + body + " }\n";
    };
    auto numbers = [&](const std::string& name, Type t, const std::string& call) {
        static constexpr const char* letters[] = {"x", "y", "z", "w"};
        const int size = rksl::components(t);
        if (size == 1) return method("set" + camel(name, true), "value: Float",
                                     "this.shader." + call + "Float(\"" + name + "\", value)");
        std::string params, list;
        for (int i = 0; i < size; ++i) {
            params += std::string(i ? ", " : "") + letters[i] + ": Float";
            list += std::string(", ") + letters[i];
        }
        method("set" + camel(name, true), params,
               "this.shader." + call + "Vec" + std::to_string(size) + "(\"" + name + "\"" + list + ")");
    };
    out += "\n// " + path + "\nclass " + type + " {\n    var shader: shaders.Shader\n\n";
    for (const auto& u : shader.uniforms) {
        const auto setter = "set" + camel(u.name, true);
        const auto quoted = "(\"" + u.name + "\", ";
        if (u.count) {
            method(setter, "values: [Float]", "this.shader.setArray" + quoted + "values)");
            continue;
        }
        switch (u.type) {
        case Type::Bool: method(setter, "value: Bool", "this.shader.setBool" + quoted + "value)"); break;
        case Type::Int: method(setter, "value: Int", "this.shader.setInt" + quoted + "value)"); break;
        case Type::Mat2:
        case Type::Mat3:
        case Type::Mat4:
            method(setter, "values: [Float]", "this.shader.setMatrix" + quoted + "values)");
            break;
        case Type::Sampler2D:
            method(setter, "image: Int, smooth: Bool = false",
                   "this.shader.setTexture" + quoted + "image, smooth)");
            break;
        case Type::Channel:
        case Type::Channel2:
        case Type::Channel3:
            method(setter, "image: Int, channels: String, smooth: Bool = false",
                   "this.shader.setChannel" + quoted + "image, channels, smooth)");
            break;
        case Type::Target:
            method(setter, "image: Int", "this.shader.setImage" + quoted + "image)");
            break;
        case Type::SamplerCube:
            method(setter, "images: [Int], smooth: Bool = true",
                   "this.shader.setCube" + quoted + "images, smooth)");
            break;
        case Type::Vec3:
        case Type::Vec4:
            method(setter + "Color", "rgb: Int, alpha: Float = 1",
                   "this.shader.setColor" + quoted + "rgb, alpha)");
            [[fallthrough]];
        default: numbers(u.name, u.type, "set");
        }
    }
    for (const auto& b : shader.buffers)
        method("set" + camel(b.name, true), "buffer: shaders.Buffer",
               "this.shader.setBuffer(\"" + b.name + "\", buffer)");
    for (const auto& o : shader.options) {
        const bool flag = o.type == Type::Bool;
        method("set" + camel(o.name, true), flag ? "value: Bool" : "value: Int",
               std::string("this.shader.set") + (flag ? "Bool" : "Int") + "(\"" + o.name + "\", value)");
    }
    if (shader.kind == rksl::Kind::Sprite)
        for (const auto& i : shader.instances)
            numbers(i.name, i.type, "setInstance");
    if (shader.kind == rksl::Kind::Sprite) method("use", "", "this.shader.use()");
    if (shader.kind == rksl::Kind::Screen)
        out += "    fn apply() -> Bool { return this.shader.apply() }\n";
    if (!shader.element.empty()) {
        out += "    fn createBuffer(count: Int) -> shaders.Buffer { return "
               "this.shader.createBuffer(count) }\n";
        method("run", "buffer: shaders.Buffer", "this.shader.run(buffer)");
    }
    if (shader.group[0])
        method("dispatch", "width: Int, height: Int = 1, depth: Int = 1",
               "this.shader.dispatch(width, height, depth)");
    if (shader.kind == rksl::Kind::Sprite && shader.many)
        method("drawMany",
               "image: Int, count: Int, width: Float, height: Float, rgb: Int = 0xffffff, alpha: "
               "Float = 1",
               "this.shader.drawMany(image, count, width, height, rgb, alpha)");
    out += "    fn copy() -> " + type + " { return " + type + "(this.shader.copy()) }\n";
    out += "    fn dispose() { this.shader.dispose() }\n}\n";
    out += "fn load" + type + "() -> " + type + " { return " + type + "(shaders.load(\"" + path + "\")) }\n";
}
const std::string& code(const rksl::Shader& shader, const std::string& profile, const std::string& stage) {
    if (profile != "glsl330" && profile != "gles300")
        throw std::runtime_error("unknown profile '" + profile + "'");
    const auto& all = profile == "glsl330" ? shader.glsl330 : shader.gles300;
    if (stage != "vertex" && stage != "fragment" && stage != "depth" && stage != "compute")
        throw std::runtime_error("unknown stage '" + stage + "'");
    const auto& text = stage == "vertex"     ? all.vertex
                       : stage == "fragment" ? all.fragment
                       : stage == "depth"    ? all.depth
                                             : all.compute;
    if (text.empty()) throw std::runtime_error("this shader has no " + stage + " stage");
    return text;
}
int stack(const std::vector<std::string>& args) {
    std::vector<rksl::Shader> shaders;
    std::string profile, stage;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--emit" && i + 2 < args.size()) {
            profile = args[++i];
            stage = args[++i];
        } else if (args[i].starts_with('-'))
            throw std::runtime_error("unexpected argument '" + args[i] + "'");
        else
            shaders.push_back(rksl::load(read(args[i]), args[i], import));
    }
    std::vector<rksl::Layer> layers;
    for (const auto& shader : shaders)
        layers.push_back({&shader});
    int pass = 0;
    for (const auto& shader : rksl::stack(layers))
        if (profile.empty()) std::cout << "pass " << ++pass << ": " << shader.name << '\n';
        else std::cout << code(shader, profile, stage);
    return 0;
}
int bind(const std::vector<std::string>& args) {
    std::vector<std::string> inputs;
    std::string output, assets;
    bool check = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const auto& arg = args[i];
        if ((arg == "-o" || arg == "--assets") && i + 1 == args.size())
            throw std::runtime_error(arg + " needs a value");
        if (arg == "-o") output = args[++i];
        else if (arg == "--assets") assets = args[++i];
        else if (arg == "--check") check = true;
        else if (arg.starts_with('-')) throw std::runtime_error("unexpected argument '" + arg + "'");
        else inputs.push_back(arg);
    }
    if (inputs.empty() || output.empty()) throw std::runtime_error("bind needs shaders and -o FILE.rook");
    std::string text = "// Made by rkslc bind. Change the shaders and run it again instead of editing this.\n"
                       "import game.shader as shaders\n";
    std::map<std::string, std::string> classes;
    for (const auto& input : inputs) {
        const auto source = read(input);
        if (rksl::isModule(source)) continue;
        const auto shader = rksl::load(source, input, import);
        const auto path = assets.empty() ? fs::path(input).lexically_normal()
                                         : fs::absolute(input).lexically_normal().lexically_relative(
                                               fs::absolute(assets).lexically_normal());
        if (path.empty() || *path.begin() == "..")
            throw std::runtime_error(input + " is outside " + assets);
        if (const auto [it, added] = classes.emplace(camel(shader.name, true), input); !added)
            throw std::runtime_error(input + " and " + it->second + " have the same shader name");
        bindClass(shader, path.generic_string(), text);
    }
    if (check) {
        if (fs::exists(output) && read(output) == text) return 0;
        throw std::runtime_error(output + " is not current. Run rkslc bind again");
    }
    write(output, text);
    return 0;
}

int run(const std::vector<std::string>& args) {
    if (!args.empty()) {
        const std::vector<std::string> rest(args.begin() + 1, args.end());
        if (args[0] == "test") return test(rest);
        if (args[0] == "cost") return cost(rest);
        if (args[0] == "stack") return stack(rest);
        if (args[0] == "bind") return bind(rest);
    }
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
        if (arg == "--library") {
            const auto name = value();
            const auto text = rksl::library(name);
            if (text.empty()) throw std::runtime_error("RKSL has no module '" + name + "'");
            std::cout << text;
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
    if (!rksl::isArtifact(source) && rksl::isModule(source)) {
        rksl::checkModule(source, input, import);
        if (!output.empty() || interface || !profile.empty())
            throw std::runtime_error(input + " is a module, which has no output of its own");
        return 0;
    }
    const auto shader = rksl::load(source, input, import);
    if (!output.empty()) write(output, rksl::artifact(shader));
    if (interface) reflect(shader);
    if (!profile.empty()) std::cout << code(shader, profile, stage);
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
