#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

namespace rook {
// A 119.88 Hz display can show a 60 fps game every other refresh. A 144 Hz
// display still needs the timer for that game.
inline int refreshesPerFrame(double rate, int fps) {
    if (fps <= 0 || !(rate > 0)) return 0;
    const int count = std::max(1, int(std::round(rate / fps)));
    const double speed = rate / count;
    if (speed > fps * 1.05 || (count > 1 && speed < fps * 0.95)) return 0;
    return count;
}

inline auto frameDeadline(std::chrono::steady_clock::time_point previous,
                          std::chrono::steady_clock::time_point now,
                          std::chrono::nanoseconds period,
                          std::chrono::steady_clock::duration displayWait = {}) {
    // Only the simulation has to catch up after a stall.
    const auto deadline = std::max(previous + period, now);
    // Keep the display's clock when a blocking swap wakes us a little early.
    // A driver that accepts the interval but returns immediately still needs the timer.
    const auto left = deadline - now;
    return left <= period / 4 && left <= displayWait ? now : deadline;
}

// Displays are often a little faster than they say, such as 60.3 Hz. A timer with the promised rate would
// then miss a refresh every few seconds, so let the display wait for us instead.
constexpr std::chrono::nanoseconds ahead(std::chrono::nanoseconds period) { return period * 97 / 100; }

// Whether swaps really wait for the display. Some drivers only claim it.
class SwapTrust {
    int immediate = 0;

  public:
    void saw(std::chrono::steady_clock::duration left, std::chrono::steady_clock::duration swapped) {
        if (swapped >= std::chrono::milliseconds(2) || left <= std::chrono::milliseconds(0)) immediate = 0;
        else if (immediate < 240) ++immediate;
    }
    std::chrono::nanoseconds wait(std::chrono::nanoseconds period) const {
        return immediate < 240 ? ahead(period) : period;
    }
};

// Keeps one step for each picture when the display is slightly off, and still notices a wrong rate.
inline double settle(double strayed) { return strayed * 0.98; }

// Host ticks are useful only while the editor actually presents at its advertised rate.
inline bool followsHost(double rate, uint32_t ticks, std::chrono::steady_clock::duration elapsed,
                        std::chrono::steady_clock::duration early, std::chrono::nanoseconds period) {
    if (!ticks || !(rate > 0) || early > period / 8) return false;
    const std::chrono::duration<double> shown(ticks / rate);
    return std::chrono::abs(shown - elapsed) <= period / 2;
}
} // namespace rook
