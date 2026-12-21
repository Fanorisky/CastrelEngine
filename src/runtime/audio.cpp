#include "audio.hpp"
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <sndfile.h>
#include <stdexcept>
#include <thread>

namespace rook {
namespace {
using File = std::unique_ptr<SNDFILE, decltype(&sf_close)>;
File open(const std::filesystem::path& path, SF_INFO& info) {
    File file(sf_open(path.c_str(), SFM_READ, &info), sf_close);
    if (!file) throw std::runtime_error("cannot read WAV or Ogg Vorbis: " + path.string());
    int format = info.format & SF_FORMAT_TYPEMASK;
    if ((format != SF_FORMAT_WAV && format != SF_FORMAT_WAVEX &&
         !(format == SF_FORMAT_OGG && (info.format & SF_FORMAT_SUBMASK) == SF_FORMAT_VORBIS)) ||
        info.channels < 1 || info.channels > 2 || info.frames < 1 || info.frames > (1LL << 44) ||
        info.samplerate < 1000 || info.samplerate > 384000)
        throw std::runtime_error("expected mono or stereo WAV or Ogg Vorbis: " + path.string());
    return file;
}

void range(double v, double min, double max, const char* message) {
    if (!(v >= min && v <= max)) throw std::runtime_error(message);
}
void checkBus(int64_t id) {
    if (id < 0 || id > 3) throw std::runtime_error("invalid audio bus");
}

struct Stream {
    File file{nullptr, sf_close};
    std::array<float, 8192> block{};
    int64_t first = 0, end = 0;
    explicit Stream(const Audio::Source& source) {
        SF_INFO info{};
        file = open(source.path, info);
        if (info.frames != source.frames || info.channels != source.channels ||
            info.samplerate != source.frequency)
            throw std::runtime_error("music changed, reload it");
    }
    const float* at(int64_t index, int channels) {
        if (index < first || index >= end) {
            if (index != end && sf_seek(file.get(), index, SEEK_SET) != index) return nullptr;
            first = index;
            end = first + sf_readf_float(file.get(), block.data(), block.size() / channels);
            if (end <= first) return nullptr;
        }
        return block.data() + (index - first) * channels;
    }
};

struct Voice {
    int64_t id = 0;
    Audio::Clip source;
    std::unique_ptr<Stream> stream;
    double cursor = 0, gain = 1, pitch = 1, pan = 0;
    double target = 1, remaining = 0;
    bool loop = false, paused = false, stopAtEnd = false;
    int bus = 2;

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
    };
    std::array<Bus, 4> buses;
    std::array<Voice, capacity> voices;
    std::mutex guard;
    bool headless, attempted = false, initialized = false;
    SDL_AudioDeviceID device = 0;
    int64_t next = 1;
    std::jthread producer;

    explicit Mixer(bool silent) : headless(silent) {}
    ~Mixer() {
        if (producer.joinable()) {
            producer.request_stop();
            producer.join();
        }
        if (device) SDL_CloseAudioDevice(device);
        if (initialized) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    void openDevice() {
        if (headless || attempted) return;
        attempted = true;
        SDL_AudioSpec spec{};
        spec.freq = rate;
        spec.format = AUDIO_F32SYS;
        spec.channels = 2;
        spec.samples = 512;
        initialized = SDL_InitSubSystem(SDL_INIT_AUDIO) == 0;
        if (initialized) device = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
        if (!device) {
            SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "Using the simulation clock: %s", SDL_GetError());
            return;
        }
        // Queue small blocks. File reads and resampling never run in the device callback.
        producer = std::jthread([this](std::stop_token stop) {
            std::array<float, 1024> output;
            while (!stop.stop_requested()) {
                if (SDL_GetQueuedAudioSize(device) >= sizeof(output) * 2) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(3));
                    continue;
                }
                mix(output);
                if (SDL_QueueAudio(device, output.data(), sizeof(output)) != 0) break;
            }
        });
        SDL_PauseAudioDevice(device, 0);
    }
    bool audible(const Voice& v) const {
        return v.id && !v.paused && !buses[0].paused && !buses[v.bus].paused;
    }
    void mix(std::span<float> output) {
        std::lock_guard lock(guard);
        std::fill(output.begin(), output.end(), 0);
        for (auto& v : voices) {
            if (!audible(v)) continue;
            v.render(output, buses[0].gain * (v.bus ? buses[v.bus].gain : 1));
            if (!v.id) v = {};
        }
        for (auto& s : output)
            s = std::clamp(s, -1.f, 1.f);
    }
    Voice* find(int64_t id) {
        if (id > 0)
            for (auto& v : voices)
                if (v.id == id) return &v;
        return nullptr;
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
        auto it = std::min_element(voices.begin(), voices.end(),
                                   [](auto& a, auto& b) { return a.id < b.id; });
        v.id = next++;
        *it = std::move(v);
        return it->id;
    }
};

Audio::Audio(bool headless) : mixer(std::make_unique<Mixer>(headless)) {}
Audio::~Audio() = default;
Audio::Clip Audio::decode(const std::filesystem::path& path, bool streaming) {
    SF_INFO info{};
    auto file = open(path, info);
    auto source = std::make_shared<Source>();
    source->path = path;
    source->streaming = streaming;
    source->channels = info.channels;
    source->frequency = info.samplerate;
    source->frames = info.frames;
    if (!streaming) {
        if (info.frames * info.channels > 32 * 1024 * 1024)
            throw std::runtime_error("audio clip too large, open as streaming music");
        source->samples.resize(size_t(info.frames) * info.channels);
        if (sf_readf_float(file.get(), source->samples.data(), info.frames) != info.frames)
            throw std::runtime_error("truncated audio clip");
    }
    return source;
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
    checkBus(bus);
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
    checkBus(id);
    range(gain, 0, 1, "invalid audio bus volume");
    std::lock_guard lock(mixer->guard);
    mixer->buses[id] = {gain, paused};
}
void Audio::stopAll(int64_t bus) {
    checkBus(bus);
    std::lock_guard lock(mixer->guard);
    for (auto& v : mixer->voices)
        if (bus == 0 || v.bus == bus) v = {};
}
int Audio::count() {
    std::lock_guard lock(mixer->guard);
    return int(std::count_if(mixer->voices.begin(), mixer->voices.end(),
                             [](auto& v) { return v.id != 0; }));
}
void Audio::advance(double seconds) {
    if (mixer->device || mixer->next == 1) return;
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
