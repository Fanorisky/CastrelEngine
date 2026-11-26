#include "audio.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>
#ifdef __EMSCRIPTEN__
#include <cstring>
#include <vorbis/vorbisfile.h>
#else
#include "decoder.hpp"
#endif
#include <stdexcept>
#include <thread>

namespace rook {
namespace {
#ifdef __EMSCRIPTEN__
bool decodeWebWav(const std::filesystem::path& path, Audio::Source& source) {
    SDL_AudioSpec spec{};
    Uint8* wavBuf = nullptr;
    Uint32 wavLen = 0;
    if (!SDL_LoadWAV(path.c_str(), &spec, &wavBuf, &wavLen)) return false;
    std::unique_ptr<Uint8, decltype(&SDL_free)> raw(wavBuf, SDL_free);
    if (spec.channels < 1 || spec.channels > 2 || spec.freq < 1000 || spec.freq > 384000)
        throw std::runtime_error("expected mono or stereo WAV or Ogg Vorbis: " + path.string());
    SDL_AudioSpec dst = spec;
    dst.format = SDL_AUDIO_F32;
    Uint8* dstBuf = nullptr;
    int dstLen = 0;
    if (!SDL_ConvertAudioSamples(&spec, raw.get(), int(wavLen), &dst, &dstBuf, &dstLen))
        throw std::runtime_error("cannot convert WAV audio: " + path.string());
    std::unique_ptr<Uint8, decltype(&SDL_free)> converted(dstBuf, SDL_free);
    size_t sampleCount = size_t(dstLen) / sizeof(float);
    int64_t frameCount = int64_t(sampleCount / size_t(spec.channels));
    if (frameCount < 1 || sampleCount > 32 * 1024 * 1024)
        throw std::runtime_error("invalid WAV clip length: " + path.string());
    source.channels = spec.channels;
    source.frequency = spec.freq;
    source.frames = frameCount;
    source.samples.resize(sampleCount);
    std::memcpy(source.samples.data(), converted.get(), sampleCount * sizeof(float));
    return true;
}

bool decodeWebOgg(const std::filesystem::path& path, Audio::Source& source) {
    OggVorbis_File vf{};
    if (ov_fopen(path.c_str(), &vf) != 0) return false;
    struct Guard {
        OggVorbis_File* file;
        ~Guard() { ov_clear(file); }
    } guard{&vf};
    const vorbis_info* info = ov_info(&vf, -1);
    if (!info || info->channels < 1 || info->channels > 2 || info->rate < 1000 ||
        info->rate > 384000)
        throw std::runtime_error("expected mono or stereo WAV or Ogg Vorbis: " + path.string());
    source.channels = info->channels;
    source.frequency = int(info->rate);
    source.samples.clear();
    int section = 0;
    float** pcm = nullptr;
    while (true) {
        long n = ov_read_float(&vf, &pcm, 4096, &section);
        if (n == 0) break;
        if (n < 0) throw std::runtime_error("truncated Ogg Vorbis clip: " + path.string());
        if (source.samples.size() + size_t(n) * size_t(info->channels) > 32 * 1024 * 1024)
            throw std::runtime_error("audio clip too large: " + path.string());
        for (long i = 0; i < n; ++i)
            for (int c = 0; c < info->channels; ++c)
                source.samples.push_back(pcm[c][i]);
    }
    source.frames = int64_t(source.samples.size() / size_t(info->channels));
    if (source.frames < 1)
        throw std::runtime_error("empty Ogg Vorbis clip: " + path.string());
    return true;
}
#else
std::unique_ptr<Decoder> open(const std::filesystem::path& path) {
#ifdef CASTREL_AUDIO_VORBISFILE
    return openVorbisfile(path);
#else
    return openSndfile(path);
#endif
}
#endif

void range(double v, double min, double max, const char* message) {
    if (!(v >= min && v <= max)) throw std::runtime_error(message);
}
constexpr int musicBus = 1;
constexpr size_t block = 1024;

// A low-pass filter of the second order for two channels.
struct Muffle {
    double cutoff = 0;
    std::array<double, 5> k{};
    std::array<std::array<double, 2>, 2> memory{};

    void set(double hz) {
        range(hz, 0, 20000, "a low-pass filter needs 20 to 20000 Hz, or 0");
        if (hz > 0 && hz < 20) throw std::runtime_error("a low-pass filter needs 20 to 20000 Hz, or 0");
        cutoff = hz;
        if (!hz) return void(memory = {});
        const double w = 6.283185307179586 * hz / Audio::rate, c = std::cos(w),
                     alpha = std::sin(w) / std::sqrt(2.), scale = 1 / (1 + alpha);
        k = {(1 - c) / 2 * scale, (1 - c) * scale, (1 - c) / 2 * scale, -2 * c * scale,
             (1 - alpha) * scale};
    }
    void apply(std::span<float> sound) {
        for (size_t i = 0; i < sound.size(); ++i) {
            auto& m = memory[i % 2];
            const double in = sound[i], out = k[0] * in + m[0];
            m[0] = k[1] * in - k[3] * out + m[1];
            m[1] = k[2] * in - k[4] * out;
            sound[i] = float(out);
        }
    }
};

// Echoes of a room: delay lines that feed themselves, then filters that blur them.
struct Room {
    struct Line {
        std::vector<float> data;
        size_t at = 0;
        float low = 0;
        explicit Line(int length) : data(size_t(length)) {}
        float comb(float in, float feedback, float damping) {
            const float out = data[at];
            low = out * (1 - damping) + low * damping;
            data[at] = in + low * feedback;
            if (++at == data.size()) at = 0;
            return out;
        }
        float spread(float in) {
            const float held = data[at];
            data[at] = in + held * 0.5f;
            if (++at == data.size()) at = 0;
            return held - in;
        }
    };
    struct Side {
        std::vector<Line> combs, spreads;
        explicit Side(int offset) {
            for (int n : {1215, 1293, 1390, 1476, 1548, 1623, 1695, 1760})
                combs.emplace_back(n + offset);
            for (int n : {605, 480, 371, 245})
                spreads.emplace_back(n + offset);
        }
        float next(float in, float feedback, float damping) {
            float out = 0;
            for (auto& line : combs)
                out += line.comb(in, feedback, damping);
            for (auto& line : spreads)
                out = line.spread(out);
            return out;
        }
    };
    std::array<Side, 2> sides{Side(0), Side(25)};
    float feedback = 0.84f, damping = 0.2f, level = 0;
    bool quiet = true;

    void render(std::span<const float> input, std::span<float> output) {
        const auto loud = [](float s) { return std::abs(s) > 1e-6f; };
        if (quiet && std::ranges::none_of(input, loud)) return;
        float peak = 0;
        for (size_t i = 0; i < input.size(); i += 2) {
            const float in = (input[i] + input[i + 1]) * 0.015f + 1e-20f;
            for (size_t side = 0; side < 2; ++side) {
                const float wet = sides[side].next(in, feedback, damping);
                peak = std::max(peak, std::abs(wet));
                output[i + side] += wet * level * 3;
            }
        }
        quiet = peak < 1e-6f;
    }
};

struct Ear {
    std::array<double, 3> position{}, right{1, 0, 0};
};
struct Space {
    std::array<double, 3> position{};
    double closest = 1, farthest = 1;
    bool heard = false;
    std::array<double, 2> gains{};

    double volume(double distance) const {
        if (distance <= closest) return 1;
        if (distance >= farthest) return 0;
        return closest / distance * (farthest - distance) / (farthest - closest);
    }
    std::array<double, 2> hear(const Ear& ear) const {
        double distance = 0, side = 0;
        for (size_t i = 0; i < 3; ++i) {
            const double d = position[i] - ear.position[i];
            distance += d * d;
            side += d * ear.right[i];
        }
        distance = std::sqrt(distance);
        const double pan = distance ? side / std::max(distance, closest) * 0.85 : 0, all = volume(distance);
        return {all * std::min(1., 1 - pan), all * std::min(1., 1 + pan)};
    }
};

#ifdef __EMSCRIPTEN__
struct Stream {
    explicit Stream(const Audio::Source&) {}
    const float* at(int64_t, int) { return nullptr; }
};
#else
struct Stream {
    std::unique_ptr<Decoder> file;
    std::array<float, 8192> block{};
    int64_t first = 0, end = 0;
    explicit Stream(const Audio::Source& source) {
        file = open(source.path);
        if (file->frames != source.frames || file->channels != source.channels ||
            file->frequency != source.frequency)
            throw std::runtime_error("music changed, reload it");
    }
    const float* at(int64_t index, int channels) {
        if (index < first || index >= end) {
            if (index != end && !file->seek(index)) return nullptr;
            first = index;
            end = first + file->read(block.data(), int64_t(block.size()) / channels);
            if (end <= first) return nullptr;
        }
        return block.data() + (index - first) * channels;
    }
};
#endif

struct Voice {
    int64_t id = 0;
    Audio::Clip source;
    std::unique_ptr<Stream> stream;
    double cursor = 0, gain = 1, pitch = 1, pan = 0;
    double target = 1, remaining = 0;
    bool loop = false, paused = false, stopAtEnd = false;
    int bus = 2;
    Muffle muffle;
    double send = 0;
    std::optional<Space> space;

    void advance(double seconds) {
        if (remaining > 0) {
            double span = std::min(seconds, remaining);
            gain += (target - gain) * (span / remaining);
            remaining -= span;
            if (remaining <= 1.e-10) {
                gain = target;
                remaining = 0;
                if (stopAtEnd) {
                    id = 0;
                    return;
                }
            }
        }
        cursor += seconds * source->frequency * pitch;
        if (cursor >= source->frames) {
            if (loop)
                cursor = std::fmod(cursor, double(source->frames));
            else
                id = 0;
        }
    }
    const float* sample(int64_t index) {
        if (index >= source->frames) index = loop ? 0 : source->frames - 1;
        if (stream) return stream->at(index, source->channels);
        return source->samples.data() + index * source->channels;
    }
    void render(std::span<float> output, double busGain) {
        double left = busGain * std::min(1., 1 - pan);
        double right = busGain * std::min(1., 1 + pan);
        int channel = source->channels - 1;
        for (size_t i = 0; i < output.size() && id; i += 2) {
            auto index = int64_t(cursor);
            auto fraction = float(cursor - index);
            auto* current = sample(index);
            if (!current) {
                id = 0;
                break;
            }
            float l = current[0], r = current[channel];
            if (fraction) {
                auto* next = sample(index + 1);
                if (!next) {
                    id = 0;
                    break;
                }
                l += fraction * (next[0] - l);
                r += fraction * (next[channel] - r);
            }
            output[i] += float(l * left * gain);
            output[i + 1] += float(r * right * gain);
            advance(1. / Audio::rate);
        }
    }
};
} // namespace

struct Audio::Mixer {
    struct Bus {
        double gain = 1;
        bool paused = false;
        int limit = 0, priority = 0;
        double send = 0;
        Muffle muffle;
        int by = -1;
        double level = 1, seconds = 0, ducked = 1;
    };
    std::vector<Bus> buses{4};
    Ear ear;
    std::unique_ptr<Room> room;
    std::array<Voice, capacity> voices;
    std::mutex guard;
    bool held = false, muted = false;
    bool headless, attempted = false, initialized = false;
    SDL_AudioStream* stream = nullptr;
    int64_t next = 1;
#ifndef __EMSCRIPTEN__
    std::jthread producer;
#endif

    explicit Mixer(bool silent) : headless(silent) {}
    ~Mixer() {
#ifndef __EMSCRIPTEN__
        if (producer.joinable()) {
            producer.request_stop();
            producer.join();
        }
#endif
        if (stream) SDL_DestroyAudioStream(stream);
        if (initialized) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
#ifdef __EMSCRIPTEN__
    static void SDLCALL webAudioCallback(void* userdata, SDL_AudioStream* audioStream,
                                         int additionalAmount, int /*totalAmount*/) {
        auto* self = static_cast<Mixer*>(userdata);
        if (additionalAmount <= 0) return;
        int floats = (additionalAmount + int(sizeof(float)) - 1) / int(sizeof(float));
        if (floats % 2) ++floats;
        std::array<float, 1024> output;
        while (floats > 0) {
            int chunk = std::min<int>(floats, int(output.size()));
            self->mix(std::span<float>(output.data(), size_t(chunk)));
            if (!SDL_PutAudioStreamData(audioStream, output.data(), chunk * int(sizeof(float))))
                break;
            floats -= chunk;
        }
    }
#endif
    void openDevice() {
        if (headless || attempted) return;
        attempted = true;
        SDL_AudioSpec spec{};
        spec.freq = rate;
        spec.format = SDL_AUDIO_F32;
        spec.channels = 2;
        initialized = SDL_InitSubSystem(SDL_INIT_AUDIO);
        if (initialized)
#ifdef __EMSCRIPTEN__
            stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                               webAudioCallback, this);
#else
            stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr,
                                               nullptr);
#endif
        if (!stream) {
            SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "Using the simulation clock: %s", SDL_GetError());
            return;
        }
        if (!SDL_ResumeAudioStreamDevice(stream)) {
            SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "Using the simulation clock: %s", SDL_GetError());
            SDL_DestroyAudioStream(stream);
            stream = nullptr;
            return;
        }
        if (muted) SDL_SetAudioStreamGain(stream, 0);
#ifndef __EMSCRIPTEN__
        // Queue small blocks. File reads and resampling never run in the device callback.
        producer = std::jthread([this](std::stop_token stop) {
            std::array<float, 1024> output;
            while (!stop.stop_requested()) {
                if (SDL_GetAudioStreamAvailable(stream) >= int(sizeof(output) * 2)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(3));
                    continue;
                }
                mix(output);
                if (!SDL_PutAudioStreamData(stream, output.data(), int(sizeof(output)))) break;
            }
        });
#endif
    }
    bool audible(const Voice& v) const {
        return v.id && !held && !v.paused && !buses[0].paused && !buses[v.bus].paused;
    }
    void mix(std::span<float> output) {
        std::lock_guard lock(guard);
        std::fill(output.begin(), output.end(), 0);
        for (size_t i = 0; i < output.size(); i += block)
            mixBlock(output.subspan(i, std::min(block, output.size() - i)));
        for (auto& s : output)
            s = std::clamp(s, -1.f, 1.f);
    }
    double loudness(int bus) const {
        return buses[0].gain * (bus ? buses[size_t(bus)].gain * buses[size_t(bus)].ducked : 1);
    }
    void duck(double seconds) {
        for (auto& bus : buses) {
            if (bus.by < 0) continue;
            const bool busy = std::ranges::any_of(voices, [&](const Voice& v) {
                return v.bus == bus.by && audible(v);
            });
            const double target = busy ? bus.level : 1, step = bus.seconds > 0
                             ? (1 - bus.level) * seconds / bus.seconds : 1;
            bus.ducked += std::clamp(target - bus.ducked, -step, step);
        }
    }
    void mixBlock(std::span<float> output) {
        std::array<float, block> voice, group, echo;
        const auto part = [&](auto& data) { return std::span<float>(data).first(output.size()); };
        const auto clear = [&](auto& data) { std::ranges::fill(part(data), 0.f); };
        duck(double(output.size()) / 2 / rate);
        clear(echo);
        for (size_t b = 0; b < buses.size(); ++b) {
            auto& bus = buses[b];
            const bool filtered = bus.muffle.cutoff > 0;
            if (filtered) clear(group);
            const auto target = filtered ? part(group) : output;
            for (auto& v : voices) {
                if (size_t(v.bus) != b || !audible(v)) continue;
                const double gain = loudness(v.bus), send = room ? std::min(1., v.send + bus.send) : 0;
                if (!v.muffle.cutoff && !v.space && !send) {
                    v.render(target, gain);
                } else {
                    clear(voice);
                    const auto sound = part(voice);
                    v.render(sound, gain);
                    if (v.muffle.cutoff) v.muffle.apply(sound);
                    if (v.space) carry(*v.space, sound);
                    for (size_t i = 0; i < sound.size(); ++i) {
                        target[i] += sound[i];
                        echo[i] += sound[i] * float(send);
                    }
                }
                if (!v.id) v = {};
            }
            if (!filtered) continue;
            bus.muffle.apply(target);
            for (size_t i = 0; i < target.size(); ++i)
                output[i] += target[i];
        }
        if (room && !held && !buses[0].paused) room->render(part(echo), output);
    }
    // Moves to the new loudness within a block, so that quick movements do not click.
    void carry(Space& space, std::span<float> sound) const {
        const auto next = space.hear(ear);
        if (!std::exchange(space.heard, true)) space.gains = next;
        for (size_t i = 0; i < sound.size(); ++i) {
            const double t = double(i / 2 + 1) / double(sound.size() / 2), from = space.gains[i % 2];
            sound[i] *= float(from + (next[i % 2] - from) * t);
        }
        space.gains = next;
    }
    double level(const Voice& v) const {
        if (!audible(v)) return 0;
        double result = v.gain * loudness(v.bus);
        if (v.space) result *= std::ranges::max(v.space->hear(ear));
        return result;
    }
    Bus& bus(int64_t id) {
        if (id < 0 || size_t(id) >= buses.size()) throw std::runtime_error("invalid audio bus");
        return buses[size_t(id)];
    }
    Voice* find(int64_t id) {
        if (id > 0)
            for (auto& v : voices)
                if (v.id == id) return &v;
        return nullptr;
    }
    // Voices with a lower rank are replaced first, then the oldest within a rank.
    int rank(const Voice& v) const {
        if (!v.id) return -1000;
        const int priority = buses[size_t(v.bus)].priority * 4;
        if (v.bus == musicBus) return priority + 3;
        return priority + (v.loop || v.stream ? 2 : 1);
    }
    int64_t start(Clip source, double gain, bool loop, int bus) {
        openDevice();
        Voice v;
        if (source->streaming) v.stream = std::make_unique<Stream>(*source);
        v.source = std::move(source);
        v.gain = gain;
        v.loop = loop;
        v.bus = bus;
        std::lock_guard lock(guard);
        const int limit = buses[size_t(bus)].limit;
        const bool full = limit && std::ranges::count_if(voices, [&](const Voice& other) {
                              return other.id && other.bus == bus;
                          }) >= limit;
        const auto order = [&](const Voice& other) {
            return std::tuple(full && (!other.id || other.bus != bus), rank(other), other.id);
        };
        auto it = std::ranges::min_element(voices, {}, order);
        v.id = next++;
        *it = std::move(v);
        return it->id;
    }
};

Audio::Audio(bool headless) : mixer(std::make_unique<Mixer>(headless)) {}
Audio::~Audio() = default;
Audio::Clip Audio::decode(const std::filesystem::path& path, bool streaming) {
#ifdef __EMSCRIPTEN__
    (void)streaming;
    auto source = std::make_shared<Source>();
    source->path = path;
    source->streaming = false;
    if (!decodeWebWav(path, *source) && !decodeWebOgg(path, *source))
        throw std::runtime_error("cannot read WAV or Ogg Vorbis: " + path.string());
    return source;
#else
    auto file = open(path);
    auto source = std::make_shared<Source>();
    source->path = path;
    source->streaming = streaming;
    source->channels = file->channels;
    source->frequency = file->frequency;
    source->frames = file->frames;
    if (!streaming) {
        if (file->frames * file->channels > 32 * 1024 * 1024)
            throw std::runtime_error("audio clip too large, open as streaming music");
        source->samples.resize(size_t(file->frames) * file->channels);
        if (file->read(source->samples.data(), file->frames) != file->frames)
            throw std::runtime_error("corrupt or truncated audio clip: " + path.string());
    }
    return source;
#endif
}

const Audio::Clip& Audio::get(int64_t id) const {
    if (id <= 0 || uint64_t(id) > sources.size() || !sources[id - 1])
        throw std::runtime_error("invalid sound handle");
    return sources[id - 1];
}
int64_t Audio::store(Clip clip, int64_t replace) {
    if (replace) {
        get(replace);
        sources[replace - 1] = std::move(clip);
        return replace;
    }
    sources.push_back(std::move(clip));
    return int64_t(sources.size());
}
void Audio::release(int64_t id) {
    get(id);
    sources[id - 1].reset();
}
double Audio::duration(int64_t id) const {
    auto& clip = get(id);
    return double(clip->frames) / clip->frequency;
}
int64_t Audio::play(int64_t handle, double gain, bool loop, int64_t bus) {
    range(gain, 0, 1, "volume must be 0..1");
    mixer->bus(bus);
    return mixer->start(get(handle), gain, loop, int(bus));
}
void Audio::tone(double hz, double seconds) {
    range(hz, 10, 20000, "invalid tone frequency");
    if (!(seconds > 0 && seconds <= 10)) throw std::runtime_error("invalid tone duration");
    if (mixer->headless) return;
    auto clip = std::make_shared<Source>();
    clip->channels = 1;
    clip->frames = std::max<int64_t>(1, int64_t(rate * seconds));
    clip->samples.resize(clip->frames);
    for (int64_t i = 0; i < clip->frames; ++i) {
        double envelope = std::min(1., double(i) / 100) * (1. - double(i) / clip->frames);
        clip->samples[i] = float(std::sin(6.283185307179586 * hz * double(i) / rate) * envelope);
    }
    mixer->start(std::move(clip), 0.2, false, 2);
}
void Audio::control(int64_t id, int64_t parameter, double value) {
    std::lock_guard lock(mixer->guard);
    auto* v = mixer->find(id);
    if (!v) return;
    switch (parameter) {
    case Position:
        v->cursor = std::clamp(value * v->source->frequency, 0., double(v->source->frames - 1));
        break;
    case Gain:
        range(value, 0, 1, "invalid volume");
        v->gain = value;
        v->remaining = 0;
        break;
    case Pitch:
        range(value, 0.125, 8, "invalid pitch");
        v->pitch = value;
        break;
    case Pan:
        range(value, -1, 1, "invalid pan");
        v->pan = value;
        break;
    case Loop:
        v->loop = value != 0;
        break;
    case Pause:
        v->paused = value != 0;
        break;
    case Stop:
        *v = {};
        break;
    case Cutoff:
        v->muffle.set(value);
        break;
    case Send:
        range(value, 0, 1, "reverb must be 0..1");
        v->send = value;
        break;
    default:
        throw std::runtime_error("invalid voice control");
    }
}
double Audio::query(int64_t id, int64_t parameter) {
    std::lock_guard lock(mixer->guard);
    auto* v = mixer->find(id);
    if (!v) return 0;
    switch (parameter) {
    case Position:
        return v->cursor / v->source->frequency;
    case Gain:
        return v->gain;
    case Pitch:
        return v->pitch;
    case Pan:
        return v->pan;
    case Loop:
        return v->loop;
    case Pause:
        return v->paused;
    case Stop:
        return 1;
    case Level:
        return mixer->level(*v);
    case Cutoff:
        return v->muffle.cutoff;
    case Send:
        return v->send;
    default:
        throw std::runtime_error("invalid voice query");
    }
}
void Audio::fade(int64_t id, double target, double seconds, bool stop) {
    range(target, 0, 1, "invalid fade volume");
    range(seconds, 0, 86400, "invalid fade duration");
    std::lock_guard lock(mixer->guard);
    if (auto* v = mixer->find(id)) {
        v->target = target;
        v->remaining = seconds;
        v->stopAtEnd = stop;
        if (seconds == 0) {
            v->gain = target;
            if (stop) *v = {};
        }
    }
}
void Audio::bus(int64_t id, double gain, bool paused) {
    range(gain, 0, 1, "invalid audio bus volume");
    std::lock_guard lock(mixer->guard);
    auto& bus = mixer->bus(id);
    bus.gain = gain;
    bus.paused = paused;
}
int64_t Audio::addBus() {
    std::lock_guard lock(mixer->guard);
    if (mixer->buses.size() >= 32) throw std::runtime_error("a game can have 32 audio buses");
    mixer->buses.emplace_back();
    return int64_t(mixer->buses.size()) - 1;
}
void Audio::tune(int64_t id, int64_t setting, double value) {
    std::lock_guard lock(mixer->guard);
    auto& bus = mixer->bus(id);
    switch (setting) {
    case Limit:
        range(value, 0, capacity, "a bus can limit itself to 32 voices");
        bus.limit = int(value);
        break;
    case Priority:
        range(value, -100, 100, "a priority must be -100..100");
        bus.priority = int(value);
        break;
    case BusCutoff:
        bus.muffle.set(value);
        break;
    case BusSend:
        range(value, 0, 1, "reverb must be 0..1");
        bus.send = value;
        break;
    default:
        throw std::runtime_error("invalid bus setting");
    }
}
void Audio::duck(int64_t id, int64_t by, double level, double seconds) {
    range(level, 0, 1, "a lowered bus needs a volume of 0..1");
    range(seconds, 0, 60, "a bus is lowered within 0..60 seconds");
    std::lock_guard lock(mixer->guard);
    auto& bus = mixer->bus(id);
    mixer->bus(by);
    if (id == by || !id) throw std::runtime_error("this bus cannot be lowered");
    bus.by = int(by);
    bus.level = level;
    bus.seconds = seconds;
}
void Audio::place(int64_t id, std::array<double, 3> position, double closest, double farthest) {
    if (!(closest > 0 && farthest > closest && farthest <= 1e9))
        throw std::runtime_error("a sound needs 0 < near < far");
    for (double v : position)
        range(v, -1e9, 1e9, "invalid sound position");
    std::lock_guard lock(mixer->guard);
    auto* v = mixer->find(id);
    if (!v) return;
    if (!v->space) v->space.emplace();
    v->space->position = position;
    v->space->closest = closest;
    v->space->farthest = farthest;
}
void Audio::listen(std::array<double, 3> position, std::array<double, 3> right) {
    for (double v : position)
        range(v, -1e9, 1e9, "invalid listener position");
    const double length = std::hypot(right[0], right[1], right[2]);
    range(length, 1e-9, 1e9, "invalid listener direction");
    for (double& v : right)
        v /= length;
    std::lock_guard lock(mixer->guard);
    mixer->ear = {position, right};
}
void Audio::reverb(double size, double damping, double level) {
    range(size, 0, 1, "a room needs a size of 0..1");
    range(damping, 0, 1, "a room needs a damping of 0..1");
    range(level, 0, 1, "reverb must be 0..1");
    std::lock_guard lock(mixer->guard);
    if (!mixer->room) mixer->room = std::make_unique<Room>();
    mixer->room->feedback = float(0.7 + 0.28 * size);
    mixer->room->damping = float(0.4 * damping);
    mixer->room->level = float(level);
}
void Audio::mute(bool on) {
    std::lock_guard lock(mixer->guard);
    mixer->muted = on;
    if (mixer->stream) SDL_SetAudioStreamGain(mixer->stream, on ? 0.f : 1.f);
}
void Audio::hold(bool on) {
    std::lock_guard lock(mixer->guard);
    mixer->held = on;
}
void Audio::stopAll(int64_t bus) {
    std::lock_guard lock(mixer->guard);
    mixer->bus(bus);
    for (auto& v : mixer->voices)
        if (bus == 0 || v.bus == bus) v = {};
}
int Audio::count() {
    std::lock_guard lock(mixer->guard);
    return int(std::count_if(mixer->voices.begin(), mixer->voices.end(),
                             [](auto& v) { return v.id != 0; }));
}
void Audio::advance(double seconds) {
    if (mixer->stream || mixer->next == 1) return;
    mixer->duck(seconds);
    for (auto& v : mixer->voices) {
        if (mixer->audible(v)) v.advance(seconds);
        if (!v.id && v.source) v = {};
    }
}
void Audio::render(std::span<float> stereo) {
    if (stereo.size() % 2) throw std::runtime_error("incomplete stereo frame");
    mixer->mix(stereo);
}
} // namespace rook
