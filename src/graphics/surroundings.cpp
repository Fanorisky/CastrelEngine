#include "surroundings.hpp"
#include "shaders.hpp"

namespace castrel {
namespace {
constexpr int largest = 256, levels = 6;
void allocate(Device& device, GLuint cube, int count) {
    device.state.cube(0, cube);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cube);
    for (int level = 0; level < count; ++level)
        for (int side = 0; side < 6; ++side)
            glTexImage2D(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + side), level, GL_RGBA16F, largest >> level,
                         largest >> level, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, count - 1);
}
} // namespace

Surroundings::Surroundings(Device& d)
    : device(d), program(shader::skyVertex, shader::surroundFragment),
      at{program.uniform("side"),        program.uniform("stage"),  program.uniform("roughness"),
         program.uniform("width"),       program.uniform("usePanorama"), program.uniform("ranged"),
         program.uniform("zenith"),      program.uniform("horizon")} {
    program.use();
    glUniform1i(program.uniform("panorama"), 0);
    glUniform1i(program.uniform("source"), 1);
    glUniform1f(at.width, largest);
    allocate(device, sharp, 9);
    allocate(device, cube, levels);
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X, cube, 0);
    works = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    while (glGetError() != GL_NO_ERROR) {}
    if (!works) SDL_Log("Castrel draws without reflections of the sky, which this driver cannot make");
    device.state.forget();
}
void Surroundings::paint(GLuint to, int level, int size, int stage, float roughness) {
    glUniform1i(at.stage, stage);
    glUniform1f(at.roughness, roughness);
    glViewport(0, 0, size, size);
    for (int side = 0; side < 6; ++side) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + side),
                               to, level);
        glUniform1i(at.side, side);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++device.stats.draws;
        ++device.stats.triangles;
    }
}
GLuint Surroundings::show(const Sky& sky, GLuint panorama, const void* light) {
    if (!works) return 0;
    const Look look{sky.panorama, light, sky.panorama ? device.version(sky.panorama) : 0, sky.zenith, sky.horizon};
    if (shown == look) return cube;
    shown = look;
    auto& state = device.state;
    state.toggle(GL_DEPTH_TEST, false);
    state.toggle(GL_SCISSOR_TEST, false);
    state.blend(0);
    state.use(program);
    state.bind(corners);
    state.sampler(0, 0);
    state.sampler(1, 0);
    state.texture(0, panorama);
    glUniform1i(at.usePanorama, sky.panorama != 0);
    glUniform1i(at.ranged, light != nullptr);
    glUniform3f(at.zenith, sky.zenith.x, sky.zenith.y, sky.zenith.z);
    glUniform3f(at.horizon, sky.horizon.x, sky.horizon.y, sky.horizon.z);
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    // The target may not be a texture that the shader can read.
    state.cube(1, cube);
    paint(sharp, 0, largest, 0, 0);
    state.cube(1, sharp);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_CUBE_MAP, sharp);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    state.forget();
    state.use(program);
    state.bind(corners);
    state.sampler(1, 0);
    state.cube(1, sharp);
    state.toggle(GL_DEPTH_TEST, false);
    for (int level = 0; level < levels; ++level)
        paint(cube, level, largest >> level, level + 1 < levels ? 1 : 2, std::max(0.03f, float(level) / 4));
    state.toggle(GL_DEPTH_TEST, true);
    checkFrame("lighting a scene with its sky");
    return cube;
}

Contours::Contours(Device& d)
    : device(d), spread(shader::skyVertex, shader::contourFragment), texel(spread.uniform("texel")),
      reach(spread.uniform("width")), shape(shader::vertex, shader::silhouetteFragment),
      matrix(shape.uniform("viewProjection")), textured(shape.uniform("textured")),
      alphaMode(shape.uniform("alphaMode")), many(0), skinned(shape.uniform("castrelSkinned")), mark(shape.uniform("mark")) {
    spread.use();
    glUniform1i(spread.uniform("source"), 0);
    shape.use();
    glUniform1i(shape.uniform("baseMap"), 0);
    glUniform1i(shape.uniform("castrelBones"), 16);
    device.state.forget();
}
void Contours::open() {
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    if (width != device.wide || height != device.high) {
        width = device.wide;
        height = device.high;
        device.state.edit(marks);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        sampling(GL_NEAREST);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, marks, 0);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
        checkTarget("outlines");
    }
    glViewport(0, 0, width, height);
    device.state.toggle(GL_SCISSOR_TEST, false);
    device.state.depthMask(true);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
void Contours::draw(float widest) {
    auto& state = device.state;
    device.bindCanvas();
    state.toggle(GL_DEPTH_TEST, false);
    state.blend(1);
    state.use(spread);
    state.bind(corners);
    state.sampler(0, 0);
    state.texture(0, marks);
    glUniform2f(texel, 1.f / float(width), 1.f / float(height));
    glUniform1f(reach, widest);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++device.stats.draws;
    ++device.stats.triangles;
    state.blend(0);
    state.toggle(GL_DEPTH_TEST, true);
}
} // namespace castrel
