#include "images.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string>

// Reads .aseprite files, as described in docs/ase-file-specs.md of the Aseprite project.
namespace castrel {
namespace {
[[noreturn]] void fail(const std::string& problem) {
    throw std::runtime_error("Aseprite file: " + problem);
}
class Reader {
    std::span<const uint8_t> data;
    size_t at = 0;

  public:
    explicit Reader(std::span<const uint8_t> data) : data(data) {}
    size_t left() const { return data.size() - at; }
    std::span<const uint8_t> take(size_t count) {
        if (count > left()) fail("unexpected end");
        at += count;
        return data.subspan(at - count, count);
    }
    void skip(size_t count) { take(count); }
    uint32_t number(size_t bytes) {
        uint32_t value = 0;
        const auto part = take(bytes);
        for (size_t i = 0; i < bytes; ++i)
            value |= uint32_t(part[i]) << (8 * i);
        return value;
    }
    int byte() { return int(number(1)); }
    int word() { return int(number(2)); }
    int shorter() { return int16_t(number(2)); }
    uint32_t dword() { return number(4); }
    std::string text() {
        const auto part = take(size_t(word()));
        return {part.begin(), part.end()};
    }
};

// Unpacks a zlib stream of a known size.
class Inflate {
    struct Codes {
        std::array<uint16_t, 16> counts{};
        std::array<uint16_t, 288> symbols{};
        Codes(const uint8_t* lengths, size_t count) {
            for (size_t i = 0; i < count; ++i)
                ++counts[lengths[i]];
            counts[0] = 0;
            std::array<uint16_t, 16> first{};
            int room = 1;
            for (size_t i = 1; i < 16; ++i) {
                room = room * 2 - counts[i];
                if (room < 0) fail("damaged compression");
                first[i] = uint16_t(first[i - 1] + counts[i - 1]);
            }
            for (size_t i = 0; i < count; ++i)
                if (lengths[i]) symbols[first[lengths[i]]++] = uint16_t(i);
        }
    };
    std::span<const uint8_t> in;
    std::vector<uint8_t> out;
    size_t at = 0, limit;
    uint32_t held = 0;
    int count = 0;

    uint32_t bits(int need) {
        while (count < need) {
            if (at == in.size()) fail("damaged compression");
            held |= uint32_t(in[at++]) << count;
            count += 8;
        }
        const uint32_t value = held & ((1u << need) - 1);
        held >>= need;
        count -= need;
        return value;
    }
    int symbol(const Codes& codes) {
        int code = 0, first = 0, index = 0;
        for (size_t length = 1; length < 16; ++length) {
            code |= int(bits(1));
            const int here = codes.counts[length];
            if (code - first < here) return codes.symbols[size_t(index + code - first)];
            index += here;
            first = (first + here) * 2;
            code *= 2;
        }
        fail("damaged compression");
    }
    void put(uint8_t value) {
        if (out.size() == limit) fail("a cel holds too much data");
        out.push_back(value);
    }
    void block(const Codes& literals, const Codes& distances) {
        static constexpr uint16_t lengthBase[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                                  31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static constexpr uint8_t lengthMore[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static constexpr uint16_t farBase[] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,
                                               33,  49,  65,  97,  129, 193,  257,  385,  513,  769,
                                               1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        static constexpr uint8_t farMore[] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                              6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        while (true) {
            int value = symbol(literals);
            if (value < 256) {
                put(uint8_t(value));
                continue;
            }
            if (value == 256) return;
            value -= 257;
            if (value >= 29) fail("damaged compression");
            size_t length = lengthBase[value] + bits(lengthMore[value]);
            const int reach = symbol(distances);
            if (reach >= 30) fail("damaged compression");
            const size_t distance = farBase[reach] + bits(farMore[reach]);
            if (distance > out.size()) fail("damaged compression");
            while (length--)
                put(out[out.size() - distance]);
        }
    }
    void dynamic() {
        const size_t literals = bits(5) + 257, distances = bits(5) + 1, codes = bits(4) + 4;
        static constexpr uint8_t order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        if (literals > 286 || distances > 30) fail("damaged compression");
        std::array<uint8_t, 320> lengths{};
        for (size_t i = 0; i < codes; ++i)
            lengths[order[i]] = uint8_t(bits(3));
        const Codes widths(lengths.data(), 19);
        lengths = {};
        for (size_t i = 0; i < literals + distances;) {
            const int value = symbol(widths);
            if (value < 16) {
                lengths[i++] = uint8_t(value);
                continue;
            }
            if (value == 16 && !i) fail("damaged compression");
            const uint8_t again = value == 16 ? lengths[i - 1] : uint8_t(0);
            size_t times = value == 16 ? 3 + bits(2) : value == 17 ? 3 + bits(3) : 11 + bits(7);
            if (i + times > literals + distances) fail("damaged compression");
            while (times--)
                lengths[i++] = again;
        }
        block({lengths.data(), literals}, {lengths.data() + literals, distances});
    }

  public:
    Inflate(std::span<const uint8_t> in, size_t size) : in(in), limit(size) {}
    std::vector<uint8_t> run() {
        const uint32_t head = bits(16);
        if ((head & 15) != 8 || ((head & 255) * 256 + (head >> 8)) % 31 || head & 0x2000)
            fail("damaged compression");
        out.reserve(std::min<size_t>(limit, in.size() * 1032));
        bool last = false;
        while (!last) {
            last = bits(1);
            const auto kind = bits(2);
            if (kind == 0) {
                bits(count & 7);
                const auto length = bits(16);
                if (length != (bits(16) ^ 0xffff)) fail("damaged compression");
                for (uint32_t i = 0; i < length; ++i)
                    put(uint8_t(bits(8)));
            } else if (kind == 1) {
                std::array<uint8_t, 320> lengths{};
                std::fill_n(lengths.begin(), 144, uint8_t(8));
                std::fill_n(lengths.begin() + 144, 112, uint8_t(9));
                std::fill_n(lengths.begin() + 256, 24, uint8_t(7));
                std::fill_n(lengths.begin() + 280, 8, uint8_t(8));
                std::fill_n(lengths.begin() + 288, 30, uint8_t(5));
                block({lengths.data(), 288}, {lengths.data() + 288, 30});
            } else if (kind == 2) {
                dynamic();
            } else {
                fail("damaged compression");
            }
        }
        if (out.size() != limit) fail("a cel holds too little data");
        bits(count & 7);
        uint32_t a = 1, b = 0, expected = 0;
        for (const uint8_t value : out) {
            a = (a + value) % 65521;
            b = (b + a) % 65521;
        }
        for (int i = 0; i < 4; ++i)
            expected = expected << 8 | bits(8);
        if (expected != (b << 16 | a)) fail("damaged compression");
        return std::move(out);
    }
};

struct Layer {
    bool visible, background;
    int opacity;
};
struct Cel {
    int x = 0, y = 0, opacity = 255, order = 0, width = 0, height = 0, layer = 0;
    std::vector<uint8_t> pixels;
    int link = -1;
};
uint8_t scaled(int a, int b) {
    const int t = a * b + 128;
    return uint8_t((t + (t >> 8)) >> 8);
}
// The way Aseprite itself combines two pixels of a normal layer.
void blend(uint8_t* to, const std::array<uint8_t, 4>& from, int opacity) {
    const int alpha = scaled(from[3], opacity);
    if (!alpha) return;
    if (!to[3]) {
        std::copy_n(from.begin(), 3, to);
        to[3] = uint8_t(alpha);
        return;
    }
    const int result = alpha + to[3] - scaled(to[3], alpha);
    for (int i = 0; i < 3; ++i)
        to[i] = uint8_t(to[i] + (int(from[size_t(i)]) - to[i]) * alpha / result);
    to[3] = uint8_t(result);
}
} // namespace

bool isAseprite(std::span<const uint8_t> bytes) {
    return bytes.size() >= 128 && bytes[4] == 0xe0 && bytes[5] == 0xa5;
}
Bitmap decodeAseprite(std::span<const uint8_t> bytes) {
    Reader file(bytes);
    file.skip(6);
    const int frames = file.word(), width = file.word(), height = file.word(), depth = file.word();
    const uint32_t flags = file.dword();
    file.skip(10);
    const int hidden = file.byte();
    file.skip(99);
    if (!frames || !width || !height) fail("the canvas is empty");
    if (depth != 32 && depth != 16 && depth != 8) fail("unknown color mode");
    const int columns = int(std::ceil(std::sqrt(double(frames)))), rows = (frames + columns - 1) / columns;
    if (int64_t(columns) * width > 8192 || int64_t(rows) * height > 8192)
        fail("the frames do not fit into an image of 8192 x 8192 pixels");
    std::vector<Layer> layers;
    std::vector<bool> groups;
    std::array<std::array<uint8_t, 4>, 256> palette{};
    bool modern = false;
    std::vector<std::map<int, Cel>> cels(static_cast<size_t>(frames));
    for (int frame = 0; frame < frames; ++frame) {
        const auto size = file.dword();
        if (size < 16) fail("damaged frame");
        Reader part(file.take(size - 4));
        if (part.word() != 0xf1fa) fail("damaged frame");
        uint32_t chunks = uint32_t(part.word());
        part.skip(4);
        if (const auto many = part.dword()) chunks = many;
        for (uint32_t i = 0; i < chunks; ++i) {
            const auto length = part.dword();
            if (length < 6) fail("damaged chunk");
            Reader chunk(part.take(length - 4));
            const int kind = chunk.word();
            if (kind == 0x2004) {
                const int layerFlags = chunk.word(), type = chunk.word(), level = chunk.word();
                chunk.skip(4);
                const int mode = chunk.word(), opacity = chunk.byte();
                chunk.skip(3);
                const auto name = chunk.text();
                if (size_t(level) > groups.size()) fail("damaged layers");
                groups.resize(size_t(level));
                // Reference layers never show.
                const bool visible = (layerFlags & 1) && !(layerFlags & 64) && (groups.empty() || groups.back());
                groups.push_back(visible);
                const bool valid = type == 0 ? (flags & 1) != 0 : (flags & 2) != 0;
                if (visible && type > 1) fail("the layer \"" + name + "\" is a tilemap. Convert it to a normal layer");
                if (visible && mode && (type == 0 || valid))
                    fail("the layer \"" + name + "\" needs the blend mode Normal");
                if (visible && type == 1 && valid && opacity != 255)
                    fail("the group \"" + name + "\" needs an opacity of 255");
                layers.push_back({visible && type == 0, (layerFlags & 8) != 0, valid ? opacity : 255});
            } else if (kind == 0x2005) {
                Cel cel;
                cel.layer = chunk.word();
                cel.x = chunk.shorter();
                cel.y = chunk.shorter();
                cel.opacity = chunk.byte();
                const int type = chunk.word();
                cel.order = chunk.shorter();
                chunk.skip(5);
                if (size_t(cel.layer) >= layers.size()) fail("a cel has no layer");
                if (type == 1) {
                    cel.link = chunk.word();
                    if (cel.link >= frame) fail("damaged link");
                } else if (type == 0 || type == 2) {
                    cel.width = chunk.word();
                    cel.height = chunk.word();
                    const size_t need = size_t(cel.width) * size_t(cel.height) * size_t(depth / 8);
                    if (need > 256u << 20) fail("a cel is too large");
                    // Hidden layers may hold anything.
                    if (layers[size_t(cel.layer)].visible) {
                        const auto data = chunk.take(type == 0 ? need : chunk.left());
                        cel.pixels = type == 0 ? std::vector<uint8_t>(data.begin(), data.end())
                                               : Inflate(data, need).run();
                    }
                } else if (layers[size_t(cel.layer)].visible) {
                    fail("unknown kind of cel");
                }
                cels[size_t(frame)][cel.layer] = std::move(cel);
            } else if (kind == 0x2019) {
                modern = true;
                chunk.skip(4);
                const auto first = chunk.dword(), last = chunk.dword();
                chunk.skip(8);
                for (uint64_t index = first; index <= last; ++index) {
                    const int named = chunk.word();
                    const auto color = chunk.take(4);
                    if (index < 256) std::copy(color.begin(), color.end(), palette[index].begin());
                    if (named & 1) chunk.text();
                }
            } else if (kind == 0x0004 && !modern) {
                size_t index = 0;
                for (int packets = chunk.word(); packets > 0; --packets) {
                    index += size_t(chunk.byte());
                    const int count = chunk.byte();
                    for (int j = 0; j < (count ? count : 256); ++j, ++index) {
                        const auto color = chunk.take(3);
                        if (index < 256) palette[index] = {color[0], color[1], color[2], 255};
                    }
                }
            }
        }
    }
    Bitmap result{columns * width, rows * height, {}};
    result.pixels.resize(size_t(result.width) * size_t(result.height) * 4);
    for (int frame = 0; frame < frames; ++frame) {
        std::vector<const Cel*> order;
        for (const auto& [layer, cel] : cels[size_t(frame)])
            if (layers[size_t(layer)].visible) order.push_back(&cel);
        std::ranges::stable_sort(order, {}, [](const Cel* cel) {
            return std::pair(cel->layer + cel->order, cel->order);
        });
        for (const auto* cel : order) {
            const auto* source = cel;
            while (source->link >= 0) {
                const auto& other = cels[size_t(source->link)];
                const auto it = other.find(cel->layer);
                if (it == other.end()) fail("damaged link");
                source = &it->second;
            }
            const auto& layer = layers[size_t(cel->layer)];
            const int opacity = scaled(cel->opacity, layer.opacity);
            const int left = frame % columns * width, top = frame / columns * height;
            for (int y = std::max(0, -cel->y); y < source->height && y + cel->y < height; ++y)
                for (int x = std::max(0, -cel->x); x < source->width && x + cel->x < width; ++x) {
                    const auto* from = &source->pixels[(size_t(y) * size_t(source->width) + size_t(x)) * size_t(depth / 8)];
                    std::array<uint8_t, 4> color;
                    if (depth == 32)
                        color = {from[0], from[1], from[2], from[3]};
                    else if (depth == 16)
                        color = {from[0], from[0], from[0], from[1]};
                    else if (*from == hidden && !layer.background)
                        continue;
                    else
                        color = palette[*from];
                    const size_t place = size_t(top + y + cel->y) * size_t(result.width) + size_t(left + x + cel->x);
                    blend(&result.pixels[place * 4], color, opacity);
                }
        }
    }
    return result;
}
} // namespace castrel
