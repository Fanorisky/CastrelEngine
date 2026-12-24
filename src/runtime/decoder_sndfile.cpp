#include "decoder.hpp"
#include <sndfile.h>

namespace rook {
namespace {
class SndfileDecoder final : public Decoder {
    std::unique_ptr<SNDFILE, decltype(&sf_close)> file{nullptr, sf_close};

  public:
    explicit SndfileDecoder(const std::filesystem::path& path) {
        SF_INFO info{};
#ifdef _WIN32
        file.reset(sf_wchar_open(path.c_str(), SFM_READ, &info));
#else
        file.reset(sf_open(path.c_str(), SFM_READ, &info));
#endif
        if (!file) throw std::runtime_error("cannot read WAV or Ogg Vorbis: " + path.string());
        int format = info.format & SF_FORMAT_TYPEMASK;
        if (format == SF_FORMAT_WAV || format == SF_FORMAT_WAVEX ||
            (format == SF_FORMAT_OGG && (info.format & SF_FORMAT_SUBMASK) == SF_FORMAT_VORBIS))
            channels = info.channels;
        frequency = info.samplerate;
        frames = info.frames;
        check(path);
    }
    bool seek(int64_t frame) override { return sf_seek(file.get(), frame, SEEK_SET) == frame; }
    int64_t read(float* output, int64_t count) override {
        return sf_readf_float(file.get(), output, count);
    }
};
} // namespace

std::unique_ptr<Decoder> openSndfile(const std::filesystem::path& path) {
    return std::make_unique<SndfileDecoder>(path);
}
} // namespace rook
