#include "../graphics/shaders.hpp"
#include "syntax.hpp"
#include <algorithm>
#include <charconv>
#include <set>

namespace castrel::rksl {
namespace {
const char* glsl(Type type) {
    static constexpr const char* names[] = {"void", "bool", "int",  "float", "vec2",     "vec3",
                                            "vec4", "mat2", "mat3", "mat4",  "sampler2D"};
    return type <= Type::Sampler2D ? names[size_t(type)] : name(type);
}
std::string number(double value) {
    char text[64];
    const auto end = std::to_chars(text, text + sizeof(text), float(value)).ptr;
    std::string result(text, end);
    if (result.find_first_of(".e") == std::string::npos) result += ".0";
    return result;
}

class Emitter {
    const Module& module;
    std::string out;
    int indent = 0;

    void line(const std::string& text) { out += std::string(size_t(indent) * 4, ' ') + text + '\n'; }
    static std::string variable(int id, const std::string& text) {
        return "l" + std::to_string(id) + "_" + text;
    }
    const char* image() const {
        const auto kind = module.info.kind;
        return kind == Kind::Sprite ? "atlas" : kind == Kind::Surface ? "baseMap" : "source";
    }
    std::string list(const Expr& e) {
        std::string result;
        for (const auto& arg : e.args)
            result += (result.empty() ? "" : ", ") + expr(*arg);
        return result;
    }
    std::string call(const Expr& e) {
        const auto& n = e.text;
        if (e.ref == Expr::Function) return "fn_" + n + "(" + list(e) + ")";
        if (e.ref == Expr::Construct) return std::string(glsl(e.type)) + "(" + list(e) + ")";
        if (n == "sample") return "texture(" + list(e) + ")";
        if (n == "textureSize") return "vec2(textureSize(" + list(e) + ", 0))";
        if (n == "select")
            return "(" + expr(*e.args[0]) + " ? " + expr(*e.args[1]) + " : " + expr(*e.args[2]) + ")";
        if (n == "saturate") return "clamp(" + list(e) + ", 0.0, 1.0)";
        // GLSL lets each driver decide how round() treats halves.
        if (n == "round") return "floor(" + list(e) + " + 0.5)";
        static constexpr std::pair<std::string_view, const char*> renamed[] = {
            {"inverseSqrt", "inversesqrt"}, {"atan2", "atan"}, {"ddx", "dFdx"}, {"ddy", "dFdy"}};
        for (auto [from, to] : renamed)
            if (n == from) return to + ("(" + list(e) + ")");
        return n + "(" + list(e) + ")";
    }
    std::string expr(const Expr& e) {
        switch (e.kind) {
        case Expr::Int:
            return std::to_string(int64_t(e.number));
        case Expr::Float:
            return number(e.number);
        case Expr::Bool:
            return e.text;
        case Expr::Name:
            if (e.ref == Expr::Local) return variable(e.id, e.text);
            if (e.ref == Expr::EngineTexture) return image();
            if (e.ref == Expr::Varying) return "vary_" + e.text;
            return (e.ref == Expr::Constant ? "const_" : "u_") + e.text;
        case Expr::Field:
            return expr(*e.args[0]) + "." + e.text;
        case Expr::Index: {
            // An index outside the value would be undefined.
            const auto& index = *e.args[1];
            const auto owner = e.args[0]->type;
            const int last = (e.type == Type::Float ? components(owner) : components(e.type)) - 1;
            const auto at = index.kind == Expr::Int
                                ? expr(index)
                                : "clamp(" + expr(index) + ", 0, " + std::to_string(last) + ")";
            return expr(*e.args[0]) + "[" + at + "]";
        }
        case Expr::Call:
            return call(e);
        case Expr::Unary:
            return "(" + e.text + expr(*e.args[0]) + ")";
        case Expr::Binary: {
            const auto left = expr(*e.args[0]), right = expr(*e.args[1]);
            // GLSL leaves the result undefined for negative numbers.
            if (e.text == "%") return "castrelRemainder(" + left + ", " + right + ")";
            return "(" + left + " " + e.text + " " + right + ")";
        }
        }
        return {};
    }
    void block(const Block& body) {
        ++indent;
        for (const auto& s : body)
            statement(s);
        --indent;
    }
    void statement(const Stmt& s) {
        switch (s.kind) {
        case Stmt::Declare:
            return line(std::string(glsl(*s.declared)) + " " + variable(s.id, s.text) + " = " +
                        expr(*s.value) + ";");
        case Stmt::Assign:
            return line(expr(*s.target) + " " + s.text + " " + expr(*s.value) + ";");
        case Stmt::Evaluate:
            return line(expr(*s.value) + ";");
        case Stmt::If:
            line("if (" + expr(*s.value) + ") {");
            block(s.body);
            if (!s.other.empty()) {
                line("} else {");
                block(s.other);
            }
            return line("}");
        case Stmt::While:
            line("while (" + expr(*s.value) + ") {");
            block(s.body);
            return line("}");
        case Stmt::For: {
            const auto name = variable(s.id, s.text), last = "end" + std::to_string(s.id);
            line("for (int " + name + " = " + expr(*s.value) + ", " + last + " = " + expr(*s.end) +
                 "; " + name + " < " + last + "; ++" + name + ") {");
            block(s.body);
            return line("}");
        }
        case Stmt::Return:
            return line(s.value ? "return " + expr(*s.value) + ";" : "return;");
        case Stmt::Break:
            return line("break;");
        case Stmt::Continue:
            return line("continue;");
        case Stmt::Discard:
            return line("discard;");
        case Stmt::Scope:
            line("{");
            block(s.body);
            return line("}");
        }
    }
    std::string signature(const Function& f) const {
        std::string params;
        for (size_t i = 0; i < f.params.size(); ++i)
            params += (i ? ", " : "") + std::string(glsl(f.params[i].type)) + " " +
                      variable(int(i), f.params[i].name);
        return std::string(glsl(f.result)) + " fn_" + f.name + "(" + params + ")";
    }
    // GLSL needs a function before its callers.
    void function(int id, std::set<int>& done) {
        if (!done.insert(id).second) return;
        const auto& f = module.functions[size_t(id)];
        for (int target : f.calls)
            function(target, done);
        line(signature(f) + " {");
        block(f.body);
        line("}");
    }
    void structure(Type type) {
        line(std::string("struct ") + name(type) + " {");
        for (const auto& field : fields(type))
            line(std::string("    ") + glsl(field.type) + " " + field.name + ";");
        line("};");
    }

  public:
    explicit Emitter(const Module& m) : module(m) {}
    std::string stage(bool vertex) {
        const auto& info = module.info;
        if (info.kind == Kind::Surface) structure(Type::Surface);
        const auto& main = module.functions[size_t(vertex ? module.vertex : module.fragment)];
        structure(main.params[0].type);
        for (const auto& uniform : info.uniforms)
            if (vertex ? uniform.vertex : uniform.fragment)
                line(std::string("uniform ") + glsl(uniform.type) + " u_" + uniform.name + ";");
        for (const auto& varying : info.varyings)
            line(std::string(vertex ? "out " : "in ") + glsl(varying.type) + " vary_" + varying.name + ";");
        line("int castrelRemainder(int a, int b) { return a - a / b * b; }");
        for (const auto& g : module.globals)
            if (g.kind == Global::Constant)
                line(std::string("const ") + glsl(g.type) + " const_" + g.name + " = " + expr(*g.value) + ";");
        std::set<int> done;
        function(vertex ? module.vertex : module.fragment, done);
        return std::move(out);
    }
    std::string clearVaryings() const {
        std::string result;
        for (const auto& varying : module.info.varyings)
            result += "vary_" + varying.name + " = " + glsl(varying.type) + "(0.0); ";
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
#ifdef CASTREL_VERTEX_STAGE
    CASTREL_VARYINGS
    place = fn_main(SpriteVertex(place, texcoord, color));
#endif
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
void main() { result = fn_main(SpriteInput(texcoord, color, place)); }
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
    result = vec4(fn_main(ScreenInput(uv, uv * canvasSize)).rgb, 1.0);
}
)glsl";
} // namespace

std::string symbol(const std::string& uniform) {
    return "u_" + uniform;
}

void emit(Module& module) {
    auto& info = module.info;
    const bool surface = info.kind == Kind::Surface, sprite = info.kind == Kind::Sprite;
    const auto fragment = Emitter(module).stage(false);
    std::string vertex, vertexDefines;
    if (info.vertexStage) {
        vertex = Emitter(module).stage(true);
        vertexDefines = "#define CASTREL_VERTEX_STAGE\n#define CASTREL_VARYINGS " +
                        Emitter(module).clearVaryings() + "\n";
    }
    std::string defines = surface ? "#define CASTREL_FRAGMENT_STAGE\n" : "";
    if (surface && module.functions[size_t(module.fragment)].result == Type::Vec4)
        defines += "#define CASTREL_PIXEL_STAGE\n";
    for (auto profile : {Profile::GLSL330, Profile::GLSLES300}) {
        const std::string header =
            profile == Profile::GLSL330
                ? "#version 330 core\n"
                : "#version 300 es\nprecision highp float;\nprecision highp int;\n"
                  "precision highp sampler2D;\nprecision highp sampler2DShadow;\n";
        auto& out = profile == Profile::GLSL330 ? info.glsl330 : info.gles300;
        if (sprite) {
            out.vertex = header + vertexDefines + spriteVertexInputs + vertex + spriteVertexMain;
            out.fragment = header + spriteFragmentInputs + fragment + spriteFragmentMain;
        } else if (surface) {
            out.vertex = header + vertexDefines + shader::surfaceVertexInputs + vertex +
                         shader::surfaceVertexMain;
            out.fragment = header + defines + shader::surfaceFragmentInputs + fragment +
                           shader::surfaceFragmentMain;
            out.depth = info.cutout ? header + "#define CASTREL_DEPTH_STAGE\n" + defines +
                                          shader::surfaceFragmentInputs + fragment +
                                          shader::surfaceFragmentMain
                                    : header + shader::surfaceDepth;
        } else {
            out.vertex = header + shader::screenVertex;
            out.fragment = header + screenFragmentInputs + fragment + screenFragmentMain;
        }
    }
}
} // namespace castrel::rksl
