#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <dlfcn.h>
#include <string_view>

// SDL draws without a window only on systems that list their graphics cards. Android has the
// display alone, so this library adds the list. Everything else comes from libEGL.so below it.
extern "C" {
__attribute__((visibility("default"))) EGLBoolean eglQueryDevicesEXT(EGLint room, EGLDeviceEXT* devices, EGLint* count) {
    static int device;
    if (devices && room > 0) devices[0] = &device;
    *count = 1;
    return EGL_TRUE;
}
__attribute__((visibility("default"))) EGLDisplay eglGetPlatformDisplayEXT(EGLenum, void*, const EGLint*) {
    return eglGetDisplay(EGL_DEFAULT_DISPLAY);
}
__attribute__((visibility("default"))) __eglMustCastToProperFunctionPointerType eglGetProcAddress(const char* name) {
    using Function = __eglMustCastToProperFunctionPointerType;
    if (std::string_view(name) == "eglQueryDevicesEXT") return reinterpret_cast<Function>(eglQueryDevicesEXT);
    if (std::string_view(name) == "eglGetPlatformDisplayEXT") return reinterpret_cast<Function>(eglGetPlatformDisplayEXT);
    static const auto real = reinterpret_cast<Function (*)(const char*)>(dlsym(dlopen("libEGL.so", RTLD_NOW), "eglGetProcAddress"));
    return real(name);
}
}
