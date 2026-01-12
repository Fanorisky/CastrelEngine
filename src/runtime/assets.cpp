#include "assets.hpp"
#include "images.hpp"
#include <chrono>
#include <condition_variable>
#include <deque>
#include <future>
#include <map>
#include <thread>
#include <variant>

namespace rook {
namespace fs = std::filesystem;
namespace {
using Clock = std::chrono::steady_clock;
using Decoded =
    std::variant<castrel::Bitmap, Audio::Clip, Fonts::Font, Documents::Data, castrel::ModelData>;
using Key = std::pair<Assets::Kind, fs::path>;

Decoded decode(const Key& key, const fs::path& root) {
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
        return castrel::readModel(path, root);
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
    fs::file_time_type modified;
    std::map<fs::path, fs::file_time_type> dependencies;
    Clock::time_point start;
    double millis = 0;
};
} // namespace

struct Assets::Storage {
    fs::path root;
    castrel::Canvas& canvas;
    Audio& audio;
    Fonts& fonts;
    Documents& docs;
    SceneFactory scene;
    int64_t next = 1;
    std::map<Key, int64_t> paths;
    std::map<int64_t, Record> assets;
    Workers workers;
    Storage(fs::path directory, castrel::Canvas& c, Audio& a, Fonts& f, Documents& d,
            SceneFactory factory)
        : root(std::move(directory)), canvas(c), audio(a), fonts(f), docs(d),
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
            std::map<fs::path, fs::file_time_type> times;
            for (const auto& path : model.dependencies)
                times.emplace(path, fs::last_write_time(path));
            handle = scene().upload(std::move(model), old);
            record.dependencies = std::move(times);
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
            }
        }
        paths.erase(record.key);
        assets.erase(record.id);
    }
};

Assets::Assets(const fs::path& path, castrel::Canvas& canvas, Audio& audio, Fonts& fonts,
               Documents& docs, SceneFactory scene)
    : store(std::make_unique<Storage>(
          fs::weakly_canonical(fs::absolute(path.empty() ? fs::path("assets") : path)), canvas,
          audio, fonts, docs, std::move(scene))) {}
Assets::~Assets() = default;

const fs::path& Assets::root() const {
    return store->root;
}
fs::path Assets::resolve(const fs::path& name) const {
    auto path = fs::weakly_canonical(store->root / name);
    auto rel = path.lexically_relative(store->root);
    if (name.is_absolute() || rel.empty() || *rel.begin() == ".." || !fs::is_regular_file(path))
        throw std::runtime_error("asset unavailable: " + name.string() + " in " +
                                 store->root.string());
    return path;
}

int64_t Assets::load(int64_t kind, const std::string& path, bool async) {
    if (kind < Texture || kind > Mesh) throw std::runtime_error("unknown asset kind");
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
    record.modified = fs::last_write_time(key.second);
    if (async)
        record.task = store->workers.start(key, store->root);
    else
        store->publish(record, decode(key, store->root));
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
    try {
        record.start = Clock::now();
        auto canonical = resolve(record.key.second.lexically_relative(store->root));
        if (canonical != record.key.second) throw std::runtime_error("asset path changed");
        auto modified = fs::last_write_time(canonical);
        store->publish(record, decode(record.key, store->root));
        record.modified = modified;
        return true;
    } catch (const std::exception& e) {
        record.error = e.what();
        return false;
    }
}
int Assets::refresh() {
    int changed = 0;
    for (auto& [id, record] : store->assets) {
        if (record.task.valid() && !ready(id)) continue;
        std::error_code ec;
        auto timestamp = fs::last_write_time(record.key.second, ec);
        bool dirty = ec || timestamp != record.modified;
        for (const auto& [path, previous] : record.dependencies) {
            if (dirty) break;
            dirty = fs::last_write_time(path, ec) != previous || ec;
        }
        if (dirty && reload(id)) ++changed;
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
