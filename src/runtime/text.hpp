#pragma once
#include "../graphics/canvas.hpp"
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace rook {
class Fonts {
  public:
    struct Source;
    using Font = std::shared_ptr<Source>;
    static Font decode(const std::filesystem::path& path);
    explicit Fonts(castrel::Canvas& target) : canvas(target) {}
    int64_t store(Font source, int64_t replace = 0);
    void release(int64_t handle);
    // Extra pixels between letters and between lines.
    struct Spacing {
        double letters = 0, lines = 0;
    };
    struct Layout {
        double width, height;
        int lines;
    };
    Layout layout(int64_t handle, int64_t pixels, const std::string& text, double wrap,
                  bool draw = false, double x = 0, double y = 0, int64_t alignment = 0,
                  uint32_t rgb = 0xffffff, double alpha = 1, Spacing spacing = {0, 0},
                  int64_t visible = -1);
    static std::string backspace(std::string value);
    static int64_t boundary(std::string_view text, int64_t cursor, int64_t direction);

  private:
    castrel::Canvas& canvas;
    std::map<int64_t, Font> fonts;
    int64_t next = 1;
};
} // namespace rook
