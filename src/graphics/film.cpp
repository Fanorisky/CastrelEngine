#include "film.hpp"
#include "shaders.hpp"

namespace castrel {
Film::Sheet::Sheet(int w, int h, bool& complete) : width(w), height(h) {
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    sampling(GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    complete = complete && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}
Film::Reel::Reel(int w, int h, int count, bool& complete)
    : width(w), height(h), samples(count), light(w, h, complete) {
    if (samples > 1) {
        frame.emplace();
        color.emplace();
        deep.emplace();
        glBindFramebuffer(GL_FRAMEBUFFER, *frame);
        glBindRenderbuffer(GL_RENDERBUFFER, *color);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA16F, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, *color);
        glBindRenderbuffer(GL_RENDERBUFFER, *deep);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, *deep);
    } else {
        glBindTexture(GL_TEXTURE_2D, depth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, w, h, 0, GL_DEPTH_STENCIL,
                     GL_UNSIGNED_INT_24_8, nullptr);
        sampling(GL_NEAREST);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
    }
    complete = complete && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

Film::Film(Device& d)
    : device(d), spread(shader::skyVertex, shader::spreadFragment),
      lens(shader::skyVertex, shader::lensFragment),
      at{spread.uniform("texel"), spread.uniform("range"), spread.uniform("stage"),
         lens.uniform("exposure"), lens.uniform("bloom"), lens.uniform("curve")} {
    spread.use();
    glUniform1i(spread.uniform("source"), 0);
    lens.use();
    glUniform1i(lens.uniform("source"), 0);
    glUniform1i(lens.uniform("glow"), 1);
    device.state.forget();
}

bool Film::open(const Lens& settings) {
    if (!works) return false;
    const int w = device.wide, h = device.high;
    const int samples = device.smooth() ? device.sampling() : 1;
    current = nullptr;
    for (auto& reel : reels)
        if (reel->width == w && reel->height == h && reel->samples == samples) current = reel.get();
    if (!current) {
        // A game can draw worlds of several sizes in one frame. Sizes that are out of use go.
        std::erase_if(reels, [&](const auto& reel) { return clock - reel->used > 60; });
        bool complete = true;
        auto reel = std::make_unique<Reel>(w, h, samples, complete);
        if (!complete && samples > 1) {
            complete = true;
            reel = std::make_unique<Reel>(w, h, 1, complete);
            reel->samples = samples;
        }
        device.state.forget();
        while (glGetError() != GL_NO_ERROR) {}
        if (!complete) {
            SDL_Log("Castrel draws without high dynamic range, which this driver does not have");
            works = false;
            return false;
        }
        current = reels.emplace_back(std::move(reel)).get();
    }
    if (settings.bloom > 0 && current->glow.empty()) {
        bool complete = true;
        for (int i = 0, gw = (w + 1) / 2, gh = (h + 1) / 2; i < 6 && std::min(gw, gh) >= 4;
             ++i, gw = (gw + 1) / 2, gh = (gh + 1) / 2)
            current->glow.emplace_back(gw, gh, complete);
        device.state.forget();
    }
    prepare(settings);
    current->used = ++clock;
    glBindFramebuffer(GL_FRAMEBUFFER, current->frame ? *current->frame : current->light.frame);
    glViewport(0, 0, w, h);
    device.state.toggle(GL_SCISSOR_TEST, false);
    device.state.depthMask(true);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    return true;
}
Film::Dark::Dark()
    : program(shader::skyVertex, shader::occlusionFragment), stage(program.uniform("stage")),
      texel(program.uniform("texel")), amount(program.uniform("amount")),
      space{program.uniform("space"), program.uniform("flatView"), program.uniform("haze")} {
    program.use();
    glUniform1i(program.uniform("depth"), 0);
    glUniform1i(program.uniform("source"), 1);
}
Film::Mirror::Mirror()
    : program(shader::skyVertex, shader::mirrorFragment), reflections(program.uniform("reflections")),
      strength(program.uniform("strength")), view(program.uniform("view")),
      space{program.uniform("space"), program.uniform("flatView"), program.uniform("haze")} {
    program.use();
    GLint unit = 0;
    for (auto name : {"depth", "source", "facing", "shine", "surroundings"})
        glUniform1i(program.uniform(name), unit++);
}
void Film::prepare(const Lens& settings) {
    if (settings.occlusion <= 0 && settings.mirror <= 0) return;
    auto& reel = *current;
    const int w = reel.width, h = reel.height;
    bool complete = true;
    if (!reel.bare) {
        reel.bare.emplace();
        glBindFramebuffer(GL_FRAMEBUFFER, *reel.bare);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, reel.light.color, 0);
        if (reel.frame) {
            // The many samples of the depth meet here.
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, reel.depth);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, w, h, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8,
                         nullptr);
            sampling(GL_NEAREST);
            glBindFramebuffer(GL_FRAMEBUFFER, reel.light.frame);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, reel.depth, 0);
        }
    }
    if (settings.occlusion > 0 && reel.dark.empty())
        for (int i = 0; i < 2; ++i) {
            reel.dark.emplace_back(std::max(1, w / 2), std::max(1, h / 2), complete);
            sampling(GL_NEAREST);
        }
    if (settings.mirror > 0 && !reel.traits) {
        reel.still.emplace(w, h, complete);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        auto& traits = reel.traits.emplace();
        const std::pair<GLuint, GLenum> pictures[] = {{traits.facing, GL_RGB10_A2}, {traits.shine, GL_RGBA8}};
        for (GLenum i = 0; i < 2; ++i) {
            const auto [name, format] = pictures[i];
            glBindTexture(GL_TEXTURE_2D, name);
            glTexImage2D(GL_TEXTURE_2D, 0, GLint(format), w, h, 0, GL_RGBA,
                         i ? GL_UNSIGNED_BYTE : GL_UNSIGNED_INT_2_10_10_10_REV, nullptr);
            sampling(GL_NEAREST);
            glBindFramebuffer(GL_FRAMEBUFFER, reel.frame ? traits.frame : reel.light.frame);
            glFramebufferTexture2D(GL_FRAMEBUFFER, reel.frame ? GL_COLOR_ATTACHMENT0 + i : GL_COLOR_ATTACHMENT1 + i,
                                   GL_TEXTURE_2D, name, 0);
            if (!reel.frame) continue;
            const GLuint many = i ? traits.manyShine : traits.manyFacing;
            glBindRenderbuffer(GL_RENDERBUFFER, many);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, reel.samples, format, w, h);
            glBindFramebuffer(GL_FRAMEBUFFER, *reel.frame);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1 + i, GL_RENDERBUFFER, many);
        }
    }
    device.state.forget();
}
void Film::surfaces(bool on) const {
    constexpr GLenum all[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
    glDrawBuffers(on ? 3 : 1, all);
}
void Film::set(const Space& to, const View& view) const {
    const auto& p = view.projection.v;
    glUniform4f(to.space, p[0], p[5], p[10], p[14]);
    glUniform1i(to.flat, view.camera.orthoHeight > 0);
    glUniform3f(to.haze, view.sky.fog, view.sky.fogStart, view.sky.fogEnd);
}
void Film::shade(const View& view) {
    if (!dark) {
        dark.emplace();
        device.state.forget();
    }
    auto& state = device.state;
    auto& sheets = current->dark;
    state.use(dark->program);
    set(dark->space, view);
    state.texture(0, current->depth);
    glUniform3f(dark->amount, view.sky.lens.occlusion, view.sky.lens.occlusionRadius, 0);
    glUniform2f(dark->texel, 1.f / float(sheets[0].width), 1.f / float(sheets[0].height));
    glViewport(0, 0, sheets[0].width, sheets[0].height);
    for (int stage = 0; stage < 3; ++stage) {
        glBindFramebuffer(GL_FRAMEBUFFER, sheets[size_t(stage % 2)].frame);
        state.texture(1, sheets[size_t((stage + 1) % 2)].color);
        glUniform1i(dark->stage, stage);
        draw();
    }
    glBindFramebuffer(GL_FRAMEBUFFER, current->frame ? *current->frame : *current->bare);
    glViewport(0, 0, current->width, current->height);
    state.texture(1, sheets[0].color);
    glUniform1i(dark->stage, 3);
    state.blend(12);
    draw();
    state.blend(0);
}
void Film::reflect(const View& view, GLuint surroundings) {
    if (!mirror) {
        mirror.emplace();
        device.state.forget();
    }
    auto& state = device.state;
    const int w = current->width, h = current->height;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, current->frame ? *current->frame : *current->bare);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, current->still->frame);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    state.edit(current->still->color);
    glGenerateMipmap(GL_TEXTURE_2D);
    if (current->frame) {
        constexpr GLenum none = GL_NONE, second = GL_COLOR_ATTACHMENT1;
        for (int i = 0; i < 2; ++i) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, *current->frame);
            glReadBuffer(GL_COLOR_ATTACHMENT1 + GLenum(i));
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, current->traits->frame);
            const GLenum outputs[] = {i ? none : GL_COLOR_ATTACHMENT0, i ? second : none};
            glDrawBuffers(2, outputs);
            glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }
        glReadBuffer(GL_COLOR_ATTACHMENT0);
    }
    state.use(mirror->program);
    set(mirror->space, view);
    glUniformMatrix4fv(mirror->view, 1, GL_FALSE, view.view.v.data());
    glUniform1f(mirror->strength, view.sky.lens.mirror);
    glUniform1f(mirror->reflections, surroundings ? view.sky.reflections : 0);
    state.texture(0, current->depth);
    state.texture(1, current->still->color);
    state.texture(2, current->traits->facing);
    state.texture(3, current->traits->shine);
    state.sampler(4, 0);
    if (surroundings) state.cube(4, surroundings);
    glBindFramebuffer(GL_FRAMEBUFFER, current->frame ? *current->frame : *current->bare);
    glViewport(0, 0, w, h);
    state.blend(11);
    draw();
    state.blend(0);
}
void Film::touch(const View& view, GLuint surroundings) {
    const auto& settings = view.sky.lens;
    if (settings.occlusion <= 0 && settings.mirror <= 0) return;
    auto& state = device.state;
    if (settings.mirror > 0) surfaces(false);
    if (current->frame) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, *current->frame);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, current->light.frame);
        glBlitFramebuffer(0, 0, current->width, current->height, 0, 0, current->width, current->height,
                          GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    }
    state.usual();
    state.toggle(GL_DEPTH_TEST, false);
    state.depthMask(false);
    state.blend(0);
    for (GLuint unit = 0; unit < 4; ++unit)
        state.sampler(unit, 0);
    state.bind(corners);
    if (settings.occlusion > 0) shade(view);
    if (settings.mirror > 0) reflect(view, surroundings);
    glBindFramebuffer(GL_FRAMEBUFFER, current->frame ? *current->frame : current->light.frame);
    glViewport(0, 0, current->width, current->height);
    state.toggle(GL_DEPTH_TEST, true);
    checkFrame("shading the corners and mirrors of a scene");
}
void Film::draw() {
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++device.stats.draws;
    ++device.stats.triangles;
}
GLuint Film::glow(const Lens& settings) {
    auto& state = device.state;
    auto& levels = current->glow;
    if (levels.empty()) return device.white();
    state.use(spread);
    glUniform4f(at.range, settings.threshold, settings.exposure, 0, 0);
    const Sheet* from = &current->light;
    for (size_t i = 0; i < levels.size(); ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, levels[i].frame);
        glViewport(0, 0, levels[i].width, levels[i].height);
        state.texture(0, from->color);
        glUniform1i(at.stage, i ? 1 : 0);
        glUniform2f(at.texel, 1.f / float(from->width), 1.f / float(from->height));
        draw();
        from = &levels[i];
    }
    // Each level adds to the next larger one.
    glUniform1i(at.stage, 2);
    state.blend(11);
    for (size_t i = levels.size() - 1; i-- > 0;) {
        glBindFramebuffer(GL_FRAMEBUFFER, levels[i].frame);
        glViewport(0, 0, levels[i].width, levels[i].height);
        state.texture(0, levels[i + 1].color);
        glUniform2f(at.texel, 1.f / float(levels[i + 1].width), 1.f / float(levels[i + 1].height));
        draw();
    }
    state.blend(0);
    return levels[0].color;
}
void Film::develop(const Lens& settings) {
    const Gauge::Scope measured(device.gauge, Gauge::Effects);
    auto& state = device.state;
    if (current->frame) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, *current->frame);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, current->light.frame);
        glBlitFramebuffer(0, 0, current->width, current->height, 0, 0, current->width, current->height,
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    state.toggle(GL_DEPTH_TEST, false);
    state.blend(0);
    state.sampler(0, 0);
    state.sampler(1, 0);
    state.bind(corners);
    const bool shining = settings.bloom > 0;
    const GLuint halo = shining ? glow(settings) : 0;
    device.bindCanvas();
    state.use(lens);
    state.texture(0, current->light.color);
    state.texture(1, halo);
    glUniform1f(at.exposure, settings.exposure);
    glUniform1f(at.bloom, shining ? settings.bloom / float(std::max<size_t>(1, current->glow.size())) : 0);
    glUniform1i(at.curve, settings.curve);
    state.blend(10);
    draw();
    state.blend(0);
    checkFrame("developing the light of a scene");
}
} // namespace castrel
