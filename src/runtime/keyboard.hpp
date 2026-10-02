#pragma once
#ifdef __ANDROID__
#include <SDL3/SDL.h>
#include <jni.h>

namespace rook {
// The on-screen keyboard, see CastrelKeyboard.java.
class ScreenKeyboard {
    jclass type = nullptr;
    jmethodID heightOf = nullptr, panOf = nullptr;

    template <typename Run> void with(Run run) {
        auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        if (!env || env->PushLocalFrame(16) != 0) return;
        if (auto activity = static_cast<jobject>(SDL_GetAndroidActivity())) {
            if (!type) {
                // Threads of native code cannot find the classes of the app by themselves.
                auto loader = env->CallObjectMethod(
                    env->GetObjectClass(activity),
                    env->GetMethodID(env->FindClass("java/lang/Class"), "getClassLoader",
                                     "()Ljava/lang/ClassLoader;"));
                auto found = static_cast<jclass>(env->CallObjectMethod(
                    loader,
                    env->GetMethodID(env->FindClass("java/lang/ClassLoader"), "loadClass",
                                     "(Ljava/lang/String;)Ljava/lang/Class;"),
                    env->NewStringUTF("org.castrel.CastrelKeyboard")));
                if (!env->ExceptionCheck() && found) {
                    heightOf = env->GetStaticMethodID(found, "height", "(Landroid/app/Activity;)I");
                    panOf = env->GetStaticMethodID(found, "pan", "(Landroid/app/Activity;Z)V");
                    if (!env->ExceptionCheck()) type = static_cast<jclass>(env->NewGlobalRef(found));
                }
            }
            if (type) run(env, activity);
        }
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
        env->PopLocalFrame(nullptr);
    }

  public:
    ScreenKeyboard() = default;
    ScreenKeyboard(const ScreenKeyboard&) = delete;
    ScreenKeyboard& operator=(const ScreenKeyboard&) = delete;
    ~ScreenKeyboard() {
        if (!type) return;
        if (auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv())) env->DeleteGlobalRef(type);
    }
    // In pixels from the lower edge of the window.
    int height() {
        int result = 0;
        with([&](JNIEnv* env, jobject activity) {
            result = env->CallStaticIntMethod(type, heightOf, activity);
        });
        return result;
    }
    void pan(bool on) {
        with([&](JNIEnv* env, jobject activity) {
            env->CallStaticVoidMethod(type, panOf, activity, jboolean(on));
        });
    }
};
} // namespace rook
#endif
