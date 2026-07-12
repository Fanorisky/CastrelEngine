#include <emscripten.h>
#ifdef ROOK_EMBEDDED
#include <iterator>
#include <string>
extern "C" int rook_game_main(int argc, char** argv);
#else
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <optional>
#include <rook/vm.hpp>
#ifdef ROOK_STATIC_PLUGINS
#include <rook_static_plugins.h>
#endif
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#endif

namespace {
EM_JS(void, castrelWebReportError, (const char* message), {
    const text = message ? UTF8ToString(message) : 'Unknown Castrel error';
    globalThis.__castrelError = text;
    if (typeof Module !== 'undefined' && typeof Module.onCastrelError === 'function') {
        Module.onCastrelError(text);
    }
});

// SDL stores user data in /libsdl. Keep it in IndexedDB, with one database per
// page because IDBFS drops files that another open game wrote to a shared one.
EM_ASYNC_JS(void, castrelWebMountSaves, (), {
    const page = location.pathname.split('/').filter((part) => part && part !== 'index.html');
    const folder = ['/saves', ...page].join('/');
    FS.mkdirTree(folder);
    FS.symlink(folder, '/libsdl');
    if (!globalThis.indexedDB) return;
    FS.mount(IDBFS, {autoPersist : true}, folder);
    await new Promise((resolve) => FS.syncfs(true, (error) => {
        if (error) console.warn('Castrel saves will not persist:', error);
        resolve();
    }));
});

// A page that runs code in progress sets how many loop iterations and calls a frame may take. A
// loop that never ends would block the whole tab. Changed assets are then loaded again as well.
// `rook test --target web` serves one page for every test and waits for its outcome.
EM_JS(int, castrelWebTest, (), {
    return Number(new URLSearchParams(location.search).get('test') ?? -1);
});
EM_JS(void, castrelWebTested, (int test, const char* error), {
    fetch('castrel-test?test=' + test, {method : 'POST', body : UTF8ToString(error)})
        .then((response) => response.text())
        .then((next) => { if (next) location.search = '?test=' + next; });
});
EM_JS(int, castrelWebRun, (), { return globalThis.castrelRun ? 1 : 0; });
// Code that can change while it runs is interpreted, so a page asks for it.
EM_JS(int, castrelWebReloads, (), { return Module.castrelReloads ? 1 : 0; });
// Changed code that the page has compiled for the running game.
EM_JS(int, castrelWebNext, (), {
    const next = Module.castrelNext;
    if (!next) return 0;
    Module.castrelNext = undefined;
    FS.writeFile('/game/next.rbc', next);
    return 1;
});
EM_JS(double, castrelWebFrameLimit, (), { return Module.castrelFrameLimit || 0; });
} // namespace

#ifdef ROOK_EMBEDDED
int main() {
    castrelWebMountSaves();
    std::string args[]{"game", "--renderer", "gl", "--assets", "/game/assets", "--render-stats"};
    char* argv[std::size(args) + 1]{};
    for (size_t i = 0; i < std::size(args); ++i)
        argv[i] = args[i].data();
    // The runtime prints the reason and the Rook stack trace to the console.
    const int code = rook_game_main(int(std::size(args)), argv);
    if (code) castrelWebReportError("The game stopped with an error. See the browser console.");
    return code;
}
#else
namespace {
const rook::VM* running = nullptr;
}
// The page calls this after every frame when it has set a limit.
extern "C" EMSCRIPTEN_KEEPALIVE void castrelWebFrameDone() {
    if (!running) return;
    auto& context = const_cast<CvContext&>(running->context());
    context.turns = int64_t(context.options.turns);
}

int main() {
    std::vector<int> tests;
    int test = -1;
    try {
        std::ifstream list("/game/tests.txt");
        for (int function; list >> function;)
            tests.push_back(function);
        if (!tests.empty()) test = castrelWebTest();
        if (tests.empty()) castrelWebMountSaves();
        std::ifstream source("/game/game.rbc", std::ios::binary);
        if (!source) throw std::runtime_error("Cannot open preloaded bytecode /game/game.rbc");

        rook::Options options;
        options.headless = false;
        options.renderer = "gl";
        options.assets = "/game/assets";
        options.renderStats = true;
#ifdef ROOK_STATIC_PLUGINS
        rook_register_vm_plugins(options);
#endif

        options.pausing = {"castrelClipboard"};
        options.turns = uint64_t(castrelWebFrameLimit());
        if (options.turns) setenv("ROOK_WATCH", "1", 1);
        if (castrelWebRun() && tests.empty()) setenv("ROOK_RUN", "1", 1);

        auto program = rook::load(source);
        if (!tests.empty()) program.entry = tests.at(size_t(test));
        rook::VM vm(std::move(program), options);
        running = &vm;
        if (castrelWebReloads())
            vm.watch([]() -> std::optional<rook::Program> {
                if (!castrelWebNext()) return std::nullopt;
                std::ifstream next("/game/next.rbc", std::ios::binary);
                return rook::load(next);
            });
        const int code = vm.run();
        if (!tests.empty()) castrelWebTested(test, "");
        return code;
    } catch (const std::exception& error) {
        std::cerr << "Castrel Web fatal error: " << error.what() << '\n';
        castrelWebReportError(error.what());
        if (!tests.empty()) castrelWebTested(test, error.what());
        return 1;
    }
}
#endif
