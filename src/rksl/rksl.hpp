#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// The compiler for the Rook Shading Language. It has no graphics dependencies.
namespace castrel::rksl {
// Changes whenever the same source can produce different output.
constexpr int version = 3;

enum class Kind { Sprite, Surface, Screen, Kernel };
enum class Profile { GLSL330, GLSLES300 };
// Larger values stand for the structs and arrays of one program.
enum class Type {
    Void,
    Bool,
    Int,
    Float,
    Vec2,
    Vec3,
    Vec4,
    Mat2,
    Mat3,
    Mat4,
    Sampler2D,
    SamplerCube,
    // One to three components of an image, which the game chooses.
    Channel,
    Channel2,
    Channel3,
    Target, // An image that a kernel writes.
    // Stage interfaces.
    SpriteVertex,
    SpriteInput,
    SurfaceVertex,
    SurfaceInput,
    ScreenInput,
    Surface,
    ComputeInput,
};
const char* name(Type);
const char* name(Kind);
// Scalars in a value, or zero for samplers and interfaces.
int components(Type);
constexpr bool isSampler(Type type) {
    return type >= Type::Sampler2D && type <= Type::Channel3;
}
constexpr bool isChannel(Type type) {
    return type >= Type::Channel && type <= Type::Channel3;
}

struct Error : std::runtime_error {
    std::string file, text;
    int line, column;
    Error(const std::string& file, int line, int column, const std::string& message);
};

struct Uniform {
    std::string name;
    // The type of one element for arrays.
    Type type;
    // Column-major for matrices. Empty for samplers.
    std::vector<double> value;
    bool vertex = false, fragment = false;
    int line = 0;
    // The number of array elements, or zero.
    int count = 0;
    // The shader of a stack that owns the value, and the name in the generated code.
    int layer = 0;
    std::string symbol{};
    // Channels with the same number read the same image.
    int image = 0;
};
struct Varying {
    std::string name;
    Type type;
    int layer = 0;
    // One value for every shader of a stack that declares the name.
    bool shared = false;
    std::vector<double> value{};
};
// A Bool or Int that is fixed when the GPU program is made.
struct Option {
    std::string name;
    Type type;
    int value = 0, low = 0, high = 1;
    int line = 0;
};
// A value that every drawn object has for itself.
struct Instance {
    std::string name;
    Type type;
    std::vector<double> value;
    // Where the value lives in the vectors of the program.
    int slot = 0, offset = 0;
    int layer = 0;
    int line = 0;
};
// Elements that kernels calculate. Each one starts at a new group of four numbers.
struct Buffer {
    std::string name;
    // The numbers of an element: f for Float, i for Int and b for Bool.
    std::string layout;
    Type element = Type::Void;
    int layer = 0;
    int line = 0;
    bool vertex = false, fragment = false;
    std::string symbol{};
    // Whether a kernel changes it with assignments.
    bool mutates = false;
};
struct Source {
    // Kernels only have a vertex stage, whose outputs are captured.
    std::string vertex, fragment;
    // The fragment stage of the shadow pass. Only surface shaders have one.
    std::string depth;
    // The only stage of a kernel with workgroups. It needs GLSL 4.30 or ES 3.10.
    std::string compute{};
};
namespace ir {
struct Program;
}
struct Shader {
    std::string name;
    Kind kind = Kind::Sprite;
    // Identifies the source text and the compiler version.
    std::string key;
    std::vector<Uniform> uniforms;
    std::vector<Varying> varyings;
    std::vector<Option> options;
    std::vector<Instance> instances;
    std::vector<Buffer> buffers;
    // The numbers of the elements that a kernel changes.
    std::string element;
    // The size of a workgroup. Zero for kernels that work without compute shaders.
    std::array<int, 3> group{};
    // Whether the invocations of a group wait for each other.
    bool barriers = false;
    // Whether a stage asks which one of many copies it draws.
    bool many = false;
    // Whether a stage reads the image that the engine binds.
    bool texture = false;
    bool vertexStage = false;
    // Whether the fragment stage decides about visibility, which shadows must repeat.
    bool cutout = false;
    Source glsl330, gles300;
    // The checked program before options are fixed.
    std::shared_ptr<const ir::Program> program{};
    const Source& source(Profile profile) const {
        return profile == Profile::GLSL330 ? glsl330 : gles300;
    }
    const Uniform* find(std::string_view uniform) const;
    const Option* option(std::string_view option) const;
    const Instance* instance(std::string_view instance) const;
    const Buffer* buffer(std::string_view buffer) const;
};

constexpr int maxSamplers = 8, maxVaryings = 8, maxUniforms = 64, maxInstanceVectors = 4;
constexpr int maxArrayVectors = 128, maxLayers = 8;
constexpr int maxBuffers = 2, maxElementVectors = 8;
// What every ES 3.1 driver offers to a compute shader.
constexpr int maxGroupBuffers = 4, maxTargets = 4, maxGroupSize = 128, maxGroupNumbers = 4096;
// Buffers reach the stages as images of this width.
constexpr int bufferWidth = 2048;
// Returns the text of an imported file. The path is relative to where the shader's path starts.
using Reader = std::function<std::string(const std::string& path)>;
using Options = std::map<std::string, int, std::less<>>;

std::string key(std::string_view source);
Shader compile(std::string_view source, const std::string& file, const Reader& = {});
// The files that a shader imports, for tools that watch them.
std::vector<std::string> imports(const Shader&);
// Checks a file that holds a module, not a shader.
bool isModule(std::string_view source);
void checkModule(std::string_view source, const std::string& file, const Reader& = {});

// The source of a module that comes with RKSL. Empty for other names.
std::string_view library(std::string_view name);

// Which components a channel reads, such as "a" or "rg", and a number for its image.
struct Selection {
    std::string components;
    int image = 0;
};
using Selections = std::map<std::string, Selection, std::less<>>;
struct Layer {
    const Shader* shader;
    Options options{};
    // Channels without an image are 1.
    Selections channels{};
};
// Joins shaders so that each one continues with the result of the one before. Screen shaders
// that read other pixels of that result need a pass of their own, so there may be several.
std::vector<Shader> stack(std::span<const Layer> layers);

struct TestResult {
    std::string name, file;
    int line = 0, column = 0;
    // Empty when the test passed.
    std::string error;
};
// Runs the tests of a shader or module on the CPU.
std::vector<TestResult> test(std::string_view source, const std::string& file, const Reader& = {});

struct Picture {
    int width = 1, height = 1;
    const uint8_t* rgba = nullptr;
    bool smooth = false;
};
// What a kernel reads, for running it without a GPU.
struct Workload {
    std::map<std::string, std::vector<double>, std::less<>> uniforms{};
    std::map<std::string, Picture, std::less<>> images{};
    // Only kernels with workgroups change these buffers, and the four numbers of each pixel.
    std::map<std::string, std::span<int32_t>, std::less<>> buffers{};
    struct Target {
        int width, height;
        uint8_t* rgba;
    };
    std::map<std::string, Target, std::less<>> targets{};
    double time = 0, delta = 0, width = 0, height = 0;
};
// Changes every element on the CPU. Throws where a GPU would leave the result undefined.
void run(const Layer& kernel, const Workload&, std::span<int32_t> elements);
// What is wrong with the size of a grid, or nothing.
std::string misfit(std::array<int, 3> group, std::array<int, 3> size, bool barriers);
// Runs a kernel with workgroups for every cell of a grid.
void dispatch(const Layer& kernel, const Workload&, std::array<int, 3> size);

struct Cost {
    int samples = 0, operations = 0;
    // Whether a loop without a fixed limit makes the numbers a lower bound.
    bool open = false;
};
struct StageCost {
    Cost vertex, fragment;
};
StageCost cost(const Shader&, const Options& = {});

// Artifacts are JSON text. The same source always gives the same bytes.
std::string artifact(const Shader&);
bool isArtifact(std::string_view text);
Shader readArtifact(std::string_view text, const std::string& file);
// Everything that is wrong in a shader or a module and the files it imports, for editors.
// Nothing after a mistake in a declaration is known, so that one comes alone.
std::vector<Error> problems(std::string_view source, const std::string& file, const Reader& = {});
// Accepts source text or an artifact.
Shader load(std::string_view text, const std::string& file, const Reader& = {});
} // namespace castrel::rksl
