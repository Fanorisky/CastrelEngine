#pragma once
#include "../graphics/canvas.hpp"
#include <filesystem>

namespace castrel {
Bitmap decodeImage(std::span<const uint8_t> bytes);
Bitmap readImage(const std::filesystem::path& file);
} // namespace castrel
