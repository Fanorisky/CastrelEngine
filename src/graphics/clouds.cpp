#include "clouds.hpp"
#include "scene.hpp"
#include "shaders.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace castrel {
void Cloud::emit(std::span<const double> items, double time) {
    if (items.size() % stride) throw std::runtime_error("invalid particles");
    // Single precision counts seconds well for a while. Then everything starts at a later point.
    if (time - epoch > 600) {
        for (auto& s : sparks)
            s.birth -= float(time - epoch);
        epoch = time;
        changed = used;
        changedFrom = 0;
    }
    for (size_t i = 0; i < items.size(); i += stride) {
        const auto* p = &items[i];
        for (size_t j = 0; j < stride; ++j)
            if (!(std::abs(p[j]) <= 1e7)) throw std::runtime_error("invalid particle");
        if (!(p[6] > 0)) throw std::runtime_error("a particle needs a lifetime");
        const auto f = [&](size_t j) { return float(p[j]); };
        if (!changed) changedFrom = next;
        sparks[next] = {{f(0), f(1), f(2)}, float(time - epoch), {f(3), f(4), f(5)}, f(6), f(7), f(8), f(9), f(10)};
        next = (next + 1) % sparks.size();
        used = std::min(used + 1, sparks.size());
        changed = std::min(changed + 1, sparks.size());
        last = std::max(last, time + p[6]);
    }
}
size_t Cloud::alive(double time) const {
    const float now = float(time - epoch);
    return size_t(std::count_if(sparks.begin(), sparks.begin() + ptrdiff_t(used), [&](const Spark& s) {
        return now >= s.birth && now - s.birth < s.life;
    }));
}

void CloudDraw::at(const Cloud::Spark& s, float age, Vec3& position, Vec3& velocity) const {
    if (drag > 1e-4f) {
        const float rest = std::exp(-drag * age), gone = (1 - rest) / drag;
        const Vec3 most = gravity * (1 / drag);
        position = s.origin + (s.velocity - most) * gone + most * age;
        velocity = (s.velocity - most) * rest + most;
    } else {
        position = s.origin + s.velocity * age + gravity * (0.5f * age * age);
        velocity = s.velocity + gravity * age;
    }
}
float CloudDraw::sizeAt(float t) const {
    float result = sizes[0][1];
    for (int i = 1; i < sizeCount; ++i) {
        const auto &a = sizes[size_t(i - 1)], &b = sizes[size_t(i)];
        const float k = std::clamp((t - a[0]) / std::max(b[0] - a[0], 1e-5f), 0.f, 1.f);
        result += (b[1] - result) * k;
    }
    return result;
}
std::array<float, 4> CloudDraw::colorAt(float t) const {
    auto result = colors[0];
    for (int i = 1; i < colorCount; ++i) {
        const float from = places[size_t(i - 1)], to = places[size_t(i)];
        const float k = std::clamp((t - from) / std::max(to - from, 1e-5f), 0.f, 1.f);
        for (size_t c = 0; c < 4; ++c)
            result[c] += (colors[size_t(i)][c] - result[c]) * k;
    }
    return result;
}

Clouds::Common::Common(const Program& p)
    : matrix(p.uniform("viewProjection")), eye(p.uniform("eye")), horizon(p.uniform("horizon")),
      fog(p.uniform("fog")), fogRange(p.uniform("fogRange")), film(p.uniform("film")) {}
void Clouds::Common::set(const View& frame, int exposing) const {
    const auto m = frame.projection * frame.view;
    glUniformMatrix4fv(matrix, 1, GL_FALSE, m.v.data());
    glUniform3f(eye, frame.camera.eye.x, frame.camera.eye.y, frame.camera.eye.z);
    glUniform3f(horizon, frame.sky.horizon.x, frame.sky.horizon.y, frame.sky.horizon.z);
    glUniform1f(fog, frame.sky.fog);
    glUniform2f(fogRange, frame.sky.fogStart, frame.sky.fogEnd);
    glUniform1i(film, exposing);
}
Clouds::Swarm::Swarm()
    : program(shader::cloudVertex, shader::cloudFragment), common(program),
      place(program.uniform("place")), right(program.uniform("right")), up(program.uniform("up")),
      time(program.uniform("time")), gravity(program.uniform("gravity")), drag(program.uniform("drag")),
      size(program.uniform("size")), brightness(program.uniform("brightness")),
      stretch(program.uniform("stretch")), grid(program.uniform("grid")), speed(program.uniform("speed")),
      sizes(program.uniform("sizes")), places(program.uniform("places")), colors(program.uniform("colors")),
      counts(program.uniform("counts")), textured(program.uniform("textured")) {
    program.use();
    glUniform1i(program.uniform("image"), 0);
}
Clouds::Ribbon::Ribbon() : program(shader::ribbonVertex, shader::ribbonFragment), common(program) {
    glBindVertexArray(layout);
    glBindBuffer(GL_ARRAY_BUFFER, data);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(RibbonVertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(RibbonVertex),
                          reinterpret_cast<void*>(offsetof(RibbonVertex, color)));
}
void Clouds::ready(bool additive) {
    auto& state = device.state;
    state.usual();
    state.blend(additive ? 2 : 1);
    state.toggle(GL_DEPTH_TEST, true);
    state.depthMask(false);
}
void Clouds::draw(const View& frame, int exposing) {
    auto& state = device.state;
    for (size_t additive = 0; additive < 2; ++additive) {
        const auto& vertices = frame.ribbons[additive];
        if (vertices.empty()) continue;
        if (!ribbon) {
            ribbon.emplace();
            state.forget();
        }
        state.use(ribbon->program);
        ribbon->common.set(frame, exposing);
        state.bind(ribbon->layout);
        glBindBuffer(GL_ARRAY_BUFFER, ribbon->data);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(vertices.size() * sizeof(RibbonVertex)), vertices.data(),
                     GL_STREAM_DRAW);
        ready(additive != 0);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(vertices.size()));
        ++device.stats.draws;
        device.stats.triangles += vertices.size() / 3;
    }
    for (const auto& item : frame.clouds) {
        const auto& cloud = *item.cloud;
        if (!cloud.used) continue;
        constexpr auto bytes = sizeof(Cloud::Spark);
        if (!cloud.gpu) {
            auto& store = cloud.gpu.emplace();
            glBindVertexArray(store.layout);
            glBindBuffer(GL_ARRAY_BUFFER, store.data);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(cloud.sparks.size() * bytes), nullptr, GL_DYNAMIC_DRAW);
            for (GLuint i = 0; i < 3; ++i) {
                glEnableVertexAttribArray(i);
                glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, GLsizei(bytes),
                                      reinterpret_cast<void*>(size_t(i) * 16));
                glVertexAttribDivisor(i, 1);
            }
            state.forget();
            cloud.changedFrom = 0;
            cloud.changed = cloud.used;
        }
        if (cloud.changed) {
            glBindBuffer(GL_ARRAY_BUFFER, cloud.gpu->data);
            const size_t first = std::min(cloud.changed, cloud.sparks.size() - cloud.changedFrom);
            const auto send = [&](size_t from, size_t count) {
                if (count)
                    glBufferSubData(GL_ARRAY_BUFFER, GLintptr(from * bytes), GLsizeiptr(count * bytes),
                                    &cloud.sparks[from]);
            };
            send(cloud.changedFrom, first);
            send(0, cloud.changed - first);
            cloud.changed = 0;
        }
        if (!swarm) {
            swarm.emplace();
            state.forget();
        }
        auto& s = *swarm;
        state.use(s.program);
        s.common.set(frame, exposing);
        const auto& v = frame.view.v;
        glUniformMatrix4fv(s.place, 1, GL_FALSE, item.place.v.data());
        glUniform3f(s.right, v[0], v[4], v[8]);
        glUniform3f(s.up, v[1], v[5], v[9]);
        glUniform1f(s.time, float(item.time - cloud.epoch));
        glUniform3f(s.gravity, item.gravity.x, item.gravity.y, item.gravity.z);
        glUniform1f(s.drag, item.drag);
        glUniform1f(s.size, item.size * item.place.radiusScale());
        glUniform1f(s.brightness, item.brightness);
        glUniform1f(s.stretch, item.stretch);
        glUniform3i(s.grid, item.columns, item.rows, item.frames);
        glUniform1f(s.speed, item.speed);
        glUniform2fv(s.sizes, CloudDraw::stops, item.sizes[0].data());
        glUniform1fv(s.places, CloudDraw::stops, item.places.data());
        glUniform4fv(s.colors, CloudDraw::stops, item.colors[0].data());
        glUniform2i(s.counts, item.sizeCount, item.colorCount);
        glUniform1i(s.textured, item.image != 0);
        state.sampler(0, 0);
        state.texture(0, item.image ? device.texture(item.image) : device.white());
        state.bind(cloud.gpu->layout);
        ready(item.additive);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(cloud.used));
        ++device.stats.draws;
        device.stats.triangles += cloud.used * 2;
    }
}
} // namespace castrel
