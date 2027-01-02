#pragma once
// A pack holds "CSTL", the length of a JSON index as a little-endian uint32, the index and then
// the files. An index entry is [name, size, checksum, offset]. Without an offset, the file
// follows the one before it. A size of -1 hides the file of an earlier pack.
#include <array>
#include <cstdint>
#include <string_view>

namespace castrel {
// Table n holds the checksums of a byte with n zeros behind it.
inline constexpr auto crcTables = [] {
    std::array<std::array<uint32_t, 256>, 16> all{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t value = i;
        for (int bit = 0; bit < 8; ++bit)
            value = value >> 1 ^ (value & 1 ? 0xedb88320u : 0);
        all[0][i] = value;
    }
    for (size_t n = 1; n < all.size(); ++n)
        for (size_t i = 0; i < 256; ++i)
            all[n][i] = all[n - 1][i] >> 8 ^ all[0][all[n - 1][i] & 255];
    return all;
}();
// Takes sixteen bytes at a time.
constexpr uint32_t crc32(std::string_view data) {
    uint32_t crc = 0xffffffff;
    size_t at = 0;
    const auto byte = [&](size_t i) { return uint32_t(static_cast<unsigned char>(data[at + i])); };
    for (; data.size() - at >= 16; at += 16) {
        crc ^= byte(0) | byte(1) << 8 | byte(2) << 16 | byte(3) << 24;
        uint32_t next = crcTables[15][crc & 255] ^ crcTables[14][crc >> 8 & 255] ^ crcTables[13][crc >> 16 & 255] ^
                        crcTables[12][crc >> 24];
        for (size_t i = 4; i < 16; ++i)
            next ^= crcTables[15 - i][byte(i)];
        crc = next;
    }
    for (; at < data.size(); ++at)
        crc = crc >> 8 ^ crcTables[0][(crc ^ byte(0)) & 255];
    return ~crc;
}
static_assert(crc32("123456789") == 0xcbf43926);
} // namespace castrel
