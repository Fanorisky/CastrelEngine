#pragma once
#include "gl.hpp"
#include <memory>
#include <string>

namespace castrel {
// Elements that kernels calculate. Every number takes 32 bits, and every element starts at a
// new group of four. Without a device the numbers stay in memory.
class Storage {
    Device* device;
    std::vector<int32_t> memory;
    // What the last run wrote, and room for the next one.
    std::optional<Buffer> front, back;
    std::optional<Texture> image;
    std::optional<Layout> layout;
    bool current = false;

    size_t rows() const;
    void create(const int32_t* data);

  public:
    // One letter for every number: f, i or b.
    const std::string kinds;
    const int count, stride;
    Storage(Device*, std::string kinds, int64_t count);
    void write(int64_t first, std::span<const double> numbers);
    std::vector<double> read();
    // The elements as an image that shaders read, one group of four in a pixel.
    GLuint view();
    // For kernels that write the elements where they are.
    GLuint shared() {
        current = false;
        return *front;
    }
    std::span<int32_t> values() { return memory; }
    // Runs the program in use once for every element, and captures its outputs.
    void run();
    // The numbers that the game wrote last return with a new context.
    void lose();
    void restore();
};
} // namespace castrel
