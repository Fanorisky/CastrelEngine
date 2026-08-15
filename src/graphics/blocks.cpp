#include "blocks.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <zlib.h>

namespace castrel {
namespace {
using Tile = std::array<std::array<uint8_t, 4>, 16>; // Row by row.
using Color = std::array<int, 3>;

int byte(int value) {
    return std::clamp(value, 0, 255);
}
int distance(const std::array<uint8_t, 4>& a, const Color& b) {
    // Eyes notice green the most and blue the least.
    const int r = a[0] - b[0], g = a[1] - b[1], c = a[2] - b[2];
    return 3 * r * r + 6 * g * g + c * c;
}
void big(uint64_t value, uint8_t* out) {
    for (int i = 0; i < 8; ++i)
        out[i] = uint8_t(value >> (56 - 8 * i));
}
uint64_t big(const uint8_t* in) {
    uint64_t value = 0;
    for (int i = 0; i < 8; ++i)
        value = value << 8 | in[i];
    return value;
}

constexpr int shades[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
int shade(int table, int index) {
    const int value = shades[table][index & 1];
    return index & 2 ? -value : value;
}
int widen(int value, int bits) {
    return bits == 4 ? value * 17 : bits == 5 ? value << 3 | value >> 2 : bits == 6 ? value << 2 | value >> 4 : value << 1 | value >> 6;
}
int narrow(float value, int bits) {
    const int most = (1 << bits) - 1;
    return std::clamp(int(std::lround(value * float(most) / 255)), 0, most);
}
struct Half {
    Color base{};
    int table = 0, error = 1 << 30;
    std::array<uint8_t, 8> index{};
};
// Pixel numbers of a half, in rows.
std::array<int, 8> places(bool flip, int half) {
    std::array<int, 8> result{};
    int at = 0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            if ((flip ? y / 2 : x / 2) == half) result[size_t(at++)] = y * 4 + x;
    return result;
}
void attempt(const Tile& tile, const std::array<int, 8>& at, const Color& base, int bits, Half& best) {
    const Color wide{widen(base[0], bits), widen(base[1], bits), widen(base[2], bits)};
    for (int table = 0; table < 8; ++table) {
        Half now{base, table, 0, {}};
        std::array<Color, 4> colors;
        for (int i = 0; i < 4; ++i)
            for (size_t c = 0; c < 3; ++c)
                colors[size_t(i)][c] = byte(wide[c] + shade(table, i));
        for (size_t i = 0; i < 8 && now.error < best.error; ++i) {
            int least = 1 << 30;
            for (int j = 0; j < 4; ++j)
                if (const int d = distance(tile[size_t(at[i])], colors[size_t(j)]); d < least) least = d, now.index[i] = uint8_t(j);
            now.error += least;
        }
        if (now.error < best.error) best = now;
    }
}
Half half(const Tile& tile, const std::array<int, 8>& at, int bits, bool best) {
    std::array<float, 3> mean{};
    for (const int i : at)
        for (size_t c = 0; c < 3; ++c)
            mean[c] += float(tile[size_t(i)][c]) / 8;
    const auto rounded = [&](const std::array<float, 3>& value, float shift) {
        return Color{narrow(value[0] + shift, bits), narrow(value[1] + shift, bits), narrow(value[2] + shift, bits)};
    };
    Half result;
    attempt(tile, at, rounded(mean, 0), bits, result);
    if (!best) return result;
    for (const float shift : {-12.f, 12.f, -28.f, 28.f})
        attempt(tile, at, rounded(mean, shift), bits, result);
    // The best color for the shades that the pixels chose.
    for (int round = 0; round < 2; ++round) {
        std::array<float, 3> ideal{};
        for (size_t i = 0; i < 8; ++i)
            for (size_t c = 0; c < 3; ++c)
                ideal[c] += float(tile[size_t(at[i])][c] - shade(result.table, result.index[i])) / 8;
        const auto before = result.error;
        attempt(tile, at, rounded(ideal, 0), bits, result);
        if (result.error == before) break;
    }
    return result;
}
uint64_t planes(const std::array<Color, 3>& p) {
    const auto& [o, h, v] = p;
    uint64_t low = uint64_t(h[1]) << 25 | uint64_t(h[2]) << 19 | uint64_t(v[0]) << 13 | uint64_t(v[1]) << 6 | uint64_t(v[2]);
    low |= uint64_t(h[0] & 1) << 32 | uint64_t(1) << 33 | uint64_t(h[0] >> 1) << 34;
    uint64_t bits = low | uint64_t(o[0]) << 57 | uint64_t(o[1] >> 6) << 56 | uint64_t(o[1] & 63) << 49 |
                    uint64_t(o[2] >> 5) << 48 | uint64_t(o[2] >> 3 & 3) << 43 | uint64_t(o[2] & 7) << 39;
    const auto sum = [&](int shift) {
        const int first = int(bits >> (shift + 3) & 31), step = int(bits >> shift & 7);
        return first + (step > 3 ? step - 8 : step);
    };
    const auto inside = [](int value) { return value >= 0 && value <= 31; };
    // Free bits tell this kind of block from the others: only blue must leave its range.
    if (!inside(sum(56))) bits |= uint64_t(1) << 63;
    if (!inside(sum(48))) bits |= uint64_t(1) << 55;
    for (const uint64_t spare : {uint64_t(0), uint64_t(7) << 45, uint64_t(1) << 42, uint64_t(7) << 45 | uint64_t(1) << 42}) {
        const auto before = bits;
        bits |= spare;
        if (!inside(sum(40))) break;
        bits = before;
    }
    return bits;
}
int along(int o, int h, int v, int x, int y) {
    return byte((x * (h - o) + y * (v - o) + 4 * o + 2) >> 2);
}
void shapeOfPlanes(uint64_t bits, std::array<Color, 3>& p) {
    p[0] = {widen(int(bits >> 57 & 63), 6), widen(int((bits >> 56 & 1) << 6 | (bits >> 49 & 63)), 7),
            widen(int((bits >> 48 & 1) << 5 | (bits >> 43 & 3) << 3 | (bits >> 39 & 7)), 6)};
    p[1] = {widen(int((bits >> 34 & 31) << 1 | (bits >> 32 & 1)), 6), widen(int(bits >> 25 & 127), 7), widen(int(bits >> 19 & 63), 6)};
    p[2] = {widen(int(bits >> 13 & 63), 6), widen(int(bits >> 6 & 127), 7), widen(int(bits & 63), 6)};
}
uint64_t etc(const Tile& tile, bool best) {
    int least = 1 << 30;
    uint64_t result = 0;
    for (const bool flip : {false, true}) {
        const auto one = places(flip, 0), two = places(flip, 1);
        for (const int bits : {5, 4}) {
            const auto a = half(tile, one, bits, best), b = half(tile, two, bits, best);
            if (a.error + b.error >= least) continue;
            uint64_t block = 0;
            if (bits == 5) {
                bool fits = true;
                for (size_t c = 0; c < 3; ++c) {
                    const int step = b.base[c] - a.base[c];
                    fits = fits && step >= -4 && step <= 3;
                    block |= uint64_t(a.base[c]) << (59 - 8 * c) | uint64_t(step & 7) << (56 - 8 * c);
                }
                if (!fits) continue;
                block |= uint64_t(1) << 33;
            } else {
                for (size_t c = 0; c < 3; ++c)
                    block |= uint64_t(a.base[c]) << (60 - 8 * c) | uint64_t(b.base[c]) << (56 - 8 * c);
            }
            block |= uint64_t(a.table) << 37 | uint64_t(b.table) << 34 | uint64_t(flip) << 32;
            const auto write = [&](const std::array<int, 8>& at, const Half& from) {
                for (size_t i = 0; i < 8; ++i) {
                    const int pixel = at[i] % 4 * 4 + at[i] / 4;
                    block |= uint64_t(from.index[i] >> 1) << (16 + pixel) | uint64_t(from.index[i] & 1) << pixel;
                }
            };
            write(one, a), write(two, b);
            least = a.error + b.error;
            result = block;
        }
    }
    // A slope through all pixels, for skies and other smooth places.
    std::array<Color, 3> p{};
    for (size_t c = 0; c < 3; ++c) {
        float mean = 0, dx = 0, dy = 0;
        for (int i = 0; i < 16; ++i) {
            const float value = tile[size_t(i)][c];
            mean += value / 16;
            dx += value * (float(i % 4) - 1.5f) / 20;
            dy += value * (float(i / 4) - 1.5f) / 20;
        }
        const float corner = mean - 1.5f * (dx + dy);
        const int bits = c == 1 ? 7 : 6;
        p[0][c] = narrow(corner, bits), p[1][c] = narrow(corner + 4 * dx, bits), p[2][c] = narrow(corner + 4 * dy, bits);
    }
    const auto block = planes(p);
    std::array<Color, 3> wide;
    shapeOfPlanes(block, wide);
    int error = 0;
    for (int i = 0; i < 16; ++i) {
        Color color;
        for (size_t c = 0; c < 3; ++c)
            color[c] = along(wide[0][c], wide[1][c], wide[2][c], i % 4, i / 4);
        error += distance(tile[size_t(i)], color);
    }
    return error < least ? block : result;
}
void readEtc(uint64_t block, Tile& tile) {
    Color a, b;
    if (block >> 33 & 1) {
        for (size_t c = 0; c < 3; ++c) {
            const int first = int(block >> (59 - 8 * c) & 31), step = int(block >> (56 - 8 * c) & 7);
            const int second = first + (step > 3 ? step - 8 : step);
            if (second < 0 || second > 31) {
                if (c != 2) throw std::runtime_error("unsupported kind of block in an image");
                std::array<Color, 3> p;
                shapeOfPlanes(block, p);
                for (int i = 0; i < 16; ++i)
                    for (size_t k = 0; k < 3; ++k)
                        tile[size_t(i)][k] = uint8_t(along(p[0][k], p[1][k], p[2][k], i % 4, i / 4));
                return;
            }
            a[c] = widen(first, 5), b[c] = widen(second, 5);
        }
    } else {
        for (size_t c = 0; c < 3; ++c)
            a[c] = widen(int(block >> (60 - 8 * c) & 15), 4), b[c] = widen(int(block >> (56 - 8 * c) & 15), 4);
    }
    const bool flip = block >> 32 & 1;
    for (int i = 0; i < 16; ++i) {
        const int x = i % 4, y = i / 4, pixel = x * 4 + y;
        const bool second = (flip ? y : x) > 1;
        const int index = int(block >> (16 + pixel) & 1) << 1 | int(block >> pixel & 1);
        const int step = shade(int(block >> (second ? 34 : 37) & 7), index);
        for (size_t c = 0; c < 3; ++c)
            tile[size_t(i)][c] = uint8_t(byte((second ? b : a)[c] + step));
    }
}

constexpr int8_t steps[16][8] = {
    {-3, -6, -9, -15, 2, 5, 8, 14}, {-3, -7, -10, -13, 2, 6, 9, 12}, {-2, -5, -8, -13, 1, 4, 7, 12},
    {-2, -4, -6, -13, 1, 3, 5, 12}, {-3, -6, -8, -12, 2, 5, 7, 11},  {-3, -7, -9, -11, 2, 6, 8, 10},
    {-4, -7, -8, -11, 3, 6, 7, 10}, {-3, -5, -8, -11, 2, 4, 7, 10},  {-2, -6, -8, -10, 1, 5, 7, 9},
    {-2, -5, -8, -10, 1, 4, 7, 9},  {-2, -4, -8, -10, 1, 3, 7, 9},   {-2, -5, -7, -10, 1, 4, 6, 9},
    {-3, -4, -7, -10, 2, 3, 6, 9},  {-1, -2, -3, -10, 0, 1, 2, 9},   {-4, -6, -8, -9, 3, 5, 7, 8},
    {-3, -5, -7, -9, 2, 4, 6, 8}};
// One channel. With eleven bits, values count in eighths.
int eacValue(int base, int factor, int step, bool fine) {
    if (!fine) return byte(base + step * factor);
    return std::clamp(base * 8 + 4 + step * (factor ? factor * 8 : 1), 0, 2047);
}
uint64_t eac(const std::array<uint8_t, 16>& values, bool fine, bool best) {
    const auto [low, high] = std::ranges::minmax(values);
    const int range = high - low;
    if (!range && !fine) return uint64_t(low) << 56 | uint64_t(1) << 52 | uint64_t(13) << 48 | 0x924924924924ull;
    int64_t least = INT64_MAX;
    uint64_t result = 0;
    for (int table = 0; table < 16; ++table) {
        const int span = steps[table][7] - steps[table][3];
        const int about = std::clamp(int(std::lround(float(range) / float(span))), 1, 15);
        for (int factor = std::max(1, about - (best ? 1 : 0)); factor <= std::min(15, about + 1); ++factor) {
            const int middle = low - steps[table][3] * factor;
            for (const int base : {middle, (low + high + factor) / 2, middle - (span * factor - range) / 2}) {
                if (base < 0 || base > 255) continue;
                int64_t error = 0;
                uint64_t bits = uint64_t(base) << 56 | uint64_t(factor) << 52 | uint64_t(table) << 48;
                for (int i = 0; i < 16 && error < least; ++i) {
                    int nearest = 0;
                    int64_t gap = INT64_MAX;
                    // White and black must stay what they are.
                    const int goal = fine ? int(std::lround(float(values[size_t(i)]) * 2047 / 255)) : values[size_t(i)];
                    for (int j = 0; j < 8; ++j) {
                        const int64_t off = eacValue(base, factor, steps[table][j], fine) - goal;
                        if (off * off < gap) gap = off * off, nearest = j;
                    }
                    error += gap;
                    bits |= uint64_t(nearest) << (45 - 3 * (i % 4 * 4 + i / 4));
                }
                if (error < least) least = error, result = bits;
            }
        }
    }
    return result;
}
void readEac(uint64_t block, bool fine, size_t channel, Tile& tile) {
    const int base = int(block >> 56), factor = int(block >> 52 & 15);
    const auto& row = steps[block >> 48 & 15];
    for (int i = 0; i < 16; ++i) {
        const int value = eacValue(base, factor, row[block >> (45 - 3 * (i % 4 * 4 + i / 4)) & 7], fine);
        tile[size_t(i)][channel] = uint8_t(fine ? (value * 255 + 1023) / 2047 : value);
    }
}

int join(const Color& c) {
    return c[0] << 11 | c[1] << 5 | c[2];
}
Color split(int value) {
    return {widen(value >> 11, 5), widen(value >> 5 & 63, 6), widen(value & 31, 5)};
}
void mixes(int first, int second, std::array<Color, 4>& out) {
    out[0] = split(first), out[1] = split(second);
    for (size_t c = 0; c < 3; ++c) {
        out[2][c] = (2 * out[0][c] + out[1][c]) / 3;
        out[3][c] = (out[0][c] + 2 * out[1][c]) / 3;
    }
}
uint64_t bc1(const Tile& tile, bool best) {
    using Point = std::array<float, 3>;
    Point mean{};
    for (const auto& pixel : tile)
        for (size_t c = 0; c < 3; ++c)
            mean[c] += float(pixel[c]) / 16;
    std::array<float, 6> spread{};
    for (const auto& pixel : tile) {
        const float r = float(pixel[0]) - mean[0], g = float(pixel[1]) - mean[1], b = float(pixel[2]) - mean[2];
        const std::array<float, 6> part{r * r, r * g, r * b, g * g, g * b, b * b};
        for (size_t i = 0; i < 6; ++i)
            spread[i] += part[i];
    }
    Point axis{1, 1, 1};
    for (int i = 0; i < 6; ++i) {
        const Point next{spread[0] * axis[0] + spread[1] * axis[1] + spread[2] * axis[2],
                         spread[1] * axis[0] + spread[3] * axis[1] + spread[4] * axis[2],
                         spread[2] * axis[0] + spread[4] * axis[1] + spread[5] * axis[2]};
        const float size = std::max({std::abs(next[0]), std::abs(next[1]), std::abs(next[2])});
        if (size < 1e-6f) break;
        axis = {next[0] / size, next[1] / size, next[2] / size};
    }
    float low = 1e9f, high = -1e9f;
    const float weight = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
    for (const auto& pixel : tile) {
        float at = 0;
        for (size_t c = 0; c < 3; ++c)
            at += (float(pixel[c]) - mean[c]) * axis[c] / weight;
        low = std::min(low, at), high = std::max(high, at);
    }
    const float inset = (high - low) / 32;
    Point from, to;
    for (size_t c = 0; c < 3; ++c)
        from[c] = mean[c] + axis[c] * (high - inset), to[c] = mean[c] + axis[c] * (low + inset);
    uint64_t result = 0;
    int least = 1 << 30;
    for (int round = 0; round < (best ? 4 : 1); ++round) {
        const auto pack = [](const Point& p) {
            return join({narrow(p[0], 5), narrow(p[1], 6), narrow(p[2], 5)});
        };
        int first = pack(from), second = pack(to);
        if (first < second) std::swap(first, second);
        std::array<Color, 4> colors;
        mixes(first, second, colors);
        uint32_t bits = 0;
        int error = 0;
        std::array<int, 16> chosen{};
        for (size_t i = 0; i < 16; ++i) {
            int gap = 1 << 30;
            // Equal ends would mean another kind of block, where only the first color is safe.
            for (int j = 0; j < (first == second ? 1 : 4); ++j)
                if (const int d = distance(tile[i], colors[size_t(j)]); d < gap) gap = d, chosen[i] = j;
            error += gap;
            bits |= uint32_t(chosen[i]) << (2 * i);
        }
        if (error >= least) break;
        least = error;
        result = uint64_t(first) | uint64_t(second) << 16 | uint64_t(bits) << 32;
        // The best ends for the mixes that the pixels chose.
        constexpr float share[4] = {1, 0, 2.f / 3, 1.f / 3};
        float aa = 0, ab = 0, bb = 0;
        Point ax{}, bx{};
        for (size_t i = 0; i < 16; ++i) {
            const float a = share[chosen[i]], b = 1 - a;
            aa += a * a, ab += a * b, bb += b * b;
            for (size_t c = 0; c < 3; ++c)
                ax[c] += a * float(tile[i][c]), bx[c] += b * float(tile[i][c]);
        }
        const float all = aa * bb - ab * ab;
        if (std::abs(all) < 1e-4f) break;
        for (size_t c = 0; c < 3; ++c) {
            from[c] = std::clamp((ax[c] * bb - bx[c] * ab) / all, 0.f, 255.f);
            to[c] = std::clamp((bx[c] * aa - ax[c] * ab) / all, 0.f, 255.f);
        }
    }
    return result;
}
void readBc1(uint64_t block, Tile& tile) {
    std::array<Color, 4> colors;
    mixes(int(block & 0xffff), int(block >> 16 & 0xffff), colors);
    for (size_t i = 0; i < 16; ++i)
        for (size_t c = 0; c < 3; ++c)
            tile[i][c] = uint8_t(colors[block >> (32 + 2 * i) & 3][c]);
}
std::array<int, 8> ramp(int high, int low) {
    std::array<int, 8> out{high, low};
    for (int i = 1; i < 7; ++i)
        out[size_t(i) + 1] = high > low ? ((7 - i) * high + i * low) / 7 : high;
    return out;
}
uint64_t bc4(const std::array<uint8_t, 16>& values) {
    const auto [low, high] = std::ranges::minmax(values);
    uint64_t block = uint64_t(high) | uint64_t(low) << 8;
    if (high == low) return block;
    const auto table = ramp(high, low);
    for (size_t i = 0; i < 16; ++i) {
        size_t nearest = 0;
        for (size_t j = 1; j < 8; ++j)
            if (std::abs(table[j] - values[i]) < std::abs(table[nearest] - values[i])) nearest = j;
        block |= uint64_t(nearest) << (16 + 3 * i);
    }
    return block;
}
void readBc4(uint64_t block, size_t channel, Tile& tile) {
    const auto table = ramp(int(block & 255), int(block >> 8 & 255));
    for (size_t i = 0; i < 16; ++i)
        tile[i][channel] = uint8_t(table[block >> (16 + 3 * i) & 7]);
}
void little(uint64_t value, uint8_t* out) {
    for (int i = 0; i < 8; ++i)
        out[i] = uint8_t(value >> (8 * i));
}
uint64_t little(const uint8_t* in) {
    uint64_t value = 0;
    for (int i = 0; i < 8; ++i)
        value |= uint64_t(in[i]) << (8 * i);
    return value;
}
std::array<uint8_t, 16> channel(const Tile& tile, size_t at) {
    std::array<uint8_t, 16> out;
    for (size_t i = 0; i < 16; ++i)
        out[i] = tile[i][at];
    return out;
}
void number(std::string& out, uint32_t value) {
    for (int i = 0; i < 4; ++i)
        out.push_back(char(value >> (8 * i)));
}
} // namespace

std::vector<uint8_t> encodeBlocks(Blocks format, std::span<const uint8_t> rgba, int width, int height, bool best) {
    const size_t size = blockBytes(format);
    std::vector<uint8_t> result(blocksOf(width) * blocksOf(height) * size);
    auto* out = result.data();
    for (int top = 0; top < height; top += 4)
        for (int left = 0; left < width; left += 4, out += size) {
            Tile tile;
            for (int i = 0; i < 16; ++i) {
                const int x = std::min(left + i % 4, width - 1), y = std::min(top + i / 4, height - 1);
                std::memcpy(tile[size_t(i)].data(), &rgba[(size_t(y) * size_t(width) + size_t(x)) * 4], 4);
            }
            switch (format) {
            case Blocks::Etc2: big(etc(tile, best), out); break;
            case Blocks::Etc2Alpha: big(eac(channel(tile, 3), false, best), out), big(etc(tile, best), out + 8); break;
            case Blocks::Eac2: big(eac(channel(tile, 0), true, best), out), big(eac(channel(tile, 1), true, best), out + 8); break;
            case Blocks::Bc1: little(bc1(tile, best), out); break;
            case Blocks::Bc3: little(bc4(channel(tile, 3)), out), little(bc1(tile, best), out + 8); break;
            case Blocks::Bc5: little(bc4(channel(tile, 0)), out), little(bc4(channel(tile, 1)), out + 8); break;
            }
        }
    return result;
}
void decodeBlocks(Blocks format, std::span<const uint8_t> blocks, int width, int height, std::span<uint8_t> rgba) {
    const size_t size = blockBytes(format);
    if (blocks.size() != blocksOf(width) * blocksOf(height) * size || rgba.size() != size_t(width) * size_t(height) * 4)
        throw std::runtime_error("invalid compressed image");
    const auto* in = blocks.data();
    for (int top = 0; top < height; top += 4)
        for (int left = 0; left < width; left += 4, in += size) {
            Tile tile;
            for (auto& pixel : tile)
                pixel = {0, 0, 0, 255};
            switch (format) {
            case Blocks::Etc2: readEtc(big(in), tile); break;
            case Blocks::Etc2Alpha: readEtc(big(in + 8), tile), readEac(big(in), false, 3, tile); break;
            case Blocks::Eac2: readEac(big(in), true, 0, tile), readEac(big(in + 8), true, 1, tile); break;
            case Blocks::Bc1: readBc1(little(in), tile); break;
            case Blocks::Bc3: readBc1(little(in + 8), tile), readBc4(little(in), 3, tile); break;
            case Blocks::Bc5: readBc4(little(in), 0, tile), readBc4(little(in + 8), 1, tile); break;
            }
            if (format == Blocks::Eac2 || format == Blocks::Bc5)
                for (auto& pixel : tile) {
                    const float x = float(pixel[0]) / 127.5f - 1, y = float(pixel[1]) / 127.5f - 1;
                    pixel[2] = uint8_t(std::lround((std::sqrt(std::max(0.f, 1 - x * x - y * y)) + 1) * 127.5f));
                }
            for (int i = 0; i < 16; ++i)
                if (const int x = left + i % 4, y = top + i / 4; x < width && y < height)
                    std::memcpy(&rgba[(size_t(y) * size_t(width) + size_t(x)) * 4], tile[size_t(i)].data(), 4);
        }
}

int Packed::stripRows(const Level& level) const {
    return int(std::max<size_t>(1, stripBytes / (blocksOf(level.width) * blockBytes(format))));
}
std::vector<uint8_t> Packed::strip(size_t at, size_t index) const {
    const auto& level = levels.at(at);
    const auto& [offset, size] = level.strips.at(index);
    const size_t row = blocksOf(level.width) * blockBytes(format), rows = size_t(stripRows(level));
    std::vector<uint8_t> out(std::min(rows, blocksOf(level.height) - index * rows) * row);
    auto length = uLongf(out.size());
    if (uncompress(out.data(), &length, reinterpret_cast<const Bytef*>(data.data()) + offset, size) != Z_OK || length != out.size())
        throw std::runtime_error("damaged compressed image");
    return out;
}
std::vector<uint8_t> Packed::blocks(size_t level) const {
    std::vector<uint8_t> out;
    out.reserve(levels.at(level).bytes(format));
    for (size_t i = 0; i < levels[level].strips.size(); ++i) {
        const auto part = strip(level, i);
        out.insert(out.end(), part.begin(), part.end());
    }
    return out;
}
std::vector<uint8_t> Packed::pixels(size_t level) const {
    const auto& [width, height, strips] = levels.at(level);
    std::vector<uint8_t> out(size_t(width) * size_t(height) * 4);
    decodeBlocks(format, blocks(level), width, height, out);
    return out;
}

// "CTEX", a version, the format, two spare bytes, the width, the height, the size of each strip and
// then the strips from the largest version of the image to the smallest.
static std::vector<Packed::Level> layout(const Packed& packed, int width, int height) {
    std::vector<Packed::Level> levels;
    for (;; width = std::max(1, width / 2), height = std::max(1, height / 2)) {
        Packed::Level level{width, height, {}};
        const size_t rows = size_t(packed.stripRows(level));
        level.strips.resize((blocksOf(height) + rows - 1) / rows);
        levels.push_back(std::move(level));
        if (width == 1 && height == 1) return levels;
    }
}
bool isPacked(std::span<const uint8_t> bytes) {
    return bytes.size() >= 4 && !std::memcmp(bytes.data(), "CTEX", 4);
}
std::shared_ptr<const Packed> readPacked(std::span<const uint8_t> bytes) {
    const auto fail = [] { throw std::runtime_error("damaged compressed image"); };
    const auto at = [&](size_t offset) {
        return uint32_t(bytes[offset]) | uint32_t(bytes[offset + 1]) << 8 | uint32_t(bytes[offset + 2]) << 16 | uint32_t(bytes[offset + 3]) << 24;
    };
    if (bytes.size() < 16 || !isPacked(bytes)) fail();
    if (bytes[4] != 1) throw std::runtime_error("a compressed image comes from a newer Castrel Engine");
    if (bytes[5] < 1 || bytes[5] > 6) fail();
    auto result = std::make_shared<Packed>();
    result->format = Blocks(bytes[5]);
    const auto width = at(8), height = at(12);
    if (!width || !height || width > 8192 || height > 8192) fail();
    result->levels = layout(*result, int(width), int(height));
    size_t next = 16;
    for (const auto& level : result->levels)
        next += level.strips.size() * 4;
    if (next > bytes.size()) fail();
    size_t entry = 16;
    for (auto& level : result->levels)
        for (auto& strip : level.strips) {
            strip = {uint32_t(next), at(entry)};
            entry += 4;
            if (strip.size > bytes.size() - next) fail();
            next += strip.size;
        }
    if (next != bytes.size()) fail();
    result->data.assign(bytes.begin(), bytes.end());
    return result;
}
static std::string write(Blocks format, int width, int height, const std::vector<std::vector<uint8_t>>& levels, int effort) {
    Packed shape{format, {}, {}};
    shape.levels = layout(shape, width, height);
    std::string head = "CTEX", body;
    head += {char(1), char(format), 0, 0};
    number(head, uint32_t(width)), number(head, uint32_t(height));
    for (size_t i = 0; i < shape.levels.size(); ++i) {
        const auto& level = shape.levels[i];
        const size_t step = size_t(shape.stripRows(level)) * blocksOf(level.width) * blockBytes(format);
        for (size_t from = 0; from < levels[i].size(); from += step) {
            const auto size = uLong(std::min(step, levels[i].size() - from));
            std::vector<uint8_t> small(compressBound(size));
            auto length = uLongf(small.size());
            if (compress2(small.data(), &length, levels[i].data() + from, size, effort) != Z_OK)
                throw std::runtime_error("cannot compress an image");
            number(head, uint32_t(length));
            body.append(reinterpret_cast<const char*>(small.data()), length);
        }
    }
    return head + body;
}
std::string packImage(std::span<const uint8_t> rgba, int width, int height, BlockFamily family, bool normals, bool best) {
    if (width < 1 || height < 1 || width > 8192 || height > 8192 || rgba.size() != size_t(width) * size_t(height) * 4)
        throw std::runtime_error("invalid image");
    bool opaque = true;
    for (size_t i = 3; i < rgba.size(); i += 4)
        opaque = opaque && rgba[i] == 255;
    const bool phone = family == BlockFamily::Phone;
    const auto format = normals ? phone ? Blocks::Eac2 : Blocks::Bc5
                        : opaque   ? phone ? Blocks::Etc2 : Blocks::Bc1
                                   : phone ? Blocks::Etc2Alpha : Blocks::Bc3;
    std::vector<std::vector<uint8_t>> levels;
    std::vector<uint8_t> now(rgba.begin(), rgba.end());
    int w = width, h = height;
    while (true) {
        levels.push_back(encodeBlocks(format, now, w, h, best));
        if (w == 1 && h == 1) break;
        const int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
        std::vector<uint8_t> next(size_t(nw) * size_t(nh) * 4);
        for (int y = 0; y < nh; ++y)
            for (int x = 0; x < nw; ++x) {
                std::array<int, 4> sum{};
                int plain[3]{}, parts = 0;
                // An odd side gives its last row to the pixel before it.
                for (int j = y * h / nh; j < std::max(y * h / nh + 1, (y + 1) * h / nh); ++j)
                    for (int i = x * w / nw; i < std::max(x * w / nw + 1, (x + 1) * w / nw); ++i) {
                        const auto* p = &now[(size_t(j) * size_t(w) + size_t(i)) * 4];
                        for (size_t c = 0; c < 3; ++c)
                            sum[c] += p[c] * p[3], plain[c] += p[c];
                        sum[3] += p[3];
                        ++parts;
                    }
                // What cannot be seen does not color the rest.
                auto* out = &next[(size_t(y) * size_t(nw) + size_t(x)) * 4];
                for (size_t c = 0; c < 3; ++c)
                    out[c] = uint8_t(sum[3] ? (sum[c] + sum[3] / 2) / sum[3] : plain[c] / parts);
                out[3] = uint8_t((sum[3] + parts / 2) / parts);
                if (normals) {
                    float v[3], size = 0;
                    for (size_t c = 0; c < 3; ++c)
                        v[c] = float(plain[c]) / float(parts) / 127.5f - 1, size += v[c] * v[c];
                    size = std::sqrt(std::max(size, 1e-6f));
                    for (size_t c = 0; c < 3; ++c)
                        out[c] = uint8_t(std::lround((v[c] / size + 1) * 127.5f));
                }
            }
        now = std::move(next);
        w = nw, h = nh;
    }
    return write(format, width, height, levels, best ? 9 : 1);
}
std::shared_ptr<const Packed> repack(const Packed& from, BlockFamily family) {
    const auto to = [&] {
        const bool phone = family == BlockFamily::Phone;
        switch (from.format) {
        case Blocks::Etc2:
        case Blocks::Bc1: return phone ? Blocks::Etc2 : Blocks::Bc1;
        case Blocks::Eac2:
        case Blocks::Bc5: return phone ? Blocks::Eac2 : Blocks::Bc5;
        default: return phone ? Blocks::Etc2Alpha : Blocks::Bc3;
        }
    }();
    std::vector<std::vector<uint8_t>> levels;
    for (size_t i = 0; i < from.levels.size(); ++i)
        levels.push_back(encodeBlocks(to, from.pixels(i), from.levels[i].width, from.levels[i].height, false));
    const auto bytes = write(to, from.width(), from.height(), levels, 1);
    return readPacked({reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()});
}
std::shared_ptr<const Packed> fitting(std::shared_ptr<const Packed> image) {
    const unsigned support = blockSupport, own = image->format <= Blocks::Eac2 ? 1 : 2;
    if (support & own) return image;
    return support ? repack(*image, support & 1 ? BlockFamily::Phone : BlockFamily::Desktop) : nullptr;
}
} // namespace castrel
