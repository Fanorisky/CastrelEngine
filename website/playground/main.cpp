// The Rook and RKSL compilers for the playground, and the same editor features as `rook lsp`.
// `build` and `shader` return the problems, one per line.
#include "cli/assets.hpp"
#include "cli/lsp.hpp"
#include "rksl/rksl.hpp"
#include <emscripten/bind.h>
#include <exception>
#include <fstream>
#include <iterator>
#include <map>
#include <rook/compiler.hpp>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
namespace rksl = castrel::rksl;

std::string read(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot read " + path);
    return {std::istreambuf_iterator<char>(file), {}};
}

// The version that the page plays, and the ones it was sent since.
std::map<int, rook::SourceIdentity> versions;

// Writes the bytecode to the output. A version after the first only counts if the running game can
// take it, and the reason starts with "restart: " otherwise.
std::string build(const std::string& path, const std::string& output, int version, bool first) {
    try {
        rook::SourceIdentity identity;
        rook::CompileOptions options;
        options.roots = {"/lib"};
        options.identity = &identity;
        const auto program = rook::compile(path, options);
        if (first) versions.clear();
        for (const auto& [number, running] : versions)
            if (const auto conflict = rook::reloadConflict(running, identity); !conflict.empty())
                return "restart: " + conflict;
        std::ofstream out(output, std::ios::binary);
        rook::save(program, out);
        versions[version] = std::move(identity);
        return {};
    } catch (const std::exception& error) {
        return error.what();
    }
}
void adopted(int version) { versions.erase(versions.begin(), versions.lower_bound(version)); }

// Takes one message of the Language Server Protocol and returns the answers as a JSON array.
std::string language(const std::string& message) {
    static std::string answers;
    static rook::cli::LanguageServer server([](const std::string& answer) {
        answers += (answers.empty() ? "" : ",") + answer;
    });
    answers.clear();
    server.receive(message);
    return "[" + answers + "]";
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

// Programs of the playground have no manifest and no packages.
rook::cli::Project rook::cli::project(fs::path input) {
    Project project{"/work", input, input.stem().string(), {}};
    project.opts.roots = {"/work", "/lib"};
    project.opts.sdkRoots = {"/lib"};
    connectAssets(project.opts, project.assets());
    return project;
}

rook::cli::Project rook::cli::project(fs::path input, const ProjectOptions&) {
    return project(std::move(input));
}

EMSCRIPTEN_BINDINGS(compiler) {
    emscripten::function("adopted", &adopted);
    emscripten::function("build", &build);
    emscripten::function("language", &language);
    emscripten::function("shader", &shader);
}
