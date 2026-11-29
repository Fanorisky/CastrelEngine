#include "syntax.hpp"
#include <algorithm>
#include <array>
#include <set>

namespace castrel::rksl {
namespace {
using ir::Fn;
using ir::Node;
using ir::NodePtr;
using ir::Op;
using ir::Program;
using ir::Step;

struct Local {
    int id;
    Type type;
    bool mutates;
};
struct Symbol {
    enum Kind {
        Constant,
        Uniform,
        Varying,
        Option,
        Instance,
        Shared,
        Buffer,
        Group,
        Function,
        Struct
    };
    Kind kind;
    int id;
};
// What a file declares.
struct Space {
    std::map<std::string, Symbol, std::less<>> names;
    std::map<std::string, const Space*, std::less<>> modules;
    const Module* syntax = nullptr;
};
struct Info {
    // The first use of an operation that only fragment shaders support.
    std::optional<Loc> fragmentOnly{};
    std::string reason{};
    std::vector<int> calls{};
};

struct BuiltinName {
    const char* name;
    Fn fn;
};
constexpr BuiltinName builtins[] = {
    {"sample", Fn::Sample},
    {"textureSize", Fn::TextureSize},
    {"transpose", Fn::Transpose},
    {"inverse", Fn::Inverse},
    {"determinant", Fn::Determinant},
    {"select", Fn::Select},
    {"sin", Fn::Sin},
    {"cos", Fn::Cos},
    {"tan", Fn::Tan},
    {"asin", Fn::Asin},
    {"acos", Fn::Acos},
    {"atan", Fn::Atan},
    {"exp", Fn::Exp},
    {"exp2", Fn::Exp2},
    {"log", Fn::Log},
    {"log2", Fn::Log2},
    {"sqrt", Fn::Sqrt},
    {"inverseSqrt", Fn::InverseSqrt},
    {"floor", Fn::Floor},
    {"ceil", Fn::Ceil},
    {"round", Fn::Round},
    {"trunc", Fn::Trunc},
    {"fract", Fn::Fract},
    {"saturate", Fn::Saturate},
    {"abs", Fn::Abs},
    {"sign", Fn::Sign},
    {"ddx", Fn::Ddx},
    {"ddy", Fn::Ddy},
    {"fwidth", Fn::Fwidth},
    {"length", Fn::Length},
    {"normalize", Fn::Normalize},
    {"dot", Fn::Dot},
    {"distance", Fn::Distance},
    {"reflect", Fn::Reflect},
    {"cross", Fn::Cross},
    {"refract", Fn::Refract},
    {"min", Fn::Min},
    {"max", Fn::Max},
    {"clamp", Fn::Clamp},
    {"mod", Fn::Mod},
    {"pow", Fn::Pow},
    {"atan2", Fn::Atan2},
    {"step", Fn::Step},
    {"mix", Fn::Mix},
    {"smoothstep", Fn::Smoothstep},
    {"atomicAdd", Fn::AtomicAdd},
    {"atomicMin", Fn::AtomicMin},
    {"atomicMax", Fn::AtomicMax},
    {"atomicAnd", Fn::AtomicAnd},
    {"atomicOr", Fn::AtomicOr},
    {"atomicXor", Fn::AtomicXor},
    {"atomicExchange", Fn::AtomicExchange},
    {"store", Fn::Store},
    {"barrier", Fn::Barrier},
};
constexpr BuiltinName testing[] = {
    {"assert", Fn::Assert}, {"near", Fn::Near},         {"image", Fn::Image},
    {"vertex", Fn::Vertex}, {"fragment", Fn::Fragment}, {"discarded", Fn::Discarded},
    {"run", Fn::Run},       {"dispatch", Fn::Dispatch}, {"pixel", Fn::Pixel},
};
bool stageInput(Type t) {
    return (t >= Type::SpriteVertex && t <= Type::ScreenInput) || t == Type::ComputeInput;
}

class Checker {
    Program& program;
    Space* space = nullptr;
    std::vector<std::map<std::string, Local>> scopes;
    std::vector<Info> infos;
    const Function* current = nullptr;
    Info* info = nullptr;
    int locals = 0, loops = 0;

    [[noreturn]] void error(Loc at, const std::string& message) const {
        fail(program.files[size_t(at.file)], at, message);
    }
    std::string name(Type type) const { return program.called(type); }
    int components(Type type) const { return program.size(type); }
    void fragmentOnly(Loc at, const std::string& reason) {
        if (info && !info->fragmentOnly) {
            info->fragmentOnly = at;
            info->reason = reason;
        }
    }
    bool testing_() const { return current && current->stage == Function::Test; }

    static std::shared_ptr<Node> make(Op op, Type type, Loc loc, std::vector<NodePtr> args = {}) {
        return std::make_shared<Node>(Node{op, type, loc, -1, {}, std::move(args)});
    }
    // An integer literal takes the Float type where one is needed.
    bool adapt(NodePtr& e, Type wanted) const {
        if (e->type == wanted) return true;
        if (testing_() && wanted == Type::Target && e->type == Type::Sampler2D) return true;
        // Tests give a channel an image, of which it reads the first components.
        if (testing_() && isChannel(wanted) && e->type == Type::Sampler2D) return true;
        const auto *from = program.compound(e->type), *to = program.compound(wanted);
        if (from && to && e->op == Op::Construct && from->count && from->count == to->count) {
            auto list = std::make_shared<Node>(*e);
            for (auto& arg : list->args)
                if (!adapt(arg, to->element)) return false;
            list->type = wanted;
            e = std::move(list);
            return true;
        }
        if (wanted != Type::Float || e->type != Type::Int || !e->flexible) return false;
        e = ir::literal(Type::Float, e->value, e->loc);
        return true;
    }
    void need(NodePtr& e, Type wanted, const std::string& what) const {
        if (adapt(e, wanted)) return;
        std::string message = what + " needs " + name(wanted) + ", not " + name(e->type);
        if (wanted == Type::Float && e->type == Type::Int) message += ". Convert it with float()";
        if (wanted == Type::Int && e->type == Type::Float) message += ". Convert it with int()";
        error(e->loc, message);
    }
    const Local* local(const std::string& text) const {
        for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope)
            if (auto it = scope->find(text); it != scope->end()) return &it->second;
        return nullptr;
    }
    int declare(const std::string& text, Type type, bool mutates, Loc at) {
        if (scopes.back().contains(text)) error(at, "'" + text + "' already exists in this scope");
        scopes.back().emplace(text, Local{locals, type, mutates});
        return locals++;
    }
    const Space& module(const std::string& text, Loc at) const {
        const auto it = space->modules.find(text);
        if (it == space->modules.end()) error(at, "no module '" + text + "' is imported");
        return *it->second;
    }
    Type compound(ir::Compound wanted) {
        for (size_t i = 0; i < program.types.size(); ++i)
            if (wanted.count && program.types[i].count == wanted.count &&
                program.types[i].element == wanted.element)
                return Type(firstCompound + int(i));
        program.types.push_back(std::move(wanted));
        return Type(firstCompound + int(program.types.size()) - 1);
    }
    Type array(Type element, int count, Loc at) {
        const auto* inner = program.compound(element);
        if ((inner && inner->count) || !components(element))
            error(at, "an array cannot hold " + name(element));
        if (count < 1 || count > 1024) error(at, "an array has 1 to 1024 elements");
        // More than a GPU could pass on, and nesting would grow without a limit.
        if (int64_t(count) * components(element) > 4096) error(at, "the array is too large");
        return compound({{}, count, element});
    }
    Type resolve(const TypeRef& ref) {
        std::optional<Type> found;
        const auto& from = ref.space.empty() ? *space : module(ref.space, ref.loc);
        if (const auto it = from.names.find(ref.text);
            it != from.names.end() && it->second.kind == Symbol::Struct)
            found = Type(it->second.id);
        else if (ref.space.empty())
            found = typeNamed(ref.text);
        if (!found) error(ref.loc, "unknown type '" + ref.text + "'");
        if (!ref.count) return *found;
        auto size = visit(*ref.count);
        need(size, Type::Int, "the length of an array");
        size = ir::fold(program, size);
        if (size->op != Op::Literal) error(size->loc, "the length of an array is a constant");
        return array(*found, int(size->value[0]), ref.loc);
    }

    NodePtr nameNode(const Expr& e) {
        if (const auto* found = local(e.text)) {
            auto node = make(Op::Local, found->type, e.loc);
            node->id = found->id;
            node->text = e.text;
            return node;
        }
        const auto it = space->names.find(e.text);
        if (it == space->names.end()) {
            if (space->modules.contains(e.text))
                error(e.loc, "'" + e.text + "' is a module. Name something in it");
            error(e.loc, "unknown name '" + e.text + "'");
        }
        return symbolNode(it->second, e.text, e.loc);
    }
    NodePtr symbolNode(const Symbol& symbol, const std::string& text, Loc loc) {
        std::shared_ptr<Node> node;
        const auto id = size_t(symbol.id);
        switch (symbol.kind) {
        case Symbol::Constant:
            node = make(Op::Constant, program.constants[id].type, loc);
            break;
        case Symbol::Function:
            error(loc, "call the function '" + text + "' with ()");
        case Symbol::Buffer:
            error(loc, "read an element of '" + text + "' with [], or its length");
        case Symbol::Struct:
            error(loc, "create a '" + text + "' with ()");
        default:
            if (!current) error(loc, "a constant cannot read '" + text + "'");
            if (symbol.kind == Symbol::Varying) {
                node = make(Op::Varying, program.varyings[id].type, loc);
                fragmentOnly(loc, "reading a varying");
            } else if (symbol.kind == Symbol::Shared) {
                node = make(Op::Shared, program.shared[id].type, loc);
                fragmentOnly(loc, "a shared value that is not a varying");
            } else if (symbol.kind == Symbol::Group) {
                if (testing_()) error(loc, "only a running workgroup has '" + text + "'");
                node = make(Op::Group, program.groups[id].type, loc);
            } else if (symbol.kind == Symbol::Option)
                node = make(Op::Option, program.options[id].type, loc);
            else if (symbol.kind == Symbol::Instance)
                node = make(Op::Instance, program.instances[id].type, loc);
            else if (symbol.id < 0)
                node = make(Op::Texture, Type::Sampler2D, loc);
            else {
                const auto& uniform = program.uniforms[id];
                node = make(Op::Uniform,
                            uniform.count ? array(uniform.type, uniform.count, loc) : uniform.type, loc);
            }
        }
        node->id = symbol.id;
        return node;
    }
    NodePtr engine(const Expr& e) const {
        static constexpr std::pair<const char*, Type> values[] = {{"time", Type::Float},
                                                                  {"delta", Type::Float},
                                                                  {"canvas", Type::Vec2},
                                                                  {"instance", Type::Int}};
        for (int i = 0; i < 4; ++i)
            if (e.text == values[i].first) {
                if (!current) error(e.loc, "a constant cannot read 'engine." + e.text + "'");
                if (i == ir::Object && program.kind != Kind::Sprite &&
                    program.kind != Kind::Surface)
                    error(e.loc, "engine.instance belongs to sprite and surface shaders");
                auto node = make(Op::Engine, values[i].second, e.loc);
                node->id = i;
                return node;
            }
        error(e.loc, "engine has time, delta, canvas and instance, not '" + e.text + "'");
    }
    // The buffer that a name stands for, or -1.
    int buffer(const Expr& e) const {
        if (e.kind != Expr::Name || local(e.text)) return -1;
        const auto it = space->names.find(e.text);
        return it != space->names.end() && it->second.kind == Symbol::Buffer ? it->second.id : -1;
    }
    NodePtr field(const Expr& e) {
        const auto& owner = *e.args[0];
        if (const int id = buffer(owner); id >= 0) {
            if (e.text != "length") error(e.loc, "a buffer has a length and elements");
            auto node = make(Op::Count, Type::Int, e.loc);
            node->id = id;
            return node;
        }
        if (owner.kind == Expr::Name && !local(owner.text) && !space->names.contains(owner.text)) {
            if (const auto it = space->modules.find(owner.text); it != space->modules.end()) {
                const auto found = it->second->names.find(e.text);
                if (found == it->second->names.end())
                    error(e.loc, "module '" + owner.text + "' has no '" + e.text + "'");
                return symbolNode(found->second, owner.text + "." + e.text, e.loc);
            }
            if (owner.text == "engine") return engine(e);
        }
        return select(visit(owner), e.text, e.loc);
    }
    NodePtr select(NodePtr from, const std::string& text, Loc loc) const {
        const auto owner = from->type;
        auto node = make(Op::Field, Type::Void, loc, {std::move(from)});
        if (isVector(owner)) {
            static constexpr std::string_view sets[] = {"xyzw", "rgba"};
            for (auto set : sets) {
                bool matches = !text.empty() && text.size() <= 4;
                for (char c : text) {
                    const auto at = set.find(c);
                    matches &= at != std::string_view::npos;
                    if (matches && int(at) >= width(owner))
                        error(loc, name(owner) + " has no component '" + c + "'");
                }
                if (!matches) continue;
                node->type = vectorOf(int(text.size()));
                node->text = text;
                return node;
            }
            error(loc, "select components with xyzw or rgba, not '" + text + "'");
        }
        if (const auto* type = program.compound(owner); type && type->count && text == "length")
            return ir::literal(Type::Int, {double(type->count)}, loc);
        const auto members = program.fields(owner);
        for (size_t i = 0; i < members.size(); ++i)
            if (text == members[i].name) {
                node->type = members[i].type;
                node->id = int(i);
                return node;
            }
        error(loc, name(owner) + " has no field '" + text + "'");
    }
    std::vector<NodePtr> arguments(const Expr& e) {
        std::vector<NodePtr> result;
        for (const auto& arg : e.args)
            result.push_back(visit(*arg));
        return result;
    }
    void count(const Expr& e, size_t wanted) const {
        if (e.args.size() != wanted)
            error(e.loc, e.text + "() takes " + std::to_string(wanted) +
                             (wanted == 1 ? " argument" : " arguments"));
    }
    NodePtr construct(const Expr& e, Type type) {
        const auto* own = program.compound(type);
        const bool input = testing_() && (stageInput(type) || type == Type::Surface);
        if ((own && !own->count) || input) {
            const auto members = program.fields(type);
            count(e, members.size());
            auto args = arguments(e);
            for (size_t i = 0; i < args.size(); ++i)
                need(args[i], members[i].type, "'" + members[i].name + "'");
            return make(Op::Construct, type, e.loc, std::move(args));
        }
        if (type == Type::Int || type == Type::Float) {
            if (e.args.size() != 1) error(e.loc, e.text + "() takes one value");
            auto args = arguments(e);
            const auto from = args[0]->type;
            if (from != Type::Int && from != Type::Float && from != Type::Bool)
                error(args[0]->loc, "cannot convert " + name(from) + " to " + name(type));
            return make(Op::Construct, type, e.loc, std::move(args));
        }
        if (!isVector(type) && !isMatrix(type)) error(e.loc, name(type) + " cannot be created here");
        int total = 0;
        auto args = arguments(e);
        for (auto& arg : args) {
            const auto part = arg->type;
            if (isMatrix(type) && isMatrix(part)) {
                if (args.size() == 1 && width(part) >= width(type))
                    return make(Op::Construct, type, e.loc, std::move(args));
                error(arg->loc, "cannot build " + name(type) + " from " + name(part));
            }
            if (!isVector(part)) need(arg, Type::Float, name(type));
            if (isMatrix(type) && isVector(part) && width(part) != width(type))
                error(arg->loc, name(type) + " takes columns of type " + name(vectorOf(width(type))));
            total += components(arg->type);
        }
        // One number fills a vector, or the diagonal of a matrix.
        if (total != components(type) && !(args.size() == 1 && total == 1))
            error(e.loc, name(type) + " needs " + std::to_string(components(type)) +
                             " components, not " + std::to_string(total));
        return make(Op::Construct, type, e.loc, std::move(args));
    }
    NodePtr list(const Expr& e) {
        if (e.args.empty()) error(e.loc, "an array needs an element");
        auto args = arguments(e);
        auto type = args[0]->type;
        for (const auto& arg : args)
            if (type == Type::Int && arg->type == Type::Float) type = Type::Float;
        for (auto& arg : args)
            need(arg, type, "the array");
        const auto whole = array(type, int(args.size()), e.loc);
        return make(Op::Construct, whole, e.loc, std::move(args));
    }
    NodePtr built(const Expr& e, Fn fn, Type type, std::vector<NodePtr> args) const {
        auto node = make(Op::Builtin, type, e.loc, std::move(args));
        node->id = int(fn);
        return node;
    }
    NodePtr testBuiltin(const Expr& e, Fn fn) {
        auto args = arguments(e);
        const auto& shader = *space->syntax;
        auto stage = [&](Function::Stage wanted, Type input) {
            count(e, 1);
            const bool exists = std::ranges::any_of(
                shader.functions, [&](const Function& f) { return f.stage == wanted; });
            if (!exists) error(e.loc, "there is no " + e.text + " stage");
            need(args[0], input, e.text + "()");
        };
        switch (fn) {
        case Fn::Assert:
            count(e, 1);
            need(args[0], Type::Bool, "assert()");
            return built(e, fn, Type::Void, std::move(args));
        case Fn::Near: {
            if (args.size() == 2) args.push_back(ir::literal(Type::Float, {0.0001}, e.loc));
            else count(e, 3);
            if (args[0]->type == Type::Int && args[1]->type != Type::Int) adapt(args[0], Type::Float);
            need(args[1], args[0]->type, "near()");
            need(args[2], Type::Float, "the tolerance");
            if (!isFloating(args[0]->type) && !isMatrix(args[0]->type) && args[0]->type != Type::Surface)
                error(args[0]->loc, "near() does not accept " + name(args[0]->type));
            return built(e, fn, Type::Bool, std::move(args));
        }
        case Fn::Image: {
            count(e, 3);
            need(args[0], Type::Int, "the width");
            need(args[1], Type::Int, "the height");
            const auto* pixels = program.compound(args[2]->type);
            if (!pixels || pixels->element != Type::Vec4) error(args[2]->loc, "image() needs Vec4 pixels");
            return built(e, fn, Type::Sampler2D, std::move(args));
        }
        case Fn::Vertex:
            stage(Function::Vertex,
                  program.kind == Kind::Sprite ? Type::SpriteVertex : Type::SurfaceVertex);
            return built(e, fn, program.kind == Kind::Sprite ? Type::Vec2 : Type::Vec3, std::move(args));
        case Fn::Dispatch:
            if (!grouped()) error(e.loc, "dispatch() needs a kernel with workgroups");
            if (args.empty() || args.size() > 3)
                error(e.loc, "dispatch() takes one to three sizes");
            for (auto& arg : args)
                need(arg, Type::Int, "dispatch()");
            return built(e, fn, Type::Void, std::move(args));
        case Fn::Pixel:
            count(e, 3);
            if (args[0]->type != Type::Target && args[0]->type != Type::Sampler2D)
                error(args[0]->loc, "pixel() needs an image");
            need(args[1], Type::Int, "pixel()");
            need(args[2], Type::Int, "pixel()");
            return built(e, fn, Type::Vec4, std::move(args));
        case Fn::Run: {
            if (program.kind != Kind::Kernel) error(e.loc, "run() needs a kernel");
            if (grouped()) error(e.loc, "a kernel with workgroups needs dispatch()");
            count(e, 1);
            const auto* list = program.compound(args[0]->type);
            if (!list || !list->count) error(args[0]->loc, "run() needs an array of elements");
            need(args[0], array(program.element, list->count, e.loc), "run()");
            const auto type = args[0]->type;
            return built(e, fn, type, std::move(args));
        }
        case Fn::Fragment:
            stage(Function::Fragment, program.kind == Kind::Sprite    ? Type::SpriteInput
                                      : program.kind == Kind::Surface ? Type::SurfaceInput
                                                                      : Type::ScreenInput);
            return built(e, fn, program.functions[size_t(program.layers[0].fragment)].result,
                         std::move(args));
        default:
            count(e, 0);
            return built(e, fn, Type::Bool, {});
        }
    }
    NodePtr builtin(const Expr& e) {
        const auto& n = e.text;
        if (testing_())
            for (const auto& [text, fn] : testing)
                if (n == text) return testBuiltin(e, fn);
        const auto* found = std::ranges::find_if(builtins, [&](const auto& b) { return n == b.name; });
        if (found == std::end(builtins)) {
            for (const auto& [text, fn] : testing)
                if (n == text) error(e.loc, n + "() only works in a test");
            error(e.loc, "unknown function '" + n + "'");
        }
        const Fn fn = found->fn;
        auto wrong = [&](const NodePtr& arg) {
            error(arg->loc, n + "() does not accept " + name(arg->type));
        };
        if (fn >= Fn::AtomicAdd && fn <= Fn::Barrier) {
            if (!grouped() || testing_() || !current)
                error(e.loc,
                      n + "() needs a kernel with workgroups, such as compute(8, 8) fn main");
            const bool atomic = fn < Fn::Store;
            count(e, atomic ? 2 : fn == Fn::Store ? 4 : 0);
            if (fn == Fn::Barrier && current->stage != Function::Compute)
                error(e.loc, "only the compute stage function can wait at a barrier");
            std::vector<NodePtr> args;
            if (atomic) {
                args = {target(*e.args[0]), visit(*e.args[1])};
                const auto root = ir::rootOf(*args[0]).op;
                if (args[0]->type != Type::Int || (root != Op::Fetch && root != Op::Group))
                    error(args[0]->loc, n + "() needs an Int of a buffer or a workgroup variable");
                need(args[1], Type::Int, n + "()");
            } else {
                args = arguments(e);
                if (fn == Fn::Store) {
                    if (args[0]->type != Type::Target) wrong(args[0]);
                    need(args[1], Type::Int, n + "()");
                    need(args[2], Type::Int, n + "()");
                    need(args[3], Type::Vec4, n + "()");
                }
            }
            return built(e, fn, atomic ? Type::Int : Type::Void, std::move(args));
        }
        if (fn == Fn::Sample || fn == Fn::TextureSize) {
            count(e, fn == Fn::Sample ? 2 : 1);
            auto args = arguments(e);
            if (!isSampler(args[0]->type) &&
                !(fn == Fn::TextureSize && args[0]->type == Type::Target))
                wrong(args[0]);
            if (fn == Fn::TextureSize) return built(e, fn, Type::Vec2, std::move(args));
            need(args[1], args[0]->type == Type::SamplerCube ? Type::Vec3 : Type::Vec2, "sample()");
            const auto from = args[0]->type;
            // Only the fragment stage knows which level of detail fits.
            return built(
                e, fn, isChannel(from) ? vectorOf(1 + int(from) - int(Type::Channel)) : Type::Vec4,
                std::move(args));
        }
        auto args = arguments(e);
        if (fn == Fn::Transpose || fn == Fn::Inverse || fn == Fn::Determinant) {
            count(e, 1);
            const auto type = args[0]->type;
            if (!isMatrix(type)) wrong(args[0]);
            return built(e, fn, fn == Fn::Determinant ? Type::Float : type, std::move(args));
        }
        if (fn == Fn::Select) {
            count(e, 3);
            need(args[0], Type::Bool, "the condition of select()");
            if (!adapt(args[1], args[2]->type)) need(args[2], args[1]->type, "select()");
            const auto type = args[1]->type;
            if (!components(type)) wrong(args[1]);
            return built(e, fn, type, std::move(args));
        }
        const bool screen = fn == Fn::Ddx || fn == Fn::Ddy || fn == Fn::Fwidth;
        if (screen && testing_()) error(e.loc, n + "() does not work in a test");
        if (screen) fragmentOnly(e.loc, n + "()");
        if (fn >= Fn::Sin && fn <= Fn::Fwidth) {
            count(e, 1);
            const auto type = args[0]->type;
            if ((fn == Fn::Abs || fn == Fn::Sign) && type == Type::Int)
                return built(e, fn, Type::Int, std::move(args));
            if (!isVector(type)) need(args[0], Type::Float, n + "()");
            const auto result = args[0]->type;
            return built(e, fn, result, std::move(args));
        }
        if (fn == Fn::Length || fn == Fn::Normalize) {
            count(e, 1);
            const auto type = args[0]->type;
            if (!isVector(type)) wrong(args[0]);
            return built(e, fn, fn == Fn::Length ? Type::Float : type, std::move(args));
        }
        if (fn >= Fn::Dot && fn <= Fn::Refract) {
            count(e, fn == Fn::Refract ? 3 : 2);
            const auto type = args[0]->type;
            if (fn == Fn::Cross ? type != Type::Vec3 : !isVector(type)) wrong(args[0]);
            need(args[1], type, n + "()");
            if (fn == Fn::Refract) need(args[2], Type::Float, "refract()");
            return built(e, fn, fn == Fn::Dot || fn == Fn::Distance ? Type::Float : type, std::move(args));
        }
        // The remaining functions work on equal types. A few also take one number for all components.
        struct Shape {
            Fn fn;
            size_t count, wide;    // The argument that decides the type.
            unsigned scalar, ints; // Arguments that may be a single Float, and Int support.
        };
        static constexpr Shape shapes[] = {
            {Fn::Min, 2, 0, 0b010, 1},  {Fn::Max, 2, 0, 0b010, 1}, {Fn::Clamp, 3, 0, 0b110, 1},
            {Fn::Mod, 2, 0, 0b010, 0},  {Fn::Pow, 2, 0, 0, 0},     {Fn::Atan2, 2, 0, 0, 0},
            {Fn::Step, 2, 1, 0b001, 0}, {Fn::Mix, 3, 0, 0b100, 0}, {Fn::Smoothstep, 3, 2, 0b011, 0},
        };
        const auto& shape = *std::ranges::find(shapes, fn, &Shape::fn);
        count(e, shape.count);
        auto type = args[shape.wide]->type;
        if (type == Type::Int) {
            const bool whole =
                std::ranges::all_of(args, [](const auto& arg) { return arg->type == Type::Int; });
            if (!whole || !shape.ints) type = Type::Float;
        }
        if (!isFloating(type) && type != Type::Int) wrong(args[shape.wide]);
        // GLSL only takes numbers for a whole group of arguments, such as both limits of clamp().
        bool scalars = shape.scalar && isVector(type);
        for (size_t i = 0; i < args.size(); ++i)
            scalars &= !(shape.scalar >> i & 1) || !isVector(args[i]->type);
        for (size_t i = 0; i < args.size(); ++i)
            need(args[i], scalars && (shape.scalar >> i & 1) ? Type::Float : type, n + "()");
        return built(e, fn, type, std::move(args));
    }
    NodePtr call(const Expr& e) {
        const auto& from = e.space.empty() ? *space : module(e.space, e.loc);
        const auto found = from.names.find(e.text);
        const bool known = found != from.names.end();
        if (e.space.empty() && !(known && found->second.kind == Symbol::Struct)) {
            if (e.text == "float") return construct(e, Type::Float);
            if (e.text == "int") return construct(e, Type::Int);
            if (const auto type = typeNamed(e.text)) return construct(e, *type);
        }
        if (known && found->second.kind == Symbol::Struct) return construct(e, Type(found->second.id));
        if (!known || found->second.kind != Symbol::Function) {
            if (e.space.empty()) return builtin(e);
            error(e.loc, "module '" + e.space + "' has no function '" + e.text + "'");
        }
        if (!current) error(e.loc, "a constant cannot call '" + e.text + "'");
        const int id = found->second.id;
        const auto params = program.functions[size_t(id)].params;
        info->calls.push_back(id);
        if (e.args.size() != params.size())
            error(e.loc, e.text + "() takes " + std::to_string(params.size()) + " arguments");
        auto args = arguments(e);
        for (size_t i = 0; i < args.size(); ++i)
            need(args[i], params[i].type, "'" + params[i].name + "'");
        auto node = make(Op::Call, program.functions[size_t(id)].result, e.loc, std::move(args));
        node->id = id;
        return node;
    }
    Type arithmetic(const std::string& op, NodePtr& left, NodePtr& right, Loc at) const {
        if (left->type == Type::Int && right->type != Type::Int) adapt(left, Type::Float);
        if (right->type == Type::Int && left->type != Type::Int) adapt(right, Type::Float);
        const auto a = left->type, b = right->type;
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
        std::string message = "cannot use '" + op + "' with " + name(a) + " and " + name(b);
        if ((a == Type::Int && isFloating(b)) || (b == Type::Int && isFloating(a)))
            message += ". Convert the Int with float()";
        error(at, message);
    }
    NodePtr binary(const Expr& e) {
        auto left = visit(*e.args[0]), right = visit(*e.args[1]);
        const auto& op = e.text;
        auto type = Type::Bool;
        if (op == "&&" || op == "||") {
            need(left, Type::Bool, "'" + op + "'");
            need(right, Type::Bool, "'" + op + "'");
        } else if (op.size() == 2 || op == "<" || op == ">") {
            if (!adapt(left, right->type)) need(right, left->type, "'" + op + "'");
            const bool ordered = op != "==" && op != "!=";
            const auto t = left->type;
            if (ordered ? t != Type::Int && t != Type::Float
                        : !components(t) || isMatrix(t) || int(t) >= firstCompound)
                error(e.loc, "cannot compare " + name(t) + " with '" + op + "'");
        } else
            type = arithmetic(op, left, right, e.loc);
        auto node = make(Op::Binary, type, e.loc, {std::move(left), std::move(right)});
        node->text = op;
        return node;
    }
    NodePtr visit(const Expr& e) {
        switch (e.kind) {
        case Expr::Int: {
            auto node = make(Op::Literal, Type::Int, e.loc);
            node->value = {e.number};
            node->flexible = true;
            return node;
        }
        case Expr::Float:
            return ir::literal(Type::Float, {e.number}, e.loc);
        case Expr::Bool:
            return ir::literal(Type::Bool, {double(e.text == "true")}, e.loc);
        case Expr::Name:
            return nameNode(e);
        case Expr::Field:
            return field(e);
        case Expr::List:
            return list(e);
        case Expr::Index: {
            if (const int id = buffer(*e.args[0]); id >= 0) {
                if (!current) error(e.loc, "a constant cannot read a buffer");
                auto at = visit(*e.args[1]);
                need(at, Type::Int, "an index");
                auto node =
                    make(Op::Fetch, program.buffers[size_t(id)].element, e.loc, {std::move(at)});
                node->id = id;
                return node;
            }
            auto from = visit(*e.args[0]), index = visit(*e.args[1]);
            const auto owner = from->type;
            const auto* own = program.compound(owner);
            const int size = own ? own->count : isVector(owner) || isMatrix(owner) ? width(owner) : 0;
            if (!size) error(e.loc, "cannot index " + name(owner));
            need(index, Type::Int, "an index");
            if (index->op == Op::Literal && (index->value[0] < 0 || index->value[0] >= size))
                error(index->loc, "the index is outside " + name(owner));
            const auto type = own ? own->element : isMatrix(owner) ? vectorOf(width(owner)) : Type::Float;
            return make(Op::Index, type, e.loc, {std::move(from), std::move(index)});
        }
        case Expr::Call:
            return call(e);
        case Expr::Unary: {
            auto value = visit(*e.args[0]);
            if (e.text == "!") {
                need(value, Type::Bool, "'!'");
                return make(Op::Not, Type::Bool, e.loc, {std::move(value)});
            }
            const auto type = value->type;
            if (!isFloating(type) && !isMatrix(type) && type != Type::Int)
                error(e.loc, "cannot negate " + name(type));
            if (value->flexible) {
                auto node = std::make_shared<Node>(*value);
                node->value[0] = -node->value[0];
                node->loc = e.loc;
                return node;
            }
            return make(Op::Negate, type, e.loc, {std::move(value)});
        }
        case Expr::Binary:
            return binary(e);
        }
        return {};
    }

    // The part of the program that an assignment changes.
    NodePtr target(const Expr& e) {
        const Expr* root = &e;
        for (; root->kind == Expr::Field || root->kind == Expr::Index; root = root->args[0].get()) {
        }
        if (root->kind != Expr::Name) error(root->loc, "cannot assign to this expression");
        const auto* found = local(root->text);
        const auto it = space->names.find(root->text);
        const bool global = !found && it != space->names.end();
        const auto kind = global ? it->second.kind : Symbol::Function;
        const auto before = info ? info->fragmentOnly : std::nullopt;
        auto node = visit(e);
        // The vertex stage may set a varying, but not read it.
        if (global && kind == Symbol::Varying && info) info->fragmentOnly = before;
        for (const Node* n = node.get(); n->op == Op::Field || n->op == Op::Index; n = n->args[0].get()) {
            if (n->op != Op::Field) continue;
            if (std::set<char>(n->text.begin(), n->text.end()).size() != n->text.size())
                error(n->loc, "cannot assign a component twice");
            if (stageInput(n->args[0]->type) && !(found && found->mutates))
                error(n->loc, "stage input is read-only");
        }
        if (testing_() && ((global && (kind == Symbol::Uniform || kind == Symbol::Varying ||
                                       kind == Symbol::Option || kind == Symbol::Instance ||
                                       kind == Symbol::Shared)) ||
                           (!found && !global && root->text == "engine")))
            return node;
        if (global && kind == Symbol::Buffer) {
            if (testing_()) error(root->loc, "a test gives the buffer an array");
            if (!grouped()) error(root->loc, "a kernel returns the next value of its own element");
            if (!program.buffers[size_t(it->second.id)].mutates)
                error(root->loc, "'" + root->text + "' cannot change. Declare it with buffer mut");
            return node;
        }
        if (global && kind == Symbol::Group) return node;
        if (found) {
            if (!found->mutates)
                error(root->loc, "'" + root->text + "' cannot change. Declare it with var");
            return node;
        }
        if (global && kind == Symbol::Varying) {
            if (current->stage != Function::Vertex)
                error(root->loc, "only the vertex stage function can write a varying");
            return node;
        }
        if (global && kind == Symbol::Shared) {
            if (current->stage != Function::Fragment)
                error(root->loc, "only the fragment stage function can write a shared value");
            return node;
        }
        error(root->loc, "'" + root->text + "' cannot change");
    }
    // Returns whether the statements always return or discard.
    bool visit(const Block& body, ir::Steps& out, bool scope = true) {
        if (scope) scopes.emplace_back();
        bool ends = false;
        for (const auto& s : body)
            ends |= visit(s, out.emplace_back());
        if (scope) scopes.pop_back();
        return ends;
    }
    bool visit(const Stmt& s, Step& out) {
        out.kind = s.kind;
        out.loc = s.loc;
        out.text = s.text;
        switch (s.kind) {
        case Step::Declare: {
            const auto declared = s.declared ? resolve(*s.declared) : Type::Void;
            if (s.value) out.value = visit(*s.value);
            if (s.declared && s.value) need(out.value, declared, "'" + s.text + "'");
            out.type = s.declared ? declared : out.value->type;
            const bool holds = components(out.type) || out.type == Type::Surface ||
                               (testing_() && stageInput(out.type));
            if (!holds || isSampler(out.type)) error(s.loc, "a variable cannot hold " + name(out.type));
            if (!s.value) {
                if (!components(out.type)) error(s.loc, "'" + s.text + "' needs a value");
                out.value = ir::literal(out.type, std::vector<double>(size_t(components(out.type))), s.loc);
            }
            out.mutates = s.mutates;
            out.id = declare(s.text, out.type, s.mutates, s.loc);
            return false;
        }
        case Step::Assign: {
            if (const int id = buffer(*s.target); id >= 0 && testing_()) {
                out.value = visit(*s.value);
                const auto* list = program.compound(out.value->type);
                if (!list || !list->count || s.text != "=")
                    error(s.loc, "give the buffer an array");
                const auto type = array(program.buffers[size_t(id)].element, list->count, s.loc);
                need(out.value, type, "'" + s.target->text + "'");
                auto whole = make(Op::Buffer, type, s.loc);
                whole->id = id;
                out.target = std::move(whole);
                return false;
            }
            out.target = target(*s.target);
            out.value = visit(*s.value);
            const auto type = out.target->type;
            if (s.text == "=") {
                need(out.value, type, "the assignment");
                return false;
            }
            auto left = out.target;
            const auto result = arithmetic(s.text.substr(0, 1), left, out.value, s.loc);
            if (result != type)
                error(s.loc, name(type) + " cannot hold the result of type " + name(result));
            return false;
        }
        case Step::Evaluate:
            out.value = visit(*s.value);
            if (s.value->kind != Expr::Call) error(s.loc, "this expression has no effect");
            return false;
        case Step::If: {
            out.value = visit(*s.value);
            need(out.value, Type::Bool, "if");
            const bool first = visit(s.body, out.body), second = visit(s.other, out.other);
            return first && second;
        }
        case Step::While:
            out.value = visit(*s.value);
            need(out.value, Type::Bool, "while");
            ++loops;
            visit(s.body, out.body);
            --loops;
            return false;
        case Step::For:
            out.value = visit(*s.value);
            out.end = visit(*s.end);
            need(out.value, Type::Int, "the start of a range");
            need(out.end, Type::Int, "the end of a range");
            scopes.emplace_back();
            out.id = declare(s.text, Type::Int, false, s.loc);
            ++loops;
            visit(s.body, out.body);
            --loops;
            scopes.pop_back();
            return false;
        case Step::Return: {
            const auto result = resultType;
            if (result == Type::Void) {
                if (s.value) error(s.value->loc, "'" + current->name + "' returns no value");
            } else {
                if (!s.value) error(s.loc, "return a value of type " + name(result));
                out.value = visit(*s.value);
                need(out.value, result, "'" + current->name + "'");
            }
            return true;
        }
        case Step::Break:
        case Step::Continue:
            if (!loops) error(s.loc, "this statement needs a loop");
            return false;
        case Step::Discard:
            if (testing_()) error(s.loc, "a test cannot discard");
            fragmentOnly(s.loc, "discard");
            return true;
        case Step::Scope:
            return visit(s.body, out.body);
        }
        return false;
    }
    Type resultType = Type::Void;

    std::vector<double> constant(NodePtr value, const std::string& what) {
        value = ir::fold(program, value);
        if (value->op != Op::Literal) error(value->loc, what + " is a constant");
        return value->value;
    }
    void declareStruct(const Struct& s) {
        if (typeNamed(s.name) || s.name == "float" || s.name == "int")
            error(s.loc, "'" + s.name + "' is a type");
        if (space->names.contains(s.name)) error(s.loc, "'" + s.name + "' already exists");
        if (s.fields.empty()) error(s.loc, "a struct needs a field");
        ir::Compound type{s.name};
        std::set<std::string> names;
        for (const auto& f : s.fields) {
            if (!names.insert(f.name).second) error(f.loc, "'" + f.name + "' already exists");
            const auto kind = resolve(f.type);
            if (!components(kind)) error(f.loc, "a struct cannot hold " + name(kind));
            type.fields.push_back({f.name, kind, f.loc});
        }
        program.types.push_back(std::move(type));
        if (components(Type(firstCompound + int(program.types.size()) - 1)) > 4096)
            error(s.loc, "the struct is too large");
        space->names.emplace(
            s.name, Symbol{Symbol::Struct, firstCompound + int(program.types.size()) - 1});
    }
    bool grouped() const {
        return space && space->syntax->kernel &&
               std::ranges::any_of(space->syntax->functions, [](const Function& f) {
                   return f.stage == Function::Compute && !f.group.empty();
               });
    }
    void requireElement(Type type, Loc at) const {
        if (!components(type)) error(at, "a buffer cannot hold " + name(type));
        if (components(type) > maxElementVectors * 4)
            error(at,
                  "an element holds up to " + std::to_string(maxElementVectors * 4) + " numbers");
    }
    void declareGlobal(const Global& g) {
        const bool library = space->syntax->library;
        if (space->names.contains(g.name)) error(g.loc, "'" + g.name + "' already exists");
        if (typeNamed(g.name)) error(g.loc, "'" + g.name + "' is a type");
        if (library && g.kind != Global::Constant)
            error(g.loc, "a module holds constants, structs, functions and tests. Pass other values "
                         "to its functions");
        if (!grouped() && (g.mutates || g.kind == Global::Image || g.kind == Global::Group))
            error(g.loc, std::string(g.mutates                 ? "buffer mut"
                                     : g.kind == Global::Image ? "image mut"
                                                               : "workgroup") +
                             " needs a kernel with workgroups, such as compute(8, 8) fn main");
        if (g.kind == Global::Image) {
            space->names.emplace(g.name, Symbol{Symbol::Uniform, int(program.uniforms.size())});
            Uniform image{g.name, Type::Target, {}};
            image.line = g.loc.line;
            image.symbol = "i_" + g.name;
            program.uniforms.push_back(std::move(image));
            uniforms.push_back(g.loc);
            if (std::ranges::count(program.uniforms, Type::Target, &Uniform::type) > maxTargets)
                error(g.loc, "a kernel changes up to " + std::to_string(maxTargets) + " images");
            return;
        }
        auto value = g.value ? visit(*g.value) : NodePtr();
        const auto type = g.declared ? resolve(*g.declared) : value->type;
        if (space->syntax->kernel &&
            (g.kind == Global::Varying || g.kind == Global::Shared || g.kind == Global::Instance))
            error(g.loc, "a kernel has uniforms, buffers, constants and options");
        const auto* own = program.compound(type);
        if (g.name == "texture" && space->syntax->kernel)
            error(g.loc, "the engine binds no 'texture' for a kernel");
        if (g.name == "texture" && (g.kind != Global::Uniform || type != Type::Sampler2D))
            error(g.loc, "'texture' is reserved for the Sampler2D that the engine binds");
        if (g.declared && value) {
            if (isSampler(type)) error(value->loc, "a sampler has no default");
            need(value, type, "'" + g.name + "'");
        }
        if (!components(type) && !(isSampler(type) && g.kind == Global::Uniform))
            error(g.loc, "'" + g.name + "' cannot have type " + name(type));
        const auto add = [&](Symbol::Kind kind, size_t id) {
            space->names.emplace(g.name, Symbol{kind, int(id)});
        };
        switch (g.kind) {
        case Global::Constant:
            add(Symbol::Constant, program.constants.size());
            program.constants.push_back({g.name, type, ir::fold(program, value)});
            return;
        case Global::Varying:
            if (!isFloating(type)) error(g.loc, "a varying is a Float or a vector");
            add(Symbol::Varying, program.varyings.size());
            program.varyings.push_back({g.name, type, 0, g.shared, {}});
            if (value)
                program.varyings.back().value = constant(value, "the default of a shared value");
            if (program.varyings.size() > size_t(maxVaryings))
                error(g.loc, "a shader has up to 8 varyings");
            (g.shared ? sharedVaryings : varyings).push_back(g.loc);
            return;
        case Global::Shared:
            // Structs of two files are different types.
            if (int(type) >= firstCompound)
                error(g.loc, "a shared value cannot hold " + name(type));
            add(Symbol::Shared, program.shared.size());
            program.shared.push_back({g.name, type, {}, g.loc});
            if (value)
                program.shared.back().value = constant(value, "the default of a shared value");
            if (program.shared.size() > 16) error(g.loc, "a shader has up to 16 shared values");
            return;
        case Global::Buffer:
            requireElement(type, g.loc);
            add(Symbol::Buffer, program.buffers.size());
            program.buffers.push_back({g.name, program.layout(type), type, 0, g.loc.line, false,
                                       false, "b_" + g.name, g.mutates});
            if (const int most = grouped() ? maxGroupBuffers : maxBuffers;
                int(program.buffers.size()) > most)
                error(g.loc, "a shader has up to " + std::to_string(most) + " buffers");
            return;
        case Global::Image:
            return;
        case Global::Group: {
            if (value) error(g.loc, "workgroup variables start at zero");
            add(Symbol::Group, program.groups.size());
            program.groups.push_back({g.name, type, g.loc});
            int numbers = 0;
            for (const auto& item : program.groups)
                numbers += components(item.type);
            if (numbers > maxGroupNumbers)
                error(g.loc, "workgroup variables hold up to " + std::to_string(maxGroupNumbers) +
                                 " numbers");
            return;
        }
        case Global::Option: {
            if (type != Type::Bool && type != Type::Int) error(g.loc, "an option is a Bool or an Int");
            Option option{g.name, type};
            option.line = g.loc.line;
            option.value = int(constant(value, "the default of an option")[0]);
            if (type == Type::Int) {
                if (!g.low) error(g.loc, "give the option a range, such as in 1..9");
                auto low = visit(*g.low), high = visit(*g.high);
                need(low, Type::Int, "a range");
                need(high, Type::Int, "a range");
                option.low = int(constant(low, "a range")[0]);
                option.high = int(constant(high, "a range")[0]) - 1;
                if (option.value < option.low || option.value > option.high)
                    error(g.loc, "the default is outside the range");
            } else if (g.low)
                error(g.loc, "a Bool option has no range");
            add(Symbol::Option, program.options.size());
            program.options.push_back(option);
            if (program.options.size() > 16) error(g.loc, "a shader has up to 16 options");
            return;
        }
        case Global::Instance: {
            if (!isFloating(type)) error(g.loc, "an instance value is a Float or a vector");
            Instance item{g.name, type, {}};
            item.line = g.loc.line;
            item.value = value ? constant(value, "the default of an instance value")
                               : std::vector<double>(size_t(components(type)));
            add(Symbol::Instance, program.instances.size());
            program.instances.push_back(std::move(item));
            return;
        }
        case Global::Uniform:
            break;
        }
        if (g.name == "texture") {
            add(Symbol::Uniform, size_t(-1));
            return;
        }
        if (own && !own->count) error(g.loc, "a uniform cannot hold a struct");
        if (own && int(own->element) >= firstCompound) error(g.loc, "a uniform cannot hold a struct");
        Uniform uniform{g.name, own ? own->element : type, {}};
        uniform.line = g.loc.line;
        uniform.count = own ? own->count : 0;
        uniform.symbol = "u_" + g.name;
        if (value) {
            uniform.value = constant(value, "the default of a uniform");
        } else {
            uniform.value.assign(size_t(components(type)), 0);
            if (isMatrix(type))
                for (int i = 0; i < width(type); ++i)
                    uniform.value[size_t(i * (width(type) + 1))] = 1;
        }
        add(Symbol::Uniform, program.uniforms.size());
        program.uniforms.push_back(std::move(uniform));
        uniforms.push_back(g.loc);
        if (program.uniforms.size() > size_t(maxUniforms)) error(g.loc, "a shader has up to 64 uniforms");
    }
    std::vector<Loc> varyings, sharedVaryings, uniforms;

    void declareFunctions() {
        const auto& syntax = *space->syntax;
        for (const auto& f : syntax.functions) {
            if (f.stage == Function::Test) continue;
            const int id = int(program.functions.size());
            ir::Function out{f.name, f.loc};
            for (const auto& param : f.params) {
                out.params.push_back({param.name, resolve(param.type), param.loc});
                if (out.params.back().type == Type::Void) error(param.loc, "a parameter cannot be Void");
                if (isChannel(out.params.back().type))
                    error(param.loc,
                          "a function cannot take a channel. Pass the value that you sample");
            }
            if (f.result) out.result = resolve(*f.result);
            if (isSampler(out.result)) error(f.loc, "a function cannot return a sampler");
            if (f.stage != Function::Helper) {
                const std::string stage = f.stage == Function::Vertex     ? "vertex"
                                          : f.stage == Function::Fragment ? "fragment"
                                                                          : "compute";
                if (!syntax.library && (f.stage == Function::Compute) != syntax.kernel)
                    error(f.loc, syntax.kernel
                                     ? "a kernel only has a compute stage"
                                     : "a compute stage belongs in a kernel instead of a shader");
                if (syntax.library) error(f.loc, "a module has no " + stage + " stage");
                auto& slot = f.stage == Function::Vertex ? program.layers[0].vertex
                                                         : program.layers[0].fragment;
                if (slot >= 0) error(f.loc, "a shader has one " + stage + " stage");
                if (f.name != "main") error(f.loc, "name the " + stage + " stage function main");
                slot = id;
            } else {
                if (f.name == "main")
                    error(f.loc, syntax.kernel ? "write compute fn main"
                                               : "write vertex fn main or fragment fn main");
                if (typeNamed(f.name) || f.name == "float" || f.name == "int" ||
                    !space->names.emplace(f.name, Symbol{Symbol::Function, id}).second)
                    error(f.loc, "'" + f.name + "' already exists");
            }
            program.functions.push_back(std::move(out));
            infos.emplace_back();
        }
        if (!syntax.library && program.layers[0].fragment < 0)
            error(syntax.loc, syntax.kernel ? "the kernel needs a compute fn main"
                                            : "the shader needs a fragment fn main");
    }
    void stages() {
        const auto& layer = program.layers[0];
        const auto& fragment = program.functions[size_t(layer.fragment)];
        const auto input = fragment.params.size() == 1 ? fragment.params[0].type : Type::Void;
        auto& kind = program.kind;
        if (space->syntax->kernel) {
            kind = Kind::Kernel;
            const auto& p = fragment.params;
            if (grouped()) {
                if (p.size() != 1 || p[0].type != Type::ComputeInput ||
                    fragment.result != Type::Void)
                    error(fragment.loc, "a compute stage with workgroups takes one ComputeInput "
                                        "and returns nothing");
                const auto stage = std::ranges::find(space->syntax->functions, Function::Compute,
                                                     &Function::stage);
                program.group = {1, 1, 1};
                int total = 1;
                for (size_t i = 0; i < stage->group.size(); ++i) {
                    auto size = visit(*stage->group[i]);
                    need(size, Type::Int, "the size of a workgroup");
                    size = ir::fold(program, size);
                    if (size->op != Op::Literal)
                        error(size->loc, "the size of a workgroup is a constant");
                    if (size->value[0] < 1 || size->value[0] > maxGroupSize ||
                        (total *= int(size->value[0])) > maxGroupSize)
                        error(size->loc, "a workgroup has 1 to " + std::to_string(maxGroupSize) +
                                             " invocations");
                    program.group[i] = int(size->value[0]);
                }
            } else {
                if (p.size() != 2 || p[1].type != Type::Int)
                    error(fragment.loc, "the compute stage takes an element and its index as Int");
                requireElement(p[0].type, p[0].loc);
                if (fragment.result != p[0].type)
                    error(fragment.loc, "the compute stage returns the next " + name(p[0].type));
                program.element = p[0].type;
            }
        } else if (input == Type::SpriteInput)
            kind = Kind::Sprite;
        else if (input == Type::SurfaceInput) kind = Kind::Surface;
        else if (input == Type::ScreenInput) kind = Kind::Screen;
        else
            error(fragment.loc,
                  "the fragment stage takes one SpriteInput, SurfaceInput, or ScreenInput");
        if (kind != Kind::Kernel && fragment.result != Type::Vec4 &&
            !(kind == Kind::Surface && fragment.result == Type::Surface))
            error(fragment.loc, kind == Kind::Surface ? "the fragment stage returns Vec4 or Surface"
                                                      : "the fragment stage returns Vec4");
        if (kind == Kind::Kernel) {
        } else if (layer.vertex < 0) {
            if (!varyings.empty()) error(varyings[0], "a varying needs a vertex stage that sets it");
        } else {
            const auto& vertex = program.functions[size_t(layer.vertex)];
            if (kind == Kind::Screen) error(vertex.loc, "a screen shader has no vertex stage");
            const bool sprite = kind == Kind::Sprite;
            const auto wanted = sprite ? Type::SpriteVertex : Type::SurfaceVertex;
            const auto result = sprite ? Type::Vec2 : Type::Vec3;
            if (vertex.params.size() != 1 || vertex.params[0].type != wanted)
                error(vertex.loc, "the vertex stage takes one " + name(wanted) + " to match " + name(input));
            if (vertex.result != result)
                error(vertex.loc, "the vertex stage returns the position as " + name(result));
        }
        if (kind == Kind::Screen && !sharedVaryings.empty())
            error(sharedVaryings[0], "a screen shader has no varyings");
        if (kind == Kind::Screen && !program.instances.empty())
            error(fragment.loc, "a screen shader has no instance values");
        int samplers = int(program.buffers.size()), vectors = 0;
        for (size_t i = 0; i < program.uniforms.size(); ++i) {
            const auto& u = program.uniforms[i];
            // Channels often share an image, so they are counted when the game has chosen.
            if (isSampler(u.type) && !isChannel(u.type) && ++samplers > maxSamplers)
                error(uniforms[i], "a shader has up to " + std::to_string(maxSamplers) +
                                       " samplers and buffers");
            vectors += u.count * (isMatrix(u.type) ? width(u.type) : 1);
            if (vectors > maxArrayVectors)
                error(uniforms[i], "arrays of a shader hold up to " + std::to_string(maxArrayVectors) +
                                       " vectors");
        }
    }
    void interfaces(size_t first) {
        for (size_t i = first; i < program.functions.size(); ++i) {
            const auto& f = program.functions[i];
            if (!space->syntax->library &&
                (int(i) == program.layers[0].vertex || int(i) == program.layers[0].fragment))
                continue;
            auto test = [&](Type type, Loc at) {
                const bool sprite = type == Type::SpriteInput || type == Type::SpriteVertex;
                const bool surface =
                    type == Type::SurfaceInput || type == Type::SurfaceVertex || type == Type::Surface;
                if (space->syntax->library &&
                    (sprite || surface || type == Type::ScreenInput || type == Type::ComputeInput))
                    error(at, name(type) + " does not belong in a module");
                if ((sprite && program.kind != Kind::Sprite) ||
                    (surface && program.kind != Kind::Surface) ||
                    (type == Type::ScreenInput && program.kind != Kind::Screen) ||
                    (type == Type::ComputeInput && !grouped()))
                    error(at, name(type) + " does not belong to a " + rksl::name(program.kind) + " shader");
            };
            for (const auto& param : f.params)
                test(param.type, param.loc);
            test(f.result, f.loc);
            if (stageInput(f.result)) error(f.loc, "a function cannot return stage input");
        }
    }
    // Visits every function that a stage can reach, and reports cycles.
    void reach(int id, bool vertex, std::vector<int>& path, std::set<int>& seen) const {
        const auto& f = program.functions[size_t(id)];
        const auto& about = infos[size_t(id)];
        if (std::ranges::find(path, id) != path.end())
            error(f.loc, "'" + f.name + "' calls itself, which shaders do not support");
        if (!seen.insert(id).second) return;
        if (vertex && about.fragmentOnly)
            error(*about.fragmentOnly, about.reason + " only works in the fragment stage");
        path.push_back(id);
        for (int called : about.calls)
            reach(called, vertex, path, seen);
        path.pop_back();
    }

  public:
    // Collects the mistakes of each function instead of throwing the first one.
    std::vector<Error>* found = nullptr;

    explicit Checker(Program& p) : program(p) {}
    void run(Space& own, bool tests) {
        space = &own;
        const auto first = program.functions.size();
        // In source order, so a declaration can only use what comes before it.
        current = nullptr;
        size_t next = 0;
        const auto& structs = own.syntax->structs;
        auto before = [](Loc a, Loc b) { return std::pair(a.line, a.column) < std::pair(b.line, b.column); };
        for (const auto& g : own.syntax->globals) {
            for (; next < structs.size() && before(structs[next].loc, g.loc); ++next)
                declareStruct(structs[next]);
            declareGlobal(g);
        }
        for (; next < structs.size(); ++next)
            declareStruct(structs[next]);
        declareFunctions();
        if (!own.syntax->library) stages();
        interfaces(first);
        auto id = first;
        const auto known = found ? found->size() : 0;
        for (const auto& f : own.syntax->functions) {
            const bool testCase = f.stage == Function::Test;
            if (testCase && !tests) continue;
            ir::Function out = testCase ? ir::Function{f.name, f.loc} : program.functions[id];
            Info scratch;
            current = &f;
            info = testCase ? &scratch : &infos[id];
            resultType = out.result;
            locals = 0;
            scopes.assign(1, {});
            for (const auto& param : out.params)
                declare(param.name, param.type, false, param.loc);
            // The body shares the scope of its parameters.
            try {
                const bool ends = visit(f.body, out.body, false);
                if (out.result != Type::Void && !ends)
                    error(f.loc, "'" + f.name + "' does not return a value on every path");
            } catch (const Error& problem) {
                if (!found) throw;
                found->push_back(problem);
            }
            if (testCase) program.tests.push_back(std::move(out));
            else program.functions[id++] = std::move(out);
        }
        current = nullptr;
        info = nullptr;
        if (found && found->size() > known) return;
        std::vector<int> path;
        std::set<int> all, vertex;
        for (int i = int(first); i < int(program.functions.size()); ++i)
            reach(i, false, path, all);
        if (!own.syntax->library && program.layers[0].vertex >= 0)
            reach(program.layers[0].vertex, true, path, vertex);
        if (own.syntax->kernel) reach(program.layers[0].fragment, true, path, vertex);
    }
};

// Reads a file and everything that it imports. The imported modules come first.
class Loader {
    Program& program;
    const Reader& read;
    std::map<std::string, std::unique_ptr<Space>> spaces;
    std::vector<std::unique_ptr<Module>> modules;
    std::vector<std::string> open;
    Checker checker;

    static std::string joined(const std::string& from, const std::string& path) {
        std::vector<std::string> parts;
        const auto slash = from.find_last_of('/');
        const auto whole = (slash == std::string::npos ? "" : from.substr(0, slash + 1)) + path;
        const bool rooted = whole.starts_with('/');
        for (size_t at = 0; at <= whole.size();) {
            const auto end = std::min(whole.find('/', at), whole.size());
            const auto part = whole.substr(at, end - at);
            if (part == ".." && !parts.empty() && parts.back() != "..") parts.pop_back();
            else if (!part.empty() && part != ".") parts.push_back(part);
            at = end + 1;
        }
        std::string result;
        for (const auto& part : parts)
            result += (result.empty() ? (rooted ? "/" : "") : "/") + part;
        return result;
    }

  public:
    Loader(Program& p, const Reader& r, std::vector<Error>* found) : program(p), read(r), checker(p) {
        checker.found = found;
    }
    Space& load(std::string_view source, const std::string& file, bool library, bool tests) {
        if (program.files.size() >= 64) throw Error(file, 1, 1, "a shader imports up to 63 files");
        const int index = int(program.files.size());
        program.files.push_back(file);
        program.sources[file] = source;
        auto& syntax = *modules.emplace_back(std::make_unique<Module>(parse(source, file, index)));
        if (syntax.library != library)
            fail(file, syntax.loc, library ? "this file holds a shader, not a module"
                                           : "expected 'shader' before 'module'");
        open.push_back(file);
        auto own = std::make_unique<Space>();
        own->syntax = &syntax;
        for (const auto& item : syntax.imports) {
            const auto path = item.path.empty() ? "<" + item.name + ">" : joined(file, item.path);
            if (std::ranges::find(open, path) != open.end())
                fail(file, item.loc, "'" + path + "' imports itself");
            if (!spaces.contains(path)) {
                std::string text;
                if (item.path.empty()) {
                    text = rksl::library(item.name);
                    if (text.empty())
                        fail(file, item.loc, "RKSL has no module '" + item.name +
                                                 "'. Put the path of a file in quotes");
                } else {
                    if (!read) fail(file, item.loc, "this shader cannot import files");
                    try {
                        text = read(path);
                    } catch (const std::exception& e) {
                        fail(file, item.loc, std::string("cannot import: ") + e.what());
                    }
                }
                load(text, path, true, false);
            }
            const auto* found = spaces.at(path).get();
            const auto alias = item.alias.empty() ? found->syntax->name : item.alias;
            if (!own->modules.emplace(alias, found).second)
                fail(file, item.loc, "'" + alias + "' already exists. Import one of them with as");
        }
        auto& result = *own;
        checker.run(result, tests);
        open.pop_back();
        return *(spaces[file] = std::move(own));
    }
};
} // namespace

ir::Program check(std::string_view source, const std::string& file, const Reader& read, bool library,
              std::vector<Error>* found) {
    Program program;
    program.layers.emplace_back();
    Loader(program, read, found).load(source, file, library, true);
    program.name = parse(source, file).name;
    program.layers[0].name = program.name;
    return program;
}
bool isModule(std::string_view source) {
    // Comments and imports may come before the keyword.
    try {
        return parse(source, "").library;
    } catch (const Error&) {
        return false;
    }
}
std::vector<Error> problems(std::string_view source, const std::string& file, const Reader& read) {
    std::vector<Error> found;
    try {
        const bool library = isModule(source);
        check(source, file, read, library, &found);
        if (found.empty() && !library) compile(source, file, read);
    } catch (const Error& problem) {
        found.push_back(problem);
    } catch (const std::exception& problem) {
        found.emplace_back(file, 1, 1, problem.what());
    }
    return found;
}
} // namespace castrel::rksl
