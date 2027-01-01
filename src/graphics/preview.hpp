#pragma once
#include "../runtime/embed.hpp"
#include "gl.hpp"

namespace castrel {
class Canvas;
// The two processes keep using the frame queue in embed. A slot can carry an
// exported texture in place of its RGBA bytes on Linux and Android with EGL.
class TextureLink {
    struct Link;
    std::unique_ptr<Link> link;
    explicit TextureLink(Device& device);

  public:
    ~TextureLink();
    static std::unique_ptr<TextureLink> listen(Device& device, rook::embed::Host& host);
    static std::unique_ptr<TextureLink> connect(Device& device, rook::embed::Guest& guest);

    // In the game. A failed transfer switches back to the regular pixel path.
    bool stage(rook::embed::Guest& guest, SDL_Point size, SDL_Rect view, uint64_t tag);
    bool publish(rook::embed::Guest& guest, std::chrono::nanoseconds patience);

    // The editor draws straight from the current slot. Fence the last use of the previous one.
    bool waiting(rook::embed::Host& host);
    bool take(rook::embed::Host& host, const rook::embed::Host::Frame& frame, Canvas& canvas, int64_t& image);
};
} // namespace castrel
