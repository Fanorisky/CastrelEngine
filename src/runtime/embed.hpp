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
// one block of memory with three frames, a queue of input and a few settings.
namespace rook::embed {
struct Shared;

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

struct Picture {
    int width = 0, height = 0, x = 0, y = 0;
    std::vector<uint8_t> rgba;
};

struct Message {
    enum Kind : uint8_t { Down, Up, Pointer, Motion, Wheel, Edits, Composing, Focus } kind;
    std::string text;
    float x = 0, y = 0;
};

// The side of the game.
class Guest {
    Memory memory;
    uint32_t back = 0, seen = 0, stepped = 0, tick = 0;
    std::chrono::steady_clock::time_point checked;
    explicit Guest(std::string name);

  public:
    // Nothing without a program that asked for the picture.
    static std::unique_ptr<Guest> open();
    ~Guest();
    SDL_Point size() const;
    double scale() const;
    bool muted() const;
    // Whether the host holds the game. A step lets one frame through.
    bool held();
    bool gone();
    bool read(Message& message);
    // Waits for the next picture of the host, at most until then.
    void follow(std::chrono::steady_clock::time_point latest);
    double refresh() const;
    // Where the rows of the next frame go, from the first one.
    uint8_t* draw(int width, int height);
    void publish(int width, int height);
    void describe(const std::string& title, int width, int height);
    void cursor(bool visible, bool relative);
    void cursor(std::string_view shape);
    void cursor(const Picture& picture);
};

// The side of the program around it.
class Host {
    Memory memory;
    uint32_t front = 1, pictures = 0;
    std::set<std::string> sent;
    bool active = false, waiting = false;
    float x = -1e9f, y = -1e9f;
    std::string composing;
    void put(const Message& message);

  public:
    struct Frame {
        const uint8_t* pixels;
        int width, height;
        // Pictures of the host since it sent the input that this frame shows.
        int age;
    };
    // The next program that this one starts shows its picture here.
    Host();
    ~Host();
    static void launched();
    bool resize(int width, int height, double scale);
    void refresh(double rate);
    // Once for each picture of the host.
    void next();
    std::optional<Frame> frame();
    struct Input {
        const std::set<std::string>&keys, &hit, &up;
        const std::string &edits, &composing;
        int composingAt, dx, dy, wheelX, wheelY;
        bool relative;
    };
    // `focus` gives the keyboard to the game and `over` the mouse. Keys in `kept` stay here.
    void send(const Input& input, bool focus, bool over, float x, float y, const std::set<std::string>& kept);
    void hold(bool on);
    void step();
    void mute(bool on);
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
