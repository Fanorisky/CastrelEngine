#include "assets.hpp"
#include "files.hpp"
#include "images.hpp"
#include <chrono>
#include <condition_variable>
#include <deque>
#include <future>
#include <iostream>
#include <map>
#include <ostream>
#include <thread>
#include <variant>

namespace rook {
namespace fs = std::filesystem;
namespace {
using Clock = std::chrono::steady_clock;
using Decoded =
    std::variant<castrel::Bitmap, Audio::Clip, Fonts::Font, Documents::Data, castrel::ModelData,
                 castrel::rksl::Shader, std::string>;
using Key = std::pair<Assets::Kind, fs::path>;

// A missing file has the default stamp.
struct Stamp {
    fs::file_time_type modified;
    uintmax_t size = 0;
    bool operator==(const Stamp&) const = default;
};
using Stamps = std::map<fs::path, Stamp>;
Stamp stamp(const fs::path& path) {
    std::error_code ec;
    Stamp result;
    result.modified = fs::last_write_time(path, ec);
    if (!ec) result.size = fs::file_size(path, ec);
    return ec ? Stamp{} : result;
}

std::string readFile(const fs::path& path) {
    return castrel::files::read(path);
}
bool validText(std::string_view text) {
    for (size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const size_t width = lead < 0x80 ? 1 : lead >= 0xc2 && lead < 0xe0 ? 2 : (lead & 0xf0) == 0xe0 ? 3
                             : lead >= 0xf0 && lead < 0xf5 ? 4 : 0;
        if (!width || i + width > text.size() || !lead) return false;
        uint32_t point = width == 1 ? lead : lead & (0x7f >> width);
        for (size_t j = 1; j < width; ++j) {
            const auto next = static_cast<unsigned char>(text[i + j]);
            if ((next & 0xc0) != 0x80) return false;
            point = point << 6 | (next & 0x3f);
        }
        if ((width == 3 && point < 0x800) || (width == 4 && point < 0x10000) || point > 0x10ffff ||
            (point >= 0xd800 && point < 0xe000))
            return false;
        i += width;
    }
    return true;
}

std::string decodeText(const fs::path& path) {
    auto text = readFile(path);
    if (text.starts_with("\xef\xbb\xbf")) text.erase(0, 3);
    if (!validText(text)) throw std::runtime_error("asset is not UTF-8 text: " + path.string());
    return text;
}

Decoded decode(const Key& key, const fs::path& root, const std::function<void(const fs::path&)>& visit = {}) {
    auto& [kind, path] = key;
    switch (kind) {
    case Assets::Texture:
        return castrel::readImage(path);
    case Assets::Sound:
    case Assets::Music:
        return Audio::decode(path, kind == Assets::Music);
    case Assets::Font:
        return Fonts::decode(path);
    case Assets::Json:
        return Documents::decode(path);
    case Assets::Mesh:
        return castrel::readModel(path, root, visit);
    case Assets::Text:
        return decodeText(path);
    case Assets::Shader:
        return castrel::rksl::load(readFile(path), path.lexically_relative(root).generic_string(),
                                   [&](const std::string& name) {
                                       const auto module = fs::weakly_canonical(root / name);
                                       const auto inside = module.lexically_relative(root);
                                       if (inside.empty() || *inside.begin() == "..")
                                           throw std::runtime_error(name + " is outside the assets");
                                       if (visit) visit(module);
                                       return readFile(module);
                                   });
    }
    throw std::runtime_error("unknown asset kind");
}

// The queue holds CPU work only. Result publication and deletion belong to the game thread.
class Workers {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::packaged_task<Decoded()>> jobs;
    bool closing = false;
    std::vector<std::jthread> pool;
    void run() {
        for (;;) {
            std::unique_lock lock(mutex);
            wake.wait(lock, [&] { return closing || !jobs.empty(); });
            if (closing) return;
            auto next = std::move(jobs.front());
            jobs.pop_front();
            lock.unlock();
            next();
        }
    }

  public:
    ~Workers() {
        {
            std::lock_guard lock(mutex);
            closing = true;
        }
        wake.notify_all();
    }
    std::future<Decoded> start(const Key& key, const fs::path& root) {
#ifdef __EMSCRIPTEN__
        std::promise<Decoded> promise;
        try {
            promise.set_value(decode(key, root));
        } catch (...) {
            promise.set_exception(std::current_exception());
        }
        return promise.get_future();
#else
        if (pool.empty()) {
            for (int i = 0; i < 2; ++i)
                pool.emplace_back([this] { run(); });
        }
        std::packaged_task<Decoded()> fn([key, root] { return decode(key, root); });
        auto result = fn.get_future();
        {
            std::lock_guard lock(mutex);
            if (jobs.size() >= 1024) throw std::runtime_error("asset queue is full");
            jobs.push_back(std::move(fn));
        }
        wake.notify_one();
        return result;
#endif
    }
};

struct Record {
    Key key;
    int64_t id = 0, handle = 0, refs = 0;
    bool permanent = false;
    std::future<Decoded> task;
    std::string error;
    // The last file versions tried, including versions that failed to load.
    Stamp source;
    Stamps dependencies;
    // The changed versions that the last check found.
    Stamps pending;
    Clock::time_point start;
    double millis = 0;
};
} // namespace

static bool within(const fs::path& path, const fs::path& folder) {
    auto rel = path.lexically_relative(folder);
    return !rel.empty() && *rel.begin() != "..";
}

struct Assets::Storage {
    fs::path root;
    // Folders beside the own one, by the name before the colon.
    std::map<std::string, fs::path> mounts;
    const fs::path& rootOf(const fs::path& path) const {
        if (within(path, root)) return root;
        for (const auto& [name, folder] : mounts)
            if (within(path, folder)) return folder;
        return root;
    }
    std::string nameOf(const fs::path& path) const {
        return path.lexically_relative(rootOf(path)).generic_string();
    }
    castrel::Canvas& canvas;
    Audio& audio;
    Fonts& fonts;
    Documents& docs;
    castrel::Shading& shading;
    SceneFactory scene;
    int64_t next = 1;
    struct Document {
        std::string text;
        int64_t version;
    };
    std::map<int64_t, Document> texts;
    const Document& document(int64_t handle) const {
        auto it = texts.find(handle);
        if (it == texts.end()) throw std::runtime_error("invalid text asset");
        return it->second;
    }
    std::map<Key, int64_t> paths;
    std::map<int64_t, Record> assets;
    Workers workers;
    Storage(fs::path directory, castrel::Canvas& c, Audio& a, Fonts& f, Documents& d,
            castrel::Shading& s, SceneFactory factory)
        : root(std::move(directory)), canvas(c), audio(a), fonts(f), docs(d), shading(s),
          scene(std::move(factory)) {}

    Record& get(int64_t id) {
        auto it = assets.find(id);
        if (it == assets.end()) throw std::runtime_error("invalid asset ticket");
        return it->second;
    }
    void publish(Record& record, Decoded result) {
        auto old = record.handle;
        int64_t handle = 0;
        switch (record.key.first) {
        case Texture:
            handle = canvas.upload(std::get<castrel::Bitmap>(std::move(result)), old);
            break;
        case Sound:
        case Music:
            handle = audio.store(std::get<Audio::Clip>(std::move(result)), old);
            break;
        case Font:
            handle = fonts.store(std::get<Fonts::Font>(std::move(result)), old);
            break;
        case Json:
            handle = docs.add(std::get<Documents::Data>(std::move(result)), old);
            break;
        case Mesh: {
            auto& model = std::get<castrel::ModelData>(result);
            Stamps stamps;
            for (const auto& path : model.dependencies)
                stamps.emplace(path, stamp(path));
            handle = scene().upload(std::move(model), old);
            record.dependencies = std::move(stamps);
            break;
        }
        case Text: {
            handle = old ? old : record.id;
            auto& entry = texts[handle];
            entry = {std::get<std::string>(std::move(result)), entry.version + 1};
            break;
        }
        case Shader: {
            const auto files = castrel::rksl::imports(std::get<castrel::rksl::Shader>(result));
            Stamps stamps;
            for (const auto& file : files) {
                const auto path = fs::weakly_canonical(rootOf(record.key.second) / file);
                stamps.emplace(path, stamp(path));
            }
            handle = shading.store(std::get<castrel::rksl::Shader>(std::move(result)),
                                   nameOf(record.key.second), old);
            record.dependencies = std::move(stamps);
            break;
        }
        }
        record.handle = handle;
        record.error.clear();
        record.millis =
            std::chrono::duration<double, std::milli>(Clock::now() - record.start).count();
    }
    bool finish(Record& record, bool wait) {
        if (record.task.valid()) {
            if (!wait && record.task.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return false;
            try {
                publish(record, record.task.get());
            } catch (const std::exception& e) {
                record.error = e.what();
                std::cerr << "[castrel] cannot load "
                          << nameOf(record.key.second) << ": "
                          << record.error << std::endl;
            }
        }
        return record.handle != 0;
    }
    void discard(Record& record) {
        auto handle = record.handle;
        if (handle) {
            switch (record.key.first) {
            case Texture:
                canvas.release(handle);
                break;
            case Sound:
            case Music:
                audio.release(handle);
                break;
            case Font:
                fonts.release(handle);
                break;
            case Json:
                docs.close(handle);
                break;
            case Mesh:
                scene().release(handle);
                break;
            case Shader:
                shading.release(handle);
                break;
            case Text:
                texts.erase(handle);
                break;
            }
        }
        paths.erase(record.key);
        assets.erase(record.id);
    }
};

Assets::Assets(const fs::path& path, castrel::Canvas& canvas, Audio& audio, Fonts& fonts,
               Documents& docs, castrel::Shading& shading, SceneFactory scene)
    : store(std::make_unique<Storage>(
          fs::weakly_canonical(fs::absolute(path.empty() ? fs::path("assets") : path)), canvas,
          audio, fonts, docs, shading, std::move(scene))) {
    castrel::files::mountBeside(store->root);
}
Assets::~Assets() = default;

const fs::path& Assets::root() const {
    return store->root;
}
std::string Assets::readText(const std::string& name) const {
    return decodeText(resolve(name));
}
const std::string& Assets::text(int64_t handle) const {
    return store->document(handle).text;
}
int64_t Assets::version(int64_t handle) const {
    return store->document(handle).version;
}
fs::path Assets::resolve(const fs::path& name) const {
    const auto text = name.generic_string();
    const auto colon = text.find(':');
    const auto mount = colon == std::string::npos ? store->mounts.end() : store->mounts.find(text.substr(0, colon));
    const bool other = mount != store->mounts.end();
    const auto& folder = other ? mount->second : store->root;
    const fs::path file = other ? fs::path(text.substr(colon + 1)) : name;
    auto path = fs::weakly_canonical(folder / file);
    if (file.is_absolute() || !within(path, folder) || !castrel::files::exists(path))
        throw std::runtime_error("asset unavailable: " + file.string() + " in " + folder.string());
    return path;
}
void Assets::mount(const std::string& name, const fs::path& folder) {
    // A single letter would be a drive.
    if (name.size() < 2 || name.find_first_of(":/\\") != std::string::npos)
        throw std::runtime_error("a mounted folder needs a name of two or more letters");
    store->mounts[name] = fs::weakly_canonical(fs::absolute(folder));
}

int64_t Assets::load(int64_t kind, const std::string& path, bool async) {
    if (kind < Texture || kind > Text) throw std::runtime_error("unknown asset kind");
    Key key{Kind(kind), resolve(path)};
    if (auto it = store->paths.find(key); it != store->paths.end()) {
        auto& existing = store->get(it->second);
        if (!async && !store->finish(existing, true)) throw std::runtime_error(existing.error);
        ++existing.refs;
        return existing.id;
    }
    Record record;
    record.id = store->next++;
    record.key = key;
    record.refs = 1;
    record.start = Clock::now();
    record.source = stamp(key.second);
    if (async)
        record.task = store->workers.start(key, store->rootOf(key.second));
    else
        store->publish(record, decode(key, store->rootOf(key.second)));
    auto id = record.id;
    store->paths.emplace(key, id);
    store->assets.emplace(id, std::move(record));
    return id;
}
int64_t Assets::permanent(Kind kind, const std::string& path) {
    auto id = load(kind, path, false);
    auto& record = store->get(id);
    record.permanent = true;
    --record.refs;
    return record.handle;
}
bool Assets::ready(int64_t id) {
    return store->finish(store->get(id), false);
}
int64_t Assets::handle(int64_t id) {
    auto& record = store->get(id);
    if (!store->finish(record, true)) throw std::runtime_error(record.error);
    return record.handle;
}
std::string Assets::error(int64_t id) {
    ready(id);
    return store->get(id).error;
}
int64_t Assets::references(int64_t id) const {
    return store->get(id).refs;
}
void Assets::release(int64_t id) {
    auto& record = store->get(id);
    if (!record.refs) throw std::runtime_error("asset already released");
    if (record.refs == 1 && !record.permanent)
        store->discard(record);
    else
        --record.refs;
}
bool Assets::reload(int64_t id) {
    auto& record = store->get(id);
    store->finish(record, true);
    // Stamp before decoding, so a write that lands meanwhile triggers another attempt.
    record.source = stamp(record.key.second);
    auto dependencies = record.dependencies;
    for (auto& [path, version] : dependencies)
        version = stamp(path);
    try {
        record.start = Clock::now();
        const auto& path = record.key.second;
        if (fs::weakly_canonical(path) != path || !castrel::files::exists(path))
            throw std::runtime_error("asset path changed");
        store->publish(record, decode(record.key, store->rootOf(path), [&](const fs::path& path) {
                           dependencies.try_emplace(path, stamp(path));
                       }));
        for (auto& [path, version] : record.dependencies)
            if (auto it = dependencies.find(path); it != dependencies.end()) version = it->second;
        return true;
    } catch (const std::exception& e) {
        record.error = e.what();
        record.dependencies = std::move(dependencies);
        return false;
    }
}
int Assets::refresh(std::ostream* log, bool settle) {
    int changed = 0;
    for (auto& [id, record] : store->assets) {
        if (record.task.valid() && !ready(id)) continue;
        Stamps changes;
        if (auto now = stamp(record.key.second); now != record.source)
            changes.emplace(record.key.second, now);
        for (const auto& [path, previous] : record.dependencies)
            if (auto now = stamp(path); now != previous) changes.emplace(path, now);
        // A program that saves a file empties it first.
        const bool settled = !settle || changes == record.pending;
        record.pending = std::move(changes);
        if (record.pending.empty() || !settled) continue;
        record.pending.clear();
        const bool loaded = reload(id);
        if (loaded) ++changed;
        if (!log) continue;
        auto name = store->nameOf(record.key.second);
        // The reader of a text reports whether it accepted the new version.
        if (loaded && record.key.first == Text) continue;
        if (loaded)
            *log << "[castrel] reloaded " << name << std::endl;
        else
            *log << "[castrel] keeping asset " << name << ": " << record.error << std::endl;
    }
    return changed;
}
size_t Assets::count() const {
    return store->assets.size();
}
double Assets::loadTime(int64_t id) const {
    return store->get(id).millis;
}
} // namespace rook
