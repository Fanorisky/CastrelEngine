#pragma once
#include <deque>
#include <map>
#include <optional>
#include <string>
#ifdef __ANDROID__
#include <SDL3/SDL.h>
#include <jni.h>
#endif

namespace rook {
// Text messages between a game and the Android code of its author, see CastrelBridge.java.
// Replays bring the messages themselves. Other systems have no bridges.
class Bridges {
  public:
    using Queues = std::map<std::string, std::deque<std::string>>;

  private:
    Queues& replayed;
    bool simulated;
#ifdef __ANDROID__
    jclass type = nullptr;
    jmethodID has = nullptr, invoke = nullptr, take = nullptr;

    // Every call gets its own frame of references, since the game thread never returns to Java.
    struct Frame {
        JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        bool ok = env && env->PushLocalFrame(16) == 0;
        ~Frame() {
            if (!ok) return;
            clear();
            env->PopLocalFrame(nullptr);
        }
        bool clear() {
            if (!env->ExceptionCheck()) return false;
            env->ExceptionDescribe();
            env->ExceptionClear();
            return true;
        }
        jbyteArray bytes(const std::string& text) {
            auto array = env->NewByteArray(jsize(text.size()));
            if (array)
                env->SetByteArrayRegion(array, 0, jsize(text.size()),
                                        reinterpret_cast<const jbyte*>(text.data()));
            return array;
        }
    };
    bool open(Frame& frame) {
        if (!frame.ok) return false;
        if (type) return true;
        auto* env = frame.env;
        auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
        if (!activity) return false;
        // Threads of native code cannot find the classes of the app by themselves.
        auto loader = env->CallObjectMethod(
            env->GetObjectClass(activity),
            env->GetMethodID(env->FindClass("java/lang/Class"), "getClassLoader",
                             "()Ljava/lang/ClassLoader;"));
        auto found = static_cast<jclass>(env->CallObjectMethod(
            loader,
            env->GetMethodID(env->FindClass("java/lang/ClassLoader"), "loadClass",
                             "(Ljava/lang/String;)Ljava/lang/Class;"),
            env->NewStringUTF("org.castrel.CastrelBridge")));
        if (frame.clear() || !found) return false;
        has = env->GetStaticMethodID(found, "has", "([B)Z");
        invoke = env->GetStaticMethodID(found, "invoke", "([B[B[B)Z");
        take = env->GetStaticMethodID(found, "take", "([B)[B");
        if (frame.clear()) return false;
        type = static_cast<jclass>(env->NewGlobalRef(found));
        return type;
    }
#endif

  public:
    Bridges(Queues& replayed, bool simulated) : replayed(replayed), simulated(simulated) {}
    Bridges(const Bridges&) = delete;
    Bridges& operator=(const Bridges&) = delete;
#ifdef __ANDROID__
    ~Bridges() {
        if (Frame frame; type && frame.ok) frame.env->DeleteGlobalRef(type);
    }
#endif
    bool available(const std::string& id) {
#ifdef __ANDROID__
        if (Frame frame; !simulated && open(frame))
            return frame.env->CallStaticBooleanMethod(type, has, frame.bytes(id));
#endif
        return replayed.contains(id);
    }
    bool call(const std::string& id, [[maybe_unused]] const std::string& name,
              [[maybe_unused]] const std::string& data) {
#ifdef __ANDROID__
        if (Frame frame; !simulated && open(frame))
            return frame.env->CallStaticBooleanMethod(type, invoke, frame.bytes(id),
                                                      frame.bytes(name), frame.bytes(data));
#endif
        return replayed.contains(id);
    }
    // The oldest unread message, or an empty value.
    std::optional<std::string> next(const std::string& id) {
#ifdef __ANDROID__
        if (Frame frame; !simulated && open(frame)) {
            auto* env = frame.env;
            auto bytes = static_cast<jbyteArray>(
                env->CallStaticObjectMethod(type, take, frame.bytes(id)));
            if (frame.clear() || !bytes) return std::nullopt;
            std::string text(size_t(env->GetArrayLength(bytes)), '\0');
            env->GetByteArrayRegion(bytes, 0, jsize(text.size()),
                                    reinterpret_cast<jbyte*>(text.data()));
            return text;
        }
#endif
        auto it = replayed.find(id);
        if (it == replayed.end() || it->second.empty()) return std::nullopt;
        auto text = std::move(it->second.front());
        it->second.pop_front();
        return text;
    }
};
} // namespace rook
