#pragma once
#include <SDL3/SDL_rect.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace rook {
// The last reports of a pointer, in nanoseconds. Devices report at their own pace, so one frame can see
// none and the next one two. Reading the trail half a report ago makes every frame move by the same time,
// with the average delay of the raw position.
class Trail {
    struct Report {
        uint64_t time;
        SDL_FPoint place;
    };
    std::array<Report, 4> reports{};
    size_t count = 0;

  public:
    void clear() { count = 0; }
    void add(uint64_t time, SDL_FPoint place) {
        if (count && (time < reports[count - 1].time || time - reports[count - 1].time > 40'000'000)) clear();
        if (count && time - reports[count - 1].time < 500'000) {
            reports[count - 1] = {time, place};
            return;
        }
        if (count == reports.size()) std::shift_left(reports.begin(), reports.end(), 1), --count;
        reports[count++] = {time, place};
    }
    SDL_FPoint at(uint64_t now, SDL_FPoint raw) const {
        // Two reports can also be a jump, such as a pointer that enters the window.
        if (count < 3) return raw;
        const auto& last = reports[count - 1];
        if (last.place.x != raw.x || last.place.y != raw.y || now < last.time) return raw;
        const double every = double(last.time - reports[0].time) / double(count - 1);
        const double age = double(now - last.time);
        // Fast mice need no help, and a pointer without news stands still.
        if (every < 2e6 || every > 25e6 || age > every * 1.5) return raw;
        const auto mix = [](const Report& a, const Report& b, double part) {
            return SDL_FPoint{float(a.place.x + (b.place.x - a.place.x) * part),
                              float(a.place.y + (b.place.y - a.place.y) * part)};
        };
        const double ahead = std::min(age - every / 2, every / 2);
        if (ahead >= 0) {
            const auto& from = reports[count - 3];
            return mix(from, last, 1 + ahead / double(last.time - from.time));
        }
        for (size_t i = count - 1; i > 0; --i) {
            const auto &a = reports[i - 1], &b = reports[i];
            const double into = double(last.time - a.time) + ahead;
            if (into >= 0) return mix(a, b, into / double(b.time - a.time));
        }
        return reports[0].place;
    }
};
} // namespace rook
