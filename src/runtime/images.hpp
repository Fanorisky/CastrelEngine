#pragma once
#include "../graphics/canvas.hpp"
#include <filesystem>

namespace castrel {
Bitmap decodeImage(std::span<const uint8_t> bytes);
// Keeps a compressed image as it is if the graphics card reads it.
Bitmap decodeTexture(std::span<const uint8_t> bytes);
// The frames lie side by side in ceil(sqrt(count)) columns, from left to right and top to bottom.
Bitmap decodeAseprite(std::span<const uint8_t> bytes);
bool isAseprite(std::span<const uint8_t> bytes);
std::vector<uint8_t> encodePng(int width, int height, const uint8_t* pixels, int pitch = 0);
Bitmap readImage(const std::filesystem::path& file);
} // namespace castrel
