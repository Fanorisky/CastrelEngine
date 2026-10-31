#include "assets.hpp"
#include "raster.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>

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

// A failed glTF reload must also watch the resources that it newly refers to.
void modelDependencies(const fs::path& root) {
    castrel::Canvas canvas;
    Audio audio(true);
    Fonts fonts(canvas);
    Documents docs;
    Raster raster;
    castrel::Scene scene(nullptr, nullptr, nullptr, raster, canvas);
    castrel::Shading shading;
    Assets assets(root, canvas, audio, fonts, docs, shading, [&]() -> castrel::Scene& { return scene; });
    auto model = [&](const std::string& buffer) {
        std::ofstream(root / "model.gltf")
            << R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":36,"uri":")" << buffer
            << R"("}],"bufferViews":[{"buffer":0,"byteLength":36}],"accessors":[{"bufferView":0,)"
            << R"("componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}],)"
            << R"("meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],)"
            << R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    };
    auto buffer = [&](const char* name) {
        const float points[]{0, 0, 0, 1, 0, 0, 0, 1, 0};
        std::ofstream(root / name, std::ios::binary)
            .write(reinterpret_cast<const char*>(points), sizeof points);
    };
    buffer("a.bin");
    model("a.bin");
    auto id = assets.load(Assets::Mesh, "model.gltf", false);
    check(assets.refresh() == 0, "unchanged model");
    model("second.bin");
    check(assets.refresh() == 0 && !assets.error(id).empty(), "missing model buffer");
    buffer("second.bin");
    check(assets.refresh() == 1 && assets.refresh() == 0 && assets.error(id).empty(),
          "model buffer added later");
    assets.release(id);
}

int main() {
    Directory root;
    castrel::Canvas canvas;
    Audio audio(true);
    Fonts fonts(canvas);
    Documents docs;
    castrel::Shading shading;
    Assets assets(root.path, canvas, audio, fonts, docs, shading,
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
    auto future = fs::last_write_time(file) + std::chrono::seconds(5);
    auto write = [&](const fs::path& path, const char* text) {
        std::ofstream(path) << text;
        fs::last_write_time(path, future);
    };
    std::ostringstream log;
    auto lines = [&] {
        auto text = log.str();
        return std::count(text.begin(), text.end(), '\n');
    };
    write(file, R"({"levels":[)");
    check(assets.refresh(&log) == 0 && assets.refresh(&log) == 0, "incomplete file");
    check(log.str().starts_with("[castrel] keeping asset config.json: ") && lines() == 1,
          "report each failed version once");
    check(docs.get<int64_t>(id, "/levels/0/hp", 0) == 50, "keep data after a failed refresh");
    log.str("");
    write(file, R"({"levels":[{"hp":25}]})");
    check(assets.refresh(&log) == 1 && assets.refresh(&log) == 0, "same time, different size");
    check(log.str() == "[castrel] reloaded config.json\n" && assets.error(a).empty() &&
              docs.get<int64_t>(id, "/levels/0/hp", 0) == 25,
          "recover from a failed refresh");
    log.str("");
    write(file, "");
    check(!assets.refresh(&log, true), "file in the middle of a save");
    write(file, R"({"levels":[{"hp":3}]})");
    check(!assets.refresh(&log, true) && assets.refresh(&log, true) == 1 &&
              !assets.refresh(&log, true) && log.str() == "[castrel] reloaded config.json\n",
          "load a file once it has settled");
    fs::rename(file, root.path / "moved.json");
    log.str("");
    check(!assets.refresh(&log) && !assets.refresh(&log) && lines() == 1, "missing file");
    fs::rename(root.path / "moved.json", file);
    check(assets.refresh() == 1 && assets.error(a).empty(), "restored file");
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
    const auto other = root.path / ".." / (root.path.filename().string() + "-other");
    fs::create_directories(other);
    std::ofstream(other / "config.json") << R"({"hp":7})";
    std::ofstream(root.path / "level:config.json") << "{}";
    auto fails = [&](auto&& run) {
        try {
            run();
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    check(fails([&] { assets.mount("x", other); }) && fails([&] { assets.mount("a:b", other); }), "names of mounts");
    check(!fails([&] { assets.release(assets.load(Assets::Json, "level:config.json", false)); }), "colon in a name");
    assets.mount("level", other);
    auto mounted = assets.load(Assets::Json, "level:config.json", true);
    check(docs.get<int64_t>(assets.handle(mounted), "/hp", 0) == 7, "mounted folder");
    check(fails([&] { assets.load(Assets::Json, "level:../" + root.path.filename().string() + "/config.json", false); }), "outside of a mount");
    check(fails([&] { assets.load(Assets::Json, "level:" + fs::canonical(other / "config.json").string(), false); }), "absolute path in a mount");
    std::ofstream(other / "config.json") << R"({"hp":12})";
    log.str("");
    check(assets.refresh(&log) == 1 && docs.get<int64_t>(assets.handle(mounted), "/hp", 0) == 12 &&
              log.str() == "[castrel] reloaded config.json\n",
          "reload a mounted file");
    assets.release(mounted);
    fs::remove_all(other);
    modelDependencies(root.path);
}
