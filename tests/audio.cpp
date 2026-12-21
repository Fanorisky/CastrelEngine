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
}
