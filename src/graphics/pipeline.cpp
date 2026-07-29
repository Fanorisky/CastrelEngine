#include "pipeline.hpp"
#include "shaders.hpp"
#include <algorithm>
#include <cstddef>
#include <utility>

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

void GpuMesh::update(const std::vector<Vertex>& data) const {
    glBindBuffer(GL_ARRAY_BUFFER, vertices);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(data.size() * sizeof(Vertex)), data.data(), GL_DYNAMIC_DRAW);
}
GpuMesh::GpuMesh(const Geometry& g, GLuint instances, GLuint own) : count(GLsizei(g.indices.size())) {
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
    glBindBuffer(GL_ARRAY_BUFFER, own);
    for (int i = 0; i < 4; ++i)
        attribute(11 + i, 4, 16 * sizeof(float), i * 4 * sizeof(float), true);
    checkGL("uploading a mesh");
}

namespace {
// RKSL programs may lose inputs that a game's code does not need.
GLint location(const Program& p, const char* name, bool complete) {
    return complete ? p.uniform(name) : glGetUniformLocation(p.name(), name);
}
} // namespace
Pipeline::Pass::Pass(const Program& p, bool complete)
    : matrix(location(p, "viewProjection", complete)), textured(location(p, "textured", complete)),
      alphaMode(location(p, "alphaMode", complete)),
      many(glGetUniformLocation(p.name(), "castrelMany")) {
    p.use();
    glUniform1i(location(p, "baseMap", complete), 0);
}

Pipeline::Atmosphere::Atmosphere(const Program& p, bool complete)
    : zenith(location(p, "zenith", complete)), horizon(location(p, "horizon", complete)),
      sun(location(p, "sun", complete)), radiance(location(p, "radiance", complete)) {}
void Pipeline::Atmosphere::set(const Sky& values) const {
    vector(zenith, values.zenith);
    vector(horizon, values.horizon);
    vector(sun, values.sun);
    vector(radiance, values.light * values.intensity);
}

Pipeline::Lit::Lit(const Program& p, bool complete) : pass(p, complete), colors(p, complete) {
    const std::pair<GLint&, const char*> inputs[] = {
        {eye, "eye"},
        {lightCount, "lightCount"},
        {positions, "lightPosition[0]"},
        {powers, "lightColor[0]"},
        {directions, "lightDirection[0]"},
        {shadows, "shadows"},
        {lightMatrix, "lightMatrix"},
        {ambient, "ambient"},
        {fog, "fog"},
        {surfaceMapEnabled, "surfaceMapEnabled"},
        {normalMapEnabled, "normalMapEnabled"},
        {emissionMapEnabled, "emissionMapEnabled"},
        {occlusionMapEnabled, "occlusionMapEnabled"},
        {unlit, "unlit"},
        {inner, "lightInner[0]"},
        {fogRange, "fogRange"},
        {shadowBias, "shadowBias"},
        {film, "film"},
    };
    for (auto [input, name] : inputs)
        input = location(p, name, complete);
    GLint unit = 1;
    for (auto name : {"shadowMap", "surfaceMap", "normalMap", "emissiveMap", "occlusionMap"})
        glUniform1i(location(p, name, complete), unit++);
}

Pipeline::Pipeline(Device& d)
    : device(d), lit(shader::vertex, shader::fragment), depth(shader::vertex, shader::depth),
      sky(shader::skyVertex, shader::skyFragment), surfaces(lit, true), shadowPass(depth, true),
      background(sky, true), view(sky.uniform("view")), slope(sky.uniform("slope")),
      usePanorama(sky.uniform("usePanorama")), skyFilm(sky.uniform("film")) {
    sky.use();
    glUniform1i(sky.uniform("panorama"), 0);
    for (size_t i = 0; i < samplers.size(); ++i) {
        const GLuint sampler = samplers[i];
        const GLint filter = i % 2 ? GL_NEAREST : GL_LINEAR;
        const GLint distant = i % 2 ? GL_NEAREST_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_LINEAR;
        glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, i < 2 ? filter : distant);
        glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, filter);
        glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    checkGL("creating the scene pipeline");
    device.state.forget();
}

std::unique_ptr<GpuMesh> Pipeline::upload(const Geometry& data) {
    auto mesh = std::make_unique<GpuMesh>(data, instances, own);
    device.state.forget();
    ++device.stats.uploads;
    device.stats.uploadBytes +=
        data.vertices.size() * sizeof(Vertex) + data.indices.size() * sizeof(uint32_t);
    return mesh;
}

void Pipeline::update(const GpuMesh& mesh, const std::vector<Vertex>& data) {
    mesh.update(data);
    ++device.stats.uploads;
    device.stats.uploadBytes += data.size() * sizeof(Vertex);
}
Pipeline::Extract::Extract()
    : program(shader::vertex, shader::extract), pass(program, true), view(program.uniform("view")),
      kind(program.uniform("kind")), range(program.uniform("range")),
      normalMapEnabled(program.uniform("normalMapEnabled")) {
    glUniform1i(program.uniform("normalMap"), 3);
}
const Pipeline::Pass& Pipeline::select(const View& frame) {
    if (!extract) {
        extract.emplace();
        device.state.forget();
    }
    device.state.use(extract->program);
    matrix(extract->pass.matrix, frame.projection * frame.view);
    matrix(extract->view, frame.view);
    glUniform1i(extract->kind, int(frame.pass));
    glUniform2f(extract->range, frame.camera.nearPlane, frame.camera.farPlane);
    return extract->pass;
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

Pipeline::Lines::Lines()
    : program(shader::lineVertex, shader::lineFragment), matrix(program.uniform("viewProjection")),
      area(program.uniform("area")), eye(program.uniform("eye")), horizon(program.uniform("horizon")),
      fog(program.uniform("fog")), fogRange(program.uniform("fogRange")), film(program.uniform("film")) {
    glBindVertexArray(layout);
    glBindBuffer(GL_ARRAY_BUFFER, data);
    attribute(0, 3, sizeof(Segment), offsetof(Segment, from), true);
    attribute(1, 3, sizeof(Segment), offsetof(Segment, to), true);
    attribute(2, 4, sizeof(Segment), offsetof(Segment, color), true);
    attribute(3, 1, sizeof(Segment), offsetof(Segment, width), true);
}
void Pipeline::draw(const std::vector<Segment>& segments, const View& frame, bool hidden) {
    if (segments.empty()) return;
    auto& state = device.state;
    if (!lines) {
        lines.emplace();
        state.forget();
    }
    state.use(lines->program);
    state.bind(lines->layout);
    glBindBuffer(GL_ARRAY_BUFFER, lines->data);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(segments.size() * sizeof(Segment)), segments.data(),
                 GL_STREAM_DRAW);
    castrel::matrix(lines->matrix, frame.projection * frame.view);
    // The canvas spans two units of clip space.
    glUniform2f(lines->area, float(device.width) * .5f, float(device.height) * .5f);
    vector(lines->eye, frame.camera.eye);
    vector(lines->horizon, frame.sky.horizon);
    glUniform1f(lines->fog, frame.sky.fog);
    glUniform2f(lines->fogRange, frame.sky.fogStart, frame.sky.fogEnd);
    glUniform1i(lines->film, exposing);
    state.usual();
    state.blend(1);
    state.toggle(GL_DEPTH_TEST, hidden);
    state.depthMask(false);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(segments.size()));
    state.toggle(GL_DEPTH_TEST, true);
    ++device.stats.draws;
    device.stats.triangles += segments.size() * 2;
}
bool Pipeline::ranged() {
    if (!film) film.emplace(device);
    const bool works = film->open({});
    device.bindCanvas();
    return works;
}
void Pipeline::filter(int amount) {
    if (amount == filtering) return;
    filtering = amount;
    if (amount < 1 || !SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic")) return;
    GLint most = 1;
    glGetIntegerv(0x84FF /* GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT */, &most);
    glSamplerParameteri(samplers[2], 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */,
                        std::clamp(amount, 1, std::max(1, int(most))));
}

void Pipeline::batches(const View& frame, bool casting) {
    auto& state = device.state;
    const Lit* material = nullptr;
    const bool plain = !casting && frame.pass != castrel::Pass::Color;
    const Pass* pass = plain ? &select(frame) : nullptr;
    int64_t shader = plain ? 0 : -1;
    glBindBuffer(GL_ARRAY_BUFFER, instances);
    // A shader decides about visibility from every map.
    const bool every =
        !casting || std::ranges::any_of(frame.draws, [](const Draw& d) { return d.maps.shader != 0; });
    // Consecutive batches usually share their material switches.
    std::array<int, 7> switches;
    switches.fill(-1);
    auto set = [&](size_t index, GLint location, int value) {
        if (switches[index] == value) return;
        glUniform1i(location, value);
        switches[index] = value;
    };
    size_t i = 0;
    bool outlined = casting || plain;
    while (i < frame.draws.size()) {
        const auto& first = frame.draws[i];
        if (!outlined && first.maps.alphaMode == Blend) {
            outlined = true;
            draw(frame.lines, frame, true);
            glBindBuffer(GL_ARRAY_BUFFER, instances);
            shader = -1;
        }
        staging.clear();
        ownStaging.clear();
        do {
            const auto& draw = frame.draws[i++];
            if (!(casting ? draw.shadow : draw.visible)) continue;
            staging.push_back(draw.instance);
            if (draw.own >= 0) ownStaging.push_back(frame.own[size_t(draw.own)]);
        } while (!first.many && i < frame.draws.size() && !frame.draws[i].many &&
                 frame.draws[i].mesh == first.mesh && frame.draws[i].maps == first.maps);
        if (staging.empty()) continue;
        const auto& mesh = *first.mesh->gpu;
        if (first.maps.shader != shader) {
            shader = first.maps.shader;
            material = casting && !shader ? nullptr : &select(shader, frame, casting);
            pass = material ? &material->pass : &shadowPass;
            if (!material) state.use(depth);
            switches.fill(-1);
        }
        const GLuint sampler = samplers[size_t(first.maps.nearest) + (filtering ? 2 : 0)];
        state.sampler(0, sampler);
        if (every)
            for (unsigned j = 2; j <= 5; ++j)
                state.sampler(j, sampler);
        state.bind(mesh.layout);
        if (!ownStaging.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, own);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(ownStaging.size() * sizeof(ownStaging[0])),
                         ownStaging.data(), GL_STREAM_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER, instances);
        }
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(staging.size() * sizeof(Instance)), staging.data(),
                     GL_STREAM_DRAW);
        set(0, pass->textured, first.maps.base != 0);
        set(1, pass->alphaMode, first.maps.alphaMode);
        state.texture(0, first.maps.base ? picture(first.maps.base) : shader ? device.white() : 0);
        if (material) {
            std::array<int64_t, 4> maps{first.maps.surface, first.maps.normal, first.maps.emission,
                                        first.maps.occlusion};
            std::array<GLint, 4> toggles{material->surfaceMapEnabled, material->normalMapEnabled,
                                         material->emissionMapEnabled, material->occlusionMapEnabled};
            for (int j = 0; j < 4; ++j) {
                set(size_t(j + 2), toggles[j], maps[j] != 0);
                state.texture(GLuint(j + 2), maps[j] ? picture(maps[j]) : 0);
            }
            set(6, material->unlit, first.maps.unlit);
        }
        if (plain) {
            set(2, extract->normalMapEnabled, first.maps.normal != 0);
            state.texture(3, first.maps.normal ? picture(first.maps.normal) : 0);
        } else if (!casting) {
            state.blend(first.maps.alphaMode == Blend ? 1 : 0);
            const auto& rules = first.maps.rules;
            state.depthMask(first.maps.alphaMode != Blend && rules.depthWrite);
            state.apply(rules.depthTest, rules.cull, first.maps.mirrored, rules.paint, rules.stencilTest,
                        rules.stencilValue, rules.stencilPass);
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
            glPolygonMode(GL_FRONT_AND_BACK, first.maps.wireframe ? GL_LINE : GL_FILL);
#endif
        }
        const auto copies = first.many ? size_t(first.many) : staging.size();
        // Every copy reads the one object in the buffer.
        const auto step = [&](GLuint copiesPerObject) {
            for (GLuint at = 3; at <= 14; ++at)
                glVertexAttribDivisor(at, copiesPerObject);
        };
        if (first.many) {
            step(GLuint(first.many));
            glUniform1i(pass->many, first.many);
        }
        glDrawElementsInstanced(GL_TRIANGLES, mesh.count, GL_UNSIGNED_INT, nullptr,
                                GLsizei(copies));
        if (first.many) {
            step(1);
            glUniform1i(pass->many, 0);
        }
        ++device.stats.draws;
        device.stats.triangles += size_t(mesh.count / 3) * copies;
        if (casting)
            ++device.stats.shadowDraws;
        else
            device.stats.models += copies;
    }
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
#endif
    if (!outlined) draw(frame.lines, frame, true);
    if (!casting) state.usual();
    if (!casting && !plain) draw(frame.marks, frame, false);
    state.depthMask(true);
}

void Pipeline::render(const View& frame) {
    device.flush();
    ++frames;
    auto& state = device.state;
    state.toggle(GL_DEPTH_TEST, true);
    state.depthMask(true);
    state.blend(0);
    state.toggle(GL_CULL_FACE, false);
    const auto& env = frame.sky;
    filter(env.filtering);
    if (env.shadowSize) {
        setupShadow(env.shadowSize);
        state.use(depth);
        matrix(shadowPass.matrix, frame.sun);
        batches(frame, true);
    }

    exposing = 0;
    if (env.lens.hdr && frame.pass == castrel::Pass::Color) {
        if (!film) film.emplace(device);
        if (film->open(env.lens)) exposing = env.lens.curve ? 1 : 2;
    }
    if (!exposing) {
        device.bindCanvas();
        device.keepDepth();
        glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }
    if (env.background) {
        state.toggle(GL_DEPTH_TEST, false);
        state.use(sky);
        state.sampler(0, 0);
        matrix(view, frame.view);
        glUniform2f(slope, 1 / frame.projection.v[0], 1 / frame.projection.v[5]);
        background.set(env);
        glUniform1i(usePanorama, env.panorama != 0);
        glUniform1i(skyFilm, exposing);
        state.texture(0, env.panorama ? device.texture(env.panorama) : 0);
        state.bind(fullscreen);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++device.stats.draws;
        ++device.stats.triangles;
        state.toggle(GL_DEPTH_TEST, true);
    }
    state.sampler(1, 0);
    state.texture(1, env.shadowSize ? GLuint(shadow) : 0);
    batches(frame, false);
    if (exposing) film->develop(env.lens);
    std::erase_if(customs, [&](const auto& entry) { return frames - entry.second.used > 120; });
    checkFrame("rendering the scene");
}

const Pipeline::Lit& Pipeline::select(int64_t id, const View& frame, bool casting) {
    if (!id) {
        device.state.use(lit);
        if (std::exchange(surfacesFrame, frames) != frames)
            illuminate(surfaces, frame, frame.projection * frame.view);
        return surfaces;
    }
    const auto& program = device.shading->bind(id, casting);
    auto& custom = customs[program.generation];
    custom.used = frames;
    auto& inputs = casting ? custom.shadow : custom.color;
    if (!inputs) inputs.emplace(casting ? *program.depth.gl : *program.main.gl, false);
    auto& current = casting ? custom.shadowFrame : custom.colorFrame;
    if (std::exchange(current, frames) != frames)
        illuminate(*inputs, frame, casting ? frame.sun : frame.projection * frame.view);
    return *inputs;
}

void Pipeline::illuminate(const Lit& to, const View& frame, const Matrix& projection) const {
    const auto& env = frame.sky;
    matrix(to.pass.matrix, projection);
    matrix(to.lightMatrix, frame.sun);
    vector(to.eye, frame.camera.eye);
    to.colors.set(env);
    glUniform1f(to.ambient, env.ambient);
    glUniform1f(to.fog, env.fog);
    glUniform2f(to.fogRange, env.fogStart, env.fogEnd);
    glUniform1f(to.shadowBias, env.shadowBias);
    glUniform1i(to.film, exposing);
    glUniform1i(to.shadows, env.shadowSize != 0);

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
    glUniform1i(to.lightCount, frame.count);
    glUniform4fv(to.positions, frame.count, pos.data());
    glUniform4fv(to.powers, frame.count, power.data());
    glUniform4fv(to.directions, frame.count, direction.data());
    glUniform1fv(to.inner, frame.count, cones.data());
}
} // namespace castrel
