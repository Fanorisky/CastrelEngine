#pragma once
#include "../rksl/rksl.hpp"
#include "compute.hpp"
#include "gl.hpp"
#include <map>
#include <memory>
#include <set>

namespace castrel {
// Shaders written in RKSL. An asset holds the checked source, and instances hold the values
// of its users. A stack is an instance that joins others and reads their values. Programs
// are made for the options in use and shared. Without a device, shaders are only checked.
class Shading {
  public:
    // Rich surfaces also show surroundings and shadows of lamps, and are linked with their first use.
    enum class Stage { Main, Depth, Rich };
    struct Linked {
        std::optional<castrel::Program> gl{};
        std::vector<GLint> locations{};
        GLint area = -1; // The canvas scale of sprites or the canvas size of screens.
        GLint time = -1, delta = -1, canvas = -1;
        GLint many = -1, origin = -1, axes = -1, size = -1, mixing = -1;
        // The image and the length of every buffer.
        std::vector<std::pair<GLint, GLint>> buffers{};
        // Whose values the GL program holds.
        std::vector<uint64_t> applied{};
        uint64_t tick = 0;
        int width = 0, height = 0;
    };
    struct Program {
        rksl::Shader info;
        std::string file;
        // Changes with every link, so that pipelines notice a replacement.
        uint64_t generation = 0;
        // Vectors that every drawn object has for itself.
        int vectors = 0;
        Linked main{}, depth{}, rich{};
    };
    struct Own {
        int vectors = 0;
        std::array<float, 16> values{};
    };

  private:
    struct Asset {
        rksl::Shader info;
        std::string file;
    };
    struct Cube {
        int size = 0;
        std::vector<uint8_t> pixels{};
        std::optional<Texture> texture{};
    };
    struct Value {
        rksl::Type type;
        std::vector<double> numbers;
        int64_t image = 0;
        bool smooth = false;
        std::shared_ptr<Cube> cube{};
        std::string channels{};
    };
    using Pixels = std::function<rksl::Picture(int64_t image)>;
    using Store = std::function<void(int64_t image, const std::vector<uint8_t>& rgba)>;
    using Passes = std::vector<Program>;
    struct Instance;
    using Layers = std::vector<std::shared_ptr<Instance>>;
    struct Instance {
        std::shared_ptr<Asset> asset{}; // Empty for stacks.
        std::map<std::string, Value, std::less<>> values{};
        std::map<std::string, std::vector<double>, std::less<>> own{};
        std::map<std::string, std::shared_ptr<Storage>, std::less<>> buffers{};
        rksl::Options options{};
        uint64_t revision = 0;
        Layers layers{}; // Empty for single shaders.
        // The handles that draw with these values.
        std::set<int64_t> users{};
        std::shared_ptr<Passes> passes{};
    };
    struct Cached {
        std::shared_ptr<Passes> passes;
        uint64_t used;
    };
    Device* device = nullptr;
    std::map<int64_t, std::shared_ptr<Asset>> assets;
    std::map<int64_t, std::shared_ptr<Instance>> instances;
    std::map<std::string, Cached> cache;
    Pixels pixels;
    Store keep;
    int64_t nextAsset = 1, nextInstance = 1;
    uint64_t revisions = 0, uses = 0, tick = 1;
    float time = 0, delta = 0;
    struct Samplers {
        Name<glGenSamplers, glDeleteSamplers> sharp, smooth;
        Samplers();
    };
    std::optional<Samplers> samplers;
    std::optional<Texture> whiteCube;
    std::optional<Storage> noElements;
    std::map<int64_t, std::shared_ptr<Storage>> storages;
    int64_t nextStorage = 1;

    void link(Program&) const;
    void prepare(Program&, Stage) const;
    std::shared_ptr<Passes> build(std::span<Instance* const> layers);
    Passes& resolve(Instance&);
    Instance& get(int64_t id) const;
    // One shader, whose values can change.
    std::pair<rksl::Layer, rksl::Workload> workload(const Instance&) const;
    Instance& single(int64_t id) const;
    static const Asset& asset(const Instance&);
    template <class F> static void each(Instance&, F&&);
    int64_t add(std::shared_ptr<Instance>);
    // Earlier draws keep the earlier values.
    void flush(const Instance&) const;
    void change(int64_t id, std::string_view name, Value);
    void upload(GLuint cube, int size, const uint8_t* pixels) const;

  public:
    static constexpr GLuint firstUnit = 6;
    ~Shading();
    // Kernels read and write images through the callbacks where there is no device.
    void open(Device*, Pixels, Store);
    // The time that shaders read as engine.time and engine.delta.
    void clock(double time, double delta);
    // The canvas for kernels that run without a device.
    int width = 0, height = 0;
    // Links every program again after the device recovered from a lost context.
    void restore();
    int64_t store(rksl::Shader, std::string file, int64_t replace = 0);
    void release(int64_t asset);
    int64_t create(int64_t asset);
    int64_t copy(int64_t instance);
    int64_t stack(std::span<const int64_t> instances);
    void dispose(int64_t instance);
    // Makes the program for the current options now instead of at the first use.
    void prepare(int64_t instance);
    const rksl::Uniform* uniform(int64_t instance, std::string_view name) const;
    void require(int64_t instance, rksl::Kind) const;
    void set(int64_t instance, std::string_view name, rksl::Type, std::vector<double>);
    void set(int64_t instance, std::string_view name, int64_t image, bool smooth);
    // Reads some components of an image, such as "a" or "rg".
    void setChannel(int64_t instance, std::string_view name, int64_t image,
                    std::string_view components, bool smooth);
    void setArray(int64_t instance, std::string_view name, std::vector<double>);
    // Six square images for +X, -X, +Y, -Y, +Z and -Z. None restores the white default.
    void setCube(int64_t instance, std::string_view name, std::span<const int64_t> images, int size,
                 bool smooth);
    // Changes a value of whatever is drawn next, in every layer that has it. Without a name, all return to their defaults.
    void setOwn(int64_t instance, std::string_view name, std::vector<double>);
    Own own(int64_t instance);
    // Room for elements like those of a buffer of the shader, or like those that a kernel changes.
    int64_t createBuffer(int64_t instance, std::string_view name, int64_t count);
    Storage& buffer(int64_t id) const;
    void freeBuffer(int64_t id);
    void setBuffer(int64_t instance, std::string_view name, int64_t buffer);
    // Replaces every element of a buffer by what the kernel returns for it.
    void run(int64_t kernel, int64_t buffer);
    void requireMany(int64_t instance);
    // Runs a kernel with workgroups for every cell of a grid.
    void dispatch(int64_t kernel, std::array<int, 3> size);
    void setTarget(int64_t instance, std::string_view name, int64_t image);
    // Whether kernels with workgroups run.
    bool computes() const { return !device || device->compute; }
    size_t passes(int64_t instance) { return resolve(get(instance)).size(); }
    // Selects the GL program with the values and textures of an instance.
    Program& bind(int64_t instance, Stage stage = Stage::Main, size_t pass = 0);
};
} // namespace castrel
