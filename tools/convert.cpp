#include "convert.hpp"
#include "../src/runtime/images.hpp"
#include "../src/runtime/pack.hpp"
#include "platform.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csetjmp>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <png.h>
#ifdef CASTREL_SNDFILE
#include <sndfile.h>
#endif

namespace castrel::tools {
namespace {
constexpr auto version = "1";

bool ends(std::string_view name, std::string_view end) {
    return name.size() >= end.size() &&
           std::ranges::equal(name.substr(name.size() - end.size()), end, [](char a, char b) {
               return (a >= 'A' && a <= 'Z' ? a + 32 : a) == b;
           });
}

#ifdef CASTREL_SNDFILE
struct Memory {
    std::string data;
    sf_count_t at = 0;
};
SF_VIRTUAL_IO memoryIo() {
    return {[](void* user) { return sf_count_t(static_cast<Memory*>(user)->data.size()); },
            [](sf_count_t offset, int whence, void* user) {
                auto& memory = *static_cast<Memory*>(user);
                if (whence == SEEK_CUR) offset += memory.at;
                if (whence == SEEK_END) offset += sf_count_t(memory.data.size());
                return offset < 0 ? sf_count_t(-1) : memory.at = offset;
            },
            [](void* out, sf_count_t count, void* user) {
                auto& memory = *static_cast<Memory*>(user);
                const auto left = sf_count_t(memory.data.size()) - memory.at;
                count = std::clamp<sf_count_t>(count, 0, std::max<sf_count_t>(left, 0));
                if (count) std::memcpy(out, memory.data.data() + memory.at, size_t(count));
                memory.at += count;
                return count;
            },
            [](const void* in, sf_count_t count, void* user) {
                auto& memory = *static_cast<Memory*>(user);
                if (memory.at + count > sf_count_t(memory.data.size()))
                    memory.data.resize(size_t(memory.at + count));
                std::memcpy(memory.data.data() + memory.at, in, size_t(count));
                memory.at += count;
                return count;
            },
            [](void* user) { return static_cast<Memory*>(user)->at; }};
}
using Sound = std::unique_ptr<SNDFILE, decltype(&sf_close)>;

// The encoder gives each file a random serial number. The same sound must give the same bytes.
bool fixSerial(std::string& ogg) {
    static const auto table = [] {
        std::array<uint32_t, 256> values{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t value = i << 24;
            for (int bit = 0; bit < 8; ++bit)
                value = value << 1 ^ (value >> 31 ? 0x04c11db7u : 0);
            values[i] = value;
        }
        return values;
    }();
    for (size_t page = 0; page < ogg.size();) {
        if (ogg.size() - page < 27 || ogg.compare(page, 4, "OggS")) return false;
        size_t length = 27 + uint8_t(ogg[page + 26]);
        if (ogg.size() - page < length) return false;
        for (size_t i = page + 27, end = page + length; i < end; ++i)
            length += uint8_t(ogg[i]);
        if (ogg.size() - page < length) return false;
        ogg.replace(page + 14, 4, "CSTL");
        ogg.replace(page + 22, 4, 4, '\0');
        uint32_t crc = 0;
        for (size_t i = page; i < page + length; ++i)
            crc = crc << 8 ^ table[(crc >> 24 ^ uint8_t(ogg[i])) & 255];
        for (int i = 0; i < 4; ++i)
            ogg[page + 22 + i] = char(crc >> (8 * i));
        page += length;
    }
    return true;
}
#endif

struct Pixels {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba;
    bool operator==(const Pixels&) const = default;
};
// Reads an image the way the engine does.
std::optional<Pixels> decode(std::string_view data) {
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    std::optional<Pixels> result;
    if (png_image_begin_read_from_memory(&image, data.data(), data.size()) && image.width <= 8192 &&
        image.height <= 8192) {
        image.format = PNG_FORMAT_RGBA;
        Pixels pixels{image.width, image.height, std::vector<uint8_t>(PNG_IMAGE_SIZE(image))};
        if (png_image_finish_read(&image, nullptr, pixels.rgba.data(), 0, nullptr) &&
            !image.warning_or_error)
            result = std::move(pixels);
    }
    png_image_free(&image);
    return result;
}

struct Encoder {
    uint32_t width, height;
    int depth = 8, type = PNG_COLOR_TYPE_RGBA;
    std::vector<png_color> palette{};
    std::vector<png_byte> alpha{};
    std::vector<uint8_t> bytes{};
    size_t stride = 0;
};
Encoder arrange(const Pixels& pixels) {
    Encoder out{pixels.width, pixels.height};
    const auto& p = pixels.rgba;
    bool gray = true, opaque = true;
    std::map<std::array<uint8_t, 4>, int> colors; // Transparent colors first, which shortens tRNS.
    for (size_t i = 0; i < p.size(); i += 4) {
        gray &= p[i] == p[i + 1] && p[i] == p[i + 2];
        opaque &= p[i + 3] == 255;
        if (colors.size() <= 256) colors.try_emplace({p[i + 3], p[i], p[i + 1], p[i + 2]});
    }
    if (colors.size() <= 256) {
        out.type = PNG_COLOR_TYPE_PALETTE;
        const auto count = colors.size();
        out.depth = count <= 2 ? 1 : count <= 4 ? 2 : count <= 16 ? 4 : 8;
        for (auto& [color, index] : colors) {
            index = int(out.palette.size());
            out.palette.push_back({color[1], color[2], color[3]});
            if (color[0] != 255) out.alpha.push_back(color[0]);
        }
        out.stride = (size_t(out.width) * out.depth + 7) / 8;
        out.bytes.resize(out.stride * out.height);
        for (size_t y = 0; y < out.height; ++y)
            for (size_t x = 0; x < out.width; ++x) {
                const auto* c = &p[(y * out.width + x) * 4];
                const int bit = int(x * out.depth);
                out.bytes[y * out.stride + bit / 8] |=
                    uint8_t(colors[{c[3], c[0], c[1], c[2]}] << (8 - out.depth - bit % 8));
            }
        return out;
    }
    const size_t channels = (gray ? 1 : 3) + (opaque ? 0 : 1);
    out.type = (gray ? 0 : PNG_COLOR_MASK_COLOR) | (opaque ? 0 : PNG_COLOR_MASK_ALPHA);
    out.stride = out.width * channels;
    out.bytes.reserve(out.stride * out.height);
    for (size_t i = 0; i < p.size(); i += 4) {
        out.bytes.insert(out.bytes.end(), &p[i], &p[i] + (gray ? 1 : 3));
        if (!opaque) out.bytes.push_back(p[i + 3]);
    }
    return out;
}
// Everything that owns memory lives with the caller, because errors jump out of libpng.
bool encode(Encoder& in, int filters, std::string& out) {
    out.clear();
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png) return false;
    png_infop info = png_create_info_struct(png);
    if (!info || setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        return false;
    }
    png_set_write_fn(
        png, &out,
        [](png_structp self, png_bytep data, size_t size) {
            static_cast<std::string*>(png_get_io_ptr(self))
                ->append(reinterpret_cast<char*>(data), size);
        },
        nullptr);
    png_set_compression_level(png, 9);
    png_set_compression_mem_level(png, 9);
    png_set_filter(png, PNG_FILTER_TYPE_BASE, filters);
    png_set_IHDR(png, info, in.width, in.height, in.depth, in.type, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
    if (!in.palette.empty()) png_set_PLTE(png, info, in.palette.data(), int(in.palette.size()));
    if (!in.alpha.empty()) png_set_tRNS(png, info, in.alpha.data(), int(in.alpha.size()), nullptr);
    png_write_info(png, info);
    for (uint32_t y = 0; y < in.height; ++y)
        png_write_row(png, in.bytes.data() + y * in.stride);
    png_write_end(png, info);
    png_destroy_write_struct(&png, &info);
    return true;
}

std::string cacheName(std::string_view kind, std::string_view data) {
    uint64_t hash = 14695981039346656037u;
    const auto mix = [&](std::string_view part) {
        for (const char c : part)
            hash = (hash ^ uint8_t(c)) * 1099511628211u;
    };
    mix(version);
    mix(png_get_libpng_ver(nullptr));
#ifdef CASTREL_SNDFILE
    mix(sf_version_string());
#endif
    mix(data);
    char name[64];
    SDL_snprintf(name, sizeof name, "%016llx-%08x-%zx", static_cast<unsigned long long>(hash),
                 unsigned(crc32(data)), data.size());
    return name + std::string(".") + std::string(kind);
}
} // namespace

fs::path cacheFolder() {
    if (const auto own = env("CASTREL_ASSET_CACHE"); !own.empty()) return file(own);
    if (const auto xdg = env("XDG_CACHE_HOME"); !xdg.empty()) return file(xdg) / "castrel/assets";
    if (const auto local = env("LOCALAPPDATA"); !local.empty())
        return file(local) / "castrel/assets";
    if (const auto home = env("HOME"); !home.empty()) return file(home) / ".cache/castrel/assets";
    return {};
}

Conversion Conversion::parse(const Json& settings) {
    const auto fail = [](const std::string& why) {
        throw std::runtime_error("rook.json: 'assets' " + why);
    };
    Conversion result;
    if (settings.is_null()) return result;
    if (!settings.is_object()) fail("must be an object");
    for (auto& [name, value] : settings.items()) {
        if (name == "ogg" || name == "png") {
            if (!value.is_boolean()) fail("needs true or false for '" + name + "'");
            (name == "ogg" ? result.ogg : result.png) = value.get<bool>();
        } else if (name == "keep") {
            if (!value.is_array() ||
                !std::ranges::all_of(value, [](auto& v) { return v.is_string(); }))
                fail("needs a list of files and folders for 'keep'");
            result.keep = value.get<std::vector<std::string>>();
        } else if (name == "compress") {
            if (!value.is_array() ||
                !std::ranges::all_of(value, [](auto& v) { return v.is_string(); }))
                fail("needs a list of files and folders for 'compress'");
            result.compress = value.get<std::vector<std::string>>();
        } else {
            fail("has the unknown field '" + name + "'. It knows ogg, png, compress and keep");
        }
    }
#ifdef CASTREL_SNDFILE
    SF_INFO vorbis{0, 44100, 2, SF_FORMAT_OGG | SF_FORMAT_VORBIS, 0, 0};
    const bool writes = sf_format_check(&vorbis);
#else
    const bool writes = false;
#endif
    if (result.ogg && !writes) fail("asks for Ogg Vorbis, which this SDK cannot write");
    return result;
}
static bool lists(const std::vector<std::string>& list, std::string_view name) {
    return std::ranges::any_of(list, [&](const std::string& kept) {
        return name == kept ||
               (name.starts_with(kept) && (kept.ends_with('/') || name[kept.size()] == '/'));
    });
}
bool Conversion::compresses(std::string_view name) const {
    return std::ranges::any_of(std::array{".png", ".jpg", ".jpeg", ".glb"}, [&](auto type) { return ends(name, type); }) &&
           lists(compress, name) && !lists(keep, name);
}
bool Conversion::wants(std::string_view name) const {
    if (compresses(name)) return true;
    if (!(ogg && ends(name, ".wav")) && !(png && ends(name, ".png"))) return false;
    return !lists(keep, name);
}

std::optional<std::string> compressedImage(std::string_view image, BlockFamily family, bool normals) {
    const std::span bytes(reinterpret_cast<const uint8_t*>(image.data()), image.size());
    if (isPacked(bytes)) return std::nullopt;
    Bitmap pixels;
    try {
        pixels = decodeImage(bytes);
    } catch (const std::exception&) {
        return std::nullopt;
    }
    if (pixels.light || pixels.width % 4 || pixels.height % 4) return std::nullopt;
    return packImage(pixels.pixels, pixels.width, pixels.height, family, normals);
}
std::optional<std::string> compressedModel(std::string_view glb, BlockFamily family) {
    const auto number = [&](size_t at) {
        uint32_t value = 0;
        for (size_t i = 0; i < 4; ++i)
            value |= uint32_t(uint8_t(glb[at + i])) << (8 * i);
        return size_t(value);
    };
    if (glb.size() < 20 || !glb.starts_with("glTF") || number(4) != 2 || number(16) != 0x4E4F534A) return std::nullopt;
    const size_t head = number(12);
    if (head > glb.size() - 20 || glb.size() - 20 - head < 8 || number(24 + head) != 0x004E4942) return std::nullopt;
    const size_t start = 28 + head, size = number(20 + head);
    if (size > glb.size() - start) return std::nullopt;
    auto json = Json::parse(glb.substr(20, head), nullptr, false);
    if (!json.is_object() || !json.contains("images") || !json.contains("bufferViews")) return std::nullopt;
    try {
        std::map<size_t, std::string> changed;
        std::map<size_t, int> uses; // One for normal maps, two for everything else.
        const auto use = [&](const Json& view, int kind) {
            const auto& texture = json.at("textures").at(view.at("index").get<size_t>());
            if (texture.contains("source")) uses[texture["source"].get<size_t>()] |= kind;
        };
        for (const auto& material : json.value("materials", Json::array())) {
            if (material.contains("normalTexture")) use(material["normalTexture"], 1);
            for (auto name : {"emissiveTexture", "occlusionTexture"})
                if (material.contains(name)) use(material[name], 2);
            if (material.contains("pbrMetallicRoughness"))
                for (auto name : {"baseColorTexture", "metallicRoughnessTexture"})
                    if (material["pbrMetallicRoughness"].contains(name)) use(material["pbrMetallicRoughness"][name], 2);
        }
        auto& views = json["bufferViews"];
        const auto part = [&](size_t index) {
            const auto& view = views.at(index);
            const auto at = view.value("byteOffset", size_t(0)), length = view.at("byteLength").get<size_t>();
            if (view.value("buffer", size_t(0)) || at > size || length > size - at) throw std::runtime_error("buffer");
            return glb.substr(start + at, length);
        };
        for (size_t i = 0; i < json["images"].size(); ++i) {
            auto& image = json["images"][i];
            if (!image.contains("bufferView")) continue;
            const auto view = image["bufferView"].get<size_t>();
            if (changed.contains(view)) continue;
            if (auto made = compressedImage(part(view), family, uses[i] == 1)) changed[view] = std::move(*made);
        }
        if (changed.empty()) return std::nullopt;
        std::string body;
        for (size_t i = 0; i < views.size(); ++i) {
            const auto found = changed.find(i);
            const auto data = found == changed.end() ? part(i) : std::string_view(found->second);
            body.resize((body.size() + 3) / 4 * 4);
            views[i]["byteOffset"] = body.size();
            views[i]["byteLength"] = data.size();
            body += data;
        }
        body.resize((body.size() + 3) / 4 * 4);
        json.at("buffers").at(0)["byteLength"] = body.size();
        auto text = json.dump();
        text.resize((text.size() + 3) / 4 * 4, ' ');
        std::string result = "glTF";
        const auto put = [&](size_t value) {
            for (int i = 0; i < 4; ++i)
                result += char(value >> (8 * i));
        };
        put(2), put(28 + text.size() + body.size());
        put(text.size()), put(0x4E4F534A);
        result += text;
        put(body.size()), put(0x004E4942);
        return result + body;
    } catch (const std::exception&) {
        return std::nullopt; // The game reports what is wrong with the model.
    }
}
std::vector<std::string> normalMaps(std::string_view name, std::string_view gltf) {
    const auto json = Json::parse(gltf, nullptr, false);
    std::map<std::string, bool> only;
    const std::string folder(name.substr(0, name.rfind('/') + 1));
    const auto visit = [&](auto& self, const Json& value) -> void {
        if (!value.is_object()) return;
        for (auto& [key, inner] : value.items())
            if (key.ends_with("Texture") && inner.is_object() && inner.contains("index")) {
                const auto& image = json.at("images").at(json.at("textures").at(inner["index"].template get<size_t>()).at("source").template get<size_t>());
                if (!image.contains("uri")) continue;
                const auto file = folder + image["uri"].template get<std::string>();
                const bool now = key == "normalTexture";
                only[file] = only.contains(file) ? only[file] && now : now;
            } else {
                self(self, inner);
            }
    };
    try {
        for (const auto& material : json.at("materials"))
            visit(visit, material);
    } catch (const std::exception&) {
        return {};
    }
    std::vector<std::string> result;
    for (auto& [file, yes] : only)
        if (yes) result.push_back(file);
    return result;
}

std::optional<std::string> smallerSound([[maybe_unused]] std::string_view wav) {
#ifdef CASTREL_SNDFILE
    auto io = memoryIo();
    Memory input{std::string(wav)}, output;
    SF_INFO from{};
    Sound source(sf_open_virtual(&io, SFM_READ, &from, &input), sf_close);
    if (!source || (from.format & SF_FORMAT_TYPEMASK) == SF_FORMAT_OGG || from.channels < 1 ||
        from.channels > 2 || from.frames < 1)
        return std::nullopt;
    SF_INFO to{0, from.samplerate, from.channels, SF_FORMAT_OGG | SF_FORMAT_VORBIS, 0, 0};
    Sound target(sf_open_virtual(&io, SFM_WRITE, &to, &output), sf_close);
    if (!target) return std::nullopt;
    double quality = 0.6;
    sf_command(target.get(), SFC_SET_VBR_ENCODING_QUALITY, &quality, sizeof quality);
    // The encoder puts a whole write on the stack, so the blocks stay small.
    std::array<float, 2048> block;
    const auto frames = sf_count_t(block.size()) / from.channels;
    sf_count_t total = 0;
    while (const auto got = sf_readf_float(source.get(), block.data(), frames)) {
        if (sf_writef_float(target.get(), block.data(), got) != got) return std::nullopt;
        total += got;
    }
    target.reset();
    if (total != from.frames || output.data.size() >= wav.size() || !fixSerial(output.data))
        return std::nullopt;
    output.at = 0;
    SF_INFO made{};
    Sound check(sf_open_virtual(&io, SFM_READ, &made, &output), sf_close);
    if (!check || made.frames != total || made.channels != from.channels ||
        made.samplerate != from.samplerate)
        return std::nullopt;
    check.reset();
    return std::move(output.data);
#else
    return std::nullopt;
#endif
}

std::optional<std::string> smallerImage(std::string_view png) {
    const auto pixels = decode(png);
    if (!pixels) return std::nullopt;
    auto image = arrange(*pixels);
    std::string best, next;
    for (const int filters :
         {PNG_FILTER_NONE, PNG_ALL_FILTERS, PNG_FILTER_SUB, PNG_FILTER_UP, PNG_FILTER_PAETH}) {
        if (image.type == PNG_COLOR_TYPE_PALETTE && filters != PNG_FILTER_NONE &&
            filters != PNG_ALL_FILTERS)
            break;
        if (encode(image, filters, next) && (best.empty() || next.size() < best.size()))
            best.swap(next);
    }
    if (best.empty() || best.size() >= png.size() || decode(best) != pixels) return std::nullopt;
    return best;
}

std::optional<std::string> convert(std::string_view name, std::string_view data,
                                   const Conversion& settings, const fs::path& folder) {
    if (name.starts_with("assets/")) name.remove_prefix(7);
    const bool blocks = settings.compresses(name), normal = std::ranges::find(settings.normals, name) != settings.normals.end();
    const std::string kind = blocks ? std::string(settings.family == BlockFamily::Phone ? "phone" : "desktop") + (normal ? "-normals" : "")
                             : ends(name, ".wav") ? "ogg" : "png";
    std::error_code error;
    const auto cached = folder / cacheName(kind, data);
    // An entry starts with the checksum of the rest, which is empty for a file that stays as it is.
    if (!folder.empty() && fs::is_regular_file(cached, error)) {
        const auto entry = read(cached);
        if (entry.size() >= 4 &&
            !std::memcmp(entry.data(),
                         std::array{crc32({entry.data() + 4, entry.size() - 4})}.data(), 4)) {
            fs::last_write_time(cached, fs::file_time_type::clock::now(), error);
            return entry.size() == 4 ? std::nullopt : std::optional(entry.substr(4));
        }
    }
    auto result = blocks ? ends(name, ".glb") ? compressedModel(data, settings.family) : compressedImage(data, settings.family, normal)
                  : kind == "ogg" ? smallerSound(data) : smallerImage(data);
    if (!folder.empty()) {
        static std::atomic<int> count = 0;
        const auto body = result.value_or("");
        const auto checksum = crc32(body);
        const auto own = file(text(cached) + "." + std::to_string(SDL_GetPerformanceCounter()) +
                              "-" + std::to_string(++count));
        fs::create_directories(folder, error);
        try {
            write(own, std::string(reinterpret_cast<const char*>(&checksum), 4) + body);
            fs::rename(own, cached, error);
        } catch (const std::exception&) {
        }
        if (error) fs::remove(own, error);
        static std::once_flag once;
        std::call_once(once, [&] {
            const auto old = fs::file_time_type::clock::now() - std::chrono::hours(24 * 60);
            for (fs::directory_iterator it(folder, error), end; !error && it != end;
                 it.increment(error))
                if (std::error_code ignored;
                    it->is_regular_file(ignored) && it->last_write_time(ignored) < old)
                    fs::remove(it->path(), ignored);
        });
    }
    return result;
}
} // namespace castrel::tools
