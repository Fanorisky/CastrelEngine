#pragma once
#include "rksl.hpp"
#include <optional>

// The typed form of a shader. The checker creates it, and later steps make changed copies.
namespace castrel::rksl {
struct Loc {
    int line = 1, column = 1;
    int file = 0;
};
namespace ir {
enum class Op {
    Literal,
    Local,
    Constant,
    Uniform,
    Texture, // The image that the engine binds.
    Varying,
    Option,
    Instance,
    Shared,
    Fetch,  // An element of a buffer.
    Count,  // The length of a buffer.
    Buffer, // All of it, only in tests.
    Group,  // A variable that the invocations of a workgroup share.
    Engine,
    Field, // A member, or components of a vector.
    Index,
    Construct,
    Call,
    Builtin,
    Negate,
    Not,
    Binary,
};
enum class Fn {
    Sample,
    TextureSize,
    Transpose,
    Inverse,
    Determinant,
    Select,
    Sin,
    Cos,
    Tan,
    Asin,
    Acos,
    Atan,
    Exp,
    Exp2,
    Log,
    Log2,
    Sqrt,
    InverseSqrt,
    Floor,
    Ceil,
    Round,
    Trunc,
    Fract,
    Saturate,
    Abs,
    Sign,
    Ddx,
    Ddy,
    Fwidth,
    Length,
    Normalize,
    Dot,
    Distance,
    Reflect,
    Cross,
    Refract,
    Min,
    Max,
    Clamp,
    Mod,
    Pow,
    Atan2,
    Step,
    Mix,
    Smoothstep,
    AtomicAdd,
    AtomicMin,
    AtomicMax,
    AtomicAnd,
    AtomicOr,
    AtomicXor,
    AtomicExchange,
    Store,
    Barrier,
    // Only for tests.
    Assert,
    Near,
    Image,
    Vertex,
    Fragment,
    Discarded,
    Run,
    Dispatch,
    Pixel,
};
enum EngineValue { Time, Delta, Canvas, Object };

struct Node;
using NodePtr = std::shared_ptr<const Node>;
struct Node {
    Op op;
    Type type = Type::Void;
    Loc loc{};
    // The variable, function, builtin or field that this node means.
    int id = -1;
    // The name of a local, the letters of a component selection, or an operator.
    std::string text{};
    std::vector<NodePtr> args{};
    // All scalars of a literal. Structs and arrays store their parts one after another.
    std::vector<double> value{};
    // An integer literal that becomes a Float where one is needed.
    bool flexible = false;
};
struct Step;
using Steps = std::vector<Step>;
struct Step {
    enum Kind { Declare, Assign, Evaluate, If, While, For, Return, Break, Continue, Discard, Scope };
    Kind kind;
    Loc loc{};
    int id = -1;
    // The name of the variable, or the operator of a combined assignment.
    std::string text{};
    bool mutates = false;
    Type type = Type::Void;
    NodePtr target{}, value{}, end{};
    Steps body{}, other{};
};
struct Param {
    std::string name;
    Type type;
    Loc loc{};
};
struct Function {
    std::string name;
    Loc loc{};
    // Parameters are the first locals.
    std::vector<Param> params{};
    Type result = Type::Void;
    Steps body{};
};
struct Constant {
    std::string name;
    Type type;
    NodePtr value;
};
// A value that the layers of a stack hand on, matched by name.
struct Shared {
    std::string name;
    Type type;
    // Empty when an earlier layer has to set it.
    std::vector<double> value{};
    Loc loc{};
};
struct Compound {
    std::string name;
    // Zero for structs.
    int count = 0;
    Type element = Type::Void;
    std::vector<Param> fields{};
};
struct LayerInfo {
    std::string name;
    int vertex = -1, fragment = -1;
    // Reads the image, or the result that comes before the layer.
    bool texture = false, pixel = false;
    std::string textureAt{};
};
struct Program {
    std::vector<std::string> files;
    // Every source by its path, for artifacts.
    std::map<std::string, std::string> sources{};
    std::string name{};
    Kind kind = Kind::Sprite;
    std::vector<Compound> types{};
    std::vector<Constant> constants{};
    std::vector<rksl::Uniform> uniforms{};
    std::vector<rksl::Varying> varyings{};
    std::vector<Shared> shared{};
    std::vector<rksl::Option> options{};
    std::vector<rksl::Instance> instances{};
    std::vector<rksl::Buffer> buffers{};
    // What a kernel changes.
    Type element = Type::Void;
    std::array<int, 3> group{};
    bool barriers = false;
    std::vector<Param> groups{};
    std::vector<bool> usedGroups{};
    bool many = false;
    std::vector<Function> functions{};
    std::vector<LayerInfo> layers{};
    std::vector<Function> tests{};
    bool cutout = false;
    // The position of the first layer in its stack.
    int first = 0;
    // Which varyings and instance values a stage reads.
    std::vector<bool> usedVaryings{}, usedInstances{};

    std::string called(Type) const;
    // Scalars in a value, or zero for what a variable cannot hold.
    int size(Type) const;
    // The same, including stage interfaces and surfaces. A sampler counts as one.
    int extent(Type) const;
    // One letter for every scalar, as in rksl::Buffer.
    std::string layout(Type) const;
    const Compound* compound(Type) const;
    std::vector<Param> fields(Type) const;
    std::string where(Loc at) const;
};

NodePtr literal(Type, std::vector<double>, Loc = {});
using Values = std::vector<double>;
// The value of an operation on known values. Sets the problem where GPUs may differ.
Values apply(const Program&, const Node&, const std::vector<Values>& args, std::string& problem);
// Replaces everything that is known by its value.
NodePtr fold(const Program&, const NodePtr&);
// Fixes the options, removes what they switch off, and finds out what each stage needs.
Program specialize(const Program&, const Options&, const Selections* = nullptr);
void analyze(Program&);
void emit(const Program&, Shader&);
std::vector<TestResult> runTests(const Program&);
void runKernel(const Program&, const Workload&, std::span<int32_t> elements);
void runKernel(const Program&, const Workload&, std::array<int, 3> size);
// Where a member starts, counted in scalars.
size_t memberAt(const Program&, Type owner, int id);
// The variable that a place such as list[i].x belongs to.
const Node& rootOf(const Node& target);
} // namespace ir

[[noreturn]] inline void fail(const std::string& file, Loc at, const std::string& message) {
    throw Error(file, at.line, at.column, message);
}
constexpr int firstCompound = 64;
constexpr bool isVector(Type t) {
    return t == Type::Vec2 || t == Type::Vec3 || t == Type::Vec4;
}
constexpr bool isMatrix(Type t) {
    return t == Type::Mat2 || t == Type::Mat3 || t == Type::Mat4;
}
constexpr bool isFloating(Type t) {
    return t == Type::Float || isVector(t);
}
int width(Type);
Type vectorOf(int size);
int swizzle(char component);
std::optional<Type> typeNamed(std::string_view name);
} // namespace castrel::rksl
