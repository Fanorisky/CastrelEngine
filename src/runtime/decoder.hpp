#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <stdexcept>

namespace rook {
class Decoder {
  public:
    virtual ~Decoder() = default;
    int channels = 0, frequency = 0;
    int64_t frames = 0;
    virtual bool seek(int64_t frame) = 0;
    // Returns fewer frames than requested at the end or on damaged data. Never throws,
    // because the mixer thread calls it.
    virtual int64_t read(float* output, int64_t count) = 0;

  protected:
    void check(const std::filesystem::path& path) const {
        if (channels < 1 || channels > 2 || frames < 1 || frames > (1LL << 44) ||
            frequency < 1000 || frequency > 384000)
            throw std::runtime_error("expected mono or stereo WAV or Ogg Vorbis: " + path.string());
    }
};

std::unique_ptr<Decoder> openSndfile(const std::filesystem::path&);
std::unique_ptr<Decoder> openVorbisfile(const std::filesystem::path&);
} // namespace rook
