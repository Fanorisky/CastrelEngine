#pragma once
#include "../runtime/viewport.hpp"
#include <SDL3/SDL.h>
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
#include <GLES3/gl3.h>
#elif defined(_WIN32) && !defined(__CYGWIN__)
#include <SDL3/SDL_opengl.h>
#include "gl_win.hpp"
#else
#define GL_GLEXT_PROTOTYPES
#include <SDL3/SDL_opengl.h>
#endif
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace castrel {

// All GL names belong to the current context and are destroyed before it.
template <auto generate, auto destroy> class Name {
    GLuint id = 0;

  public:
    Name() { generate(1, &id); }
    ~Name() {
        if (id) destroy(1, &id);
    }
    Name(const Name&) = delete;
    Name& operator=(const Name&) = delete;
    Name(Name&& other) noexcept : id(std::exchange(other.id, 0)) {}
    Name& operator=(Name&& other) noexcept {
        std::swap(id, other.id);
        return *this;
    }
    operator GLuint() const { return id; }
};
using Texture = Name<glGenTextures, glDeleteTextures>;
using Buffer = Name<glGenBuffers, glDeleteBuffers>;
using Layout = Name<glGenVertexArrays, glDeleteVertexArrays>;
using Framebuffer = Name<glGenFramebuffers, glDeleteFramebuffers>;
using Renderbuffer = Name<glGenRenderbuffers, glDeleteRenderbuffers>;

class Program {
    GLuint id;

  public:
    Program(const char* vertex, const char* fragment);
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    ~Program() { glDeleteProgram(id); }
    void use() const { glUseProgram(id); }
    GLint uniform(const char* name) const;
};

void checkGL(const char* operation);
void checkTarget(const char* name);

struct RenderStats {
    uint64_t draws = 0;
    uint64_t triangles = 0;
    uint64_t models = 0;
    uint64_t culled = 0;
    uint64_t uploads = 0;
    uint64_t uploadBytes = 0;
    uint64_t shadowDraws = 0;
    uint64_t readbacks = 0;
};

class Context {
    SDL_GLContext handle;

  public:
    SDL_Window* window;
    explicit Context(SDL_Window* w);
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    ~Context() { SDL_GL_DestroyContext(handle); }
    void activate() const;
};

class Device {
    struct Vertex {
        float x, y, z;
        float u, v;
        std::array<uint8_t, 4> color;
    };

    Context context;
    Framebuffer canvas;
    Texture color;
    Renderbuffer depth;
    Program basic;
    Layout layout;
    Buffer stream;
    std::vector<std::optional<Texture>> textures;
    GLint modeUniform, textureUniform;
    std::vector<Vertex> batch;
    bool spatial = false;
    GLuint image = 0, target = 0;
    int blend = 0;
    SDL_Rect clip{-1, -1, -1, -1};

    void prepare(bool perspective, GLuint texture, int mode = 0,
                 SDL_Rect bounds = {-1, -1, -1, -1});
    void allocate();
    void quad(int x, int y, int w, int h, uint32_t rgb, GLuint texture, float u0, float v0,
              float u1, float v1);

  public:
    int width, height;
    RenderStats stats;
    Device(SDL_Window*, int w, int h);
    ~Device();
    void activate() const { context.activate(); }
    std::string driver() const;
    void bindCanvas() const;
    void setTarget(GLuint id, int width, int height);
    void resize(int width, int height);
    void flush();
    void clear(uint32_t rgb);
    void rectangle(int x, int y, int w, int h, uint32_t rgb);
    void line(int x, int y, int x2, int y2, uint32_t rgb);
    void upload(int w, int h, const unsigned char* rgba, int64_t replace = 0);
    void update(int64_t handle, SDL_Rect area, const uint8_t* rgba, int rowLength);
    void release(int64_t handle);
    void geometry(std::span<const SDL_Vertex> vertices, int64_t handle, int mode, SDL_Rect clip);
    GLuint texture(int64_t handle) const;
    void sprite(int64_t handle, int w, int h, SDL_Rect src, SDL_Rect dst, bool flip);
    void triangle(const std::array<float, 9>& positions, float focal, uint32_t rgb);
    void present(bool visible, rook::ScaleMode mode);
    std::vector<uint8_t> pixels();
};

} // namespace castrel
