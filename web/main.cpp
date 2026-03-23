#include <emscripten.h>
#ifdef ROOK_EMBEDDED
#include <iterator>
#include <string>
extern "C" int rook_game_main(int argc, char** argv);
#else
#include <fstream>
#include <iostream>
#include <rook/vm.hpp>
#ifdef ROOK_STATIC_PLUGINS
#include <rook_static_plugins.h>
#endif
#include <stdexcept>
#include <string>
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
int main() {
    try {
        castrelWebMountSaves();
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

        rook::VM vm(rook::load(source), options);
        return vm.run();
    } catch (const std::exception& error) {
        std::cerr << "Castrel Web fatal error: " << error.what() << '\n';
        castrelWebReportError(error.what());
        return 1;
    }
}
#endif
