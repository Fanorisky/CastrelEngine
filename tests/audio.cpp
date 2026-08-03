#include "audio.hpp"
#include <cmath>
#include <iostream>

using rook::Audio;
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main(int argc, char** argv) {
    check(argc == 2, "pass a test WAV");
    Audio offline(true);
    auto sample = offline.store(Audio::decode(argv[1], false));
    auto stream = offline.store(Audio::decode(argv[1], true));
    std::vector<float> effect(48000), music(effect.size());
    auto a = offline.play(sample, 0.5, true, 3);
    offline.control(a, Audio::Pan, 1);
    offline.render(effect);
    bool signal = false;
    for (size_t i = 0; i < effect.size(); i += 2) {
        check(effect[i] == 0, "left channel must be silent");
        if (std::abs(effect[i + 1]) > 0.001) signal = true;
    }
    check(signal, "missing right channel");
    offline.stopAll(3);
    offline.bus(1, 0.5, false);
    auto b = offline.play(stream, 1, true, 1);
    offline.control(b, Audio::Pan, 1);
    offline.render(music);
    check(effect == music, "stream and predecoded audio must agree across block boundaries");
    offline.control(b, Audio::Position, 0);
    offline.release(stream);
    offline.render(music);
    check(effect == music, "seek and active voice ownership");
    offline.bus(0, 1, true);
    offline.render(music);
    for (float x : music)
        check(x == 0, "pause must return silence");

    Audio busy(true);
    sample = busy.store(Audio::decode(argv[1], false));
    stream = busy.store(Audio::decode(argv[1], true));
    auto active = [&](int64_t id) { return busy.query(id, Audio::Stop) == 1; };
    auto song = busy.play(sample, 1, false, 1);
    auto ambience = busy.play(sample, 1, true, 2);
    auto speech = busy.play(stream, 1, false, 3);
    std::vector<int64_t> effects;
    while (busy.count() < Audio::capacity)
        effects.push_back(busy.play(sample, 1, false, 2));
    busy.control(effects[1], Audio::Pause, 1);
    auto extra = busy.play(sample, 1, true, 2);
    check(!active(effects[0]) && active(effects[1]) && active(song) && active(ambience) &&
              active(speech),
          "replace the oldest effect");
    busy.control(effects[5], Audio::Stop, 0);
    busy.play(sample, 1, true, 2);
    check(active(effects[1]) && busy.count() == Audio::capacity, "prefer a free voice");
    for (size_t i = 1; i < effects.size(); ++i)
        if (i != 5) busy.play(sample, 1, true, 2);
    check(!active(effects.back()) && active(ambience) && active(speech), "effects before loops");
    busy.play(sample, 1, true, 1);
    check(!active(ambience) && active(speech) && active(extra), "oldest loop or stream");
    for (int i = 0; i < Audio::capacity - 2; ++i)
        busy.play(sample, 1, true, 1);
    check(!active(extra) && active(song), "music last");
    busy.play(sample, 1, true, 1);
    check(!active(song) && busy.count() == Audio::capacity, "oldest music");

    // One second of a voice for both ears, and how strong it is.
    auto listen = [&](Audio& room, size_t frames = 24000) {
        std::vector<float> sound(frames * 2);
        room.render(sound);
        std::array<double, 2> power{};
        for (size_t i = 0; i < sound.size(); ++i)
            power[i % 2] += double(sound[i]) * sound[i];
        return power;
    };
    Audio world(true);
    sample = world.store(Audio::decode(argv[1], false));
    auto lamp = world.play(sample, 1, true, 2);
    const auto full = listen(world);
    world.place(lamp, {0, 0, 0}, 2, 20);
    world.control(lamp, Audio::Position, 0);
    const auto here = listen(world);
    check(std::abs(here[0] - full[0]) < full[0] * 1e-4, "a close sound keeps its volume");
    world.place(lamp, {10, 0, 0}, 2, 20);
    listen(world);
    const auto right = listen(world);
    check(right[1] < full[1] * 0.1 && right[1] > 0 && right[0] < right[1] * 0.1,
          "a distant sound is quieter and comes from its side");
    world.listen({0, 0, 0}, {-1, 0, 0});
    listen(world);
    const auto left = listen(world);
    check(left[1] < left[0] * 0.1, "the listener turned around");
    world.place(lamp, {30, 0, 0}, 2, 20);
    listen(world);
    check(listen(world)[0] == 0 && world.query(lamp, Audio::Level) == 0, "too far away");
    world.stopAll(0);

    lamp = world.play(sample, 1, true, 2);
    world.control(lamp, Audio::Cutoff, 60);
    listen(world);
    check(listen(world)[0] < full[0] * 0.1, "a low-pass filter for a voice");
    world.control(lamp, Audio::Cutoff, 0);
    world.tune(2, Audio::BusCutoff, 60);
    listen(world);
    check(listen(world)[0] < full[0] * 0.1, "a low-pass filter for a bus");
    world.tune(2, Audio::BusCutoff, 0);

    world.reverb(0.8, 0.5, 1);
    world.stopAll(0);
    check(listen(world)[0] == 0, "a room without sound is silent");
    lamp = world.play(sample, 1, true, 2);
    listen(world);
    world.stopAll(0);
    check(listen(world)[0] == 0, "reverb only for those who ask");
    world.tune(2, Audio::BusSend, 1);
    lamp = world.play(sample, 1, true, 2);
    const auto wet = listen(world);
    check(wet[0] > full[0] * 1.01, "the room answers");
    world.stopAll(0);
    const auto tail = listen(world), later = listen(world);
    check(tail[0] > 0 && later[0] < tail[0], "the echo fades");
    for (int i = 0; i < 40; ++i) listen(world);
    check(listen(world)[0] == 0, "the echo ends");
    world.tune(2, Audio::BusSend, 0);

    const auto steps = world.addBus(), voice = world.addBus();
    world.tune(steps, Audio::Limit, 2);
    const auto one = world.play(sample, 1, false, steps), two = world.play(sample, 1, false, steps),
               three = world.play(sample, 1, false, steps);
    check(world.count() == 2 && world.query(one, Audio::Stop) == 0 && world.query(two, Audio::Stop) == 1 &&
              world.query(three, Audio::Stop) == 1, "a bus replaces its oldest voice");
    world.duck(steps, voice, 0.25, 0.1);
    check(world.query(two, Audio::Level) == 1, "nothing speaks yet");
    lamp = world.play(sample, 1, true, voice);
    listen(world, 2400);
    check(std::abs(world.query(two, Audio::Level) - 0.625) < 0.2, "halfway down");
    listen(world, 4800);
    check(world.query(two, Audio::Level) == 0.25, "speech lowers the steps");
    world.control(lamp, Audio::Stop, 0);
    listen(world, 9600);
    check(world.query(two, Audio::Level) == 1 || world.query(two, Audio::Stop) == 0, "and they return");
    world.stopAll(0);
    world.tune(steps, Audio::Priority, 2);
    const auto kept = world.play(sample, 1, false, steps);
    for (int i = 0; i < 40; ++i) world.play(sample, 1, true, 1);
    check(world.query(kept, Audio::Stop) == 1, "a bus with a priority keeps its voices");
    for (auto bad : {+[](Audio& a) { a.place(1, {}, 2, 1); }, +[](Audio& a) { a.tune(99, 0, 1); },
                     +[](Audio& a) { a.duck(2, 2, 1, 1); }, +[](Audio& a) { a.reverb(2, 0, 0); },
                     +[](Audio& a) { a.tune(2, Audio::BusCutoff, 5); }}) {
        bool refused = false;
        try { bad(world); } catch (const std::runtime_error&) { refused = true; }
        check(refused, "expected an error");
    }
}
