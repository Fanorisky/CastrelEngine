#include "embed.hpp"
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <thread>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <android/sharedmem.h>
#endif
#endif

namespace rook::embed {
namespace {
using Clock = std::chrono::steady_clock;
constexpr const char* variable = "CASTREL_EMBED";
constexpr uint32_t magic = 0x43454d32;
constexpr size_t mostPixels = size_t(5120) * 2880, frameBytes = mostPixels * 4, page = 65536;
constexpr uint32_t queueBytes = 65536;
constexpr int cursorSide = 256;

void environment(const char* value) {
#ifdef _WIN32
    _putenv_s(variable, value ? value : "");
#else
    if (value)
        ::setenv(variable, value, 1);
    else
        ::unsetenv(variable);
#endif
}
#ifndef _WIN32
#if defined(__ANDROID__)
// Shared memory has no name there. A game inherits the open file and finds its number in the id.
int offered = -1;
void offer(int file) {
    if (offered >= 0) ::fcntl(offered, F_SETFD, FD_CLOEXEC);
    offered = file;
    if (file >= 0) ::fcntl(file, F_SETFD, 0);
}
int openShared(const char* path, int, mode_t) {
    return std::atoi(std::string_view(path).substr(std::string_view(path).rfind('-') + 1).data());
}
void forgetShared(const char*) {}
#elif defined(__EMSCRIPTEN__)
// Programs cannot start others there.
int openShared(const char*, int, mode_t) {
    errno = ENOSYS;
    return -1;
}
void forgetShared(const char*) {}
#else
int openShared(const char* path, int flags, mode_t mode) { return ::shm_open(path, flags, mode); }
void forgetShared(const char* path) { ::shm_unlink(path); }
#endif
#endif
uint32_t self() {
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return uint32_t(::getpid());
#endif
}
bool lives(uint32_t id) {
#ifdef _WIN32
    const auto process = OpenProcess(SYNCHRONIZE, FALSE, id);
    if (!process) return false;
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
#else
    return ::kill(pid_t(id), 0) == 0 || errno == EPERM;
#endif
}
} // namespace

struct Shared {
    uint32_t version, host;
    std::atomic<uint32_t> attached;
    // Settings of the host.
    std::atomic<uint64_t> size;
    std::atomic<uint32_t> scale, refresh, held, steps, muted, tick, left;
    // What the game says about itself.
    std::atomic<uint64_t> canvas, frames;
    std::atomic<uint32_t> visible, relative, pictures;
    std::atomic<uint32_t> titled, shaped;
    char title[256], shape[32];
    struct {
        int32_t width, height, x, y;
    } cursor;
    // Frames that the game has written and the host has taken, and the pictures of the host for
    // each frame, or 0 if the game has its own speed.
    std::atomic<uint32_t> written, taken, pace;
    struct {
        int32_t width, height;
        uint32_t tick, number, steps;
    } frame[slots];
    // The host asks for the times. An odd number of `told` means that they are being written.
    std::atomic<uint32_t> watched, recordings, told;
    uint32_t timed;
    float times[Timings::capacity];
    char timeNames[Timings::room];
    std::atomic<uint32_t> head, tail;
    uint8_t queue[queueBytes];
    uint8_t cursorPixels[cursorSide * cursorSide * 4];
    // Keep the original fields and pixel offsets for games built with earlier SDKs.
    std::atomic<uint32_t> preview;
    SDL_Point display[slots];
    std::atomic<uint32_t> textures;
    uint32_t texture[slots];
};
static_assert(std::atomic<uint32_t>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free);

namespace {
constexpr size_t headBytes = (sizeof(Shared) + page - 1) / page * page;
static_assert(headBytes == (offsetof(Shared, preview) + page - 1) / page * page);
constexpr size_t totalBytes = headBytes + frameBytes * slots;
void copyText(char* to, size_t room, std::string_view text) {
    auto length = std::min(text.size(), room - 1);
    while (length && length < text.size() && (uint8_t(text[length]) & 0xc0) == 0x80)
        --length;
    std::memcpy(to, text.data(), length);
    to[length] = 0;
}
} // namespace

Memory::Memory() : bytes(totalBytes), owner(true) {
    static std::atomic<uint32_t> next = 0;
    name = "castrel-" + std::to_string(self()) + "-" + std::to_string(++next);
#ifdef _WIN32
    mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE | SEC_RESERVE, DWORD(uint64_t(bytes) >> 32),
                                 DWORD(bytes), name.c_str());
    if (!mapping || GetLastError() == ERROR_ALREADY_EXISTS) throw std::runtime_error("cannot share memory with a game");
    data = static_cast<Shared*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, bytes));
    if (!data || !VirtualAlloc(data, headBytes, MEM_COMMIT, PAGE_READWRITE)) {
        if (data) UnmapViewOfFile(data);
        CloseHandle(mapping);
        throw std::runtime_error("cannot share memory with a game");
    }
#else
#ifdef __ANDROID__
    file = ASharedMemory_create(name.c_str(), bytes);
    if (file >= 0) offer(file);
    name += "-" + std::to_string(file);
    const auto path = "/" + name;
#else
    const auto path = "/" + name;
    file = openShared(path.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
#endif
    if (file < 0) throw std::runtime_error(std::string("cannot share memory with a game: ") + std::strerror(errno));
    void* at = MAP_FAILED;
#ifndef __ANDROID__
    if (::ftruncate(file, off_t(bytes)) == 0
#ifndef __APPLE__
        && ::posix_fallocate(file, 0, off_t(headBytes)) == 0
#endif
    )
#endif
        at = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
    if (at == MAP_FAILED) {
        ::close(file);
        forgetShared(path.c_str());
        throw std::runtime_error("cannot share memory with a game");
    }
    data = static_cast<Shared*>(at);
#endif
    data->version = magic;
    data->host = self();
    data->scale = std::bit_cast<uint32_t>(1.f);
    data->refresh = std::bit_cast<uint32_t>(60.f);
    data->visible = 1;
}
Memory::Memory(std::string id) : bytes(totalBytes), name(std::move(id)) {
#ifdef _WIN32
    mapping = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, name.c_str());
    if (!mapping) throw std::runtime_error("the program around this game has closed");
    data = static_cast<Shared*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, bytes));
    if (!data) CloseHandle(mapping);
#else
    const int opened = openShared(("/" + name).c_str(), O_RDWR, 0);
    if (opened < 0) throw std::runtime_error("the program around this game has closed");
    void* at = MAP_FAILED;
#ifdef __ANDROID__
    if (ASharedMemory_getSize(opened) == bytes)
#else
    struct stat info {};
    if (::fstat(opened, &info) == 0 && size_t(info.st_size) == bytes)
#endif
        at = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, opened, 0);
    ::close(opened);
    if (at != MAP_FAILED) data = static_cast<Shared*>(at);
#endif
    if (!data || data->version != magic) {
        if (data) {
#ifdef _WIN32
            UnmapViewOfFile(data);
            CloseHandle(mapping);
#else
            ::munmap(data, bytes);
#endif
        }
        throw std::runtime_error("this game needs the same version of Castrel as the program around it");
    }
}
Memory::~Memory() {
    if (owner) forget();
#ifdef _WIN32
    UnmapViewOfFile(data);
    CloseHandle(mapping);
#else
    ::munmap(data, bytes);
    if (file >= 0) ::close(file);
#endif
}
void Memory::forget() {
#ifndef _WIN32
    if (!name.empty()) forgetShared(("/" + name).c_str());
#endif
    name.clear();
}
uint8_t* Memory::pixels(uint32_t slot) const {
    return reinterpret_cast<uint8_t*>(data) + headBytes + frameBytes * slot;
}
bool Memory::reserve(size_t size) {
    if (size > frameBytes) return false;
#ifdef _WIN32
    for (uint32_t i = 0; i < slots; ++i)
        if (!VirtualAlloc(pixels(i), size, MEM_COMMIT, PAGE_READWRITE)) return false;
#elif !defined(__APPLE__) && !defined(__ANDROID__)
    // Without the room, a write would end the program.
    for (size_t i = 0; i < slots; ++i)
        if (::posix_fallocate(file, off_t(headBytes + frameBytes * i), off_t(size))) return false;
#endif
    return true;
}

std::unique_ptr<Guest> Guest::open() {
    const char* name = std::getenv(variable);
    if (!name || !*name) return nullptr;
    std::string id = name;
    // Programs that the game starts have their own windows.
    environment(nullptr);
    return std::unique_ptr<Guest>(new Guest(std::move(id)));
}
Guest::Guest(std::string name) : memory(std::move(name)), tick(memory->tick) {}
Guest::~Guest() { memory->attached = 0; }
SDL_Point Guest::size() const {
    const uint64_t both = memory->size;
    return {std::max(1, int(both >> 32)), std::max(1, int(both & 0xffffffff))};
}
namespace {
SDL_Point reduced(SDL_Point size, uint32_t policy) {
    const int scale = int(policy & 0xffff);
    if (!scale || scale >= 1024) return size;
    auto shrink = [scale](int n) { return std::max(1, int((int64_t(n) * scale + 512) / 1024)); };
    return {shrink(size.x), shrink(size.y)};
}
} // namespace

SDL_Point Guest::pictureSize() const { return reduced(size(), memory->preview); }

bool Guest::skipHiddenDraw() {
    skipped = (memory->preview.load() >> 16) == 1;
    return skipped;
}

bool Guest::wantsPicture(Clock::time_point now, bool paused) {
    // The tab may have come back between draw and present. Wait for a fresh canvas.
    if (!paused && std::exchange(skipped, false)) {
        policy = 1u << 16;
        return false;
    }
    const auto setting = memory->preview.load();
    const auto screen = size();
    const bool changed = policy != setting || lastSize.x != screen.x || lastSize.y != screen.y;
    policy = setting;
    lastSize = screen;
    const int rate = int(setting >> 16) - 1;
    if (!rate) return false;
    if (paused) return changed;
    if (rate < 0 || memory->held) return true;
    const auto period = std::chrono::nanoseconds(1000000000 / rate);
    if (changed || now >= nextPicture + period) nextPicture = now;
    if (now < nextPicture) return false;
    nextPicture += period;
    return true;
}

double Guest::scale() const { return std::bit_cast<float>(memory->scale.load()); }
double Guest::refresh() const { return std::bit_cast<float>(memory->refresh.load()); }
bool Guest::muted() const { return memory->muted; }
bool Guest::held() {
#ifdef __ANDROID__
    // The program around the game stops in the background.
    const auto now = Clock::now();
    if (const uint32_t at = memory->tick; at != heard || heardAt == Clock::time_point{}) {
        heard = at;
        heardAt = now;
    }
    if (now - heardAt > std::chrono::seconds(1)) return true;
#endif
    if (!memory->held) {
        stepped = memory->steps;
        return false;
    }
    if (stepped == memory->steps) return true;
    ++stepped;
    return false;
}
bool Guest::gone() {
    if (memory->left) return true;
    if (Clock::now() < checked) return false;
    checked = Clock::now() + std::chrono::milliseconds(500);
    return !lives(memory->host);
}
bool Guest::read(Message& message) {
    const uint32_t tail = memory->tail;
    if (tail == memory->head.load(std::memory_order_acquire)) return false;
    uint32_t at = tail;
    const auto take = [&](void* to, size_t size) {
        for (size_t i = 0; i < size; ++i)
            static_cast<uint8_t*>(to)[i] = memory->queue[at++ % queueBytes];
    };
    uint16_t length = 0;
    take(&message.kind, 1);
    take(&message.x, 4);
    take(&message.y, 4);
    take(&length, 2);
    message.text.resize(length);
    take(message.text.data(), length);
    memory->tail.store(at, std::memory_order_release);
    return true;
}
uint32_t Guest::follow(Clock::time_point latest, uint32_t pictures) {
    while (memory->tick - tick < pictures && Clock::now() < latest)
        std::this_thread::sleep_for(std::chrono::microseconds(250));
    const uint32_t now = memory->tick;
    return now - std::exchange(tick, now);
}
void Guest::pace(uint32_t pictures) {
    // An intentionally skipped frame is never late.
    memory->pace = (policy >> 16) ? 0 : pictures;
}
bool Guest::textures() const { return memory->textures; }
uint32_t Guest::hostId() const { return memory->host; }
int Guest::available(uint32_t pending) const {
    const uint32_t at = memory->written + pending;
    if (at - memory->taken.load(std::memory_order_acquire) >= slots) return -1;
    return int(at % slots);
}
uint8_t* Guest::draw(int width, int height) {
    if (width <= 0 || height <= 0 || size_t(width) * size_t(height) > mostPixels) return nullptr;
    // The host makes room before it asks for a size, and only it knows the largest one.
    const auto setting = memory->preview.load();
    if ((setting >> 16) == 1) return nullptr;
    const auto screen = size();
    const auto wanted = reduced(screen, setting);
    if (width != wanted.x || height != wanted.y) return nullptr;
    const int slot = available(0);
    if (slot < 0) {
        if (memory->held) retryPicture();
        return nullptr;
    }
    // The editor can resize the pane while we copy these rows.
    memory->display[slot] = screen;
    return memory.pixels(uint32_t(slot));
}
void Guest::publish(int width, int height, uint32_t began, uint32_t steps, uint32_t texture) {
    const uint32_t at = memory->written;
    memory->texture[at % slots] = texture;
    memory->frame[at % slots] = {width, height, began, uint32_t(memory->frames + 1), steps};
    memory->written.store(at + 1, std::memory_order_release);
    ++memory->frames;
}
void Guest::describe(const std::string& title, int width, int height) {
    if (!memory->titled) {
        copyText(memory->title, sizeof(memory->title), title);
        memory->titled = 1;
    }
    memory->canvas = uint64_t(uint32_t(width)) << 32 | uint32_t(height);
    memory->attached = self();
}
bool Guest::watched() const {
    return memory->watched;
}
bool Guest::recordingAsked() {
    const uint32_t asked = memory->recordings;
    return std::exchange(recorded, asked) != asked;
}
void Guest::tell(const Timings& timings) {
    memory->told.fetch_add(1, std::memory_order_acq_rel);
    const auto count = std::min(timings.values.size(), Timings::capacity);
    std::copy_n(timings.values.begin(), count, memory->times);
    memory->timed = uint32_t(count);
    copyText(memory->timeNames, sizeof(memory->timeNames), timings.names);
    memory->told.fetch_add(1, std::memory_order_release);
}
void Guest::cursor(bool visible, bool relative) {
    memory->visible = visible;
    memory->relative = relative;
}
void Guest::cursor(std::string_view shape) {
    // An odd number marks a change in progress.
    ++memory->shaped;
    copyText(memory->shape, sizeof(memory->shape), shape);
    ++memory->shaped;
}
void Guest::cursor(const Picture& picture) {
    if (picture.width > cursorSide || picture.height > cursorSide) return;
    ++memory->shaped;
    copyText(memory->shape, sizeof(memory->shape), "picture");
    memory->cursor = {picture.width, picture.height, picture.x, picture.y};
    std::memcpy(memory->cursorPixels, picture.rgba.data(), picture.rgba.size());
    ++memory->pictures;
    ++memory->shaped;
}

Host::Host() {
    environment(memory.id().c_str());
}
Host::~Host() {
    launched();
    memory->left = 1;
}
void Host::launched() {
    environment(nullptr);
#ifdef __ANDROID__
    offer(-1);
#endif
}
bool Host::resize(int width, int height, double scale) {
    const auto density = float(scale);
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192 ||
        !std::isfinite(density) || density <= 0) return false;
    const auto size = uint64_t(uint32_t(width)) << 32 | uint32_t(height);
    if (size != memory->size && !memory.reserve(size_t(width) * size_t(height) * 4)) return false;
    memory->scale = std::bit_cast<uint32_t>(density);
    memory->size = size;
    return true;
}
void Host::preview(double scale, int64_t fps) {
    if (!(scale >= 0.25 && scale <= 1) || fps < -1 || fps > 1000)
        throw std::runtime_error("preview scale must be 0.25 to 1 and fps -1 to 1000");
    const auto smaller = scale == 1 ? 0u : uint32_t(std::lround(scale * 1024));
    memory->preview = (uint32_t(fps + 1) << 16) | smaller;
}

uint32_t Host::gameId() const { return memory->attached; }
void Host::offerTextures(bool on) { memory->textures = on; }
void Host::rejectTexture() {
    offerTextures(false);
    --displayed;
    release();
}
void Host::refresh(double rate) { memory->refresh = std::bit_cast<uint32_t>(float(rate)); }
void Host::next() {
    ++memory->tick;
    // The block lasts as long as both sides use it, even if this program crashes.
    if (memory->attached) memory.forget();
}
std::optional<Host::Frame> Host::frame() {
    const uint32_t now = memory->tick, written = memory->written.load(std::memory_order_acquire);
    const bool still = memory->held;
    for (; arrived != written; ++arrived) {
        const uint32_t wait = std::min(now - memory->frame[arrived % slots].tick, uint32_t(lagged.size() - 1));
        for (uint32_t i = 1; !still && i <= wait; ++i)
            ++lagged[i];
    }
    // A single late frame changes nothing. Several of them make all frames wait longer.
    uint32_t wanted = 0;
    for (uint32_t i = 1; i < lagged.size(); ++i) {
        lagged[i] *= 0.99f;
        if (lagged[i] > (delay >= i ? 0.2f : 2.5f)) wanted = i;
    }
    // A shared picture can hold two slots while the GPU finishes drawing the
    // previous one. Leave the fourth slot free for the game to draw into.
    if (selected != memory->taken) wanted = std::min(wanted, 1u);
    delay = still ? 0 : wanted;
    uint32_t next = selected;
    std::optional<uint32_t> found;
    while (next != written && now - memory->frame[next % slots].tick >= delay)
        found = next++;
    if (!found) {
        const uint32_t pace = memory->pace;
        if (displayed && pace && !still && now - delay - shown >= pace && now - delay - shown < 1u << 31) ++missed;
        return std::nullopt;
    }
    selected = next;
    const auto slot = *found % slots;
    const auto& frame = memory->frame[slot];
    const auto texture = memory->texture[slot];
    shown = frame.tick;
    if ((texture && !memory->textures) ||
        frame.width <= 0 || frame.height <= 0 || size_t(frame.width) * size_t(frame.height) > mostPixels) {
        release();
        return std::nullopt;
    }
    // While we upload the newest pixels, the game can already refill the
    // skipped slots. Shared textures wait for the editor's GPU fence instead.
    if (!texture) memory->taken.store(*found, std::memory_order_release);
    ++displayed;
    const auto display = memory->display[slot];
    return Frame{memory.pixels(slot), frame.width, frame.height, int(now - frame.tick) + 1,
                 display.x > 0 ? display.x : frame.width, display.y > 0 ? display.y : frame.height,
                 frame.number, frame.steps, slot, texture};
}
void Host::keepLatest() { memory->taken.store(selected - 1, std::memory_order_release); }
void Host::release() { memory->taken.store(selected, std::memory_order_release); }
void Host::put(const Message& message) {
    const auto length = uint16_t(std::min<size_t>(message.text.size(), 4096));
    const uint32_t size = 11 + length, head = memory->head;
    // A game that hangs reads nothing. It starts over with a clean state when it reads again.
    if (queueBytes - (head - memory->tail.load(std::memory_order_acquire)) < size + 64) {
        waiting = true;
        return;
    }
    uint32_t at = head;
    const auto add = [&](const void* from, size_t bytes) {
        for (size_t i = 0; i < bytes; ++i)
            memory->queue[at++ % queueBytes] = static_cast<const uint8_t*>(from)[i];
    };
    add(&message.kind, 1);
    add(&message.x, 4);
    add(&message.y, 4);
    add(&length, 2);
    add(message.text.data(), length);
    memory->head.store(at, std::memory_order_release);
}
void Host::send(const Input& input, bool focus, bool over, float px, float py, const std::set<std::string>& kept) {
    if (waiting && memory->head - memory->tail < queueBytes / 2) {
        waiting = false;
        sent.clear();
        touching.clear();
        active = false;
        put({Message::Focus, "", 0, 0});
    }
    if (focus != active) {
        active = focus;
        if (!focus) {
            sent.clear();
            touching.clear();
        }
        put({Message::Focus, "", focus ? 1.f : 0.f, 0});
    }
    const auto area = memory->size.load();
    const float width = float(area >> 32), height = float(area & 0xffffffff);
    for (const auto& touch : input.touches) {
        const bool known = touching.contains(touch.finger);
        const bool inside = touch.x >= 0 && touch.y >= 0 && touch.x < width && touch.y < height;
        if (!known && !(focus && over && touch.pressed && inside)) continue;
        const char* state = !known ? "down" : touch.held ? "move" : "up";
        put({Message::Touch, std::string(state) + " " + std::to_string(touch.finger), touch.x / width, touch.y / height});
        if (touch.held)
            touching.insert(touch.finger);
        else
            touching.erase(touch.finger);
    }
    if (input.relative && focus) {
        if (input.dx || input.dy) put({Message::Motion, "", float(input.dx), float(input.dy)});
    } else if ((over || focus) && (px != x || py != y)) {
        x = px;
        y = py;
        put({Message::Pointer, "", px, py});
    }
    if (over && (input.wheelX || input.wheelY))
        put({Message::Wheel, "", float(input.wheelX), float(input.wheelY)});
    if (!focus) return;
    const auto wanted = [&](const std::string& name) {
        return !kept.contains(name) && (!name.starts_with("mouse") || over || input.relative);
    };
    for (const auto& name : input.up)
        if (sent.erase(name)) put({Message::Up, name});
    for (const auto& name : input.hit) {
        if (sent.contains(name) || !wanted(name)) continue;
        put({Message::Down, name});
        if (input.keys.contains(name))
            sent.insert(name);
        else
            put({Message::Up, name});
    }
    const bool ours = std::ranges::any_of(input.hit, [&](const std::string& name) { return kept.contains(name); });
    if (!ours && !input.edits.empty()) put({Message::Edits, input.edits});
    if (input.composing != composing) {
        composing = input.composing;
        put({Message::Composing, composing, float(input.composingAt), 0});
    }
}
void Host::hold(bool on) { memory->held = on; }
void Host::step() { ++memory->steps; }
void Host::mute(bool on) { memory->muted = on; }
void Host::watch(bool on) {
    memory->watched = on;
}
void Host::record() {
    ++memory->recordings;
}
Timings Host::timings() const {
    for (int i = 0; i < 100; ++i) {
        const uint32_t before = memory->told.load(std::memory_order_acquire);
        if (!before) return {};
        if (before % 2) continue;
        Timings result;
        const auto count = std::min<size_t>(memory->timed, Timings::capacity);
        result.values.assign(memory->times, memory->times + count);
        result.names.assign(memory->timeNames, ::strnlen(memory->timeNames, Timings::room));
        std::atomic_thread_fence(std::memory_order_acquire);
        if (memory->told.load(std::memory_order_relaxed) == before) return result;
    }
    return {};
}
bool Host::attached() const { return memory->attached; }
uint64_t Host::frames() const { return memory->frames; }
SDL_Point Host::canvas() const {
    const uint64_t both = memory->canvas;
    return {int(both >> 32), int(both & 0xffffffff)};
}
std::string Host::title() const { return memory->titled ? std::string(memory->title) : std::string(); }
std::string Host::cursor() const {
    const uint32_t before = memory->shaped;
    char shape[sizeof(Shared::shape)];
    std::memcpy(shape, memory->shape, sizeof(shape));
    shape[sizeof(shape) - 1] = 0;
    return before % 2 || before != memory->shaped || !*shape ? "default" : shape;
}
bool Host::cursorVisible() const { return memory->visible; }
bool Host::relative() const { return memory->relative; }
std::optional<Picture> Host::cursorPicture() {
    const uint32_t before = memory->shaped;
    if (before % 2 || pictures == memory->pictures) return std::nullopt;
    Picture result{memory->cursor.width, memory->cursor.height, memory->cursor.x, memory->cursor.y, {}};
    if (result.width < 1 || result.height < 1 || result.width > cursorSide || result.height > cursorSide)
        return std::nullopt;
    result.rgba.assign(memory->cursorPixels, memory->cursorPixels + size_t(result.width * result.height) * 4);
    const uint32_t number = memory->pictures;
    if (before != memory->shaped) return std::nullopt;
    pictures = number;
    return result;
}
} // namespace rook::embed
