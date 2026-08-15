// `rook bundle` starts this tool as `rook-pack DIR`, where project.json describes the game. It
// writes the assets into one file beside the program.
#include "../pack.hpp"
#include <algorithm>
#include <iostream>

using namespace castrel::tools;

namespace {
void pack(const fs::path& stage) {
    const auto project = Json::parse(read(stage / "project.json"));
    const auto output = file(project.at("output").get<std::string>());
    const auto patch = project.value("patch", "");
    Pack pack;
    pack.addAssets(file(project.at("assets").get<std::string>()));
    pack.prepare(project, castrel::BlockFamily::Desktop);
    int number = 0;
    if (!patch.empty()) {
        // An installed game has the first pack and any patches beside it.
        const auto folder = fs::absolute(file(patch)).parent_path();
        Pack::Index before;
        Pack::load(file(patch), before);
        while (fs::is_regular_file(folder / ("game" + std::to_string(++number) + ".pak")))
            Pack::load(folder / ("game" + std::to_string(number) + ".pak"), before);
        if (!pack.subtract(before)) {
            std::cout << "No asset changed since " << patch << std::endl;
            return;
        }
    }
    pack.save(output / ("game" + (number ? std::to_string(number) : "") + ".pak"));
    pack.report();
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::runtime_error("this tool is started by `rook bundle`");
        pack(file(argv[1]));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
