#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#ifdef __ANDROID__
#include <jni.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// SDL has no browser clipboard, so its own copy stays inside the page.
EM_JS(void, castrelWebCopy, (const char* text), {
    navigator.clipboard?.writeText(UTF8ToString(text)).catch(() => {});
});
EM_ASYNC_JS(char*, castrelWebPaste, (), {
    try {
        return stringToNewUTF8(await navigator.clipboard.readText());
    } catch {
        return 0;
    }
});
EM_JS(int, castrelWebVibrate, (int millis), {
    return navigator.vibrate?.(millis) ? 1 : 0;
});
#endif

namespace rook {
// Clipboard and vibration motor of the machine running the game. A simulated
// device keeps text to itself, so replays and tests never see the user's data.
class HostDevice {
    using Text = std::unique_ptr<char, decltype(&SDL_free)>;
    bool simulated;
    std::string copied;
#ifdef __ANDROID__
    SDL_Haptic* motor = nullptr;
    bool opened = false;

    // SDL's Java side throws into native code when the permission is missing.
    static bool mayVibrate() {
        auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        if (!env || env->PushLocalFrame(8) != 0) return false;
        bool granted = false;
        if (auto activity = static_cast<jobject>(SDL_GetAndroidActivity())) {
            auto check = env->GetMethodID(env->GetObjectClass(activity), "checkSelfPermission",
                                          "(Ljava/lang/String;)I");
            granted = env->CallIntMethod(activity, check,
                                         env->NewStringUTF("android.permission.VIBRATE")) == 0;
        }
        env->PopLocalFrame(nullptr);
        return granted;
    }
    void open() {
        if (opened) return;
        opened = true;
        if (!mayVibrate()) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Castrel: vibrate() needs the VIBRATE permission in rook.json");
            return;
        }
        if (!SDL_InitSubSystem(SDL_INIT_HAPTIC)) return;
        int count = 0;
        std::unique_ptr<SDL_HapticID, decltype(&SDL_free)> ids(SDL_GetHaptics(&count), SDL_free);
        // Gamepads are listed too. This is SDL's name for the phone's own motor.
        for (int i = 0; ids && i < count && !motor; ++i) {
            const char* name = SDL_GetHapticNameForID(ids.get()[i]);
            if (name && std::string_view(name) == "VIBRATOR_SERVICE")
                motor = SDL_OpenHaptic(ids.get()[i]);
        }
        if (motor && !SDL_InitHapticRumble(motor)) {
            SDL_CloseHaptic(motor);
            motor = nullptr;
        }
        if (!motor) SDL_QuitSubSystem(SDL_INIT_HAPTIC);
    }
#endif

  public:
    explicit HostDevice(bool simulated) : simulated(simulated) {}
    HostDevice(const HostDevice&) = delete;
    HostDevice& operator=(const HostDevice&) = delete;
    ~HostDevice() {
#ifdef __ANDROID__
        if (motor) {
            SDL_CloseHaptic(motor);
            SDL_QuitSubSystem(SDL_INIT_HAPTIC);
        }
#endif
    }
    bool copy(const char* text) {
        if (!simulated && !SDL_SetClipboardText(text)) return false;
        copied = text;
#ifdef __EMSCRIPTEN__
        if (!simulated) castrelWebCopy(text);
#endif
        return true;
    }
    std::string paste() {
        if (simulated) return copied;
#ifdef __EMSCRIPTEN__
        Text text(castrelWebPaste(), SDL_free);
        return text ? text.get() : copied;
#else
        Text text(SDL_GetClipboardText(), SDL_free);
        return text ? text.get() : "";
#endif
    }
    static const char* platform() {
#if defined(__ANDROID__)
        return "android";
#elif defined(__EMSCRIPTEN__)
        return "web";
#elif defined(_WIN32) || defined(__CYGWIN__)
        return "windows";
#elif defined(__APPLE__)
        return "macos";
#else
        return "linux";
#endif
    }
    bool mobile() const {
#if defined(__ANDROID__)
        return !SDL_IsTV();
#elif defined(__EMSCRIPTEN__)
        return !simulated && EM_ASM_INT({ return matchMedia("(pointer: coarse)").matches; });
#else
        return false;
#endif
    }
    // Empty after the last one. Simulated players speak English.
    std::string language(int64_t index) const {
        if (simulated) return index == 0 ? "en" : "";
        int count = 0;
        std::unique_ptr<SDL_Locale*, decltype(&SDL_free)> list(SDL_GetPreferredLocales(&count),
                                                               SDL_free);
        if (!list || index < 0 || index >= count) return index == 0 ? "en" : "";
        const auto& locale = *list.get()[index];
        const std::string language = locale.language;
        return locale.country && *locale.country ? language + "-" + locale.country : language;
    }
    bool open(const std::string& url) const {
        if (!url.starts_with("https://") && !url.starts_with("http://"))
            throw std::runtime_error("openUrl accepts http and https addresses");
        if (std::any_of(url.begin(), url.end(),
                        [](unsigned char c) { return c <= ' ' || c == '"' || c == 127; }))
            throw std::runtime_error("openUrl got an address with spaces or quotes");
        return !simulated && SDL_OpenURL(url.c_str());
    }
    bool vibrate(double seconds, double strength) {
        if (simulated) return false;
        const bool stop = seconds <= 0 || strength <= 0;
        [[maybe_unused]] const int millis =
            stop ? 0 : std::max(1, int(std::min(seconds, 10.) * 1000));
#if defined(__ANDROID__)
        open();
        if (!motor) return false;
        return stop ? SDL_StopHapticRumble(motor)
                    : SDL_PlayHapticRumble(motor, float(std::min(strength, 1.)), Uint32(millis));
#elif defined(__EMSCRIPTEN__)
        return castrelWebVibrate(millis);
#else
        return false;
#endif
    }
};
} // namespace rook
