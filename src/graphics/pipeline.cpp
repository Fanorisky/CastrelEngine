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
// Behind the images of game shaders.
constexpr GLuint lampUnit = 14, skyUnit = 15, boneUnit = 16;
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
    if (!g.influences.empty()) {
        // A joint is the whole part of a number and its weight the rest.
        std::vector<std::array<float, 4>> packed(g.influences.size());
        for (size_t i = 0; i < packed.size(); ++i)
            for (size_t j = 0; j < 4; ++j)
                packed[i][j] = float(g.influences[i].joints[j]) + std::min(g.influences[i].weights[j], 0.9999f);
        glBindBuffer(GL_ARRAY_BUFFER, influences);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(packed.size() * sizeof(packed[0])), packed.data(), GL_STATIC_DRAW);
        attribute(15, 4, sizeof(packed[0]), 0, false);
        skinned = true;
    }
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
      many(glGetUniformLocation(p.name(), "castrelMany")), skinned(glGetUniformLocation(p.name(), "castrelSkinned")) {
    p.use();
    glUniform1i(glGetUniformLocation(p.name(), "castrelBones"), boneUnit);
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
    const std::pair<GLint&, const char*> extras[] = {
        {cascades, "cascades"},          {cascadeMatrix, "cascadeMatrix[0]"}, {cascadeBias, "cascadeBias"},
        {lampShadow, "lampShadow[0]"},   {lampGrid, "lampGrid"},              {reflections, "reflections"},
        {lampCount, "lampCount"},        {lampView, "lampView"},              {lampDepth, "lampDepth"},
    };
    for (auto [input, name] : extras)
        input = location(p, name, false);
    glUniform1i(location(p, "lampMap", false), lampUnit);
    glUniform1i(location(p, "surroundings", false), skyUnit);
    for (const auto& [name, binding] : {std::pair{"CastrelLamps", 0u}, std::pair{"CastrelCells", 1u}})
        if (const auto index = glGetUniformBlockIndex(p.name(), name); index != GL_INVALID_INDEX)
            glUniformBlockBinding(p.name(), index, binding);
    GLint unit = 1;
    for (auto name : {"shadowMap", "surfaceMap", "normalMap", "emissiveMap", "occlusionMap"})
        glUniform1i(location(p, name, complete), unit++);
}

Pipeline::Pipeline(Device& d)
    : device(d), clouds(d), lit(shader::vertex, shader::fragment), depth(shader::vertex, shader::depth),
      sky(shader::skyVertex, shader::skyFragment), surfaces(lit, true), shadowPass(depth, true),
      background(sky, true), view(sky.uniform("view")), slope(sky.uniform("slope")),
      usePanorama(sky.uniform("usePanorama")), skyFilm(sky.uniform("film")),
      ranged_(sky.uniform("ranged")) {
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
    // WebGL's synchronous error query can wait for all queued draws. Keep it
    // for asset uploads, initialization and debug builds.
#if defined(__EMSCRIPTEN__) && defined(NDEBUG)
    if (!frames || !data.fromBuilder)
#endif
        checkGL("uploading a mesh");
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

void Pipeline::open(DepthMap& to, int width, int height) {
    glBindFramebuffer(GL_FRAMEBUFFER, to.frame);
    if (width != to.width || height != to.height) {
        device.state.edit(to.map);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT,
                     GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, to.map, 0);
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
        const GLenum none = GL_NONE;
        glDrawBuffers(1, &none);
#else
        glDrawBuffer(GL_NONE);
#endif
        glReadBuffer(GL_NONE);
        checkTarget("shadow map");
        to.width = width;
        to.height = height;
    }
    device.state.toggle(GL_SCISSOR_TEST, false);
    glClear(GL_DEPTH_BUFFER_BIT);
}
void Pipeline::castShadows(const View& frame) {
    const Gauge::Scope measured(device.gauge, Gauge::Shadows);
    auto& state = device.state;
    const auto pass = [&](const Matrix& way, uint32_t bit) {
        if (std::ranges::none_of(frame.draws, [&](const Draw& d) { return d.shadow & bit; })) return;
        const Cast cast{way, bit};
        state.use(depth);
        matrix(shadowPass.matrix, way);
        batches(frame, &cast);
    };
    if (const int size = frame.sky.shadowSize) {
        // Up to four squares in one picture.
        const int columns = frame.sky.cascades > 1 ? 2 : 1, rows = frame.sky.cascades > 2 ? 2 : 1;
        open(sunMap, size * columns, size * rows);
        for (int i = 0; i < frame.sky.cascades; ++i) {
            glViewport(size * (i & 1), size * (i >> 1), size, size);
            pass(frame.suns[size_t(i)], 1u << i);
        }
    }
    if (!rich) return;
    const int count = int(frame.tiles.size()), size = count ? frame.sky.lampSize : 1;
    const int rows = std::max(1, (count + lampTilesPerRow - 1) / lampTilesPerRow);
    if (!count && lampMap.width) return;
    open(lampMap, size * lampTilesPerRow, size * rows);
    for (int i = 0; i < count; ++i) {
        glViewport(size * (i % lampTilesPerRow), size * (i / lampTilesPerRow), size, size);
        pass(frame.tiles[size_t(i)], 1u << (i + maxCascades));
    }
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

// A light as four rows of the shader.
static std::array<float, 16> pack(const Light& light, const std::pair<int, float>& shade) {
    std::array<float, 16> row{light.position.x, light.position.y, light.position.z, light.radius,
                              light.color.x, light.color.y, light.color.z, light.power};
    row[11] = -1;
    if (light.panel()) {
        std::copy_n(&light.right.x, 3, &row[8]);
        std::copy_n(&light.up.x, 3, &row[12]);
        row[15] = 1;
        return row;
    }
    if (light.outer >= 0) {
        const auto d = light.direction.unit();
        std::copy_n(&d.x, 3, &row[8]);
        row[11] = std::max(0.f, std::cos(light.outer));
        row[12] = std::max(row[11] + 1e-6f, std::cos(light.inner));
    }
    row[13] = float(shade.first);
    row[14] = shade.second;
    return row;
}
void Pipeline::sort(const View& frame) {
    close.clear();
    more.clear();
    for (size_t i = 0; i < frame.lights.size(); ++i)
        (frame.lights[i].panel() || close.size() == 16 ? more : close).push_back(i);
}
// Notes which of the other lights reach each tile of the picture and each depth.
void Pipeline::share(const View& frame) {
    constexpr size_t tiles = 16, depths = 64, most = 240;
    if (!lamps) {
        lamps = Lamps{};
        glBindBuffer(GL_UNIFORM_BUFFER, lamps->data);
        glBufferData(GL_UNIFORM_BUFFER, most * 64, nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, lamps->cells);
        glBufferData(GL_UNIFORM_BUFFER, (tiles * tiles + depths) * 32, nullptr, GL_DYNAMIC_DRAW);
    }
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, lamps->data);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, lamps->cells);
    if (more.empty()) return;
    std::vector<std::array<float, 16>> rows;
    std::vector<std::array<uint32_t, 8>> cells(tiles * tiles + depths);
    struct Reach {
        std::array<float, 6> range;
        bool whole;
    };
    std::vector<Reach> reaches;
    float low = 1e30f, high = -1e30f;
    for (const auto index : more) {
        const auto& light = frame.lights[index];
        rows.push_back(pack(light, frame.lamps[index]));
        Reach reach{{1e30f, -1e30f, 1e30f, -1e30f, 1e30f, -1e30f}, false};
        const auto middle = frame.view.point(light.position);
        const auto& p = frame.projection.v;
        for (int corner = 0; corner < 8; ++corner) {
            const float r = light.radius;
            const Vec3 at = middle + Vec3{corner & 1 ? r : -r, corner & 2 ? r : -r, corner & 4 ? r : -r};
            const float w = p[3] * at.x + p[7] * at.y + p[11] * at.z + p[15];
            const auto place = frame.projection.point(at);
            reach.whole = reach.whole || w < 1e-3f;
            const std::array<float, 3> spots{place.x / w, place.y / w, place.z};
            for (size_t i = 0; i < 3; ++i) {
                reach.range[i * 2] = std::min(reach.range[i * 2], spots[i]);
                reach.range[i * 2 + 1] = std::max(reach.range[i * 2 + 1], spots[i]);
            }
        }
        low = std::min(low, reach.range[4]);
        high = std::max(high, reach.range[5]);
        reaches.push_back(reach);
    }
    // A little more on both sides, against rounding.
    const float gap = (high - low) * 1e-3f + 1e-3f;
    lampStart = low - gap;
    lampSteps = float(depths) / (high - low + 2 * gap);
    const auto slot = [](float value, size_t count) { return size_t(std::clamp(value, 0.f, float(count - 1))); };
    for (size_t i = 0; i < more.size(); ++i) {
        const auto& [range, whole] = reaches[i];
        const uint32_t bit = 1u << (i % 32);
        for (size_t d = slot((range[4] - lampStart) * lampSteps - 0.01f, depths); d <= slot((range[5] - lampStart) * lampSteps + 0.01f, depths); ++d)
            cells[tiles * tiles + d][i / 32] |= bit;
        const auto tile = [&](size_t side, float shift) {
            return whole ? (shift < 0 ? size_t(0) : tiles - 1) : slot((range[side] * 0.5f + 0.5f) * float(tiles) + shift, tiles);
        };
        for (size_t y = tile(2, -0.01f); y <= tile(3, 0.01f); ++y)
            for (size_t x = tile(0, -0.01f); x <= tile(1, 0.01f); ++x)
                cells[y * tiles + x][i / 32] |= bit;
    }
    glBindBuffer(GL_UNIFORM_BUFFER, lamps->data);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, GLsizeiptr(rows.size() * 64), rows.data());
    glBindBuffer(GL_UNIFORM_BUFFER, lamps->cells);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, GLsizeiptr(cells.size() * 32), cells.data());
}

// Puts the joints of all skins into a picture that the vertices read.
void Pipeline::carry(const View& frame) {
    if (frame.bones.empty()) return;
    auto& state = device.state;
    if (!bones) {
        bones = Bones{};
        state.texture(boneUnit, bones->map);
        state.select(boneUnit);
        sampling(GL_NEAREST);
    }
    constexpr int across = 512;
    const int rows = int((frame.bones.size() + across - 1) / across);
    state.texture(boneUnit, bones->map);
    state.sampler(boneUnit, 0);
    state.select(boneUnit);
    if (rows > bones->rows) {
        bones->rows = rows + rows / 2;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, across * 3, bones->rows, 0, GL_RGBA, GL_FLOAT, nullptr);
    }
    const int whole = int(frame.bones.size() / across), rest = int(frame.bones.size() % across);
    if (whole) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, across * 3, whole, GL_RGBA, GL_FLOAT, frame.bones.data());
    if (rest)
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, whole, rest * 3, 1, GL_RGBA, GL_FLOAT, frame.bones.data() + whole * across);
}

void Pipeline::batches(const View& frame, const Cast* casting) {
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
    std::array<int, 8> switches;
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
            between(frame);
            glBindBuffer(GL_ARRAY_BUFFER, instances);
            shader = -1;
        }
        staging.clear();
        ownStaging.clear();
        do {
            const auto& draw = frame.draws[i++];
            if (!(casting ? casting->bits ? (draw.shadow & casting->bits) != 0
                                          : draw.visible && draw.maps.alphaMode != Blend
                          : draw.visible))
                continue;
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
        set(7, pass->skinned, mesh.skinned);
        if (shader && first.maps.base) device.whole(first.maps.base);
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
    if (!outlined) between(frame);
    if (!casting) state.usual();
    if (!casting && !plain) {
        clouds.draw(frame, exposing);
        draw(frame.marks, frame, false);
    }
    state.depthMask(true);
}

// The maps that all surfaces share.
void Pipeline::maps(const View& frame) {
    auto& state = device.state;
    state.sampler(1, 0);
    state.texture(1, frame.sky.shadowSize ? GLuint(sunMap.map) : 0);
    if (!rich) return;
    state.sampler(lampUnit, 0);
    state.texture(lampUnit, lampMap.map);
    state.sampler(skyUnit, 0);
    state.cube(skyUnit, around);
}
// Runs after the solid objects and before the transparent ones.
void Pipeline::between(const View& frame) {
    if (exposing) {
        film->touch(frame, around);
        maps(frame);
    }
    ask(frame);
    draw(frame.lines, frame, true);
}
void Pipeline::outline(const View& frame) {
    if (frame.contours.empty() ||
        std::ranges::none_of(frame.draws, [](const Draw& d) { return d.contour >= 0 && d.visible; }))
        return;
    auto& state = device.state;
    if (!contours) contours.emplace(device);
    contours->open();
    const auto camera = frame.projection * frame.view;
    if (std::ranges::any_of(frame.contours, [](const Contour& c) { return !c.onTop; })) {
        const Cast solid{camera, 0};
        state.use(depth);
        matrix(shadowPass.matrix, camera);
        batches(frame, &solid);
    }
    state.use(contours->shape);
    matrix(contours->matrix, camera);
    glBindBuffer(GL_ARRAY_BUFFER, instances);
    state.toggle(GL_DEPTH_TEST, true);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -8);
    float widest = 0;
    for (const auto& item : frame.draws) {
        if (item.contour < 0 || !item.visible || item.many) continue;
        const auto& line = frame.contours[size_t(item.contour)];
        const float width = line.width * device.density();
        widest = std::max(widest, width);
        state.apply(line.onTop ? Always : Usual, 0, false, true, 0, 0, 0);
        state.bind(item.mesh->gpu->layout);
        glBufferData(GL_ARRAY_BUFFER, sizeof(Instance), &item.instance, GL_STREAM_DRAW);
        glUniform1i(contours->textured, item.maps.base != 0);
        glUniform1i(contours->alphaMode, item.maps.alphaMode);
        glUniform1i(contours->skinned, item.mesh->gpu->skinned);
        state.sampler(0, samplers[item.maps.nearest]);
        state.texture(0, item.maps.base ? device.texture(item.maps.base) : device.white());
        glUniform4f(contours->mark, line.color.x, line.color.y, line.color.z, std::min(width, 255.f) / 256.f);
        glDrawElementsInstanced(GL_TRIANGLES, item.mesh->gpu->count, GL_UNSIGNED_INT, nullptr, 1);
        ++device.stats.draws;
        device.stats.triangles += size_t(item.mesh->gpu->count / 3);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    state.usual();
    contours->draw(widest);
}

void Pipeline::render(const View& frame) {
    const Gauge::Scope measured(device.gauge, Gauge::World);
    device.flush();
    ++frames;
    auto& state = device.state;
    state.toggle(GL_DEPTH_TEST, true);
    state.depthMask(true);
    state.blend(0);
    state.toggle(GL_CULL_FACE, false);
    const auto& env = frame.sky;
    const bool colorful = frame.pass == castrel::Pass::Color;
    filter(env.filtering);
    if (!frame.panorama) {
        if (panorama) panorama.reset(), state.forget();
    } else if (!panorama || panorama->light != frame.panorama) {
        panorama.reset();
        state.forget();
        panorama.emplace(frame.panorama);
        state.edit(panorama->image);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, frame.panoramaWidth, frame.panoramaHeight, 0, GL_RGB,
                     GL_HALF_FLOAT, frame.panorama->data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        sampling(GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        checkGL("uploading a panorama");
    }
    const GLuint picture = panorama ? GLuint(panorama->image) : env.panorama ? device.whole(env.panorama) : 0;
    around = 0;
    if (colorful && env.reflections > 0) {
        if (!surroundings) surroundings.emplace(device);
        around = surroundings->show(env, picture, panorama ? panorama->light.get() : nullptr);
    }
    sort(frame);
    rich = colorful && (!more.empty() || around || env.cascades > 1 || env.lens.mirror > 0 || !frame.tiles.empty());
    if (rich) share(frame);
    carry(frame);
    castShadows(frame);

    exposing = 0;
    if (colorful && (env.lens.hdr || env.lens.occlusion > 0 || env.lens.mirror > 0)) {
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
        glUniform1i(ranged_, panorama && exposing);
        state.texture(0, exposing || !env.panorama ? picture : device.whole(env.panorama));
        state.bind(fullscreen);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++device.stats.draws;
        ++device.stats.triangles;
        state.toggle(GL_DEPTH_TEST, true);
    }
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    // Without this, the edges of the blurred sides show.
    if (around) glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
#endif
    if (exposing && env.lens.mirror > 0) film->surfaces(true);
    maps(frame);
    batches(frame, nullptr);
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    if (around) glDisable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
#endif
    if (exposing) film->develop(env.lens);
    if (colorful) outline(frame);
    std::erase_if(customs, [&](const auto& entry) { return frames - entry.second.used > 120; });
    checkFrame("rendering the scene");
}

const Pipeline::Lit& Pipeline::select(int64_t id, const View& frame, const Cast* casting) {
    const auto camera = frame.projection * frame.view;
    if (!id) {
        if (rich && !richSurfaces) {
            richProgram.emplace(shader::vertex, shader::rich(shader::fragment).c_str());
            richSurfaces.emplace(*richProgram, false);
            device.state.forget();
            maps(frame);
            glBindBuffer(GL_ARRAY_BUFFER, instances);
        }
        device.state.use(rich ? *richProgram : lit);
        const auto& inputs = rich ? *richSurfaces : surfaces;
        if (std::exchange(rich ? richFrame : surfacesFrame, frames) != frames) illuminate(inputs, frame, camera);
        return inputs;
    }
    using Stage = Shading::Stage;
    const auto& program = device.shading->bind(id, casting ? Stage::Depth : rich ? Stage::Rich : Stage::Main);
    auto& custom = customs[program.generation];
    custom.used = frames;
    auto& inputs = casting ? custom.shadow : rich ? custom.rich : custom.color;
    if (!inputs) inputs.emplace(casting ? *program.depth.gl : rich ? *program.rich.gl : *program.main.gl, false);
    auto& current = casting ? custom.shadowFrame : rich ? custom.richFrame : custom.colorFrame;
    if (std::exchange(current, frames) != frames)
        illuminate(*inputs, frame, camera);
    if (casting) matrix(inputs->pass.matrix, casting->matrix);
    return *inputs;
}

void Pipeline::illuminate(const Lit& to, const View& frame, const Matrix& projection) const {
    const auto& env = frame.sky;
    matrix(to.pass.matrix, projection);
    matrix(to.lightMatrix, frame.suns[0]);
    if (to.cascades >= 0) {
        glUniform1i(to.cascades, env.cascades);
        glUniformMatrix4fv(to.cascadeMatrix, env.cascades, GL_FALSE, frame.suns[0].v.data());
        glUniform4fv(to.cascadeBias, 1, frame.sunBias.data());
    }
    if (to.lampShadow >= 0) {
        std::array<GLfloat, 32> shades{};
        for (size_t i = 0; i < close.size(); ++i) {
            shades[i * 2] = float(frame.lamps[close[i]].first);
            shades[i * 2 + 1] = frame.lamps[close[i]].second;
        }
        glUniform2fv(to.lampShadow, std::max(1, int(close.size())), shades.data());
        glUniform2f(to.lampGrid, float(std::max(1, lampMap.height * lampTilesPerRow / std::max(1, lampMap.width))),
                    1.f / float(env.lampSize));
    }
    if (to.lampCount >= 0) {
        glUniform1i(to.lampCount, int(more.size()));
        glUniform2f(to.lampDepth, lampStart, lampSteps);
        matrix(to.lampView, projection);
    }
    glUniform1f(to.reflections, around ? env.reflections : 0);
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
    for (size_t i = 0; i < close.size(); ++i) {
        const auto lamp = pack(frame.lights[close[i]], frame.lamps[close[i]]);
        std::copy_n(&lamp[0], 4, &pos[i * 4]);
        std::copy_n(&lamp[4], 4, &power[i * 4]);
        std::copy_n(&lamp[8], 4, &direction[i * 4]);
        cones[i] = lamp[12];
    }
    const int count = int(close.size());
    glUniform1i(to.lightCount, count);
    glUniform4fv(to.positions, count, pos.data());
    glUniform4fv(to.powers, count, power.data());
    glUniform4fv(to.directions, count, direction.data());
    glUniform1fv(to.inner, count, cones.data());
}
} // namespace castrel
