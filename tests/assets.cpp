#include "assets.hpp"
#include <chrono>
#include <fstream>
#include <iostream>

using namespace rook;
namespace fs = std::filesystem;
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
struct Directory {
    fs::path path = fs::temp_directory_path() /
                    ("castrel-assets-" +
                     std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Directory() { fs::create_directories(path / "nested"); }
    ~Directory() { fs::remove_all(path); }
};

int main() {
    Directory root;
    castrel::Canvas canvas;
    Audio audio(true);
    Fonts fonts(canvas);
    Documents docs;
    Assets assets(root.path, canvas, audio, fonts, docs,
                  []() -> castrel::Scene& { throw std::runtime_error("unexpected scene"); });
    auto file = root.path / "config.json";
    std::ofstream(file) << R"({"levels":[{"hp":100}]})";
    auto a = assets.load(Assets::Json, "config.json", true);
    auto b = assets.load(Assets::Json, "nested/../config.json", false);
    auto id = assets.handle(a);
    check(a == b && assets.references(a) == 2 && assets.ready(a), "canonical cache");
    check(docs.get<int64_t>(id, "/levels/0/hp", 0) == 100, "JSON pointer");
    std::ofstream(file) << "broken";
    check(!assets.reload(a) && !assets.error(a).empty(), "failed reload");
    check(docs.get<int64_t>(id, "/levels/0/hp", 0) == 100, "preserve last good data");
    std::ofstream(file) << R"({"levels":[{"hp":50}]})";
    fs::last_write_time(file, fs::last_write_time(file) + std::chrono::seconds(5));
    check(assets.refresh() == 1 && assets.refresh() == 0, "timestamp change");
    check(assets.handle(a) == id && docs.get<int64_t>(id, "/levels/0/hp", 0) == 50,
          "stable handle");
    assets.release(a);
    assets.release(b);
    check(assets.count() == 0, "release");
    std::ofstream(file) << "broken";
    auto failed = assets.load(Assets::Json, "config.json", true);
    bool error = false;
    try {
        assets.handle(failed);
    } catch (const std::exception&) {
        error = true;
    }
    check(error && !assets.ready(failed) && !assets.error(failed).empty(), "async error");
    assets.release(failed);
    std::ofstream(file) << "{}";
    for (int i = 0; i < 128; ++i)
        assets.release(assets.load(Assets::Json, "config.json", true));
    check(!assets.count(), "release outstanding work");
}
