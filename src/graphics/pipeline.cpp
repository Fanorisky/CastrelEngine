#include "pipeline.hpp"
#include "shaders.hpp"
#include <cstddef>

namespace castrel {
namespace {
void attribute(GLuint index, int count, size_t stride, size_t offset, bool perInstance) {
    glEnableVertexAttribArray(index);
    glVertexAttribPointer(index, count, GL_FLOAT, GL_FALSE, GLsizei(stride),
                          reinterpret_cast<void*>(offset));
    if (perInstance) glVertexAttribDivisor(index, 1);
}
void matrix(GLint location, const Matrix& m) {
    glUniformMatrix4fv(location, 1, GL_FALSE, m.v.data());
}
void vector(GLint location, const Vec3& v) {
    glUniform3f(location, v.x, v.y, v.z);
}
} // namespace

GpuMesh::GpuMesh(const Geometry& g, GLuint instances) : count(GLsizei(g.indices.size())) {
    static_assert(sizeof(Vec3) == 3 * sizeof(float));
    static_assert(offsetof(Instance, emission) == offsetof(Instance, albedo) + sizeof(Vec3));
    glBindVertexArray(layout);
    glBindBuffer(GL_ARRAY_BUFFER, vertices);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(g.vertices.size() * sizeof(Vertex)), g.vertices.data(),
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(g.indices.size() * sizeof(uint32_t)),
                 g.indices.data(), GL_STATIC_DRAW);
    attribute(0, 3, sizeof(Vertex), offsetof(Vertex, position), false);
    attribute(1, 3, sizeof(Vertex), offsetof(Vertex, normal), false);
    attribute(2, 2, sizeof(Vertex), offsetof(Vertex, u), false);
    glBindBuffer(GL_ARRAY_BUFFER, instances);
    for (int i = 0; i < 4; ++i)
        attribute(3 + i, 4, sizeof(Instance), offsetof(Instance, model) + i * 4 * sizeof(float),
                  true);
    attribute(7, 4, sizeof(Instance), offsetof(Instance, albedo), true);
    attribute(8, 3, sizeof(Instance), offsetof(Instance, roughness), true);
    attribute(9, 4, sizeof(Instance), offsetof(Instance, emissive), true);
    attribute(10, 3, sizeof(Instance), offsetof(Instance, cutoff), true);
    checkGL("uploading a mesh");
}

Pipeline::Pass::Pass(const Program& p)
    : matrix(p.uniform("viewProjection")), textured(p.uniform("textured")),
      alphaMode(p.uniform("alphaMode")) {
    p.use();
    glUniform1i(p.uniform("baseMap"), 0);
}

Pipeline::Atmosphere::Atmosphere(const Program& p)
    : zenith(p.uniform("zenith")), horizon(p.uniform("horizon")), sun(p.uniform("sun")),
      radiance(p.uniform("radiance")) {}
void Pipeline::Atmosphere::set(const Sky& values) const {
    vector(zenith, values.zenith);
    vector(horizon, values.horizon);
    vector(sun, values.sun);
    vector(radiance, values.light * values.intensity);
}

Pipeline::Pipeline(Device& d)
    : device(d), lit(shader::vertex, shader::fragment), depth(shader::vertex, shader::depth),
      sky(shader::skyVertex, shader::skyFragment), colorPass(lit), shadowPass(depth), colors(lit),
      background(sky), eye(lit.uniform("eye")), lightCount(lit.uniform("lightCount")),
      positions(lit.uniform("lightPosition[0]")), powers(lit.uniform("lightColor[0]")),
      directions(lit.uniform("lightDirection[0]")), shadows(lit.uniform("shadows")),
      lightMatrix(lit.uniform("lightMatrix")), ambient(lit.uniform("ambient")),
      fog(lit.uniform("fog")), view(sky.uniform("view")),
      surfaceMapEnabled(lit.uniform("surfaceMapEnabled")),
      normalMapEnabled(lit.uniform("normalMapEnabled")),
      emissionMapEnabled(lit.uniform("emissionMapEnabled")),
      occlusionMapEnabled(lit.uniform("occlusionMapEnabled")), unlit(lit.uniform("unlit")),
      slope(sky.uniform("slope")), inner(lit.uniform("lightInner[0]")),
      fogRange(lit.uniform("fogRange")), shadowBias(lit.uniform("shadowBias")),
      usePanorama(sky.uniform("usePanorama")) {
    sky.use();
    glUniform1i(sky.uniform("panorama"), 0);
    lit.use();
    glUniform1i(lit.uniform("shadowMap"), 1);
    glUniform1i(lit.uniform("surfaceMap"), 2);
    glUniform1i(lit.uniform("normalMap"), 3);
    glUniform1i(lit.uniform("emissiveMap"), 4);
    glUniform1i(lit.uniform("occlusionMap"), 5);
    glSamplerParameteri(tile, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glSamplerParameteri(tile, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(tile, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glSamplerParameteri(tile, GL_TEXTURE_WRAP_T, GL_REPEAT);
    checkGL("creating the scene pipeline");
    device.state.forget();
}

std::unique_ptr<GpuMesh> Pipeline::upload(const Geometry& data) {
    auto mesh = std::make_unique<GpuMesh>(data, instances);
    device.state.forget();
    ++device.stats.uploads;
    device.stats.uploadBytes +=
        data.vertices.size() * sizeof(Vertex) + data.indices.size() * sizeof(uint32_t);
    return mesh;
}

void Pipeline::setupShadow(int size) {
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(0, 0, size, size);
    if (size != resolution) {
        device.state.edit(shadow);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT,
                     GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadow, 0);
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
        const GLenum none = GL_NONE;
        glDrawBuffers(1, &none);
#else
        glDrawBuffer(GL_NONE);
#endif
        glReadBuffer(GL_NONE);
        checkTarget("directional shadow map");
        resolution = size;
    }
    glClear(GL_DEPTH_BUFFER_BIT);
}

void Pipeline::batches(const View& frame, bool casting) {
    const auto& pass = casting ? shadowPass : colorPass;
    auto& state = device.state;
    glBindBuffer(GL_ARRAY_BUFFER, instances);
    state.sampler(0, tile);
    if (!casting)
        for (unsigned i = 2; i <= 5; ++i)
            state.sampler(i, tile);
    // Consecutive batches usually share their material switches.
    std::array<int, 7> switches;
    switches.fill(-1);
    auto set = [&](size_t index, GLint location, int value) {
        if (switches[index] == value) return;
        glUniform1i(location, value);
        switches[index] = value;
    };
    size_t i = 0;
    while (i < frame.draws.size()) {
        const auto& first = frame.draws[i];
        staging.clear();
        do {
            const auto& draw = frame.draws[i++];
            if (casting ? draw.shadow : draw.visible) staging.push_back(draw.instance);
        } while (i < frame.draws.size() && frame.draws[i].mesh == first.mesh &&
                 frame.draws[i].maps == first.maps);
        if (staging.empty()) continue;
        const auto& mesh = *first.mesh->gpu;
        state.bind(mesh.layout);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(staging.size() * sizeof(Instance)), staging.data(),
                     GL_STREAM_DRAW);
        set(0, pass.textured, first.maps.base != 0);
        set(1, pass.alphaMode, first.maps.alphaMode);
        state.texture(0, first.maps.base ? device.texture(first.maps.base) : 0);
        if (!casting) {
            std::array<int64_t, 4> maps{first.maps.surface, first.maps.normal, first.maps.emission,
                                        first.maps.occlusion};
            std::array<GLint, 4> toggles{surfaceMapEnabled, normalMapEnabled, emissionMapEnabled,
                                         occlusionMapEnabled};
            for (int j = 0; j < 4; ++j) {
                set(size_t(j + 2), toggles[j], maps[j] != 0);
                state.texture(GLuint(j + 2), maps[j] ? device.texture(maps[j]) : 0);
            }
            set(6, unlit, first.maps.unlit);
            state.blend(first.maps.alphaMode == Blend ? 1 : 0);
            state.depthMask(first.maps.alphaMode != Blend);
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
            glPolygonMode(GL_FRONT_AND_BACK, first.maps.wireframe ? GL_LINE : GL_FILL);
#endif
        }
        glDrawElementsInstanced(GL_TRIANGLES, mesh.count, GL_UNSIGNED_INT, nullptr,
                                GLsizei(staging.size()));
        ++device.stats.draws;
        device.stats.triangles += size_t(mesh.count / 3) * staging.size();
        if (casting)
            ++device.stats.shadowDraws;
        else
            device.stats.models += staging.size();
    }
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
#endif
    state.depthMask(true);
}

void Pipeline::render(const View& frame) {
    device.flush();
    auto& state = device.state;
    state.toggle(GL_DEPTH_TEST, true);
    state.depthMask(true);
    state.blend(0);
    state.toggle(GL_CULL_FACE, false);
    const auto& env = frame.sky;
    if (env.shadowSize) {
        setupShadow(env.shadowSize);
        state.use(depth);
        matrix(shadowPass.matrix, frame.sun);
        batches(frame, true);
    }

    device.bindCanvas();
    glClear(GL_DEPTH_BUFFER_BIT);
    if (env.background) {
        state.toggle(GL_DEPTH_TEST, false);
        state.use(sky);
        state.sampler(0, 0);
        matrix(view, frame.view);
        glUniform2f(slope, 1 / frame.projection.v[0], 1 / frame.projection.v[5]);
        background.set(env);
        glUniform1i(usePanorama, env.panorama != 0);
        state.texture(0, env.panorama ? device.texture(env.panorama) : 0);
        state.bind(fullscreen);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++device.stats.draws;
        ++device.stats.triangles;
        state.toggle(GL_DEPTH_TEST, true);
    }
    state.use(lit);
    matrix(colorPass.matrix, frame.projection * frame.view);
    matrix(lightMatrix, frame.sun);
    vector(eye, frame.camera.eye);
    colors.set(env);
    glUniform1f(ambient, env.ambient);
    glUniform1f(fog, env.fog);
    glUniform2f(fogRange, env.fogStart, env.fogEnd);
    glUniform1f(shadowBias, env.shadowBias);
    glUniform1i(shadows, env.shadowSize != 0);
    state.sampler(1, 0);
    state.texture(1, env.shadowSize ? GLuint(shadow) : 0);

    std::array<GLfloat, 16> cones{};
    std::array<GLfloat, 64> pos{}, power{}, direction{};
    for (int i = 0; i < frame.count; ++i) {
        const auto& light = frame.lights[i];
        int o = i * 4;
        pos[o] = light.position.x;
        pos[o + 1] = light.position.y;
        pos[o + 2] = light.position.z;
        pos[o + 3] = light.radius;
        power[o] = light.color.x;
        power[o + 1] = light.color.y;
        power[o + 2] = light.color.z;
        power[o + 3] = light.power;
        direction[o + 3] = -1;
        if (light.outer >= 0) {
            const auto d = light.direction.unit();
            direction[o] = d.x;
            direction[o + 1] = d.y;
            direction[o + 2] = d.z;
            direction[o + 3] = std::max(0.f, std::cos(light.outer));
            cones[i] = std::max(direction[o + 3] + 1e-6f, std::cos(light.inner));
        }
    }
    glUniform1i(lightCount, frame.count);
    glUniform4fv(positions, frame.count, pos.data());
    glUniform4fv(powers, frame.count, power.data());
    glUniform4fv(directions, frame.count, direction.data());
    glUniform1fv(inner, frame.count, cones.data());
    batches(frame, false);
    checkFrame("rendering the scene");
}
} // namespace castrel
