#pragma once
#include "../graphics/canvas.hpp"
#include "../graphics/gauge.hpp"
#include "input.hpp"
#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

struct CvContext;

namespace rook {
// Learns where the time of each frame goes, shows it over the game, and writes a report that
// someone without the device can read.
class Monitor {
  public:
    using Clock = std::chrono::steady_clock;
    using Gauge = castrel::Gauge;
    struct Work {
        uint64_t draws = 0, triangles = 0, uploads = 0, uploadBytes = 0, readbacks = 0;
        uint64_t previewReadbacks = 0, previewBytes = 0;
    };
    struct GC {
        uint64_t allocations = 0, collections = 0, reclaimed = 0;
        double millis = 0, mark = 0, cleanup = 0;
    };
    struct Frame {
        uint64_t number = 0;
        // Milliseconds. The game counts what it draws itself, and the engine what it adds.
        double millis = 0, game = 0, engine = 0, wait = 0, card = -1;
        double swap = 0, wanted = 0, sweep = 0;
        // How long the processor worked, and how long the graphics driver let it stand still.
        double busy = 0, stalled = 0;
        std::array<double, Gauge::Count> parts{};
        Work work;
        uint64_t compiles = 0;
        double compiling = 0;
        GC gc;
        uint64_t heapObjects = 0;
        bool overBudget() const { return wanted > 0 && millis > wanted; }
        // The own measures and counts of the game, in the order of `names`.
        std::vector<double> own;
    };
    enum class Limit { Unknown, Card, Game, Engine, Display };
    struct Summary {
        size_t frames = 0;
        double millis = 0, slow = 0, game = 0, engine = 0, wait = 0, card = -1, busy = 0,
               stalled = 0, wanted = 0;
        double p50 = 0, p95 = 0, p99 = 0, swap = 0, maxSwap = 0, maxFrameGC = 0, sweep = 0;
        size_t overBudget = 0, gcFrames = 0, gcOverBudget = 0;
        uint64_t previewReadbacks = 0, previewBytes = 0;
        GC gc;
        Limit limit = Limit::Unknown;
        // Without times from the graphics card its share is only a conclusion.
        bool likely = false;
        double fps() const { return millis > 0 ? 1000 / millis : 0; }
    };
    // What the platform knows.
    struct Host {
        std::function<std::vector<std::pair<std::string, std::string>>()> device;
        std::function<std::vector<std::string>()> warnings, messages;
        std::function<uint64_t()> images;
        std::function<bool(const char*)> copy;
        // Hands a report to another program, and returns false where that is not possible.
        std::function<bool(const std::string& name, const std::string& data,
                           const std::string& text)>
            share;
        std::function<Gauge*()> gauge;
        std::function<double()> wanted;
        // Whether the processor draws, so that the driver has no times of a graphics card.
        std::function<bool()> emulated;
    };

    // `file` takes a report of the whole run.
    Monitor(bool enabled, std::string file, Host host);
    ~Monitor();
    const bool enabled;
    bool visible() const { return open; }
    void show(bool on) { open = on; }
    // Whether frames are measured at all.
    bool active() const { return open || recording || !file.empty() || asked || watched; }
    bool watched = false;
    // The last frames for a program that shows them, and the names of the own measures of the game.
    std::vector<float> numbers() const;
    std::string labels() const;
    void record(double seconds);
    bool busy() const { return recording; }

    // Around the parts of a frame. `leave` ends the time of the game, and `arrive` the frame.
    void leave();
    void idle(Clock::duration time) { waited += time; }
    void swapped(Clock::duration time) { waited += time, swapping += time; }
    void arrive(const Work& total, const CvContext* program, double sweep);
    // Starts again after a pause.
    void skip(Clock::duration paused = {}) {
        if (recording) until += paused;
        ready = false;
    }

    void begin(const std::string& name);
    void end();
    void count(const std::string& name, double value);
    void mark(std::string text);

    Summary summary() const;
    // Fresh numbers for the game, which turns the measuring on.
    Summary ask();
    std::string text() const;
    std::string json() const;
    static uint64_t memory();

    void update(Input& input, int width, int height, bool again);
    bool blocks(const Input& input, const std::string& key) const;
    bool blocksTouch(size_t slot) const { return claimed[slot]; }
    void draw(castrel::Canvas& canvas);
    void finish();

  private:
    struct Area {
        double x, y, w, h;
        bool holds(double px, double py) const {
            return px >= x && py >= y && px < x + w && py < y + h;
        }
    };
    struct Mark {
        uint64_t frame;
        std::string text;
    };
    static constexpr size_t shown = 120, most = 36000;
    static constexpr size_t mouse = 2 * Input::MaxTouches;

    std::string file;
    Host host;
    bool open = false, recording = false, asked = false, ready = false, tapping = false,
         four = false, saved = false, measuring = false;
    // Frames until the late answers of the graphics card are in.
    int settling = 0;
    double seconds = 0;
    Clock::time_point started, left, arrived, until;
    Clock::duration waited{}, swapping{};
    double worked = -1;
    double inside = 0;
    uint64_t number = 0;
    GC previousGC;
    Work before;
    castrel::Compiles compiled;
    std::deque<Frame> recent;
    std::vector<Frame> tape;
    std::vector<Mark> marks;
    std::vector<std::string> names;
    std::vector<bool> timed;
    std::vector<double> own;
    std::vector<std::pair<size_t, Clock::time_point>> nested;
    std::vector<std::string> lines;
    std::string note;
    int age = 0, noted = 0, held = 0, unit = 1;
    uint64_t tick = 0, touchedAt = 0;
    std::array<bool, 2 * Input::MaxTouches + 1> down{}, claimed{}, ended{};
    std::array<std::pair<double, double>, 2 * Input::MaxTouches> starts{};

    size_t name(const std::string& text, bool time);
    Summary summarize(const std::deque<Frame>* some, const std::vector<Frame>* all,
                      size_t from) const;
    void answer(const Gauge::Result& result);
    void save();
    Area area() const;
    Area button(int index) const;
    void press(int index);
};
} // namespace rook
