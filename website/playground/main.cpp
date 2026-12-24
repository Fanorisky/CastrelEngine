// The Rook and RKSL compilers for the playground. Both functions return the problems, one per line.
#include "rksl/rksl.hpp"
#include <emscripten/bind.h>
#include <exception>
#include <fstream>
#include <iterator>
#include <rook/compiler.hpp>
#include <stdexcept>
#include <string>

namespace {
namespace rksl = castrel::rksl;

std::string read(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot read " + path);
    return {std::istreambuf_iterator<char>(file), {}};
}

// Writes the bytecode to the output, unless that is empty.
std::string build(const std::string& path, const std::string& output) {
    try {
        rook::CompileOptions options;
        options.roots = {"/lib"};
        const auto program = rook::compile(path, options);
        if (!output.empty()) {
            std::ofstream out(output, std::ios::binary);
            rook::save(program, out);
        }
        return {};
    } catch (const std::exception& error) {
        return error.what();
    }
}

// Checks a shader or module and runs its tests. The name is relative to the working directory.
std::string shader(const std::string& name) {
    try {
        const auto source = read(name);
        if (rksl::isModule(source)) rksl::checkModule(source, name, read);
        else rksl::compile(source, name, read);
        std::string problems;
        for (const auto& result : rksl::test(source, name, read))
            if (!result.error.empty())
                problems += result.file + ':' + std::to_string(result.line) + ':' +
                            std::to_string(result.column) + ": " + result.error + " in \"" + result.name +
                            "\"\n";
        return problems;
    } catch (const std::exception& error) {
        return error.what();
    }
}
} // namespace

EMSCRIPTEN_BINDINGS(compiler) {
    emscripten::function("build", &build);
    emscripten::function("shader", &shader);
}
