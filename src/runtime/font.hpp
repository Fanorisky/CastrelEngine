#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace rook {
// Each row uses the low five bits, leftmost pixel first.
inline std::array<uint8_t, 7> glyph(unsigned char ch) {
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    switch (ch) {
    case 'A':
        return {14, 17, 17, 31, 17, 17, 17};
    case 'B':
        return {30, 17, 17, 30, 17, 17, 30};
    case 'C':
        return {15, 16, 16, 16, 16, 16, 15};
    case 'D':
        return {30, 17, 17, 17, 17, 17, 30};
    case 'E':
        return {31, 16, 16, 30, 16, 16, 31};
    case 'F':
        return {31, 16, 16, 30, 16, 16, 16};
    case 'G':
        return {15, 16, 16, 23, 17, 17, 15};
    case 'H':
        return {17, 17, 17, 31, 17, 17, 17};
    case 'I':
        return {31, 4, 4, 4, 4, 4, 31};
    case 'J':
        return {7, 2, 2, 2, 2, 18, 12};
    case 'K':
        return {17, 18, 20, 24, 20, 18, 17};
    case 'L':
        return {16, 16, 16, 16, 16, 16, 31};
    case 'M':
        return {17, 27, 21, 21, 17, 17, 17};
    case 'N':
        return {17, 25, 25, 21, 19, 19, 17};
    case 'O':
        return {14, 17, 17, 17, 17, 17, 14};
    case 'P':
        return {30, 17, 17, 30, 16, 16, 16};
    case 'Q':
        return {14, 17, 17, 17, 21, 18, 13};
    case 'R':
        return {30, 17, 17, 30, 20, 18, 17};
    case 'S':
        return {15, 16, 16, 14, 1, 1, 30};
    case 'T':
        return {31, 4, 4, 4, 4, 4, 4};
    case 'U':
        return {17, 17, 17, 17, 17, 17, 14};
    case 'V':
        return {17, 17, 17, 17, 17, 10, 4};
    case 'W':
        return {17, 17, 17, 21, 21, 21, 10};
    case 'X':
        return {17, 17, 10, 4, 10, 17, 17};
    case 'Y':
        return {17, 17, 10, 4, 4, 4, 4};
    case 'Z':
        return {31, 1, 2, 4, 8, 16, 31};
    case '0':
        return {14, 17, 19, 21, 25, 17, 14};
    case '1':
        return {4, 12, 4, 4, 4, 4, 14};
    case '2':
        return {14, 17, 1, 2, 4, 8, 31};
    case '3':
        return {30, 1, 1, 14, 1, 1, 30};
    case '4':
        return {2, 6, 10, 18, 31, 2, 2};
    case '5':
        return {31, 16, 16, 30, 1, 1, 30};
    case '6':
        return {14, 16, 16, 30, 17, 17, 14};
    case '7':
        return {31, 1, 2, 4, 8, 8, 8};
    case '8':
        return {14, 17, 17, 14, 17, 17, 14};
    case '9':
        return {14, 17, 17, 15, 1, 1, 14};
    case ':':
        return {0, 4, 4, 0, 4, 4, 0};
    case '.':
        return {0, 0, 0, 0, 0, 6, 6};
    case ',':
        return {0, 0, 0, 0, 0, 4, 8};
    case '-':
        return {0, 0, 0, 31, 0, 0, 0};
    case '=':
        return {0, 0, 31, 0, 31, 0, 0};
    case '+':
        return {0, 4, 4, 31, 4, 4, 0};
    case '/':
        return {1, 1, 2, 4, 8, 16, 16};
    case '>':
        return {16, 8, 4, 2, 4, 8, 16};
    case '<':
        return {1, 2, 4, 8, 4, 2, 1};
    case '!':
        return {4, 4, 4, 4, 4, 0, 4};
    case '%':
        return {25, 25, 2, 4, 8, 19, 19};
    case '[':
        return {14, 8, 8, 8, 8, 8, 14};
    case ']':
        return {14, 2, 2, 2, 2, 2, 14};
    case '_':
        return {0, 0, 0, 0, 0, 0, 31};
    case ' ':
        return {};
    default:
        return {14, 17, 1, 2, 4, 0, 4};
    }
}
struct GlyphBox {
    uint8_t x, y, w, h;
};
// The pixels of a glyph as few boxes that do not overlap.
inline const std::vector<GlyphBox>& glyphBoxes(unsigned char ch) {
    static const auto all = [] {
        std::array<std::vector<GlyphBox>, 256> all;
        for (int c = 0; c < 256; ++c) {
            auto rows = glyph(uint8_t(c));
            for (int y = 0; y < 7; ++y)
                for (int x = 0; x < 5; ++x) {
                    int w = 0, h = 1;
                    while (x + w < 5 && rows[size_t(y)] & (16 >> (x + w)))
                        ++w;
                    if (!w) continue;
                    const int bits = ((1 << w) - 1) << (5 - x - w);
                    while (y + h < 7 && (rows[size_t(y + h)] & bits) == bits)
                        ++h;
                    for (int j = 0; j < h; ++j)
                        rows[size_t(y + j)] &= uint8_t(~bits);
                    all[size_t(c)].push_back({uint8_t(x), uint8_t(y), uint8_t(w), uint8_t(h)});
                }
        }
        return all;
    }();
    return all[ch];
}
} // namespace rook
