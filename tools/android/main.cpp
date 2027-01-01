// Backend of `rook build|run --target android`: packs bytecode into the prebuilt runtime APK.
#include "../pack.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>

using namespace castrel::tools;

namespace {
#if defined(_WIN32)
constexpr const char* exe = ".exe";
#else
constexpr const char* exe = "";
#endif
// The NDK that CI builds the runtime with.
#define NDK "30.0.16248370"

struct Result {
    int code = -1;
    std::string output;
};
using Process = std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)>;
Process start(const std::vector<std::string>& args, bool capture, bool quiet = false) {
    std::vector<const char*> argv;
    for (auto& arg : args)
        argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    const auto options = SDL_CreateProperties();
    SDL_SetPointerProperty(options, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    SDL_SetNumberProperty(options, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,
                          capture ? SDL_PROCESS_STDIO_APP : SDL_PROCESS_STDIO_INHERITED);
    if (quiet) SDL_SetBooleanProperty(options, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    else
        SDL_SetNumberProperty(options, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER,
                              SDL_PROCESS_STDIO_INHERITED);
    Process process(SDL_CreateProcessWithProperties(options), SDL_DestroyProcess);
    SDL_DestroyProperties(options);
    return process;
}
// Runs a tool and captures its output, with stderr included.
Result query(const std::vector<std::string>& args) {
    auto process = start(args, true, true);
    if (!process) return {};
    Result result;
    size_t size = 0;
    void* data = SDL_ReadProcess(process.get(), &size, &result.code);
    if (!data) return {};
    result.output.assign(static_cast<char*>(data), size);
    SDL_free(data);
    return result;
}
void require(const std::vector<std::string>& args, const std::string& step) {
    const auto result = query(args);
    if (result.code != 0)
        throw std::runtime_error(step + " failed: " +
                                 (result.code < 0 ? "cannot start " + args[0] : result.output));
}

struct Check {
    std::string name, detail, hint;
    bool ok, optional = false;
};

// Everything an APK needs from the host. Missing parts are reported together.
struct Toolchain {
    fs::path sdk, buildTools, platform, runtime, clang;
    std::string java, javac, jar, keytool, jarsigner, adb;
    std::vector<Check> checks;
    std::string packages;

    static fs::path newest(const fs::path& parent, const std::string& prefix, int minimum,
                           const std::vector<std::string>& needed) {
        fs::path best;
        std::vector<int> bestVersion;
        std::error_code ec;
        for (auto& item : fs::directory_iterator(parent, ec)) {
            auto name = item.path().filename().string();
            if (!name.starts_with(prefix)) continue;
            std::vector<int> version;
            std::istringstream parts(name.substr(prefix.size()));
            // Previews such as 37.0.0-rc1 are ignored.
            if (name.find('-', prefix.size()) != std::string::npos) continue;
            for (std::string part; std::getline(parts, part, '.');)
                version.push_back(std::atoi(part.c_str()));
            if (version.empty() || version[0] < minimum || version <= bestVersion) continue;
            if (!std::ranges::all_of(needed, [&](auto& f) { return fs::exists(item.path() / f); }))
                continue;
            best = item.path();
            bestVersion = version;
        }
        return best;
    }

    void add(bool ok, std::string name, std::string detail, std::string hint) {
        checks.push_back({std::move(name), std::move(detail), std::move(hint), ok});
    }
    void addPackage(bool ok, std::string name, std::string detail, const std::string& package) {
        const auto quoted = " \"" + package + "\"";
        if (!ok) packages += quoted;
        add(ok, std::move(name), std::move(detail), "sdkmanager" + quoted);
    }
    // One command for every missing package of the Android SDK.
    std::string install() const {
        if (packages.empty()) return {};
#if defined(_WIN32)
        const auto manager = sdk / "cmdline-tools/latest/bin/sdkmanager.bat";
#else
        const auto manager = sdk / "cmdline-tools/latest/bin/sdkmanager";
#endif
        const bool found = !sdk.empty() && fs::exists(manager);
        return (found ? "\"" + text(manager) + "\"" : std::string("sdkmanager")) + packages;
    }

    Toolchain() {
        runtime = runtimePath("CASTREL_ANDROID_RUNTIME", CASTREL_ANDROID_DATA);
        const auto built = runtimeVersion(runtime);
        add(built == CASTREL_VERSION, "Castrel runtime", text(runtime),
            built.empty() ? "this SDK was built without it, run tools/android-runtime.sh"
                          : "it is for Castrel " + built + ", expected " CASTREL_VERSION);

        std::vector<fs::path> candidates;
        for (auto* name : {"ANDROID_HOME", "ANDROID_SDK_ROOT"})
            if (!env(name).empty()) candidates.push_back(file(env(name)));
#if defined(_WIN32)
        const auto usual = file(env("LOCALAPPDATA")) / "Android/Sdk";
        candidates.push_back(usual);
#else
        const auto usual = file(env("HOME")) / "Android/Sdk";
        candidates.push_back(usual);
        candidates.push_back(file(env("HOME")) / "Library/Android/sdk");
        // The packages of Arch Linux and Debian.
        candidates.push_back("/opt/android-sdk");
        candidates.push_back("/usr/lib/android-sdk");
#endif
        for (auto& path : candidates)
            if (sdk.empty() && fs::is_directory(path)) sdk = path;
        add(!sdk.empty(), "Android SDK", text(sdk),
            "install the command line tools from developer.android.com/studio in " + text(usual) +
                ", or set ANDROID_HOME");

        buildTools = newest(sdk / "build-tools", "", 35,
                            {std::string("aapt2") + exe, std::string("zipalign") + exe,
                             "lib/apksigner.jar"});
        addPackage(!buildTools.empty(), "Build tools", text(buildTools), "build-tools;36.0.0");
        platform = newest(sdk / "platforms", "android-", CASTREL_ANDROID_TARGET, {"android.jar"});
        addPackage(!platform.empty(), "Android platform", text(platform),
                   "platforms;android-" + std::to_string(CASTREL_ANDROID_TARGET));

        std::vector<fs::path> kits;
        for (auto* name : {"ANDROID_NDK_HOME", "ANDROID_NDK_ROOT"})
            if (!env(name).empty()) kits.push_back(file(env(name)));
        kits.push_back(newest(sdk / "ndk", "", 27, {"toolchains/llvm/prebuilt"}));
        for (auto& kit : kits) {
            std::error_code ec;
            for (auto& host : fs::directory_iterator(kit / "toolchains/llvm/prebuilt", ec))
                if (const auto path = host.path() / "bin" / (std::string("clang++") + exe);
                    clang.empty() && fs::exists(path))
                    clang = path;
        }
        checks.push_back({"NDK (for --native and plugins)", text(clang), "sdkmanager \"ndk;" NDK "\"",
                          !clang.empty(), true});

        const auto home = env("JAVA_HOME");
        auto jdk = [&](const char* name) {
            return home.empty() ? name : text(file(home) / "bin" / (std::string(name) + exe));
        };
        java = jdk("java");
        javac = jdk("javac");
        jar = jdk("jar");
        keytool = jdk("keytool");
        jarsigner = jdk("jarsigner");
        const auto version = query({java, "-version"});
        std::smatch found;
        int major = 0;
        if (std::regex_search(version.output, found, std::regex("version \"(\\d+)")))
            major = std::atoi(found[1].str().c_str());
        add(major >= 17 && query({jar, "--version"}).code == 0, "Java 17 JDK",
            major ? java + " " + std::to_string(major) : java,
            major && major < 17 ? "found Java " + std::to_string(major) + ", install JDK 17 or newer"
                                : "install JDK 17 or newer and set JAVA_HOME");

        const auto local = sdk / "platform-tools" / (std::string("adb") + exe);
        adb = fs::exists(local) ? text(local) : "adb";
        const bool works = query({adb, "version"}).code == 0;
        addPackage(works, "adb (for rook run)", adb, "platform-tools");
    }

    void need(bool device) const {
        std::string missing;
        for (size_t i = 0; i < checks.size() - (device ? 0 : 1); ++i)
            if (!checks[i].ok && !checks[i].optional) missing += "\n  " + checks[i].name + ": " + checks[i].hint;
        if (!missing.empty())
            throw std::runtime_error("Android tools are missing:" + missing +
                                     "\nRun `rook doctor android` to check again.");
    }
    std::string tool(const char* name) const {
        return text(buildTools / (std::string(name) + exe));
    }
};

struct Config {
    std::string id, label, versionName, orientation = "landscape";
    int64_t versionCode = 1;
    fs::path icon;
    std::string iconBackground;
    std::vector<std::pair<std::string, std::string>> meta;
    std::vector<std::string> permissions;
    std::vector<std::string> abis;
    std::vector<std::pair<std::string, std::string>> bridges;
    std::vector<std::string> dependencies;
    bool compiler = false;
    std::string activity() const {
        return bridges.empty() ? "org.libsdl.app.SDLActivity" : "org.castrel.CastrelActivity";
    }
};

std::set<std::string> runtimeAbis(const fs::path& runtime) {
    // An SDK installed over an older one may still hold directories of other ABIs.
    return Json::parse(read(runtime / "runtime.json")).at("abis").get<std::set<std::string>>();
}

Config configure(const Json& project, const fs::path& runtime) {
    const auto& raw = project.at("config");
    auto fail = [](const std::string& message) -> void {
        throw std::runtime_error("rook.json platforms.android: " + message);
    };
    static const std::set<std::string> known{"id",          "label",       "versionName",
                                             "versionCode", "orientation", "icon",
                                             "permissions", "abis",        "iconBackground",
                                             "meta",        "bridges",     "dependencies",
                                             "compiler"};
    for (auto& [key, value] : raw.items())
        if (!known.contains(key)) fail("unknown field '" + key + "'");
    auto string = [&](const char* key, std::string fallback) {
        if (!raw.contains(key)) return fallback;
        if (!raw.at(key).is_string() || raw.at(key).get_ref<const std::string&>().empty())
            fail(std::string("'") + key + "' must be a non-empty string");
        return raw.at(key).get<std::string>();
    };
    auto list = [&](const char* key) {
        std::vector<std::string> values;
        if (!raw.contains(key)) return values;
        const auto& array = raw.at(key);
        if (!array.is_array() ||
            !std::ranges::all_of(array, [](auto& item) { return item.is_string(); }))
            fail(std::string("'") + key + "' must be an array of strings");
        return array.template get<std::vector<std::string>>();
    };

    Config config;
    const auto name = project.at("name").get<std::string>();
    std::string slug;
    for (char c : name)
        slug += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    config.id = string("id", "org.castrel." + (std::isalpha(static_cast<unsigned char>(slug[0]))
                                                   ? slug
                                                   : "game" + slug));
    static const std::regex id("[A-Za-z][A-Za-z0-9_]*(\\.[A-Za-z][A-Za-z0-9_]*)+");
    if (!std::regex_match(config.id, id)) fail("'id' must look like com.example.game");
    if (project.at("release").get<bool>() && !raw.contains("id"))
        fail("a release needs its own 'id', such as com.example.game");
    config.label = string("label", name);
    const auto version = project.at("version").get<std::string>();
    config.versionName = string("versionName", version.empty() ? "1.0.0" : version);
    if (raw.contains("versionCode")) {
        if (!raw.at("versionCode").is_number_integer()) fail("'versionCode' must be an integer");
        config.versionCode = raw.at("versionCode").get<int64_t>();
        if (config.versionCode < 1 || config.versionCode > 2100000000)
            fail("'versionCode' must be 1 to 2100000000");
    }
    config.orientation = string("orientation", config.orientation);
    if (config.orientation != "landscape" && config.orientation != "portrait" &&
        config.orientation != "any")
        fail("'orientation' must be landscape, portrait or any");
    static const std::regex permission("[A-Za-z][A-Za-z0-9_.]*");
    for (auto& item : list("permissions")) {
        if (!std::regex_match(item, permission)) fail("invalid permission '" + item + "'");
        config.permissions.push_back(item.find('.') == std::string::npos
                                         ? "android.permission." + item
                                         : item);
    }
    if (raw.contains("icon")) {
        config.icon = projectIcon(project, string("icon", ""));
        if (config.icon.empty())
            fail("'icon' must be a PNG file inside the project");
    }
    if (raw.contains("iconBackground")) {
        config.iconBackground = string("iconBackground", "");
        static const std::regex color("#[0-9A-Fa-f]{6}");
        if (!std::regex_match(config.iconBackground, color))
            fail("'iconBackground' must be a color such as #1a1a2e");
        if (config.icon.empty()) fail("'iconBackground' needs an 'icon'");
    }
    if (raw.contains("meta")) {
        static const std::regex name("[A-Za-z][A-Za-z0-9_.]*");
        if (!raw.at("meta").is_object()) fail("'meta' must be an object");
        for (auto& [key, value] : raw.at("meta").items()) {
            if (!std::regex_match(key, name)) fail("invalid 'meta' name '" + key + "'");
            if (!value.is_string() && !value.is_boolean() && !value.is_number_integer())
                fail("'meta." + key + "' must be a string, an integer, true or false");
            config.meta.emplace_back(key,
                                     value.is_string() ? value.get<std::string>() : value.dump());
        }
    }
    if (raw.contains("bridges")) {
        static const std::regex name("[A-Za-z][A-Za-z0-9_]*");
        if (!raw.at("bridges").is_object()) fail("'bridges' must be an object");
        for (auto& [key, value] : raw.at("bridges").items()) {
            if (!std::regex_match(key, name)) fail("invalid bridge name '" + key + "'");
            if (!value.is_string() || !std::regex_match(value.get<std::string>(), id))
                fail("'bridges." + key + "' must name a class such as com.example.game.Ads");
            config.bridges.emplace_back(key, value.get<std::string>());
        }
    }
    static const std::regex library("[A-Za-z0-9_.-]+:[A-Za-z0-9_.-]+:[A-Za-z0-9_.+-]+");
    for (auto& item : list("dependencies")) {
        if (!std::regex_match(item, library))
            fail("dependency '" + item + "' must look like group:name:version");
        config.dependencies.push_back(item);
    }
    const auto available = runtimeAbis(runtime);
    config.abis = list("abis");
    if (config.abis.empty()) config.abis.assign(available.begin(), available.end());
    for (auto& abi : config.abis)
        if (!available.contains(abi)) {
            std::string names;
            for (auto& item : available)
                names += " " + item;
            fail("ABI '" + abi + "' is not in this SDK, available:" + names);
        }
    if (raw.contains("compiler")) {
        if (!raw.at("compiler").is_boolean()) fail("'compiler' must be true or false");
        config.compiler = raw.at("compiler");
    }
    if (config.compiler && !fs::is_directory(runtime / "rook")) fail("this SDK has no compiler for Android");
    return config;
}

std::string escapeXml(const std::string& value) {
    std::string out;
    for (char c : value) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else if (static_cast<unsigned char>(c) < 32) out += ' ';
        else out += c;
    }
    return out;
}
// Android strings also give quotes, backslashes and a leading @ or ? a meaning.
std::string escapeResource(const std::string& value) {
    std::string out;
    for (char c : value) {
        if (c == '\\' || c == '\'' || c == '"' || ((c == '@' || c == '?') && out.empty()))
            out += '\\';
        out += c;
    }
    return escapeXml(out);
}
void replace(std::string& in, const std::string& from, const std::string& to) {
    const auto at = in.find(from);
    if (at == std::string::npos)
        throw std::runtime_error("the runtime's AndroidManifest.xml has no " + from);
    in.replace(at, from.size(), to);
}

struct Signing {
    std::string keystore, alias, storePassword, keyPassword;
};
Signing signing(const Toolchain& tools, bool release) {
    const auto keystore = env("CASTREL_ANDROID_KEYSTORE");
    if (release) {
        if (keystore.empty() || env("CASTREL_ANDROID_KEY_ALIAS").empty() ||
            env("CASTREL_ANDROID_KEYSTORE_PASSWORD").empty())
            throw std::runtime_error(
                "a release is signed with your own key. Set CASTREL_ANDROID_KEYSTORE, "
                "CASTREL_ANDROID_KEYSTORE_PASSWORD and CASTREL_ANDROID_KEY_ALIAS, and "
                "CASTREL_ANDROID_KEY_PASSWORD when it differs from the keystore password.");
        if (!fs::is_regular_file(file(keystore)))
            throw std::runtime_error("keystore not found: " + keystore);
        const char* key = env("CASTREL_ANDROID_KEY_PASSWORD").empty()
                              ? "env:CASTREL_ANDROID_KEYSTORE_PASSWORD"
                              : "env:CASTREL_ANDROID_KEY_PASSWORD";
        return {keystore, env("CASTREL_ANDROID_KEY_ALIAS"), "env:CASTREL_ANDROID_KEYSTORE_PASSWORD",
                key};
    }
#if defined(_WIN32)
    const auto home = file(env("USERPROFILE"));
#else
    const auto home = file(env("HOME"));
#endif
    // The same debug key as Android Studio, so either tool can update the other's install.
    const auto debug = home / ".android/debug.keystore";
    if (!fs::exists(debug)) {
        fs::create_directories(debug.parent_path());
        require({tools.keytool, "-genkeypair", "-keystore", text(debug), "-storepass", "android",
                 "-alias", "androiddebugkey", "-keypass", "android", "-keyalg", "RSA", "-keysize",
                 "2048", "-validity", "10000", "-dname", "CN=Android Debug,O=Android,C=US"},
                "creating the debug key");
    }
    return {text(debug), "androiddebugkey", "pass:android", "pass:android"};
}

// The two small protobuf messages of an Android App Bundle, in the format of bundletool.
std::string field(int number, const std::string& value) {
    std::string out(1, char(number << 3 | 2));
    out += char(value.size());
    return out + value;
}
std::string flag(int number, int value) {
    return {char(number << 3), char(value)};
}
std::string bundleConfig() {
    // Libraries stay uncompressed and aligned to pages of 16 KiB in the packages of the store.
    const auto libraries = flag(1, 1) + flag(2, 2);
    return field(1, field(2, "1.18.2")) + field(2, field(2, libraries)) +
           field(3, field(1, "**.pak"));
}
std::string nativeDirectories(const std::vector<std::string>& abis) {
    static const std::map<std::string, int> aliases{
        {"armeabi-v7a", 2}, {"arm64-v8a", 3}, {"x86", 4}, {"x86_64", 5}};
    std::string out;
    for (auto& abi : abis)
        out += field(1, field(1, "lib/" + abi) + field(2, field(1, flag(1, aliases.at(abi)))));
    return out;
}

// Arranges the linked resources and the game as an Android App Bundle and signs it.
void bundle(const Toolchain& tools, const Config& config, const Signing& key, const fs::path& work,
            const fs::path& linked, const fs::path& output) {
    const auto root = work / "bundle", base = root / "base";
    fs::create_directories(base / "manifest");
    fs::create_directories(base / "dex");
    for (auto& item : fs::directory_iterator(linked)) {
        const auto name = item.path().filename();
        fs::rename(item.path(), name == "AndroidManifest.xml" ? base / "manifest" / name
                                                              : base / name);
    }
    fs::rename(work / "assets", base / "assets");
    fs::rename(work / "stored/assets/castrel/game.pak", base / "assets/castrel/game.pak");
    fs::rename(work / "native/lib", base / "lib");
    for (auto& item : fs::directory_iterator(work / "native"))
        fs::rename(item.path(), base / "dex" / item.path().filename());
    write(base / "native.pb", nativeDirectories(config.abis));
    write(root / "BundleConfig.pb", bundleConfig());
    const auto plain = text(work / "plain.aab");
    // The jar tool adds entries for folders, which bundles must not have.
    write(work / "Pack.java", R"(import java.nio.file.*;
import java.util.zip.*;
class Pack {
    public static void main(String[] args) throws Exception {
        Path root = Path.of(args[0]);
        try (var out = new ZipOutputStream(Files.newOutputStream(Path.of(args[1])));
             var files = Files.walk(root)) {
            for (Path file : files.filter(Files::isRegularFile).sorted().toList()) {
                out.putNextEntry(new ZipEntry(root.relativize(file).toString().replace('\\', '/')));
                Files.copy(file, out);
            }
        }
    }
}
)");
    require({tools.java, text(work / "Pack.java"), text(root), plain}, "writing the bundle");
    const auto secret = [](const std::string& value) {
        return value.substr(value.find(':') + 1);
    };
    require({tools.jarsigner, "-keystore", key.keystore, "-storepass:env",
             secret(key.storePassword), "-keypass:env", secret(key.keyPassword), "-signedjar",
             text(output), plain, key.alias},
            "signing");
    if (fs::file_size(output) > 200 * 1024 * 1024)
        std::cerr << "warning: the bundle has " << fs::file_size(output) / (1024 * 1024)
                  << " MiB, and Google Play accepts 200 MB for each device\n";
}

// Compiles the C code of a native game and the sources of its plugins into one library per
// ABI. It links to the finished runtime in libmain.so.
void compileNative(const Toolchain& tools, const Json& project, const Config& config,
                   const fs::path& stage, const fs::path& to) {
    const bool native = project.value("native", false);
    const auto components = project.value("components", Json::object());
    if (!native && components.empty()) return;
    if (tools.clang.empty())
        throw std::runtime_error("--native and plugins need the NDK:\n  sdkmanager \"ndk;" NDK "\"");
    if (!fs::exists(tools.runtime / "include"))
        throw std::runtime_error("this Android runtime is too old for native code");
    static const std::map<std::string, std::pair<std::string, std::string>> targets{
        {"arm64-v8a", {"aarch64-linux-android", "aarch64-android-bionic28"}},
        {"armeabi-v7a", {"armv7a-linux-androideabi", "armv7-android-bionic28"}},
        {"x86_64", {"x86_64-linux-android", "x86_64-android-bionic28"}}};
    const auto optimize = project.value("optimize", "-O2");
    const auto plugins = stage / "plugins", work = stage / "native";
    fs::create_directories(work);
    write(work / "exports.map", "{ global: rook_game_*; local: *; };\n");
    write(work / "plugins.c", "#include \"rook_static_plugins.h\"\n"
                              "void rook_game_plugins(CvContext* ctx);\n"
                              "void rook_game_plugins(CvContext* ctx) { rook_register_plugins(ctx); }\n");
    auto clang = tools.clang;
    clang.replace_filename(std::string("clang") + exe);

    struct Job {
        std::vector<std::string> args;
        std::string step;
    };
    std::vector<Job> jobs;
    std::map<std::string, std::vector<std::string>> objects;
    for (auto& abi : config.abis) {
        const auto& [triple, tuple] = targets.at(abi);
        const auto folder = work / abi;
        fs::create_directories(folder);
        const auto compile = [&](const fs::path& source, const std::string& step,
                                 std::vector<std::string> flags) {
            const auto object = text(folder / (std::to_string(objects[abi].size()) + ".o"));
            const bool c = source.extension() == ".c";
            std::vector<std::string> args{text(c ? clang : tools.clang),
                                          "--target=" + triple + std::to_string(CASTREL_ANDROID_MIN),
                                          "-fPIC", "-fexceptions", "-funwind-tables", "-w",
                                          "-ffp-contract=off", "-fvisibility=hidden"};
            args.insert(args.end(), flags.begin(), flags.end());
            args.insert(args.end(), {"-I", text(tools.runtime / "include"), "-c", text(source),
                                     "-o", object});
            jobs.push_back({args, step});
            objects[abi].push_back(object);
        };
        std::vector<std::string> flags{"-std=c11", optimize, "-DROOK_EMBEDDED"};
        if (!components.empty())
            flags.insert(flags.end(), {"-DROOK_STATIC_PLUGINS", "-I", text(plugins)});
        flags.push_back("-fvisibility=default");
        compile(native ? stage / "game.c" : work / "plugins.c", "compiling the game", flags);
        for (auto& [name, component] : components.items()) {
            const auto supported = component.at("targets").get<std::set<std::string>>();
            if (!supported.contains(tuple))
                throw std::runtime_error("plugin " + name + " does not support " + abi +
                                         ". Choose other 'abis' in rook.json");
            const auto root = plugins / "components" / file(name);
            for (auto& source : component.at("sources")) {
                const auto path = root / file(source.get<std::string>());
                std::vector<std::string> own{path.extension() == ".c" ? "-std=c17" : "-std=c++20",
                                             "-O2", "-DNDEBUG", "-DROOK_PLUGIN_STATIC"};
                for (auto& include : component.at("includes"))
                    own.insert(own.end(), {"-I", text(root / file(include.get<std::string>()))});
                for (auto& define : component.at("defines"))
                    own.push_back("-D" + define.get<std::string>());
                compile(path, "compiling plugin " + name, own);
            }
        }
    }
    std::cerr << "Compiling native code for " << config.abis.size() << " processor types\n";
    std::atomic<size_t> next{0};
    std::vector<std::string> failures(jobs.size());
    {
        std::vector<std::jthread> workers;
        for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency()); ++i)
            workers.emplace_back([&] {
                for (size_t job; (job = next++) < jobs.size();)
                    try {
                        require(jobs[job].args, jobs[job].step);
                    } catch (const std::exception& e) {
                        failures[job] = e.what();
                        next = jobs.size();
                    }
                SDL_CleanupTLS();
            });
    }
    for (auto& failure : failures)
        if (!failure.empty()) throw std::runtime_error(failure);
    for (auto& abi : config.abis) {
        std::vector<std::string> link{
            text(tools.clang), "--target=" + targets.at(abi).first + std::to_string(CASTREL_ANDROID_MIN),
            "-shared", "-static-libstdc++", "-s", "-Wl,-soname,libgame.so", "-Wl,--no-undefined",
            "-Wl,-z,max-page-size=16384", "-Wl,--exclude-libs,ALL",
            "-Wl,--version-script=" + text(work / "exports.map")};
        link.insert(link.end(), objects[abi].begin(), objects[abi].end());
        link.insert(link.end(), {"-L", text(tools.runtime / "lib" / abi), "-lmain", "-lSDL3", "-lm",
                                 "-llog", "-o", text(to / abi / "libgame.so")});
        require(link, "linking the game for " + abi);
    }
}

// Android code of the game, from the android folder of the project.
struct Sources {
    fs::path root;
    std::vector<fs::path> java, jars;
    bool gradle = false, kotlin = false;

    Sources(const Json& project, const Config& config)
        : root(file(project.at("root").get<std::string>()) / "android") {
        gradle = !config.dependencies.empty() || fs::exists(root / "AndroidManifest.xml") ||
                 fs::exists(root / "res");
        for (auto* folder : {"java", "kotlin"})
            for (auto& name : assetNames(root / folder)) {
                const auto path = root / folder / file(name);
                if (path.extension() == ".java") java.push_back(path);
                kotlin |= path.extension() == ".kt";
            }
        for (auto& name : assetNames(root / "libs")) {
            const auto path = root / "libs" / file(name);
            if (path.extension() == ".jar") jars.push_back(path);
            gradle |= path.extension() == ".aar";
        }
        gradle |= kotlin;
    }
    bool empty() const { return java.empty() && jars.empty() && !gradle; }
};

// Compiles Java into the package without Gradle.
void compileJava(const Toolchain& tools, const Config& config, const Sources& sources, bool release,
                 const fs::path& work) {
    const auto classes = work / "classes", dex = work / "dex", mine = work / "classes.jar";
    fs::create_directories(classes);
    fs::create_directories(dex);
    const auto runtime = text(tools.runtime / "classes.jar");
    const auto platform = text(tools.platform / "android.jar");
#if defined(_WIN32)
    const std::string separator = ";";
#else
    const std::string separator = ":";
#endif
    std::vector<std::string> inputs;
    if (!sources.java.empty()) {
        std::string paths = platform + separator + runtime, names;
        for (auto& jar : sources.jars)
            paths += separator + text(jar);
        for (auto& path : sources.java) {
            const auto name = path.generic_u8string();
            names += "\"" + std::string(name.begin(), name.end()) + "\"\n";
        }
        write(work / "sources.txt", names);
        require({tools.javac, "-nowarn", "-Xlint:-options", "-source", "11", "-target", "11",
                 "-encoding", "UTF-8", "-g", "-classpath", paths, "-d", text(classes),
                 "@" + text(work / "sources.txt")},
                "compiling Java");
        require({tools.jar, "--create", "--file", text(mine), "--no-manifest", "-C", text(classes),
                 "."},
                "packing classes");
        inputs.push_back(text(mine));
    }
    if (sources.jars.empty())
        for (auto& [name, type] : config.bridges) {
            auto path = type;
            std::ranges::replace(path, '.', '/');
            if (!fs::exists(classes / file(path + ".class")))
                throw std::runtime_error("the bridge '" + name + "' needs the class " + type +
                                         " in android/java/" + path + ".java");
        }
    for (auto& jar : sources.jars)
        inputs.push_back(text(jar));
    std::vector<std::string> command{tools.java, "-cp", text(tools.buildTools / "lib/d8.jar"),
                                     "com.android.tools.r8.D8", release ? "--release" : "--debug",
                                     "--min-api", std::to_string(CASTREL_ANDROID_MIN), "--lib",
                                     platform, "--classpath", runtime, "--output", text(dex)};
    command.insert(command.end(), inputs.begin(), inputs.end());
    require(command, "converting classes");
    int next = 1;
    for (const auto native = work / "native"; auto& item : assetNames(dex)) {
        while (fs::exists(native / ("classes" + (next == 1 ? "" : std::to_string(next)) + ".dex")))
            ++next;
        fs::rename(dex / file(item), native / ("classes" + std::to_string(next) + ".dex"));
    }
}

// A project with the finished libraries, so it needs neither the NDK nor CMake.
void writeGradle(const Toolchain& tools, const Config& config, const Sources& sources,
                 const fs::path& work, const fs::path& to) {
    const auto main = to / "app/src/main", from = tools.runtime / "gradle";
    fs::create_directories(main);
    fs::create_directories(to / "app/libs");
    fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    fs::rename(to / "app.gradle", to / "app/build.gradle");
    auto sdk = tools.sdk.generic_u8string();
    write(to / "local.properties", "sdk.dir=" + std::string(sdk.begin(), sdk.end()) + "\n");
    // The Gradle plugin takes whole levels, not platforms such as android-37.0.
    int level = 99;
    while (level > CASTREL_ANDROID_TARGET &&
           !fs::exists(tools.sdk / "platforms" / ("android-" + std::to_string(level)) / "android.jar"))
        --level;
    write(to / "app/game.json",
          Json{{"id", config.id},
               {"versionCode", config.versionCode},
               {"versionName", config.versionName},
               {"minSdk", CASTREL_ANDROID_MIN},
               {"targetSdk", CASTREL_ANDROID_TARGET},
               {"compileSdk", level},
               {"buildTools", text(tools.buildTools.filename())},
               {"kotlin", sources.kotlin},
               {"dependencies", config.dependencies}}
                  .dump(2) +
              "\n");
    constexpr auto all = fs::copy_options::recursive;
    fs::copy(work / "AndroidManifest.xml", main / "AndroidManifest.xml");
    fs::copy(work / "res", main / "res", all);
    fs::copy(work / "assets", main / "assets", all);
    fs::copy(work / "stored/assets", main / "assets", all);
    fs::copy(work / "native/lib", main / "jniLibs", all);
    fs::copy_file(tools.runtime / "classes.jar", to / "app/libs/castrel.jar");
    for (auto* folder : {"java", "kotlin"})
        if (fs::is_directory(sources.root / folder))
            fs::copy(sources.root / folder, main / folder, all);
    if (fs::is_directory(sources.root / "libs"))
        fs::copy(sources.root / "libs", to / "app/libs", all);
    // The game's own files come after the ones above, and win where both have a value.
    for (auto* kind : {"debug", "release"}) {
        const auto own = to / "app/src" / kind;
        fs::create_directories(own);
        if (fs::exists(sources.root / "AndroidManifest.xml"))
            fs::copy_file(sources.root / "AndroidManifest.xml", own / "AndroidManifest.xml");
        if (fs::is_directory(sources.root / "res")) fs::copy(sources.root / "res", own / "res", all);
    }
}

void runGradle(const Toolchain& tools, const fs::path& folder, bool store, bool release,
               bool offline, const fs::path& output) {
    const std::string kind = release ? "release" : "debug";
    std::cerr << "Building with Gradle, because the game uses Kotlin, dependencies, resources or "
                 "its own manifest.\n";
    std::vector<std::string> command{tools.java, "-classpath", text(folder / "gradle/wrapper/gradle-wrapper.jar"),
                       "org.gradle.wrapper.GradleWrapperMain", "--project-dir", text(folder),
                       "--no-daemon", "--quiet", "--console=plain", "--warning-mode=none"};
    if (offline) command.push_back("--offline");
    command.push_back(store ? "bundleRelease" : release ? "assembleRelease" : "assembleDebug");
    auto task = start(command, true, true);
    std::string log;
    int code = -1;
    if (task) {
        size_t size = 0;
        if (void* data = SDL_ReadProcess(task.get(), &size, &code)) {
            log.assign(static_cast<char*>(data), size);
            SDL_free(data);
        }
    }
    if (code != 0) throw std::runtime_error("Gradle failed:\n" + log);
    const auto built = folder / "app/build/outputs" / (store ? "bundle" : "apk") / kind /
                       ("app-" + kind + (store ? ".aab" : ".apk"));
    fs::copy_file(built, output, fs::copy_options::overwrite_existing);
}

fs::path package(const Toolchain& tools, const Json& project, const Config& config,
                 const fs::path& stage, const fs::path& exported) {
    const Sources sources(project, config);
    if (!(sources.empty() && config.bridges.empty() && exported.empty()) &&
        !fs::exists(tools.runtime / "classes.jar"))
        throw std::runtime_error("this Android runtime is too old for Java code");
    const bool release = project.at("release").get<bool>();
    const auto name = project.at("name").get<std::string>();
    auto output = file(project.at("output").get<std::string>());
    if (output.empty())
        output = file(project.at("root").get<std::string>()) / "out" / file(name + ".apk");
    const bool store = output.extension() == ".aab";
    if (!store && output.extension() != ".apk")
        throw std::runtime_error("the output must end in .apk or .aab");
    if (store && !release)
        throw std::runtime_error("an .aab file is for Google Play, so it needs --release");
    if (fs::exists(output) && !fs::is_regular_file(output))
        throw std::runtime_error("invalid output: " + text(output));
    const auto key = exported.empty() ? signing(tools, release) : Signing{};

    const auto work = stage / "apk", res = work / "res", assets = work / "assets/castrel";
    fs::create_directories(assets);
    fs::copy(tools.runtime / "res", res, fs::copy_options::recursive);
    fs::create_directories(res / "values");
    write(res / "values/strings.xml", "<resources><string name=\"app_name\">" +
                                          escapeResource(config.label) + "</string></resources>\n");
    if (!config.icon.empty()) {
        for (auto& item : fs::directory_iterator(res))
            if (item.path().filename().string().starts_with("mipmap-"))
                fs::remove(item.path() / "ic_launcher.png");
        fs::create_directories(res / "mipmap-xxxhdpi");
        fs::copy_file(config.icon, res / "mipmap-xxxhdpi/ic_launcher.png");
        if (!config.iconBackground.empty()) {
            // The launcher cuts its own shape, so the picture keeps clear of the edge.
            fs::create_directories(res / "mipmap-anydpi-v26");
            fs::copy_file(config.icon, res / "mipmap-xxxhdpi/ic_launcher_picture.png");
            write(res / "values/icon.xml", "<resources><color name=\"ic_launcher_background\">" +
                                               config.iconBackground + "</color></resources>\n");
            write(res / "mipmap-anydpi-v26/ic_launcher.xml",
                  "<adaptive-icon xmlns:android=\"http://schemas.android.com/apk/res/android\">\n"
                  "<background android:drawable=\"@color/ic_launcher_background\" />\n"
                  "<foreground><inset android:drawable=\"@mipmap/ic_launcher_picture\" "
                  "android:inset=\"18%\" /></foreground>\n</adaptive-icon>\n");
        }
    }
    auto manifest = read(tools.runtime / "AndroidManifest.xml");
    const bool gradle = sources.gradle || !exported.empty();
    if (config.compiler && (gradle || store))
        throw std::runtime_error("a package with the compiler is an .apk without Gradle");
    // Android starts programs only from files on the disk.
    if (config.compiler) replace(manifest, "<application", "<application android:extractNativeLibs=\"true\"");
    // Android 10 hides shared files from programs without this. Later versions ignore it.
    for (auto& item : config.permissions)
        if (item == "android.permission.WRITE_EXTERNAL_STORAGE")
            replace(manifest, "<application", "<application android:requestLegacyExternalStorage=\"true\"");
    // Gradle takes the name from its own settings.
    if (!gradle) replace(manifest, "<manifest ", "<manifest package=\"" + config.id + "\" ");
    replace(manifest, "org.libsdl.app.SDLActivity", config.activity());
    std::string permissions;
    for (auto& item : config.permissions)
        permissions += "<uses-permission android:name=\"" + item + "\" />\n    ";
    replace(manifest, "<application", permissions + "<application");
    replace(manifest, "\"sensorLandscape\"",
            config.orientation == "portrait" ? "\"sensorPortrait\""
            : config.orientation == "any"    ? "\"fullSensor\""
                                             : "\"sensorLandscape\"");
    std::string meta;
    for (auto& [name, value] : config.meta)
        meta += "<meta-data android:name=\"" + name + "\" android:value=\"" +
                escapeResource(value) + "\" />\n    ";
    for (auto& [name, type] : config.bridges)
        meta += "<meta-data android:name=\"org.castrel.bridge." + name + "\" android:value=\"" +
                type + "\" />\n    ";
    replace(manifest, "</application>", meta + "</application>");
    write(work / "AndroidManifest.xml", manifest);
    write(assets / "orientation.txt", config.orientation);
    if (project.value("watch", false)) write(assets / "watch.txt", "");
    // Allows the debug panel. An exported project also builds releases, so it goes without.
    if (!release && exported.empty()) write(assets / "debug.txt", "");
    if (project.contains("tests")) {
        std::string tests;
        for (auto& test : project.at("tests"))
            tests += std::to_string(test.at("function").get<int>()) + "\n";
        write(assets / "tests.txt", tests);
    }
    if (!project.value("native", false)) fs::copy_file(stage / "game.rbc", assets / "game.rbc");
    // Android reads the pack inside the package, so it stays uncompressed.
    Pack pack;
    pack.addAssets(file(project.at("assets").get<std::string>()));
    if (release) pack.prepare(project, castrel::BlockFamily::Phone);
    const auto packed = work / "stored/assets/castrel";
    fs::create_directories(packed);
    pack.save(packed / "game.pak");
    if (release) pack.report();
    if (config.compiler) {
        Pack compiler;
        compiler.addAssets(tools.runtime / "rook");
        compiler.save(packed / "rook.pak");
    }
    if (fs::is_directory(tools.runtime / "licenses"))
        fs::copy(tools.runtime / "licenses", work / "assets/licenses");
    for (auto& abi : config.abis) {
        fs::create_directories(work / "native/lib");
        fs::copy(tools.runtime / "lib" / abi, work / "native/lib" / abi);
        if (config.compiler)
            fs::copy(tools.runtime / "tools" / abi, work / "native/lib" / abi, fs::copy_options::recursive);
    }
    compileNative(tools, project, config, stage, work / "native/lib");
    for (auto& item : fs::directory_iterator(tools.runtime))
        if (item.path().extension() == ".dex")
            fs::copy_file(item.path(), work / "native" / item.path().filename());

    if (!exported.empty()) {
        writeGradle(tools, config, sources, work, exported);
        return exported;
    }
    fs::create_directories(fs::absolute(output).parent_path());
    // Replace the previous package only once the new one is complete.
    auto partial = output;
    partial += ".partial";
    if (gradle) {
        writeGradle(tools, config, sources, work, stage / "gradle");
        runGradle(tools, stage / "gradle", store, release, project.value("offline", false), partial);
        fs::rename(partial, output);
        return output;
    }
    if (!sources.empty() || !config.bridges.empty())
        compileJava(tools, config, sources, release, work);

    const auto base = text(work / (store ? "linked" : "base.apk")), aligned = text(work / "aligned.apk");
    require({tools.tool("aapt2"), "compile", "--dir", text(res), "-o", text(work / "res.zip")},
            "compiling resources");
    std::vector<std::string> link{tools.tool("aapt2"), "link", "-o", base, "-I",
                                  text(tools.platform / "android.jar"), "--manifest",
                                  text(work / "AndroidManifest.xml"), "--min-sdk-version",
                                  std::to_string(CASTREL_ANDROID_MIN), "--target-sdk-version",
                                  std::to_string(CASTREL_ANDROID_TARGET), "--version-code",
                                  std::to_string(config.versionCode), "--version-name",
                                  config.versionName, "--auto-add-overlay"};
    if (!release) link.push_back("--debug-mode");
    if (store) {
        fs::create_directories(base);
        link.insert(link.end(), {"--proto-format", "--output-to-dir"});
    }
    link.push_back(text(work / "res.zip"));
    require(link, "linking resources");
    if (store) {
        bundle(tools, config, key, work, file(base), partial);
        fs::rename(partial, output);
        return output;
    }
    // Android maps libraries straight from the package, so they stay uncompressed.
    require({tools.jar, "--update", "--file", base, "--no-manifest", "--no-compress", "-C",
             text(work / "native"), "."},
            "adding the runtime");
    require({tools.jar, "--update", "--file", base, "--no-manifest", "--no-compress", "-C",
             text(work / "stored"), "assets"},
            "adding the assets");
    require({tools.jar, "--update", "--file", base, "--no-manifest", "-C", text(work), "assets"},
            "adding the game");
    require({tools.tool("zipalign"), "-P", "16", "-f", "4", base, aligned}, "aligning");
    const auto signedApk = work / "signed.apk";
    require({tools.java, "-jar", text(tools.buildTools / "lib/apksigner.jar"), "sign", "--ks",
             key.keystore, "--ks-key-alias", key.alias, "--ks-pass", key.storePassword, "--key-pass",
             key.keyPassword, "--v4-signing-enabled", "false", "--out", text(signedApk), aligned},
            "signing");
    fs::copy_file(signedApk, partial, fs::copy_options::overwrite_existing);
    fs::rename(partial, output);
    return output;
}

std::string trim(std::string value) {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())))
        value.pop_back();
    return value;
}

struct Device {
    std::vector<std::string> adb;
    Result shell(const std::vector<std::string>& args) const {
        auto command = adb;
        command.push_back("shell");
        command.insert(command.end(), args.begin(), args.end());
        return query(command);
    }
};
Device connect(const Toolchain& tools, const std::string& wanted) {
    std::vector<std::string> ready;
    std::string blocked;
    std::istringstream lines(query({tools.adb, "devices"}).output);
    for (std::string line; std::getline(lines, line);) {
        const auto tab = line.find('\t');
        if (tab == std::string::npos) continue;
        const auto serial = line.substr(0, tab), state = trim(line.substr(tab + 1));
        if (state == "device") ready.push_back(serial);
        else blocked += "\n  " + serial + ": " + state;
    }
    auto serial = wanted.empty() ? env("ANDROID_SERIAL") : wanted;
    if (serial.empty()) {
        if (ready.empty())
            throw std::runtime_error(
                "no Android device is ready. Turn on USB debugging in the developer options, "
                "connect the phone and accept the prompt on its screen." +
                (blocked.empty() ? "" : "\nNot ready:" + blocked));
        if (ready.size() > 1) {
            std::string names;
            for (auto& name : ready)
                names += "\n  " + name;
            throw std::runtime_error("choose a device with `-- --device SERIAL`:" + names);
        }
        serial = ready[0];
    } else if (std::ranges::find(ready, serial) == ready.end())
        throw std::runtime_error("device " + serial + " is not ready" +
                                 (blocked.empty() ? "" : ":" + blocked));
    return {{tools.adb, "-s", serial}};
}

std::string pid(const Device& device, const std::string& id) {
    return trim(device.shell({"pidof", id}).output);
}
// A busy device can miss a process that runs, so only several empty answers count as closed.
bool running(const Device& device, const std::string& id, const std::string& process) {
    for (int i = 0; i < 5; ++i) {
        if (i) std::this_thread::sleep_for(std::chrono::milliseconds(300));
        const auto now = pid(device, id);
        if (!now.empty()) return process.empty() || now == process;
    }
    return false;
}
std::string quote(const std::string& value) {
    std::string out = "'";
    for (char c : value)
        out += c == '\'' ? "'\\''" : std::string(1, c);
    return out + "'";
}

// Sends changed code and assets to the running game for `rook run --watch`.
class Changes {
    using Stamp = std::pair<fs::file_time_type, uintmax_t>;
    fs::path stage, assets;
    std::map<std::string, Stamp> stamps;
    std::map<std::string, std::string> shaders;
    fs::path sending() const { return stage / "sending"; }

    static std::optional<Stamp> stamp(const fs::path& path) {
        std::error_code error;
        const auto time = fs::last_write_time(path, error);
        if (error) return std::nullopt;
        const auto size = fs::file_size(path, error);
        if (error) return std::nullopt;
        return Stamp{time, size};
    }
    void send(const Device& device, const std::string& id, const std::string& name) const {
        // Only the app may write its files, and the shell may act as a debuggable app.
        const std::string staged = "/data/local/tmp/" + id + ".update";
        auto push = device.adb;
        push.insert(push.end(), {"push", text(sending()), staged});
        auto result = query(push);
        const auto target = "files/castrel-app/" + name;
        // Renaming keeps the game from reading half a file.
        const std::string install = "mkdir -p \"$(dirname \"$2\")\" && cp \"$1\" \"$2.partial\" && "
                                    "mv \"$2.partial\" \"$2\"";
        if (result.code == 0)
            result = device.shell({"chmod 644 " + quote(staged) + " && run-as " + id + " sh -c " +
                                   quote(install) + " sh " + quote(staged) + " " + quote(target)});
        if (result.code != 0)
            throw std::runtime_error("cannot send " + name + ": " + trim(result.output));
    }

  public:
    Changes(const fs::path& stage, const Json& project)
        : stage(stage), assets(file(project.at("assets").get<std::string>())) {
        for (auto& name : assetNames(assets))
            if (const auto current = stamp(assets / file(name))) stamps[name] = *current;
    }
    void clear(const Device& device, const std::string& id) const {
        device.shell({"run-as", id, "rm", "-f", "files/castrel-app/update.rbc"});
    }
    void poll(const Device& device, const std::string& id) {
        std::error_code error;
        // Rook replaces the file whenever the sources compile.
        fs::rename(stage / "update.rbc", sending(), error);
        if (!error) {
            send(device, id, "update.rbc");
            std::cout << "Sent the changed code" << std::endl;
        }
        std::vector<std::string> changed;
        bool shading = false;
        const auto names = assetNames(assets);
        for (auto& name : names) {
            const auto current = stamp(assets / file(name));
            const auto old = stamps.find(name);
            if (!current || (old != stamps.end() && old->second == *current)) continue;
            stamps[name] = *current;
            if (isShader(file(name))) shading = true;
            else changed.push_back(name);
        }
        for (auto& name : changed) {
            fs::copy_file(assets / file(name), sending(), fs::copy_options::overwrite_existing);
            send(device, id, "assets/" + name);
            std::cout << "Sent " << name << std::endl;
        }
        // A changed module changes every shader that imports it.
        if (!shading) return;
        for (auto& name : names) {
            if (!isShader(file(name))) continue;
            auto artifact = shaderArtifact(assets / file(name), "assets/" + name);
            auto& last = shaders[name];
            if (last == artifact) continue;
            write(sending(), artifact);
            send(device, id, "assets/" + name);
            last = std::move(artifact);
            std::cout << "Sent " << name << std::endl;
        }
    }
};

void install(const Device& device, const Config& config, const fs::path& apk) {
    auto install = device.adb;
    install.insert(install.end(), {"install", "-r", text(apk)});
    std::cout << "Installing " << config.id << std::endl;
    const auto installed = query(install);
    if (installed.code != 0) {
        const bool other = installed.output.find("UPDATE_INCOMPATIBLE") != std::string::npos;
        throw std::runtime_error("install failed: " + trim(installed.output) +
                                 (other ? "\nThe installed game has another signature. Uninstalling "
                                          "it also removes its saves:\n  adb -s " +
                                              device.adb.back() + " uninstall " + config.id
                                        : ""));
    }
}
void start(const Device& device, const Config& config) {
    const auto started =
        device.shell({"am", "start", "-n", config.id + "/" + config.activity()});
    if (started.code != 0 || started.output.find("Error") != std::string::npos)
        throw std::runtime_error("cannot start the game: " + trim(started.output));
}

// Starts the game once for every test, so that each has the device for itself.
int test(const Device& device, const Config& config, const fs::path& apk, const Json& tests) {
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;
    install(device, config, apk);
    const std::string result = "files/castrel-app/test.txt";
    int passed = 0, failed = 0;
    for (size_t i = 0; i < tests.size(); ++i) {
        const auto name = tests[i].at("name").get<std::string>();
        device.shell({"am", "force-stop", config.id});
        device.shell({"run-as", config.id, "rm", "-f", result});
        device.shell({"setprop", "debug.castrel.test", std::to_string(i)});
        start(device, config);
        std::string outcome;
        bool seen = false, gone = false;
        const auto end = Clock::now() + 60s;
        while (Clock::now() < end) {
            std::this_thread::sleep_for(100ms);
            const bool alive = seen ? running(device, config.id, "")
                                    : !pid(device, config.id).empty();
            const auto file = device.shell({"run-as", config.id, "cat", result});
            if (file.code == 0 && file.output.starts_with("done")) {
                outcome = trim(file.output);
                break;
            }
            if ((gone = seen && !alive)) break;
            seen |= alive;
        }
        if (outcome == "done") {
            ++passed;
            std::cout << "PASS " << name << std::endl;
            continue;
        }
        ++failed;
        std::cerr << "FAIL " << name << "\n"
                  << (!outcome.empty() ? outcome.substr(outcome.find('\n') + 1)
                      : gone           ? "the game closed without a result, see `adb logcat`"
                                       : "no result after a minute")
                  << std::endl;
    }
    device.shell({"am", "force-stop", config.id});
    device.shell({"setprop", "debug.castrel.test", "''"});
    std::cout << passed << " passed, " << failed << " failed" << std::endl;
    return failed ? 1 : 0;
}

int launch(const Device& device, const Config& config, const fs::path& apk, bool logs,
           Changes* changes) {
    using namespace std::chrono_literals;
    install(device, config, apk);
    device.shell({"am", "force-stop", config.id});
    if (changes) changes->clear(device, config.id);
    start(device, config);
    std::string process;
    for (int i = 0; i < 25 && process.empty(); ++i) {
        std::this_thread::sleep_for(200ms);
        process = pid(device, config.id);
    }
    if (process.empty()) {
        // Other apps' errors stay out of this terminal.
        std::istringstream lines(device.shell({"logcat", "-d", "-t", "500", "*:E"}).output);
        for (std::string line; std::getline(lines, line);)
            if (line.find(config.id) != std::string::npos ||
                line.find("Castrel") != std::string::npos)
                std::cerr << line << "\n";
        throw std::runtime_error("the game stopped right after starting");
    }
    if (!logs && !changes) return 0;
    std::cout << (changes ? "Watching for changes." : "Showing the game's log.")
              << " Press Ctrl+C to stop watching." << std::endl;
    auto command = device.adb;
    command.insert(command.end(), {"logcat", "--pid=" + process, "-v", "tag", "Castrel:V",
                                   "SDL/APP:V", "SDL:W", "AndroidRuntime:E", "libc:F", "*:S"});
    Process log(nullptr, SDL_DestroyProcess);
    if (logs && !(log = start(command, false)))
        throw std::runtime_error("cannot read the device log");
    while (running(device, config.id, process)) {
        const auto end = std::chrono::steady_clock::now() + 1s;
        while (std::chrono::steady_clock::now() < end) {
            std::this_thread::sleep_for(200ms);
            try {
                if (changes) changes->poll(device, config.id);
            } catch (const std::exception& e) {
                std::cerr << "android: " << e.what() << std::endl;
            }
        }
    }
    std::this_thread::sleep_for(500ms);
    if (log) {
        SDL_KillProcess(log.get(), true);
        SDL_WaitProcess(log.get(), true, nullptr);
    }
    std::cout << "The game was closed." << std::endl;
    return 0;
}

int doctor() {
    const Toolchain tools;
    bool ok = true;
    for (auto& check : tools.checks) {
        std::cout << (check.ok ? "ok       " : check.optional ? "optional " : "MISSING  ") << check.name << ": "
                  << (check.ok ? check.detail : check.hint) << "\n";
        ok &= check.ok || check.optional;
    }
    if (ok) std::cout << "Ready to build and run Android games.\n";
    else if (const auto command = tools.install(); !command.empty())
        std::cout << "\nInstall the missing packages with:\n  " << command << "\n";
    return ok ? 0 : 1;
}

int run(const std::vector<std::string>& args) {
    if (args.size() == 1 && args[0] == "doctor") return doctor();
    if (args.size() < 2 || (args[0] != "build" && args[0] != "run"))
        throw std::runtime_error("use `rook build --target android`, `rook run --target android` "
                                 "or `rook doctor android`");
    const bool running = args[0] == "run";
    std::string serial;
    bool logs = true;
    fs::path exported;
    for (size_t i = 2; i < args.size(); ++i) {
        if (running && args[i] == "--device" && i + 1 < args.size()) serial = args[++i];
        else if (running && args[i] == "--no-logs") logs = false;
        else if (!running && args[i] == "--project" && i + 1 < args.size())
            exported = fs::absolute(file(args[++i]));
        else throw std::runtime_error("unexpected Android option: " + args[i]);
    }
    const auto stage = file(args[1]);
    auto project = Json::parse(read(stage / "project.json"));
    if (project.at("format") != 1) throw std::runtime_error("unsupported Rook version for this SDK");
    if (!project.at("plugins").empty() && project.value("components", Json::object()).empty())
        throw std::runtime_error("this game uses native plugins (" +
                                 project.at("plugins")[0].get<std::string>() +
                                 "). Add --trust-plugins to compile and run their code.");
    if (!exported.empty() && fs::exists(exported) && !fs::is_empty(exported))
        throw std::runtime_error("the folder for --project is not empty: " + text(exported));
    const Toolchain tools;
    tools.need(running);
    auto config = configure(project, tools.runtime);
    std::optional<Device> device;
    if (running) {
        device = connect(tools, serial);
        std::istringstream supported(device->shell({"getprop", "ro.product.cpu.abilist"}).output);
        std::string chosen;
        for (std::string abi; chosen.empty() && std::getline(supported, abi, ',');)
            if (std::ranges::find(config.abis, trim(abi)) != config.abis.end()) chosen = trim(abi);
        if (chosen.empty()) throw std::runtime_error("the game has no libraries for this device");
        config.abis = {chosen};
        // A package for one device must not replace the one from `rook build`.
        project["output"] = text(stage / "run.apk");
    }
    std::optional<Changes> changes;
    if (project.value("watch", false)) {
        if (project.at("release").get<bool>())
            throw std::runtime_error("--watch needs a debug build, so leave out --release");
        changes.emplace(stage, project);
    }
    const auto apk = package(tools, project, config, stage, exported);
    if (project.contains("tests")) return test(*device, config, apk, project.at("tests"));
    if (!running) std::cout << text(apk) << std::endl;
    return running ? launch(*device, config, apk, logs, changes ? &*changes : nullptr) : 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        return run({argv + 1, argv + argc});
    } catch (const std::exception& e) {
        std::cerr << "android: " << e.what() << "\n";
        return 1;
    }
}
