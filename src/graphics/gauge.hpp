#pragma once
#include <SDL3/SDL.h>
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace castrel {
// How many shaders the driver has compiled, and how long that took.
struct Compiles {
    uint64_t count = 0;
    double millis = 0;
};
inline Compiles compiles;

// Measures how long the parts of a frame take on the processor and on the graphics card. The card
// answers some frames later, so asking never waits for it.
class Gauge {
  public:
    enum Part { Other, Shadows, World, Flat, Effects, Screen, Count };
    static constexpr std::array<const char*, Count> names{"other", "shadows", "world",
                                                          "flat",  "effects", "screen"};
    struct Result {
        uint64_t frame = 0;
        double total = 0;
        // Only filled when the driver can tell the parts apart.
        std::array<double, Count> parts{};
    };
    class Scope {
        Gauge& gauge;
        const Part before;

      public:
        Scope(Gauge& gauge, Part part) : gauge(gauge), before(gauge.enter(part)) {}
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
        ~Scope() { gauge.enter(before); }
    };

    bool on() const { return running; }
    // Needs the context.
    void start();
    void stop();
    // "parts", "frames" or "none".
    const char* reach() const {
        return reached == Parts ? "parts" : reached == Frames ? "frames" : "none";
    }
    void begin(uint64_t frame);
    void end();
    std::optional<Result> take();
    // Milliseconds that the processor spent in each part since the last call.
    std::array<double, Count> spent();
    // What the driver complains about, each message once.
    const std::vector<std::string>& messages() const { return said; }
    // A lost context took the queries with it.
    void forget();
    ~Gauge();

  private:
    using Clock = std::chrono::steady_clock;
    enum Reach { None, Frames, Parts } reached = None;
    static constexpr size_t most = 64;
    struct Slot {
        std::array<unsigned, most> queries{};
        std::array<Part, most> parts{};
        size_t used = 0;
        uint64_t frame = 0;
        bool made = false, waiting = false;
    };
    std::array<Slot, 6> slots;
    size_t next = 0, oldest = 0;
    Slot* current = nullptr;
    Part part = Other;
    bool running = false, probed = false;
    Clock::time_point since;
    std::array<double, Count> taken{};
    std::vector<std::string> said;

    Part enter(Part next);
    void stamp(Part next);
    void probe();
    void listen(bool on);
    static void APIENTRY hear(unsigned source, unsigned type, unsigned id, unsigned severity,
                              int length, const char* text, const void* self);
};
} // namespace castrel
