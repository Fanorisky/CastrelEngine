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
    current->used = ++clock;
    glBindFramebuffer(GL_FRAMEBUFFER, current->frame ? *current->frame : current->light.frame);
    glViewport(0, 0, w, h);
    device.state.toggle(GL_SCISSOR_TEST, false);
    device.state.depthMask(true);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    return true;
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
