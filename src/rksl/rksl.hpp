#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// The compiler for the Rook Shading Language. It has no graphics dependencies.
namespace castrel::rksl {
// Changes whenever the same source can produce different output.
constexpr int version = 1;

enum class Kind { Sprite, Surface, Screen };
enum class Profile { GLSL330, GLSLES300 };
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
    // Stage interfaces.
    SpriteVertex,
    SpriteInput,
    SurfaceVertex,
    SurfaceInput,
    ScreenInput,
    Surface,
};
const char* name(Type);
const char* name(Kind);
// Scalars in a value, or zero for samplers and interfaces.
int components(Type);

struct Error : std::runtime_error {
    int line, column;
    Error(const std::string& file, int line, int column, const std::string& message);
};

struct Uniform {
    std::string name;
    Type type;
    // Column-major for matrices. Empty for samplers.
    std::vector<double> value;
    bool vertex = false, fragment = false;
    int line = 0;
};
struct Varying {
    std::string name;
    Type type;
};
struct Source {
    std::string vertex, fragment;
    // The fragment stage of the shadow pass. Only surface shaders have one.
    std::string depth;
};
struct Shader {
    std::string name;
    Kind kind = Kind::Sprite;
    // Identifies the source text and the compiler version.
    std::string key;
    std::vector<Uniform> uniforms;
    std::vector<Varying> varyings;
    // Whether a stage reads the image that the engine binds.
    bool texture = false;
    bool vertexStage = false;
    // Whether the fragment stage decides about visibility, which shadows must repeat.
    bool cutout = false;
    Source glsl330, gles300;
    const Source& source(Profile profile) const {
        return profile == Profile::GLSL330 ? glsl330 : gles300;
    }
    const Uniform* find(std::string_view uniform) const;
};

constexpr int maxSamplers = 8;
// The name of a uniform in the generated code.
std::string symbol(const std::string& uniform);
std::string key(std::string_view source);
Shader compile(std::string_view source, const std::string& file);
// Artifacts are JSON text. The same source always gives the same bytes.
std::string artifact(const Shader&);
bool isArtifact(std::string_view text);
Shader readArtifact(std::string_view text, const std::string& file);
// Accepts source text or an artifact.
Shader load(std::string_view text, const std::string& file);
} // namespace castrel::rksl
