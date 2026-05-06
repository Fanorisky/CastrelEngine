#include "../graphics/shaders.hpp"
#include "ir.hpp"
#include <algorithm>
#include <charconv>
#include <set>
#include <utility>

namespace castrel::rksl::ir {
namespace {
std::string number(double value) {
    char text[64];
    const auto end = std::to_chars(text, text + sizeof(text), float(value)).ptr;
    std::string result(text, end);
    if (result.find_first_of(".e") == std::string::npos) result += ".0";
    return value < 0 ? "(" + result + ")" : result;
}

class Emitter {
    const Program& program;
    std::string out, functions;
    std::set<int> constants;
    int indent = 0;

    std::string glsl(Type type) const {
        static constexpr const char* names[] = {"void", "bool", "int",  "float", "vec2",      "vec3",
                                                "vec4", "mat2", "mat3", "mat4",  "sampler2D", "samplerCube"};
        if (const auto* own = program.compound(type))
            return own->count ? glsl(own->element) + "[" + std::to_string(own->count) + "]"
                              : "S" + std::to_string(int(type) - firstCompound) + "_" + own->name;
        if (isChannel(type)) return "sampler2D";
        return type <= Type::SamplerCube ? names[size_t(type)] : name(type);
    }
    void line(const std::string& text) { out += std::string(size_t(indent) * 4, ' ') + text + '\n'; }
    static std::string variable(int id, const std::string& text) {
        return "l" + std::to_string(id) + "_" + text;
    }
    std::string varying(const rksl::Varying& v) const {
        return (v.shared ? "shared" : "vary" + std::to_string(v.layer)) + "_" + v.name;
    }
    std::string called(int id) const {
        return "f" + std::to_string(id) + "_" + program.functions[size_t(id)].name;
    }
    const char* image() const {
        return program.kind == Kind::Sprite ? "atlas" : program.kind == Kind::Surface ? "baseMap" : "source";
    }
    std::string value(Type type, const double*& at) const {
        const auto* own = program.compound(type);
        if (type == Type::Bool) return *at++ != 0 ? "true" : "false";
        if (type == Type::Float) return number(*at++);
        if (type == Type::Int) {
            const auto n = int64_t(*at++);
            // The smallest Int has no literal of its own.
            if (n == INT32_MIN) return "(-2147483647 - 1)";
            return n < 0 ? "(" + std::to_string(n) + ")" : std::to_string(n);
        }
        std::string parts;
        const int count = !own ? components(type) : own->count ? own->count : int(own->fields.size());
        for (int i = 0; i < count; ++i)
            parts += (i ? ", " : "") +
                     value(!own ? Type::Float : own->count ? own->element : own->fields[size_t(i)].type, at);
        return glsl(type) + "(" + parts + ")";
    }
    std::string list(const Node& e) {
        std::string result;
        for (const auto& arg : e.args)
            result += (result.empty() ? "" : ", ") + expr(*arg);
        return "(" + result + ")";
    }
    std::string builtin(const Node& e) {
        const auto fn = Fn(e.id);
        switch (fn) {
        case Fn::TextureSize: return "vec2(textureSize(" + expr(*e.args[0]) + ", 0))";
        case Fn::Select:
            return "(" + expr(*e.args[0]) + " ? " + expr(*e.args[1]) + " : " + expr(*e.args[2]) + ")";
        case Fn::Saturate: return "clamp(" + expr(*e.args[0]) + ", 0.0, 1.0)";
        // GLSL lets each driver decide how round() treats halves.
        case Fn::Round: return "floor(" + expr(*e.args[0]) + " + 0.5)";
        default: break;
        }
        static constexpr const char* names[] = {
            "texture", "", "transpose", "inverse", "determinant", "", "sin", "cos", "tan", "asin", "acos",
            "atan", "exp", "exp2", "log", "log2", "sqrt", "inversesqrt", "floor", "ceil", "", "trunc",
            "fract", "", "abs", "sign", "dFdx", "dFdy", "fwidth", "length", "normalize", "dot", "distance",
            "reflect", "cross", "refract", "min", "max", "clamp", "mod", "pow", "atan", "step", "mix",
            "smoothstep"};
        static_assert(std::size(names) == size_t(Fn::Assert));
        return names[size_t(fn)] + list(e);
    }
    std::string instance(const Node& e) const {
        const auto& item = program.instances[size_t(e.id)];
        const auto letters = std::string("xyzw").substr(size_t(item.offset), size_t(components(item.type)));
        return "own" + std::to_string(item.slot) + "." + letters;
    }
    std::string expr(const Node& e) {
        switch (e.op) {
        case Op::Literal: {
            const double* at = e.value.data();
            return value(e.type, at);
        }
        case Op::Local: return variable(e.id, e.text);
        case Op::Constant:
            constants.insert(e.id);
            return "const" + std::to_string(e.id);
        case Op::Uniform: return program.uniforms[size_t(e.id)].symbol;
        case Op::Texture: return image();
        case Op::Varying: return varying(program.varyings[size_t(e.id)]);
        case Op::Shared: return "common_" + program.shared[size_t(e.id)].name;
        case Op::Fetch: return "read_" + program.buffers[size_t(e.id)].symbol + list(e);
        case Op::Count: return program.buffers[size_t(e.id)].symbol + "Count";
        case Op::Buffer:
        case Op::Option: return "0";
        case Op::Instance: return instance(e);
        case Op::Engine: {
            static constexpr const char* names[] = {"castrelTime", "castrelDelta", "castrelCanvas",
                                                    "castrelInstance"};
            return names[e.id];
        }
        case Op::Field:
            if (!e.text.empty()) return expr(*e.args[0]) + "." + e.text;
            return expr(*e.args[0]) + "." + (program.compound(e.args[0]->type) ? "m_" : "") +
                   program.fields(e.args[0]->type)[size_t(e.id)].name;
        case Op::Index: {
            // An index outside the value would be undefined.
            const auto& index = *e.args[1];
            const auto owner = e.args[0]->type;
            const auto* own = program.compound(owner);
            const int last = (own ? own->count : width(owner)) - 1;
            const auto at = index.op == Op::Literal
                                ? expr(index)
                                : "clamp(" + expr(index) + ", 0, " + std::to_string(last) + ")";
            return expr(*e.args[0]) + "[" + at + "]";
        }
        case Op::Construct: return glsl(e.type) + list(e);
        case Op::Call: return called(e.id) + list(e);
        case Op::Builtin: return builtin(e);
        case Op::Negate: return "(-" + expr(*e.args[0]) + ")";
        case Op::Not: return "(!" + expr(*e.args[0]) + ")";
        case Op::Binary: {
            const auto left = expr(*e.args[0]), right = expr(*e.args[1]);
            // GLSL leaves the result undefined for negative numbers.
            if (e.text == "%") return "castrelRemainder(" + left + ", " + right + ")";
            return "(" + left + " " + e.text + " " + right + ")";
        }
        }
        return {};
    }
    static std::string word(int at) { return "r" + std::to_string(at / 4) + "." + "xyzw"[at % 4]; }
    // Builds a value from the integers r0, r1 and so on, which hold the bits of its numbers.
    std::string decoded(Type type, int& at) const {
        if (type == Type::Int) return word(at++);
        if (type == Type::Bool) return "(" + word(at++) + " != 0)";
        if (type == Type::Float) return "intBitsToFloat(" + word(at++) + ")";
        const auto* own = program.compound(type);
        const int count = !own ? components(type) : own->count ? own->count : int(own->fields.size());
        std::string parts;
        for (int i = 0; i < count; ++i)
            parts += (i ? ", " : "") +
                     decoded(!own ? Type::Float : own->count ? own->element : own->fields[size_t(i)].type, at);
        return glsl(type) + "(" + parts + ")";
    }
    void encoded(Type type, const std::string& from, std::vector<std::string>& to) const {
        if (type == Type::Int || type == Type::Bool || type == Type::Float) {
            to.push_back((type == Type::Float ? "floatBitsToInt(" : "int(") + from + ")");
        } else if (const auto* own = program.compound(type)) {
            for (int i = 0; i < own->count; ++i)
                encoded(own->element, from + "[" + std::to_string(i) + "]", to);
            for (const auto& field : own->fields)
                encoded(field.type, from + ".m_" + field.name, to);
        } else
            for (int i = 0, n = width(type); i < components(type); ++i)
                encoded(Type::Float,
                        from + (isMatrix(type) ? "[" + std::to_string(i / n) + "]" : "") + "." + "xyzw"[i % n], to);
    }
    void reader(const rksl::Buffer& b) {
        const int vectors = int(b.layout.size() + 3) / 4;
        line("uniform isampler2D " + b.symbol + ";");
        line("uniform int " + b.symbol + "Count;");
        line(glsl(b.element) + " read_" + b.symbol + "(int index) {");
        line("    int at = clamp(index, 0, max(" + b.symbol + "Count - 1, 0)) * " + std::to_string(vectors) + ";");
        for (int i = 0; i < vectors; ++i) {
            const auto at = "(at + " + std::to_string(i) + ")", size = std::to_string(bufferWidth);
            line("    ivec4 r" + std::to_string(i) + " = texelFetch(" + b.symbol + ", ivec2(" + at + " % " + size +
                 ", " + at + " / " + size + "), 0);");
        }
        int at = 0;
        line("    return " + decoded(b.element, at) + ";");
        line("}");
    }
    void block(const Steps& body) {
        ++indent;
        for (const auto& s : body)
            statement(s);
        --indent;
    }
    void statement(const Step& s) {
        switch (s.kind) {
        case Step::Declare:
            return line(glsl(s.type) + " " + variable(s.id, s.text) + " = " + expr(*s.value) + ";");
        case Step::Assign:
            return line(expr(*s.target) + " " + s.text + " " + expr(*s.value) + ";");
        case Step::Evaluate: return line(expr(*s.value) + ";");
        case Step::If:
            line("if (" + expr(*s.value) + ") {");
            block(s.body);
            if (!s.other.empty()) {
                line("} else {");
                block(s.other);
            }
            return line("}");
        case Step::While:
            line("while (" + expr(*s.value) + ") {");
            block(s.body);
            return line("}");
        case Step::For: {
            const auto name = variable(s.id, s.text), last = "end" + std::to_string(s.id);
            line("for (int " + name + " = " + expr(*s.value) + ", " + last + " = " + expr(*s.end) + "; " +
                 name + " < " + last + "; ++" + name + ") {");
            block(s.body);
            return line("}");
        }
        case Step::Return: return line(s.value ? "return " + expr(*s.value) + ";" : "return;");
        case Step::Break: return line("break;");
        case Step::Continue: return line("continue;");
        case Step::Discard: return line("discard;");
        case Step::Scope:
            line("{");
            block(s.body);
            return line("}");
        }
    }
    void calls(const NodePtr& node, std::set<int>& done) {
        if (!node) return;
        if (node->op == Op::Call) function(node->id, done);
        for (const auto& arg : node->args)
            calls(arg, done);
    }
    void calls(const Steps& steps, std::set<int>& done) {
        for (const auto& s : steps) {
            calls(s.target, done);
            calls(s.value, done);
            calls(s.end, done);
            calls(s.body, done);
            calls(s.other, done);
        }
    }
    // GLSL needs a function before its callers.
    void function(int id, std::set<int>& done) {
        if (!done.insert(id).second) return;
        const auto& f = program.functions[size_t(id)];
        calls(f.body, done);
        std::string params;
        for (size_t i = 0; i < f.params.size(); ++i)
            params += (i ? ", " : "") + glsl(f.params[i].type) + " " + variable(int(i), f.params[i].name);
        line(glsl(f.result) + " " + called(id) + "(" + params + ") {");
        block(f.body);
        line("}");
    }
    void structure(Type type) {
        line("struct " + glsl(type) + " {");
        const bool own = program.compound(type);
        for (const auto& field : program.fields(type))
            line("    " + glsl(field.type) + (own ? " m_" : " ") + field.name + ";");
        line("};");
    }
    // Hands the result of each layer to the next one.
    void chain(bool vertex) {
        const auto kind = program.kind;
        const char* from = kind == Kind::Screen    ? "ScreenInput"
                           : kind == Kind::Sprite  ? (vertex ? "SpriteVertex" : "SpriteInput")
                           : vertex ? "SurfaceVertex" : "SurfaceInput";
        const auto& last = program.functions[size_t(program.layers.back().fragment)];
        const auto result = vertex ? (kind == Kind::Sprite ? Type::Vec2 : Type::Vec3) : last.result;
        const std::string part = vertex ? "position" : kind == Kind::Surface ? "surface" : "pixel";
        line(glsl(result) + " fn_main(" + from + " given) {");
        ++indent;
        for (size_t i = 0; i < program.layers.size(); ++i) {
            const int id = vertex ? program.layers[i].vertex : program.layers[i].fragment;
            if (id < 0) continue;
            if (!vertex && i + 1 == program.layers.size()) line("return " + called(id) + "(given);");
            else line("given." + part + " = " + called(id) + "(given);");
        }
        if (vertex) line("return given.position;");
        --indent;
        line("}");
    }

  public:
    explicit Emitter(const Program& p) : program(p) {}
    std::string stage(bool vertex) {
        const auto kind = program.kind;
        std::set<int> done;
        for (const auto& layer : program.layers)
            if (const int id = vertex ? layer.vertex : layer.fragment; id >= 0) function(id, done);
        if (kind != Kind::Kernel) chain(vertex);
        functions = std::exchange(out, {});
        if (kind == Kind::Surface) structure(Type::Surface);
        if (kind != Kind::Kernel)
            structure(kind == Kind::Screen   ? Type::ScreenInput
                      : kind == Kind::Sprite ? (vertex ? Type::SpriteVertex : Type::SpriteInput)
                      : vertex ? Type::SurfaceVertex : Type::SurfaceInput);
        for (size_t i = 0; i < program.types.size(); ++i)
            if (!program.types[i].count) structure(Type(firstCompound + int(i)));
        line("uniform float castrelTime;");
        line("uniform float castrelDelta;");
        line("uniform vec2 castrelCanvas;");
        for (const auto& uniform : program.uniforms)
            if (vertex ? uniform.vertex : uniform.fragment)
                line("uniform " + glsl(uniform.type) + " " + uniform.symbol +
                     (uniform.count ? "[" + std::to_string(uniform.count) + "]" : "") + ";");
        for (const auto& b : program.buffers)
            if (vertex ? b.vertex : b.fragment) reader(b);
        if (!vertex && program.many) line("flat in int castrelInstance;");
        for (size_t i = 0; i < program.varyings.size(); ++i) {
            const auto& v = program.varyings[i];
            if (program.usedVaryings[i])
                line((vertex ? "out " : "in ") + glsl(v.type) + " " + varying(v) + ";");
        }
        if (!vertex)
            for (const auto& s : program.shared) {
                const auto initial =
                    s.value.empty() ? Values(size_t(components(s.type))) : s.value;
                const double* at = initial.data();
                line(glsl(s.type) + " common_" + s.name + " = " + value(s.type, at) + ";");
            }
        if (!vertex)
            for (int i = 0; i < slots(); ++i)
                line("flat in vec4 own" + std::to_string(i) + ";");
        line("int castrelRemainder(int a, int b) { return a - a / b * b; }");
        // Writing one constant can add those that its value names.
        std::map<int, std::string> texts;
        for (bool more = true; std::exchange(more, false);)
            for (int id : std::set(constants))
                if (!texts.contains(id)) {
                    const auto& c = program.constants[size_t(id)];
                    texts[id] = "const " + glsl(c.type) + " const" + std::to_string(id) + " = " +
                                expr(*c.value) + ";";
                    more = true;
                }
        for (const auto& [id, text] : texts)
            line(text);
        return std::move(out) + functions;
    }
    int slots() const {
        int result = 0;
        for (const auto& item : program.instances)
            result = std::max(result, item.slot + 1);
        return result;
    }
    // Copies the instance values for both stages.
    std::pair<std::string, std::string> instances(int location) const {
        std::string declared, set;
        for (int i = 0; i < slots(); ++i) {
            const auto n = std::to_string(i);
            declared += "layout(location=" + std::to_string(location + i) + ") in vec4 own" + n +
                        "In;\nflat out vec4 own" + n + ";\n";
            set += "own" + n + " = own" + n + "In; ";
        }
        if (program.many) {
            declared += "uniform int castrelMany;\nuniform vec2 castrelOrigin;\nuniform vec4 castrelAxes;\n"
                        "flat out int castrelInstance;\n";
            set += "castrelInstance = castrelMany > 0 ? gl_InstanceID : 0; ";
        }
        return {declared, set};
    }
    // Reads an element from attributes, and writes the next one into captured outputs.
    std::string kernel() const {
        const int vectors = int(program.layout(program.element).size() + 3) / 4;
        std::string result, body;
        for (int i = 0; i < vectors; ++i) {
            const auto n = std::to_string(i);
            result += "layout(location=" + n + ") in ivec4 in" + n + ";\nflat out ivec4 out" + n + ";\n";
            body += "    ivec4 r" + n + " = in" + n + ";\n";
        }
        int at = 0;
        const auto type = glsl(program.element);
        body += "    " + type + " next = " + called(program.layers[0].fragment) + "(" +
                decoded(program.element, at) + ", gl_VertexID);\n";
        std::vector<std::string> parts;
        encoded(program.element, "next", parts);
        parts.resize(size_t(vectors) * 4, "0");
        for (size_t i = 0; i < size_t(vectors); ++i)
            body += "    out" + std::to_string(i) + " = ivec4(" + parts[i * 4] + ", " + parts[i * 4 + 1] + ", " +
                    parts[i * 4 + 2] + ", " + parts[i * 4 + 3] + ");\n";
        return result + "void main() {\n" + body + "    gl_Position = vec4(0.0);\n    gl_PointSize = 1.0;\n}\n";
    }
    std::string clearVaryings() const {
        std::string result;
        for (size_t i = 0; i < program.varyings.size(); ++i)
            if (const auto& v = program.varyings[i]; program.usedVaryings[i]) {
                const auto initial = v.value.empty() ? Values(size_t(components(v.type))) : v.value;
                const double* at = initial.data();
                result += varying(v) + " = " + value(v.type, at) + "; ";
            }
        return result;
    }
};

constexpr auto spriteVertexInputs = R"glsl(
layout(location=0) in vec3 position;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 tint;
uniform vec2 scale;
out vec2 texcoord;
out vec4 color;
out vec2 place;
)glsl";
constexpr auto spriteVertexMain = R"glsl(
void main() {
    // Shapes without an image have a negative coordinate.
    texcoord = uv.x < -0.5 ? vec2(0.0) : uv;
    color = tint;
    place = position.xy;
    CASTREL_INSTANCE
#ifdef CASTREL_VERTEX_STAGE
    CASTREL_VARYINGS
    place = fn_main(SpriteVertex(place, texcoord, color));
#endif
    CASTREL_PLACE
    vec2 p = place * scale - 1.0;
    gl_Position = vec4(p.x, -p.y, 0.0, 1.0);
}
)glsl";
constexpr auto spriteFragmentInputs = R"glsl(
in vec2 texcoord;
in vec4 color;
in vec2 place;
uniform sampler2D atlas;
out vec4 result;
)glsl";
constexpr auto spriteFragmentMain = R"glsl(
void main() {
#ifdef CASTREL_PIXEL
    vec4 pixel = texture(atlas, texcoord) * color;
#else
    vec4 pixel = vec4(0.0);
#endif
    result = fn_main(SpriteInput(texcoord, color, place, pixel));
}
)glsl";
constexpr auto screenFragmentInputs = R"glsl(
in vec2 screen;
uniform sampler2D source;
uniform vec2 canvasSize;
out vec4 result;
)glsl";
constexpr auto screenFragmentMain = R"glsl(
void main() {
    vec2 uv = vec2(screen.x, -screen.y) * 0.5 + 0.5;
#ifdef CASTREL_PIXEL
    vec4 pixel = texture(source, uv);
#else
    vec4 pixel = vec4(0.0);
#endif
    result = vec4(fn_main(ScreenInput(uv, uv * canvasSize, pixel)).rgb, 1.0);
}
)glsl";
} // namespace

void emit(const Program& program, Shader& shader) {
    const bool surface = program.kind == Kind::Surface, sprite = program.kind == Kind::Sprite;
    Emitter emitter(program);
    const auto fragment = Emitter(program).stage(false);
    const auto [inputs, copies] = emitter.instances(sprite ? 3 : 11);
    std::string vertex, vertexDefines = "#define CASTREL_INSTANCE " + copies + "\n";
    if (sprite)
        vertexDefines += std::string("#define CASTREL_PLACE ") +
                         (program.many ? "if (castrelMany > 0) place = castrelOrigin + castrelAxes.xy * place.x "
                                         "+ castrelAxes.zw * place.y;"
                                       : "") + "\n";
    if (shader.vertexStage) {
        vertex = Emitter(program).stage(true);
        vertexDefines += "#define CASTREL_VERTEX_STAGE\n#define CASTREL_VARYINGS " +
                         emitter.clearVaryings() + "\n";
    }
    std::string defines = surface ? "#define CASTREL_FRAGMENT_STAGE\n" : "";
    if (surface && program.functions[size_t(program.layers.back().fragment)].result == Type::Vec4)
        defines += "#define CASTREL_PIXEL_STAGE\n";
    if (!surface && program.layers[0].pixel) defines += "#define CASTREL_PIXEL\n";
    for (auto profile : {Profile::GLSL330, Profile::GLSLES300}) {
        const std::string header =
            profile == Profile::GLSL330
                ? "#version 330 core\n"
                : "#version 300 es\nprecision highp float;\nprecision highp int;\n"
                  "precision highp sampler2D;\nprecision highp samplerCube;\n"
                  "precision highp isampler2D;\n"
                  "precision highp sampler2DShadow;\n";
        auto& to = profile == Profile::GLSL330 ? shader.glsl330 : shader.gles300;
        if (program.kind == Kind::Kernel) {
            to.vertex = header + fragment + emitter.kernel();
            to.fragment = header + "out vec4 result;\nvoid main() { result = vec4(0.0); }\n";
        } else if (sprite) {
            to.vertex = header + vertexDefines + spriteVertexInputs + inputs + vertex + spriteVertexMain;
            to.fragment = header + defines + spriteFragmentInputs + fragment + spriteFragmentMain;
        } else if (surface) {
            to.vertex = header + vertexDefines + shader::surfaceVertexInputs + inputs + vertex +
                        shader::surfaceVertexMain;
            to.fragment = header + defines + shader::surfaceFragmentInputs + fragment +
                          shader::surfaceFragmentMain;
            to.depth = shader.cutout ? header + "#define CASTREL_DEPTH_STAGE\n" + defines +
                                           shader::surfaceFragmentInputs + fragment +
                                           shader::surfaceFragmentMain
                                     : header + shader::surfaceDepth;
        } else {
            to.vertex = header + shader::screenVertex;
            to.fragment = header + defines + screenFragmentInputs + fragment + screenFragmentMain;
        }
    }
}
} // namespace castrel::rksl::ir
