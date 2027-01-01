#pragma once
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_rect.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// A game that shows its picture inside another program, such as an editor. Both processes share
// one block of memory with a few frames, a queue of input and a few settings.
namespace rook::embed {
struct Shared;
inline constexpr uint32_t slots = 4;

class Memory {
    Shared* data = nullptr;
    size_t bytes = 0;
    std::string name;
#ifdef _WIN32
    void* mapping = nullptr;
#else
    int file = -1;
#endif
    bool owner = false;

  public:
    // Creates a block with a new name, or opens the one of that name.
    Memory();
    explicit Memory(std::string name);
    Memory(const Memory&) = delete;
    Memory& operator=(const Memory&) = delete;
    ~Memory();
    Shared* operator->() const { return data; }
    const std::string& id() const { return name; }
    uint8_t* pixels(uint32_t slot) const;
    // Makes sure that the system has the memory for a frame.
    bool reserve(size_t frameBytes);
    // Takes the name away. The block goes when both sides have closed it.
    void forget();
};

// Where the time of the game goes, as numbers and the names of its own measures.
struct Timings {
    static constexpr size_t capacity = 1200, room = 512;
    std::vector<float> values;
    std::string names;
};
struct Picture {
    int width = 0, height = 0, x = 0, y = 0;
    std::vector<uint8_t> rgba;
};

struct Message {
    enum Kind : uint8_t { Down, Up, Pointer, Motion, Wheel, Edits, Composing, Focus, Touch } kind;
    std::string text;
    float x = 0, y = 0;
};

// The side of the game.
class Guest {
    Memory memory;
    uint32_t stepped = 0, tick = 0, recorded = 0, policy = 0;
    std::chrono::steady_clock::time_point nextPicture{};
    SDL_Point lastSize{};
    bool skipped = false;
    std::chrono::steady_clock::time_point checked;
#ifdef __ANDROID__
    uint32_t heard = 0;
    std::chrono::steady_clock::time_point heardAt{};
#endif
    explicit Guest(std::string name);

  public:
    // Nothing without a program that asked for the picture.
    static std::unique_ptr<Guest> open();
    ~Guest();
    SDL_Point size() const;
    double scale() const;
    // Only the picture travels at a reduced rate or size. The game keeps its own clock and window.
    SDL_Point pictureSize() const;
    bool skipHiddenDraw();
    bool wantsPicture(std::chrono::steady_clock::time_point now, bool paused = false);
    // A stalled transfer may have been the last picture before a pause.
    void retryPicture() { lastSize = {}; }
    bool muted() const;
    // Whether the host holds the game. A step lets one frame through.
    bool held();
    bool gone();
    bool read(Message& message);
    // Waits until the host has shown this many more pictures, at most until then. Returns how many
    // it was.
    uint32_t follow(std::chrono::steady_clock::time_point latest, uint32_t pictures);
    // The picture of the host that the current frame of the game began with.
    uint32_t began() const { return tick; }
    void pace(uint32_t pictures);
    double refresh() const;
    // Where the rows of the next frame go, from the first one. Nothing while the host takes none.
    uint8_t* draw(int width, int height);
    // An exported texture uses the same slot and lifetime as a block of pixels.
    int available(uint32_t pending) const;
    bool textures() const;
    uint32_t hostId() const;
    const std::string& name() const { return memory.id(); }
    void publish(int width, int height, uint32_t tick, uint32_t steps, uint32_t texture = 0);
    void describe(const std::string& title, int width, int height);
    void cursor(bool visible, bool relative);
    void cursor(std::string_view shape);
    void cursor(const Picture& picture);
    // Whether the host looks at the times, and whether it wants a new recording.
    bool watched() const;
    bool recordingAsked();
    void tell(const Timings& timings);
};

// The side of the program around it.
class Host {
    Memory memory;
    uint32_t arrived = 0, selected = 0, pictures = 0, shown = 0, delay = 0, missed = 0, displayed = 0;
    // How often frames came one or two pictures late, where older ones count less.
    std::array<float, 3> lagged{};
    std::set<std::string> sent;
    std::set<int> touching;
    bool active = false, waiting = false;
    float x = -1e9f, y = -1e9f;
    std::string composing;
    void put(const Message& message);

  public:
    struct Frame {
        const uint8_t* pixels;
        int width, height;
        // Pictures of the host from the input to this frame.
        int age;
        int displayWidth, displayHeight;
        // Its place among the pictures of the game, and the steps of the game up to it.
        uint32_t number, steps;
        uint32_t slot, texture;
    };
    // The next program that this one starts shows its picture here.
    Host();
    ~Host();
    static void launched();
    bool resize(int width, int height, double scale);
    void refresh(double rate);
    void preview(double scale, int64_t fps);
    const std::string& name() const { return memory.id(); }
    uint32_t gameId() const;
    void offerTextures(bool on);
    void rejectTexture();
    // Once for each picture of the host.
    void next();
    // Takes the frame for the next picture. Frames wait here for a moment, so that each one shows
    // for the same time even if the game needs longer for some of them.
    std::optional<Frame> frame();
    // Let the game reuse older slots while the editor keeps drawing this one.
    void keepLatest();
    // Gives the memory of that frame back to the game.
    void release();
    // Frames that came to the screen, and pictures for which the next one was not ready.
    uint32_t seen() const { return displayed; }
    uint32_t repeated() const { return missed; }
    // In pixels of the game.
    struct Touch {
        int finger;
        float x, y;
        bool held, pressed;
    };
    struct Input {
        const std::set<std::string>&keys, &hit, &up;
        const std::string &edits, &composing;
        int composingAt, dx, dy, wheelX, wheelY;
        bool relative;
        std::vector<Touch> touches = {};
    };
    // `focus` gives the keyboard to the game and `over` the mouse. Keys in `kept` stay here.
    void send(const Input& input, bool focus, bool over, float x, float y, const std::set<std::string>& kept);
    void hold(bool on);
    void step();
    void mute(bool on);
    void watch(bool on);
    void record();
    Timings timings() const;
    bool attached() const;
    uint64_t frames() const;
    SDL_Point canvas() const;
    std::string title() const;
    std::string cursor() const;
    bool cursorVisible() const;
    bool relative() const;
    // The picture of the pointer if it changed since the last call.
    std::optional<Picture> cursorPicture();
};
} // namespace rook::embed
