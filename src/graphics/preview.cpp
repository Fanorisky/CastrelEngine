#include "preview.hpp"
#include "canvas.hpp"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#ifdef __ANDROID__
#include <android/hardware_buffer.h>
#endif
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace castrel {
namespace {
using namespace rook::embed;
using namespace std::chrono;
struct File {
    int fd = -1;
    void reset(int next = -1) {
        if (fd >= 0) close(fd);
        fd = next;
    }
    File() = default;
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    ~File() { reset(); }
};

struct Fence {
    GLsync id = nullptr;
    ~Fence() { reset(); }
    void reset(GLsync next = nullptr) {
        if (id && !LostNames::dropping()) glDeleteSync(id);
        id = next;
    }
};

// Send a descriptor once per texture, never a name in the filesystem.
struct Description {
    int width, height, format, stride, offset;
    uint32_t slot, serial;
    uint64_t modifier;
};
#ifdef __ANDROID__
struct Memory {
    AHardwareBuffer* buffer = nullptr;
    void reset(AHardwareBuffer* next = nullptr) {
        if (buffer) AHardwareBuffer_release(buffer);
        buffer = next;
    }
    bool valid() const { return buffer; }
    Memory() = default;
    Memory(const Memory&) = delete;
    Memory& operator=(const Memory&) = delete;
    ~Memory() { reset(); }
};
#else
struct Memory : File {
    bool valid() const { return fd >= 0; }
};
#endif
bool address(const std::string& name, sockaddr_un& addr, socklen_t& size) {
    if (name.empty() || name.size() >= sizeof(addr.sun_path)) return false;
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path + 1, name.data(), name.size());
    size = socklen_t(offsetof(sockaddr_un, sun_path) + 1 + name.size());
    return true;
}
bool peer(int fd, uint32_t process) {
    ucred who{};
    socklen_t size = sizeof(who);
    return getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &who, &size) == 0 &&
           who.uid == geteuid() && uint32_t(who.pid) == process;
}

#ifdef __ANDROID__
bool transfer(int socket, Description& desc, Memory& memory, bool sending) {
    if (sending)
        return send(socket, &desc, sizeof(desc), MSG_NOSIGNAL) == sizeof(desc) &&
               AHardwareBuffer_sendHandleToUnixSocket(memory.buffer, socket) == 0;
    AHardwareBuffer* buffer = nullptr;
    if (recv(socket, &desc, sizeof(desc), 0) != sizeof(desc) ||
        AHardwareBuffer_recvHandleFromUnixSocket(socket, &buffer) != 0)
        return false;
    memory.reset(buffer);
    return true;
}
#else
bool transfer(int socket, Description& desc, Memory& file, bool sending) {
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int))]{};
    iovec data{&desc, sizeof(desc)};
    msghdr msg{};
    msg.msg_iov = &data;
    msg.msg_iovlen = 1;
    msg.msg_control = control;
    msg.msg_controllen = sizeof(control);
    if (sending) {
        auto* header = CMSG_FIRSTHDR(&msg);
        header->cmsg_level = SOL_SOCKET;
        header->cmsg_type = SCM_RIGHTS;
        header->cmsg_len = CMSG_LEN(sizeof(int));
        std::memcpy(CMSG_DATA(header), &file.fd, sizeof(int));
        return sendmsg(socket, &msg, MSG_NOSIGNAL) == sizeof(desc);
    }
    const auto count = recvmsg(socket, &msg, MSG_CMSG_CLOEXEC);
    if (count < 0) return false;
    auto* header = CMSG_FIRSTHDR(&msg);
    if (!header || header->cmsg_level != SOL_SOCKET || header->cmsg_type != SCM_RIGHTS)
        return false;
    const auto bytes = header->cmsg_len - CMSG_LEN(0);
    for (size_t at = 0; at + sizeof(int) <= bytes; at += sizeof(int)) {
        int fd;
        std::memcpy(&fd, CMSG_DATA(header) + at, sizeof(fd));
        file.reset(fd);
    }
    return bytes == sizeof(int) && count == sizeof(desc) && !(msg.msg_flags & (MSG_TRUNC | MSG_CTRUNC));
}
#endif

template <typename F> F egl(const char* name) { return reinterpret_cast<F>(SDL_EGL_GetProcAddress(name)); }

struct Image {
    Texture texture;
    Framebuffer frame;
    Description desc{};
    Memory memory;
    Fence done;
    uint64_t tag = 0;
    bool attach() {
        glBindFramebuffer(GL_FRAMEBUFFER, frame);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        const auto status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        return glGetError() == GL_NO_ERROR && status == GL_FRAMEBUFFER_COMPLETE;
    }
};

#ifdef __ANDROID__
struct EGL {
    EGLDisplay display = SDL_EGL_GetCurrentDisplay();
    PFNEGLCREATEIMAGEKHRPROC create = egl<PFNEGLCREATEIMAGEKHRPROC>("eglCreateImageKHR");
    PFNEGLDESTROYIMAGEKHRPROC destroy = egl<PFNEGLDESTROYIMAGEKHRPROC>("eglDestroyImageKHR");
    PFNEGLGETNATIVECLIENTBUFFERANDROIDPROC client =
        egl<PFNEGLGETNATIVECLIENTBUFFERANDROIDPROC>("eglGetNativeClientBufferANDROID");
    using Import = void (*)(GLenum, EGLImageKHR);
    Import bind = egl<Import>("glEGLImageTargetTexture2DOES");

    bool supported() {
        const char* list = display ? eglQueryString(display, EGL_EXTENSIONS) : nullptr;
        return list && create && destroy && client && bind && SDL_GL_ExtensionSupported("GL_OES_EGL_image") &&
               std::strstr(list, "EGL_ANDROID_get_native_client_buffer") &&
               std::strstr(list, "EGL_ANDROID_image_native_buffer");
    }
    bool show(Image& to, AHardwareBuffer* buffer) const {
        const EGLint attrs[]{EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
        const auto image = create(display, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, client(buffer), attrs);
        if (!image) return false;
        glBindTexture(GL_TEXTURE_2D, to.texture);
        bind(GL_TEXTURE_2D, image);
        sampling(GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
        destroy(display, image);
        return to.attach();
    }
    bool make(Image& out, int w, int h) const {
        AHardwareBuffer_Desc desc{};
        desc.width = uint32_t(w);
        desc.height = uint32_t(h);
        desc.layers = 1;
        desc.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
        desc.usage = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER;
        AHardwareBuffer* buffer = nullptr;
        if (AHardwareBuffer_allocate(&desc, &buffer) != 0) return false;
        out.memory.reset(buffer);
        out.desc.width = w;
        out.desc.height = h;
        return show(out, buffer);
    }
    bool load(Image& in, const Description& d, const Memory& memory) const {
        AHardwareBuffer_Desc desc{};
        AHardwareBuffer_describe(memory.buffer, &desc);
        if (d.width < 1 || d.height < 1 || d.width > 8192 || d.height > 8192 || desc.width != uint32_t(d.width) ||
            desc.height != uint32_t(d.height) || desc.format != AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM)
            return false;
        in.desc = d;
        return show(in, memory.buffer);
    }
};
#else
struct EGL {
    EGLDisplay display = SDL_EGL_GetCurrentDisplay();
    PFNEGLGETCURRENTCONTEXTPROC context = egl<PFNEGLGETCURRENTCONTEXTPROC>("eglGetCurrentContext");
    PFNEGLCREATEIMAGEKHRPROC create = egl<PFNEGLCREATEIMAGEKHRPROC>("eglCreateImageKHR");
    PFNEGLDESTROYIMAGEKHRPROC destroy = egl<PFNEGLDESTROYIMAGEKHRPROC>("eglDestroyImageKHR");
    PFNEGLEXPORTDMABUFIMAGEQUERYMESAPROC query = egl<PFNEGLEXPORTDMABUFIMAGEQUERYMESAPROC>("eglExportDMABUFImageQueryMESA");
    PFNEGLEXPORTDMABUFIMAGEMESAPROC exportFd = egl<PFNEGLEXPORTDMABUFIMAGEMESAPROC>("eglExportDMABUFImageMESA");
    using Import = void (*)(GLenum, EGLImageKHR);
    Import bind = reinterpret_cast<Import>(SDL_GL_GetProcAddress("glEGLImageTargetTexture2DOES"));
    bool modifiers = false;

    bool supported() {
        const auto strings = egl<PFNEGLQUERYSTRINGPROC>("eglQueryString");
        if (!display || !context || !context() || !strings || !create || !destroy || !query ||
            !exportFd || !bind || !SDL_GL_ExtensionSupported("GL_OES_EGL_image"))
            return false;
        const char* list = strings(display, EGL_EXTENSIONS);
        if (!list) return false;
        modifiers = std::strstr(list, "EGL_EXT_image_dma_buf_import_modifiers");
        return std::strstr(list, "EGL_EXT_image_dma_buf_import") &&
               std::strstr(list, "EGL_MESA_image_dma_buf_export") &&
               std::strstr(list, "EGL_KHR_gl_texture_2D_image");
    }

    bool make(Image& out, int w, int h) const {
        glBindTexture(GL_TEXTURE_2D, out.texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        if (!out.attach()) return false;
        const EGLint attrs[]{EGL_GL_TEXTURE_LEVEL_KHR, 0, EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
        const auto image = create(display, context(), EGL_GL_TEXTURE_2D_KHR,
                                  reinterpret_cast<EGLClientBuffer>(uintptr_t(GLuint(out.texture))), attrs);
        if (!image) return false;
        auto& d = out.desc;
        d.width = w;
        d.height = h;
        int planes = 0;
        EGLuint64KHR layout[4]{};
        const bool ok = query(display, image, &d.format, &planes, layout) && planes == 1 &&
                        exportFd(display, image, &out.memory.fd, &d.stride, &d.offset);
        d.modifier = layout[0];
        destroy(display, image);
        return ok && out.memory.valid();
    }

    bool load(Image& in, const Description& d, const Memory& memory) const {
        const int fd = memory.fd;
        // Only single-plane RGBA8/BGRA8 textures are exported by the game.
        if (d.width < 1 || d.height < 1 || d.width > 8192 || d.height > 8192 ||
            d.offset < 0 || d.stride < d.width * 4 ||
            (d.format != 0x34324241 && d.format != 0x34325241)) return false;
        EGLint attrs[]{EGL_WIDTH, d.width, EGL_HEIGHT, d.height,
                       EGL_LINUX_DRM_FOURCC_EXT, d.format, EGL_DMA_BUF_PLANE0_FD_EXT, fd,
                       EGL_DMA_BUF_PLANE0_OFFSET_EXT, d.offset, EGL_DMA_BUF_PLANE0_PITCH_EXT, d.stride,
                       EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGLint(d.modifier),
                       EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, EGLint(d.modifier >> 32), EGL_NONE};
        // DRM_FORMAT_MOD_INVALID means the layout is implicit.
        constexpr uint64_t implicit = 0x00ffffffffffffffULL;
        if (!modifiers && d.modifier != 0 && d.modifier != implicit) return false;
        if (!modifiers || d.modifier == implicit) attrs[12] = EGL_NONE;
        const auto image = create(display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attrs);
        if (!image) return false;
        glBindTexture(GL_TEXTURE_2D, in.texture);
        bind(GL_TEXTURE_2D, image);
        sampling(GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
        destroy(display, image);
        in.desc = d;
        return in.attach();
    }
};
#endif
bool unsupported([[maybe_unused]] const Device& device) {
#ifndef __ANDROID__
    if (device.recoverable) return true;
#endif
    return !SDL_GetHintBoolean("CASTREL_SHARED_TEXTURES", true) || !SDL_EGL_GetCurrentDisplay();
}
} // namespace

struct TextureLink::Link {
    Device& device;
    EGL api;
    File listener, socket;
    std::array<std::unique_ptr<Image>, slots> images;
    uint32_t pending = 0, serial = 0;
    Fence retiring;
    explicit Link(Device& device) : device(device) {}
    // Creating and importing an image changes bindings outside State.
    void restore() {
        device.state.forget();
        device.bindCanvas();
    }
    bool ready() {
        if (!api.supported()) return false;
        // A driver may advertise DMA-BUF support on a device that cannot import its own images.
        Image out, in;
        const bool ok = api.make(out, 16, 16) && api.load(in, out.desc, out.memory);
        restore();
        return ok;
    }
    void discard() {
        for (auto& item : images)
            if (item) item->done.reset();
        pending = 0;
    }
    bool receive(Host& host, const Host::Frame& frame) {
        if (socket.fd < 0) {
            socket.reset(accept4(listener.fd, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK));
            if (socket.fd < 0 || !peer(socket.fd, host.gameId())) return false;
            listener.reset();
        }
        auto& selected = images[frame.slot];
        // Earlier pictures may have been skipped by the editor.
        while (!selected || selected->desc.serial != frame.texture) {
            Description desc{};
            Memory memory;
            if (!transfer(socket.fd, desc, memory, false) || desc.slot >= slots || !desc.serial)
                return false;
            auto next = std::make_unique<Image>();
            const bool ok = api.load(*next, desc, memory);
            restore();
            if (!ok) return false;
            images[desc.slot] = std::move(next);
        }
        return selected->desc.width == frame.width && selected->desc.height == frame.height;
    }
};
TextureLink::TextureLink(Device& device) : link(std::make_unique<Link>(device)) {}
TextureLink::~TextureLink() = default;

std::unique_ptr<TextureLink> TextureLink::listen(Device& device, Host& host) {
    device.activate();
    if (unsupported(device)) return {};
    sockaddr_un addr{};
    socklen_t size = 0;
    if (!address(host.name(), addr, size)) return {};
    std::unique_ptr<TextureLink> result(new TextureLink(device));
    auto& link = *result->link;
    if (!link.ready()) return {};
    link.listener.reset(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
    if (link.listener.fd < 0 || bind(link.listener.fd, reinterpret_cast<sockaddr*>(&addr), size) ||
        ::listen(link.listener.fd, 1)) return {};
    host.offerTextures(true);
    return result;
}

std::unique_ptr<TextureLink> TextureLink::connect(Device& device, Guest& guest) {
    if (!guest.textures() || unsupported(device)) return {};
    sockaddr_un addr{};
    socklen_t size = 0;
    if (!address(guest.name(), addr, size)) return {};
    std::unique_ptr<TextureLink> result(new TextureLink(device));
    auto& link = *result->link;
    if (!link.api.supported()) return {};
    link.socket.reset(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
    if (link.socket.fd < 0 || ::connect(link.socket.fd, reinterpret_cast<sockaddr*>(&addr), size) ||
        !peer(link.socket.fd, guest.hostId())) return {};
    return result;
}

bool TextureLink::stage(Guest& guest, SDL_Point size, SDL_Rect view, uint64_t tag) {
    auto& l = *link;
    const int index = guest.available(l.pending);
    if (!guest.textures()) return false;
    if (index < 0) {
        guest.retryPicture();
        return true;
    }
    auto& item = l.images[index];
    l.device.flush();
    if (!item || item->desc.width != size.x || item->desc.height != size.y) {
        item = std::make_unique<Image>();
        const bool ok = l.api.make(*item, size.x, size.y);
        l.restore();
        if (!ok) return false;
        if (!++l.serial) ++l.serial; // Zero means pixels.
        item->desc.serial = l.serial;
        item->desc.slot = uint32_t(index);
    }
    l.device.copyView(item->frame, size.x, size.y, view, true);
    item->tag = tag;
    item->done.reset(glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0));
    glFlush();
    l.device.bindCanvas();
    if (!item->done.id || glGetError() != GL_NO_ERROR) return false;
    ++l.pending;
    return true;
}

bool TextureLink::publish(Guest& guest, nanoseconds patience) {
    auto& l = *link;
    if (!guest.textures()) return false;
    const auto deadline = steady_clock::now() + patience;
    while (l.pending) {
        const int next = guest.available(0);
        if (next < 0 || !l.images[next]) return false;
        auto& item = *l.images[next];
        auto& d = item.desc;
        if (!guest.draw(d.width, d.height)) {
            // The game was resized while the card was still drawing.
            l.discard();
            guest.retryPicture();
            break;
        }
        const auto left = duration_cast<nanoseconds>(deadline - steady_clock::now());
        const auto status = glClientWaitSync(item.done.id, 0, uint64_t(std::max(nanoseconds::zero(), left).count()));
        if (status == GL_TIMEOUT_EXPIRED) break;
        if (status == GL_WAIT_FAILED) return false;
        item.done.reset();
        if (item.memory.valid()) {
            if (!transfer(l.socket.fd, d, item.memory, true)) return false;
            item.memory.reset();
        }
        guest.publish(d.width, d.height, uint32_t(item.tag >> 32), uint32_t(item.tag), d.serial);
        --l.pending;
    }
    return true;
}

bool TextureLink::waiting(Host& host) {
    auto& retiring = link->retiring;
    if (!retiring.id) return false;
    const auto status = glClientWaitSync(retiring.id, 0, 0);
    if (status == GL_TIMEOUT_EXPIRED) return true;
    if (status == GL_WAIT_FAILED) glFinish();
    retiring.reset();
    host.keepLatest();
    return false;
}

bool TextureLink::take(Host& host, const Host::Frame& frame, Canvas& canvas, int64_t& image) {
    if (!link->receive(host, frame)) return false;
    const bool first = !image;
    image = canvas.streamTexture(image, frame.width, frame.height, link->images[frame.slot]->texture);
    if (first) {
        host.keepLatest();
    } else {
        link->retiring.reset(glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0));
        if (!link->retiring.id) {
            glFinish();
            host.keepLatest();
        } else
            glFlush();
    }
    return true;
}

void Device::preview(int64_t handle, int w, int h, GLuint name) {
    if (size_t(handle) > textures.size()) {
        textures.emplace_back();
        sizes.push_back(0);
    } else {
        textures[handle - 1].reset();
        writable.erase(handle);
    }
    previews[handle] = name;
    sizes[handle - 1] = uint64_t(w) * h * 4;
    changed(handle);
}

int64_t Canvas::streamTexture(int64_t handle, int w, int h, uint32_t name) {
    settle();
    gpu->flush();
    if (!handle) {
        images.emplace_back();
        handle = int64_t(images.size());
    }
    auto& sprite = images[handle - 1];
    sprite.width = w;
    sprite.height = h;
    gpu->preview(handle, w, h, name);
    return handle;
}
} // namespace castrel
