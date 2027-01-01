#include "shading.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstddef>
#include <stdexcept>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif
#ifdef __ANDROID__
#include <EGL/egl.h>
#endif

namespace castrel {
namespace {
constexpr size_t capacity = 6 * 32768;
// Marks untextured vertices, which can then share a draw with any texture.
constexpr float solid = -1;
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
#define CASTREL_GLSL_HEADER                                                                        \
    "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp usampler2D;"
#else
#define CASTREL_GLSL_HEADER "#version 330 core"
#endif
// Fixed blending cannot multiply a color by its own alpha.
#define CASTREL_MIXING "uniform int mixing;\n"
#define CASTREL_MIX                                                                                \
    "    if (mixing == 1) result.rgb *= result.a;\n"                                               \
    "    else if (mixing == 2) result.rgb = mix(vec3(1.0), result.rgb, result.a);\n}\n"
constexpr auto vertexSource = CASTREL_GLSL_HEADER R"glsl(
layout(location=0) in vec3 position;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 tint;
uniform vec2 scale;
uniform bool spatial;
out vec2 texcoord;
out vec4 color;
void main() {
    if (spatial) {
        // Infinite far plane, positive camera Z and the same 0.05 near plane as Raster.
        gl_Position = vec4(position.xy * scale, position.z - 0.1, position.z);
    } else {
        vec2 p = position.xy * scale - 1.0;
        gl_Position = vec4(p.x, -p.y, 0.0, 1.0);
    }
    texcoord = uv;
    color = tint;
}
)glsl";
constexpr auto fragmentSource = CASTREL_GLSL_HEADER "\n" CASTREL_MIXING R"glsl(
in vec2 texcoord;
in mediump vec4 color;
uniform sampler2D atlas;
out mediump vec4 result;
void main() {
    mediump vec4 texel = texture(atlas, texcoord);
    result = texcoord.x < -0.5 ? color : texel * color;
)glsl" CASTREL_MIX;
constexpr auto letterFragment = CASTREL_GLSL_HEADER "\n" CASTREL_MIXING R"glsl(
in vec2 texcoord;
in mediump vec4 color;
uniform sampler2D atlas;
uniform float edge;
out mediump vec4 result;
void main() {
    float distance = texture(atlas, texcoord).a;
    float soft = max(length(vec2(dFdx(distance), dFdy(distance))) * 0.7, 0.002);
    result = color;
    result.a *= smoothstep(edge - soft, edge + soft, distance);
)glsl" CASTREL_MIX;
constexpr auto curveFragment = CASTREL_GLSL_HEADER "\n" CASTREL_MIXING R"glsl(
in vec2 texcoord;
in mediump vec4 color;
uniform float edge;
out mediump vec4 result;
void main() {
    // Distance from the nearest corner, in pixels of the current framebuffer.
    vec2 size = 1.0 / fwidth(texcoord);
    vec2 corner = edge - min(texcoord, 1.0 - texcoord) * size;
    float dist = length(max(corner, vec2(0))) + min(max(corner.x, corner.y), 0.0);
    result = color;
    result.a *= clamp(edge + 0.5 - dist, 0.0, 1.0);
)glsl" CASTREL_MIX;
constexpr auto toneFragment = CASTREL_GLSL_HEADER "\n" CASTREL_MIXING R"glsl(
in vec2 texcoord;
in mediump vec4 color;
uniform sampler2D atlas;
uniform int count;
uniform float opacity;
uniform mat4 turns[4];
uniform vec4 moves[4];
out vec4 result;
void main() {
    vec4 texel = texture(atlas, texcoord);
    result = texcoord.x < -0.5 ? color : texel * color;
    for (int i = 0; i < count; ++i)
        if (result.a > 0.0) result = clamp(turns[i] * result + moves[i], 0.0, 1.0);
    result.a *= opacity;
)glsl" CASTREL_MIX;
constexpr auto tileVertex = CASTREL_GLSL_HEADER R"glsl(
uniform vec2 scale;
uniform vec2 origin;
uniform vec4 axes;
uniform vec2 size;
out vec2 place;
void main() {
    place = vec2(gl_VertexID & 1, gl_VertexID >> 1) * size;
    vec2 p = (origin + axes.xy * place.x + axes.zw * place.y) * scale - 1.0;
    gl_Position = vec4(p.x, -p.y, 0.0, 1.0);
}
)glsl";
constexpr auto tileFragment = CASTREL_GLSL_HEADER "\n" CASTREL_MIXING R"glsl(
in vec2 place;
uniform sampler2D atlas;
uniform usampler2D cells;
uniform vec2 first;
uniform vec2 size;
uniform vec2 tile;
uniform int columns;
uniform mediump vec4 dye;
out mediump vec4 result;
void main() {
    ivec2 step = ivec2(tile);
    ivec2 at = clamp(ivec2(floor(place)), ivec2(0), ivec2(size) - 1);
    int id = int(texelFetch(cells, ivec2(first) + at / step, 0).r) - 1;
    if (id < 0) discard;
    result = texelFetch(atlas, ivec2(id % columns, id / columns) * step + at % step, 0);
    result *= dye;
)glsl" CASTREL_MIX;
// One quad per cell leaves a single texture read per pixel, and none for empty cells.
constexpr auto cellVertex = CASTREL_GLSL_HEADER R"glsl(
uniform vec2 scale;
uniform vec2 origin;
uniform vec4 axes;
uniform vec2 first;
uniform vec2 size;
uniform vec2 tile;
uniform int columns;
uniform usampler2D cells;
out vec2 texel;
void main() {
    int across = int(size.x) / int(tile.x);
    int index = gl_VertexID / 6;
    int corner = gl_VertexID % 6;
    ivec2 cell = ivec2(index % across, index / across);
    int id = int(texelFetch(cells, ivec2(first) + cell, 0).r) - 1;
    vec2 inside = vec2(corner == 1 || corner == 2 || corner == 4, corner == 2 || corner > 3) * tile;
    texel = vec2(0.0);
    if (id < 0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    // Slightly smaller than the tile, so that rounding cannot reach its neighbours.
    texel = vec2(id % columns, id / columns) * tile + inside + 1.0 / 64.0 - inside / tile / 32.0;
    vec2 place = vec2(cell) * tile + inside;
    vec2 p = (origin + axes.xy * place.x + axes.zw * place.y) * scale - 1.0;
    gl_Position = vec4(p.x, -p.y, 0.0, 1.0);
}
)glsl";
constexpr auto cellFragment = CASTREL_GLSL_HEADER "\n" CASTREL_MIXING R"glsl(
in vec2 texel;
uniform sampler2D atlas;
uniform mediump vec4 dye;
out mediump vec4 result;
void main() {
    result = texelFetch(atlas, ivec2(texel), 0);
    result *= dye;
)glsl" CASTREL_MIX;
// Beyond this many cells a tile covers few pixels, and one quad for all of them is cheaper.
constexpr int cellLimit = 16384;
#undef CASTREL_GLSL_HEADER
#undef CASTREL_MIXING
#undef CASTREL_MIX

// What fragments do with their alpha before blending.
int mixingOf(int mode) { return mode == 5 || mode == 7 ? 1 : mode == 8 ? 2 : 0; }

struct Shader {
    GLuint id;
    Shader(GLenum type, const char* source) : id(glCreateShader(type)) {
        if (!id) throw std::runtime_error("OpenGL could not create a shader");
        glShaderSource(id, 1, &source, nullptr);
        glCompileShader(id);
    }
    // Asking for the status waits for the compiler. Only do so after a failed link.
    void check() const {
        GLint ok = 0;
        glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[4096]{};
            glGetShaderInfoLog(id, sizeof(log), nullptr, log);
            throw std::runtime_error(std::string("GLSL compilation failed: ") + log);
        }
    }
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;
    ~Shader() { glDeleteShader(id); }
};
std::array<uint8_t, 4> rgba(uint32_t rgb) {
    return {uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb), 255};
}
} // namespace

void checkGL(const char* operation) {
    auto error = glGetError();
    if (error != GL_NO_ERROR)
        throw std::runtime_error(std::string(operation) + " failed with OpenGL error " +
                                 std::to_string(error));
}
void sampling(GLint filter) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
void checkTarget(const char* name) {
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error(std::string("incomplete OpenGL framebuffer: ") + name);
}

namespace {
class Compiling {
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

  public:
    ~Compiling() {
        ++compiles.count;
        compiles.millis +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                .count();
    }
};
} // namespace

Program::Program(const char* vertex, const char* fragment, int captured) {
    const Compiling measured;
    Shader vs(GL_VERTEX_SHADER, vertex), fs(GL_FRAGMENT_SHADER, fragment);
    id = glCreateProgram();
    if (!id) throw std::runtime_error("OpenGL could not create a program");
    glAttachShader(id, vs.id);
    glAttachShader(id, fs.id);
    if (captured) {
        static constexpr const char* names[] = {"out0", "out1", "out2", "out3",
                                                "out4", "out5", "out6", "out7"};
        glTransformFeedbackVaryings(id, captured, names, GL_INTERLEAVED_ATTRIBS);
    }
    glLinkProgram(id);
    glDetachShader(id, vs.id);
    glDetachShader(id, fs.id);
    GLint ok = 0;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096]{};
        glGetProgramInfoLog(id, sizeof(log), nullptr, log);
        glDeleteProgram(id);
        vs.check();
        fs.check();
        throw std::runtime_error(std::string("GLSL link failed: ") + log);
    }
}

GLint Program::uniform(const char* name) const {
    GLint location = glGetUniformLocation(id, name);
    if (location < 0) throw std::runtime_error(std::string("missing GLSL uniform: ") + name);
    return location;
}

void State::forget() {
    program = layout = unit = unknown;
    textures.fill(unknown);
    cubes.fill(unknown);
    samplers.fill(unknown);
    toggles.fill(-1);
    blending = depthWrites = -1;
    rules.fill(-1);
}
void State::select(GLuint index) {
    if (unit == index) return;
    glActiveTexture(GL_TEXTURE0 + index);
    unit = index;
}
void State::use(const Program& next) {
    if (program == next.name()) return;
    next.use();
    program = next.name();
}
void State::bind(const Layout& next) {
    if (layout == next) return;
    glBindVertexArray(next);
    layout = next;
}
void State::texture(GLuint index, GLuint name) {
    if (textures[index] == name) return;
    select(index);
    glBindTexture(GL_TEXTURE_2D, name);
    textures[index] = name;
}
void State::cube(GLuint index, GLuint name) {
    if (cubes[index] == name) return;
    select(index);
    glBindTexture(GL_TEXTURE_CUBE_MAP, name);
    cubes[index] = name;
}
void State::edit(GLuint name) {
    select(0);
    texture(0, name);
}
void State::sampler(GLuint index, GLuint name) {
    if (samplers[index] == name) return;
    glBindSampler(index, name);
    samplers[index] = name;
}
void State::toggle(GLenum capability, bool on) {
    static constexpr std::array<GLenum, 4> known{GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST,
                                                 GL_SCISSOR_TEST};
    auto& current = toggles[size_t(std::ranges::find(known, capability) - known.begin())];
    if (current == int(on)) return;
    on ? glEnable(capability) : glDisable(capability);
    current = on;
}
void State::blend(int mode) {
    const bool on = mode && mode != 4;
    toggle(GL_BLEND, on);
    if (!on || mode == blending) return;
    const auto equation = [](int m) -> GLenum {
        return m == 7 ? GL_MAX : m == 8 ? GL_MIN : m == 9 ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD;
    };
    if (blending < 0 || equation(blending) != equation(mode))
        glBlendEquationSeparate(equation(mode), GL_FUNC_ADD);
    if (mode == 2)
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
    else if (mode == 3)
        glBlendFuncSeparate(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    else if (mode == 5)
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_COLOR, GL_ZERO, GL_ONE);
    else if (mode == 6)
        glBlendFuncSeparate(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
    else if (mode == 10) // Colors that are already multiplied with their alpha.
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    else if (mode == 11)
        glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    else if (mode == 12)
        glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    else if (mode > 6)
        glBlendFuncSeparate(mode == 9 ? GL_SRC_ALPHA : GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    else
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    blending = mode;
}
void State::apply(int depthTest, int cull, bool mirrored, bool paint, int stencilTest, int value,
                  int pass) {
    const std::array<int, 8> wanted{depthTest, cull, mirrored, paint, stencilTest, value, pass, 0};
    if (rules == wanted) return;
    rules = wanted;
    static constexpr std::array<GLenum, 8> tests{GL_LESS, GL_ALWAYS, GL_EQUAL, GL_NOTEQUAL,
                                                 GL_LESS, GL_LEQUAL, GL_GREATER, GL_GEQUAL};
    static constexpr std::array<GLenum, 6> actions{GL_KEEP, GL_REPLACE, GL_INCR, GL_DECR, GL_INVERT,
                                                   GL_ZERO};
    glDepthFunc(tests[size_t(depthTest)]);
    toggle(GL_CULL_FACE, cull != 0);
    if (cull) {
        glFrontFace(mirrored ? GL_CCW : GL_CW);
        glCullFace(cull == 1 ? GL_BACK : GL_FRONT);
    }
    glColorMask(paint, paint, paint, paint);
    if (stencilTest) {
        glEnable(GL_STENCIL_TEST);
        // OpenGL compares the value on the left with the stored one.
        glStencilFunc(tests[size_t(stencilTest)], value, 0xff);
        glStencilOp(GL_KEEP, GL_KEEP, actions[size_t(pass)]);
    } else {
        glDisable(GL_STENCIL_TEST);
    }
}
void State::depthMask(bool on) {
    if (depthWrites == int(on)) return;
    glDepthMask(on);
    depthWrites = on;
}

Device::TileProgram::TileProgram(const char* vertex, const char* fragment)
    : program(vertex, fragment), scale(program.uniform("scale")),
      origin(program.uniform("origin")), axes(program.uniform("axes")),
      first(program.uniform("first")), size(program.uniform("size")), tile(program.uniform("tile")),
      columns(program.uniform("columns")), dye(program.uniform("dye")), mixing(program.uniform("mixing")) {
    program.use();
    glUniform1i(program.uniform("atlas"), 0);
    glUniform1i(program.uniform("cells"), 1);
}

Device::EdgeProgram::EdgeProgram(bool letters)
    : program(vertexSource, letters ? letterFragment : curveFragment), scale(program.uniform("scale")),
      edge(program.uniform("edge")), mixing(program.uniform("mixing")) {
    program.use();
    if (letters) glUniform1i(program.uniform("atlas"), 0);
}

Device::ToneProgram::ToneProgram()
    : program(vertexSource, toneFragment), scale(program.uniform("scale")),
      count(program.uniform("count")), opacity(program.uniform("opacity")),
      turns(program.uniform("turns")), moves(program.uniform("moves")),
      mixing(program.uniform("mixing")) {
    program.use();
    glUniform1i(program.uniform("atlas"), 0);
}

Context::Context(SDL_Window* w) : handle(SDL_GL_CreateContext(w)), window(w) {
    if (!handle) throw std::runtime_error(std::string("OpenGL context: ") + SDL_GetError());
#if defined(_WIN32) && !defined(__CYGWIN__)
    castrelLoadGL();
#endif
    // The game loop owns frame pacing, including when the display refreshes above 60 Hz.
    SDL_GL_SetSwapInterval(0);
}

bool Context::detach() {
#ifdef __ANDROID__
    offscreen = eglMakeCurrent(SDL_EGL_GetCurrentDisplay(), EGL_NO_SURFACE, EGL_NO_SURFACE,
                               reinterpret_cast<EGLContext>(handle));
#endif
    return offscreen;
}
void Context::attach() {
#ifdef __ANDROID__
    if (offscreen)
        eglMakeCurrent(SDL_EGL_GetCurrentDisplay(), EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
#endif
    offscreen = false;
}

void Context::activate() const {
    if (offscreen) return;
#ifdef __EMSCRIPTEN__
    // A page has one canvas, and its context stays current.
    static const Context* current = nullptr;
    if (current == this) return;
    current = this;
#endif
    if (SDL_GL_GetCurrentContext() == handle || SDL_GL_MakeCurrent(window, handle)) return;
#ifndef __ANDROID__
    // An Android game that closes in the background has no surface left, and GL ignores its calls.
    throw std::runtime_error(std::string("cannot activate OpenGL context: ") + SDL_GetError());
#endif
}

bool Context::replaced() const {
    const auto current = SDL_GL_GetCurrentContext();
    return current && current != handle;
}

// Phones can discard the context of a game in the background.
Program::Program(const char* source) {
    const Compiling measured;
    Shader stage(0x91B9 /* GL_COMPUTE_SHADER */, source);
    id = glCreateProgram();
    if (!id) throw std::runtime_error("OpenGL could not create a program");
    glAttachShader(id, stage.id);
    glLinkProgram(id);
    glDetachShader(id, stage.id);
    GLint ok = 0;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (ok) return;
    char log[4096]{};
    glGetProgramInfoLog(id, sizeof(log), nullptr, log);
    glDeleteProgram(id);
    stage.check();
    throw std::runtime_error(std::string("GLSL link failed: ") + log);
}

namespace {
GLenum blockKind(Blocks format) {
    constexpr GLenum kinds[]{0x9274, 0x9278, 0x9272, 0x83F0, 0x83F3, 0x8DBD};
    return kinds[size_t(format) - 1];
}
// Notes which compressed images the graphics card reads itself.
void detectBlocks() {
    bool phone = false, desktop = false;
#if defined(__EMSCRIPTEN__)
    const auto context = emscripten_webgl_get_current_context();
    phone = emscripten_webgl_enable_extension(context, "WEBGL_compressed_texture_etc");
    desktop = emscripten_webgl_enable_extension(context, "WEBGL_compressed_texture_s3tc") &&
              emscripten_webgl_enable_extension(context, "EXT_texture_compression_rgtc");
#elif defined(__ANDROID__)
    phone = true;
#else
    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    desktop = SDL_GL_ExtensionSupported("GL_EXT_texture_compression_s3tc");
    // Desktop drivers mostly unpack the format of phones, which saves nothing.
    const char* want = SDL_getenv("CASTREL_TEXTURES");
    const std::string_view only = want ? want : "";
    if (only == "plain") desktop = false;
    if (only == "phone") desktop = false, phone = major * 10 + minor >= 43 || SDL_GL_ExtensionSupported("GL_ARB_ES3_compatibility");
#endif
    blockSupport = (phone ? 1u : 0u) | (desktop ? 2u : 0u);
}
} // namespace

Device::Compute::Compute() {
    const auto load = [](auto& to, const char* name) {
        to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(SDL_GL_GetProcAddress(name));
        if (!to) throw std::runtime_error(std::string("the OpenGL driver has no ") + name);
    };
    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    const bool enough = major * 10 + minor >= 31;
#else
    const bool enough = major * 10 + minor >= 43;
#endif
    if (!enough) throw std::runtime_error("the OpenGL driver has no compute shaders");
    load(dispatch, "glDispatchCompute");
    load(barrier, "glMemoryBarrier");
    load(image, "glBindImageTexture");
    load(storage, "glTexStorage2D");
}
void Device::bindTarget(GLuint unit, int64_t handle, int w, int h) {
    expand(handle);
    const auto old = texture(handle);
    if (!writable.contains(handle)) {
        // ES only writes textures whose storage is fixed.
        Texture next;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, next);
        compute->storage(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
        castrel::sampling(GL_NEAREST);
        GLint before = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &before);
        {
            Framebuffer from;
            glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, old,
                                   0);
            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(before));
        }
        textures[size_t(handle - 1)] = std::move(next);
        writable.insert(handle);
        state.forget();
        checkGL("making an image that shaders write");
    }
    changed(handle);
    compute->image(unit, texture(handle), 0, GL_FALSE, 0, 0x88B9 /* GL_WRITE_ONLY */, GL_RGBA8);
}
void Device::dispatch(std::array<int, 3> groups) {
    compute->dispatch(GLuint(groups[0]), GLuint(groups[1]), GLuint(groups[2]));
    // Everything may read the results next, from vertices to a copy for the game.
    compute->barrier(0xFFFFFFFF);
    checkFrame("running a kernel");
}

Device::Device(SDL_Window* window, int w, int h, bool wanted)
    : context(window), basic(vertexSource, fragmentSource), width(w), height(h),
#ifdef __ANDROID__
      recoverable(true)
#else
      recoverable(SDL_GetHint("CASTREL_LOSE_CONTEXT") != nullptr)
#endif
{
    if (wanted) compute.emplace();
    initialize();
}

void Device::describe() {
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, u)));
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, color)));
    for (GLuint i = 0; i < 3; ++i)
        glEnableVertexAttribArray(i);
}
Device::Own::Own(GLuint stream) {
    glBindVertexArray(layout);
    glBindBuffer(GL_ARRAY_BUFFER, stream);
    describe();
    for (GLuint i = 0; i < 4; ++i) {
        glBindBuffer(GL_ARRAY_BUFFER, buffers[i]);
        glVertexAttribPointer(3 + i, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(3 + i);
    }
}

void Device::initialize() {
    detectBlocks();
    glDisable(GL_DITHER);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    allocate();

    const std::array<uint8_t, 4> white{255, 255, 255, 255};
    glBindTexture(GL_TEXTURE_2D, blank);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white.data());
    castrel::sampling(GL_NEAREST);

    basic.use();
    modeUniform = basic.uniform("spatial");
    scaleUniform = basic.uniform("scale");
    mixUniform = basic.uniform("mixing");
    glUniform1i(basic.uniform("atlas"), 0);
    glUniform2f(scaleUniform, 2.f / width, 2.f / height);
    glDepthFunc(GL_LESS);
    glBindVertexArray(layout);
    glBindBuffer(GL_ARRAY_BUFFER, stream);
    describe();
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    // OpenGL ES always filters across the edges of a cube.
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
#endif
    state.forget();
    clear(0);
    checkGL("initializing the canvas");
}

void Device::recover() {
    context.adopt();
    batch.clear();
    commands.clear();
    spatial = mixing = -1;
    target = 0;
    {
        LostNames lost;
        canvas = Framebuffer();
        color = Texture();
        depth = Renderbuffer();
        soft.reset();
        composite.reset();
        if (worldWidth) {
            wide = std::exchange(worldWidth, 0);
            high = worldHeight;
            direct = false;
        }
        basic = Program(vertexSource, fragmentSource);
        layout = Layout();
        stream = Buffer();
        blank = Texture();
        letterProgram.reset();
        curveProgram.reset();
        toneProgram.reset();
        tileProgram.reset();
        cellProgram.reset();
        own.reset();
        corners.reset();
        tileWindows.clear();
        writable.clear();
        shrunk.clear();
        for (auto& texture : textures)
            if (texture) texture.emplace();
    }
    initialize();
    gauge.forget();
}

void Device::loseContext() {
    if (!SDL_GL_CreateContext(context.window))
        throw std::runtime_error(std::string("OpenGL context: ") + SDL_GetError());
}

void Device::allocate() {
    bindCanvas();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, wide, high, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    castrel::sampling(GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    depth = Renderbuffer();
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    if (samples > 1) {
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
        checkTarget("canvas");
        soft.emplace();
        glBindFramebuffer(GL_FRAMEBUFFER, soft->frame);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, wide, high);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
        glBindRenderbuffer(GL_RENDERBUFFER, soft->color);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, wide, high);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                                  soft->color);
    } else {
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, wide, high);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
    }
#ifdef GL_MULTISAMPLE
    samples > 1 ? glEnable(GL_MULTISAMPLE) : glDisable(GL_MULTISAMPLE);
#endif
    checkTarget("canvas");
    state.forget();
}

Device::~Device() {
    // A host may own several game contexts on the same thread.
    try {
        activate();
    } catch (...) {
        SDL_Log("Castrel could not reactivate the OpenGL context during shutdown");
    }
}

std::string Device::driver() const {
    return std::string(reinterpret_cast<const char*>(glGetString(GL_RENDERER))) + " / " +
           reinterpret_cast<const char*>(glGetString(GL_VERSION));
}

void Device::bindCanvas() const {
    glBindFramebuffer(GL_FRAMEBUFFER, target ? target : canvasName());
    glViewport(0, 0, wide, high);
}
void Device::readCanvas() {
    if (!target && !worldWidth && soft) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, soft->frame);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, canvas);
        state.toggle(GL_SCISSOR_TEST, false);
        glBlitFramebuffer(0, 0, wide, high, 0, 0, wide, high, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, target ? target : worldWidth ? canvasName() : GLuint(canvas));
}

#ifdef __EMSCRIPTEN__
static void sizePage(int w, int h) {
    EM_ASM({
        const canvas = Module.canvas;
        if (canvas.width == $0 && canvas.height == $1) return;
        canvas.width = $0;
        canvas.height = $1;
        canvas.style.imageRendering = 'pixelated';
    }, w, h);
}
#endif

void Device::beginUI(int w, int h, bool window) {
    if (worldWidth || (w == wide && h == high)) return;
    flush();
    int dw = 0, dh = 0;
    direct = window && SDL_GetWindowSizeInPixels(context.window, &dw, &dh) && dw == w && dh == h;
#ifdef __EMSCRIPTEN__
    // Resizing the browser canvas after drawing would discard the finished UI.
    if (direct) sizePage(w, h);
#endif
    if (!direct && (!composite || w != compositeWidth || h != compositeHeight)) {
        if (!composite) composite.emplace();
        glBindFramebuffer(GL_FRAMEBUFFER, composite->frame);
        glBindRenderbuffer(GL_RENDERBUFFER, composite->color);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, composite->color);
        checkTarget("UI");
        compositeWidth = w;
        compositeHeight = h;
    }
    readCanvas();
    worldWidth = wide;
    worldHeight = high;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, canvasName());
    state.toggle(GL_SCISSOR_TEST, false);
#ifdef __EMSCRIPTEN__
    // Chromium can defer the implicit clear of a discarded back buffer until the first UI draw.
    if (direct) glClear(GL_COLOR_BUFFER_BIT);
#endif
    const bool smoothWorld = wide != width || high != height;
    glBlitFramebuffer(0, 0, wide, high, 0, 0, w, h, GL_COLOR_BUFFER_BIT,
                      smoothWorld ? GL_LINEAR : GL_NEAREST);
    wide = w;
    high = h;
    bindCanvas();
    checkFrame("drawing the world under the UI");
}

void Device::resumeWorld() {
    if (!worldWidth) return;
    wide = std::exchange(worldWidth, 0);
    high = worldHeight;
    direct = false;
    bindCanvas();
}

void Device::setTarget(GLuint id, int w, int h, int pw, int ph) {
    flush();
    target = id;
    width = w;
    height = h;
    wide = pw;
    high = ph;
    bindCanvas();
    state.use(basic);
    glUniform2f(scaleUniform, 2.f / w, 2.f / h);
}
void Device::resize(int w, int h, int pw, int ph, int count) {
    activate();
    flush();
    if (count > 1) {
        GLint most = 1;
        glGetIntegerv(GL_MAX_SAMPLES, &most);
        count = std::min(count, int(most));
    }
    soft.reset();
    samples = std::max(1, count);
    setTarget(0, w, h, pw, ph);
    allocate();
    bindCanvas();
    clear(0);
    checkGL("resizing the canvas");
}
void Device::scissor(const SDL_Rect& clip) {
    state.toggle(GL_SCISSOR_TEST, clip.w >= 0);
    if (clip.w < 0) return;
    if (wide == width && high == height)
        return glScissor(clip.x, height - clip.y - clip.h, clip.w, clip.h);
    const auto across = [&](int x) { return int(std::lround(double(x) * wide / width)); };
    const auto up = [&](int y) { return int(std::lround(double(height - y) * high / height)); };
    const int left = across(clip.x), bottom = up(clip.y + clip.h);
    glScissor(left, bottom, across(clip.x + clip.w) - left, up(clip.y) - bottom);
}
uint32_t batchColor(size_t index) {
    static constexpr std::array<uint32_t, 8> colors{0xe05561, 0x4aa5f0, 0x8cc265, 0xd18f52,
                                                    0xc162de, 0x42b3c2, 0xe6c34a, 0x8c96b0};
    return colors[index % colors.size()];
}
void Device::disguise() {
    std::vector<Vertex> all;
    std::vector<Command> next;
    const auto weight = rgba(0x381c09);
    for (size_t i = 0; i < commands.size(); ++i) {
        auto command = commands[i];
        const size_t end = i + 1 < commands.size() ? commands[i + 1].first : batch.size();
        const auto* from = batch.data();
        const size_t first = std::exchange(command.first, all.size());
        const auto put = [&](Vertex v, std::array<uint8_t, 4> color) {
            v.u = v.v = solid;
            v.color = color;
            all.push_back(v);
        };
        for (size_t at = first; at + 2 < end; at += 3) {
            if (look == Look::Wireframe) {
                for (size_t j = 0; j < 3; ++j) {
                    put(from[at + j], rgba(0xffffff));
                    put(from[at + (j + 1) % 3], rgba(0xffffff));
                }
            } else {
                for (size_t j = 0; j < 3; ++j)
                    put(from[at + j],
                        look == Look::Overdraw ? weight : rgba(batchColor(stats.draws + i)));
            }
        }
        command.image = 0;
        command.blend = look == Look::Overdraw ? 11 : 0;
        command.shader = 0;
        command.own = false;
        command.edge = 0;
        command.tone = 0;
        next.push_back(command);
    }
    if (own)
        for (auto& values : own->values)
            values.clear();
    batch.clear();
    std::ranges::copy(all, batch.add(all.size()));
    commands = std::move(next);
}
void Device::flush() {
    if (commands.empty()) return;
    const Gauge::Scope measured(gauge, Gauge::Flat);
    if (look != Look::Picture) disguise();
    if (!target && std::ranges::any_of(commands, &Command::spatial)) keepDepth();
    state.sampler(0, 0);
    state.toggle(GL_CULL_FACE, false);
    state.depthMask(true);
    glBindBuffer(GL_ARRAY_BUFFER, stream);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(batch.size() * sizeof(Vertex)), batch.data(),
                 GL_STREAM_DRAW);
    for (size_t i = 0; own && i < own->values.size(); ++i) {
        auto& values = own->values[i];
        if (values.empty()) continue;
        values.resize(batch.size());
        glBindBuffer(GL_ARRAY_BUFFER, own->buffers[i]);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(values.size() * sizeof(values[0])), values.data(),
                     GL_STREAM_DRAW);
        values.clear();
    }
    for (size_t i = 0; i < commands.size(); ++i) {
        const auto& command = commands[i];
        const size_t end = i + 1 < commands.size() ? commands[i + 1].first : batch.size();
        state.bind(command.own ? own->layout : layout);
        if (command.shader) {
            const auto& program = shading->bind(command.shader).main;
            glUniform2f(program.area, 2.f / width, 2.f / height);
            glUniform1i(program.mixing, mixingOf(command.blend));
        } else if (command.edge) {
            const auto& edge = command.edge > 0 ? *letterProgram : *curveProgram;
            state.use(edge.program);
            glUniform2f(edge.scale, 2.f / width, 2.f / height);
            glUniform1f(edge.edge, std::abs(command.edge));
            glUniform1i(edge.mixing, mixingOf(command.blend));
        } else if (command.tone) {
            const auto& tone = tones[command.tone - 1];
            state.use(toneProgram->program);
            glUniform2f(toneProgram->scale, 2.f / width, 2.f / height);
            glUniform1i(toneProgram->count, tone.count);
            glUniform1f(toneProgram->opacity, tone.opacity);
            glUniformMatrix4fv(toneProgram->turns, tone.count, GL_FALSE, tone.turns[0].data());
            glUniform4fv(toneProgram->moves, tone.count, tone.moves[0].data());
            glUniform1i(toneProgram->mixing, mixingOf(command.blend));
        } else {
            state.use(basic);
            if (std::exchange(mixing, mixingOf(command.blend)) != mixing)
                glUniform1i(mixUniform, mixing);
        }
        if (!command.shader && !command.edge && !command.tone && spatial != int(command.spatial)) {
            spatial = command.spatial;
            glUniform1i(modeUniform, spatial);
        }
        state.texture(0, command.image ? command.image : GLuint(blank));
        state.blend(command.blend);
        state.toggle(GL_DEPTH_TEST, command.spatial);
        scissor(command.clip);
        const bool lines = look == Look::Wireframe;
        glDrawArrays(lines ? GL_LINES : GL_TRIANGLES, GLint(command.first),
                     GLsizei(end - command.first));
        stats.triangles += (end - command.first) / (lines ? 6 : 3);
        ++stats.draws;
    }
    state.toggle(GL_SCISSOR_TEST, false);
    batch.clear();
    commands.clear();
    tones.clear();
}

bool Device::draws(int64_t shader) const {
    return std::ranges::any_of(commands, [&](const Command& c) { return c.shader == shader; });
}

bool Device::pending(GLuint id) const {
    return std::ranges::any_of(commands, [&](const Command& c) { return c.image == id; });
}

void Device::prepare(bool perspective, GLuint image, int mode, SDL_Rect bounds, int64_t shader,
                     bool ownValues, float edge, size_t tone) {
    if (batch.size() >= capacity) flush();
    if (!commands.empty()) {
        auto& last = commands.back();
        if (last.spatial == perspective && last.blend == mode &&
            SDL_RectsEqual(&last.clip, &bounds) && last.shader == shader && last.edge == edge && last.tone == tone &&
            // A shader reads the image even where a shape has none.
            (shader ? last.image == image : !image || !last.image || last.image == image)) {
            if (image) last.image = image;
            return;
        }
    }
    commands.push_back({batch.size(), image, mode, bounds, perspective, shader, ownValues, edge, tone});
}

void Device::clear(uint32_t rgb, float alpha) {
    // A full clear supersedes unsubmitted work and resets the 3D depth test.
    batch.clear();
    commands.clear();
    tones.clear();
    if (own)
        for (auto& values : own->values)
            values.clear();
    auto c = rgba(look == Look::Picture ? rgb : 0);
    glClearColor(c[0] / 255.f, c[1] / 255.f, c[2] / 255.f, std::clamp(alpha, 0.f, 1.f));
    state.depthMask(true);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    if (!target) deep = stale = false;
}

void Device::keepDepth() {
    if (stale) {
        state.toggle(GL_SCISSOR_TEST, false);
        state.depthMask(true);
        glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }
    stale = false;
    deep = true;
}

void Device::quad(int x, int y, int w, int h, uint32_t rgb, GLuint textureId, float u0, float v0,
                  float u1, float v1) {
    if (w <= 0 || h <= 0 || x >= width || y >= height || x + w <= 0 || y + h <= 0) return;
    prepare(false, textureId);
    auto c = rgba(rgb);
    Vertex a{float(x), float(y), 0, u0, v0, c}, b{float(x + w), float(y), 0, u1, v0, c};
    Vertex d{float(x), float(y + h), 0, u0, v1, c}, e{float(x + w), float(y + h), 0, u1, v1, c};
    std::ranges::copy(std::array{a, b, e, a, e, d}, batch.add(6));
}

void Device::picture(GLuint texture, int x, int y, int w, int h) {
    prepare(false, texture, 4);
    const auto c = rgba(0xffffff);
    const float l = float(x), t = float(y), r = float(x + w), b = float(y + h);
    const Vertex first{l, t, 0, 0, 1, c}, last{r, b, 0, 1, 0, c};
    std::ranges::copy(std::array{first, Vertex{r, t, 0, 1, 1, c}, last, first, last,
                                 Vertex{l, b, 0, 0, 0, c}},
                      batch.add(6));
    flush();
}
void Device::rectangle(int x, int y, int w, int h, uint32_t rgb) {
    quad(x, y, w, h, rgb, 0, solid, 0, solid, 0);
}

void Device::line(int x, int y, int x2, int y2, uint32_t rgb) {
    SDL_Rect clip{0, 0, width, height};
    if (!SDL_GetRectAndLineIntersection(&clip, &x, &y, &x2, &y2)) return;
    int dx = std::abs(x2 - x), dy = -std::abs(y2 - y);
    if (!dx || !dy) {
        rectangle(std::min(x, x2), std::min(y, y2), dx + 1, 1 - dy, rgb);
        return;
    }
    // Both endpoints are inclusive in the canvas API. Rasterize pixel centers
    // explicitly so that GL line endpoint conventions cannot leave gaps.
    int sx = x < x2 ? 1 : -1, sy = y < y2 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        rectangle(x, y, 1, 1, rgb);
        if (x == x2 && y == y2) break;
        int e = 2 * err;
        if (e >= dy) {
            err += dy;
            x += sx;
        }
        if (e <= dx) {
            err += dx;
            y += sy;
        }
    }
}

std::span<Device::Vertex> Device::quads(size_t count, int64_t handle, int mode,
                                        const SDL_Rect& clip) {
    if (batch.size() >= capacity) activate();
    prepare(false, texture(handle), mode, clip);
    return {batch.add(6 * count), 6 * count};
}

void Device::quad(const Quad& q, int64_t handle, int mode, const SDL_Rect& clip, float edge,
                  const Tone* tone) {
    if (batch.size() >= capacity) activate();
    if (edge > 0 && !letterProgram) {
        letterProgram.emplace(true);
        state.forget();
    }
    if (edge < 0 && !curveProgram) {
        curveProgram.emplace(false);
        state.forget();
    }
    if (tone && !toneProgram) {
        toneProgram.emplace();
        state.forget();
    }
    // A full batch empties the list of tones too.
    const auto image = handle ? texture(handle) : 0;
    if (tone && batch.size() >= capacity) flush();
    if (tone && (tones.empty() || tones.back() != *tone)) tones.push_back(*tone);
    prepare(false, image, mode, clip, 0, false, edge, tone ? tones.size() : 0);
    const bool uv = handle || edge < 0;
    const float u0 = uv ? q.u0 : solid, u1 = uv ? q.u1 : solid;
    const auto [a, b, c, d] = q.corners;
    auto* out = batch.add(6);
    out[0] = out[3] = {a.x, a.y, 0, u0, q.v0, q.color};
    out[1] = {b.x, b.y, 0, u1, q.v0, q.color};
    out[2] = out[4] = {c.x, c.y, 0, u1, q.v1, q.color};
    out[5] = {d.x, d.y, 0, u0, q.v1, q.color};
}

void Device::geometry(std::span<const SDL_Vertex> vertices, int64_t handle, int mode,
                      SDL_Rect bounds, int64_t shader) {
    const auto extra = shader ? shading->own(shader) : Shading::Own{};
    prepare(false, handle ? shader ? whole(handle) : texture(handle) : 0, mode, bounds, shader, extra.vectors != 0);
    if (extra.vectors && !own) {
        own.emplace(stream);
        state.forget();
    }
    for (int i = 0; i < extra.vectors; ++i) {
        auto& values = own->values[size_t(i)];
        values.resize(batch.size());
        std::array<float, 4> value;
        std::copy_n(extra.values.begin() + i * 4, 4, value.begin());
        values.insert(values.end(), vertices.size(), value);
    }
    // The vertices of a shape nearly always share one color.
    SDL_FColor previous{};
    std::array<uint8_t, 4> color{};
    auto* next = batch.add(vertices.size());
    for (const auto& v : vertices) {
        const auto& c = v.color;
        if (c.r != previous.r || c.g != previous.g || c.b != previous.b || c.a != previous.a) {
            color = {uint8_t(std::lround(c.r * 255)), uint8_t(std::lround(c.g * 255)),
                     uint8_t(std::lround(c.b * 255)), uint8_t(std::lround(c.a * 255))};
            previous = c;
        }
        *next++ = {v.position.x, v.position.y, 0, handle ? v.tex_coord.x : solid,
                   v.tex_coord.y, color};
    }
}

void Device::fill(GLuint name, int w, int h, const unsigned char* pixels) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, name);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    castrel::sampling(GL_NEAREST);
    checkGL("uploading the texture");
    state.forget();
}

void Device::begin(int64_t handle, Steps& steps) {
    const auto& image = *steps.image;
    steps.skip = 0;
    while (most > 0 && steps.skip + 1 < image.levels.size()) {
        const auto& now = image.levels[steps.skip];
        const auto& next = image.levels[steps.skip + 1];
        if (std::max(now.width, now.height) <= most || next.width % 4 || next.height % 4) break;
        ++steps.skip;
    }
    steps.chain = steps.deep || pace;
    const auto end = steps.chain ? image.levels.size() : steps.skip + 1;
    steps.level = end;
    steps.strip = 0;
    Texture t;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, t);
    const auto kind = blockKind(image.format);
    const auto count = GLint(end - steps.skip);
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    glTexStorage2D(GL_TEXTURE_2D, count, kind, image.levels[steps.skip].width, image.levels[steps.skip].height);
#endif
    uint64_t bytes = 0;
    for (size_t i = steps.skip; i < end; ++i) {
        const auto& level = image.levels[i];
        const auto size = level.bytes(image.format);
        bytes += size;
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
        glCompressedTexImage2D(GL_TEXTURE_2D, GLint(i - steps.skip), kind, level.width, level.height, 0, GLsizei(size), nullptr);
#endif
    }
    castrel::sampling(steps.smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, count - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, count - 1);
    checkGL("making a compressed texture");
    state.forget();
    textures[size_t(handle - 1)] = std::move(t);
    sizes[size_t(handle - 1)] = bytes;
    writable.erase(handle);
    changed(handle);
}
uint64_t Device::feed(int64_t handle, Steps& steps, uint64_t budget) {
    if (steps.done()) return budget;
    const auto& image = *steps.image;
    state.edit(texture(handle));
    while (!steps.done() && budget) {
        const auto& level = image.levels[steps.level - 1];
        const auto blocks = image.strip(steps.level - 1, steps.strip);
        const int top = int(steps.strip) * image.stripRows(level) * 4;
        const int rows = std::min(image.stripRows(level) * 4, level.height - top);
        glCompressedTexSubImage2D(GL_TEXTURE_2D, GLint(steps.level - 1 - steps.skip), 0, top, level.width, rows,
                                  blockKind(image.format), GLsizei(blocks.size()), blocks.data());
        ++stats.uploads;
        stats.uploadBytes += blocks.size();
        budget -= std::min<uint64_t>(budget, blocks.size());
        if (++steps.strip < level.strips.size()) continue;
        steps.strip = 0;
        --steps.level;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, GLint(steps.level - steps.skip));
        changed(handle);
    }
    checkFrame("sending a compressed texture");
    return budget;
}
void Device::step() {
    if (!pace) return;
    auto budget = pace;
    while (budget) {
        // The smallest pictures first, so everything has some detail before anything has all of it.
        std::pair<const int64_t, Steps>* next = nullptr;
        size_t least = SIZE_MAX;
        for (auto& entry : packs)
            if (const auto& s = entry.second; !s.done())
                if (const auto size = s.image->levels[s.level - 1].bytes(s.image->format); size < least) next = &entry, least = size;
        if (!next) return;
        budget = feed(next->first, next->second, std::min<uint64_t>(budget, least)) + budget - std::min<uint64_t>(budget, least);
    }
}
void Device::hurry(uint64_t bytes) {
    pace = bytes;
    if (pace) return;
    activate();
    flush();
    for (auto& [handle, steps] : packs)
        feed(handle, steps, UINT64_MAX);
}
int Device::waiting() const {
    return int(std::ranges::count_if(packs, [](auto& entry) { return !entry.second.done(); }));
}
void Device::limit(int side) {
    if (side == most) return;
    most = side;
    activate();
    flush();
    for (auto& [handle, steps] : packs) {
        begin(handle, steps);
        feed(handle, steps, pace ? 4096 : UINT64_MAX);
    }
}
uint64_t Device::memory() const {
    uint64_t result = 0;
    for (size_t i = 0; i < sizes.size(); ++i)
        result += shrunk.contains(int64_t(i + 1)) ? sizes[i] * 4 / 3 : sizes[i];
    return result;
}
void Device::expand(int64_t handle) {
    const auto found = packs.find(handle);
    if (found == packs.end()) return;
    flush();
    const auto steps = std::move(found->second);
    packs.erase(found);
    const auto& image = *steps.image;
    Texture t;
    fill(t, image.width(), image.height(), image.pixels().data());
    textures[size_t(handle - 1)] = std::move(t);
    sizes[size_t(handle - 1)] = uint64_t(image.width()) * uint64_t(image.height()) * 4;
    changed(handle);
    if (steps.smooth) smooth(handle);
}
GLuint Device::whole(int64_t handle) {
    if (const auto found = packs.find(handle); found != packs.end()) {
        auto& steps = found->second;
        if (steps.skip) {
            flush();
            const auto before = std::exchange(most, 0);
            begin(handle, steps);
            most = before;
        }
        feed(handle, steps, UINT64_MAX);
    }
    return texture(handle);
}

void Device::smooth(int64_t handle) {
    if (const auto found = packs.find(handle); found != packs.end()) found->second.smooth = true;
    state.edit(texture(handle));
    castrel::sampling(GL_LINEAR);
}
std::vector<uint8_t> Device::read(int64_t handle, int w, int h) {
    if (const auto found = packs.find(handle); found != packs.end()) return found->second.image->pixels();
    std::vector<uint8_t> pixels(size_t(w) * size_t(h) * 4);
    const Framebuffer frame;
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture(handle), 0);
    checkTarget("reading an image");
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    bindCanvas();
    checkGL("reading an image");
    ++stats.readbacks;
    return pixels;
}

void Device::restore(int64_t handle, int w, int h, const unsigned char* pixels) {
    changed(handle);
    fill(texture(handle), w, h, pixels);
}

void Device::upload(int w, int h, const unsigned char* pixels, int64_t replace) {
    if (replace) {
        texture(replace);
        flush();
    }
    Texture t;
    fill(t, w, h, pixels);
    if (replace)
        textures[replace - 1] = std::move(t), writable.erase(replace), changed(replace);
    else
        textures.emplace_back(std::move(t)), sizes.push_back(0);
    if (replace) {
        packs.erase(replace);
        previews.erase(replace);
    }
    sizes[replace ? size_t(replace - 1) : sizes.size() - 1] = uint64_t(w) * uint64_t(h) * 4;
    ++stats.uploads;
    stats.uploadBytes += uint64_t(w) * h * 4;
}

void Device::upload(std::shared_ptr<const Packed> image, int64_t replace, bool deep) {
    if (replace) {
        texture(replace);
        flush();
        packs.erase(replace);
    } else {
        textures.emplace_back();
        sizes.push_back(0);
        replace = int64_t(textures.size());
    }
    auto& steps = packs[replace];
    steps.image = std::move(image);
    steps.deep = deep;
    begin(replace, steps);
    feed(replace, steps, pace ? 4096 : UINT64_MAX);
}
void Device::repeat(int64_t handle) {
    auto& steps = packs.at(handle);
    begin(handle, steps);
    feed(handle, steps, pace ? 4096 : UINT64_MAX);
}

void Device::update(int64_t handle, SDL_Rect area, const uint8_t* rgba, int rowLength) {
    expand(handle);
    auto id = texture(handle);
    if (pending(id)) flush();
    changed(handle);
    state.edit(id);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, rowLength);
    glTexSubImage2D(GL_TEXTURE_2D, 0, area.x, area.y, area.w, area.h, GL_RGBA, GL_UNSIGNED_BYTE,
                    rgba);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    checkFrame("updating a texture region");
    ++stats.uploads;
    stats.uploadBytes += uint64_t(area.w) * area.h * 4;
}

TileWindow& Device::tileWindow(const void* map) {
    activate();
    const auto [found, added] = tileWindows.try_emplace(map);
    if (added) state.forget();
    found->second.used = presents;
    return found->second;
}
void Device::tiles(TileWindow& window, const TileGrid& grid, const Placement& at, float opacity,
                   uint32_t color, int mode, SDL_Rect clip) {
    if (look != Look::Picture) {
        const float w = float(grid.columns * grid.tileWidth),
                    h = float(grid.rows * grid.tileHeight);
        const auto corner = [&](float x, float y) {
            return Vertex{at.x + at.ax * x + at.bx * y,
                          at.y + at.ay * x + at.by * y,
                          0,
                          solid,
                          0,
                          rgba(0xffffff)};
        };
        flush();
        prepare(false, 0, 1, clip);
        const auto a = corner(0, 0), b = corner(w, 0), c = corner(w, h), d = corner(0, h);
        std::ranges::copy(std::array{a, b, c, a, c, d}, batch.add(6));
        return flush();
    }
    const auto atlas = whole(grid.image);
    flush();
    if (!tileProgram) {
        tileProgram.emplace(tileVertex, tileFragment);
        cellProgram.emplace(cellVertex, cellFragment);
        corners.emplace();
        state.forget();
    }
    if (window.changed) {
        state.texture(1, window.texture);
        state.select(1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, window.columns, window.rows, 0, GL_RED_INTEGER,
                     GL_UNSIGNED_INT, window.cells.data());
        castrel::sampling(GL_NEAREST);
        window.changed = false;
        ++stats.uploads;
        stats.uploadBytes += window.cells.size() * sizeof(window.cells[0]);
    }
    const int count = grid.columns * grid.rows;
    const bool each = count <= cellLimit;
    auto& pass = each ? *cellProgram : *tileProgram;
    state.use(pass.program);
    state.bind(*corners);
    state.sampler(0, 0);
    state.sampler(1, 0);
    state.texture(0, atlas);
    state.texture(1, window.texture);
    state.toggle(GL_CULL_FACE, false);
    state.toggle(GL_DEPTH_TEST, false);
    state.blend(mode);
    glUniform2f(pass.scale, 2.f / width, 2.f / height);
    glUniform2f(pass.origin, at.x, at.y);
    const GLfloat axes[]{at.ax, at.ay, at.bx, at.by};
    glUniform4fv(pass.axes, 1, axes);
    glUniform2f(pass.first, float(grid.left - window.left), float(grid.top - window.top));
    glUniform2f(pass.size, float(grid.columns * grid.tileWidth),
                float(grid.rows * grid.tileHeight));
    glUniform2f(pass.tile, float(grid.tileWidth), float(grid.tileHeight));
    glUniform1i(pass.columns, grid.imageColumns);
    const auto c = rgba(color);
    glUniform4f(pass.dye, c[0] / 255.f, c[1] / 255.f, c[2] / 255.f, opacity);
    glUniform1i(pass.mixing, mixingOf(mode));
    scissor(clip);
    if (each)
        glDrawArrays(GL_TRIANGLES, 0, count * 6);
    else
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    state.toggle(GL_SCISSOR_TEST, false);
    ++stats.draws;
    stats.triangles += each ? size_t(count) * 2 : 2;
}

void Device::many(int64_t shader, int64_t handle, int count, float w, float h,
                  std::array<uint8_t, 4> color, const Placement& at, int mode, SDL_Rect clip) {
    const auto image = handle ? whole(handle) : GLuint(blank);
    flush();
    const float x = w / 2, y = h / 2;
    const Vertex a{-x, -y, 0, 0, 0, color}, b{x, -y, 0, 1, 0, color}, c{-x, y, 0, 0, 1, color},
        d{x, y, 0, 1, 1, color};
    const std::array corners{a, b, c, d};
    glBindBuffer(GL_ARRAY_BUFFER, stream);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners.data(), GL_STREAM_DRAW);
    const auto extra = shading->own(shader);
    if (extra.vectors) {
        if (!own) {
            own.emplace(stream);
            state.forget();
        }
        for (int i = 0; i < extra.vectors; ++i) {
            std::array<std::array<float, 4>, 4> values;
            std::array<float, 4> value;
            std::copy_n(extra.values.begin() + i * 4, 4, value.begin());
            values.fill(value);
            glBindBuffer(GL_ARRAY_BUFFER, own->buffers[size_t(i)]);
            glBufferData(GL_ARRAY_BUFFER, sizeof(values), values.data(), GL_STREAM_DRAW);
        }
    }
    auto& program = shading->bind(shader).main;
    state.bind(extra.vectors ? own->layout : layout);
    glUniform2f(program.area, 2.f / width, 2.f / height);
    glUniform1i(program.many, count);
    glUniform1i(program.mixing, mixingOf(mode));
    glUniform2f(program.origin, at.x, at.y);
    const GLfloat axes[]{at.ax, at.ay, at.bx, at.by};
    glUniform4fv(program.axes, 1, axes);
    state.sampler(0, 0);
    state.texture(0, image);
    state.toggle(GL_CULL_FACE, false);
    state.toggle(GL_DEPTH_TEST, false);
    state.depthMask(true);
    state.blend(mode);
    scissor(clip);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, count);
    glUniform1i(program.many, 0);
    state.toggle(GL_SCISSOR_TEST, false);
    checkFrame("drawing many copies");
    ++stats.draws;
    stats.triangles += uint64_t(count) * 2;
}

GLuint Device::mipmapped(int64_t handle) {
    if (const auto found = packs.find(handle); found != packs.end()) {
        found->second.deep = true;
        if (!found->second.chain) flush(), repeat(handle);
        return texture(handle);
    }
    const auto name = texture(handle);
    if (shrunk.insert(handle).second) {
        state.edit(name);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    return name;
}
GLuint Device::texture(int64_t handle) const {
    if (handle > 0 && uint64_t(handle) <= textures.size()) {
        if (const auto& own = textures[size_t(handle) - 1]) return *own;
        if (auto it = previews.find(handle); it != previews.end()) return it->second;
    }
    throw std::runtime_error("invalid texture handle");
}

void Device::release(int64_t handle) {
    if (pending(texture(handle))) flush();
    textures[handle - 1].reset();
    previews.erase(handle);
    packs.erase(handle);
    sizes[size_t(handle - 1)] = 0;
    changed(handle);
}

void Device::sprite(int64_t handle, int w, int h, SDL_Rect src, SDL_Rect dst, bool flip) {
    float u0 = float(src.x) / w, u1 = float(src.x + src.w) / w;
    if (flip) std::swap(u0, u1);
    quad(dst.x, dst.y, dst.w, dst.h, 0xffffff, texture(handle), u0, float(src.y) / h, u1,
         float(src.y + src.h) / h);
}

void Device::triangle(const std::array<float, 9>& p, float focal, uint32_t rgb) {
    prepare(true, 0);
    auto c = rgba(rgb);
    for (int i = 0; i < 9; i += 3)
        *batch.add(1) = {p[i] * focal, p[i + 1] * focal, p[i + 2], solid, 0, c};
}

#ifdef __EMSCRIPTEN__
// The browser scales the page anyway. A canvas that fills it can stay small, which saves phones
// from filling the whole screen twice. Bars and a shrunk picture need the pixels of the window.
static void fitPage(int& w, int& h, rook::Scaling mode, int width, int height, int wide,
                    int high) {
    const auto view = rook::viewport(width, height, w, h, mode);
    if (view.w > wide && view.h > high && w - view.w <= 2 && h - view.h <= 2) w = wide, h = high;
    sizePage(w, h);
}
#endif

void Device::present(bool visible, rook::Scaling mode) {
    flush();
    swapping = {};
    const Gauge::Scope measured(gauge, Gauge::Screen);
    step();
    // Forget maps that are no longer drawn.
    ++presents;
    std::erase_if(tileWindows, [&](const auto& entry) {
        return presents - entry.second.used > 120;
    });
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
    if (!deep && !target && !worldWidth) {
        // Phone GPUs would copy the unused depth values to memory.
        const GLenum attachment = GL_DEPTH_STENCIL_ATTACHMENT;
        glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &attachment);
        stale = true;
    }
#endif
    int w = 0, h = 0;
    if (visible && SDL_GetWindowSizeInPixels(context.window, &w, &h) && w > 0 && h > 0) {
        if (!direct) {
#ifdef __EMSCRIPTEN__
            fitPage(w, h, mode, width, height, wide, high);
#endif
            readCanvas();
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            const auto view = rook::viewport(width, height, w, h, mode);
            // Swapped buffers keep stale or undefined contents under the bars.
            if (view.w != w || view.h != h) {
                glClearColor(0, 0, 0, 1);
                glClear(GL_COLOR_BUFFER_BIT);
            }
            const int bottom = h - view.y - view.h;
            const bool fine = wide != width && view.w != wide;
            glBlitFramebuffer(0, 0, wide, high, view.x, bottom, view.x + view.w, bottom + view.h,
                              GL_COLOR_BUFFER_BIT, view.w < wide || fine ? GL_LINEAR : GL_NEAREST);
        }
        gauge.end();
        const auto start = std::chrono::steady_clock::now();
        SDL_GL_SwapWindow(context.window);
        swapping = std::chrono::steady_clock::now() - start;
        // Android can pause and resume the game inside the swap.
        if (recoverable && lost()) return;
        bindCanvas();
    } else {
        gauge.end();
        glFlush();
    }
    checkFrame("presenting the canvas");
}

Device::Stage::Stage() = default;
Device::Stage::~Stage() {
    for (auto& copy : copies)
        if (copy.done && !LostNames::dropping()) glDeleteSync(copy.done);
}
void Device::copyView(GLuint destination, int w, int h, SDL_Rect view, bool flip) {
    state.toggle(GL_SCISSOR_TEST, false);
    readCanvas();
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, destination);
    if (view.w != w || view.h != h) {
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    const int bottom = flip ? view.y + view.h : h - view.y - view.h;
    const int top = flip ? view.y : bottom + view.h;
    const bool fine = wide != width && view.w != wide;
    glBlitFramebuffer(0, 0, wide, high, view.x, bottom, view.x + view.w, top, GL_COLOR_BUFFER_BIT,
                      view.w < wide || fine ? GL_LINEAR : GL_NEAREST);
}

void Device::stage(int w, int h, SDL_Rect view, uint64_t tag) {
    flush();
    if (!staged) staged.emplace();
    auto& own = *staged;
    if (own.width != w || own.height != h) {
        glBindRenderbuffer(GL_RENDERBUFFER, own.color);
        // Windows ignore the alpha of the canvas too.
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGB8, w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, own.frame);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, own.color);
        checkTarget("the picture for another program");
        own.width = w;
        own.height = h;
    }
    copyView(own.frame, w, h, view, false);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, own.frame);
    auto& copy = own.copies[own.next];
    own.next = (own.next + 1) % own.copies.size();
    const size_t bytes = size_t(w) * size_t(h) * 4;
    glBindBuffer(GL_PIXEL_PACK_BUFFER, copy.buffer);
    if (copy.room != bytes) {
        glBufferData(GL_PIXEL_PACK_BUFFER, GLsizeiptr(bytes), nullptr, GL_STREAM_READ);
        copy.room = bytes;
    }
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    ++stats.readbacks;
    ++stats.previewReadbacks;
    stats.previewBytes += bytes;
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    if (copy.done) glDeleteSync(copy.done);
    copy.done = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    copy.width = w;
    copy.height = h;
    copy.tag = tag;
    glFlush();
    bindCanvas();
    checkFrame("copying the canvas");
}
void Device::collect(uint64_t nanoseconds, const std::function<uint8_t*(int, int)>& room,
                     const std::function<void(int, int, uint64_t)>& done) {
    if (!staged) return;
    using Clock = std::chrono::steady_clock;
    const auto latest = Clock::now() + std::chrono::nanoseconds(nanoseconds);
    auto& copies = staged->copies;
    // The oldest one first, so that none is left out.
    for (size_t i = 0; i < copies.size(); ++i) {
        auto& copy = copies[(staged->next + i) % copies.size()];
        if (!copy.done) continue;
        const auto left = std::chrono::duration_cast<std::chrono::nanoseconds>(latest - Clock::now()).count();
        const auto result = glClientWaitSync(copy.done, GL_SYNC_FLUSH_COMMANDS_BIT, uint64_t(std::max<int64_t>(0, left)));
        if (result != GL_ALREADY_SIGNALED && result != GL_CONDITION_SATISFIED) return;
        glDeleteSync(copy.done);
        copy.done = nullptr;
        auto* to = room(copy.width, copy.height);
        if (!to) continue;
        glBindBuffer(GL_PIXEL_PACK_BUFFER, copy.buffer);
        const auto* from = static_cast<const uint8_t*>(
            glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, GLsizeiptr(copy.room), GL_MAP_READ_BIT));
        const size_t stride = size_t(copy.width) * 4;
        for (int y = 0; from && y < copy.height; ++y)
            std::memcpy(to + size_t(y) * stride, from + size_t(copy.height - 1 - y) * stride, stride);
        const bool whole = from && glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        checkFrame("reading a copy of the canvas");
        if (whole) done(copy.width, copy.height, copy.tag);
    }
}

std::vector<uint8_t> Device::pixels() {
    flush();
    size_t stride = size_t(wide) * 4;
    std::vector<uint8_t> data(stride * high);
    readCanvas();
    glReadPixels(0, 0, wide, high, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    bindCanvas();
    checkGL("reading the canvas");
    ++stats.readbacks;
    for (int y = 0; y < high / 2; ++y)
        std::swap_ranges(data.begin() + y * stride, data.begin() + (y + 1) * stride,
                         data.begin() + (high - 1 - y) * stride);
    return data;
}
std::vector<uint8_t> Device::pixels(int64_t image, int w, int h) {
    std::vector<uint8_t> data(size_t(w) * size_t(h) * 4);
    const Framebuffer source;
    glBindFramebuffer(GL_FRAMEBUFFER, source);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture(image), 0);
    checkTarget("reading an image");
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    bindCanvas();
    checkGL("reading an image");
    ++stats.readbacks;
    return data;
}
} // namespace castrel
