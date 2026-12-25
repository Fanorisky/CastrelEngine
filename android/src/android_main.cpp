#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "log_redirect.hpp"
#ifdef ROOK_EMBEDDED
extern "C" int rook_game_main(int argc, char** argv);
#else
#include <rook/vm.hpp>
#ifdef ROOK_STATIC_PLUGINS
#include <rook_static_plugins.h>
#endif
#endif

#include <dlfcn.h>
#include <sys/system_properties.h>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <set>
#include <string>
#include <vector>

namespace {

struct AndroidRuntimeState {
    std::atomic<int> pauseCount{0};
    std::atomic<int> resumeCount{0};
    std::atomic<int> touchCount{0};
};

bool SDLCALL androidEventWatch(void* userdata, SDL_Event* event) {
    auto* state = static_cast<AndroidRuntimeState*>(userdata);
    if (!state || !event) return true;

    switch (event->type) {
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
        SDL_Log("CastrelAndroid: lifecycle WILL_ENTER_BACKGROUND");
        break;
    case SDL_EVENT_DID_ENTER_BACKGROUND: {
        const int pauses = state->pauseCount.fetch_add(1) + 1;
        SDL_Log("CastrelAndroid: lifecycle DID_ENTER_BACKGROUND (pauses=%d)", pauses);
        break;
    }
    case SDL_EVENT_WILL_ENTER_FOREGROUND:
        SDL_Log("CastrelAndroid: lifecycle WILL_ENTER_FOREGROUND");
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND: {
        const int resumes = state->resumeCount.fetch_add(1) + 1;
        SDL_Log("CastrelAndroid: lifecycle DID_ENTER_FOREGROUND (resumes=%d)", resumes);
        break;
    }
    case SDL_EVENT_RENDER_DEVICE_RESET:
    case SDL_EVENT_RENDER_TARGETS_RESET:
        SDL_Log("CastrelAndroid: lifecycle RENDER_RESET (type=%u)", event->type);
        break;
    case SDL_EVENT_LOW_MEMORY:
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "CastrelAndroid: lifecycle LOW_MEMORY");
        break;
    case SDL_EVENT_TERMINATING:
        SDL_Log("CastrelAndroid: lifecycle TERMINATING");
        break;
    // Castrel reads fingers itself. The first one also drives mouse1 through
    // SDL_HINT_TOUCH_MOUSE_EVENTS.
    case SDL_EVENT_FINGER_DOWN: {
        const int count = state->touchCount.fetch_add(1) + 1;
        SDL_Log("CastrelAndroid: touch DOWN finger=%lld norm=(%.3f,%.3f) total=%d",
                static_cast<long long>(event->tfinger.fingerID), event->tfinger.x, event->tfinger.y,
                count);
        break;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        SDL_Log("CastrelAndroid: touch %s finger=%lld norm=(%.3f,%.3f)",
                event->type == SDL_EVENT_FINGER_CANCELED ? "CANCELED" : "UP",
                static_cast<long long>(event->tfinger.fingerID), event->tfinger.x, event->tfinger.y);
        break;
    default:
        break;
    }
    return true;
}

std::string loadAssetText(const std::string& relativePath) {
    size_t size = 0;
    void* bytes = SDL_LoadFile(relativePath.c_str(), &size);
    if (!bytes) {
        throw std::runtime_error("cannot read packaged Android asset '" + relativePath +
                                 "': " + SDL_GetError());
    }
    std::string content(static_cast<const char*>(bytes), size);
    SDL_free(bytes);
    return content;
}

void stagePackagedAsset(const std::string& assetRelPath, const std::filesystem::path& assetRoot) {
    const std::string source = "castrel/assets/" + assetRelPath;
    size_t size = 0;
    void* bytes = SDL_LoadFile(source.c_str(), &size);
    if (!bytes) {
        throw std::runtime_error("cannot read packaged game asset '" + source +
                                 "': " + SDL_GetError());
    }
    const auto destination = assetRoot / std::filesystem::path(assetRelPath);
    if (destination.has_parent_path()) {
        std::filesystem::create_directories(destination.parent_path());
    }
    const bool saved = SDL_SaveFile(destination.c_str(), bytes, size);
    SDL_free(bytes);
    if (!saved) {
        throw std::runtime_error("cannot stage game asset '" + assetRelPath + "' to '" +
                                 destination.string() + "': " + SDL_GetError());
    }
}

// Saves live beside castrel-app in internal storage, so only assetRoot is pruned.
void removeStaleAssets(const std::filesystem::path& assetRoot, const std::set<std::string>& keep) {
    namespace fs = std::filesystem;
    std::error_code error;
    std::vector<fs::path> found;
    for (fs::recursive_directory_iterator it(assetRoot, error), end; !error && it != end;
         it.increment(error))
        found.push_back(it->path());
    // Children follow their directory, and remove() leaves directories still in use.
    for (auto path = found.rbegin(); path != found.rend(); ++path) {
        if (!fs::is_directory(fs::symlink_status(*path, error)) &&
            keep.contains(path->lexically_relative(assetRoot).generic_string()))
            continue;
        fs::remove(*path, error);
    }
}

size_t stageAllAssets(const std::filesystem::path& assetRoot) {
    std::filesystem::create_directories(assetRoot);
    const std::string manifest = loadAssetText("castrel/assets.txt");
    std::istringstream lines(manifest);
    std::string entry;
    std::set<std::string> entries;
    while (std::getline(lines, entry)) {
        while (!entry.empty() && (entry.back() == '\r' || entry.back() == '\n')) entry.pop_back();
        if (!entry.empty()) entries.insert(entry);
    }
    removeStaleAssets(assetRoot, entries);
    for (const auto& asset : entries) stagePackagedAsset(asset, assetRoot);
    return entries.size();
}

#ifndef ROOK_EMBEDDED
rook::Program loadPackagedProgram() {
    std::string data = loadAssetText("castrel/game.rbc");
    std::istringstream input(std::move(data), std::ios::in | std::ios::binary);
    return rook::load(input);
}
#endif

#ifndef ROOK_EMBEDDED
// `rook run --target android --watch` marks the package and puts changes in this folder.
// Release packages never hold the mark.
bool watched() {
    void* bytes = SDL_LoadFile("castrel/watch.txt", nullptr);
    SDL_free(bytes);
    return bytes != nullptr;
}
// `rook test --target android` lists the functions of its tests in the package. It names the one to
// run in a property, and reads the outcome from this file: empty for success, or the error.
class Test {
    std::filesystem::path file;
    int function = -1;

  public:
    explicit Test(const std::filesystem::path& folder) : file(folder / "test.txt") {
        void* bytes = SDL_LoadFile("castrel/tests.txt", nullptr);
        if (!bytes) return;
        std::istringstream list(static_cast<const char*>(bytes));
        SDL_free(bytes);
        char value[PROP_VALUE_MAX]{};
        __system_property_get("debug.castrel.test", value);
        const int wanted = *value ? std::atoi(value) : 0;
        for (int i = 0, next; list >> next; ++i)
            if (i == wanted) function = next;
        if (function < 0) throw std::runtime_error("this package has no test " + std::to_string(wanted));
    }
    bool active() const { return function >= 0; }
    void select(rook::Program& program) const {
        if (active()) program.entry = function;
    }
    void finish(const std::string& error) const {
        if (!active()) return;
        auto partial = file;
        partial += ".partial";
        std::ofstream(partial, std::ios::binary) << "done\n" << error;
        std::filesystem::rename(partial, file);
    }
};
// The game compiled with --native, or the plugins of a bytecode game.
struct NativeCode {
    int (*run)(int, char**) = nullptr;
    void (*plugins)(CvContext*) = nullptr;

    NativeCode() {
        void* library = dlopen("libgame.so", RTLD_NOW);
        if (!library) {
            const std::string error = dlerror();
            if (error.find("\"libgame.so\" not found") == error.npos) throw std::runtime_error(error);
            return;
        }
        run = reinterpret_cast<int (*)(int, char**)>(dlsym(library, "rook_game_main"));
        plugins = reinterpret_cast<void (*)(CvContext*)>(dlsym(library, "rook_game_plugins"));
    }
};
int runNative(int (*start)(int, char**), std::string assets, std::string renderer) {
    std::string app = "game", assetFlag = "--assets", rendererFlag = "--renderer";
    char* args[]{app.data(),          assetFlag.data(), assets.data(),
                 rendererFlag.data(), renderer.data(),  nullptr};
    return start(5, args);
}
class Updates {
    std::filesystem::path file;
    std::chrono::steady_clock::time_point next{};

  public:
    explicit Updates(std::filesystem::path file) : file(std::move(file)) {}
    std::optional<rook::Program> poll() {
        const auto now = std::chrono::steady_clock::now();
        if (now < next) return std::nullopt;
        next = now + std::chrono::milliseconds(200);
        auto taken = file;
        taken += ".taken";
        std::error_code error;
        std::filesystem::rename(file, taken, error);
        if (error) return std::nullopt;
        std::ifstream input(taken, std::ios::binary);
        return rook::load(input);
    }
};
#endif

std::string selectRenderer() {
    const char* hint = SDL_GetHint("CASTREL_ANDROID_RENDERER");
    if (hint && (*hint != '\0')) return std::string(hint);
    // OpenGL ES 3, or the software renderer on devices without it.
    return "auto";
}

// SDL applies this hint when it opens the window, over the manifest's setting.
const char* packagedOrientation() {
    size_t size = 0;
    void* bytes = SDL_LoadFile("castrel/orientation.txt", &size);
    const std::string name = bytes ? std::string(static_cast<const char*>(bytes), size) : "";
    SDL_free(bytes);
    if (name == "portrait") return "Portrait PortraitUpsideDown";
    if (name == "any") SDL_SetHint("CASTREL_ANDROID_ROTATES", "1");
    if (name == "any") return "LandscapeLeft LandscapeRight Portrait PortraitUpsideDown";
    return "LandscapeLeft LandscapeRight";
}

// SDL's default output also writes to stderr, which would log every message twice.
void SDLCALL logOutput(void*, int category, SDL_LogPriority priority, const char* message) {
    int level = ANDROID_LOG_INFO;
    if (priority <= SDL_LOG_PRIORITY_VERBOSE) level = ANDROID_LOG_VERBOSE;
    else if (priority == SDL_LOG_PRIORITY_DEBUG) level = ANDROID_LOG_DEBUG;
    else if (priority == SDL_LOG_PRIORITY_WARN) level = ANDROID_LOG_WARN;
    else if (priority == SDL_LOG_PRIORITY_ERROR) level = ANDROID_LOG_ERROR;
    else if (priority == SDL_LOG_PRIORITY_CRITICAL) level = ANDROID_LOG_FATAL;
    __android_log_write(level, category == SDL_LOG_CATEGORY_APPLICATION ? "SDL/APP" : "SDL",
                        message);
}

// SDL's Android dialog cannot scroll, so long text would push its button off screen.
// JNI strings also abort on malformed or four-byte UTF-8.
std::string dialogText(const std::string& text) {
    constexpr int maxRows = 9, rowWidth = 60;
    std::string result;
    const char* next = text.c_str();
    int rows = 1, column = 0;
    while (const Uint32 codepoint = SDL_StepUTF8(&next, nullptr)) {
        if (codepoint == '\n' || ++column > rowWidth) {
            column = codepoint == '\n' ? 0 : 1;
            if (++rows > maxRows) return result + "\n... (full error in logcat)";
        }
        char encoded[4];
        const char* end = SDL_UCS4ToUTF8(codepoint > 0xffff ? 0xfffd : codepoint, encoded);
        result.append(encoded, size_t(end - encoded));
    }
    return result;
}

void showFatalError(const std::string& error) {
    if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "The game stopped with an error",
                                  dialogText(error).c_str(), nullptr))
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "CastrelAndroid: error dialog failed: %s",
                     SDL_GetError());
}

// Native programs report failures on stderr. Skip earlier output when the report is found.
std::string reportedError(const std::string& output) {
    const auto start = output.rfind("runtime error: ");
    auto error = start == std::string::npos ? output : output.substr(start);
    while (!error.empty() && error.back() == '\n') error.pop_back();
    return error;
}

} // namespace

int main(int, char**) {
    LogRedirect output;
    SDL_SetLogOutputFunction(logOutput, nullptr);

    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "0");

    if (!SDL_Init(SDL_INIT_EVENTS)) {
        const std::string error = std::string("SDL_Init failed: ") + SDL_GetError();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "CastrelAndroid: %s", error.c_str());
        showFatalError(error);
        return 1;
    }

    SDL_SetHint(SDL_HINT_ORIENTATIONS, packagedOrientation());

    AndroidRuntimeState state;
    if (!SDL_AddEventWatch(androidEventWatch, &state)) {
        const std::string error = std::string("event watch failed: ") + SDL_GetError();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "CastrelAndroid: %s", error.c_str());
        showFatalError(error);
        SDL_Quit();
        return 1;
    }

    int result = 1;
    std::string failure;
#ifndef ROOK_EMBEDDED
    std::optional<Test> test;
#endif
    try {
        const char* storage = SDL_GetAndroidInternalStoragePath();
        if (!storage || !*storage) {
            throw std::runtime_error("Android internal storage path unavailable");
        }
        const auto assetRoot = std::filesystem::path(storage) / "castrel-app" / "assets";
        const size_t staged = stageAllAssets(assetRoot);
        const std::string renderer = selectRenderer();

#ifdef ROOK_EMBEDDED
        SDL_Log("CastrelAndroid: launching Rook native C11 (renderer=%s staged_assets=%zu root=%s)",
                renderer.c_str(), staged, assetRoot.c_str());
        std::string app = "game", assets = "--assets", path = assetRoot.string(),
                    backend = "--renderer", driver = renderer;
        char* args[]{app.data(), assets.data(), path.data(), backend.data(), driver.data(), nullptr};
        result = rook_game_main(5, args);
        SDL_Log("CastrelAndroid: native C11 finished (code=%d)", result);
#else
        NativeCode code;
        if (code.run) {
            SDL_Log("CastrelAndroid: launching Rook native C11 (renderer=%s staged_assets=%zu)",
                    renderer.c_str(), staged);
            result = runNative(code.run, assetRoot.string(), renderer);
            SDL_Log("CastrelAndroid: native C11 finished (code=%d)", result);
        } else {
            SDL_Log("CastrelAndroid: launching Rook bytecode (renderer=%s staged_assets=%zu root=%s)",
                    renderer.c_str(), staged, assetRoot.c_str());

            rook::Options options;
            options.renderer = renderer;
            options.assets = assetRoot;
#ifdef ROOK_STATIC_PLUGINS
            rook_register_vm_plugins(options);
#endif

            const bool watching = watched();
            if (watching) {
                setenv("ROOK_WATCH", "1", 1);
                // SDL copied the environment earlier.
                SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "ROOK_WATCH", "1", true);
            }
            Updates updates(assetRoot.parent_path() / "update.rbc");
            auto program = loadPackagedProgram();
            test.emplace(assetRoot.parent_path());
            test->select(program);
            rook::VM vm(std::move(program), std::move(options));
            if (code.plugins) code.plugins(const_cast<CvContext*>(&vm.context()));
            if (watching) vm.watch([&] { return updates.poll(); });
            result = vm.run();
            SDL_Log("CastrelAndroid: Rook VM finished cleanly (code=%d touches=%d pauses=%d resumes=%d)",
                    result, state.touchCount.load(), state.pauseCount.load(), state.resumeCount.load());
        }
#endif
    } catch (const std::exception& error) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "CastrelAndroid: fatal error: %s", error.what());
        failure = error.what();
    }

    const std::string& errors = output.stop();
    if (failure.empty() && result != 0) failure = reportedError(errors);
#ifndef ROOK_EMBEDDED
    if (test && test->active()) {
        test->finish(failure);
        failure.clear();
    }
#endif
    if (!failure.empty()) showFatalError(failure);

    SDL_RemoveEventWatch(androidEventWatch, &state);
    SDL_Quit();
    return result;
}
