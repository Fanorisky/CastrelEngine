#pragma once
#include "../graphics/scene.hpp"
#include "../graphics/shading.hpp"
#include "audio.hpp"
#include "documents.hpp"
#include "text.hpp"
#include <functional>
#include <iosfwd>
#include <memory>

namespace rook {
class Assets {
  public:
    enum Kind { Texture, Sound, Music, Font, Json, Mesh, Shader };
    using SceneFactory = std::function<castrel::Scene&()>;
    Assets(const std::filesystem::path& directory, castrel::Canvas&, Audio&, Fonts&, Documents&,
           castrel::Shading&, SceneFactory);
    ~Assets();
    std::filesystem::path resolve(const std::filesystem::path& relative) const;
    const std::filesystem::path& root() const;
    std::string readText(const std::string& path) const;
    int64_t permanent(Kind kind, const std::string& path);
    int64_t load(int64_t kind, const std::string& path, bool async);
    bool ready(int64_t id);
    int64_t handle(int64_t id);
    std::string error(int64_t id);
    int64_t references(int64_t id) const;
    void release(int64_t id);
    bool reload(int64_t id);
    // Reload assets whose files changed. Each failed version is tried and logged once.
    int refresh(std::ostream* log = nullptr);
    size_t count() const;
    double loadTime(int64_t id) const;

  private:
    struct Storage;
    std::unique_ptr<Storage> store;
};
} // namespace rook
