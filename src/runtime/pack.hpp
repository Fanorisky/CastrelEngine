#pragma once
// A pack holds "CSTL", the length of a JSON index as a little-endian uint32, the index and then
// the files. An index entry is [name, size, checksum, offset]. Without an offset, the file
// follows the one before it. A size of -1 hides the file of an earlier pack.
#include <array>
#include <cstdint>
#include <string_view>

namespace castrel {
inline uint32_t crc32(std::string_view data) {
    static constexpr auto table = [] {
        std::array<uint32_t, 256> values{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t value = i;
            for (int bit = 0; bit < 8; ++bit)
                value = value >> 1 ^ (value & 1 ? 0xedb88320u : 0);
            values[i] = value;
        }
        return values;
    }();
    uint32_t crc = 0xffffffff;
    for (const char c : data)
        crc = crc >> 8 ^ table[(crc ^ static_cast<unsigned char>(c)) & 255];
    return ~crc;
}
} // namespace castrel
