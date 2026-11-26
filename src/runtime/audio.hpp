#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <vector>

namespace rook {
// Short effects share immutable decoded buffers. A music voice owns an independent
// decoder cursor and reads only the current window of the file.
class Audio {
  public:
    static constexpr int rate = 48000;
    static constexpr int capacity = 32;
    struct Source {
        std::filesystem::path path;
        std::vector<float> samples;
        int channels = 2, frequency = rate;
        int64_t frames = 0;
        bool streaming = false;
    };
    using Clip = std::shared_ptr<const Source>;
    static Clip decode(const std::filesystem::path&, bool streaming);

    explicit Audio(bool headless);
    ~Audio();
    int64_t store(Clip clip, int64_t replace = 0);
    void release(int64_t handle);
    double duration(int64_t handle) const;
    int64_t play(int64_t handle, double volume, bool loop = false, int64_t bus = 2);
    void tone(double hz, double seconds);
    // Operations are shared between the Rook wrappers and mixer tests.
    enum Parameter { Position, Gain, Pitch, Pan, Loop, Pause, Stop, Level, Cutoff, Send };
    void control(int64_t voice, int64_t parameter, double value);
    double query(int64_t voice, int64_t parameter);
    void fade(int64_t voice, double target, double seconds, bool stop);
    void bus(int64_t bus, double volume, bool paused);
    int64_t addBus();
    enum Setting { Limit, Priority, BusCutoff, BusSend };
    void tune(int64_t bus, int64_t setting, double value);
    // Lowers a bus to a level while something plays on the other one.
    void duck(int64_t bus, int64_t by, double level, double seconds);
    // Full volume up to the near distance, and silence from the far one.
    void place(int64_t voice, std::array<double, 3> position, double closest, double farthest);
    void listen(std::array<double, 3> position, std::array<double, 3> right);
    void reverb(double size, double damping, double level);
    void stopAll(int64_t bus);
    void mute(bool on);
    // Freezes every sound until it is turned off again.
    void hold(bool on);
    int count();
    void advance(double seconds);
    void render(std::span<float> stereo);

  private:
    struct Mixer;
    std::unique_ptr<Mixer> mixer;
    std::vector<Clip> sources;
    const Clip& get(int64_t handle) const;
};
} // namespace rook
