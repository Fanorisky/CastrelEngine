#include "decoder.hpp"
#include "files.hpp"
#include <sndfile.h>

namespace rook {
namespace {
class SndfileDecoder final : public Decoder {
    castrel::files::Reader input;
    std::unique_ptr<SNDFILE, decltype(&sf_close)> file{nullptr, sf_close};
    static castrel::files::Reader& reader(void* data) {
        return *static_cast<castrel::files::Reader*>(data);
    }

  public:
    explicit SndfileDecoder(const std::filesystem::path& path) : input(path) {
        SF_INFO info{};
        static SF_VIRTUAL_IO io{
            [](void* data) { return sf_count_t(reader(data).size()); },
            [](sf_count_t offset, int whence, void* data) {
                auto& in = reader(data);
                if (whence == SEEK_CUR) offset += in.tell();
                if (whence == SEEK_END) offset += in.size();
                return in.seek(offset) ? sf_count_t(in.tell()) : sf_count_t(-1);
            },
            [](void* output, sf_count_t count, void* data) {
                return sf_count_t(reader(data).read(output, size_t(count)));
            },
            [](const void*, sf_count_t, void*) { return sf_count_t(0); },
            [](void* data) { return sf_count_t(reader(data).tell()); }};
        file.reset(sf_open_virtual(&io, SFM_READ, &info, &input));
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
