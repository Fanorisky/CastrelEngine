#include "decoder.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <fstream>
#include <string_view>
#include <vector>
#define OV_EXCLUDE_STATIC_CALLBACKS
#include <vorbis/vorbisfile.h>

namespace rook {
namespace {
using Path = std::filesystem::path;

[[noreturn]] void fail(const char* message, const Path& path) {
    throw std::runtime_error(std::string(message) + ": " + path.string());
}

uint32_t little(const uint8_t* data, int bytes) {
    uint32_t value = 0;
    for (int i = 0; i < bytes; ++i)
        value |= uint32_t(data[i]) << (8 * i);
    return value;
}

struct Input {
    std::ifstream file;
    int64_t size = 0;
    explicit Input(const Path& path) : file(path, std::ios::binary | std::ios::ate) {
        size = file ? int64_t(file.tellg()) : -1;
        if (size < 0 || !std::filesystem::is_regular_file(path) || !seek(0))
            fail("cannot read WAV or Ogg Vorbis", path);
    }
    bool seek(int64_t offset) {
        file.clear();
        return bool(file.seekg(offset));
    }
    size_t read(void* data, size_t bytes) {
        file.read(static_cast<char*>(data), std::streamsize(bytes));
        file.clear();
        return size_t(file.gcount());
    }
};

class WavDecoder final : public Decoder {
    Input input;
    int64_t start = 0, position = 0;
    int width = 0;
    bool real = false;

    void format(uint32_t size, const Path& path) {
        std::array<uint8_t, 40> fmt{};
        size_t bytes = std::min<size_t>(size, fmt.size());
        if (bytes < 16 || input.read(fmt.data(), bytes) != bytes) fail("corrupt WAV format", path);
        uint32_t tag = little(&fmt[0], 2), rate = little(&fmt[4], 4), bits = little(&fmt[14], 2);
        if (tag == 0xfffe) {
            constexpr std::array<uint8_t, 14> guid{0, 0, 0,    0, 0x10, 0,    0x80,
                                                   0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
            if (bytes < 40 || !std::equal(guid.begin(), guid.end(), &fmt[26]))
                fail("unsupported WAV encoding, expected PCM or float", path);
            tag = little(&fmt[24], 2);
        }
        real = tag == 3;
        if (!(tag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) &&
            !(real && (bits == 32 || bits == 64)))
            fail("unsupported WAV encoding, expected PCM or float", path);
        channels = int(little(&fmt[2], 2));
        frequency = int(std::min(rate, uint32_t(INT32_MAX)));
        width = int(bits / 8);
        if (!channels || little(&fmt[12], 2) != uint32_t(channels * width))
            fail("corrupt WAV format", path);
    }
    float sample(const uint8_t* data) const {
        if (width == 1) return float(int(data[0]) - 128) / 128;
        if (width == 8)
            return float(
                std::bit_cast<double>(uint64_t(little(data + 4, 4)) << 32 | little(data, 4)));
        uint32_t bits = little(data, width);
        if (real) return std::bit_cast<float>(bits);
        return float(int32_t(bits << (32 - 8 * width))) / 2147483648.f;
    }

  public:
    explicit WavDecoder(const Path& path) : input(path) {
        std::array<uint8_t, 12> header{};
        if (input.read(header.data(), 12) != 12 || std::memcmp(&header[8], "WAVE", 4))
            fail("corrupt WAV header", path);
        for (int64_t offset = 12;;) {
            if (!input.seek(offset) || input.read(header.data(), 8) != 8)
                fail("truncated WAV, missing audio data", path);
            uint32_t size = little(&header[4], 4);
            offset += 8;
            if (!std::memcmp(header.data(), "data", 4)) {
                if (!width) fail("corrupt WAV format", path);
                int64_t available = input.size - offset;
                // Encoders that write to a pipe leave the size at its maximum.
                if (size != UINT32_MAX && size > available) fail("truncated WAV", path);
                start = offset;
                frames = std::min<int64_t>(size, available) / (channels * width);
                break;
            }
            if (!std::memcmp(header.data(), "fmt ", 4)) format(size, path);
            offset += int64_t(size) + (size & 1);
        }
        check(path);
        if (!seek(0)) fail("cannot read WAV or Ogg Vorbis", path);
    }
    bool seek(int64_t frame) override {
        if (frame < 0 || frame > frames || !input.seek(start + frame * channels * width))
            return false;
        position = frame;
        return true;
    }
    int64_t read(float* output, int64_t count) override {
        std::array<uint8_t, 12288> block;
        int stride = channels * width;
        int64_t done = 0;
        count = std::min(count, frames - position);
        while (done < count) {
            auto wanted = size_t(std::min<int64_t>(count - done, int64_t(block.size()) / stride));
            size_t got = input.read(block.data(), wanted * stride) / stride;
            for (size_t i = 0; i < got * channels; ++i)
                *output++ = sample(&block[i * width]);
            done += int64_t(got);
            if (got < wanted) break;
        }
        position += done;
        return done;
    }
};

class VorbisDecoder final : public Decoder {
    struct File : OggVorbis_File {
        File() : OggVorbis_File{} {}
        ~File() { ov_clear(this); }
    };
    Input input;
    File file;

    // The size of the page at the start of a view, or 0 if it is cut off.
    static size_t pageLength(std::string_view page) {
        if (page.size() < 27) return 0;
        size_t length = 27 + size_t(uint8_t(page[26]));
        if (page.size() < length) return 0;
        for (char lacing : page.substr(27, length - 27))
            length += uint8_t(lacing);
        return page.size() < length ? 0 : length;
    }

    // libvorbisfile silently shortens a file that lost its last pages.
    bool complete() {
        std::vector<char> tail(size_t(std::min<int64_t>(input.size, 65536)));
        if (!input.seek(input.size - int64_t(tail.size())) ||
            input.read(tail.data(), tail.size()) != tail.size())
            return false;
        std::string_view view(tail.data(), tail.size());
        // The marker can also occur inside a page, so follow pages up to the end of the stream.
        for (size_t first = 0; (first = view.find("OggS", first)) != view.npos; ++first) {
            bool ended = false;
            auto rest = view.substr(first);
            while (rest.starts_with("OggS")) {
                const size_t length = pageLength(rest);
                ended = length && (rest[5] & 4);
                if (!length) break;
                rest.remove_prefix(length);
            }
            if (ended) return true;
        }
        return false;
    }

  public:
    explicit VorbisDecoder(const Path& path) : input(path) {
        if (!complete()) fail("truncated Ogg Vorbis", path);
        ov_callbacks callbacks{};
        callbacks.read_func = [](void* data, size_t size, size_t count, void* source) {
            return size ? static_cast<Input*>(source)->read(data, size * count) / size : 0;
        };
        callbacks.seek_func = [](void* source, ogg_int64_t offset, int whence) {
            auto* in = static_cast<Input*>(source);
            if (whence == SEEK_CUR) offset += in->file.tellg();
            if (whence == SEEK_END) offset += in->size;
            return in->seek(offset) ? 0 : -1;
        };
        callbacks.tell_func = [](void* source) {
            return long(static_cast<Input*>(source)->file.tellg());
        };
        if (!input.seek(0) || ov_open_callbacks(&input, &file, nullptr, 0, callbacks) != 0)
            fail("invalid Ogg Vorbis", path);
        const vorbis_info* info = ov_info(&file, 0);
        if (!info) fail("invalid Ogg Vorbis", path);
        channels = info->channels;
        frequency = int(std::clamp<long>(info->rate, 0, INT32_MAX));
        for (long i = 1; i < ov_streams(&file); ++i) {
            info = ov_info(&file, int(i));
            if (!info || info->channels != channels || info->rate != frequency)
                fail("Ogg Vorbis format changes within the file", path);
        }
        frames = ov_pcm_total(&file, -1);
        check(path);
    }
    bool seek(int64_t frame) override { return ov_pcm_seek(&file, frame) == 0; }
    int64_t read(float* output, int64_t count) override {
        int64_t done = 0;
        while (done < count) {
            float** pcm = nullptr;
            int section = 0;
            long got =
                ov_read_float(&file, &pcm, int(std::min<int64_t>(count - done, 4096)), &section);
            if (got <= 0) break;
            for (long i = 0; i < got; ++i)
                for (int c = 0; c < channels; ++c)
                    *output++ = pcm[c][i];
            done += got;
        }
        return done;
    }
};
} // namespace

std::unique_ptr<Decoder> openVorbisfile(const Path& path) {
    std::array<char, 4> magic{};
    Input(path).read(magic.data(), magic.size());
    std::string_view type(magic.data(), magic.size());
    if (type == "RIFF") return std::make_unique<WavDecoder>(path);
    if (type == "OggS") return std::make_unique<VorbisDecoder>(path);
    fail("cannot read WAV or Ogg Vorbis", path);
}
} // namespace rook
