#include "embed.hpp"
#include <iostream>
#include <stdexcept>

using namespace rook::embed;

void check(bool result, const std::string& message) {
    if (!result) throw std::runtime_error(message);
}

// A game that begins a frame with every picture of the host. The frame is ready `late(n)` pictures after that.
struct Pair {
    Host host;
    std::unique_ptr<Guest> guest = Guest::open();
    std::vector<uint32_t> begun;
    size_t finished = 0;
    uint32_t last = 0, repeats = 0, skips = 0, age = 0;

    Pair() {
        host.resize(8, 8, 1);
        guest->describe("game", 8, 8);
        guest->pace(1);
    }
    template <class Late> void run(uint32_t count, Late late) {
        for (uint32_t i = 0; i < count; ++i) {
            host.next();
            guest->follow({}, 0);
            begun.push_back(guest->began());
            const uint32_t now = begun.back();
            while (finished < begun.size() && now - begun[finished] >= late(begun[finished])) {
                if (guest->draw(8, 8)) guest->publish(8, 8, begun[finished], begun[finished]);
                ++finished;
            }
            if (const auto frame = host.frame()) {
                check(frame->steps > last, "pictures go forward");
                skips += frame->steps - last - 1;
                last = frame->steps;
                age = uint32_t(frame->age);
                host.release();
            } else {
                ++repeats;
            }
        }
    }
};

int main() try {
    {
        Pair pair;
        pair.run(500, [](uint32_t) { return 0u; });
        check(pair.repeats == 0 && pair.skips == 0 && pair.age == 1, "quick games show every picture at once");
        // One slow frame does not delay the others.
        pair.run(300, [](uint32_t n) { return n == 600 ? 1u : 0u; });
        check(pair.repeats <= 1 && pair.skips <= 1 && pair.age == 1, "one late picture");
    }
    {
        Pair pair;
        const auto uneven = [](uint32_t n) { return n * 7919 % 10 < 4 ? 1u : 0u; };
        pair.run(100, uneven);
        const auto repeats = pair.repeats, skips = pair.skips;
        pair.run(2000, uneven);
        check(pair.repeats == repeats && pair.skips == skips && pair.age == 2, "uneven games wait for one picture");
        check(pair.host.repeated() <= repeats, "the host counts what stays");
        pair.run(1000, [](uint32_t) { return 0u; });
        check(pair.repeats == repeats && pair.skips == skips + 1 && pair.age == 1, "and catch up when they are quick again");
    }
    {
        // The host shows nothing for a while, such as behind another window.
        Pair pair;
        pair.run(10, [](uint32_t) { return 0u; });
        for (int i = 0; i < 10; ++i)
            if (pair.guest->draw(8, 8)) pair.guest->publish(8, 8, pair.guest->began(), 0);
        check(!pair.guest->draw(8, 8), "a game does not write over what the host reads");
        pair.host.next();
        check(pair.host.frame().has_value(), "the newest picture");
        pair.host.release();
        check(pair.guest->draw(8, 8), "and goes on");
    }
    std::cout << "ok\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
