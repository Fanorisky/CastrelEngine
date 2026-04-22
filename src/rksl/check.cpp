#include "syntax.hpp"
#include <algorithm>
#include <array>
#include <map>
#include <set>

namespace castrel::rksl {
namespace {
struct TypeInfo {
    Type type;
    const char* name;
    int size;
};
constexpr TypeInfo types[] = {
    {Type::Void, "Void", 0},
    {Type::Bool, "Bool", 1},
    {Type::Int, "Int", 1},
    {Type::Float, "Float", 1},
    {Type::Vec2, "Vec2", 2},
    {Type::Vec3, "Vec3", 3},
    {Type::Vec4, "Vec4", 4},
    {Type::Mat2, "Mat2", 4},
    {Type::Mat3, "Mat3", 9},
    {Type::Mat4, "Mat4", 16},
    {Type::Sampler2D, "Sampler2D", 0},
    {Type::SpriteVertex, "SpriteVertex", 0},
    {Type::SpriteInput, "SpriteInput", 0},
    {Type::SurfaceVertex, "SurfaceVertex", 0},
    {Type::SurfaceInput, "SurfaceInput", 0},
    {Type::ScreenInput, "ScreenInput", 0},
    {Type::Surface, "Surface", 0},
};
bool isVector(Type t) {
    return t == Type::Vec2 || t == Type::Vec3 || t == Type::Vec4;
}
bool isMatrix(Type t) {
    return t == Type::Mat2 || t == Type::Mat3 || t == Type::Mat4;
}
bool isFloating(Type t) {
    return t == Type::Float || isVector(t);
}
int width(Type t) {
    return isMatrix(t) ? (t == Type::Mat2 ? 2 : t == Type::Mat3 ? 3 : 4) : components(t);
}
Type vectorOf(int size) {
    return size == 1 ? Type::Float : size == 2 ? Type::Vec2 : size == 3 ? Type::Vec3 : Type::Vec4;
}
bool stageInput(Type t) {
    return t >= Type::SpriteVertex && t <= Type::ScreenInput;
}

struct Variable {
    int id;
    Type type;
    bool mutates;
};

class Checker {
    Module& module;
    std::map<std::string, Global*> globals;
    std::map<std::string, int> functions;
    std::vector<std::map<std::string, Variable>> scopes;
    Function* current = nullptr;
    int locals = 0, loops = 0;

    [[noreturn]] void error(Loc at, const std::string& message) const {
        fail(module.file, at, message);
    }
    void fragmentOnly(Loc at, const std::string& reason) {
        if (current && !current->fragmentOnly) {
            current->fragmentOnly = at;
            current->fragmentReason = reason;
        }
    }
    static bool literal(const Expr& e) {
        return e.kind == Expr::Int || (e.kind == Expr::Unary && e.text == "-" && literal(*e.args[0]));
    }
    // An integer literal takes the Float type where one is needed.
    static bool adapt(Expr& e, Type wanted) {
        if (e.type == wanted) return true;
        if (wanted != Type::Float || e.type != Type::Int || !literal(e)) return false;
        for (auto* p = &e; p; p = p->args.empty() ? nullptr : p->args[0].get()) {
            p->type = Type::Float;
            if (p->kind == Expr::Int) p->kind = Expr::Float;
        }
        return true;
    }
    void need(Expr& e, Type wanted, const std::string& what) {
        if (adapt(e, wanted)) return;
        std::string message = what + " needs " + name(wanted) + ", not " + name(e.type);
        if (wanted == Type::Float && e.type == Type::Int) message += ". Convert it with float()";
        if (wanted == Type::Int && e.type == Type::Float) message += ". Convert it with int()";
        error(e.loc, message);
    }
    const Variable* local(const std::string& text) const {
        for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope)
            if (auto it = scope->find(text); it != scope->end()) return &it->second;
        return nullptr;
    }
    int declare(const std::string& text, Type type, bool mutates, Loc at) {
        if (scopes.back().contains(text)) error(at, "'" + text + "' already exists in this scope");
        scopes.back().emplace(text, Variable{locals, type, mutates});
        return locals++;
    }

    Type nameType(Expr& e) {
        if (const auto* found = local(e.text)) {
            e.ref = Expr::Local;
            e.id = found->id;
            return found->type;
        }
        const auto it = globals.find(e.text);
        if (it == globals.end()) {
            if (functions.contains(e.text)) error(e.loc, "call the function '" + e.text + "' with ()");
            error(e.loc, "unknown name '" + e.text + "'");
        }
        auto& global = *it->second;
        if (global.kind == Global::Constant) {
            if (global.type == Type::Void) error(e.loc, "declare the constant '" + e.text + "' first");
            e.ref = Expr::Constant;
        } else if (!current) {
            error(e.loc, "a constant cannot read '" + e.text + "'");
        } else if (global.kind == Global::Varying) {
            e.ref = Expr::Varying;
            fragmentOnly(e.loc, "reading a varying");
        } else if (e.text == "texture") {
            e.ref = Expr::EngineTexture;
            current->texture = true;
        } else {
            e.ref = Expr::Uniform;
            current->uniforms.push_back(int(&global - module.globals.data()));
        }
        return global.type;
    }
    Type fieldType(const Expr& e, Type owner) const {
        if (isVector(owner)) {
            static constexpr std::string_view sets[] = {"xyzw", "rgba"};
            for (auto set : sets) {
                bool matches = !e.text.empty() && e.text.size() <= 4;
                for (char c : e.text) {
                    const auto at = set.find(c);
                    matches &= at != std::string_view::npos;
                    if (matches && int(at) >= width(owner))
                        error(e.loc, std::string(name(owner)) + " has no component '" + c + "'");
                }
                if (matches) return vectorOf(int(e.text.size()));
            }
            error(e.loc, "select components with xyzw or rgba, not '" + e.text + "'");
        }
        for (const auto& field : fields(owner))
            if (e.text == field.name) return field.type;
        error(e.loc, std::string(name(owner)) + " has no field '" + e.text + "'");
    }
    Type construct(Expr& e, Type type) {
        e.ref = Expr::Construct;
        if (type == Type::Int || type == Type::Float) {
            if (e.args.size() != 1) error(e.loc, e.text + "() takes one value");
            const auto from = visit(*e.args[0]);
            if (from != Type::Int && from != Type::Float && from != Type::Bool)
                error(e.args[0]->loc, "cannot convert " + std::string(name(from)) + " to " + name(type));
            return type;
        }
        if (!isVector(type) && !isMatrix(type))
            error(e.loc, std::string(name(type)) + " cannot be created here");
        int count = 0;
        for (auto& arg : e.args) {
            const auto part = visit(*arg);
            if (isMatrix(type) && isMatrix(part)) {
                if (e.args.size() == 1 && width(part) >= width(type)) return type;
                error(arg->loc, "cannot build " + std::string(name(type)) + " from " + name(part));
            }
            if (!isVector(part)) need(*arg, Type::Float, name(type));
            if (isMatrix(type) && isVector(part) && width(part) != width(type))
                error(arg->loc, std::string(name(type)) + " takes columns of type " +
                                    name(vectorOf(width(type))));
            count += components(arg->type);
        }
        // One number fills a vector, or the diagonal of a matrix.
        if (count != components(type) && !(e.args.size() == 1 && count == 1))
            error(e.loc, std::string(name(type)) + " needs " + std::to_string(components(type)) +
                             " components, not " + std::to_string(count));
        return type;
    }
    Type builtin(Expr& e) {
        e.ref = Expr::Builtin;
        const auto& n = e.text;
        auto count = [&](size_t wanted) {
            if (e.args.size() != wanted)
                error(e.loc, n + "() takes " + std::to_string(wanted) +
                                 (wanted == 1 ? " argument" : " arguments"));
        };
        auto is = [&](std::initializer_list<const char*> names) {
            return std::ranges::any_of(names, [&](const char* text) { return n == text; });
        };
        auto wrong = [&](Expr& arg) {
            error(arg.loc, n + "() does not accept " + name(arg.type));
        };
        const bool screen = is({"ddx", "ddy", "fwidth"});
        if (is({"sample", "textureSize"})) {
            count(n == "sample" ? 2 : 1);
            if (visit(*e.args[0]) != Type::Sampler2D) wrong(*e.args[0]);
            if (n == "textureSize") return Type::Vec2;
            visit(*e.args[1]);
            need(*e.args[1], Type::Vec2, "sample()");
            return Type::Vec4;
        }
        if (is({"transpose", "inverse", "determinant"})) {
            count(1);
            const auto type = visit(*e.args[0]);
            if (!isMatrix(type)) wrong(*e.args[0]);
            return n == "determinant" ? Type::Float : type;
        }
        for (auto& arg : e.args)
            visit(*arg);
        if (n == "select") {
            count(3);
            need(*e.args[0], Type::Bool, "the condition of select()");
            if (!adapt(*e.args[1], e.args[2]->type)) need(*e.args[2], e.args[1]->type, "select()");
            const auto type = e.args[1]->type;
            if (!components(type)) wrong(*e.args[1]);
            return type;
        }
        if (screen) fragmentOnly(e.loc, n + "()");
        if (screen || is({"sin", "cos", "tan", "asin", "acos", "atan", "exp", "exp2", "log", "log2",
                          "sqrt", "inverseSqrt", "floor", "ceil", "round", "trunc", "fract",
                          "saturate", "abs", "sign"})) {
            count(1);
            if (is({"abs", "sign"}) && e.args[0]->type == Type::Int) return Type::Int;
            if (!isVector(e.args[0]->type)) need(*e.args[0], Type::Float, n + "()");
            return e.args[0]->type;
        }
        if (is({"length", "normalize"})) {
            count(1);
            if (!isVector(e.args[0]->type)) wrong(*e.args[0]);
            return n == "length" ? Type::Float : e.args[0]->type;
        }
        if (is({"dot", "distance", "reflect", "cross", "refract"})) {
            count(n == "refract" ? 3 : 2);
            const auto type = e.args[0]->type;
            if (n == "cross" ? type != Type::Vec3 : !isVector(type)) wrong(*e.args[0]);
            need(*e.args[1], type, n + "()");
            if (n == "refract") need(*e.args[2], Type::Float, "refract()");
            return n == "dot" || n == "distance" ? Type::Float : type;
        }
        // The remaining functions work on equal types. A few also take one number for all components.
        struct Shape {
            const char* name;
            size_t count, wide;     // The argument that decides the type.
            unsigned scalar, ints; // Arguments that may be a single Float, and Int support.
        };
        static constexpr Shape shapes[] = {
            {"min", 2, 0, 0b010, 1},   {"max", 2, 0, 0b010, 1},  {"clamp", 3, 0, 0b110, 1},
            {"mod", 2, 0, 0b010, 0},   {"pow", 2, 0, 0, 0},      {"atan2", 2, 0, 0, 0},
            {"step", 2, 1, 0b001, 0},  {"mix", 3, 0, 0b100, 0},  {"smoothstep", 3, 2, 0b011, 0},
        };
        for (const auto& shape : shapes) {
            if (n != shape.name) continue;
            count(shape.count);
            auto type = e.args[shape.wide]->type;
            if (type == Type::Int) {
                const bool whole = std::ranges::all_of(
                    e.args, [](const auto& arg) { return arg->type == Type::Int; });
                if (!whole || !shape.ints) type = Type::Float;
            }
            if (!isFloating(type) && type != Type::Int) wrong(*e.args[shape.wide]);
            // GLSL only takes numbers for a whole group of arguments, such as both limits of clamp().
            const bool scalars =
                shape.scalar && isVector(type) &&
                std::ranges::all_of(std::array{0u, 1u, 2u}, [&](unsigned i) {
                    return i >= e.args.size() || !(shape.scalar >> i & 1) || !isVector(e.args[i]->type);
                });
            for (size_t i = 0; i < e.args.size(); ++i)
                need(*e.args[i], scalars && (shape.scalar >> i & 1) ? Type::Float : type, n + "()");
            return type;
        }
        error(e.loc, "unknown function '" + n + "'");
    }
    Type call(Expr& e) {
        if (e.text == "float") return construct(e, Type::Float);
        if (e.text == "int") return construct(e, Type::Int);
        if (const auto type = typeNamed(e.text)) return construct(e, *type);
        const auto found = functions.find(e.text);
        if (found == functions.end()) return builtin(e);
        if (!current) error(e.loc, "a constant cannot call '" + e.text + "'");
        const auto& target = module.functions[size_t(found->second)];
        if (target.stage != Function::Helper) error(e.loc, "a stage function cannot be called");
        e.ref = Expr::Function;
        e.id = found->second;
        current->calls.push_back(e.id);
        if (e.args.size() != target.params.size())
            error(e.loc, e.text + "() takes " + std::to_string(target.params.size()) + " arguments");
        for (size_t i = 0; i < e.args.size(); ++i) {
            visit(*e.args[i]);
            need(*e.args[i], target.params[i].type, "'" + target.params[i].name + "'");
        }
        return target.result;
    }
    Type arithmetic(const std::string& op, Expr& left, Expr& right, Loc at) {
        if (left.type == Type::Int && right.type != Type::Int) adapt(left, Type::Float);
        if (right.type == Type::Int && left.type != Type::Int) adapt(right, Type::Float);
        const auto a = left.type, b = right.type;
        if (a == Type::Int && b == Type::Int) return a;
        if (op == "%") {
            if (isFloating(a)) error(at, "'%' works on Int. Use mod() for Float values");
        } else {
            if (a == b && (isFloating(a) || (isMatrix(a) && op != "/"))) return a;
            if (op == "*" && isMatrix(a) && b == vectorOf(width(a))) return b;
            if (op == "*" && isMatrix(b) && a == vectorOf(width(b))) return a;
            if (b == Type::Float && isVector(a)) return a;
            if (a == Type::Float && isVector(b)) return b;
            if (b == Type::Float && isMatrix(a) && (op == "*" || op == "/")) return a;
            if (a == Type::Float && isMatrix(b) && op == "*") return b;
        }
        std::string message = std::string("cannot use '") + op + "' with " + name(a) + " and " + name(b);
        if ((a == Type::Int && isFloating(b)) || (b == Type::Int && isFloating(a)))
            message += ". Convert the Int with float()";
        error(at, message);
    }
    Type binary(Expr& e) {
        auto &left = *e.args[0], &right = *e.args[1];
        visit(left);
        visit(right);
        const auto& op = e.text;
        if (op == "&&" || op == "||") {
            need(left, Type::Bool, "'" + op + "'");
            need(right, Type::Bool, "'" + op + "'");
            return Type::Bool;
        }
        if (op.size() == 2 || op == "<" || op == ">") {
            if (!adapt(left, right.type)) need(right, left.type, "'" + op + "'");
            const bool ordered = op != "==" && op != "!=";
            const auto t = left.type;
            if (ordered ? t != Type::Int && t != Type::Float : !components(t) || isMatrix(t))
                error(e.loc, "cannot compare " + std::string(name(t)) + " with '" + op + "'");
            return Type::Bool;
        }
        return arithmetic(op, left, right, e.loc);
    }
    Type visit(Expr& e) {
        switch (e.kind) {
        case Expr::Int:
            return e.type = Type::Int;
        case Expr::Float:
            return e.type = Type::Float;
        case Expr::Bool:
            return e.type = Type::Bool;
        case Expr::Name:
            return e.type = nameType(e);
        case Expr::Field:
            return e.type = fieldType(e, visit(*e.args[0]));
        case Expr::Index: {
            const auto owner = visit(*e.args[0]);
            if (!isVector(owner) && !isMatrix(owner))
                error(e.loc, "cannot index " + std::string(name(owner)));
            visit(*e.args[1]);
            need(*e.args[1], Type::Int, "an index");
            if (literal(*e.args[1]) &&
                (e.args[1]->kind == Expr::Unary || e.args[1]->number >= width(owner)))
                error(e.args[1]->loc, "the index is outside " + std::string(name(owner)));
            return e.type = isMatrix(owner) ? vectorOf(width(owner)) : Type::Float;
        }
        case Expr::Call:
            return e.type = call(e);
        case Expr::Unary: {
            const auto type = visit(*e.args[0]);
            if (e.text == "!") need(*e.args[0], Type::Bool, "'!'");
            else if (!isFloating(type) && !isMatrix(type) && type != Type::Int)
                error(e.loc, "cannot negate " + std::string(name(type)));
            return e.type = type;
        }
        case Expr::Binary:
            return e.type = binary(e);
        }
        return Type::Void;
    }

    void requireTarget(Expr& e) {
        const Expr* root = &e;
        bool alpha = false;
        for (; root->kind == Expr::Field || root->kind == Expr::Index; root = root->args[0].get()) {
            if (root->kind != Expr::Field) continue;
            const auto owner = root->args[0]->type;
            alpha |= owner == Type::Surface && root->text == "alpha";
            if (isVector(owner) &&
                std::set<char>(root->text.begin(), root->text.end()).size() != root->text.size())
                error(root->loc, "cannot assign a component twice");
            if (stageInput(owner)) error(root->loc, "stage input is read-only");
        }
        if (root->kind != Expr::Name) error(root->loc, "cannot assign to this expression");
        if (const auto* found = local(root->text)) {
            if (!found->mutates)
                error(root->loc, "'" + root->text + "' cannot change. Declare it with var");
            if (alpha) module.info.cutout = true;
            return;
        }
        const auto it = globals.find(root->text);
        if (it != globals.end() && it->second->kind == Global::Varying) {
            if (current->stage != Function::Vertex)
                error(root->loc, "only the vertex stage function can write a varying");
            return;
        }
        error(root->loc, "'" + root->text + "' cannot change");
    }
    void targetType(Expr& e) {
        // The vertex stage may set a varying or one of its components, but not read it.
        auto& root = e.kind == Expr::Field ? *e.args[0] : e;
        const auto it = globals.find(root.text);
        if (root.kind == Expr::Name && !local(root.text) && it != globals.end() &&
            it->second->kind == Global::Varying) {
            root.ref = Expr::Varying;
            root.type = it->second->type;
            if (&root != &e) e.type = fieldType(e, root.type);
        } else
            visit(e);
    }
    // Returns whether the statements always return or discard.
    bool visit(Block& body) {
        scopes.emplace_back();
        bool ends = false;
        for (auto& s : body)
            ends |= visit(s);
        scopes.pop_back();
        return ends;
    }
    bool visit(Stmt& s) {
        switch (s.kind) {
        case Stmt::Declare: {
            auto type = visit(*s.value);
            if (s.declared) need(*s.value, type = *s.declared, "'" + s.text + "'");
            if (!components(type) && type != Type::Surface)
                error(s.loc, "a variable cannot hold " + std::string(name(type)));
            s.declared = type;
            s.id = declare(s.text, type, s.mutates, s.loc);
            return false;
        }
        case Stmt::Assign: {
            targetType(*s.target);
            requireTarget(*s.target);
            visit(*s.value);
            if (s.text == "=") {
                need(*s.value, s.target->type, "the assignment");
                return false;
            }
            const auto type = arithmetic(s.text.substr(0, 1), *s.target, *s.value, s.loc);
            if (type != s.target->type)
                error(s.loc, std::string(name(s.target->type)) + " cannot hold the result of type " +
                                 name(type));
            return false;
        }
        case Stmt::Evaluate:
            visit(*s.value);
            if (s.value->kind != Expr::Call) error(s.loc, "this expression has no effect");
            return false;
        case Stmt::If: {
            visit(*s.value);
            need(*s.value, Type::Bool, "if");
            const bool first = visit(s.body), second = visit(s.other);
            return first && second;
        }
        case Stmt::While:
            visit(*s.value);
            need(*s.value, Type::Bool, "while");
            ++loops;
            visit(s.body);
            --loops;
            return false;
        case Stmt::For:
            visit(*s.value);
            visit(*s.end);
            need(*s.value, Type::Int, "the start of a range");
            need(*s.end, Type::Int, "the end of a range");
            scopes.emplace_back();
            s.id = declare(s.text, Type::Int, false, s.loc);
            ++loops;
            visit(s.body);
            --loops;
            scopes.pop_back();
            return false;
        case Stmt::Return:
            if (current->result == Type::Void) {
                if (s.value) error(s.value->loc, "'" + current->name + "' returns no value");
            } else {
                if (!s.value)
                    error(s.loc, "return a value of type " + std::string(name(current->result)));
                visit(*s.value);
                need(*s.value, current->result, "'" + current->name + "'");
            }
            return true;
        case Stmt::Break:
        case Stmt::Continue:
            if (!loops) error(s.loc, "this statement needs a loop");
            return false;
        case Stmt::Discard:
            fragmentOnly(s.loc, "discard");
            return true;
        case Stmt::Scope:
            return visit(s.body);
        }
        return false;
    }

    void constant(const Expr& e, std::vector<double>& out) {
        if (e.kind == Expr::Int || e.kind == Expr::Float) {
            out.push_back(e.number);
        } else if (e.kind == Expr::Bool) {
            out.push_back(e.text == "true");
        } else if (e.kind == Expr::Unary && e.text == "-") {
            const auto start = out.size();
            constant(*e.args[0], out);
            for (auto i = start; i < out.size(); ++i)
                out[i] = -out[i];
        } else if (e.kind == Expr::Call && e.ref == Expr::Construct &&
                   (isVector(e.type) || isMatrix(e.type))) {
            const auto start = out.size();
            for (const auto& arg : e.args)
                constant(*arg, out);
            const size_t size = size_t(components(e.type));
            if (out.size() - start != 1 || size == 1) return;
            const double value = out.back();
            out.pop_back();
            for (size_t i = 0; i < size; ++i)
                out.push_back(isVector(e.type) || i % size_t(width(e.type) + 1) == 0 ? value : 0);
        } else
            error(e.loc, "a uniform default uses literals and constructors only");
    }
    void declareGlobals() {
        std::set<std::string> names;
        for (auto& g : module.globals) {
            if (!names.insert(g.name).second) error(g.loc, "'" + g.name + "' already exists");
            if (typeNamed(g.name)) error(g.loc, "'" + g.name + "' is a type");
            if (g.value) visit(*g.value);
            if (g.declared) {
                g.type = *g.declared;
                if (g.value && g.type == Type::Sampler2D) error(g.value->loc, "a sampler has no default");
                if (g.value) need(*g.value, g.type, "'" + g.name + "'");
            } else
                g.type = g.value->type;
            if (g.name == "texture" && (g.kind != Global::Uniform || g.type != Type::Sampler2D))
                error(g.loc, "'texture' is reserved for the Sampler2D that the engine binds");
            if (!components(g.type) && !(g.type == Type::Sampler2D && g.kind == Global::Uniform))
                error(g.loc, "'" + g.name + "' cannot have type " + name(g.type));
            if (g.kind == Global::Varying) {
                if (!isFloating(g.type)) error(g.loc, "a varying is a Float or a vector");
                module.info.varyings.push_back({g.name, g.type});
                if (module.info.varyings.size() > 8) error(g.loc, "a shader has up to 8 varyings");
            }
            globals.emplace(g.name, &g);
        }
    }
    void declareFunctions() {
        for (size_t i = 0; i < module.functions.size(); ++i) {
            auto& f = module.functions[i];
            if (f.stage != Function::Helper) {
                auto& slot = f.stage == Function::Vertex ? module.vertex : module.fragment;
                const std::string stage = f.stage == Function::Vertex ? "vertex" : "fragment";
                if (slot >= 0) error(f.loc, "a shader has one " + stage + " stage");
                if (f.name != "main") error(f.loc, "name the " + stage + " stage function main");
                slot = int(i);
                continue;
            }
            if (f.name == "main") error(f.loc, "write vertex fn main or fragment fn main");
            if (globals.contains(f.name) || typeNamed(f.name) || f.name == "float" || f.name == "int" ||
                !functions.emplace(f.name, int(i)).second)
                error(f.loc, "'" + f.name + "' already exists");
        }
        if (module.fragment < 0) error(module.loc, "the shader needs a fragment fn main");
    }
    void stages() {
        const auto& fragment = module.functions[size_t(module.fragment)];
        const auto input = fragment.params.size() == 1 ? fragment.params[0].type : Type::Void;
        auto& info = module.info;
        if (input == Type::SpriteInput) info.kind = Kind::Sprite;
        else if (input == Type::SurfaceInput) info.kind = Kind::Surface;
        else if (input == Type::ScreenInput) info.kind = Kind::Screen;
        else
            error(fragment.loc,
                  "the fragment stage takes one SpriteInput, SurfaceInput, or ScreenInput");
        if (fragment.result != Type::Vec4 &&
            !(info.kind == Kind::Surface && fragment.result == Type::Surface))
            error(fragment.loc, info.kind == Kind::Surface ? "the fragment stage returns Vec4 or Surface"
                                                           : "the fragment stage returns Vec4");
        if (info.kind == Kind::Surface && fragment.result == Type::Vec4) info.cutout = true;
        if (module.vertex < 0) {
            if (!info.varyings.empty())
                error(varying(info.varyings[0].name), "a varying needs a vertex stage that sets it");
        } else {
            const auto& vertex = module.functions[size_t(module.vertex)];
            if (info.kind == Kind::Screen) error(vertex.loc, "a screen shader has no vertex stage");
            const bool sprite = info.kind == Kind::Sprite;
            const auto wanted = sprite ? Type::SpriteVertex : Type::SurfaceVertex;
            const auto result = sprite ? Type::Vec2 : Type::Vec3;
            if (vertex.params.size() != 1 || vertex.params[0].type != wanted)
                error(vertex.loc, std::string("the vertex stage takes one ") + name(wanted) +
                                      " to match " + name(input));
            if (vertex.result != result)
                error(vertex.loc, std::string("the vertex stage returns the position as ") + name(result));
            info.vertexStage = true;
        }
        for (const auto& f : module.functions) {
            if (f.stage != Function::Helper) continue;
            auto test = [&](Type type, Loc at) {
                if (type == Type::Sampler2D)
                    error(at, "a function cannot take a sampler. Use the uniform directly");
                const bool sprite = type == Type::SpriteInput || type == Type::SpriteVertex;
                const bool surface = type == Type::SurfaceInput || type == Type::SurfaceVertex ||
                                     type == Type::Surface;
                if ((sprite && info.kind != Kind::Sprite) || (surface && info.kind != Kind::Surface) ||
                    (type == Type::ScreenInput && info.kind != Kind::Screen))
                    error(at, std::string(name(type)) + " does not belong to a " + name(info.kind) +
                                  " shader");
            };
            for (const auto& param : f.params) {
                test(param.type, param.loc);
                if (param.type == Type::Void) error(param.loc, "a parameter cannot be Void");
            }
            test(f.result, f.loc);
            if (stageInput(f.result)) error(f.loc, "a function cannot return stage input");
        }
    }
    Loc varying(const std::string& text) const { return globals.at(text)->loc; }

    // Visits every function that a stage can reach, and reports cycles.
    void reach(int id, bool vertex, std::vector<int>& path, std::set<int>& seen) {
        auto& f = module.functions[size_t(id)];
        if (std::ranges::find(path, id) != path.end())
            error(f.loc, "'" + f.name + "' calls itself, which shaders do not support");
        if (!seen.insert(id).second) return;
        if (vertex && f.fragmentOnly)
            error(*f.fragmentOnly, f.fragmentReason + " only works in the fragment stage");
        path.push_back(id);
        for (int target : f.calls)
            reach(target, vertex, path, seen);
        path.pop_back();
        module.info.texture |= f.texture;
        if (!vertex && f.fragmentReason == "discard") module.info.cutout = true;
        for (int index : f.uniforms)
            for (auto& uniform : module.info.uniforms)
                if (uniform.name == module.globals[size_t(index)].name)
                    (vertex ? uniform.vertex : uniform.fragment) = true;
    }

  public:
    explicit Checker(Module& m) : module(m) {}
    void run() {
        declareGlobals();
        declareFunctions();
        stages();
        int samplers = 0;
        for (const auto& g : module.globals) {
            if (g.kind != Global::Uniform || g.name == "texture") continue;
            Uniform uniform{g.name, g.type, {}};
            uniform.line = g.loc.line;
            if (g.type == Type::Sampler2D) {
                if (++samplers > maxSamplers)
                    error(g.loc, "a shader has up to " + std::to_string(maxSamplers) + " samplers");
            } else if (g.value) {
                constant(*g.value, uniform.value);
            } else {
                uniform.value.assign(size_t(components(g.type)), 0);
                if (isMatrix(g.type))
                    for (int i = 0; i < width(g.type); ++i)
                        uniform.value[size_t(i * (width(g.type) + 1))] = 1;
            }
            module.info.uniforms.push_back(std::move(uniform));
            if (module.info.uniforms.size() > 64) error(g.loc, "a shader has up to 64 uniforms");
        }
        for (auto& f : module.functions) {
            current = &f;
            locals = 0;
            scopes.assign(1, {});
            for (const auto& param : f.params)
                declare(param.name, param.type, false, param.loc);
            // The body shares the scope of its parameters.
            bool ends = false;
            for (auto& s : f.body)
                ends |= visit(s);
            if (f.result != Type::Void && !ends)
                error(f.loc, "'" + f.name + "' does not return a value on every path");
        }
        current = nullptr;
        std::vector<int> path;
        std::set<int> all, vertex, fragment;
        for (int i = 0; i < int(module.functions.size()); ++i)
            reach(i, false, path, all);
        module.info.texture = false;
        module.info.cutout &= module.info.kind == Kind::Surface;
        for (auto& uniform : module.info.uniforms)
            uniform.fragment = false;
        const bool alpha = module.info.cutout;
        if (module.vertex >= 0) reach(module.vertex, true, path, vertex);
        module.info.cutout = alpha;
        reach(module.fragment, false, path, fragment);
    }
};
} // namespace

const char* name(Type type) {
    return types[size_t(type)].name;
}
const char* name(Kind kind) {
    return kind == Kind::Sprite ? "sprite" : kind == Kind::Surface ? "surface" : "screen";
}
int components(Type type) {
    return types[size_t(type)].size;
}
std::optional<Type> typeNamed(std::string_view text) {
    for (const auto& type : types)
        if (text == type.name) return type.type;
    return {};
}
std::vector<FieldInfo> fields(Type type) {
    switch (type) {
    case Type::SpriteVertex:
        return {{"position", Type::Vec2}, {"uv", Type::Vec2}, {"color", Type::Vec4}};
    case Type::SpriteInput:
        return {{"uv", Type::Vec2}, {"color", Type::Vec4}, {"position", Type::Vec2}};
    case Type::SurfaceVertex:
        return {{"position", Type::Vec3},
                {"normal", Type::Vec3},
                {"uv", Type::Vec2},
                {"local", Type::Vec3}};
    case Type::SurfaceInput:
        return {{"position", Type::Vec3},
                {"normal", Type::Vec3},
                {"uv", Type::Vec2},
                {"eye", Type::Vec3},
                {"surface", Type::Surface}};
    case Type::ScreenInput:
        return {{"uv", Type::Vec2}, {"position", Type::Vec2}};
    case Type::Surface:
        return {{"color", Type::Vec3},     {"alpha", Type::Float},    {"normal", Type::Vec3},
                {"roughness", Type::Float}, {"metallic", Type::Float}, {"emission", Type::Vec3}};
    default:
        return {};
    }
}
void check(Module& module) {
    Checker(module).run();
}
} // namespace castrel::rksl
