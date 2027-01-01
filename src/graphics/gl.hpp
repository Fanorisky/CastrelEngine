#pragma once
#include "../runtime/viewport.hpp"
#include "blocks.hpp"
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
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef APIENTRY
#define APIENTRY
#endif
#include "gauge.hpp"

namespace castrel {

// Names from a context the system took away mean nothing in its replacement, where
// deleting them could hit new objects. They are dropped while this scope is open.
class LostNames {
    static inline bool open = false;

  public:
    LostNames() { open = true; }
    ~LostNames() { open = false; }
    LostNames(const LostNames&) = delete;
    LostNames& operator=(const LostNames&) = delete;
    static bool dropping() { return open; }
};

// All GL names belong to the current context and are destroyed before it.
template <auto generate, auto destroy> class Name {
    GLuint id = 0;

  public:
    Name() { generate(1, &id); }
    ~Name() {
        if (id && !LostNames::dropping()) destroy(1, &id);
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
using Query = Name<glGenQueries, glDeleteQueries>;
using Sampler = Name<glGenSamplers, glDeleteSamplers>;
using Layout = Name<glGenVertexArrays, glDeleteVertexArrays>;
using Framebuffer = Name<glGenFramebuffers, glDeleteFramebuffers>;
using Renderbuffer = Name<glGenRenderbuffers, glDeleteRenderbuffers>;

class Program {
    GLuint id;

  public:
    // The outputs of the vertex stage to capture are flat integers named out0, out1 and so on.
    Program(const char* vertex, const char* fragment, int captured = 0);
    // For devices with compute shaders.
    explicit Program(const char* compute);
    Program(const Program&) = delete;
    Program(Program&& other) noexcept : id(std::exchange(other.id, 0)) {}
    Program& operator=(const Program&) = delete;
    Program& operator=(Program&& other) noexcept {
        std::swap(id, other.id);
        return *this;
    }
    ~Program() {
        if (!LostNames::dropping()) glDeleteProgram(id);
    }
    void use() const { glUseProgram(id); }
    GLuint name() const { return id; }
    GLint uniform(const char* name) const;
};

void checkGL(const char* operation);
// Reading the error state makes a browser wait for the GPU process, so the
// per-frame checks only run on other platforms.
inline void checkFrame([[maybe_unused]] const char* operation) {
#ifndef __EMSCRIPTEN__
    checkGL(operation);
#endif
}
void checkTarget(const char* name);
// Filters and clamps the texture in the active unit.
void sampling(GLint filter);

// Skips redundant state changes, which are expensive to validate in WebGL.
// Names can be reused after a deletion, so call forget() after creating GL objects.
class State {
    static constexpr GLuint unknown = ~GLuint(0);
    static constexpr size_t units = 17;
    GLuint program, layout, unit;
    std::array<GLuint, units> textures, cubes, samplers;
    std::array<int, 4> toggles;
    int blending, depthWrites;
    // How the next objects treat depth, stencil and color, and which faces they leave out.
    std::array<int, 8> rules;

  public:
    State() { forget(); }
    void forget();
    void use(const Program& next);
    void bind(const Layout& next);
    void select(GLuint index);
    void texture(GLuint index, GLuint name);
    void cube(GLuint index, GLuint name);
    // Selects a texture for the following uploads.
    void edit(GLuint name);
    void sampler(GLuint index, GLuint name);
    void toggle(GLenum capability, bool on);
    void blend(int mode);
    void depthMask(bool on);
    void apply(int depthTest, int cull, bool mirrored, bool paint, int stencilTest, int value, int pass);
    void usual() { apply(0, 0, false, true, 0, 0, 0); }
};

struct RenderStats {
    uint64_t draws = 0;
    uint64_t triangles = 0;
    uint64_t models = 0;
    uint64_t culled = 0;
    uint64_t uploads = 0;
    uint64_t uploadBytes = 0;
    uint64_t shadowDraws = 0;
    uint64_t readbacks = 0;
    uint64_t previewReadbacks = 0;
    uint64_t previewBytes = 0;
};

// A window of tile numbers from a map, where zero is an empty cell.
struct TileGrid {
    int left, top, columns, rows; // The cells to draw.
    int64_t image;
    int tileWidth, tileHeight, imageColumns;
};
// Where local pixels land on the canvas.
struct Placement {
    float x, y, ax, ay, bx, by;
};

// The part of a tile map in a texture.
struct TileWindow {
    Texture texture;
    int left = 0, top = 0, columns = 0, rows = 0;
    int64_t version = 0; // Of the map, or zero when only the cells tell.
    int64_t largest = 0;
    std::vector<uint32_t> cells;
    std::vector<uint32_t> before; // How many tiles are above and to the left of a corner.
    bool changed = true;
    uint64_t used = 0;
};

class Context {
    SDL_GLContext handle;
    bool offscreen = false;

  public:
    SDL_Window* window;
    explicit Context(SDL_Window* w);
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    ~Context() { SDL_GL_DestroyContext(handle); }
    void activate() const;
    // SDL releases the context when Android pauses the game. Binding it without a surface
    // lets the game finish a frame, until attach() hands it back before SDL waits.
    bool detach();
    void attach();
    bool detached() const { return offscreen; }
    // Android replaces a context that did not survive in the background.
    bool replaced() const;
    void adopt() { SDL_GL_DestroyContext(std::exchange(handle, SDL_GL_GetCurrentContext())); }
};

// Two triangles with corners in order around the shape.
struct Quad {
    std::array<SDL_FPoint, 4> corners;
    float u0, v0, u1, v1;
    std::array<uint8_t, 4> color;
};
class Shading;
// Color matrices that one shape goes through on its own, and how much of the result is seen.
struct Tone {
    static constexpr int most = 4;
    int count = 0;
    float opacity = 1;
    std::array<std::array<float, 16>, most> turns{};
    std::array<std::array<float, 4>, most> moves{};
    bool operator==(const Tone&) const = default;
};
// Shows how a picture is made instead of the picture.
enum class Look { Picture, Wireframe, Overdraw, Batches };
uint32_t batchColor(size_t index);
class Device {
  public:
    struct Vertex {
        float x, y, z;
        float u, v;
        std::array<uint8_t, 4> color;
    };

  private:
    struct Command {
        size_t first;
        GLuint image;
        int blend;
        SDL_Rect clip;
        bool spatial;
        int64_t shader = 0;
        // Whether the shader reads values that every shape has for itself.
        bool own = false;
        // Where the outline of letters lies in an image of distances, or zero.
        float edge = 0;
        // The place in `tones` plus one, or zero.
        size_t tone = 0;
    };
    std::vector<Tone> tones;
    struct ToneProgram {
        Program program;
        GLint scale, count, opacity, turns, moves, mixing;
        ToneProgram();
    };
    std::optional<ToneProgram> toneProgram;
    struct EdgeProgram {
        Program program;
        GLint scale, edge, mixing;
        explicit EdgeProgram(bool letters);
    };
    std::optional<EdgeProgram> letterProgram, curveProgram;

    struct TileProgram {
        Program program;
        GLint scale, origin, axes, first, size, tile, columns, dye, mixing;
        TileProgram(const char* vertex, const char* fragment);
    };

    Context context;
    Framebuffer canvas;
    Texture color;
    Renderbuffer depth;
    // Several samples for each pixel, averaged into the canvas before anything reads it.
    struct Samples {
        Framebuffer frame;
        Renderbuffer color;
    };
    std::optional<Samples> soft;
    // The window itself can take the UI unless we need to keep its pixels or scale again.
    std::optional<Samples> composite;
    int compositeWidth = 0, compositeHeight = 0;
    int worldWidth = 0, worldHeight = 0;
    bool direct = false;
    struct Stage {
        Framebuffer frame;
        Renderbuffer color;
        int width = 0, height = 0;
        struct Copy {
            Buffer buffer;
            GLsync done = nullptr;
            uint64_t tag = 0;
            int width = 0, height = 0;
            size_t room = 0;
        };
        std::array<Copy, 3> copies;
        size_t next = 0;
        Stage();
        ~Stage();
    };
    std::optional<Stage> staged;
    int samples = 1;
    Program basic;
    Layout layout;
    Buffer stream;
    std::vector<std::optional<Texture>> textures;
    // The shared preview queue owns these names until the next frame arrives.
    std::map<int64_t, GLuint> previews;
    // The textures that compute shaders can write.
    std::set<int64_t> writable;
    // The textures with smaller versions of their pixels.
    std::set<int64_t> shrunk;
    std::unordered_map<int64_t, uint64_t> edits;
    // Compressed images. `level` is the next one to send, and all smaller ones are there.
    struct Steps {
        std::shared_ptr<const Packed> image;
        size_t skip = 0, level = 0, strip = 0;
        bool smooth = false;
        // Whether 3D uses it, which needs the smaller versions too.
        bool deep = false, chain = false;
        bool done() const { return level == skip; }
    };
    std::map<int64_t, Steps> packs;
    std::vector<uint64_t> sizes;
    void begin(int64_t handle, Steps& steps);
    // Sends what the budget allows, and gives back what is left of it.
    uint64_t feed(int64_t handle, Steps& steps, uint64_t budget);
    void step();
    // Turns a compressed image into one that can change.
    void expand(int64_t handle);
    Texture blank;
    GLint modeUniform, scaleUniform, mixUniform;
    // Keeps its memory, and hands out room without filling it first.
    class Batch {
        std::unique_ptr<Vertex[]> vertices;
        size_t used = 0, room = 0;

      public:
        size_t size() const { return used; }
        const Vertex* data() const { return vertices.get(); }
        void clear() { used = 0; }
        Vertex* add(size_t count) {
            if (used + count > room) {
                room = std::max(used + count, std::max<size_t>(room * 2, 1024));
                std::unique_ptr<Vertex[]> next(new Vertex[room]);
                std::copy_n(vertices.get(), used, next.get());
                vertices = std::move(next);
            }
            return vertices.get() + std::exchange(used, used + count);
        }
    } batch;
    // One vector per vertex for the instance values of shaders. Allocated at the first use.
    struct Own {
        Layout layout;
        std::array<Buffer, 4> buffers;
        std::array<std::vector<std::array<float, 4>>, 4> values;
        Own(GLuint stream);
    };
    std::optional<Own> own;
    std::vector<Command> commands;
    int spatial = -1, mixing = -1;
    std::optional<TileProgram> tileProgram, cellProgram;
    std::optional<Layout> corners;
    std::unordered_map<const void*, TileWindow> tileWindows;
    uint64_t presents = 0;
    int most = 0;
    uint64_t pace = 0;
    GLuint target = 0;
    // Whether the canvas holds depth values since its last clear, and whether they were dropped.
    bool deep = true, stale = false;

    bool pending(GLuint texture) const;
    // Replaces the waiting shapes with what `look` shows of them.
    void disguise();
    void prepare(bool perspective, GLuint texture, int mode = 1,
                 SDL_Rect bounds = {-1, -1, -1, -1}, int64_t shader = 0, bool own = false, float edge = 0,
                 size_t tone = 0);
    static void describe();
    void initialize();
    void allocate();
    void fill(GLuint name, int w, int h, const unsigned char* rgba);
    void quad(int x, int y, int w, int h, uint32_t rgb, GLuint texture, float u0, float v0,
              float u1, float v1);

  public:
    // The size that drawing uses, and the pixels behind it.
    int width, height;
    int wide = width, high = height;
    // Whether owners keep CPU copies of what they upload, to survive a lost context.
    const bool recoverable;
    // The functions that OpenGL 4.3 and ES 3.1 add, for games that ask for them.
    struct Compute {
        void(APIENTRY* dispatch)(GLuint, GLuint, GLuint);
        void(APIENTRY* barrier)(GLbitfield);
        void(APIENTRY* image)(GLuint, GLuint, GLint, GLboolean, GLint, GLenum, GLenum);
        void(APIENTRY* storage)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
        Compute();
    };
    std::optional<Compute> compute;
    Shading* shading = nullptr;
    RenderStats stats;
    Look look = Look::Picture;
    Gauge gauge;
    // How long the last present() waited for the display.
    std::chrono::nanoseconds swapping{};
    State state;
    Device(SDL_Window*, int w, int h, bool compute = false);
    ~Device();
    void activate() const { context.activate(); }
    bool lost() const { return context.replaced(); }
    bool detach() { return context.detach(); }
    void attach() { context.attach(); }
    bool detached() const { return context.detached(); }
    // Rebuilds the canvas in the replacement context. Textures need restore() next.
    void recover();
    void restore(int64_t handle, int w, int h, const unsigned char* rgba);
    // Moves to a new context the way Android does, for tests.
    void loseContext();
    std::string driver() const;
    void bindCanvas() const;
    // What drawing goes to: zero for the canvas, or the frame of setTarget().
    GLuint targetName() const { return target; }
    GLuint canvasName() const {
        if (worldWidth) return direct ? 0 : GLuint(composite->frame);
        return soft ? soft->frame : canvas;
    }
    void beginUI(int w, int h, bool window);
    void resumeWorld();
    void scissor(const SDL_Rect& clip);
    // Binds the finished pixels of the canvas for reading.
    void readCanvas();
    void setTarget(GLuint id, int width, int height, int wide, int high);
    float density() const { return float(wide) / float(width); }
    bool smooth() const { return !target && (samples > 1 || wide != width || high != height); }
    int sampling() const { return samples; }
    // Call before testing against the depth of the canvas.
    void keepDepth();
    void resize(int width, int height, int wide, int high, int samples);
    // Draws a texture whose first row is at the bottom.
    void picture(GLuint texture, int x, int y, int w, int h);
    void flush();
    void clear(uint32_t rgb, float alpha = 1);
    void rectangle(int x, int y, int w, int h, uint32_t rgb);
    void line(int x, int y, int x2, int y2, uint32_t rgb);
    // Filters an image that is drawn larger or smaller.
    void smooth(int64_t handle);
    // Copies the canvas as a window of this size would show it, without waiting for the GPU. The tag
    // comes back with the copy.
    void stage(int w, int h, SDL_Rect view, uint64_t tag);
    void copyView(GLuint target, int w, int h, SDL_Rect view, bool flip);
    void preview(int64_t handle, int w, int h, GLuint name);
    bool isPreview(int64_t handle) const { return previews.contains(handle); }
    // Hands out the copies that are ready, the oldest one first, and waits for them at most this long.
    void collect(uint64_t nanoseconds, const std::function<uint8_t*(int, int)>& room,
                 const std::function<void(int, int, uint64_t)>& done);
    // The pixels of an image, from its first row.
    std::vector<uint8_t> read(int64_t handle, int width, int height);
    void upload(int w, int h, const unsigned char* rgba, int64_t replace = 0);
    void upload(std::shared_ptr<const Packed> image, int64_t replace = 0, bool deep = false);
    bool compressed(int64_t handle) const { return packs.contains(handle); }
    // Starts a compressed image again in a new context.
    void repeat(int64_t handle);
    // How many bytes of compressed images each frame sends, or zero for all at once.
    void hurry(uint64_t bytes);
    // The longest side of compressed images, or zero for any.
    void limit(int side);
    int waiting() const;
    // The bytes of all images on the graphics card.
    uint64_t memory() const;
    void update(int64_t handle, SDL_Rect area, const uint8_t* rgba, int rowLength);
    void release(int64_t handle);
    // Needs no active context. The caller fills six vertices for each shape.
    std::span<Vertex> quads(size_t count, int64_t handle, int mode, const SDL_Rect& clip);
    void quad(const Quad&, int64_t handle, int mode, const SDL_Rect& clip, float edge = 0,
              const Tone* tone = nullptr);
    void geometry(std::span<const SDL_Vertex> vertices, int64_t handle, int mode, SDL_Rect clip,
                  int64_t shader = 0);
    TileWindow& tileWindow(const void* map);
    // Draws a whole grid as one quad. The fragment shader looks up the tiles.
    void tiles(TileWindow& window, const TileGrid& grid, const Placement& at, float opacity, uint32_t color, int mode, SDL_Rect clip);
    // Draws a quad many times with a shader that places the copies. The corners start at the
    // origin of the placement.
    void many(int64_t shader, int64_t handle, int count, float w, float h,
              std::array<uint8_t, 4> color, const Placement& at, int mode, SDL_Rect clip);
    GLuint texture(int64_t handle) const;
    // The same with all its pixels, for shaders that count them.
    GLuint whole(int64_t handle);
    // A texture with smaller versions of its pixels, made at the first use after a change.
    GLuint mipmapped(int64_t handle);
    void changed(int64_t handle) {
        shrunk.erase(handle);
        ++edits[handle];
    }
    // Grows with every change of an image.
    uint64_t version(int64_t handle) const {
        const auto found = edits.find(handle);
        return found == edits.end() ? 0 : found->second;
    }
    // Lets the program in use write an image as rgba8. Its pixels stay.
    void bindTarget(GLuint unit, int64_t handle, int w, int h);
    void dispatch(std::array<int, 3> groups);
    GLuint white() const { return blank; }
    // Whether unsubmitted work uses a shader.
    bool draws(int64_t shader) const;
    void sprite(int64_t handle, int w, int h, SDL_Rect src, SDL_Rect dst, bool flip);
    void triangle(const std::array<float, 9>& positions, float focal, uint32_t rgb);
    void present(bool visible, rook::Scaling mode);
    std::vector<uint8_t> pixels();
    std::vector<uint8_t> pixels(int64_t image, int w, int h);
};

} // namespace castrel
