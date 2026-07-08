// Makes assets smaller for a release, as the `assets` field of rook.json asks.
#pragma once
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace castrel::tools {
struct Conversion {
    bool ogg = false, png = false;
    std::vector<std::string> keep;
    // Throws if a field is unknown or has the wrong type.
    static Conversion parse(const nlohmann::json& settings);
    bool wants(std::string_view name) const;
};
// Return nothing if the file is not of that kind or would not get smaller.
std::optional<std::string> smallerSound(std::string_view wav);
std::optional<std::string> smallerImage(std::string_view png);
// Converts a file by its name and remembers the result for the next build.
std::optional<std::string> convert(std::string_view name, std::string_view data,
                                   const std::filesystem::path& cache);
// Where conversions wait for the next build. Empty if there is no such place.
std::filesystem::path cacheFolder();
} // namespace castrel::tools
