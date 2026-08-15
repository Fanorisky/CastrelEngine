// Makes assets smaller for a release, as the `assets` field of rook.json asks.
#pragma once
#include "../src/graphics/blocks.hpp"
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace castrel::tools {
struct Conversion {
    bool ogg = false, png = false;
    std::vector<std::string> keep, compress;
    BlockFamily family = BlockFamily::Desktop;
    // Pictures that models read as directions.
    std::vector<std::string> normals;
    // Throws if a field is unknown or has the wrong type.
    static Conversion parse(const nlohmann::json& settings);
    bool wants(std::string_view name) const;
    bool compresses(std::string_view name) const;
};
// Return nothing if the file is not of that kind or would not get smaller.
std::optional<std::string> smallerSound(std::string_view wav);
std::optional<std::string> smallerImage(std::string_view png);
// Return nothing if the file has no picture whose sides are multiples of four.
std::optional<std::string> compressedImage(std::string_view image, BlockFamily family, bool normals);
std::optional<std::string> compressedModel(std::string_view glb, BlockFamily family);
// The files that a .gltf file uses only as normal maps.
std::vector<std::string> normalMaps(std::string_view name, std::string_view gltf);
// Converts a file by its name and remembers the result for the next build.
std::optional<std::string> convert(std::string_view name, std::string_view data,
                                   const Conversion& settings, const std::filesystem::path& cache);
// Where conversions wait for the next build. Empty if there is no such place.
std::filesystem::path cacheFolder();
} // namespace castrel::tools
