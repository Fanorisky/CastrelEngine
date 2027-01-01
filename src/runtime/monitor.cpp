#include "monitor.hpp"
#include "font.hpp"
#include "rook/runtime.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <psapi.h>
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#elif defined(__APPLE__)
#include <sys/resource.h>
#endif
#ifndef CASTREL_VERSION
#define CASTREL_VERSION "unknown"
#endif

namespace rook {
namespace {
using Json = nlohmann::ordered_json;
constexpr uint32_t back = 0x0d1018, edge = 0x2a3042, ink = 0xe6e9f2, dim = 0x8b93a8,
                   accent = 0xffc766, good = 0x67d98b, bad = 0xff5d73;
constexpr int letter = 6, row = 10, width0 = 176;

double since(Monitor::Clock::time_point from, Monitor::Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}
// The time that this thread really worked, or less than zero where the system cannot tell.
double working() {
#if defined(_WIN32)
    FILETIME born, gone, system, user;
    if (!GetThreadTimes(GetCurrentThread(), &born, &gone, &system, &user)) return -1;
    const auto ticks = [](FILETIME t) {
        return double(uint64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime);
    };
    return (ticks(system) + ticks(user)) / 1e4;
#elif defined(CLOCK_THREAD_CPUTIME_ID) && !defined(__EMSCRIPTEN__)
    timespec time{};
    return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time) == 0
               ? double(time.tv_sec) * 1e3 + double(time.tv_nsec) / 1e6
               : -1;
#else
    return -1;
#endif
}
double rounded(double value) {
    return std::round(value * 100) / 100;
}
std::string format(const char* pattern, double value) {
    char text[48];
    SDL_snprintf(text, sizeof text, pattern, value);
    return text;
}
std::string amount(double value) {
    if (value >= 1e6) return format("%.1fM", value / 1e6);
    if (value >= 1e4) return format("%.0fK", value / 1e3);
    return format("%.0f", value);
}
std::string bytes(double value) {
    if (value >= 1e6) return format("%.0f MB", value / 1e6);
    if (value >= 1e3) return format("%.0f KB", value / 1e3);
    return format("%.0f B", value);
}
std::string millis(double value) {
    return value < 0 ? "-" : format("%.1f", value);
}
double middle(std::vector<double> values) {
    if (values.empty()) return 0;
    const auto at = values.begin() + ptrdiff_t(values.size() / 2);
    std::ranges::nth_element(values, at);
    return *at;
}
const char* verdict(const Monitor::Summary& s) {
    switch (s.limit) {
    case Monitor::Limit::Card:
        return s.likely ? "PROBABLY GPU" : "GPU";
    case Monitor::Limit::Game:
        return "CPU, GAME CODE";
    case Monitor::Limit::Engine:
        return "CPU, ENGINE";
    case Monitor::Limit::Display:
        return "NONE, ON TIME";
    default:
        return "UNKNOWN";
    }
}
// What stands out in a slow frame, compared with the usual ones.
std::vector<std::string> reasons(const Monitor::Frame& f, double game, double engine, double card,
                                 double wait) {
    std::vector<std::string> result;
    if (f.compiles)
        result.push_back("compiled " + std::to_string(f.compiles) + " shaders in " +
                         millis(f.compiling) + " ms");
    if (f.work.uploadBytes > 1'000'000)
        result.push_back("sent " + bytes(double(f.work.uploadBytes)) + " to the GPU");
    if (f.work.previewReadbacks)
        result.push_back("read " + bytes(double(f.work.previewBytes)) + " back for the preview");
    if (f.work.readbacks > f.work.previewReadbacks) result.push_back("read pixels back from the GPU");
    if (f.gc.collections)
        result.push_back("GC paused for " + format("%.3f", f.gc.millis) + " ms");
    if (f.game > game * 2 + 2) result.push_back("the game code took " + millis(f.game) + " ms");
    if (f.engine > engine * 2 + 2) result.push_back("the engine took " + millis(f.engine) + " ms");
    if (f.card > card * 2 + 2) result.push_back("the GPU took " + millis(f.card) + " ms");
    if (f.swap > wait + 2)
        result.push_back("present took " + millis(f.swap) + " ms");
    else if (result.empty() && f.wait > wait + 2)
        result.push_back("waited " + millis(f.wait) + " ms for the display or the system");
    return result;
}
} // namespace

Monitor::Monitor(bool enabled, std::string file, Host host)
    : enabled(enabled || !file.empty()), file(std::move(file)), host(std::move(host)) {}
Monitor::~Monitor() {
    try {
        finish();
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
    }
}

uint64_t Monitor::memory() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS info{};
    return K32GetProcessMemoryInfo(GetCurrentProcess(), &info, sizeof info) ? info.WorkingSetSize
                                                                            : 0;
#elif defined(__linux__)
    std::ifstream input("/proc/self/statm");
    uint64_t all = 0, used = 0;
    input >> all >> used;
    return used * uint64_t(sysconf(_SC_PAGESIZE));
#elif defined(__APPLE__)
    rusage usage{};
    return getrusage(RUSAGE_SELF, &usage) == 0 ? uint64_t(usage.ru_maxrss) : 0;
#else
    return 0;
#endif
}

void Monitor::leave() {
    auto* gauge = host.gauge();
    const bool on = active();
    if (on != measuring) {
        measuring = on;
        ready = false;
        if (gauge) on ? gauge->start() : gauge->stop();
    }
    if (!on) return;
    left = Clock::now();
    waited = swapping = {};
    inside = 0;
    if (!gauge) return;
    if (!gauge->on()) gauge->start();
    const auto parts = gauge->spent();
    for (size_t i = Gauge::Other + 1; i < Gauge::Count; ++i)
        inside += parts[i];
}
void Monitor::arrive(const Work& total, const CvContext* program, double sweep) {
    if (!measuring) return;
    auto* gauge = host.gauge();
    const auto now = Clock::now();
    const auto last = std::exchange(arrived, now);
    const auto old = std::exchange(before, total);
    const auto built = std::exchange(compiled, castrel::compiles);
    GC gc;
    if (program) {
        const auto& m = program->metrics;
        gc = {program->heap.allocations(), m.collections, m.reclaimed, m.gcMs, m.gcMarkMs,
              m.gcCleanupMs};
    }
    const auto prior = std::exchange(previousGC, gc);
    const double workedNow = working(), workedBefore = std::exchange(worked, workedNow);
    if (gauge) gauge->spent();
    if (std::exchange(ready, true)) {
        Frame f;
        f.number = number;
        f.millis = since(last, now);
        f.wanted = host.wanted();
        f.sweep = sweep;
        f.wait =
            std::min(std::chrono::duration<double, std::milli>(waited).count(), since(left, now));
        const double before = since(last, left);
        const double own = std::min(inside, before);
        f.game = before - own;
        f.engine = own + since(left, now) - f.wait;
        f.busy = workedNow < 0 || workedBefore < 0 ? f.game + f.engine : workedNow - workedBefore;
        f.swap = std::chrono::duration<double, std::milli>(swapping).count();
        f.stalled = std::clamp(f.game + f.engine - f.busy, 0., f.engine) + f.swap;
        // The graphics counters start over if we lose the context.
        const auto added = [](uint64_t now, uint64_t then) { return now < then ? now : now - then; };
        f.work = {added(total.draws, old.draws), added(total.triangles, old.triangles),
                  added(total.uploads, old.uploads), added(total.uploadBytes, old.uploadBytes),
                  added(total.readbacks, old.readbacks),
                  added(total.previewReadbacks, old.previewReadbacks),
                  added(total.previewBytes, old.previewBytes)};
        f.compiles = castrel::compiles.count - built.count;
        f.compiling = castrel::compiles.millis - built.millis;
        f.gc = {gc.allocations - prior.allocations, gc.collections - prior.collections,
                gc.reclaimed - prior.reclaimed, gc.millis - prior.millis, gc.mark - prior.mark,
                gc.cleanup - prior.cleanup};
        f.heapObjects = program ? program->heap.size() : 0;
        f.own = this->own;
        recent.push_back(f);
        if (recent.size() > shown) recent.pop_front();
        if ((recording && !settling) || !file.empty()) {
            if (tape.size() < most) tape.push_back(std::move(f));
        }
    }
    ++number;
    for (size_t i = 0; i < own.size(); ++i)
        if (timed[i]) own[i] = 0;
    if (gauge) {
        while (const auto result = gauge->take())
            answer(*result);
        gauge->begin(number);
    }
    if (recording && !settling && now >= until) settling = 10;
    if (settling && --settling == 0) {
        recording = false;
        save();
    }
}
void Monitor::answer(const Gauge::Result& result) {
    const auto put = [&](auto& frames) {
        const auto it = std::ranges::lower_bound(frames, result.frame, {}, &Frame::number);
        if (it == frames.end() || it->number != result.frame) return;
        it->card = result.total;
        it->parts = result.parts;
    };
    put(recent);
    put(tape);
}

size_t Monitor::name(const std::string& text, bool time) {
    const auto it = std::ranges::find(names, text);
    if (it != names.end()) return size_t(it - names.begin());
    if (text.empty() || text.size() > 40)
        throw std::runtime_error("debug: a name has 1..40 letters");
    if (names.size() >= 64) throw std::runtime_error("debug: too many names to measure");
    names.push_back(text);
    timed.push_back(time);
    own.push_back(0);
    return names.size() - 1;
}
void Monitor::begin(const std::string& text) {
    const auto at = name(text, true);
    if (nested.size() >= 64) throw std::runtime_error("debug.measure is nested too deeply");
    nested.emplace_back(at, Clock::now());
}
void Monitor::end() {
    if (nested.empty()) return;
    own[nested.back().first] += since(nested.back().second, Clock::now());
    nested.pop_back();
}
void Monitor::count(const std::string& text, double value) {
    own[name(text, false)] = value;
}
void Monitor::mark(std::string text) {
    if (!measuring || marks.size() >= 1000) return;
    if (text.size() > 80) text.resize(80);
    marks.push_back({number, std::move(text)});
}

Monitor::Summary Monitor::summarize(const std::deque<Frame>* some, const std::vector<Frame>* all,
                                    size_t from) const {
    Summary s;
    s.wanted = host.wanted();
    std::vector<double> times;
    times.reserve(some ? some->size() : all->size());
    double card = 0;
    size_t cards = 0;
    const auto add = [&](const Frame& f) {
        ++s.frames;
        s.millis += f.millis;
        s.game += f.game;
        s.engine += f.engine;
        s.wait += f.wait;
        s.swap += f.swap;
        s.sweep += f.sweep;
        s.maxSwap = std::max(s.maxSwap, f.swap);
        s.overBudget += f.overBudget();
        s.gcFrames += f.gc.collections > 0;
        s.gcOverBudget += f.gc.collections && f.overBudget();
        s.maxFrameGC = std::max(s.maxFrameGC, f.gc.millis);
        s.gc.allocations += f.gc.allocations;
        s.gc.collections += f.gc.collections;
        s.gc.reclaimed += f.gc.reclaimed;
        s.gc.millis += f.gc.millis;
        s.gc.mark += f.gc.mark;
        s.gc.cleanup += f.gc.cleanup;
        s.previewReadbacks += f.work.previewReadbacks;
        s.previewBytes += f.work.previewBytes;
        s.busy += f.busy;
        s.stalled += f.stalled;
        if (f.card >= 0) card += f.card, ++cards;
        times.push_back(f.millis);
    };
    if (some)
        std::for_each(some->begin() + ptrdiff_t(std::min(from, some->size())), some->end(), add);
    if (all) std::for_each(all->begin() + ptrdiff_t(std::min(from, all->size())), all->end(), add);
    if (!s.frames) return s;
    const auto n = double(s.frames);
    s.millis /= n;
    s.game /= n;
    s.engine /= n;
    s.wait /= n;
    s.swap /= n;
    s.busy /= n;
    s.stalled /= n;
    if (cards) s.card = card / double(cards);
    // The average of the slowest hundredth.
    std::ranges::sort(times, std::greater());
    // Nearest ranks, counted from the slow end.
    s.p50 = times[times.size() / 2];
    s.p95 = times[times.size() / 20];
    s.p99 = times[times.size() / 100];
    const auto few = std::max<size_t>(1, times.size() / 100);
    for (size_t i = 0; i < few; ++i)
        s.slow += times[i] / double(few);
    // A display that waits shows a late frame one whole picture later, so what fills a picture is
    // enough.
    const double full = s.wanted > 0 ? std::min(s.wanted * 0.9, s.millis * 0.8) : s.millis * 0.8;
    if (s.wanted > 0 && s.millis <= s.wanted * 1.08)
        s.limit = Limit::Display;
    else if (s.card >= full && s.card >= s.busy && !host.emulated())
        s.limit = Limit::Card;
    else if ((s.card < 0 || host.emulated()) && s.stalled >= s.millis / 2)
        s.limit = Limit::Card, s.likely = true;
    else if (s.busy >= full)
        s.limit = s.game >= s.engine ? Limit::Game : Limit::Engine;
    return s;
}
Monitor::Summary Monitor::summary() const {
    return tape.empty() ? summarize(&recent, nullptr, 0) : summarize(nullptr, &tape, 0);
}
Monitor::Summary Monitor::ask() {
    asked = true;
    return summarize(&recent, nullptr, recent.size() > 60 ? recent.size() - 60 : 0);
}

std::vector<float> Monitor::numbers() const {
    const auto s = summarize(&recent, nullptr, 0);
    const size_t measured = std::min<size_t>(names.size(), 8);
    std::vector<float> all;
    all.reserve(19 + measured * 2 + recent.size() * 9 + 8);
    const auto put = [&](auto... values) { (all.push_back(float(values)), ...); };
    put(s.fps(), s.millis, s.slow, s.game, s.engine, s.card, s.wait, s.limit, s.likely, s.wanted,
        recording, memory(), measured);
    std::array<double, Gauge::Count> parts{};
    size_t cards = 0;
    for (const auto& f : recent)
        if (f.card >= 0) {
            ++cards;
            for (size_t i = 0; i < parts.size(); ++i)
                parts[i] += f.parts[i];
        }
    for (const double part : parts)
        put(cards ? part / double(cards) : 0);
    for (size_t i = 0; i < measured; ++i) {
        double sum = 0;
        for (const auto& f : recent)
            if (i < f.own.size()) sum += f.own[i];
        put(timed[i], recent.empty() ? 0 : sum / double(recent.size()));
    }
    for (const auto& f : recent)
        put(f.millis, f.game, f.engine, f.wait, f.card, f.work.draws, f.work.triangles,
            f.work.uploadBytes, f.compiles);
    // Older hosts stop before a partial row of nine values.
    put(s.p95, s.p99, s.overBudget, s.gc.collections, s.gc.millis, s.gc.allocations, s.swap,
        s.previewReadbacks);
    return all;
}
std::string Monitor::labels() const {
    std::string all;
    for (size_t i = 0; i < names.size() && i < 8; ++i)
        all += names[i] + "\n";
    return all;
}

void Monitor::record(double time) {
    if (!(time > 0 && time <= 600)) throw std::runtime_error("debug.record takes 1 to 600 seconds");
    if (!file.empty()) throw std::runtime_error("the whole run is already being recorded");
    tape.clear();
    marks.clear();
    seconds = time;
    recording = true;
    settling = 0;
    // The first frames after a click are not typical.
    until = Clock::now() +
            std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(time));
    ready = false;
}

std::string Monitor::text() const {
    const auto s = summary();
    std::string out = "Castrel " CASTREL_VERSION " report\n";
    for (const auto& [key, value] : host.device())
        out += key + ": " + value + "\n";
    if (!s.frames) return out + "no frames measured\n";
    out += "frames: " + std::to_string(s.frames) + ", " + format("%.1f", s.fps()) +
           " fps, average " + millis(s.millis) + " ms, slowest 1% " + millis(s.slow) + " ms";
    if (s.wanted > 0) out += ", wanted " + millis(s.wanted) + " ms";
    out += "\nframe times in ms, p50 " + millis(s.p50) + ", p95 " + millis(s.p95) + ", p99 " +
           millis(s.p99);
    if (s.wanted > 0)
        out += ", " + std::to_string(s.overBudget) + " over budget, " +
               std::to_string(s.gcOverBudget) + " of them with GC";
    out += "\ngame " + millis(s.game) + " ms, engine " + millis(s.engine) + " ms, waiting " +
           millis(s.wait) + " ms, GPU " +
           (s.card < 0 ? std::string("not available") : millis(s.card) + " ms") + "\n";
    out += "present averaged " + millis(s.swap) + " ms, longest " + millis(s.maxSwap) + " ms\n";
    out += std::to_string(s.gc.allocations) + " allocations, " + std::to_string(s.gc.collections) +
           " collections, " + std::to_string(s.gc.reclaimed) + " objects reclaimed\n";
    out += "GC paused for " + format("%.3f", s.gc.millis) + " ms across " +
           std::to_string(s.gcFrames) + " frames, most in one frame " +
           format("%.3f", s.maxFrameGC) + " ms\n";
    if (s.sweep > 0) out += "incremental sweeping took " + format("%.3f", s.sweep) + " ms\n";
    if (s.previewReadbacks)
        out += std::to_string(s.previewReadbacks) + " preview readbacks, " +
               bytes(double(s.previewBytes)) + "\n";
    out += "processor worked " + millis(s.busy) + " ms, the graphics driver held it for " +
           millis(s.stalled) + " ms\n";
    std::array<double, Gauge::Count> parts{};
    Work work;
    size_t cards = 0, late = 0;
    std::vector<double> sums(names.size()), times, games, engines, waits, cardTimes;
    const auto add = [&](const Frame& f) {
        if (f.card >= 0) {
            ++cards;
            cardTimes.push_back(f.card);
            for (size_t i = 0; i < parts.size(); ++i)
                parts[i] += f.parts[i];
        }
        work.draws += f.work.draws;
        work.triangles += f.work.triangles;
        work.uploadBytes += f.work.uploadBytes;
        late += f.wanted > 0 && f.millis > f.wanted * 1.5;
        for (size_t i = 0; i < f.own.size(); ++i)
            sums[i] += f.own[i];
        times.push_back(f.millis);
        games.push_back(f.game);
        engines.push_back(f.engine);
        waits.push_back(f.wait);
    };
    const bool whole = !tape.empty();
    if (whole)
        std::ranges::for_each(tape, add);
    else
        std::ranges::for_each(recent, add);
    const auto n = double(s.frames);
    std::string split;
    for (size_t i = 0; i < parts.size() && cards; ++i)
        if (parts[i] / double(cards) >= 0.05)
            split += (split.empty() ? "GPU parts: " : ", ") + std::string(Gauge::names[i]) + " " +
                     millis(parts[i] / double(cards)) + " ms";
    if (!split.empty()) out += split + "\n";
    out += std::string("limited by: ") + verdict(s) + "\n";
    if (s.wanted > 0) out += "late frames: " + std::to_string(late) + "\n";
    out += "per frame: " + amount(double(work.draws) / n) + " draws, " +
           amount(double(work.triangles) / n) + " triangles, " +
           bytes(double(work.uploadBytes) / n) +
           " of images sent\nmemory: " + bytes(double(memory())) + ", images on the GPU " +
           bytes(double(host.images())) + "\n";
    for (size_t i = 0; i < names.size(); ++i)
        out +=
            names[i] + ": " + (timed[i] ? millis(sums[i] / n) + " ms" : amount(sums[i] / n)) + "\n";
    for (const auto& w : host.warnings())
        out += "warning: " + w + "\n";
    if (whole) {
        const double usual = middle(times), game = middle(games), engine = middle(engines),
                     wait = middle(waits), card = middle(cardTimes);
        std::vector<const Frame*> worst;
        for (const auto& f : tape)
            if (f.millis > usual * 1.5) worst.push_back(&f);
        std::ranges::sort(worst, std::greater(), &Frame::millis);
        if (worst.size() > 10) worst.resize(10);
        for (const auto* f : worst) {
            out += "slow frame " + std::to_string(f - tape.data()) + ": " +
                   millis(f->millis) + " ms";
            for (const auto& reason : reasons(*f, game, engine, card, wait))
                out += ", " + reason;
            out += "\n";
        }
    }
    for (const auto& message : host.messages())
        out += "driver: " + message + "\n";
    return out;
}
std::string Monitor::json() const {
    const auto s = summary();
    Json root;
    root["castrel"] = CASTREL_VERSION;
    root["report"] = 1;
    for (const auto& [key, value] : host.device())
        root["device"][key] = value;
    root["warnings"] = host.warnings();
    root["driverMessages"] = host.messages();
    root["memory"] = {{"process", memory()}, {"images", host.images()}};
    const auto known = [](double value) {
        return value < 0 ? Json(nullptr) : Json(rounded(value));
    };
    root["summary"] = {{"frames", s.frames},
                       {"fps", rounded(s.fps())},
                       {"millis", rounded(s.millis)},
                       {"slowest1Percent", rounded(s.slow)},
                       {"p50", rounded(s.p50)},
                       {"p95", rounded(s.p95)},
                       {"p99", rounded(s.p99)},
                       {"wanted", rounded(s.wanted)},
                       {"overBudget", s.overBudget},
                       {"gcOverBudget", s.gcOverBudget},
                       {"game", rounded(s.game)},
                       {"engine", rounded(s.engine)},
                       {"wait", rounded(s.wait)},
                       {"swapMillis", rounded(s.swap)},
                       {"maxSwapMillis", rounded(s.maxSwap)},
                       {"allocations", s.gc.allocations},
                       {"collections", s.gc.collections},
                       {"reclaimed", s.gc.reclaimed},
                       {"gcFrames", s.gcFrames},
                       {"gcMillis", s.gc.millis},
                       {"gcMarkMillis", s.gc.mark},
                       {"gcCleanupMillis", s.gc.cleanup},
                       {"gcSweepMillis", s.sweep},
                       {"maxFrameGcMillis", s.maxFrameGC},
                       {"previewReadbacks", s.previewReadbacks},
                       {"previewBytes", s.previewBytes},
                       {"gpu", known(s.card)},
                       {"working", rounded(s.busy)},
                       {"stalled", rounded(s.stalled)},
                       {"limitedBy", verdict(s)}};
    root["measures"] = Json::array();
    for (size_t i = 0; i < names.size(); ++i)
        root["measures"].push_back({{"name", names[i]}, {"unit", timed[i] ? "ms" : "count"}});
    auto columns = Json::array({"millis", "game", "engine", "wait", "working", "stalled", "gpu"});
    for (const char* part : Gauge::names)
        columns.push_back(std::string("gpu.") + part);
    for (const char* name : {"draws", "triangles", "uploads", "uploadBytes", "readbacks",
                             "shadersCompiled", "compileMillis", "memoryCleaned", "wanted",
                             "overBudget", "swapMillis", "allocations", "heapObjects", "collections",
                             "reclaimed", "gcMillis", "gcMarkMillis", "gcCleanupMillis",
                             "previewReadbacks", "previewBytes", "gcSweepMillis"})
        columns.push_back(name);
    root["columns"] = columns;
    root["frames"] = Json::array();
    std::vector<double> times, games, engines, waits, cards;
    for (const auto& f : tape) {
        auto line =
            Json::array({rounded(f.millis), rounded(f.game), rounded(f.engine), rounded(f.wait),
                         rounded(f.busy), rounded(f.stalled), known(f.card)});
        for (const double part : f.parts)
            line.push_back(rounded(part));
        for (const uint64_t value : {f.work.draws, f.work.triangles, f.work.uploads,
                                     f.work.uploadBytes, f.work.readbacks, f.compiles})
            line.push_back(value);
        line.push_back(rounded(f.compiling));
        line.push_back(f.gc.collections > 0);
        line.push_back(rounded(f.wanted));
        line.push_back(f.overBudget());
        line.push_back(rounded(f.swap));
        for (const uint64_t value : {f.gc.allocations, f.heapObjects, f.gc.collections, f.gc.reclaimed})
            line.push_back(value);
        for (const double value : {f.gc.millis, f.gc.mark, f.gc.cleanup})
            line.push_back(value);
        line.push_back(f.work.previewReadbacks);
        line.push_back(f.work.previewBytes);
        line.push_back(f.sweep);
        for (size_t i = 0; i < names.size(); ++i)
            line.push_back(i < f.own.size() ? rounded(f.own[i]) : 0);
        root["frames"].push_back(std::move(line));
        times.push_back(f.millis);
        games.push_back(f.game);
        engines.push_back(f.engine);
        waits.push_back(f.wait);
        if (f.card >= 0) cards.push_back(f.card);
    }
    root["marks"] = Json::array();
    // A pause leaves gaps in the numbers used by the GPU. Reports index the rows we kept.
    for (const auto& m : marks) {
        const auto at = std::ranges::lower_bound(tape, m.frame, {}, &Frame::number);
        if (at != tape.end())
            root["marks"].push_back({{"frame", at - tape.begin()}, {"text", m.text}});
    }
    root["slowFrames"] = Json::array();
    const double usual = middle(times), game = middle(games), engine = middle(engines),
                 wait = middle(waits), card = middle(cards);
    std::vector<const Frame*> worst;
    for (const auto& f : tape)
        if (f.millis > usual * 1.5) worst.push_back(&f);
    std::ranges::sort(worst, std::greater(), &Frame::millis);
    if (worst.size() > 10) worst.resize(10);
    for (const auto* f : worst)
        root["slowFrames"].push_back({{"frame", f - tape.data()},
                                      {"millis", rounded(f->millis)},
                                      {"causes", reasons(*f, game, engine, card, wait)}});
    return root.dump(-1, ' ', false, Json::error_handler_t::replace) + "\n";
}
void Monitor::save() {
    const auto summary = text(), data = json();
    std::string name = file;
    if (name.empty()) {
        char stamp[32];
        const auto now = std::time(nullptr);
        std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&now));
        name = std::string("castrel-report-") + stamp + ".json";
    }
    std::cerr << summary << std::flush;
    if (file.empty() && host.share(name, data, summary)) {
        note = "SHARED";
    } else {
        std::ofstream output(name, std::ios::binary);
        output << data;
        if (!output.flush()) {
            note = "CANNOT SAVE";
            std::cerr << "cannot save " << name << std::endl;
        } else {
            note = "SAVED";
            std::cerr << "Report: " << name << std::endl;
        }
    }
    if (file.empty() && host.copy(summary.c_str())) note += ", COPIED";
    noted = 300;
}
void Monitor::finish() {
    if (file.empty() || std::exchange(saved, true)) return;
    save();
}

// The panel. Everything is measured in units, which grow with the canvas.
Monitor::Area Monitor::area() const {
    if (recording) return {4. * unit, 4. * unit, 66. * unit, double(row + 4) * unit};
    return {4. * unit, 4. * unit, double(width0) * unit,
            (50. + double(lines.size() + 1) * row) * unit};
}
Monitor::Area Monitor::button(int index) const {
    const auto a = area();
    const double w = (index ? 14. : 68.) * unit;
    return {a.x + (index ? a.w - w : 0), a.y + a.h - 14. * unit, w, 14. * unit};
}
void Monitor::press(int index) {
    if (index == 0 && file.empty()) record(10);
    if (index == 1) open = false;
}
void Monitor::update(Input& input, int w, int h, bool again) {
    if (!enabled) return;
    ++tick;
    unit = std::max(1, std::min(w, h) / 240);
    if (!again)
        for (size_t i = 0; i < claimed.size(); ++i)
            if (std::exchange(ended[i], false)) claimed[i] = false;
    if (input.hit.contains("f3") && !again) open = !open;
    const auto follow = [&](size_t slot, bool holds, double x, double y) {
        const bool began = holds && !down[slot];
        if (down[slot] && !holds) ended[slot] = true;
        down[slot] = holds;
        if (!began) return;
        ended[slot] = false;
        claimed[slot] = open && !recording && area().holds(x, y);
        for (int i = 0; claimed[slot] && i < 2; ++i)
            if (button(i).holds(x, y)) press(i);
    };
    int fingers = 0;
    for (size_t i = 0; i < input.touches.size(); ++i) {
        auto& t = input.touches[i];
        if (!down[i]) starts[i] = {t.position.x, t.position.y};
        follow(i, t.held || (t.pressed && !again), t.position.x, t.position.y);
        if (t.held &&
            std::hypot(t.position.x - starts[i].first, t.position.y - starts[i].second) > 20 * unit)
            tapping = false;
        fingers += t.held;
    }
    if (fingers && !held) {
        tapping = true;
        four = false;
        touchedAt = tick;
    }
    if (fingers > 4 || tick - touchedAt > 30) tapping = false;
    four |= fingers == 4;
    if (!fingers && held && std::exchange(tapping, false) && four) open = !open;
    held = fingers;
    if (!input.touchMouse) follow(mouse, input.keys.contains("mouse1"), input.x, input.y);
}
bool Monitor::blocks(const Input& input, const std::string& key) const {
    if (!enabled) return false;
    if (key == "f3") return true;
    return key == "mouse1" &&
           (claimed[mouse] || (input.touchMouse && std::ranges::any_of(claimed, std::identity())));
}
void Monitor::draw(castrel::Canvas& canvas) {
    if (noted) --noted;
    const double u = unit;
    const auto fill = [&](Area a, uint32_t rgb, double alpha = 1, double radius = 0) {
        canvas.rect(a.x, a.y, a.w, a.h, radius, rgb, alpha);
    };
    const auto write = [&](const std::string& text, double x, double y, uint32_t rgb) {
        for (const char c : text) {
            for (const auto& b : glyphBoxes(uint8_t(c)))
                canvas.rect(x + u * b.x, y + u * b.y, u * b.w, u * b.h, 0, rgb, 1);
            x += letter * u;
        }
    };
    const auto a = area();
    fill(a, back, 0.9, 2 * u);
    if (recording) {
        fill({a.x + 4 * u, a.y + 4 * u, 6 * u, 6 * u}, bad, 1, 3 * u);
        const double rest = std::max(0., since(Clock::now(), until) / 1000);
        return write("REC " + format("%.0f", std::ceil(rest)) + " S", a.x + 14 * u, a.y + 4 * u,
                     ink);
    }
    const auto s = summarize(&recent, nullptr, 0);
    // Numbers that change in every frame are hard to read.
    if (lines.empty() || --age <= 0) {
        age = 20;
        const auto last = recent.empty() ? Frame{} : recent.back();
        lines = {"FPS " + format("%.1f", s.fps()) + "  AVG " + millis(s.millis) + "  1% " +
                     millis(s.slow),
                 "GAME " + millis(s.game) + "  ENGINE " + millis(s.engine),
                 "GPU " + (s.card < 0 ? std::string("NOT AVAILABLE") : millis(s.card)) + "  WAIT " +
                     millis(s.wait),
                 "DRAWS " + amount(double(last.work.draws)) + "  TRIS " +
                     amount(double(last.work.triangles)),
                 "SENT " + bytes(double(last.work.uploadBytes)) + "  MEM " +
                     bytes(double(memory())),
                 "P95 " + millis(s.p95) + "  P99 " + millis(s.p99),
                 "GC " + amount(double(s.gc.collections)) + "  MAX " + format("%.2f", s.maxFrameGC) +
                     " MS",
                 std::string("LIMIT: ") + (s.frames < 30 ? "MEASURING" : verdict(s))};
        for (size_t i = 0; i < names.size() && i < 6; ++i) {
            const double value = i < last.own.size() ? last.own[i] : 0;
            lines.push_back(names[i].substr(0, 16) + " " +
                            (timed[i] ? millis(value) + " MS" : amount(value)));
        }
    }
    double y = a.y + 4 * u;
    for (size_t i = 0; i < lines.size(); ++i, y += row * u)
        write(lines[i], a.x + 4 * u, y, i == 7 ? accent : i > 7 ? dim : ink);
    // One bar for each frame. The line is the time that a frame may take.
    const double tall = 28 * u, floor = y + 2 * u + tall, wide = (width0 - 8.) / double(shown) * u;
    const double top = std::max(s.wanted * 2, 33.4);
    fill({a.x + 4 * u, y + 2 * u, (width0 - 8.) * u, tall}, edge, 0.4);
    for (size_t i = 0; i < recent.size(); ++i) {
        const double h = std::min(1., recent[i].millis / top) * tall;
        const double budget = recent[i].wanted > 0 ? recent[i].wanted : s.millis;
        const bool late = recent[i].millis > budget * 1.5;
        fill({a.x + 4 * u + double(i + shown - recent.size()) * wide, floor - h,
              std::max(wide * 0.8, 0.5), h},
             late ? bad : good);
    }
    if (s.wanted > 0)
        fill({a.x + 4 * u, floor - s.wanted / top * tall, (width0 - 8.) * u, 0.5 * u}, accent, 0.8);
    const auto start = button(0), shut = button(1);
    if (file.empty()) {
        fill({start.x + 4 * u, start.y + 4 * u, 6 * u, 6 * u}, bad, 1, 3 * u);
        write(noted ? note : "RECORD 10 S", start.x + 14 * u, start.y + 4 * u, noted ? good : ink);
    } else {
        write("RECORDING THE RUN", start.x + 4 * u, start.y + 4 * u, dim);
    }
    write("X", shut.x + 4 * u, shut.y + 4 * u, ink);
}
} // namespace rook
