#include <rook/vm.hpp>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: render scene.rbc frame.png\n";
        return 1;
    }
    try {
        std::ifstream source(argv[1], std::ios::binary);
        if (!source) throw std::runtime_error("Cannot open scene");
        rook::Options options;
        options.headless = true;
        options.frames = 8;
        options.limit = 10000000;
        options.screenshot = argv[2];
        options.assets = rook::defaultAssets(argv[1]);
        rook::VM vm(rook::load(source), options);
        return vm.run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
