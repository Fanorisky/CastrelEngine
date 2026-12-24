#include "ir.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>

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
// The first scalar of a member inside its owner.
size_t memberAt(const Program& program, Type owner, int id) {
    size_t at = 0;
    const auto members = program.fields(owner);
    for (int i = 0; i < id; ++i)
        at += size_t(program.extent(members[size_t(i)].type));
    return at;
}
Type root(const Program& program, Type type) {
    const auto* own = program.compound(type);
    return own && own->count ? own->element : type;
}
} // namespace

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
        case Op::Shared: return shared[id];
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
                                          size_t(wrapInto(px, p.width))) * 4;
            for (size_t i = 0; i < result.size(); ++i)
                result[i] += pixel[i] / 255.0 * weight;
        };
        if (!p.smooth) add(x, y, 1);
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
        const auto at = all.begin() + std::clamp(std::ptrdiff_t(index), std::ptrdiff_t(0), last) * each;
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
            pictures.push_back({w, h, args[2], {}});
            return {double(pictures.size() - 1)};
        }
        case Fn::Vertex: return call(node, layer.vertex, args);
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
            uniforms.push_back(isSampler(u.type) ? Values{0} : u.value);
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
        return kind == 'f' ? double(std::bit_cast<float>(bits)) : kind == 'b' ? double(bits != 0) : double(bits);
    }
    static size_t stride(const std::string& layout) { return (layout.size() + 3) / 4 * 4; }
    static Values decode(const std::string& layout, std::span<const int32_t> data) {
        Values result;
        for (size_t at = 0; at < data.size(); at += stride(layout))
            for (size_t i = 0; i < layout.size(); ++i)
                result.push_back(decode(layout[i], data[at + i]));
        return result;
    }
    void kernel(const Workload& work, std::span<int32_t> elements) {
        engine = {{round32(work.time)}, {round32(work.delta)}, {work.width, work.height}, {0}};
        for (size_t i = 0; i < program.uniforms.size(); ++i) {
            const auto& u = program.uniforms[i];
            if (isSampler(u.type)) {
                const auto it = work.images.find(u.name);
                if (it == work.images.end() || !it->second.rgba) continue;
                uniforms[i] = {double(pictures.size())};
                pictures.push_back({it->second.width, it->second.height, {}, it->second});
            } else if (const auto it = work.uniforms.find(u.name);
                       it != work.uniforms.end() && it->second.size() == u.value.size()) {
                uniforms[i] = it->second;
                for (double& x : uniforms[i])
                    x = round32(x);
            }
        }
        for (size_t i = 0; i < program.buffers.size(); ++i)
            if (const auto it = work.buffers.find(program.buffers[i].name); it != work.buffers.end())
                buffers[i] = decode(program.buffers[i].layout, it->second);
        const auto layout = program.layout(program.element);
        const auto step = stride(layout);
        Node at{Op::Call, program.element};
        for (size_t i = 0; i * step < elements.size(); ++i) {
            const auto own = elements.subspan(i * step, step);
            budget = allowance;
            const auto next = call(at, program.layers[0].fragment, {decode(layout, own), {double(i)}});
            for (size_t k = 0; k < layout.size(); ++k)
                own[k] = layout[k] == 'f' ? std::bit_cast<int32_t>(float(next[k])) : int32_t(next[k]);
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
        case Op::Engine: return storage(node);
        case Op::Count:
            return {double(buffers[size_t(node.id)].size()) /
                    program.extent(program.buffers[size_t(node.id)].element)};
        case Op::Fetch: return fetch(node, value(*node.args[0])[0]);
        case Op::Binary:
            if (node.text == "&&" || node.text == "||") {
                const bool left = value(*node.args[0])[0] != 0;
                return left == (node.text == "||") ? Values{double(left)} : value(*node.args[1]);
            }
            break;
        case Op::Builtin:
            if (Fn(node.id) == Fn::Select)
                return value(*node.args[value(*node.args[0])[0] != 0 ? 1 : 2]);
            break;
        default: break;
        }
        std::vector<Values> args;
        for (const auto& arg : node.args)
            args.push_back(value(*arg));
        if (node.op == Op::Call) return call(node, node.id, std::move(args));
        if (node.op == Op::Builtin) {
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
    // The scalars that an assignment changes, as places inside a variable.
    std::pair<Values*, std::vector<size_t>> place(const Node& node) {
        if (node.op != Op::Field && node.op != Op::Index) {
            auto& whole = storage(node);
            std::vector<size_t> all(whole.size());
            for (size_t i = 0; i < all.size(); ++i)
                all[i] = i;
            return {&whole, all};
        }
        auto [whole, from] = place(*node.args[0]);
        std::vector<size_t> result;
        if (!node.text.empty()) {
            for (char c : node.text)
                result.push_back(from[size_t(swizzle(c))]);
            return {whole, result};
        }
        const auto each = size_t(program.extent(node.type));
        size_t start = 0;
        if (node.op == Op::Field) start = memberAt(program, node.args[0]->type, node.id);
        else {
            const auto last = double(from.size() / each) - 1;
            start = size_t(std::clamp(value(*node.args[1])[0], 0.0, last)) * each;
        }
        const auto first = from.begin() + std::ptrdiff_t(start);
        return {whole, {first, first + std::ptrdiff_t(each)}};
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
        auto [whole, places] = place(*s.target);
        for (size_t i = 0; i < places.size(); ++i)
            (*whole)[places[i]] = next[i];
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
std::vector<TestResult> runTests(const Program& program) {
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
