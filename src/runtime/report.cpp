#include "report.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#ifdef __ANDROID__
#include <jni.h>
#include <sys/system_properties.h>
#endif

namespace rook::report {
namespace {
[[maybe_unused]] std::string field(const char* file, const std::string& key) {
    std::ifstream input(file);
    for (std::string line; std::getline(input, line);) {
        if (!line.starts_with(key)) continue;
        auto value = line.substr(key.size());
        value.erase(0, value.find_first_not_of(" \t:=\""));
        while (!value.empty() && (value.back() == '"' || value.back() == ' '))
            value.pop_back();
        return value;
    }
    return {};
}
#ifdef __ANDROID__
std::string property(const char* name) {
    char value[PROP_VALUE_MAX]{};
    __system_property_get(name, value);
    return value;
}
#endif
std::set<std::string> cards() {
    std::set<std::string> found;
#if defined(__linux__) && !defined(__ANDROID__)
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator("/sys/class/drm", error)) {
        const auto name = entry.path().filename().string();
        if (!name.starts_with("card") || name.find('-') != name.npos) continue;
        std::string vendor;
        std::ifstream(entry.path() / "device/vendor") >> vendor;
        if (vendor == "0x8086") found.insert("Intel");
        if (vendor == "0x1002") found.insert("AMD");
        if (vendor == "0x10de") found.insert("NVIDIA");
    }
#endif
    return found;
}
} // namespace

std::vector<std::pair<std::string, std::string>> system() {
    std::vector<std::pair<std::string, std::string>> all;
#if defined(__ANDROID__)
    all.emplace_back("system", "Android " + property("ro.build.version.release") + " (API " +
                                   property("ro.build.version.sdk") + ")");
    all.emplace_back("model",
                     property("ro.product.manufacturer") + " " + property("ro.product.model"));
    auto chip = property("ro.soc.model");
    if (chip.empty()) chip = property("ro.board.platform");
    if (chip.empty()) chip = property("ro.hardware");
    all.emplace_back("chip", chip + ", " + property("ro.product.cpu.abi"));
#elif defined(__linux__)
    const auto name = field("/etc/os-release", "PRETTY_NAME");
    all.emplace_back("system", name.empty() ? "Linux" : name);
    if (const char* desktop = SDL_getenv("XDG_CURRENT_DESKTOP"))
        all.emplace_back("desktop", desktop);
    if (const auto chip = field("/proc/cpuinfo", "model name"); !chip.empty())
        all.emplace_back("processor", chip);
#else
    all.emplace_back("system", SDL_GetPlatform());
#endif
    all.emplace_back("cores", std::to_string(SDL_GetNumLogicalCPUCores()));
    all.emplace_back("RAM", std::to_string(SDL_GetSystemRAM()) + " MB");
    if (const auto list = cards(); !list.empty()) {
        std::string text;
        for (const auto& card : list)
            text += (text.empty() ? "" : ", ") + card;
        all.emplace_back("graphics cards", text);
    }
    return all;
}
std::vector<std::string> warnings(const std::string& driver) {
    std::vector<std::string> all;
    if (driver.empty()) all.push_back("no OpenGL, so the CPU draws everything");
    for (const char* name : {"llvmpipe", "softpipe", "SwiftShader"})
        if (driver.find(name) != driver.npos)
            all.push_back(std::string("this OpenGL driver draws on the CPU: ") + name);
    const auto list = cards();
    const bool intel = driver.find("Intel") != driver.npos;
    const bool amd = driver.find("AMD") != driver.npos || driver.find("Radeon") != driver.npos;
    if ((list.contains("NVIDIA") && (intel || amd)) || (list.contains("AMD") && intel))
        all.push_back(
            "the game uses the graphics card that saves power, and this computer has a faster one");
    return all;
}

bool share([[maybe_unused]] const std::string& name, [[maybe_unused]] const std::string& data,
           [[maybe_unused]] const std::string& text) {
#ifdef __ANDROID__
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if (!env || env->PushLocalFrame(16) != 0) return false;
    bool done = false;
    if (auto activity = static_cast<jobject>(SDL_GetAndroidActivity())) {
        auto loader = env->CallObjectMethod(
            activity, env->GetMethodID(env->GetObjectClass(activity), "getClassLoader",
                                       "()Ljava/lang/ClassLoader;"));
        auto type = static_cast<jclass>(env->CallObjectMethod(
            loader,
            env->GetMethodID(env->FindClass("java/lang/ClassLoader"), "loadClass",
                             "(Ljava/lang/String;)Ljava/lang/Class;"),
            env->NewStringUTF("org.castrel.CastrelReport")));
        if (!env->ExceptionCheck() && type) {
            const auto pack = [&](const std::string& value) {
                auto array = env->NewByteArray(jsize(value.size()));
                if (array)
                    env->SetByteArrayRegion(array, 0, jsize(value.size()),
                                            reinterpret_cast<const jbyte*>(value.data()));
                return array;
            };
            auto way = env->GetStaticMethodID(type, "share", "(Landroid/app/Activity;[B[B[B)Z");
            if (way)
                done = env->CallStaticBooleanMethod(type, way, activity, pack(name), pack(data),
                                                    pack(text));
        }
    }
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        done = false;
    }
    env->PopLocalFrame(nullptr);
    return done;
#else
    return false;
#endif
}
} // namespace rook::report
