#include "images.hpp"
#include "files.hpp"
#include <cmath>
#include <csetjmp>
#include <cstdio>
#include <jpeglib.h>
#include <png.h>
#include <stdexcept>

namespace castrel {
namespace {
struct Png {
    png_image image{};
    Png() { image.version = PNG_IMAGE_VERSION; }
    ~Png() { png_image_free(&image); }
};

struct Jpeg {
    jpeg_error_mgr errors{};
    jpeg_decompress_struct info{};
    std::jmp_buf failure;
    Bitmap result;
    std::vector<uint8_t> row;
    ~Jpeg() { jpeg_destroy_decompress(&info); }
    void read(std::span<const uint8_t> bytes) {
        info.err = jpeg_std_error(&errors);
        info.client_data = this;
        errors.error_exit = [](j_common_ptr ctx) {
            auto* owner = static_cast<Jpeg*>(ctx->client_data);
            std::longjmp(owner->failure, 1);
        };
        // All resources live in the caller-owned object across libjpeg's error exit.
        if (setjmp(failure)) throw std::runtime_error("invalid JPEG");
        jpeg_create_decompress(&info);
        jpeg_mem_src(&info, bytes.data(), bytes.size());
        jpeg_read_header(&info, TRUE);
        if (info.image_width > 8192 || info.image_height > 8192)
            throw std::runtime_error("JPEG exceeds 8192 pixels per side");
        info.out_color_space = JCS_RGB;
        jpeg_start_decompress(&info);
        result.width = int(info.output_width);
        result.height = int(info.output_height);
        result.pixels.resize(size_t(result.width) * result.height * 4);
        row.resize(size_t(result.width) * 3);
        while (info.output_scanline < info.output_height) {
            auto* rgb = row.data();
            auto* out = result.pixels.data() + info.output_scanline * result.width * 4;
            if (jpeg_read_scanlines(&info, &rgb, 1) != 1)
                throw std::runtime_error("truncated JPEG");
            for (int x = 0; x < result.width; ++x) {
                *out++ = *rgb++;
                *out++ = *rgb++;
                *out++ = *rgb++;
                *out++ = 255;
            }
        }
        jpeg_finish_decompress(&info);
        if (errors.num_warnings) throw std::runtime_error("incomplete JPEG");
    }
};
} // namespace

namespace {
uint16_t half(float value) {
    // Positive numbers only.
    if (!(value > 6e-8f)) return 0;
    int exponent;
    const float part = std::frexp(std::min(value, 65504.f), &exponent);
    if (exponent < -13) return uint16_t(std::lround(std::ldexp(part, exponent + 24)));
    return uint16_t(((exponent + 14) << 10) + std::lround((part * 2 - 1) * 1024));
}
// The image format of Radiance, whose pixels share one exponent for three colors.
Bitmap decodeRadiance(std::span<const uint8_t> bytes) {
    const auto bad = [] { throw std::runtime_error("invalid HDR image"); };
    size_t at = 0;
    const auto line = [&] {
        std::string text;
        while (at < bytes.size() && bytes[at] != '\n' && text.size() < 512) text += char(bytes[at++]);
        if (at++ >= bytes.size()) bad();
        return text;
    };
    std::string text = line();
    while (!text.empty()) {
        if (text.starts_with("FORMAT=") && !text.starts_with("FORMAT=32-bit_rle_rgbe"))
            throw std::runtime_error("an HDR image must hold RGBE colors");
        text = line();
    }
    int width = 0, height = 0;
    if (std::sscanf(line().c_str(), "-Y %d +X %d", &height, &width) != 2) bad();
    if (width < 1 || height < 1 || width > 8192 || height > 8192)
        throw std::runtime_error("HDR image exceeds 8192 pixels per side");
    Bitmap result{width, height, std::vector<uint8_t>(size_t(width) * size_t(height) * 4)};
    auto light = std::make_shared<std::vector<uint16_t>>(size_t(width) * size_t(height) * 3);
    std::vector<uint8_t> row(size_t(width) * 4);
    const size_t w = size_t(width);
    const auto next = [&] {
        if (at >= bytes.size()) bad();
        return bytes[at++];
    };
    for (size_t y = 0; y < size_t(height); ++y) {
        if (at + 4 > bytes.size()) bad();
        const bool packed = width >= 8 && width < 32768 && bytes[at] == 2 && bytes[at + 1] == 2 &&
                            (size_t(bytes[at + 2]) << 8 | bytes[at + 3]) == w;
        if (packed) {
            at += 4;
            for (size_t channel = 0; channel < 4; ++channel)
                for (size_t x = 0; x < w;) {
                    size_t count = next();
                    const bool same = count > 128;
                    if (same) count -= 128;
                    if (!count || count > w - x) bad();
                    const uint8_t value = same ? next() : uint8_t(0);
                    while (count--) row[x++ * 4 + channel] = same ? value : next();
                }
        } else {
            for (auto& value : row)
                value = next();
        }
        for (size_t x = 0; x < w; ++x) {
            const auto* in = &row[x * 4];
            auto* out = &result.pixels[(y * w + x) * 4];
            const float unit = in[3] ? std::ldexp(1.f, int(in[3]) - 136) : 0;
            for (size_t c = 0; c < 3; ++c) {
                const float value = in[3] ? (float(in[c]) + 0.5f) * unit : 0;
                (*light)[(y * w + x) * 3 + c] = half(value);
                out[c] = uint8_t(std::lround(std::pow(std::min(value / (1 + value * 0.52f), 1.f), 1 / 2.2f) * 255));
            }
            out[3] = 255;
        }
    }
    result.light = std::move(light);
    return result;
}
} // namespace

Bitmap decodeTexture(std::span<const uint8_t> bytes) {
    if (!isPacked(bytes)) return decodeImage(bytes);
    auto packed = readPacked(bytes);
    Bitmap result{packed->width(), packed->height(), {}};
    result.packed = fitting(packed);
    if (!result.packed) result.pixels = packed->pixels();
    return result;
}
Bitmap decodeImage(std::span<const uint8_t> bytes) {
    if (isPacked(bytes)) {
        const auto packed = readPacked(bytes);
        return {packed->width(), packed->height(), packed->pixels()};
    }
    if (bytes.size() >= 2 && bytes[0] == '#' && bytes[1] == '?') return decodeRadiance(bytes);
    if (bytes.size() >= 2 && bytes[0] == 0xff && bytes[1] == 0xd8) {
        Jpeg file;
        file.read(bytes);
        return std::move(file.result);
    }
    if (isAseprite(bytes)) return decodeAseprite(bytes);
    Png file;
    auto& img = file.image;
    if (!png_image_begin_read_from_memory(&img, bytes.data(), bytes.size()))
        throw std::runtime_error("cannot read PNG or JPEG");
    if (img.width > 8192 || img.height > 8192)
        throw std::runtime_error("PNG exceeds 8192 pixels per side");
    img.format = PNG_FORMAT_RGBA;
    Bitmap data{int(img.width), int(img.height), std::vector<uint8_t>(PNG_IMAGE_SIZE(img))};
    if (!png_image_finish_read(&img, nullptr, data.pixels.data(), 0, nullptr))
        throw std::runtime_error("invalid PNG");
    return data;
}
std::vector<uint8_t> encodePng(int width, int height, const uint8_t* pixels, int pitch) {
    Png file;
    auto& img = file.image;
    img.width = png_uint_32(width);
    img.height = png_uint_32(height);
    img.format = PNG_FORMAT_RGBA;
    std::vector<uint8_t> bytes;
    png_alloc_size_t size = 0;
    if (png_image_write_to_memory(&img, nullptr, &size, 0, pixels, pitch, nullptr)) {
        bytes.resize(size);
        if (png_image_write_to_memory(&img, bytes.data(), &size, 0, pixels, pitch, nullptr)) {
            bytes.resize(size);
            return bytes;
        }
    }
    throw std::runtime_error(std::string("cannot encode a PNG: ") + img.message);
}
Bitmap readImage(const std::filesystem::path& path) {
    const auto size = files::size(path);
    if (!size || size > 256 * 1024 * 1024) throw std::runtime_error("invalid image size");
    const auto bytes = files::read(path);
    return decodeTexture({reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()});
}
} // namespace castrel
