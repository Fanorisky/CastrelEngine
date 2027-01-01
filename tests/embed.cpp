#include "embed.hpp"
#include <iostream>
#include <limits>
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
        using namespace std::chrono_literals;
        Pair pair;
        auto& guest = *pair.guest;
        const auto start = std::chrono::steady_clock::time_point{};
        check(guest.wantsPicture(start), "default preview");
        pair.host.preview(0.5, 30);
        check(!guest.skipHiddenDraw(), "a slow preview still draws");
        check(guest.wantsPicture(start), "a new limit shows a picture right away");
        check(!guest.wantsPicture(start + 16ms) && guest.wantsPicture(start + 34ms), "limit transfers");
        check(guest.size().x == 8 && guest.pictureSize().x == 4, "leave the window alone");
        check(!guest.draw(8, 8) && guest.draw(4, 4), "discard pending copies of the old size");
        guest.publish(4, 4, 0, 1);
        const auto frame = pair.host.frame();
        check(frame && frame->width == 4 && frame->displayWidth == 8, "display size travels with the picture");
        pair.host.release();
        pair.host.preview(1, 0);
        check(!guest.wantsPicture(start + 5s) && !guest.wantsPicture(start + 10s), "no hidden copies");
        check(!guest.draw(8, 8), "skip queued copies when switching tabs");
        check(guest.skipHiddenDraw(), "an opted-in game can skip a hidden frame");
        pair.host.preview(1, -1);
        check(!guest.wantsPicture(start + 10s), "never send a skipped frame after switching back");
        check(!guest.skipHiddenDraw(), "resume drawing as soon as the tab opens");
        check(guest.wantsPicture(start + 11s, true) && !guest.wantsPicture(start + 12s, true),
              "refresh a paused preview only on change");
        pair.host.resize(16, 16, 2);
        check(guest.wantsPicture(start + 13s, true), "a paused resize needs a new copy");
        check(!pair.host.resize(8193, 8, 1) && !pair.host.resize(8, 8193, 1), "each side must fit a texture");
        check(!pair.host.resize(8192, 8192, 1) && !pair.host.resize(8, 8, 0) &&
                  !pair.host.resize(8, 8, std::numeric_limits<double>::infinity()), "invalid size or density");
        check(guest.size().x == 16 && guest.scale() == 2, "a failed resize leaves the window alone");
        check(guest.draw(16, 16), "begin a copy");
        check(pair.host.resize(20, 20, 1), "resize during the copy");
        guest.publish(16, 16, 0, 2);
        const auto old = pair.host.frame();
        check(old && old->displayWidth == 16 && old->displayHeight == 16, "the copy keeps its display size");
        pair.host.release();
    }
    {
        Pair pair;
        auto& guest = *pair.guest;
        check(!guest.textures(), "wait for both sides");
        pair.host.offerTextures(true);
        check(guest.textures() && guest.hostId() == pair.host.gameId(), "shared texture offer");
        for (uint32_t i = 0; i < slots; ++i)
            check(guest.available(i) == int(i), "reserve the next slot while drawing");
        check(guest.available(slots) == -1, "pending GPU work fills the queue");
        for (uint32_t i = 0; i < slots; ++i) guest.publish(8, 8, 0, i, 20 + i);
        auto frame = pair.host.frame();
        check(frame && frame->slot == slots - 1 && frame->texture == 20 + slots - 1, "newest texture");
        check(guest.available(0) == -1, "the editor is still drawing the old frame");
        pair.host.keepLatest();
        check(guest.available(slots - 2) >= 0 && guest.available(slots - 1) == -1, "only the last slot is busy");
        check(!pair.host.frame(), "holding an image does not count it twice");
        pair.host.rejectTexture();
        check(!guest.textures() && !pair.host.seen() && guest.available(slots - 1) >= 0, "failed import");
        guest.wantsPicture({}, true);
        guest.retryPicture();
        check(guest.wantsPicture({}, true), "send pixels even while paused");
        guest.publish(8, 8, 0, 4);
        frame = pair.host.frame();
        check(frame && !frame->texture && pair.host.seen() == 1, "back to pixels");
        pair.host.release();
    }
    {
        Pair pair;
        auto& guest = *pair.guest;
        pair.host.offerTextures(true);
        // A slow startup sets the normal delay to two. Keeping the current
        // texture and fencing its predecessor must still leave room to draw.
        for (uint32_t i = 1; i <= 80; ++i) {
            pair.host.next();
            guest.follow({}, 0);
            check(guest.available(0) >= 0, "a free slot for the game");
            guest.publish(8, 8, guest.began() - (i <= 8 ? 2u : 0u), i, i);
            if (i > 1) pair.host.keepLatest();
            const auto frame = pair.host.frame();
            if (i > 10) check(frame && frame->age <= 2 && frame->steps >= i - 1, "no stalled preview");
        }
        pair.host.release();
    }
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
        check(pair.guest->available(slots - 2) >= 0 && pair.guest->available(slots - 1) == -1,
              "reuse skipped slots while the editor uploads the selected pixels");
        pair.host.release();
        check(pair.guest->draw(8, 8), "and goes on");
    }
    {
        Pair pair;
        pair.host.resize(100, 50, 1);
        const std::set<std::string> none;
        const std::string text;
        const auto send = [&](std::vector<Host::Touch> touches, bool focus = true, bool over = true) {
            pair.host.send({none, none, none, text, text, 0, 0, 0, 0, 0, false, std::move(touches)}, focus, over, 0, 0, none);
        };
        const auto read = [&] {
            std::vector<std::string> result;
            for (Message message; pair.guest->read(message);)
                if (message.kind == Message::Touch) {
                    result.push_back(message.text);
                    check(message.x == 0.5f && message.y == 0.5f, "touches are parts of the window");
                }
            return result;
        };
        using List = std::vector<std::string>;
        send({{7, 50, 25, true, true}});
        check(read() == List{"down 7"}, "a finger comes down in the game");
        send({{7, 50, 25, true, false}, {8, 150, 25, true, true}, {9, 50, 25, true, false}});
        check(read() == List{"move 7"}, "fingers beside the game or from before stay in the editor");
        send({{7, 50, 25, false, false}}, true, false);
        check(read() == List{"up 7"}, "a finger that left the picture still lifts");
        send({{7, 50, 25, true, true}}, false);
        check(read().empty(), "a game without the focus gets nothing");
    }
    std::cout << "ok\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
