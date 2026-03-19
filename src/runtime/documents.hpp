#pragma once
#include <filesystem>
#include <map>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace rook {
class Documents {
  public:
    using Data = std::shared_ptr<nlohmann::json>;
    static Data decode(const std::filesystem::path& file);
    // Creates the folder. The result ends with a separator.
    static std::string directory(const std::string& game);
    int64_t add(Data data, int64_t replace = 0);
    int64_t open(const std::string& game, const std::string& slot);
    void close(int64_t handle);
    bool load(int64_t handle);
    bool save(int64_t handle);
    bool has(int64_t handle, const std::string& key) const;
    template <class T> T get(int64_t handle, const std::string& key, T fallback) const;
    template <class T> void set(int64_t handle, const std::string& key, T value);
    void erase(int64_t handle, const std::string& key);
    std::string json(int64_t handle) const;

  private:
    struct Entry {
        Data data;
        std::filesystem::path file;
    };
    std::map<int64_t, Entry> entries;
    int64_t next = 1;
    const Entry& find(int64_t handle) const;
    Entry& writable(int64_t handle);
    const nlohmann::json* lookup(int64_t handle, const std::string& key) const;
};
} // namespace rook
