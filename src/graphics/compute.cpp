#include "compute.hpp"
#include "../rksl/rksl.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#ifdef __EMSCRIPTEN__
#include <webgl/webgl2.h>
#endif

namespace castrel {
namespace {
constexpr int64_t width = rksl::bufferWidth, limit = width * 2048;
}

Storage::Storage(Device* gpu, std::string layoutKinds, int64_t elements)
    : device(gpu), kinds(std::move(layoutKinds)),
      count(int(std::clamp<int64_t>(elements, 0, limit))), stride(int(kinds.size() + 3) / 4) {
    if (elements < 1 || elements * stride > limit)
        throw std::runtime_error("a buffer of these elements holds 1 to " +
                                 std::to_string(limit / stride));
    if (!device || device->recoverable) memory.resize(size_t(count) * size_t(stride) * 4);
    if (device) {
        create(nullptr);
        checkGL("creating a buffer");
    }
}
size_t Storage::rows() const {
    return (size_t(count) * size_t(stride) + size_t(width) - 1) / size_t(width);
}
void Storage::create(const int32_t* data) {
    // Whole rows, because an image is made of the buffer.
    std::vector<int32_t> all(rows() * size_t(width) * 4);
    if (data) std::copy_n(data, size_t(count) * size_t(stride) * 4, all.begin());
    front.emplace();
    back.emplace();
    for (auto* buffer : {&*back, &*front}) {
        glBindBuffer(GL_ARRAY_BUFFER, *buffer);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(all.size() * 4), all.data(), GL_DYNAMIC_COPY);
    }
    current = false;
}
void Storage::write(int64_t first, std::span<const double> numbers) {
    const auto size = kinds.size();
    if (numbers.size() % size)
        throw std::runtime_error("each element of this buffer has " + std::to_string(size) +
                                 " numbers");
    const auto elements = int64_t(numbers.size() / size);
    if (first < 0 || first > count - elements)
        throw std::runtime_error("the elements go past the " + std::to_string(count) +
                                 " of the buffer");
    if (!elements) return;
    std::vector<int32_t> data(size_t(elements) * size_t(stride) * 4);
    for (size_t i = 0; i < numbers.size(); ++i) {
        const double n = numbers[i];
        const char kind = kinds[i % size];
        const bool fits = kind == 'f' ? std::isfinite(float(n))
                                      : n == std::trunc(n) && n >= INT32_MIN && n <= INT32_MAX;
        if (!fits)
            throw std::runtime_error(kind == 'f' ? "a buffer needs finite numbers"
                                                 : "this number of the element is an Int, not " +
                                                       std::to_string(n));
        data[i / size * size_t(stride) * 4 + i % size] = kind == 'f'
                                                             ? std::bit_cast<int32_t>(float(n))
                                                         : kind == 'b' ? int32_t(n != 0)
                                                                       : int32_t(n);
    }
    const auto at = size_t(first) * size_t(stride) * 4;
    if (!memory.empty()) std::ranges::copy(data, memory.begin() + std::ptrdiff_t(at));
    if (!device) return;
    device->activate();
    device->flush();
    glBindBuffer(GL_ARRAY_BUFFER, *front);
    glBufferSubData(GL_ARRAY_BUFFER, GLintptr(at * 4), GLsizeiptr(data.size() * 4), data.data());
    checkFrame("writing a buffer");
    current = false;
    ++device->stats.uploads;
    device->stats.uploadBytes += data.size() * 4;
}
std::vector<double> Storage::read() {
    const auto size = size_t(count) * size_t(stride) * 4;
    std::vector<int32_t> data;
    if (device) {
        data.resize(size);
        device->activate();
        glBindBuffer(GL_COPY_READ_BUFFER, *front);
#ifdef __EMSCRIPTEN__
        glGetBufferSubData(GL_COPY_READ_BUFFER, 0, GLsizeiptr(size * 4), data.data());
#else
        const auto* mapped =
            glMapBufferRange(GL_COPY_READ_BUFFER, 0, GLsizeiptr(size * 4), GL_MAP_READ_BIT);
        if (mapped) {
            std::copy_n(static_cast<const int32_t*>(mapped), size, data.begin());
            glUnmapBuffer(GL_COPY_READ_BUFFER);
        }
#endif
        glBindBuffer(GL_COPY_READ_BUFFER, 0);
        checkGL("reading a buffer");
        ++device->stats.readbacks;
    }
    const auto& from = device ? data : memory;
    std::vector<double> result;
    result.reserve(size_t(count) * kinds.size());
    for (size_t i = 0; i < size_t(count); ++i)
        for (size_t k = 0; k < kinds.size(); ++k) {
            const auto bits = from[i * size_t(stride) * 4 + k];
            result.push_back(kinds[k] == 'f' ? double(std::bit_cast<float>(bits)) : double(bits));
        }
    return result;
}
GLuint Storage::view() {
    if (current) return *image;
    const bool fresh = !image;
    if (fresh) {
        image.emplace();
        // The name may be one that a deleted texture had.
        device->state.forget();
    }
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, *front);
    device->state.edit(*image);
    const auto height = GLsizei(rows());
    if (fresh) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32I, GLsizei(width), height, 0, GL_RGBA_INTEGER,
                     GL_INT, nullptr);
        for (auto name : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
            glTexParameteri(GL_TEXTURE_2D, name, GL_NEAREST);
        for (auto name : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
            glTexParameteri(GL_TEXTURE_2D, name, GL_CLAMP_TO_EDGE);
    } else
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GLsizei(width), height, GL_RGBA_INTEGER, GL_INT,
                        nullptr);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    current = true;
    return *image;
}
void Storage::run() {
    if (!layout) layout.emplace();
    device->state.bind(*layout);
    glBindBuffer(GL_ARRAY_BUFFER, *front);
    for (int i = 0; i < stride; ++i) {
        glVertexAttribIPointer(GLuint(i), 4, GL_INT, stride * 16,
                               reinterpret_cast<void*>(intptr_t(i) * 16));
        glEnableVertexAttribArray(GLuint(i));
    }
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, *back);
    glEnable(GL_RASTERIZER_DISCARD);
    glBeginTransformFeedback(GL_POINTS);
    glDrawArrays(GL_POINTS, 0, count);
    glEndTransformFeedback();
    glDisable(GL_RASTERIZER_DISCARD);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
    // WebGL refuses a buffer that is bound for anything else while it captures.
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    std::swap(*front, *back);
    current = false;
    checkFrame("running a kernel");
}
void Storage::lose() {
    front.reset();
    back.reset();
    image.reset();
    layout.reset();
}
void Storage::restore() {
    create(memory.data());
}
} // namespace castrel
