#include "decoder.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

using namespace rook;
using Bytes = std::vector<uint8_t>;

void check(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void put(Bytes& out, uint64_t value, int bytes) {
    for (int i = 0; i < bytes; ++i)
        out.push_back(uint8_t(value >> (8 * i)));
}
void put(Bytes& out, const char* text) {
    out.insert(out.end(), text, text + 4);
}

constexpr int frames = 10007;

Bytes wav(int tag, int bits, int channels, bool extensible) {
    Bytes data;
    for (int i = 0; i < frames * channels; ++i) {
        double value = i < 2 ? i * 2 - 1 : std::sin(i * 0.1) * 0.9;
        if (tag == 3 && bits == 32) {
            float v = float(value);
            uint32_t raw;
            std::memcpy(&raw, &v, 4);
            put(data, raw, 4);
        } else if (tag == 3) {
            uint64_t raw;
            std::memcpy(&raw, &value, 8);
            put(data, raw, 8);
        } else {
            auto peak = double((1LL << (bits - 1)) - 1);
            put(data, uint64_t(int64_t(value * peak) + (bits == 8 ? 128 : 0)), bits / 8);
        }
    }
    Bytes out;
    put(out, "RIFF");
    put(out, 0, 4); // The decoders use the chunk sizes.
    put(out, "WAVE");
    put(out, "LIST"); // An odd chunk is followed by a padding byte.
    put(out, 5, 4);
    put(out, 0, 6);
    put(out, "fmt ");
    put(out, extensible ? 40 : 16, 4);
    put(out, extensible ? 0xfffe : tag, 2);
    put(out, channels, 2);
    put(out, 44100, 4);
    put(out, 44100 * channels * bits / 8, 4);
    put(out, channels * bits / 8, 2);
    put(out, bits, 2);
    if (extensible) {
        put(out, 22, 2);
        put(out, bits, 2);
        put(out, channels == 1 ? 4 : 3, 4);
        put(out, tag, 2);
        for (int b : {0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71})
            put(out, b, 1);
    }
    put(out, "data");
    put(out, data.size(), 4);
    out.insert(out.end(), data.begin(), data.end());
    uint32_t size = uint32_t(out.size() - 8);
    std::memcpy(&out[4], &size, 4);
    return out;
}

const std::filesystem::path scratch = "decoder-test.bin";
void save(const Bytes& data) {
    std::ofstream file(scratch, std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    check(file.good(), "cannot write the test file");
}

// Decode with blocks and seeks that do not line up with pages or buffers.
std::vector<float> compare(const std::filesystem::path& path, const std::string& name) {
    auto expected = openSndfile(path), actual = openVorbisfile(path);
    check(expected->channels == actual->channels && expected->frequency == actual->frequency &&
              expected->frames == actual->frames,
          name + ": format");
    int channels = actual->channels;
    std::vector<float> a(size_t(actual->frames) * channels), b(a.size());
    check(expected->read(a.data(), expected->frames) == expected->frames, name + ": reference");
    int64_t at = 0;
    while (at < actual->frames) {
        int64_t got =
            actual->read(b.data() + at * channels, std::min<int64_t>(777, actual->frames - at));
        check(got > 0, name + ": short read");
        at += got;
    }
    float extra[2];
    check(actual->read(extra, 1) == 0, name + ": read past the end");
    for (size_t i = 0; i < a.size(); ++i)
        check(std::abs(a[i] - b[i]) < 1e-6f, name + ": sample " + std::to_string(i));
    for (int64_t frame :
         {actual->frames - 1, int64_t(0), actual->frames / 2, int64_t(1), actual->frames / 3}) {
        std::vector<float> part(500 * channels);
        int64_t count = std::min<int64_t>(500, actual->frames - frame);
        check(actual->seek(frame) && actual->read(part.data(), 500) == count, name + ": seek");
        for (int64_t i = 0; i < count * channels; ++i)
            check(std::abs(part[i] - b[frame * channels + i]) < 1e-6f, name + ": data after seek");
    }
    return b;
}

// Returns the error, or an empty string if the whole file decodes.
std::string decode(const Bytes& data) {
    save(data);
    try {
        auto file = openVorbisfile(scratch);
        std::vector<float> block(4096 * file->channels);
        int64_t total = 0, limit = std::min<int64_t>(file->frames, 1 << 20);
        while (total < limit) {
            int64_t got = file->read(block.data(), 4096);
            check(got >= 0 && got <= 4096, "read returned an invalid count");
            if (!got) return "short";
            total += got;
        }
        if (file->seek(file->frames / 2)) file->read(block.data(), 4096);
        return "";
    } catch (const std::runtime_error& error) {
        return error.what();
    }
}
void rejects(const Bytes& data, const char* message) {
    std::string error = decode(data);
    check(error.find(message) != error.npos, std::string(message) + ": got '" + error + "'");
}

// Restore page checksums so that damaged data reaches the Vorbis decoder.
void checksum(Bytes& ogg) {
    for (size_t page = 0; page + 27 <= ogg.size();) {
        size_t length = 27 + ogg[page + 26];
        if (page + length > ogg.size()) return;
        for (size_t i = page + 27, end = page + length; i < end; ++i)
            length += ogg[i];
        if (page + length > ogg.size()) return;
        std::fill_n(&ogg[page + 22], 4, uint8_t(0));
        uint32_t crc = 0;
        for (size_t i = page; i < page + length; ++i) {
            crc ^= uint32_t(ogg[i]) << 24;
            for (int bit = 0; bit < 8; ++bit)
                crc = crc << 1 ^ (crc >> 31 ? 0x04c11db7 : 0);
        }
        for (int i = 0; i < 4; ++i)
            ogg[page + 22 + i] = uint8_t(crc >> (8 * i));
        page += length;
    }
}

void corrupt(const Bytes& original, size_t header, int rounds) {
    uint32_t state = 1;
    auto random = [&](size_t limit) {
        state = state * 1664525 + 1013904223;
        return size_t(state >> 8) % limit;
    };
    for (int i = 0; i < rounds; ++i) {
        Bytes data = original;
        for (size_t n = 1 + random(4); n--;)
            data[random(i % 4 ? header : data.size())] = uint8_t(i % 3 ? random(256) : 255);
        if (data[0] == 'O') checksum(data);
        decode(data);
    }
}

int main(int argc, char** argv) try {
    check(argc == 3, "pass a WAV and an Ogg Vorbis file");
    compare(argv[1], "wav");
    compare(argv[2], "ogg");
    for (int channels : {1, 2})
        for (bool extensible : {false, true})
            for (auto [tag, bits] :
                 {std::pair{1, 8}, {1, 16}, {1, 24}, {1, 32}, {3, 32}, {3, 64}}) {
                save(wav(tag, bits, channels, extensible));
                compare(scratch, std::to_string(tag) + "/" + std::to_string(bits) + "/" +
                                     std::to_string(channels));
            }

    // Offsets in the plain header: fmt at 26, its fields at 34, data size at 54.
    const Bytes good = wav(1, 16, 2, false);
    auto patch = [&](size_t offset, uint32_t value, int bytes) {
        Bytes data = good;
        for (int i = 0; i < bytes; ++i)
            data[offset + i] = uint8_t(value >> (8 * i));
        return data;
    };
    check(decode(good).empty(), "valid WAV");
    check(decode(patch(54, UINT32_MAX, 4)).empty(), "unknown WAV length");
    rejects({}, "cannot read");
    rejects({'f', 'L', 'a', 'C'}, "cannot read");
    rejects(patch(54, uint32_t(good.size()), 4), "truncated WAV");
    rejects(patch(54, 0, 4), "expected mono or stereo");
    rejects(patch(30, 8, 4), "corrupt WAV format");
    rejects(patch(30, 0xfffffff0, 4), "truncated WAV");
    rejects(patch(34, 0x11, 2), "unsupported WAV encoding");
    rejects(patch(36, 0, 2), "corrupt WAV format");
    rejects(patch(36, 65535, 2), "corrupt WAV format");
    rejects(patch(38, 0, 4), "expected mono or stereo");
    rejects(patch(38, UINT32_MAX, 4), "expected mono or stereo");
    rejects(patch(46, 0, 2), "corrupt WAV format");
    rejects(patch(48, 12, 2), "unsupported WAV encoding");
    rejects(patch(26, 0, 1), "corrupt WAV format");
    for (size_t size = 0; size < 200; ++size)
        check(!decode(Bytes(good.begin(), good.begin() + size)).empty(), "truncated WAV accepted");

    std::ifstream file(argv[2], std::ios::binary);
    const Bytes ogg(std::istreambuf_iterator<char>(file), {});
    Bytes repaired = ogg;
    checksum(repaired);
    check(repaired == ogg && decode(ogg).empty(), "valid Ogg");
    for (size_t size = 0; size < ogg.size(); size += size < 200 || size + 200 > ogg.size() ? 1 : 97)
        check(!decode(Bytes(ogg.begin(), ogg.begin() + size)).empty(),
              "truncated Ogg accepted at " + std::to_string(size));
    // A serial number that looks like a page marker.
    Bytes marked = ogg;
    for (size_t page = 0; page < marked.size();) {
        std::copy_n("OggS", 4, &marked[page + 14]);
        size_t length = 27 + marked[page + 26];
        for (size_t i = page + 27, end = page + length; i < end; ++i)
            length += marked[i];
        page += length;
    }
    checksum(marked);
    check(decode(marked).empty(), "marker inside a page");
    Bytes damaged = ogg;
    for (size_t i = ogg.size() / 2; i < ogg.size() / 2 + 64; ++i)
        damaged[i] ^= 0x55;
    check(!decode(damaged).empty(), "damaged Ogg accepted");

    corrupt(good, 58, 1000);
    corrupt(wav(1, 24, 2, true), 82, 1000);
    corrupt(ogg, 4500, 2000);
    std::filesystem::remove(scratch);
} catch (const std::exception& error) {
    std::cerr << error.what() << "\n";
    return 1;
}
