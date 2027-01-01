#include "documents.hpp"
#include "files.hpp"
#include <SDL3/SDL.h>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unistd.h>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#include <windows.h>
#endif

namespace rook {
namespace fs = std::filesystem;
using Json = nlohmann::json;
namespace {
void validateName(std::string_view name) {
    constexpr auto allowed = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
    if (name.empty() || name.size() > 80 || name.find_first_not_of(allowed) != name.npos)
        throw std::runtime_error(
            "save names require 1..80 letters, digits, underscores or hyphens");
}

bool atomicWrite(const fs::path& filename, const std::string& json) {
    // Windows needs the wide functions for user folders outside the ANSI code page.
    auto tmp = filename.native();
#if defined(_WIN32)
    tmp += L".XXXXXX";
    int fd = _wmktemp(tmp.data()) ? _wopen(tmp.c_str(), _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY,
                                           _S_IREAD | _S_IWRITE)
                                  : -1;
#else
    tmp += ".XXXXXX";
    int fd = mkstemp(tmp.data());
#endif
    if (fd < 0) return false;
    size_t written = 0;
    while (written < json.size()) {
        auto n = ::write(fd, json.data() + written, json.size() - written);
        if (n == -1 && errno == EINTR) continue;
        if (n <= 0) break;
        written += size_t(n);
    }
#if defined(_WIN32)
    bool complete = written == json.size() && ::_commit(fd) == 0;
#else
    bool complete = written == json.size() && ::fsync(fd) == 0;
#endif
    bool closed = ::close(fd) == 0;
#if defined(_WIN32)
    bool replaced = complete && closed &&
                    MoveFileExW(tmp.c_str(), filename.c_str(),
                                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
    bool replaced = complete && closed && ::rename(tmp.c_str(), filename.c_str()) == 0;
#endif
    if (replaced) return true;
#if defined(_WIN32)
    ::_wunlink(tmp.c_str());
#else
    ::unlink(tmp.c_str());
#endif
    return false;
}
} // namespace

Documents::Data Documents::decode(const fs::path& file) {
    if (castrel::files::size(file) > 16 * 1024 * 1024)
        throw std::runtime_error("JSON exceeds 16 MiB");
    const auto input = castrel::files::read(file);
    return std::make_shared<Json>(Json::parse(input, [](int depth, Json::parse_event_t, Json&) {
        if (depth > 128) throw std::runtime_error("JSON nesting exceeds 128 levels");
        return true;
    }));
}

std::string Documents::directory(const std::string& game) {
    validateName(game);
#ifdef __ANDROID__
    // A game inside another one, such as an editor, has no Java side that knows the folder.
    if (const char* saves = SDL_GetAndroidActivity() ? nullptr : std::getenv("CASTREL_SAVES"); saves && *saves) {
        const auto own = fs::path(saves) / game;
        fs::create_directories(own);
        return own.string() + "/";
    }
#endif
    std::unique_ptr<char, decltype(&SDL_free)> dir(SDL_GetPrefPath("Castrel", game.c_str()),
                                                   SDL_free);
    if (!dir) throw std::runtime_error("user data directory unavailable");
    return dir.get();
}
int64_t Documents::open(const std::string& game, const std::string& slot) {
    const auto dir = directory(game);
    validateName(slot);
    auto id = next++;
    entries.emplace(
        id, Entry{std::make_shared<Json>(Json::object()), fs::path(dir) / (slot + ".json")});
    return id;
}
int64_t Documents::add(Data data, int64_t replace) {
    if (replace) {
        if (!find(replace).file.empty()) throw std::runtime_error("not a JSON asset");
        entries.at(replace).data = std::move(data);
        return replace;
    }
    auto id = next++;
    entries.emplace(id, Entry{std::move(data), {}});
    return id;
}
const Documents::Entry& Documents::find(int64_t handle) const {
    auto it = entries.find(handle);
    if (it == entries.end()) throw std::runtime_error("invalid document handle");
    return it->second;
}
Documents::Entry& Documents::writable(int64_t handle) {
    if (find(handle).file.empty()) throw std::runtime_error("read-only JSON asset");
    return entries.at(handle);
}
void Documents::close(int64_t handle) {
    entries.erase(handle);
}

bool Documents::load(int64_t handle) {
    auto& entry = writable(handle);
    std::error_code error;
    if (!fs::exists(entry.file, error)) return false;
    try {
        auto next = decode(entry.file);
        if (!next->is_object()) throw std::runtime_error("expected an object");
        entry.data = std::move(next);
        return true;
    } catch (const std::exception&) {
        // The next save would replace the only copy.
        auto copy = entry.file;
        copy += ".damaged";
        fs::copy_file(entry.file, copy, fs::copy_options::overwrite_existing, error);
        const auto name = entry.file.filename().string();
        std::cerr << "[castrel] the save " << name << " is damaged";
        if (!error) std::cerr << ". A copy is in " << name << ".damaged";
        std::cerr << std::endl;
        return false;
    }
}
bool Documents::save(int64_t handle) {
    auto& entry = writable(handle);
    auto data = entry.data->dump(2) + "\n";
    return data.size() <= 16 * 1024 * 1024 && atomicWrite(entry.file, data);
}

const Json* Documents::lookup(int64_t handle, const std::string& key) const {
    auto& doc = *find(handle).data;
    if (key.starts_with('/')) {
        try {
            return &doc.at(Json::json_pointer(key));
        } catch (const Json::exception&) {
            return nullptr;
        }
    }
    auto it = doc.find(key);
    return it == doc.end() ? nullptr : &*it;
}
bool Documents::has(int64_t id, const std::string& key) const {
    return lookup(id, key) != nullptr;
}
std::string Documents::json(int64_t id) const {
    return find(id).data->dump();
}

template <class T> T Documents::get(int64_t id, const std::string& key, T fallback) const {
    auto* value = lookup(id, key);
    if (!value) return fallback;
    if constexpr (std::is_same_v<T, int64_t>) {
        if (!value->is_number_integer() ||
            (value->is_number_unsigned() && value->get<uint64_t>() > uint64_t(INT64_MAX)))
            return fallback;
    } else if constexpr (std::is_same_v<T, double>) {
        if (!value->is_number()) return fallback;
    } else if constexpr (std::is_same_v<T, bool>) {
        if (!value->is_boolean()) return fallback;
    } else if (!value->is_string())
        return fallback;
    return value->get<T>();
}
template <class T> void Documents::set(int64_t id, const std::string& key, T value) {
    if (key.starts_with('/')) throw std::runtime_error("save keys cannot start with /");
    (*writable(id).data)[key] = std::move(value);
}
void Documents::erase(int64_t id, const std::string& key) {
    writable(id).data->erase(key);
}

#define DOCUMENT_VALUE(T)                                                                          \
    template T Documents::get<T>(int64_t, const std::string&, T) const;                            \
    template void Documents::set<T>(int64_t, const std::string&, T);
DOCUMENT_VALUE(int64_t)
DOCUMENT_VALUE(double)
DOCUMENT_VALUE(bool)
DOCUMENT_VALUE(std::string)
#undef DOCUMENT_VALUE
} // namespace rook
