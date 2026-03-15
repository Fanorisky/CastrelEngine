#include "gl.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace castrel {
namespace {
constexpr size_t capacity = 6 * 8192;
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
#define CASTREL_GLSL_HEADER "#version 300 es\nprecision highp float;"
#else
#define CASTREL_GLSL_HEADER "#version 330 core"
#endif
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
constexpr auto fragmentSource = CASTREL_GLSL_HEADER R"glsl(
in vec2 texcoord;
in vec4 color;
uniform sampler2D atlas;
uniform bool textured;
out vec4 result;
void main() {
    result = textured ? texture(atlas, texcoord) * color : color;
}
)glsl";
#undef CASTREL_GLSL_HEADER

struct Shader {
    GLuint id;
    Shader(GLenum type, const char* source) : id(glCreateShader(type)) {
        if (!id) throw std::runtime_error("OpenGL could not create a shader");
        glShaderSource(id, 1, &source, nullptr);
        glCompileShader(id);
        GLint ok = 0;
        glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[4096]{};
            glGetShaderInfoLog(id, sizeof(log), nullptr, log);
            glDeleteShader(id);
            throw std::runtime_error(std::string("GLSL compilation failed: ") + log);
        }
    }
    ~Shader() { glDeleteShader(id); }
};
std::array<uint8_t, 4> rgba(uint32_t rgb) {
    return {uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb), 255};
}
void sampling(GLint filter) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
} // namespace

void checkGL(const char* operation) {
    auto error = glGetError();
    if (error != GL_NO_ERROR)
        throw std::runtime_error(std::string(operation) + " failed with OpenGL error " +
                                 std::to_string(error));
}
void checkTarget(const char* name) {
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error(std::string("incomplete OpenGL framebuffer: ") + name);
}

Program::Program(const char* vertex, const char* fragment) {
    Shader vs(GL_VERTEX_SHADER, vertex), fs(GL_FRAGMENT_SHADER, fragment);
    id = glCreateProgram();
    if (!id) throw std::runtime_error("OpenGL could not create a program");
    glAttachShader(id, vs.id);
    glAttachShader(id, fs.id);
    glLinkProgram(id);
    glDetachShader(id, vs.id);
    glDetachShader(id, fs.id);
    GLint ok = 0;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096]{};
        glGetProgramInfoLog(id, sizeof(log), nullptr, log);
        glDeleteProgram(id);
        throw std::runtime_error(std::string("GLSL link failed: ") + log);
    }
}

GLint Program::uniform(const char* name) const {
    GLint location = glGetUniformLocation(id, name);
    if (location < 0) throw std::runtime_error(std::string("missing GLSL uniform: ") + name);
    return location;
}

Context::Context(SDL_Window* w) : handle(SDL_GL_CreateContext(w)), window(w) {
    if (!handle) throw std::runtime_error(std::string("OpenGL 3.3 context: ") + SDL_GetError());
#if defined(_WIN32) && !defined(__CYGWIN__)
    castrelLoadGL();
#endif
    // The game loop owns frame pacing, including when the display refreshes above 60 Hz.
    SDL_GL_SetSwapInterval(0);
}

void Context::activate() const {
    if (SDL_GL_GetCurrentContext() != handle && !SDL_GL_MakeCurrent(window, handle))
        throw std::runtime_error(std::string("cannot activate OpenGL context: ") + SDL_GetError());
}

Device::Device(SDL_Window* window, int w, int h)
    : context(window), basic(vertexSource, fragmentSource), width(w), height(h) {
    glDisable(GL_DITHER);
#ifdef GL_MULTISAMPLE
    glDisable(GL_MULTISAMPLE);
#endif
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    allocate();

    basic.use();
    modeUniform = basic.uniform("spatial");
    textureUniform = basic.uniform("textured");
    glUniform1i(basic.uniform("atlas"), 0);
    glUniform2f(basic.uniform("scale"), 2.f / w, 2.f / h);
    glBindVertexArray(layout);
    glBindBuffer(GL_ARRAY_BUFFER, stream);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, u)));
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, color)));
    for (GLuint i = 0; i < 3; ++i)
        glEnableVertexAttribArray(i);
    batch.reserve(1024);
    clear(0);
    checkGL("initializing the canvas");
}

void Device::allocate() {
    bindCanvas();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    sampling(GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    checkTarget("canvas");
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
    glBindFramebuffer(GL_FRAMEBUFFER, target ? target : GLuint(canvas));
    glViewport(0, 0, width, height);
}

void Device::setTarget(GLuint id, int w, int h) {
    flush();
    target = id;
    width = w;
    height = h;
    bindCanvas();
    basic.use();
    glUniform2f(basic.uniform("scale"), 2.f / w, 2.f / h);
}
void Device::resize(int w, int h) {
    activate();
    setTarget(0, w, h);
    allocate();
    clear(0);
    checkGL("resizing the canvas");
}
void Device::flush() {
    if (batch.empty()) return;
    basic.use();
    glUniform1i(modeUniform, spatial);
    glUniform1i(textureUniform, image != 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, image);
    glBindSampler(0, 0);
    glDisable(GL_CULL_FACE);
    if (clip.w >= 0) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(clip.x, height - clip.y - clip.h, clip.w, clip.h);
    }
    if (blend == 2) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
    } else if (blend == 3) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    } else if (blend == 1 || (!blend && image)) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    } else
        glDisable(GL_BLEND);
    if (spatial) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
    } else
        glDisable(GL_DEPTH_TEST);

    glBindVertexArray(layout);
    glBindBuffer(GL_ARRAY_BUFFER, stream);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(batch.size() * sizeof(Vertex)), batch.data(),
                 GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(batch.size()));
    if (clip.w >= 0) glDisable(GL_SCISSOR_TEST);
    stats.triangles += batch.size() / 3;
    ++stats.draws;
    batch.clear();
}

void Device::prepare(bool perspective, GLuint textureId, int mode, SDL_Rect bounds) {
    if (spatial != perspective || textureId != image || blend != mode ||
        !SDL_RectsEqual(&clip, &bounds) || batch.size() + 6 > capacity)
        flush();
    blend = mode;
    clip = bounds;
    spatial = perspective;
    image = textureId;
}

void Device::clear(uint32_t rgb) {
    // A full clear supersedes unsubmitted work and resets the 3D depth test.
    batch.clear();
    auto c = rgba(rgb);
    glClearColor(c[0] / 255.f, c[1] / 255.f, c[2] / 255.f, 1.f);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Device::quad(int x, int y, int w, int h, uint32_t rgb, GLuint textureId, float u0, float v0,
                  float u1, float v1) {
    if (w <= 0 || h <= 0 || x >= width || y >= height || x + w <= 0 || y + h <= 0) return;
    prepare(false, textureId);
    auto c = rgba(rgb);
    Vertex a{float(x), float(y), 0, u0, v0, c}, b{float(x + w), float(y), 0, u1, v0, c};
    Vertex d{float(x), float(y + h), 0, u0, v1, c}, e{float(x + w), float(y + h), 0, u1, v1, c};
    batch.insert(batch.end(), {a, b, e, a, e, d});
}

void Device::rectangle(int x, int y, int w, int h, uint32_t rgb) {
    quad(x, y, w, h, rgb, 0, 0, 0, 1, 1);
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

void Device::geometry(std::span<const SDL_Vertex> vertices, int64_t handle, int mode,
                      SDL_Rect bounds) {
    GLuint id = handle ? texture(handle) : 0;
    prepare(false, id, mode, bounds);
    if (batch.size() + vertices.size() > capacity) flush();
    for (const auto& v : vertices) {
        auto c = v.color;
        batch.push_back({v.position.x, v.position.y, 0, v.tex_coord.x, v.tex_coord.y,
                         {uint8_t(std::lround(c.r * 255)), uint8_t(std::lround(c.g * 255)),
                          uint8_t(std::lround(c.b * 255)), uint8_t(std::lround(c.a * 255))}});
    }
}

void Device::upload(int w, int h, const unsigned char* pixels, int64_t replace) {
    if (replace) {
        texture(replace);
        flush();
    }
    Texture t;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    sampling(GL_NEAREST);
    checkGL("uploading the texture");
    if (replace)
        textures[replace - 1] = std::move(t);
    else
        textures.emplace_back(std::move(t));
    ++stats.uploads;
    stats.uploadBytes += uint64_t(w) * h * 4;
}

void Device::update(int64_t handle, SDL_Rect area, const uint8_t* rgba, int rowLength) {
    auto id = texture(handle);
    if (id == image) flush();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, rowLength);
    glTexSubImage2D(GL_TEXTURE_2D, 0, area.x, area.y, area.w, area.h, GL_RGBA, GL_UNSIGNED_BYTE,
                    rgba);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    checkGL("updating a texture region");
    ++stats.uploads;
    stats.uploadBytes += uint64_t(area.w) * area.h * 4;
}

GLuint Device::texture(int64_t handle) const {
    if (handle <= 0 || uint64_t(handle) > textures.size() || !textures[handle - 1])
        throw std::runtime_error("invalid texture handle");
    return *textures[size_t(handle) - 1];
}

void Device::release(int64_t handle) {
    if (texture(handle) == image) flush();
    textures[handle - 1].reset();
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
        batch.push_back({p[i] * focal, p[i + 1] * focal, p[i + 2], 0, 0, c});
}

void Device::present(bool visible, rook::ScaleMode mode) {
    flush();
    int w = 0, h = 0;
    if (visible && SDL_GetWindowSizeInPixels(context.window, &w, &h) && w > 0 && h > 0) {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        const auto view = rook::viewport(width, height, w, h, mode);
        // Swapped buffers keep stale or undefined contents under the bars.
        if (view.w != w || view.h != h) {
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        const int bottom = h - view.y - view.h;
        glBlitFramebuffer(0, 0, width, height, view.x, bottom, view.x + view.w, bottom + view.h,
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
        SDL_GL_SwapWindow(context.window);
        bindCanvas();
    } else
        glFlush();
    checkGL("presenting the canvas");
}

std::vector<uint8_t> Device::pixels() {
    flush();
    size_t stride = size_t(width) * 4;
    std::vector<uint8_t> data(stride * height);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    checkGL("reading the canvas");
    ++stats.readbacks;
    for (int y = 0; y < height / 2; ++y)
        std::swap_ranges(data.begin() + y * stride, data.begin() + (y + 1) * stride,
                         data.begin() + (height - 1 - y) * stride);
    return data;
}
} // namespace castrel
