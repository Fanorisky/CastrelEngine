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
    enum Kind { Texture, Sound, Music, Font, Json, Mesh, Shader, Text };
    using SceneFactory = std::function<castrel::Scene&()>;
    Assets(const std::filesystem::path& directory, castrel::Canvas&, Audio&, Fonts&, Documents&,
           castrel::Shading&, SceneFactory);
    ~Assets();
    std::filesystem::path resolve(const std::filesystem::path& relative) const;
    const std::filesystem::path& root() const;
    // Files of the folder are assets with the name and a colon before their path.
    void mount(const std::string& name, const std::filesystem::path& folder);
    std::string readText(const std::string& path) const;
    // The text of a permanent asset, and a number that grows when its file changes.
    const std::string& text(int64_t handle) const;
    int64_t version(int64_t handle) const;
    int64_t permanent(Kind kind, const std::string& path);
    int64_t load(int64_t kind, const std::string& path, bool async);
    bool ready(int64_t id);
    int64_t handle(int64_t id);
    std::string error(int64_t id);
    int64_t references(int64_t id) const;
    void release(int64_t id);
    bool reload(int64_t id);
    // Reload assets whose files changed. Each failed version is tried and logged once.
    // With `settle`, a changed file waits until two calls in a row find the same version.
    int refresh(std::ostream* log = nullptr, bool settle = false);
    size_t count() const;
    double loadTime(int64_t id) const;

  private:
    struct Storage;
    std::unique_ptr<Storage> store;
};
} // namespace rook
