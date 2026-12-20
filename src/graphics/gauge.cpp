#include "gl.hpp"
#include <algorithm>
#include <string_view>

namespace castrel {
namespace {
constexpr GLenum timestamp = 0x8E28, elapsed = 0x88BF, counterBits = 0x8864, result = 0x8866,
                 ready = 0x8867, disjoint = 0x8FBB, debugOutput = 0x92E0, debugInOrder = 0x8242;
struct Entries {
    void(APIENTRY* counter)(GLuint, GLenum) = nullptr;
    void(APIENTRY* number)(GLuint, GLenum, uint64_t*) = nullptr;
    void(APIENTRY* query)(GLenum, GLenum, GLint*) = nullptr;
    void(APIENTRY* callback)(void(APIENTRY*)(GLenum, GLenum, GLuint, GLenum, GLsizei, const char*,
                                             const void*),
                             const void*) = nullptr;
};
Entries entries;
template <typename F> void find(F& to, std::initializer_list<const char*> names) {
    to = nullptr;
    for (const char* name : names)
        if (!to) to = reinterpret_cast<F>(SDL_GL_GetProcAddress(name));
}
} // namespace

void Gauge::probe() {
    probed = true;
    reached = None;
#ifndef __EMSCRIPTEN__
    // Another way to test games on drivers that cannot tell.
    const char* want = SDL_getenv("CASTREL_GPU_TIMES");
    const std::string_view limit = want ? want : "parts";
#ifdef __ANDROID__
    const bool known = SDL_GL_ExtensionSupported("GL_EXT_disjoint_timer_query");
#else
    const bool known = true;
#endif
    if (known && limit != "none") {
        find(entries.counter, {"glQueryCounter", "glQueryCounterEXT"});
        find(entries.number, {"glGetQueryObjectui64v", "glGetQueryObjectui64vEXT"});
        find(entries.query, {"glGetQueryiv", "glGetQueryivEXT"});
        if (entries.number && entries.query) {
            GLint bits = 0;
            if (entries.counter && limit != "frames") entries.query(timestamp, counterBits, &bits);
            if (bits > 0)
                reached = Parts;
            else {
                entries.query(elapsed, counterBits, &bits);
                if (bits > 0) reached = Frames;
            }
        }
        while (glGetError() != GL_NO_ERROR) {
        }
    }
    if (SDL_GL_ExtensionSupported("GL_KHR_debug"))
        find(entries.callback, {"glDebugMessageCallback", "glDebugMessageCallbackKHR"});
#endif
}
void APIENTRY Gauge::hear(unsigned, unsigned type, unsigned, unsigned severity, int length,
                          const char* text, const void* self) {
    // Errors and what is slow or not allowed, without notes about buffers.
    if (severity == 0x826B || type == 0x8251 || (severity == 0x9148 && type != 0x824C)) return;
    auto& said = const_cast<Gauge*>(static_cast<const Gauge*>(self))->said;
    std::string message = length < 0 ? std::string(text) : std::string(text, size_t(length));
    while (!message.empty() && uint8_t(message.back()) <= ' ')
        message.pop_back();
    if (message.size() > 300) message.resize(300);
    if (said.size() < 20 && std::ranges::find(said, message) == said.end())
        said.push_back(std::move(message));
}
void Gauge::listen(bool on) {
    if (!entries.callback) return;
    entries.callback(on ? hear : nullptr, this);
    for (const GLenum kind : {debugOutput, debugInOrder})
        on ? glEnable(kind) : glDisable(kind);
    while (glGetError() != GL_NO_ERROR) {
    }
}
void Gauge::start() {
    if (running) return;
    if (!probed) probe();
    running = true;
    since = Clock::now();
    taken = {};
    listen(true);
}
void Gauge::stop() {
    if (!running) return;
    end();
    listen(false);
    running = false;
    for (auto& slot : slots) {
        if (slot.made) glDeleteQueries(GLsizei(most), slot.queries.data());
        slot = {};
    }
    next = oldest = 0;
}
void Gauge::forget() {
    probed = false;
    current = nullptr;
    slots = {};
    next = oldest = 0;
    if (std::exchange(running, false)) start();
}
Gauge::~Gauge() = default;

void Gauge::stamp(Part value) {
    if (!current || reached != Parts) return;
    // The last query marks the end.
    if (current->used + 1 >= most) return;
    entries.counter(current->queries[current->used], timestamp);
    current->parts[current->used++] = value;
}
Gauge::Part Gauge::enter(Part value) {
    const auto before = part;
    if (!running || value == before) return before;
    const auto now = Clock::now();
    taken[before] += std::chrono::duration<double, std::milli>(now - since).count();
    since = now;
    part = value;
    stamp(value);
    return before;
}
std::array<double, Gauge::Count> Gauge::spent() {
    const auto now = Clock::now();
    taken[part] += std::chrono::duration<double, std::milli>(now - since).count();
    since = now;
    return std::exchange(taken, {});
}
void Gauge::begin(uint64_t frame) {
    if (!running || current || reached == None) return;
    auto& slot = slots[next];
    // Without a free place this frame goes unmeasured.
    if (slot.waiting) return;
    if (!slot.made) glGenQueries(GLsizei(most), slot.queries.data());
    slot.made = true;
    slot.used = 0;
    slot.frame = frame;
    current = &slot;
    if (reached == Parts)
        stamp(part);
    else
        glBeginQuery(elapsed, slot.queries[0]);
}
void Gauge::end() {
    if (!current) return;
    if (reached == Parts)
        entries.counter(current->queries[current->used], timestamp);
    else
        glEndQuery(elapsed);
    current->waiting = true;
    current = nullptr;
    next = (next + 1) % slots.size();
}
std::optional<Gauge::Result> Gauge::take() {
    auto& slot = slots[oldest];
    if (!running || !slot.waiting) return std::nullopt;
    GLuint done = 0;
    glGetQueryObjectuiv(slot.queries[reached == Parts ? slot.used : 0], ready, &done);
    if (!done) return std::nullopt;
    slot.waiting = false;
    oldest = (oldest + 1) % slots.size();
    Result answer{slot.frame, 0, {}};
    const auto read = [&](size_t i) {
        uint64_t value = 0;
        entries.number(slot.queries[i], result, &value);
        return value;
    };
    if (reached == Parts) {
        const auto first = read(0);
        auto from = first;
        for (size_t i = 0; i < slot.used; ++i) {
            const auto to = read(i + 1);
            if (to > from) answer.parts[slot.parts[i]] += double(to - from) / 1e6;
            from = std::max(from, to);
        }
        answer.total = double(from - first) / 1e6;
    } else {
        answer.total = double(read(0)) / 1e6;
    }
#ifdef __ANDROID__
    // The clock of the card jumped, for example because it changed its speed.
    GLint jumped = 0;
    glGetIntegerv(disjoint, &jumped);
    if (jumped) return std::nullopt;
#endif
    // Some drivers answer nonsense for the first frames.
    if (!(answer.total >= 0 && answer.total < 10000)) return std::nullopt;
    return answer;
}
} // namespace castrel
