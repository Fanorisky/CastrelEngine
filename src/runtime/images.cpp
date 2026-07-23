#include "images.hpp"
#include "files.hpp"
#include <csetjmp>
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

Bitmap decodeImage(std::span<const uint8_t> bytes) {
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
    return decodeImage({reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()});
}
} // namespace castrel
