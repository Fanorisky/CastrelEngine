// Images as the graphics card stores them, in blocks of four by four pixels.
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace castrel {
// The first three work on every phone, the others on every desktop. Two channels hold normal maps.
enum class Blocks : uint8_t { Etc2 = 1, Etc2Alpha, Eac2, Bc1, Bc3, Bc5 };
enum class BlockFamily { Phone, Desktop };
constexpr size_t blockBytes(Blocks format) {
    return format == Blocks::Etc2 || format == Blocks::Bc1 ? 8 : 16;
}
constexpr size_t blocksOf(int side) {
    return (size_t(side) + 3) / 4;
}
std::vector<uint8_t> encodeBlocks(Blocks, std::span<const uint8_t> rgba, int width, int height, bool best);
// `rows` lines of blocks become pixels.
void decodeBlocks(Blocks, std::span<const uint8_t> blocks, int width, int height, std::span<uint8_t> rgba);

// An image with its smaller versions, compressed in strips that can be read one at a time.
struct Packed {
    struct Strip {
        uint32_t offset, size;
    };
    struct Level {
        int width, height;
        std::vector<Strip> strips;
        size_t bytes(Blocks format) const { return blocksOf(width) * blocksOf(height) * blockBytes(format); }
    };
    static constexpr size_t stripBytes = 256 * 1024;
    Blocks format;
    std::vector<Level> levels;
    std::string data;
    int width() const { return levels.front().width; }
    int height() const { return levels.front().height; }
    int stripRows(const Level& level) const;
    std::vector<uint8_t> strip(size_t level, size_t strip) const;
    std::vector<uint8_t> blocks(size_t level) const;
    std::vector<uint8_t> pixels(size_t level = 0) const;
};
bool isPacked(std::span<const uint8_t> bytes);
std::shared_ptr<const Packed> readPacked(std::span<const uint8_t> bytes);
// `normals` keeps only the first two channels, but those well.
std::string packImage(std::span<const uint8_t> rgba, int width, int height, BlockFamily, bool normals = false, bool best = true);
std::shared_ptr<const Packed> repack(const Packed&, BlockFamily);
// What the graphics card reads: one for the formats of phones, two for those of desktops.
inline std::atomic<unsigned> blockSupport = 0;
// The image in a format that the graphics card reads, or nothing if there is none.
std::shared_ptr<const Packed> fitting(std::shared_ptr<const Packed> image);
} // namespace castrel
