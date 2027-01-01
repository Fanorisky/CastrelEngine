#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

struct SDL_IOStream;

// Reads assets from the directory of a game or from its packs. A path always names a file in
// that directory. A real file wins over a packed one, and a later pack over an earlier one.
namespace castrel::files {
void mount(const std::filesystem::path& pack, const std::filesystem::path& directory);
// Mounts game.pak, game1.pak and so on, which sit beside the directory.
void mountBeside(const std::filesystem::path& directory);
// Writes the files of a pack into a directory of their own, unless they are there already.
void unpack(const std::filesystem::path& pack, const std::filesystem::path& directory);
bool exists(const std::filesystem::path&);
uint64_t size(const std::filesystem::path&);
// Throws for a file that is missing, larger than the limit or damaged.
std::string read(const std::filesystem::path&, uint64_t limit = UINT32_MAX);

// Each reader has a position of its own, so threads can read the same pack.
class Reader {
    struct Close {
        void operator()(SDL_IOStream*) const;
    };
    std::unique_ptr<SDL_IOStream, Close> stream;
    int64_t start = 0, length = 0, position = 0;

  public:
    explicit Reader(const std::filesystem::path&);
    int64_t size() const { return length; }
    int64_t tell() const { return position; }
    bool seek(int64_t offset);
    size_t read(void* data, size_t bytes);
};
} // namespace castrel::files
