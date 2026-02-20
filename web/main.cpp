#include <emscripten.h>
#include <fstream>
#include <iostream>
#include <rook/vm.hpp>
#ifdef ROOK_STATIC_PLUGINS
#include <rook_static_plugins.h>
#endif
#include <stdexcept>
#include <string>

namespace {
EM_JS(void, castrelWebReportError, (const char* message), {
    const text = message ? UTF8ToString(message) : 'Unknown Castrel error';
    globalThis.__castrelError = text;
    if (typeof Module !== 'undefined' && typeof Module.onCastrelError === 'function') {
        Module.onCastrelError(text);
    }
});
} // namespace

int main() {
    try {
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
