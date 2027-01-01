#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <jni.h>
#include <cstdint>
#include <climits>
#include <cstdlib>
#include <dlfcn.h>
#include <string>
#include <string_view>
#include <vector>

extern "C" jint JNI_OnLoad(JavaVM* vm, void*);

namespace {
// SDL asks Java for many things, and a program that an app starts has no Java. Here every question
// gets the answer 0, which SDL reads as missing.
int64_t nothing(...) { return 0; }
template <size_t count> struct Table {
    void* entries[count];
    Table() {
        for (auto& entry : entries)
            entry = reinterpret_cast<void*>(nothing);
    }
};
Table<sizeof(JNINativeInterface) / sizeof(void*)> functions;
Table<sizeof(JNIInvokeInterface) / sizeof(void*)> machine;
JNIEnv environment;
JavaVM java;
jint attach(JavaVM*, JNIEnv** to, void*) {
    *to = &environment;
    return JNI_OK;
}
jint ask(JavaVM* vm, void** to, jint) { return attach(vm, reinterpret_cast<JNIEnv**>(to), nullptr); }
// SDL hands its functions over for the classes of the app, which would call these first.
std::vector<void (*)(JNIEnv*, jclass)> setups;
jclass find(JNIEnv*, const char*) { return reinterpret_cast<jclass>(&environment); }
jint take(JNIEnv*, jclass, const JNINativeMethod* methods, jint count) {
    for (jint i = 0; i < count; ++i)
        if (std::string_view(methods[i].name) == "nativeSetupJNI")
            setups.push_back(reinterpret_cast<void (*)(JNIEnv*, jclass)>(methods[i].fnPtr));
    return JNI_OK;
}

// Comes after the tables above, and before main().
const int started = [] {
    auto* answers = reinterpret_cast<JNINativeInterface*>(&functions);
    answers->FindClass = find;
    answers->RegisterNatives = take;
    environment.functions = answers;
    auto* own = reinterpret_cast<JNIInvokeInterface*>(&machine);
    own->AttachCurrentThread = attach;
    own->AttachCurrentThreadAsDaemon = attach;
    own->GetEnv = ask;
    java.functions = own;
    JNI_OnLoad(&java, nullptr);
    for (const auto setup : setups)
        setup(&environment, nullptr);
    SDL_SetMainReady();
    setenv("SDL_VIDEO_DRIVER", "offscreen", 1);
    // By its path, because the system would not look beside this program.
    Dl_info here{};
    dladdr(reinterpret_cast<const void*>(&ask), &here);
    char file[PATH_MAX]{};
    const std::string_view program = here.dli_fname && realpath(here.dli_fname, file) ? file : "";
    setenv("SDL_EGL_LIBRARY", (std::string(program.substr(0, program.rfind('/') + 1)) + "libcastrel_egl.so").c_str(), 1);
    // The newer driver learns the speakers from Java.
    setenv("SDL_AUDIO_DRIVER", "openslES", 1);
    return 0;
}();
} // namespace
