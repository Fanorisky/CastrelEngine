#include "files.hpp"
#include "pack.hpp"
#include <SDL3/SDL_iostream.h>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>

namespace castrel::files {
namespace fs = std::filesystem;
namespace {
struct Entry {
    fs::path pack;
    int64_t offset = 0, size = 0;
    std::optional<uint32_t> checksum;
};
std::mutex mutex;
std::map<fs::path, Entry> entries;

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}
SDL_IOStream* open(const fs::path& path) {
    return SDL_IOFromFile(utf8(path).c_str(), "rb");
}
std::optional<Entry> find(const fs::path& path) {
    const std::scoped_lock lock(mutex);
    const auto it = entries.find(path.lexically_normal());
    if (it == entries.end() || it->second.size < 0) return std::nullopt;
    return it->second;
}
bool onDisk(const fs::path& path) {
    std::error_code error;
    return fs::is_regular_file(path, error);
}
} // namespace

namespace {
std::map<fs::path, Entry> index(const fs::path& pack, const fs::path& directory, std::string& text) {
    const auto fail = [&](const std::string& why) {
        throw std::runtime_error(utf8(pack) + " is damaged: " + why);
    };
    std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> file(open(pack), SDL_CloseIO);
    if (!file) throw std::runtime_error("cannot read " + utf8(pack));
    const int64_t total = SDL_GetIOSize(file.get());
    std::array<unsigned char, 8> head{};
    if (SDL_ReadIO(file.get(), head.data(), head.size()) != head.size() ||
        std::string_view(reinterpret_cast<char*>(head.data()), 4) != "CSTL")
        fail("no index");
    const int64_t length =
        int64_t(head[4]) | int64_t(head[5]) << 8 | int64_t(head[6]) << 16 | int64_t(head[7]) << 24;
    const int64_t begin = 8 + length;
    if (begin > total) fail("the index is cut off");
    text.assign(size_t(length), '\0');
    if (SDL_ReadIO(file.get(), text.data(), text.size()) != text.size())
        fail("the index is cut off");
    const auto index = nlohmann::json::parse(text, nullptr, false);
    if (!index.is_array()) fail("the index is invalid");
    std::map<fs::path, Entry> found;
    int64_t next = 0;
    for (auto& item : index) {
        if (!item.is_array() || item.size() < 2 || !item[0].is_string() ||
            !item[1].is_number_integer() || (item.size() > 2 && !item[2].is_number_unsigned()) ||
            (item.size() > 3 && !item[3].is_number_unsigned()))
            fail("the index is invalid");
        const auto name = item[0].get<std::string>();
        const auto size = item[1].get<int64_t>();
        Entry entry{pack, next, size, std::nullopt};
        if (item.size() > 2) entry.checksum = item[2].get<uint32_t>();
        if (item.size() > 3) entry.offset = item[3].get<int64_t>();
        const auto space = total - begin;
        if (size < -1 || entry.offset < 0 || entry.offset > space ||
            std::max<int64_t>(size, 0) > space - entry.offset)
            fail(name + " is outside the file");
        if (item.size() < 4) next += std::max<int64_t>(size, 0);
        entry.offset += begin;
        if (!name.starts_with("assets/")) continue;
        const fs::path inside(std::u8string(name.begin() + 7, name.end()));
        if (inside.empty() || inside.is_absolute() || inside.has_root_name() ||
            inside.lexically_normal() != inside || *inside.begin() == "..")
            fail("unsafe name " + name);
        found.insert_or_assign((directory / inside).lexically_normal(), entry);
    }
    return found;
}
} // namespace

void mount(const fs::path& pack, const fs::path& directory) {
    std::string text;
    const auto found = index(pack, directory, text);
    const std::scoped_lock lock(mutex);
    for (auto& [path, entry] : found)
        entries.insert_or_assign(path, entry);
}
void unpack(const fs::path& pack, const fs::path& directory) {
    std::string wanted;
    const auto found = index(pack, directory, wanted);
    // The index holds checksums, and this copy of it comes last.
    const auto done = directory / "pack.json";
    if (std::ifstream file(done, std::ios::binary);
        file && std::string(std::istreambuf_iterator<char>(file), {}) == wanted) return;
    fs::remove_all(directory);
    fs::create_directories(directory);
    mount(pack, directory);
    const auto write = [](const fs::path& path, const std::string& data) {
        std::ofstream file(path, std::ios::binary);
        file << data;
        if (!file.flush()) throw std::runtime_error("cannot write " + utf8(path));
    };
    for (auto& [path, entry] : found) {
        if (entry.size < 0) continue;
        const auto data = read(path);
        fs::create_directories(path.parent_path());
        write(path, data);
    }
    {
        const std::scoped_lock lock(mutex);
        for (auto& item : found)
            entries.erase(item.first);
    }
    write(done, wanted);
}

void mountBeside(const fs::path& directory) {
    const auto parent = directory.parent_path();
    {
        const std::scoped_lock lock(mutex);
        std::erase_if(entries,
                      [&](auto& item) { return item.second.pack.parent_path() == parent; });
    }
    for (int i = 0;; ++i) {
        const auto pack = parent / ("game" + (i ? std::to_string(i) : "") + ".pak");
        if (!onDisk(pack)) break;
        mount(pack, directory);
    }
}

bool exists(const fs::path& path) {
    return onDisk(path) || find(path);
}
uint64_t size(const fs::path& path) {
    if (onDisk(path)) return fs::file_size(path);
    if (const auto entry = find(path)) return uint64_t(entry->size);
    throw std::runtime_error("cannot read " + utf8(path));
}
std::string read(const fs::path& path, uint64_t limit) {
    Reader reader(path);
    if (uint64_t(reader.size()) > limit) throw std::runtime_error("file too large: " + utf8(path));
    std::string data(size_t(reader.size()), '\0');
    if (reader.read(data.data(), data.size()) != data.size())
        throw std::runtime_error("cannot read " + utf8(path));
    if (!onDisk(path))
        if (const auto entry = find(path);
            entry && entry->checksum && *entry->checksum != crc32(data))
            throw std::runtime_error(utf8(entry->pack) + " is damaged: wrong checksum of " +
                                     utf8(path));
    return data;
}

void Reader::Close::operator()(SDL_IOStream* file) const {
    SDL_CloseIO(file);
}
Reader::Reader(const fs::path& path) {
    if (onDisk(path)) {
        stream.reset(open(path));
        length = stream ? SDL_GetIOSize(stream.get()) : 0;
    } else if (const auto entry = find(path)) {
        stream.reset(open(entry->pack));
        start = entry->offset;
        length = entry->size;
    }
    if (!stream || length < 0 || !seek(0)) throw std::runtime_error("cannot read " + utf8(path));
}
bool Reader::seek(int64_t offset) {
    if (offset < 0 || offset > length ||
        SDL_SeekIO(stream.get(), start + offset, SDL_IO_SEEK_SET) < 0)
        return false;
    position = offset;
    return true;
}
size_t Reader::read(void* data, size_t bytes) {
    auto* out = static_cast<char*>(data);
    const size_t wanted = std::min<uint64_t>(bytes, uint64_t(length - position));
    size_t done = 0;
    while (done < wanted) {
        const auto got = SDL_ReadIO(stream.get(), out + done, wanted - done);
        if (!got) break;
        done += got;
    }
    position += int64_t(done);
    return done;
}
} // namespace castrel::files
