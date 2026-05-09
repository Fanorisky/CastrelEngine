#include "syntax.hpp"
#include <algorithm>
#include <functional>
#include <set>
#include <utility>

namespace castrel::rksl {
namespace ir {
NodePtr literal(Type type, std::vector<double> value, Loc loc) {
    auto node = std::make_shared<Node>(Node{Op::Literal, type, loc});
    node->value = std::move(value);
    return node;
}
const Compound* Program::compound(Type type) const {
    return int(type) >= firstCompound ? &types.at(size_t(int(type) - firstCompound)) : nullptr;
}
std::string Program::called(Type type) const {
    const auto* own = compound(type);
    if (!own) return rksl::name(type);
    return own->count ? called(own->element) + "[" + std::to_string(own->count) + "]" : own->name;
}
int Program::size(Type type) const {
    const auto* own = compound(type);
    if (!own) return components(type);
    if (own->count) return own->count * size(own->element);
    int total = 0;
    for (const auto& f : own->fields)
        total += size(f.type);
    return total;
}
int Program::extent(Type type) const {
    if (isSampler(type) || type == Type::Target) return 1;
    if (int(type) >= firstCompound || type < Type::Sampler2D) return size(type);
    int total = 0;
    for (const auto& f : fields(type))
        total += extent(f.type);
    return total;
}
std::vector<Param> Program::fields(Type type) const {
    if (const auto* own = compound(type)) return own->fields;
    switch (type) {
    case Type::SpriteVertex:
        return {{"position", Type::Vec2}, {"uv", Type::Vec2}, {"color", Type::Vec4}};
    case Type::SpriteInput:
        return {{"uv", Type::Vec2}, {"color", Type::Vec4}, {"position", Type::Vec2}, {"pixel", Type::Vec4}};
    case Type::SurfaceVertex:
        return {{"position", Type::Vec3}, {"normal", Type::Vec3}, {"uv", Type::Vec2}, {"local", Type::Vec3}};
    case Type::SurfaceInput:
        return {{"position", Type::Vec3},
                {"normal", Type::Vec3},
                {"uv", Type::Vec2},
                {"eye", Type::Vec3},
                {"surface", Type::Surface}};
    case Type::ScreenInput:
        return {{"uv", Type::Vec2}, {"position", Type::Vec2}, {"pixel", Type::Vec4}};
    case Type::ComputeInput:
        return {{"index", Type::Int}, {"x", Type::Int},     {"y", Type::Int},
                {"z", Type::Int},     {"width", Type::Int}, {"height", Type::Int},
                {"depth", Type::Int}, {"local", Type::Int}, {"group", Type::Int},
                {"uv", Type::Vec2}};
    case Type::Surface:
        return {{"color", Type::Vec3},      {"alpha", Type::Float},    {"normal", Type::Vec3},
                {"roughness", Type::Float}, {"metallic", Type::Float}, {"emission", Type::Vec3}};
    default:
        return {};
    }
}
const Node& rootOf(const Node& target) {
    const Node* node = &target;
    while (node->op == Op::Field || node->op == Op::Index)
        node = node->args[0].get();
    return *node;
}
std::string Program::layout(Type type) const {
    if (type == Type::Int) return "i";
    if (type == Type::Bool) return "b";
    const auto* own = compound(type);
    if (!own) return std::string(size_t(size(type)), 'f');
    std::string result;
    for (int i = 0; i < own->count; ++i)
        result += layout(own->element);
    for (const auto& field : own->fields)
        result += layout(field.type);
    return result;
}
std::string Program::where(Loc at) const {
    return files[size_t(at.file)] + ":" + std::to_string(at.line) + ":" + std::to_string(at.column);
}

namespace {
bool whole(const Program& program, Type type) {
    return !program.compound(type);
}
// The value of a node that needs no calculation.
const Values* known(const Program& program, const NodePtr& node) {
    if (node->op == Op::Literal) return &node->value;
    if (node->op != Op::Constant) return nullptr;
    const auto& value = program.constants[size_t(node->id)].value;
    return value->op == Op::Literal ? &value->value : nullptr;
}
bool pure(const Node& node) {
    if (node.op == Op::Builtin) {
        const auto fn = Fn(node.id);
        return fn != Fn::Sample && fn != Fn::TextureSize && fn < Fn::AtomicAdd &&
               (fn < Fn::Ddx || fn > Fn::Fwidth);
    }
    return node.op == Op::Field || node.op == Op::Index || node.op == Op::Construct ||
           node.op == Op::Negate || node.op == Op::Not || node.op == Op::Binary;
}
// Folds one node whose arguments are already folded.
NodePtr reduce(const Program& program, const NodePtr& node) {
    if (node->op == Op::Constant) {
        const auto* value = known(program, node);
        return value && whole(program, node->type) ? literal(node->type, *value, node->loc) : node;
    }
    if (node->args.empty()) return node;
    if (const auto* first = known(program, node->args[0]);
        first && node->op == Op::Builtin && Fn(node->id) == Fn::Select)
        return node->args[(*first)[0] != 0 ? 1 : 2];
    else if (first && node->op == Op::Binary && (node->text == "&&" || node->text == "||")) {
        const bool left = (*first)[0] != 0;
        return left == (node->text == "||") ? literal(Type::Bool, {double(left)}, node->loc)
                                            : node->args[1];
    }
    if (!pure(*node)) return node;
    std::vector<Values> args;
    for (const auto& arg : node->args) {
        const auto* value = known(program, arg);
        if (!value) return node;
        args.push_back(*value);
    }
    std::string problem;
    auto result = apply(program, *node, args, problem);
    return problem.empty() ? literal(node->type, std::move(result), node->loc) : node;
}
NodePtr rewrite(const NodePtr& node, const std::function<NodePtr(const NodePtr&)>& change) {
    std::vector<NodePtr> args;
    bool same = true;
    for (const auto& arg : node->args) {
        args.push_back(rewrite(arg, change));
        same &= args.back() == arg;
    }
    if (same) return change(node);
    auto copy = std::make_shared<Node>(*node);
    copy->args = std::move(args);
    return change(copy);
}
void each(const NodePtr& node, const std::function<void(const Node&)>& visit) {
    if (!node) return;
    visit(*node);
    for (const auto& arg : node->args)
        each(arg, visit);
}
void each(const Steps& steps, const std::function<void(const Step&)>& visit) {
    for (const auto& s : steps) {
        visit(s);
        each(s.body, visit);
        each(s.other, visit);
    }
}

class Specializer {
    const Program& program;
    const Selections* channels;
    Values options;
    std::map<int, NodePtr> values; // Locals that never change and are known.

    NodePtr sampled(const NodePtr& n) const {
        const auto fn = Fn(n->id);
        if (!channels || n->op != Op::Builtin || (fn != Fn::Sample && fn != Fn::TextureSize))
            return {};
        const auto& from = *n->args[0];
        if (from.op != Op::Uniform || !isChannel(from.type)) return {};
        const auto it = channels->find(program.uniforms[size_t(from.id)].name);
        if (it == channels->end() || !it->second.image)
            return literal(n->type, Values(size_t(components(n->type)), 1), n->loc);
        if (fn == Fn::TextureSize) return n;
        auto whole = std::make_shared<Node>(*n);
        whole->type = Type::Vec4;
        auto part =
            std::make_shared<Node>(Node{Op::Field, n->type, n->loc, -1, it->second.components});
        part->args = {std::move(whole)};
        return part;
    }

    NodePtr visit(const NodePtr& node) {
        return rewrite(node, [&](const NodePtr& n) -> NodePtr {
            if (n->op == Op::Option) return literal(n->type, {options[size_t(n->id)]}, n->loc);
            if (n->op == Op::Local)
                if (const auto it = values.find(n->id); it != values.end()) return it->second;
            if (auto part = sampled(n)) return part;
            return reduce(program, n);
        });
    }
    static bool ends(const Step& s) {
        return s.kind == Step::Return || s.kind == Step::Break || s.kind == Step::Continue ||
               s.kind == Step::Discard;
    }
    Steps visit(const Steps& steps) {
        Steps result;
        for (const auto& s : steps) {
            add(s, result);
            if (!result.empty() && ends(result.back())) break;
        }
        return result;
    }
    void add(const Step& s, Steps& out) {
        Step next = s;
        next.body.clear();
        next.other.clear();
        if (s.value) next.value = visit(s.value);
        if (s.end) next.end = visit(s.end);
        if (s.target) next.target = visit(s.target);
        const auto* value = next.value && next.value->op == Op::Literal ? &next.value->value : nullptr;
        if (s.kind == Step::Declare && !s.mutates && value && whole(program, s.type)) {
            values[s.id] = next.value;
            return;
        }
        if (s.kind == Step::If && value) {
            // Names are unique in a function, so the branch needs no scope of its own.
            for (auto& inner : visit((*value)[0] != 0 ? s.body : s.other))
                out.push_back(std::move(inner));
            return;
        }
        if (s.kind == Step::While && value && (*value)[0] == 0) return;
        if (s.kind == Step::For && value && next.end->op == Op::Literal &&
            (*value)[0] >= next.end->value[0])
            return;
        next.body = visit(s.body);
        next.other = visit(s.other);
        out.push_back(std::move(next));
    }

  public:
    Specializer(const Program& p, const Options& chosen, const Selections* selected)
        : program(p), channels(selected) {
        for (const auto& option : p.options) {
            const auto it = chosen.find(option.name);
            options.push_back(it == chosen.end() ? option.value : it->second);
        }
    }
    void run(Function& f) {
        values.clear();
        f.body = visit(f.body);
    }
};

// Whether a node changes what other invocations see.
bool acts(const Node& n) {
    return n.op == Op::Builtin && Fn(n.id) >= Fn::AtomicAdd && Fn(n.id) <= Fn::Barrier;
}
// Whether calling a function can end the fragment stage, or changes what others see.
std::vector<bool> discarding(const Program& program) {
    std::vector<bool> result(program.functions.size());
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 0; i < result.size(); ++i) {
            if (result[i]) continue;
            bool found = false;
            auto look = [&](const Node& n) {
                found |= acts(n) || (n.op == Op::Call && result[size_t(n.id)]);
            };
            each(program.functions[i].body, [&](const Step& s) {
                found |= s.kind == Step::Discard;
                if (s.target)
                    found |= rootOf(*s.target).op == Op::Fetch || rootOf(*s.target).op == Op::Group;
                each(s.value, look);
                each(s.end, look);
                each(s.target, look);
            });
            result[i] = found;
            changed |= found;
        }
    }
    return result;
}
// Removes variables that nothing reads, and calls without an effect.
void clean(Function& f, const std::vector<bool>& discards) {
    for (bool changed = true; changed;) {
        changed = false;
        std::set<int> read;
        auto look = [&](const Node& n) {
            if (n.op == Op::Local) read.insert(n.id);
        };
        each(f.body, [&](const Step& s) {
            each(s.value, look);
            each(s.end, look);
            // Changing a part of a variable does not read it, but its index does.
            for (const Node* n = s.target.get(); n && !n->args.empty(); n = n->args[0].get())
                if (n->op == Op::Index) each(n->args[1], look);
        });
        auto silent = [&](const NodePtr& node) {
            bool result = true;
            each(node, [&](const Node& n) {
                result &= !acts(n) && (n.op != Op::Call || !discards[size_t(n.id)]);
            });
            return result;
        };
        std::function<void(Steps&)> prune = [&](Steps& steps) {
            const auto count = std::erase_if(steps, [&](const Step& s) {
                if (s.kind == Step::Evaluate) return silent(s.value);
                if (s.kind == Step::Declare) return !read.contains(s.id) && silent(s.value);
                if (s.kind != Step::Assign) return false;
                const auto& root = rootOf(*s.target);
                return root.op == Op::Local && !read.contains(root.id) &&
                       root.id >= int(f.params.size()) && silent(s.value) && silent(s.target);
            });
            changed |= count != 0;
            for (auto& s : steps) {
                prune(s.body);
                prune(s.other);
            }
        };
        prune(f.body);
    }
}
std::set<int> reachable(const Program& program, int from) {
    std::set<int> result;
    std::function<void(int)> visit = [&](int id) {
        if (id < 0 || !result.insert(id).second) return;
        auto look = [&](const Node& n) {
            if (n.op == Op::Call) visit(n.id);
        };
        each(program.functions[size_t(id)].body, [&](const Step& s) {
            each(s.value, look);
            each(s.end, look);
            each(s.target, look);
        });
    };
    visit(from);
    return result;
}
} // namespace

NodePtr fold(const Program& program, const NodePtr& node) {
    return rewrite(node, [&](const NodePtr& n) { return reduce(program, n); });
}

void analyze(Program& program) {
    program.usedVaryings.assign(program.varyings.size(), false);
    program.usedInstances.assign(program.instances.size(), false);
    program.cutout = false;
    program.many = program.barriers = false;
    program.usedGroups.assign(program.groups.size(), false);
    for (auto& u : program.uniforms)
        u.vertex = u.fragment = false;
    for (auto& b : program.buffers)
        b.vertex = b.fragment = false;
    for (auto& layer : program.layers) {
        layer.texture = layer.pixel = false;
        for (const bool vertex : {true, false})
            for (int id : reachable(program, vertex ? layer.vertex : layer.fragment)) {
                const auto& f = program.functions[size_t(id)];
                auto look = [&](const Node& n) {
                    if (n.op == Op::Uniform) {
                        auto& u = program.uniforms[size_t(n.id)];
                        (vertex ? u.vertex : u.fragment) = true;
                    } else if (n.op == Op::Fetch || n.op == Op::Count) {
                        auto& b = program.buffers[size_t(n.id)];
                        (vertex ? b.vertex : b.fragment) = true;
                    } else if (n.op == Op::Group) {
                        program.usedGroups[size_t(n.id)] = true;
                    } else if (n.op == Op::Builtin) {
                        program.barriers |= Fn(n.id) == Fn::Barrier;
                    } else if (n.op == Op::Engine) {
                        program.many |= n.id == Object;
                    } else if (n.op == Op::Texture) {
                        if (!layer.texture) layer.textureAt = program.where(n.loc);
                        layer.texture = true;
                    } else if (n.op == Op::Varying && !vertex)
                        program.usedVaryings[size_t(n.id)] = true;
                    else if (n.op == Op::Instance)
                        program.usedInstances[size_t(n.id)] = true;
                    else if (n.op == Op::Field && n.text.empty() &&
                             (n.args[0]->type == Type::SpriteInput || n.args[0]->type == Type::ScreenInput) &&
                             program.fields(n.args[0]->type)[size_t(n.id)].name == "pixel")
                        layer.pixel = true;
                };
                each(f.body, [&](const Step& s) {
                    each(s.value, look);
                    each(s.end, look);
                    each(s.target, look);
                    if (vertex || program.kind != Kind::Surface) return;
                    program.cutout |= s.kind == Step::Discard;
                    for (const Node* n = s.target.get(); n && !n->args.empty(); n = n->args[0].get())
                        program.cutout |= n->op == Op::Field && n->args[0]->type == Type::Surface &&
                                          program.fields(Type::Surface)[size_t(n->id)].name == "alpha";
                });
            }
        program.cutout |= program.kind == Kind::Surface &&
                          program.functions[size_t(layer.fragment)].result == Type::Vec4;
    }
    // Share vectors between instance values that fit together.
    std::vector<int> filled;
    for (const int size : {4, 3, 2, 1})
        for (size_t i = 0; i < program.instances.size(); ++i) {
            auto& item = program.instances[i];
            if (components(item.type) != size) continue;
            item.slot = -1;
            item.offset = 0;
            if (!program.usedInstances[i]) continue;
            size_t slot = 0;
            while (slot < filled.size() && filled[slot] + size > 4)
                ++slot;
            if (slot == filled.size()) filled.push_back(0);
            item.slot = int(slot);
            item.offset = std::exchange(filled[slot], filled[slot] + size);
            if (slot >= size_t(maxInstanceVectors))
                throw std::runtime_error(program.files[0] + ": the instance values of '" + program.name +
                                         "' need more than " + std::to_string(maxInstanceVectors) +
                                         " vectors");
        }
}

namespace {
bool equal(const NodePtr& a, const NodePtr& b) {
    return a == b ||
           (a->op == b->op && a->type == b->type && a->id == b->id && a->text == b->text &&
            a->value == b->value && std::ranges::equal(a->args, b->args, equal));
}
// Reads a place of an image once where a function asks for it again.
void shareSamples(Function& f) {
    int next = int(f.params.size());
    std::set<int> changing;
    each(f.body, [&](const Step& s) {
        if (s.kind != Step::Declare && s.kind != Step::For) return;
        next = std::max(next, s.id + 1);
        if (s.mutates || s.kind == Step::For) changing.insert(s.id);
    });
    auto fixed = [&](const NodePtr& node) {
        bool result = true;
        each(node, [&](const Node& n) {
            result &= n.op != Op::Call && n.op != Op::Shared && n.op != Op::Fetch &&
                      n.op != Op::Group && !(n.op == Op::Local && changing.contains(n.id));
            result &= n.op != Op::Builtin || pure(n);
        });
        return result;
    };
    for (size_t at = 0; at < f.body.size(); ++at) {
        // Only what always runs, so that no branch gets more expensive.
        std::vector<NodePtr> found;
        std::function<void(const NodePtr&)> collect = [&](const NodePtr& node) {
            if (!node) return;
            const bool lazy =
                (node->op == Op::Binary && (node->text == "&&" || node->text == "||")) ||
                (node->op == Op::Builtin && Fn(node->id) == Fn::Select);
            if (lazy) return collect(node->args[0]);
            if (node->op == Op::Builtin && Fn(node->id) == Fn::Sample && fixed(node->args[1]))
                found.push_back(node);
            for (const auto& arg : node->args)
                collect(arg);
        };
        if (f.body[at].kind != Step::While) collect(f.body[at].value);
        for (const auto& sample : found) {
            int count = 0;
            auto look = [&](const NodePtr& root) {
                each(root, [&](const Node& n) {
                    count += n.op == Op::Builtin && Fn(n.id) == Fn::Sample &&
                             n.type == sample->type &&
                             std::ranges::equal(n.args, sample->args, equal);
                });
            };
            const Steps rest(f.body.begin() + std::ptrdiff_t(at), f.body.end());
            each(rest, [&](const Step& s) {
                look(s.value);
                look(s.end);
                look(s.target);
            });
            if (count < 2) continue;
            auto local =
                std::make_shared<Node>(Node{Op::Local, sample->type, sample->loc, next, "sampled"});
            auto replace = [&](NodePtr& root) {
                if (root)
                    root = rewrite(root, [&](const NodePtr& n) -> NodePtr {
                        return equal(n, sample) ? local : n;
                    });
            };
            std::function<void(Step&)> change = [&](Step& s) {
                replace(s.value);
                replace(s.end);
                replace(s.target);
                for (auto* list : {&s.body, &s.other})
                    for (auto& inner : *list)
                        change(inner);
            };
            for (size_t i = at; i < f.body.size(); ++i)
                change(f.body[i]);
            Step declare{Step::Declare, sample->loc, next++, "sampled"};
            declare.type = sample->type;
            declare.value = sample;
            f.body.insert(f.body.begin() + std::ptrdiff_t(at++), std::move(declare));
        }
    }
}
// Channels of one image use one sampler.
void shareImages(Program& program) {
    std::map<int, int> first;
    std::vector<int> ids;
    for (size_t i = 0; i < program.uniforms.size(); ++i) {
        const int image = program.uniforms[i].image;
        ids.push_back(image ? first.try_emplace(image, int(i)).first->second : int(i));
    }
    auto change = [&](NodePtr& root) {
        if (!root) return;
        root = rewrite(root, [&](const NodePtr& n) -> NodePtr {
            if (n->op != Op::Uniform || ids[size_t(n->id)] == n->id) return n;
            auto copy = std::make_shared<Node>(*n);
            copy->id = ids[size_t(n->id)];
            copy->type = program.uniforms[size_t(copy->id)].type;
            return copy;
        });
    };
    std::function<void(Steps&)> visit = [&](Steps& steps) {
        for (auto& s : steps) {
            change(s.value);
            change(s.end);
            change(s.target);
            visit(s.body);
            visit(s.other);
        }
    };
    for (auto& f : program.functions) {
        visit(f.body);
        shareSamples(f);
    }
}
// The vertex stage does not set what no fragment stage reads.
void dropVaryings(Program& program, bool shared) {
    const auto discards = discarding(program);
    for (auto& f : program.functions) {
        std::function<void(Steps&)> prune = [&](Steps& steps) {
            std::erase_if(steps, [&](const Step& s) {
                if (s.kind != Step::Assign) return false;
                const auto& root = rootOf(*s.target);
                return root.op == Op::Varying && !program.usedVaryings[size_t(root.id)] &&
                       (shared || !program.varyings[size_t(root.id)].shared);
            });
            for (auto& s : steps) {
                prune(s.body);
                prune(s.other);
            }
        };
        prune(f.body);
        clean(f, discards);
    }
    analyze(program);
}
} // namespace

Program specialize(const Program& source, const Options& options, const Selections* channels) {
    Program program = source;
    program.tests.clear();
    if (channels)
        for (auto& u : program.uniforms)
            if (const auto it = channels->find(u.name); isChannel(u.type) && it != channels->end())
                u.image = it->second.image;
    Specializer specializer(source, options, channels);
    for (auto& f : program.functions)
        specializer.run(f);
    const auto discards = discarding(program);
    for (auto& f : program.functions)
        clean(f, discards);
    analyze(program);
    dropVaryings(program, false);
    return program;
}

namespace {
// Finds shared values that a layer reads before anything has set them.
class Handover {
  public:
    // Who set a value: in this pass, or in an earlier pass whose values are gone.
    struct State {
        std::map<std::string, std::string> now{}, lost{};
    };

  private:
    const Program& program;
    State& state;
    using Set = std::set<int>;
    std::optional<Set> leaving;

    [[noreturn]] void fail(Loc at, const std::string& message) const {
        throw std::runtime_error(program.where(at) + ": '" + program.name + "' " + message);
    }
    void read(int id, Loc at, const Set& set) const {
        const auto& s = program.shared[size_t(id)];
        if (set.contains(id)) return;
        if (const auto it = state.lost.find(s.name); it != state.lost.end())
            fail(at, "reads '" + s.name + "' of '" + it->second +
                         "', but a new pass starts in between and only hands on the pixels");
        if (s.value.empty())
            fail(at, "reads '" + s.name +
                         "' before a shader of the stack has set it on every path. "
                         "Give it a default, or put that shader first");
    }
    void look(const NodePtr& node, const Set& set) const {
        each(node, [&](const Node& n) {
            if (n.op == Op::Shared) read(n.id, n.loc, set);
            if (n.op != Op::Call) return;
            for (int id : reachable(program, n.id))
                each(program.functions[size_t(id)].body, [&](const Step& s) {
                    auto inner = [&](const Node& m) {
                        if (m.op == Op::Shared) read(m.id, m.loc, set);
                    };
                    each(s.value, inner);
                    each(s.end, inner);
                    each(s.target, inner);
                });
        });
    }
    // Returns whether the end of the steps can be reached.
    bool walk(const Steps& steps, Set& set) {
        for (const auto& s : steps) {
            look(s.value, set);
            look(s.end, set);
            switch (s.kind) {
            case Step::Assign:
                if (s.target->op != Op::Shared || s.text != "=")
                    look(s.target, set);
                else
                    set.insert(s.target->id);
                break;
            case Step::If: {
                Set first = set, second = set;
                const bool a = walk(s.body, first), b = walk(s.other, second);
                if (!a && !b) return false;
                if (!a)
                    first = second;
                else if (b)
                    std::erase_if(first, [&](int id) { return !second.contains(id); });
                set = std::move(first);
                break;
            }
            case Step::While:
            case Step::For: {
                // The body may not run at all.
                Set inner = set;
                walk(s.body, inner);
                break;
            }
            case Step::Scope:
                if (!walk(s.body, set)) return false;
                break;
            case Step::Return:
                if (!leaving)
                    leaving = set;
                else
                    std::erase_if(*leaving, [&](int id) { return !set.contains(id); });
                return false;
            case Step::Discard:
            case Step::Break:
            case Step::Continue:
                return false;
            default:
                break;
            }
        }
        return true;
    }

  public:
    Handover(const Program& p, State& s) : program(p), state(s) {}
    void run() {
        Set set;
        for (size_t i = 0; i < program.shared.size(); ++i)
            if (state.now.contains(program.shared[i].name)) set.insert(int(i));
        walk(program.functions[size_t(program.layers[0].fragment)].body, set);
        if (leaving)
            for (int id : *leaving)
                state.now.try_emplace(program.shared[size_t(id)].name, program.name);
        // A default of one shader counts for those behind it.
        for (const auto& shared : program.shared)
            if (!shared.value.empty() && !state.lost.contains(shared.name))
                state.now.try_emplace(shared.name, program.name);
        // Also what is set on some paths would be lost in the next pass.
        for (const auto& f : program.functions)
            each(f.body, [&](const Step& s) {
                if (s.kind == Step::Assign && rootOf(*s.target).op == Op::Shared)
                    touched.insert(program.shared[size_t(rootOf(*s.target).id)].name);
            });
    }
    std::set<std::string> touched{};
};

// Adds a shader behind the ones that the program already has.
void append(Program& to, const Program& from, int layer) {
    const int types = int(to.types.size()), constants = int(to.constants.size()),
              uniforms = int(to.uniforms.size()), instances = int(to.instances.size()),
              buffers = int(to.buffers.size()), functions = int(to.functions.size()),
              files = int(to.files.size());
    // Shared values with one name are one value.
    const auto differs = [&](const std::string& name, const std::string& what) {
        throw std::runtime_error("the shaders of this stack do not agree about " + what +
                                 " of the shared value '" + name + "', which '" + from.name +
                                 "' declares too");
    };
    std::vector<int> sharedIds, varyingIds;
    for (auto s : from.shared) {
        s.loc.file += files;
        auto it = std::ranges::find(to.shared, s.name, &Shared::name);
        if (it == to.shared.end()) it = to.shared.insert(it, s);
        if (it->type != s.type) differs(s.name, "the type");
        if (it->value.empty()) it->value = s.value;
        if (!s.value.empty() && it->value != s.value) differs(s.name, "the default");
        sharedIds.push_back(int(it - to.shared.begin()));
    }
    for (auto v : from.varyings) {
        v.layer = layer;
        auto it = to.varyings.end();
        if (v.shared)
            it = std::ranges::find_if(to.varyings, [&](const auto& other) {
                return other.shared && other.name == v.name;
            });
        if (it == to.varyings.end()) it = to.varyings.insert(it, v);
        if (it->type != v.type) differs(v.name, "the type");
        if (it->value.empty()) it->value = v.value;
        if (!v.value.empty() && it->value != v.value) differs(v.name, "the default");
        varyingIds.push_back(int(it - to.varyings.begin()));
    }
    auto type = [&](Type t) { return int(t) >= firstCompound ? Type(int(t) + types) : t; };
    auto params = [&](std::vector<Param> list) {
        for (auto& p : list)
            p.type = type(p.type);
        return list;
    };
    auto node = [&](const NodePtr& source) {
        return source ? rewrite(source,
                                [&](const NodePtr& n) -> NodePtr {
                                    auto copy = std::make_shared<Node>(*n);
                                    copy->type = type(n->type);
                                    copy->loc.file += files;
                                    copy->id += n->op == Op::Constant   ? constants
                                                : n->op == Op::Uniform  ? uniforms
                                                : n->op == Op::Instance ? instances
                                                : n->op == Op::Fetch    ? buffers
                                                : n->op == Op::Count    ? buffers
                                                : n->op == Op::Call     ? functions
                                                                        : 0;
                                    if (n->op == Op::Shared) copy->id = sharedIds[size_t(n->id)];
                                    if (n->op == Op::Varying) copy->id = varyingIds[size_t(n->id)];
                                    return copy;
                                })
                      : source;
    };
    std::function<Steps(Steps)> move = [&](Steps steps) {
        for (auto& s : steps) {
            s.type = type(s.type);
            s.loc.file += files;
            s.target = node(s.target);
            s.value = node(s.value);
            s.end = node(s.end);
            s.body = move(std::move(s.body));
            s.other = move(std::move(s.other));
        }
        return steps;
    };
    for (auto t : from.types) {
        t.element = type(t.element);
        t.fields = params(std::move(t.fields));
        to.types.push_back(std::move(t));
    }
    for (const auto& c : from.constants)
        to.constants.push_back({c.name, type(c.type), node(c.value)});
    for (auto u : from.uniforms) {
        u.layer = layer;
        u.symbol = "u" + (layer ? std::to_string(layer) : std::string()) + "_" + u.name;
        to.uniforms.push_back(std::move(u));
    }
    for (auto b : from.buffers) {
        b.layer = layer;
        b.element = type(b.element);
        b.symbol = "b" + (layer ? std::to_string(layer) : std::string()) + "_" + b.name;
        to.buffers.push_back(std::move(b));
    }
    to.element = type(from.element);
    to.group = from.group;
    to.groups = params(from.groups);
    for (auto i : from.instances) {
        i.layer = layer;
        to.instances.push_back(std::move(i));
    }
    for (auto f : from.functions) {
        f.result = type(f.result);
        f.params = params(std::move(f.params));
        f.loc.file += files;
        f.body = move(std::move(f.body));
        to.functions.push_back(std::move(f));
    }
    for (auto l : from.layers) {
        if (l.vertex >= 0) l.vertex += functions;
        l.fragment += functions;
        to.layers.push_back(std::move(l));
    }
    to.files.insert(to.files.end(), from.files.begin(), from.files.end());
}
void requireVaryings(const Program& program) {
    std::set<int> set;
    for (const auto& f : program.functions)
        each(f.body, [&](const Step& s) {
            if (s.kind == Step::Assign && rootOf(*s.target).op == Op::Varying)
                set.insert(rootOf(*s.target).id);
        });
    for (size_t i = 0; i < program.varyings.size(); ++i) {
        const auto& v = program.varyings[i];
        if (v.shared && program.usedVaryings[i] && v.value.empty() && !set.contains(int(i)))
            throw std::runtime_error("no vertex stage of this stack sets the shared varying '" +
                                     v.name + "'");
    }
}
void limits(const Program& program) {
    int samplers = 0, uniforms = 0, varyings = 0, vectors = 0;
    auto check = [&](int count, int limit, int layer, const std::string& what) {
        if (count > limit)
            throw std::runtime_error("this stack has more than " + std::to_string(limit) + " " + what +
                                     " with the shader '" + program.layers[size_t(layer - program.first)].name + "'");
    };
    int buffers = 0;
    for (const auto& b : program.buffers) {
        if (!b.vertex && !b.fragment) continue;
        check(++buffers, program.group[0] ? maxGroupBuffers : maxBuffers, b.layer, "buffers");
        samplers += !program.group[0];
    }
    for (const auto& u : program.uniforms) {
        if (!u.vertex && !u.fragment) continue;
        const int layer = u.layer;
        check(samplers += isSampler(u.type), maxSamplers, layer, "samplers and buffers");
        check(++uniforms, maxUniforms, layer, "uniforms");
        check(vectors += u.count * (isMatrix(u.type) ? width(u.type) : 1), maxArrayVectors, layer,
              "vectors in arrays");
    }
    for (size_t i = 0; i < program.varyings.size(); ++i)
        check(varyings += program.usedVaryings[i], maxVaryings, program.varyings[i].layer, "varyings");
}
Shader finish(const Program& program) {
    Shader shader;
    shader.name = program.name;
    shader.kind = program.kind;
    shader.uniforms = program.uniforms;
    for (size_t i = 0; i < program.varyings.size(); ++i)
        if (program.usedVaryings[i]) shader.varyings.push_back(program.varyings[i]);
    shader.instances = program.instances;
    shader.buffers = program.buffers;
    shader.element = program.kind == Kind::Kernel ? program.layout(program.element) : std::string();
    shader.many = program.many;
    shader.group = program.group;
    shader.barriers = program.barriers;
    shader.cutout = program.cutout;
    for (const auto& layer : program.layers) {
        shader.texture |= layer.texture;
        shader.vertexStage |= layer.vertex >= 0;
    }
    // A shared varying can have its default without a vertex stage.
    shader.vertexStage |= !shader.varyings.empty();
    // The pixel of the first layer comes from the image too.
    if (program.kind != Kind::Surface) shader.texture |= program.layers[0].pixel;
    emit(program, shader);
    return shader;
}
Cost operator+(Cost a, const Cost& b) {
    return {a.samples + b.samples, a.operations + b.operations, a.open || b.open};
}
class Meter {
    const Program& program;
    // Whole numbers that a call passes on, such as the limit of a loop.
    using Known = std::map<int, double>;
    std::map<std::pair<int, Known>, Cost> functions;
    Known known;

    std::optional<double> number(const NodePtr& node) const {
        if (node->op == Op::Literal && node->type == Type::Int) return node->value[0];
        if (node->op != Op::Local) return {};
        const auto it = known.find(node->id);
        return it == known.end() ? std::nullopt : std::optional(it->second);
    }

  public:
    explicit Meter(const Program& p) : program(p) {}
    Cost value(const NodePtr& node) {
        if (!node) return {};
        Cost total;
        for (const auto& arg : node->args)
            total = total + value(arg);
        if (node->op == Op::Call) {
            Known passed;
            for (size_t i = 0; i < node->args.size(); ++i)
                if (const auto n = number(node->args[i])) passed[int(i)] = *n;
            return total + call(node->id, std::move(passed));
        }
        const bool builtin = node->op == Op::Builtin;
        if ((builtin && Fn(node->id) == Fn::Sample) || node->op == Op::Fetch)
            ++total.samples;
        else if (builtin || node->op == Op::Binary || node->op == Op::Negate || node->op == Op::Not)
            total.operations += std::max(1, components(node->type));
        return total;
    }
    Cost steps(const Steps& list) {
        Cost total;
        for (const auto& s : list) {
            total = total + value(s.value) + value(s.end) + value(s.target);
            const auto body = steps(s.body), other = steps(s.other);
            if (s.kind == Step::If) {
                // A GPU often runs both branches, but the longer one decides at best.
                total = total + Cost{std::max(body.samples, other.samples),
                                     std::max(body.operations, other.operations), body.open || other.open};
            } else if (s.kind == Step::For && number(s.value) && number(s.end)) {
                const double times = std::clamp(*number(s.end) - *number(s.value), 0.0, 1e6);
                auto scaled = [&](int x) { return int(std::min(x * times, 1e9)); };
                total = total + Cost{scaled(body.samples), scaled(body.operations), body.open};
            } else {
                total = total + body;
                total.open |= s.kind == Step::For || s.kind == Step::While;
            }
        }
        return total;
    }
    Cost call(int id, Known passed = {}) {
        if (id < 0) return {};
        const std::pair key(id, passed);
        if (const auto it = functions.find(key); it != functions.end()) return it->second;
        std::swap(known, passed);
        const auto result = steps(program.functions[size_t(id)].body);
        std::swap(known, passed);
        return functions[key] = result;
    }
};
} // namespace
} // namespace ir

std::vector<Shader> stack(std::span<const Layer> layers) {
    if (layers.empty()) throw std::runtime_error("a stack needs a shader");
    if (layers.size() > size_t(maxLayers))
        throw std::runtime_error("a stack holds up to " + std::to_string(maxLayers) + " shaders");
    std::vector<ir::Program> passes;
    const auto kind = layers[0].shader->kind;
    std::string identity, before;
    ir::Handover::State state;
    std::set<std::string> touched;
    std::map<std::string, std::string> writers;
    for (size_t i = 0; i < layers.size(); ++i) {
        const auto& shader = *layers[i].shader;
        const auto program =
            ir::specialize(*shader.program, layers[i].options, &layers[i].channels);
        const auto& layer = program.layers[0];
        const auto& fragment = program.functions[size_t(layer.fragment)];
        if (shader.kind != kind)
            throw std::runtime_error("a stack cannot mix the " + std::string(name(kind)) + " shader '" +
                                     layers[0].shader->name + "' and the " + name(shader.kind) +
                                     " shader '" + shader.name + "'");
        if (kind == Kind::Kernel && layers.size() > 1)
            throw std::runtime_error("a stack cannot hold kernels");
        const bool last = i + 1 == layers.size();
        if (kind == Kind::Surface && !last && fragment.result == Type::Vec4)
            throw std::runtime_error(program.where(fragment.loc) + ": '" + shader.name +
                                     "' returns a final color, so it must be the last in the stack");
        if (i && kind != Kind::Surface && !layer.pixel && !(kind == Kind::Screen && layer.texture))
            throw std::runtime_error((layer.texture ? layer.textureAt : program.where(fragment.loc)) +
                                     ": '" + shader.name + "' would hide the result of '" + before +
                                     "'. Start from input.pixel");
        // Reading other pixels of the earlier result needs that result as an image.
        if (!i || (kind == Kind::Screen && layer.texture)) {
            passes.emplace_back();
            for (const auto& name : touched)
                state.lost[name] = writers[name];
            state.now.clear();
            passes.back().kind = kind;
            passes.back().first = int(i);
        }
        auto& pass = passes.back();
        pass.name += (pass.name.empty() ? "" : " + ") + shader.name;
        ir::Handover handover(program, state);
        handover.run();
        for (const auto& name : handover.touched) {
            touched.insert(name);
            writers[name] = shader.name;
        }
        ir::append(pass, program, int(i));
        before = shader.name;
        identity += shader.key;
        for (const auto& option : shader.options) {
            const auto it = layers[i].options.find(option.name);
            identity += " " + std::to_string(it == layers[i].options.end() ? option.value : it->second);
        }
        for (const auto& [channel, selection] : layers[i].channels)
            identity +=
                " " + channel + "=" + selection.components + std::to_string(selection.image);
        identity += '\n';
    }
    std::vector<Shader> result;
    for (auto& pass : passes) {
        ir::shareImages(pass);
        ir::analyze(pass);
        ir::dropVaryings(pass, true);
        ir::requireVaryings(pass);
        ir::limits(pass);
        auto& shader = result.emplace_back(ir::finish(pass));
        shader.key = layers.size() == 1 ? key(identity)
                                        : key(identity + "pass " + std::to_string(result.size()));
    }
    return result;
}

Shader compile(std::string_view source, const std::string& file, const Reader& read) {
    auto program = std::make_shared<const ir::Program>(check(source, file, read, false));
    const Selections none;
    auto single = ir::specialize(*program, {}, &none);
    ir::shareImages(single);
    ir::dropVaryings(single, true);
    auto shader = ir::finish(single);
    shader.options = program->options;
    std::string all;
    for (const auto& [path, text] : program->sources)
        all += std::to_string(path == file ? 0 : path.size()) + (path == file ? "" : path) + '\0' + text + '\0';
    shader.key = key(all);
    shader.program = std::move(program);
    return shader;
}
void run(const Layer& kernel, const Workload& work, std::span<int32_t> elements) {
    ir::runKernel(ir::specialize(*kernel.shader->program, kernel.options, &kernel.channels), work,
                  elements);
}
void dispatch(const Layer& kernel, const Workload& work, std::array<int, 3> size) {
    ir::runKernel(ir::specialize(*kernel.shader->program, kernel.options, &kernel.channels), work,
                  size);
}
std::vector<std::string> imports(const Shader& shader) {
    std::vector<std::string> result;
    for (const auto& [path, text] : shader.program->sources)
        if (path != shader.program->files[0] && !path.starts_with('<')) result.push_back(path);
    return result;
}
void checkModule(std::string_view source, const std::string& file, const Reader& read) {
    check(source, file, read, true);
}
std::vector<TestResult> test(std::string_view source, const std::string& file, const Reader& read) {
    return ir::runTests(check(source, file, read, isModule(source)));
}
StageCost cost(const Shader& shader, const Options& options) {
    auto program = ir::specialize(*shader.program, options);
    ir::shareImages(program);
    ir::Meter meter(program);
    const auto& layer = program.layers[0];
    StageCost result{meter.call(layer.vertex), meter.call(layer.fragment)};
    if (layer.pixel && program.kind != Kind::Surface) ++result.fragment.samples;
    return result;
}
} // namespace castrel::rksl
