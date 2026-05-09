#include "ir.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <map>
#include <numeric>
#include <optional>
#include <utility>

namespace castrel::rksl {
namespace ir {
namespace {
double round32(double value) {
    return double(float(value));
}
double wrap(int64_t value) {
    return double(int32_t(uint32_t(uint64_t(value))));
}
double determinant(const Values& m, int n) {
    if (n == 1) return m[0];
    double result = 0;
    for (int column = 0; column < n; ++column) {
        Values rest;
        for (int c = 0; c < n; ++c)
            for (int r = 1; r < n && c != column; ++r)
                rest.push_back(m[size_t(c * n + r)]);
        result += (column % 2 ? -1 : 1) * m[size_t(column * n)] * determinant(rest, n - 1);
    }
    return result;
}
Values inverse(const Values& m, int n, std::string& problem) {
    const double whole = determinant(m, n);
    if (whole == 0) problem = "inverse() of a matrix without an inverse";
    Values result(m.size());
    for (int column = 0; column < n; ++column)
        for (int row = 0; row < n; ++row) {
            Values rest;
            for (int c = 0; c < n; ++c)
                for (int r = 0; r < n; ++r)
                    if (c != column && r != row) rest.push_back(m[size_t(c * n + r)]);
            result[size_t(row * n + column)] =
                ((column + row) % 2 ? -1 : 1) * determinant(rest, n - 1) / whole;
        }
    return result;
}

double unary(Fn fn, double x, std::string& problem) {
    auto refuse = [&](const char* text) {
        problem = text;
        return 0.0;
    };
    switch (fn) {
    case Fn::Sin: return std::sin(x);
    case Fn::Cos: return std::cos(x);
    case Fn::Tan: return std::tan(x);
    case Fn::Asin: return std::abs(x) > 1 ? refuse("asin() needs -1 to 1") : std::asin(x);
    case Fn::Acos: return std::abs(x) > 1 ? refuse("acos() needs -1 to 1") : std::acos(x);
    case Fn::Atan: return std::atan(x);
    case Fn::Exp: return std::exp(x);
    case Fn::Exp2: return std::exp2(x);
    case Fn::Log: return x <= 0 ? refuse("log() needs a positive number") : std::log(x);
    case Fn::Log2: return x <= 0 ? refuse("log2() needs a positive number") : std::log2(x);
    case Fn::Sqrt: return x < 0 ? refuse("sqrt() of a negative number") : std::sqrt(x);
    case Fn::InverseSqrt:
        return x <= 0 ? refuse("inverseSqrt() needs a positive number") : 1 / std::sqrt(x);
    case Fn::Floor: return std::floor(x);
    case Fn::Ceil: return std::ceil(x);
    case Fn::Round: return std::floor(round32(x + 0.5));
    case Fn::Trunc: return std::trunc(x);
    case Fn::Fract: return x - std::floor(x);
    case Fn::Saturate: return std::clamp(x, 0.0, 1.0);
    case Fn::Abs: return std::abs(x);
    case Fn::Sign: return x > 0 ? 1 : x < 0 ? -1 : 0;
    default: return refuse("this function needs a GPU");
    }
}
double dot(const Values& a, const Values& b) {
    double sum = 0;
    for (size_t i = 0; i < a.size(); ++i)
        sum += a[i] * b[i];
    return sum;
}
Values builtin(const Node& node, const std::vector<Values>& args, std::string& problem) {
    const auto fn = Fn(node.id);
    const auto type = node.args[0]->type;
    const auto& first = args[0];
    Values result;
    if (fn == Fn::Select) return first[0] != 0 ? args[1] : args[2];
    if (fn >= Fn::Sin && fn <= Fn::Fwidth) {
        for (double x : first)
            result.push_back(unary(fn, x, problem));
        return result;
    }
    // Repeats a single number for every component.
    auto at = [&](size_t arg, size_t i) { return args[arg][args[arg].size() == 1 ? 0 : i]; };
    const size_t size = size_t(node.type == Type::Int ? 1 : components(node.type));
    switch (fn) {
    case Fn::Transpose: {
        const int n = width(type);
        result.resize(first.size());
        for (int c = 0; c < n; ++c)
            for (int r = 0; r < n; ++r)
                result[size_t(r * n + c)] = first[size_t(c * n + r)];
        return result;
    }
    case Fn::Inverse: return inverse(first, width(type), problem);
    case Fn::Determinant: return {determinant(first, width(type))};
    case Fn::Length: return {std::sqrt(dot(first, first))};
    case Fn::Dot: return {dot(first, args[1])};
    case Fn::Normalize: {
        const double length = std::sqrt(dot(first, first));
        if (length == 0) problem = "normalize() of a vector without a length";
        for (double x : first)
            result.push_back(x / length);
        return result;
    }
    case Fn::Distance: {
        for (size_t i = 0; i < first.size(); ++i)
            result.push_back(first[i] - args[1][i]);
        return {std::sqrt(dot(result, result))};
    }
    case Fn::Cross:
        for (size_t i = 0; i < 3; ++i) {
            const size_t j = (i + 1) % 3, k = (i + 2) % 3;
            result.push_back(first[j] * args[1][k] - first[k] * args[1][j]);
        }
        return result;
    case Fn::Reflect: {
        const double d = dot(args[1], first);
        for (size_t i = 0; i < first.size(); ++i)
            result.push_back(first[i] - 2 * d * args[1][i]);
        return result;
    }
    case Fn::Refract: {
        const double d = dot(args[1], first), eta = args[2][0], k = 1 - eta * eta * (1 - d * d);
        for (size_t i = 0; i < first.size(); ++i)
            result.push_back(k < 0 ? 0 : eta * first[i] - (eta * d + std::sqrt(k)) * args[1][i]);
        return result;
    }
    default:
        break;
    }
    for (size_t i = 0; i < size; ++i) {
        const double a = at(0, i), b = at(1, i), c = args.size() > 2 ? at(2, i) : 0;
        double x = 0;
        switch (fn) {
        case Fn::Min: x = std::min(a, b); break;
        case Fn::Max: x = std::max(a, b); break;
        case Fn::Clamp:
            if (b > c) problem = "clamp() needs a lower limit below the upper one";
            x = std::min(std::max(a, b), c);
            break;
        case Fn::Mod:
            if (b == 0) problem = "mod() by zero";
            x = a - b * std::floor(a / b);
            break;
        case Fn::Pow:
            if (a < 0 || (a == 0 && b <= 0)) problem = "pow() of a number that is not positive";
            x = std::pow(a, b);
            break;
        case Fn::Atan2:
            if (a == 0 && b == 0) problem = "atan2() of zero and zero";
            x = std::atan2(a, b);
            break;
        case Fn::Step: x = b < a ? 0 : 1; break;
        case Fn::Mix: x = a * (1 - c) + b * c; break;
        case Fn::Smoothstep: {
            if (a >= b) problem = "smoothstep() needs a first edge below the second one";
            const double t = std::clamp((c - a) / (b - a), 0.0, 1.0);
            x = t * t * (3 - 2 * t);
            break;
        }
        default: problem = "this function needs a GPU";
        }
        result.push_back(x);
    }
    return result;
}
Values binary(const Node& node, const Values& a, const Values& b, std::string& problem) {
    const auto left = node.args[0]->type, right = node.args[1]->type;
    const auto& op = node.text;
    if (op == "&&") return {double(a[0] != 0 && b[0] != 0)};
    if (op == "||") return {double(a[0] != 0 || b[0] != 0)};
    if (op == "==") return {double(a == b)};
    if (op == "!=") return {double(a != b)};
    if (op == "<") return {double(a[0] < b[0])};
    if (op == "<=") return {double(a[0] <= b[0])};
    if (op == ">") return {double(a[0] > b[0])};
    if (op == ">=") return {double(a[0] >= b[0])};
    if (op == "*" && (isMatrix(left) || isMatrix(right)) && left != Type::Float && right != Type::Float) {
        const auto n = size_t(width(isMatrix(left) ? left : right));
        const size_t columns = isMatrix(right) ? n : 1, rows = isMatrix(left) ? n : 1;
        Values result;
        for (size_t c = 0; c < columns; ++c)
            for (size_t r = 0; r < rows; ++r) {
                double sum = 0;
                for (size_t k = 0; k < n; ++k)
                    sum += a[k * rows + r] * b[c * n + k];
                result.push_back(sum);
            }
        return result;
    }
    Values result;
    for (size_t i = 0; i < std::max(a.size(), b.size()); ++i) {
        const double x = a[a.size() == 1 ? 0 : i], y = b[b.size() == 1 ? 0 : i];
        if (node.type == Type::Int) {
            const auto m = int64_t(x), n = int64_t(y);
            if ((op == "/" || op == "%") && !n) {
                problem = "division by zero";
                return {0};
            }
            result.push_back(wrap(op == "+"   ? m + n
                                  : op == "-" ? m - n
                                  : op == "*" ? m * n
                                  : op == "/" ? m / n
                                              : m % n));
            continue;
        }
        if (op == "/" && y == 0) problem = "division by zero";
        result.push_back(op == "+" ? x + y : op == "-" ? x - y : op == "*" ? x * y : x / y);
    }
    return result;
}
Values construct(const Program& program, const Node& node, const std::vector<Values>& args,
                 std::string& problem) {
    const auto type = node.type;
    Values all;
    for (const auto& arg : args)
        all.insert(all.end(), arg.begin(), arg.end());
    if (type == Type::Int) {
        const double whole = std::trunc(all[0]);
        if (std::abs(whole) >= 2147483648.0) problem = "the number does not fit in an Int";
        return {wrap(int64_t(std::clamp(whole, -9e15, 9e15)))};
    }
    if (type == Type::Float || (!isVector(type) && !isMatrix(type))) return all;
    const auto size = size_t(program.size(type));
    if (isMatrix(type) && args.size() == 1 && isMatrix(node.args[0]->type)) {
        const auto n = size_t(width(type)), from = size_t(width(node.args[0]->type));
        Values result;
        for (size_t c = 0; c < n; ++c)
            for (size_t r = 0; r < n; ++r)
                result.push_back(all[c * from + r]);
        return result;
    }
    if (all.size() == size) return all;
    Values result;
    for (size_t i = 0; i < size; ++i)
        result.push_back(isVector(type) || i % size_t(width(type) + 1) == 0 ? all[0] : 0);
    return result;
}
Type root(const Program& program, Type type) {
    const auto* own = program.compound(type);
    return own && own->count ? own->element : type;
}
} // namespace

size_t memberAt(const Program& program, Type owner, int id) {
    size_t at = 0;
    const auto members = program.fields(owner);
    for (int i = 0; i < id; ++i)
        at += size_t(program.extent(members[size_t(i)].type));
    return at;
}
Values apply(const Program& program, const Node& node, const std::vector<Values>& args,
             std::string& problem) {
    Values result;
    switch (node.op) {
    case Op::Construct:
        result = construct(program, node, args, problem);
        break;
    case Op::Negate:
        for (double x : args[0])
            result.push_back(node.type == Type::Int ? wrap(-int64_t(x)) : -x);
        break;
    case Op::Not:
        return {double(args[0][0] == 0)};
    case Op::Binary:
        result = binary(node, args[0], args[1], problem);
        break;
    case Op::Builtin:
        result = builtin(node, args, problem);
        break;
    case Op::Field:
        if (!node.text.empty()) {
            for (char c : node.text)
                result.push_back(args[0][size_t(swizzle(c))]);
        } else {
            const auto at = memberAt(program, node.args[0]->type, node.id);
            result.assign(args[0].begin() + std::ptrdiff_t(at),
                          args[0].begin() + std::ptrdiff_t(at) + program.extent(node.type));
        }
        return result;
    case Op::Index: {
        const auto each = std::ptrdiff_t(program.extent(node.type));
        const auto last = std::ptrdiff_t(args[0].size()) / each - 1;
        const auto at = std::clamp(std::ptrdiff_t(args[1][0]), std::ptrdiff_t(0), last) * each;
        return {args[0].begin() + at, args[0].begin() + at + each};
    }
    default:
        problem = "not a value";
        return {};
    }
    if (root(program, node.type) != Type::Int)
        for (double& x : result) {
            x = round32(x);
            if (!std::isfinite(x) && problem.empty()) problem = "the result is not a finite number";
        }
    return result;
}

namespace {
struct Failure {
    Loc loc;
    std::string message;
};
struct Discarded {
    Loc loc;
};
// Runs functions on the CPU with the numbers of a GPU: 32 bits, and errors for what GPUs
// leave undefined.
class Machine {
    struct Image {
        int width = 1, height = 1;
        Values pixels{1, 1, 1, 1};
        rksl::Picture outside{};
        std::vector<int> writers{};
    };
    const Program& program;
    std::vector<Values> uniforms, varyings, instances, shared;
    Values options;
    std::vector<Values> engine{{0}, {0}, {320, 180}, {0}};
    std::vector<Values> buffers;
    Values texture{0};
    std::vector<Image> pictures{{}};
    std::vector<Values> locals;
    Values returned;
    int64_t budget = 50'000'000;
    int64_t allowance = budget;
    int depth = 0;
    bool discarded = false;

    // Who used a number of a buffer or a workgroup variable last.
    struct Use {
        int who = -1, group = -1, phase = -1;
        bool atomic = false;
    };
    struct Track {
        Use write, read;
    };
    static constexpr int several = -2;
    std::vector<Values> groups;
    std::vector<std::vector<Track>> bufferTracks, groupTracks;
    // The invocation that runs, its workgroup, and what lies between two barriers.
    Use self;
    bool dispatching = false, checking = false;
    std::map<const Step*, bool> waits;
    Values scratch;
    // The scalars that an operation reads or changes, inside a variable.
    struct Place {
        Values* whole;
        std::vector<size_t> at;
        std::vector<Track>* tracks = nullptr;
        // An index outside a buffer reads the nearest element, and writes nothing.
        bool inside = true;
        std::string name{};
    };
    enum Flow { Next, Break, Continue, Return };

    [[noreturn]] static void fail(Loc at, const std::string& message) { throw Failure{at, message}; }
    void spend(Loc at) {
        if (--budget < 0) fail(at, "the test runs for too long");
    }
    Values& storage(const Node& node) {
        const auto id = size_t(node.id);
        switch (node.op) {
        case Op::Local: return locals[id];
        case Op::Uniform: return uniforms[id];
        case Op::Varying: return varyings[id];
        case Op::Instance: return instances[id];
        case Op::Shared:
            return shared[id];
        case Op::Group:
            return groups[id];
        case Op::Engine: return engine[id];
        default: return texture;
        }
    }
    // An image of the game, which can be smooth.
    static Values outside(const Node& node, const rksl::Picture& p, const Values& uv) {
        Values result(size_t(components(node.type)));
        const auto place = [](double x, int size) {
            const double wrapped = x - std::floor(x);
            return wrapped * size;
        };
        const double x = place(uv[0], p.width), y = place(uv[1], p.height);
        const auto add = [&](double px, double py, double weight) {
            const auto wrapInto = [](double v, int size) {
                const auto whole = int(std::floor(v));
                return (whole % size + size) % size;
            };
            const auto* pixel = p.rgba + (size_t(wrapInto(py, p.height)) * size_t(p.width) +
                                          size_t(wrapInto(px, p.width))) *
                                             4;
            for (size_t i = 0; i < result.size(); ++i)
                result[i] += pixel[i] / 255.0 * weight;
        };
        if (!p.smooth)
            add(x, y, 1);
        else {
            const double left = std::floor(x - 0.5), top = std::floor(y - 0.5);
            const double fx = x - 0.5 - left, fy = y - 0.5 - top;
            add(left, top, (1 - fx) * (1 - fy));
            add(left + 1, top, fx * (1 - fy));
            add(left, top + 1, (1 - fx) * fy);
            add(left + 1, top + 1, fx * fy);
        }
        for (double& v : result)
            v = round32(v);
        return result;
    }
    Values fetch(const Node& node, double index) const {
        const auto& all = buffers[size_t(node.id)];
        const auto each = std::ptrdiff_t(program.extent(node.type));
        if (all.empty()) return Values(size_t(each));
        const auto last = std::ptrdiff_t(all.size()) / each - 1;
        const auto at =
            all.begin() + std::clamp(std::ptrdiff_t(index), std::ptrdiff_t(0), last) * each;
        return {at, at + each};
    }
    Values sample(const Node& node, const Values& image, const Values& uv) {
        if (node.args[0]->type == Type::SamplerCube) return {1, 1, 1, 1};
        const auto& picture = pictures[size_t(image[0])];
        auto pixel = [](double x, int size) {
            return std::min(int(std::floor((x - std::floor(x)) * size)), size - 1);
        };
        const auto at = pixel(uv[1], picture.height) * picture.width + pixel(uv[0], picture.width);
        if (picture.outside.rgba) return outside(node, picture.outside, uv);
        const auto from = picture.pixels.begin() + at * 4;
        return {from, from + components(node.type)};
    }
    Values call(const Node& at, int id, std::vector<Values> args) {
        const auto& f = program.functions[size_t(id)];
        if (++depth > 64) fail(at.loc, "calls are nested too deeply");
        std::swap(locals, args);
        returned.clear();
        run(f.body);
        std::swap(locals, args);
        --depth;
        return std::move(returned);
    }
    Values fragment(const Node& node, int id, const std::vector<Values>& args) {
        discarded = false;
        const auto outer = locals;
        const int level = depth;
        try {
            return call(node, id, args);
        } catch (const Discarded&) {
            discarded = true;
            locals = outer;
            depth = level;
            return Values(size_t(program.extent(node.type)));
        }
    }
    Values special(const Node& node, const std::vector<Values>& args) {
        const auto& layer = program.layers[0];
        switch (Fn(node.id)) {
        case Fn::Assert:
            if (args[0][0] == 0) fail(node.loc, "assertion failed" + compared(*node.args[0]));
            return {};
        case Fn::Near: {
            for (size_t i = 0; i < args[0].size(); ++i)
                if (!(std::abs(args[0][i] - args[1][i]) <= args[2][0])) return {0};
            return {1};
        }
        case Fn::Image: {
            const auto w = int(args[0][0]), h = int(args[1][0]);
            if (w < 1 || h < 1 || size_t(w) * size_t(h) * 4 != args[2].size())
                fail(node.loc, "the image needs width * height pixels");
            pictures.push_back({w, h, args[2], {}, {}});
            return {double(pictures.size() - 1)};
        }
        case Fn::Vertex: return call(node, layer.vertex, args);
        case Fn::Dispatch: {
            std::array<int, 3> size{1, 1, 1};
            for (size_t i = 0; i < args.size(); ++i) {
                size[i] = int(args[i][0]);
                if (size[i] < 1) fail(node.loc, "dispatch() needs sizes above zero");
            }
            const auto problem = misfit(program.group, size, program.barriers);
            if (!problem.empty()) fail(node.loc, problem);
            checking = true;
            dispatch(size);
            checking = false;
            return {};
        }
        case Fn::Pixel: {
            const auto& picture = pictures[size_t(args[0][0])];
            const int x = int(args[1][0]), y = int(args[2][0]);
            if (x < 0 || y < 0 || x >= picture.width || y >= picture.height)
                fail(node.loc, "the pixel is outside the image");
            const auto from = picture.pixels.begin() + (std::ptrdiff_t(y) * picture.width + x) * 4;
            return {from, from + 4};
        }
        case Fn::Run: {
            const auto each = std::ptrdiff_t(program.extent(program.element));
            Values result;
            for (std::ptrdiff_t i = 0; i * each < std::ptrdiff_t(args[0].size()); ++i) {
                const auto at = args[0].begin() + i * each;
                const auto next = call(node, layer.fragment, {Values(at, at + each), {double(i)}});
                result.insert(result.end(), next.begin(), next.end());
            }
            return result;
        }
        case Fn::Fragment:
            return fragment(node, layer.fragment, args);
        default: return {double(discarded)};
        }
    }
    void touch(const Place& place, bool writes, bool atomic, Loc loc) {
        if (!checking || !place.tracks || !place.inside) return;
        const auto apart = [&](const Use& other) {
            return other.who != -1 && other.who != self.who && !(atomic && other.atomic) &&
                   (other.group != self.group || other.phase == self.phase);
        };
        for (const auto at : place.at) {
            auto& track = (*place.tracks)[at];
            if (apart(track.write) || (writes && apart(track.read)))
                fail(loc, "two invocations use one number of '" + place.name +
                              "', and at least one changes it. Use an atomic function, or "
                              "barrier() inside a group");
            auto now = self;
            now.atomic = atomic;
            if (writes) track.write = now;
            if (!writes || atomic) {
                const auto& before = track.read;
                const bool others = before.who != -1 && before.who != self.who &&
                                    (before.group != self.group || before.phase == self.phase);
                if (others) {
                    now.who = several;
                    if (before.group != self.group) now.group = several;
                    now.atomic = atomic && before.atomic;
                }
                track.read = now;
            }
        }
    }
    Values atomic(const Node& node) {
        const auto given = int32_t(value(*node.args[1])[0]);
        const auto at = place(*node.args[0]);
        if (!at.inside) return {0};
        touch(at, true, true, node.loc);
        auto& number = (*at.whole)[at.at[0]];
        const auto before = int32_t(number);
        switch (Fn(node.id)) {
        case Fn::AtomicAdd:
            number = int32_t(uint32_t(before) + uint32_t(given));
            break;
        case Fn::AtomicMin:
            number = std::min(before, given);
            break;
        case Fn::AtomicMax:
            number = std::max(before, given);
            break;
        case Fn::AtomicAnd:
            number = before & given;
            break;
        case Fn::AtomicOr:
            number = before | given;
            break;
        case Fn::AtomicXor:
            number = before ^ given;
            break;
        default:
            number = given;
        }
        return {double(before)};
    }
    void store(const Node& node, const std::vector<Values>& args) {
        auto& picture = pictures[size_t(args[0][0])];
        const int x = int(args[1][0]), y = int(args[2][0]);
        if (x < 0 || y < 0 || x >= picture.width || y >= picture.height) return;
        const auto pixel = size_t(y) * size_t(picture.width) + size_t(x);
        if (checking) {
            picture.writers.resize(picture.pixels.size() / 4, -1);
            auto& writer = picture.writers[pixel];
            if (writer != -1 && writer != self.who)
                fail(node.loc, "two invocations store the same pixel");
            writer = self.who;
        }
        for (size_t i = 0; i < 4; ++i)
            picture.pixels[pixel * 4 + i] =
                round32(std::floor(std::clamp(args[3][i], 0.0, 1.0) * 255 + 0.5) / 255);
    }
    // Whether a statement holds a barrier.
    bool waiting(const Step& s) {
        const auto [it, fresh] = waits.emplace(&s, false);
        if (fresh) {
            bool found = s.kind == Step::Evaluate && s.value->op == Op::Builtin &&
                         Fn(s.value->id) == Fn::Barrier;
            for (const auto* list : {&s.body, &s.other})
                for (const auto& inner : *list)
                    found |= waiting(inner);
            waits[&s] = found;
            return found;
        }
        return it->second;
    }
    // Runs statements for a whole group. Every invocation gets to a barrier before the next goes
    // on.
    using Frames = std::vector<std::vector<Values>>;
    template <class F> auto together(Frames& frames, Loc loc, F&& each) {
        std::optional<decltype(each())> result;
        const int first = self.who;
        for (auto& frame : frames) {
            std::swap(locals, frame);
            const auto next = each();
            std::swap(locals, frame);
            ++self.who;
            if (result && *result != next)
                fail(loc, "every invocation of a group takes the same way around a barrier()");
            result = next;
        }
        self.who = first;
        return *result;
    }
    Flow lockstep(const Steps& steps, Frames& frames) {
        size_t last = 0;
        for (size_t i = 0; i < steps.size(); ++i)
            if (waiting(steps[i])) last = i + 1;
        for (size_t i = 0; i < last; ++i)
            if (const auto flow = lockstep(steps[i], frames); flow != Next) return flow;
        if (last == steps.size()) return Next;
        // Nothing waits any more, so the ways may part unless a loop around this has a barrier.
        const Steps rest(steps.begin() + std::ptrdiff_t(last), steps.end());
        if (nested) return together(frames, steps[last].loc, [&] { return run(rest); });
        const int first = self.who;
        for (auto& frame : frames) {
            std::swap(locals, frame);
            run(rest);
            std::swap(locals, frame);
            ++self.who;
        }
        self.who = first;
        return Next;
    }
    int nested = 0;
    Flow lockstep(const Step& s, Frames& frames) {
        if (!waiting(s)) return together(frames, s.loc, [&] { return run(s); });
        const auto body = [&](const Steps& steps) {
            ++nested;
            const auto flow = lockstep(steps, frames);
            --nested;
            return flow;
        };
        const auto test = [&](const NodePtr& node) {
            return together(frames, node->loc, [&] { return value(*node)[0]; });
        };
        switch (s.kind) {
        case Step::Evaluate:
            ++self.phase;
            return Next;
        case Step::If:
            return body(test(s.value) != 0 ? s.body : s.other);
        case Step::While:
            while (test(s.value) != 0) {
                const auto flow = body(s.body);
                if (flow == Break) break;
                if (flow == Return) return flow;
            }
            return Next;
        case Step::For: {
            const double end = test(s.end);
            for (double i = test(s.value); i < end; ++i) {
                for (auto& frame : frames) {
                    std::swap(locals, frame);
                    declare(s.id, {i});
                    std::swap(locals, frame);
                }
                const auto flow = body(s.body);
                if (flow == Break) break;
                if (flow == Return) return flow;
            }
            return Next;
        }
        default:
            return body(s.body);
        }
    }
    void dispatch(const std::array<int, 3>& size) {
        const auto& local = program.group;
        std::array<int, 3> count;
        for (size_t i = 0; i < 3; ++i)
            count[i] = (size[i] + local[i] - 1) / local[i];
        bufferTracks.assign(buffers.size(), {});
        if (checking)
            for (size_t i = 0; i < buffers.size(); ++i)
                if (program.buffers[i].mutates) bufferTracks[i].resize(buffers[i].size());
        for (auto& picture : pictures)
            picture.writers.clear();
        dispatching = true;
        const int per = local[0] * local[1] * local[2];
        const auto& stage = program.functions[size_t(program.layers[0].fragment)];
        const auto outer = locals;
        self = {0, 0, 0};
        for (int gz = 0; gz < count[2]; ++gz)
            for (int gy = 0; gy < count[1]; ++gy)
                for (int gx = 0; gx < count[0]; ++gx, ++self.group, ++self.phase) {
                    groups.clear();
                    groupTracks.clear();
                    for (const auto& item : program.groups) {
                        groups.emplace_back(size_t(program.size(item.type)));
                        groupTracks.emplace_back(checking ? groups.back().size() : 0);
                    }
                    if (!checking) budget = allowance;
                    Frames frames;
                    self.who = self.group * per;
                    const int first = self.who;
                    for (int i = 0; i < per; ++i) {
                        const int x = gx * local[0] + i % local[0],
                                  y = gy * local[1] + i / local[0] % local[1],
                                  z = gz * local[2] + i / local[0] / local[1];
                        if (x >= size[0] || y >= size[1] || z >= size[2]) continue;
                        Values input{double(x + size[0] * (y + size[1] * z)),
                                     double(x),
                                     double(y),
                                     double(z),
                                     double(size[0]),
                                     double(size[1]),
                                     double(size[2]),
                                     double(i),
                                     double(self.group),
                                     round32((x + 0.5) / size[0]),
                                     round32((y + 0.5) / size[1])};
                        if (program.barriers) {
                            frames.push_back({std::move(input)});
                            continue;
                        }
                        self.who = first + i;
                        locals.assign(1, std::move(input));
                        run(stage.body);
                    }
                    self.who = first;
                    if (program.barriers) lockstep(stage.body, frames);
                }
        locals = outer;
        dispatching = false;
    }
    static std::string show(const Values& values) {
        std::string result;
        for (double x : values) {
            char text[32];
            std::snprintf(text, sizeof(text), "%.6g", x);
            result += (result.empty() ? "" : ", ") + std::string(text);
        }
        return values.size() == 1 ? result : "(" + result + ")";
    }
    // Both sides of a failed comparison.
    std::string compared(const Node& node) {
        const bool near = node.op == Op::Builtin && Fn(node.id) == Fn::Near;
        if (!near && (node.op != Op::Binary || node.text == "&&" || node.text == "||")) return {};
        const auto left = show(value(*node.args[0])), right = show(value(*node.args[1]));
        return ": " + left + (near ? " is not near " + right : " " + node.text + " " + right + " is false");
    }

  public:
    explicit Machine(const Program& p) : program(p) {
        for (const auto& u : p.uniforms)
            uniforms.push_back(isSampler(u.type) || u.type == Type::Target ? Values{0} : u.value);
        for (const auto& v : p.varyings)
            varyings.push_back(v.value.empty() ? Values(size_t(components(v.type))) : v.value);
        for (const auto& s : p.shared)
            shared.push_back(s.value.empty() ? Values(size_t(components(s.type))) : s.value);
        for (const auto& i : p.instances)
            instances.push_back(i.value);
        for (const auto& o : p.options)
            options.push_back(o.value);
        buffers.resize(p.buffers.size());
    }
    static double decode(char kind, int32_t bits) {
        return kind == 'f'   ? double(std::bit_cast<float>(bits))
               : kind == 'b' ? double(bits != 0)
                             : double(bits);
    }
    static size_t stride(const std::string& layout) { return (layout.size() + 3) / 4 * 4; }
    static Values decode(const std::string& layout, std::span<const int32_t> data) {
        Values result;
        for (size_t at = 0; at < data.size(); at += stride(layout))
            for (size_t i = 0; i < layout.size(); ++i)
                result.push_back(decode(layout[i], data[at + i]));
        return result;
    }
    void kernel(const Workload& work, std::array<int, 3> size) {
        prepare(work);
        for (size_t i = 0; i < program.uniforms.size(); ++i) {
            const auto& u = program.uniforms[i];
            if (u.type != Type::Target) continue;
            const auto it = work.targets.find(u.name);
            if (it == work.targets.end()) continue;
            const auto& [w, h, rgba] = it->second;
            Image image{w, h, Values(size_t(w) * size_t(h) * 4)};
            for (size_t k = 0; k < image.pixels.size(); ++k)
                image.pixels[k] = rgba[k] / 255.0;
            uniforms[i] = {double(pictures.size())};
            pictures.push_back(std::move(image));
        }
        dispatch(size);
        for (size_t i = 0; i < program.uniforms.size(); ++i)
            if (const auto it = work.targets.find(program.uniforms[i].name);
                it != work.targets.end()) {
                const auto& pixels = pictures[size_t(uniforms[i][0])].pixels;
                for (size_t k = 0; k < pixels.size(); ++k)
                    it->second.rgba[k] = uint8_t(pixels[k] * 255 + 0.5);
            }
        for (size_t i = 0; i < program.buffers.size(); ++i) {
            const auto& b = program.buffers[i];
            const auto it = work.buffers.find(b.name);
            if (!b.mutates || it == work.buffers.end()) continue;
            for (size_t k = 0; k < buffers[i].size(); ++k)
                it->second[k / b.layout.size() * stride(b.layout) + k % b.layout.size()] =
                    encode(b.layout[k % b.layout.size()], buffers[i][k]);
        }
    }
    static int32_t encode(char kind, double number) {
        return kind == 'f' ? std::bit_cast<int32_t>(float(number)) : int32_t(number);
    }
    void prepare(const Workload& work) {
        engine = {{round32(work.time)}, {round32(work.delta)}, {work.width, work.height}, {0}};
        for (size_t i = 0; i < program.uniforms.size(); ++i) {
            const auto& u = program.uniforms[i];
            if (isSampler(u.type)) {
                const auto it = work.images.find(u.name);
                if (it == work.images.end() || !it->second.rgba) continue;
                uniforms[i] = {double(pictures.size())};
                pictures.push_back({it->second.width, it->second.height, {}, it->second, {}});
            } else if (const auto it = work.uniforms.find(u.name);
                       it != work.uniforms.end() && it->second.size() == u.value.size()) {
                uniforms[i] = it->second;
                for (double& x : uniforms[i])
                    x = round32(x);
            }
        }
        for (size_t i = 0; i < program.buffers.size(); ++i)
            if (const auto it = work.buffers.find(program.buffers[i].name);
                it != work.buffers.end())
                buffers[i] = decode(program.buffers[i].layout, it->second);
    }
    void kernel(const Workload& work, std::span<int32_t> elements) {
        prepare(work);
        const auto layout = program.layout(program.element);
        const auto step = stride(layout);
        Node at{Op::Call, program.element};
        for (size_t i = 0; i * step < elements.size(); ++i) {
            const auto own = elements.subspan(i * step, step);
            budget = allowance;
            const auto next =
                call(at, program.layers[0].fragment, {decode(layout, own), {double(i)}});
            for (size_t k = 0; k < layout.size(); ++k)
                own[k] = encode(layout[k], next[k]);
        }
    }
    void test(const Function& f) {
        locals.clear();
        try {
            run(f.body);
        } catch (const Discarded& d) {
            fail(d.loc, "a test can only reach discard through fragment()");
        }
    }
    Values value(const Node& node) {
        spend(node.loc);
        if (dispatching && (node.op == Op::Fetch || node.op == Op::Group || node.op == Op::Field ||
                            node.op == Op::Index)) {
            const auto from = rootOf(node).op;
            if (from == Op::Fetch || from == Op::Group) {
                const auto at = place(node);
                touch(at, false, false, node.loc);
                Values result;
                for (const auto i : at.at)
                    result.push_back((*at.whole)[i]);
                return result;
            }
        }
        switch (node.op) {
        case Op::Literal: return node.value;
        case Op::Constant: return value(*program.constants[size_t(node.id)].value);
        case Op::Option: return {options[size_t(node.id)]};
        case Op::Local:
        case Op::Uniform:
        case Op::Texture:
        case Op::Varying:
        case Op::Instance:
        case Op::Shared:
        case Op::Group:
        case Op::Engine: return storage(node);
        case Op::Count:
            return {double(buffers[size_t(node.id)].size()) /
                    program.extent(program.buffers[size_t(node.id)].element)};
        case Op::Fetch:
            return fetch(node, value(*node.args[0])[0]);
        case Op::Binary:
            if (node.text == "&&" || node.text == "||") {
                const bool left = value(*node.args[0])[0] != 0;
                return left == (node.text == "||") ? Values{double(left)} : value(*node.args[1]);
            }
            break;
        case Op::Builtin:
            if (Fn(node.id) == Fn::Select)
                return value(*node.args[value(*node.args[0])[0] != 0 ? 1 : 2]);
            if (Fn(node.id) >= Fn::AtomicAdd && Fn(node.id) < Fn::Store) return atomic(node);
            break;
        default: break;
        }
        std::vector<Values> args;
        for (const auto& arg : node.args)
            args.push_back(value(*arg));
        if (node.op == Op::Call) return call(node, node.id, std::move(args));
        if (node.op == Op::Builtin) {
            if (Fn(node.id) == Fn::Store) {
                store(node, args);
                return {};
            }
            if (Fn(node.id) >= Fn::Assert) return special(node, args);
            if (Fn(node.id) == Fn::Sample) return sample(node, args[0], args[1]);
            if (Fn(node.id) == Fn::TextureSize) {
                const auto& picture = pictures[size_t(args[0][0])];
                return {double(picture.width), double(picture.height)};
            }
        }
        std::string problem;
        auto result = apply(program, node, args, problem);
        if (!problem.empty()) fail(node.loc, problem);
        return result;
    }

  private:
    // The scalars that an operation reads or changes.
    Place place(const Node& node) {
        if (node.op == Op::Fetch) {
            const auto id = size_t(node.id);
            const auto index = value(*node.args[0])[0];
            const auto each = size_t(program.extent(node.type));
            const auto count = buffers[id].size() / each;
            Place result{&buffers[id], std::vector<size_t>(each)};
            result.inside = index >= 0 && index < double(count);
            result.name = program.buffers[id].name;
            if (id < bufferTracks.size() && !bufferTracks[id].empty())
                result.tracks = &bufferTracks[id];
            size_t start = 0;
            if (count)
                start = size_t(std::clamp(index, 0.0, double(count) - 1)) * each;
            else {
                scratch.assign(each, 0);
                result.whole = &scratch;
            }
            std::iota(result.at.begin(), result.at.end(), start);
            return result;
        }
        if (node.op != Op::Field && node.op != Op::Index) {
            auto& whole = storage(node);
            Place result{&whole, std::vector<size_t>(whole.size())};
            std::iota(result.at.begin(), result.at.end(), 0);
            if (node.op == Op::Group) {
                result.tracks = &groupTracks[size_t(node.id)];
                result.name = program.groups[size_t(node.id)].name;
            }
            return result;
        }
        auto result = place(*node.args[0]);
        const auto from = std::exchange(result.at, {});
        if (!node.text.empty()) {
            for (char c : node.text)
                result.at.push_back(from[size_t(swizzle(c))]);
            return result;
        }
        const auto each = size_t(program.extent(node.type));
        size_t start = 0;
        if (node.op == Op::Field) start = memberAt(program, node.args[0]->type, node.id);
        else {
            const auto last = double(from.size() / each) - 1;
            start = size_t(std::clamp(value(*node.args[1])[0], 0.0, last)) * each;
        }
        const auto first = from.begin() + std::ptrdiff_t(start);
        result.at.assign(first, first + std::ptrdiff_t(each));
        return result;
    }
    void assign(const Step& s) {
        auto next = value(*s.value);
        if (s.text != "=") {
            Node combined{Op::Binary, s.target->type, s.loc, -1, s.text.substr(0, 1), {s.target, s.value}};
            std::string problem;
            next = apply(program, combined, {value(*s.target), next}, problem);
            if (!problem.empty()) fail(s.loc, problem);
        }
        if (s.target->op == Op::Buffer) {
            buffers[size_t(s.target->id)] = std::move(next);
            return;
        }
        if (s.target->op == Op::Option) {
            const auto& option = program.options[size_t(s.target->id)];
            if (next[0] < option.low || next[0] > option.high)
                fail(s.loc, "the option '" + option.name + "' goes from " + std::to_string(option.low) +
                                " to " + std::to_string(option.high));
            options[size_t(s.target->id)] = next[0];
            return;
        }
        const auto to = place(*s.target);
        if (!to.inside) return;
        touch(to, true, false, s.loc);
        for (size_t i = 0; i < to.at.size(); ++i)
            (*to.whole)[to.at[i]] = next[i];
    }
    void declare(int id, Values value) {
        if (locals.size() <= size_t(id)) locals.resize(size_t(id) + 1);
        locals[size_t(id)] = std::move(value);
    }
    Flow run(const Steps& steps) {
        for (const auto& s : steps)
            if (const auto flow = run(s); flow != Next) return flow;
        return Next;
    }
    Flow run(const Step& s) {
        spend(s.loc);
        switch (s.kind) {
        case Step::Declare: declare(s.id, value(*s.value)); return Next;
        case Step::Assign: assign(s); return Next;
        case Step::Evaluate: value(*s.value); return Next;
        case Step::If: return run(value(*s.value)[0] != 0 ? s.body : s.other);
        case Step::While:
            while (value(*s.value)[0] != 0) {
                const auto flow = run(s.body);
                if (flow == Break) break;
                if (flow == Return) return flow;
            }
            return Next;
        case Step::For: {
            const auto end = value(*s.end)[0];
            for (double i = value(*s.value)[0]; i < end; ++i) {
                declare(s.id, {i});
                const auto flow = run(s.body);
                if (flow == Break) break;
                if (flow == Return) return flow;
            }
            return Next;
        }
        case Step::Return:
            returned = s.value ? value(*s.value) : Values{};
            return Return;
        case Step::Break: return Break;
        case Step::Continue: return Continue;
        case Step::Discard: throw Discarded{s.loc};
        case Step::Scope: return run(s.body);
        }
        return Next;
    }
};
} // namespace

void runKernel(const Program& program, const Workload& work, std::span<int32_t> elements) {
    try {
        Machine(program).kernel(work, elements);
    } catch (const Failure& failure) {
        throw std::runtime_error(program.where(failure.loc) + ": " + failure.message);
    }
}
void runKernel(const Program& program, const Workload& work, std::array<int, 3> size) {
    try {
        Machine(program).kernel(work, size);
    } catch (const Failure& failure) {
        throw std::runtime_error(program.where(failure.loc) + ": " + failure.message);
    }
}
std::vector<TestResult> runTests(const Program& checked) {
    auto program = checked;
    if (program.group[0]) analyze(program);
    std::vector<TestResult> results;
    for (const auto& f : program.tests) {
        TestResult result{f.name, program.files[size_t(f.loc.file)], f.loc.line, f.loc.column, {}};
        try {
            Machine(program).test(f);
        } catch (const Failure& failure) {
            result.file = program.files[size_t(failure.loc.file)];
            result.line = failure.loc.line;
            result.column = failure.loc.column;
            result.error = failure.message;
        }
        results.push_back(std::move(result));
    }
    return results;
}
} // namespace ir
} // namespace castrel::rksl
