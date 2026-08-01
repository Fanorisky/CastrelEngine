#include "shading.hpp"
#include "shaders.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace castrel {
namespace {
rksl::Profile nativeProfile() {
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    return rksl::Profile::GLSLES300;
#else
    // Tests compare both profiles on drivers that accept them.
    const char* profile = SDL_GetHint("CASTREL_SHADER_PROFILE");
    return profile && std::string_view(profile) == "gles300" ? rksl::Profile::GLSLES300
                                                             : rksl::Profile::GLSL330;
#endif
}
} // namespace

Shading::Samplers::Samplers() {
    for (auto [id, filter] : {std::pair{GLuint(sharp), GL_NEAREST}, {GLuint(smooth), GL_LINEAR}}) {
        glSamplerParameteri(id, GL_TEXTURE_MIN_FILTER, filter);
        glSamplerParameteri(id, GL_TEXTURE_MAG_FILTER, filter);
        glSamplerParameteri(id, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glSamplerParameteri(id, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
}
Shading::~Shading() {
    if (!device) return;
    try {
        device->activate();
    } catch (...) {
        SDL_Log("Castrel could not reactivate the OpenGL context during shutdown");
    }
}
void Shading::open(Device* gpu, Pixels source, Store target) {
    keep = std::move(target);
    device = gpu;
    pixels = std::move(source);
}
void Shading::clock(double now, double step) {
    time = float(now);
    delta = float(step);
    ++tick;
}

void Shading::link(Program& p) const {
    static uint64_t generations = 0;
    p.generation = ++generations;
    p.vectors = 0;
    for (const auto& item : p.info.instances)
        p.vectors = std::max(p.vectors, item.slot + 1);
    if (!device) return;
    // A game can load the kernel and then find out that it cannot run.
    if (p.info.group[0] && !device->compute) return;
    device->activate();
    p.rich = {};
    prepare(p, Stage::Main);
    if (!p.info.source(nativeProfile()).depth.empty()) prepare(p, Stage::Depth);
}
void Shading::prepare(Program& p, Stage stage) const {
    const auto& source = p.info.source(nativeProfile());
    auto& to = stage == Stage::Depth ? p.depth : stage == Stage::Rich ? p.rich : p.main;
    const char* engine = p.info.kind == rksl::Kind::Sprite    ? "atlas"
                         : p.info.kind == rksl::Kind::Surface ? "baseMap"
                                                              : "source";
    try {
        to = {};
        const auto fragment = stage == Stage::Depth  ? source.depth
                              : stage == Stage::Rich ? shader::rich(source.fragment)
                                                     : source.fragment;
        if (p.info.group[0])
            to.gl.emplace(source.compute.c_str());
        else
            to.gl.emplace(source.vertex.c_str(), fragment.c_str(),
                          int(p.info.element.size() + 3) / 4);
        to.gl->use();
        // A driver may drop what a stage does not need.
        auto find = [&](const char* name) { return glGetUniformLocation(to.gl->name(), name); };
        glUniform1i(find(engine), 0);
        to.many = find("castrelMany");
        to.origin = find("castrelOrigin");
        to.axes = find("castrelAxes");
        to.mixing = find("castrelMixing");
        to.size = find("castrelSize");
        to.area = find(p.info.kind == rksl::Kind::Sprite ? "scale" : "canvasSize");
        to.time = find("castrelTime");
        to.delta = find("castrelDelta");
        to.canvas = find("castrelCanvas");
        GLint unit = GLint(firstUnit);
        for (const auto& uniform : p.info.uniforms) {
            const bool used = uniform.vertex || uniform.fragment;
            to.locations.push_back(used ? find(uniform.symbol.c_str()) : -1);
            if (used && rksl::isSampler(uniform.type)) glUniform1i(to.locations.back(), unit++);
        }
        for (const auto& buffer : p.info.buffers) {
            const bool used = buffer.vertex || buffer.fragment;
            to.buffers.emplace_back(used ? find(buffer.symbol.c_str()) : -1,
                                    used ? find((buffer.symbol + "Count").c_str()) : -1);
            if (used && !p.info.group[0]) glUniform1i(to.buffers.back().first, unit++);
        }
        checkGL("linking a shader");
    } catch (const std::exception& e) {
        device->state.forget();
        throw std::runtime_error(p.file + ": the graphics driver rejected the shader: " + e.what());
    }
    device->state.forget();
}

std::shared_ptr<Shading::Passes> Shading::build(std::span<Instance* const> layers) {
    std::vector<rksl::Layer> parts;
    std::string key, file;
    bool plain = layers.size() == 1;
    std::map<std::pair<int64_t, bool>, int> images;
    for (const auto* layer : layers) {
        const auto& info = layer->asset->info;
        auto& part = parts.emplace_back(rksl::Layer{&info, {}});
        key += info.key;
        for (const auto& option : info.options) {
            // An edited shader may have other options than the running game knows.
            const auto it = layer->options.find(option.name);
            const bool known = it != layer->options.end() && it->second >= option.low &&
                               it->second <= option.high;
            const int value = known ? it->second : option.value;
            part.options[option.name] = value;
            plain &= value == option.value;
            key += ' ' + std::to_string(value);
        }
        for (const auto& uniform : info.uniforms) {
            if (!rksl::isChannel(uniform.type)) continue;
            const auto it = layer->values.find(uniform.name);
            if (it == layer->values.end() || it->second.type != uniform.type || !it->second.image)
                continue;
            const auto& value = it->second;
            const int image =
                images.try_emplace({value.image, value.smooth}, int(images.size()) + 1)
                    .first->second;
            part.channels[uniform.name] = {value.channels, image};
            key += ' ' + uniform.name + value.channels + std::to_string(image);
            plain = false;
        }
        key += '\n';
        file += (file.empty() ? "" : " + ") + layer->asset->file;
    }
    if (const auto it = cache.find(key); it != cache.end()) {
        it->second.used = ++uses;
        return it->second.passes;
    }
    auto result = std::make_shared<Passes>();
    if (plain) result->push_back({layers[0]->asset->info, file});
    else
        for (auto& info : rksl::stack(parts))
            result->push_back({std::move(info), file});
    for (auto& pass : *result)
        link(pass);
    cache[key] = {result, ++uses};
    // Forget the variants that were unused for longest.
    while (cache.size() > 64) {
        auto oldest = cache.end();
        for (auto it = cache.begin(); it != cache.end(); ++it)
            if (it->second.passes.use_count() == 1 &&
                (oldest == cache.end() || it->second.used < oldest->second.used))
                oldest = it;
        if (oldest == cache.end()) break;
        cache.erase(oldest);
    }
    return result;
}
template <class F> void Shading::each(Instance& instance, F&& visit) {
    if (instance.layers.empty()) visit(instance);
    for (const auto& layer : instance.layers)
        visit(*layer);
}
Shading::Passes& Shading::resolve(Instance& instance) {
    if (!instance.passes) {
        std::vector<Instance*> layers;
        each(instance, [&](Instance& layer) { layers.push_back(&layer); });
        instance.passes = build(layers);
    }
    return *instance.passes;
}

void Shading::restore() {
    {
        LostNames lost;
        std::erase_if(cache, [](const auto& entry) { return entry.second.passes.use_count() == 1; });
        samplers.reset();
        whiteCube.reset();
        noElements.reset();
        for (auto& [id, storage] : storages)
            storage->lose();
        for (auto& [id, instance] : instances)
            each(*instance, [](Instance& layer) {
                for (auto& [name, storage] : layer.buffers)
                    storage->lose();
            });
        for (auto& [key, entry] : cache)
            for (auto& pass : *entry.passes) {
                pass.main.gl.reset();
                pass.depth.gl.reset();
            }
        for (auto& [id, instance] : instances)
            each(*instance, [](Instance& layer) {
                for (auto& [name, value] : layer.values)
                    if (value.cube) value.cube->texture.reset();
            });
    }
    std::set<Storage*> kept;
    for (auto& [id, storage] : storages)
        kept.insert(storage.get());
    for (auto& [id, instance] : instances)
        each(*instance, [&](Instance& layer) {
            for (auto& [name, storage] : layer.buffers)
                kept.insert(storage.get());
        });
    for (auto* storage : kept)
        storage->restore();
    for (auto& [key, entry] : cache)
        for (auto& pass : *entry.passes)
            link(pass);
}

namespace {
std::string described(rksl::Kind kind) {
    return std::string(rksl::name(kind)) + (kind == rksl::Kind::Kernel ? "" : " shader");
}
} // namespace

int64_t Shading::store(rksl::Shader info, std::string file, int64_t replace) {
    Asset next{std::move(info), std::move(file)};
    if (!replace) {
        Instance probe;
        probe.asset = std::make_shared<Asset>(std::move(next));
        resolve(probe);
        assets.emplace(nextAsset, probe.asset);
        return nextAsset++;
    }
    const auto current = assets.at(replace);
    if (current->info.key == next.info.key) return replace;
    if (current->info.kind != next.info.kind)
        throw std::runtime_error(next.file + ": the shader changed from " + rksl::name(current->info.kind) +
                                 " to " + rksl::name(next.info.kind));
    if (current->info.element != next.info.element)
        throw std::runtime_error(
            next.file + ": the elements of the kernel changed. Restart the game to use them");
    if (device) device->flush();
    // The old programs stay until every user has a new one that links.
    std::swap(*current, next);
    std::vector<std::pair<Instance*, std::shared_ptr<Passes>>> changed;
    try {
        Instance probe;
        probe.asset = current;
        resolve(probe);
        for (auto& [id, instance] : instances) {
            bool uses = false;
            std::vector<Instance*> layers;
            each(*instance, [&](Instance& layer) {
                layers.push_back(&layer);
                uses |= layer.asset == current;
            });
            if (uses) changed.emplace_back(instance.get(), build(layers));
        }
    } catch (...) {
        std::swap(*current, next);
        throw;
    }
    for (auto& [instance, passes] : changed)
        instance->passes = std::move(passes);
    return replace;
}
void Shading::release(int64_t id) {
    if (device) device->activate();
    assets.erase(id);
}
Shading::Instance& Shading::get(int64_t id) const {
    const auto it = instances.find(id);
    if (it == instances.end()) throw std::runtime_error("invalid shader handle");
    return *it->second;
}
Shading::Instance& Shading::single(int64_t id) const {
    auto& instance = get(id);
    if (!instance.asset)
        throw std::runtime_error("a stack has no values of its own. Set them on its shaders");
    return instance;
}
const Shading::Asset& Shading::asset(const Instance& instance) {
    return *(instance.asset ? instance : *instance.layers[0]).asset;
}
int64_t Shading::add(std::shared_ptr<Instance> instance) {
    each(*instance, [&](Instance& layer) { layer.users.insert(nextInstance); });
    instances.emplace(nextInstance, std::move(instance));
    return nextInstance++;
}
int64_t Shading::create(int64_t id) {
    const auto it = assets.find(id);
    if (it == assets.end()) throw std::runtime_error("invalid shader handle");
    auto instance = std::make_shared<Instance>();
    instance->asset = it->second;
    instance->revision = ++revisions;
    return add(std::move(instance));
}
int64_t Shading::copy(int64_t source) {
    auto instance = std::make_shared<Instance>(get(source));
    instance->revision = ++revisions;
    instance->users.clear();
    return add(std::move(instance));
}
int64_t Shading::stack(std::span<const int64_t> ids) {
    auto result = std::make_shared<Instance>();
    for (const auto id : ids) {
        const auto& part = get(id);
        if (asset(part).info.kind == rksl::Kind::Kernel)
            throw std::runtime_error("a stack cannot hold kernels");
        if (part.asset) result->layers.push_back(instances.at(id));
        else result->layers.insert(result->layers.end(), part.layers.begin(), part.layers.end());
    }
    if (result->layers.empty()) throw std::runtime_error("a stack needs a shader");
    resolve(*result);
    return add(std::move(result));
}
void Shading::dispose(int64_t id) {
    auto& instance = get(id);
    if (device) {
        device->activate();
        if (device->draws(id)) device->flush();
    }
    each(instance, [&](Instance& layer) { layer.users.erase(id); });
    instances.erase(id);
}
void Shading::prepare(int64_t id) {
    resolve(get(id));
}
const rksl::Uniform* Shading::uniform(int64_t id, std::string_view name) const {
    return single(id).asset->info.find(name);
}
void Shading::require(int64_t id, rksl::Kind kind) const {
    const auto& p = asset(get(id));
    if (p.info.kind != kind)
        throw std::runtime_error(p.file + " is a " + described(p.info.kind) + ", not a " +
                                 described(kind));
}

void Shading::flush(const Instance& instance) const {
    if (!device) return;
    for (const auto id : instance.users)
        if (device->draws(id)) {
            device->activate();
            return device->flush();
        }
}
void Shading::change(int64_t id, std::string_view name, Value value) {
    auto& instance = single(id);
    const auto& p = *instance.asset;
    const auto* uniform = p.info.find(name);
    const auto* option = p.info.option(name);
    if (option && option->type == value.type) {
        const auto next = int(value.numbers[0]);
        if (next < option->low || next > option->high)
            throw std::runtime_error(p.file + ": the option '" + option->name + "' goes from " +
                                     std::to_string(option->low) + " to " + std::to_string(option->high));
        const auto known = instance.options.find(name);
        if ((known == instance.options.end() ? option->value : known->second) == next) return;
        flush(instance);
        instance.options[option->name] = next;
        for (const auto user : instance.users)
            instances.at(user)->passes.reset();
        return;
    }
    if (!uniform || uniform->type != value.type) {
        const char* wanted = uniform ? rksl::name(uniform->type) : option ? rksl::name(option->type) : nullptr;
        const auto text = p.file + ": " +
                          (wanted ? std::string(uniform ? "uniform" : "option") + " '" + std::string(name) +
                                        "' is " + wanted + ", not " + rksl::name(value.type)
                                  : "no uniform '" + std::string(name) + "'");
        // An edited shader may be ahead of the running game.
        const auto known = instance.values.find(name);
        if (!instance.options.contains(name) &&
            (known == instance.values.end() || known->second.type != value.type))
            throw std::runtime_error(text);
        return;
    }
    if (!rksl::isSampler(value.type) && value.numbers.size() != uniform->value.size())
        throw std::runtime_error("uniform '" + std::string(name) + "' has the wrong number of values");
    if (const auto it = instance.values.find(name); it != instance.values.end()) {
        const auto& old = it->second;
        if (old.type == value.type && old.numbers == value.numbers && old.image == value.image &&
            old.smooth == value.smooth && old.channels == value.channels && !old.cube &&
            !value.cube)
            return;
    }
    flush(instance);
    // Another choice of images or components is another variant.
    if (rksl::isChannel(value.type))
        for (const auto user : instance.users)
            instances.at(user)->passes.reset();
    instance.values[std::string(name)] = std::move(value);
    instance.revision = ++revisions;
}
namespace {
void finite(std::string_view name, std::span<const double> numbers) {
    for (double number : numbers)
        if (!std::isfinite(float(number)))
            throw std::runtime_error("uniform '" + std::string(name) + "' needs finite numbers");
}
} // namespace
void Shading::set(int64_t id, std::string_view name, rksl::Type type, std::vector<double> numbers) {
    if (int(numbers.size()) != rksl::components(type))
        throw std::runtime_error("uniform '" + std::string(name) + "' has the wrong number of values");
    finite(name, numbers);
    change(id, name, {type, std::move(numbers)});
}
void Shading::setArray(int64_t id, std::string_view name, std::vector<double> numbers) {
    finite(name, numbers);
    const auto* uniform = this->uniform(id, name);
    if (uniform && !uniform->count)
        throw std::runtime_error("uniform '" + std::string(name) + "' is not an array");
    auto type = uniform ? uniform->type : rksl::Type::Float;
    if (!uniform)
        if (const auto& values = single(id).values; values.contains(name)) type = values.find(name)->second.type;
    if (type == rksl::Type::Int || type == rksl::Type::Bool)
        for (double number : numbers)
            if (number != std::trunc(number) || std::abs(number) > INT32_MAX)
                throw std::runtime_error("uniform '" + std::string(name) + "' needs whole numbers");
    change(id, name, {type, std::move(numbers)});
}
void Shading::set(int64_t id, std::string_view name, int64_t image, bool smooth) {
    if (device && image) device->texture(image);
    change(id, name, {rksl::Type::Sampler2D, {}, image, smooth});
}
void Shading::setTarget(int64_t id, std::string_view name, int64_t image) {
    if (device && image) device->texture(image);
    change(id, name, {rksl::Type::Target, {}, image, false});
}
void Shading::setChannel(int64_t id, std::string_view name, int64_t image,
                         std::string_view components, bool smooth) {
    if (components.empty() || components.size() > 3 ||
        components.find_first_not_of("rgba") != std::string_view::npos)
        throw std::runtime_error("choose one to three of the channels r, g, b and a, not '" +
                                 std::string(components) + "'");
    if (device && image) device->texture(image);
    const auto type = rksl::Type(int(rksl::Type::Channel) + int(components.size()) - 1);
    change(id, name, {type, {}, image, smooth, {}, std::string(components)});
}
void Shading::upload(GLuint cube, int size, const uint8_t* pixels) const {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cube);
    for (GLuint i = 0; i < 6; ++i)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGBA8, size, size, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, pixels + size_t(i) * size_t(size) * size_t(size) * 4);
    for (auto name : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
        glTexParameteri(GL_TEXTURE_CUBE_MAP, name, GL_NEAREST);
    checkGL("uploading a cube");
    device->state.forget();
}
void Shading::setCube(int64_t id, std::string_view name, std::span<const int64_t> images, int size,
                      bool smooth) {
    Value value{rksl::Type::SamplerCube, {}, 0, smooth};
    const auto* uniform = this->uniform(id, name);
    if (!images.empty() && images.size() != 6) throw std::runtime_error("a cube has six images");
    if (device && !images.empty() && uniform && uniform->type == value.type) {
        device->flush();
        value.cube = std::make_shared<Cube>();
        value.cube->size = size;
        for (const auto image : images) {
            const auto pixels = device->pixels(image, size, size);
            value.cube->pixels.insert(value.cube->pixels.end(), pixels.begin(), pixels.end());
        }
        value.cube->texture.emplace();
        upload(*value.cube->texture, size, value.cube->pixels.data());
        if (!device->recoverable) value.cube->pixels = {};
    }
    change(id, name, std::move(value));
}
void Shading::setOwn(int64_t id, std::string_view name, std::vector<double> numbers) {
    auto& instance = get(id);
    if (name.empty()) return each(instance, [](Instance& layer) { layer.own.clear(); });
    for (double number : numbers)
        if (!std::isfinite(float(number)))
            throw std::runtime_error("instance value '" + std::string(name) + "' needs finite numbers");
    bool found = false;
    each(instance, [&](Instance& layer) {
        const auto* wanted = layer.asset->info.instance(name);
        const auto it = layer.own.find(name);
        // An edited shader may no longer have a value that the running game sets.
        if (!wanted && it == layer.own.end()) return;
        found = true;
        if (wanted && numbers.size() != wanted->value.size())
            throw std::runtime_error(layer.asset->file + ": instance value '" + std::string(name) + "' is " +
                                     rksl::name(wanted->type));
        if (it != layer.own.end()) it->second = numbers;
        else layer.own.emplace(name, numbers);
    });
    if (!found)
        throw std::runtime_error(asset(instance).file + ": no instance value '" + std::string(name) + "'");
}
Shading::Own Shading::own(int64_t id) {
    auto& instance = get(id);
    const auto& program = resolve(instance)[0];
    Own result{program.vectors};
    if (!result.vectors) return result;
    for (const auto& item : program.info.instances) {
        if (item.slot < 0) continue;
        const auto& layer = instance.asset ? instance : *instance.layers[size_t(item.layer)];
        const auto it = layer.own.find(item.name);
        const auto& numbers =
            it != layer.own.end() && it->second.size() == item.value.size() ? it->second : item.value;
        std::ranges::transform(numbers, result.values.begin() + item.slot * 4 + item.offset,
                               [](double n) { return float(n); });
    }
    return result;
}

int64_t Shading::createBuffer(int64_t id, std::string_view name, int64_t count) {
    const auto& p = *single(id).asset;
    auto* buffer = p.info.buffer(name);
    if (!buffer && !name.empty())
        throw std::runtime_error(p.file + ": no buffer '" + std::string(name) + "'");
    if (name.empty() && p.info.element.empty() && p.info.buffers.size() == 1)
        buffer = &p.info.buffers[0];
    if (!buffer && p.info.element.empty())
        throw std::runtime_error(p.file +
                                 ": name a buffer, because this shader has none or several");
    if (device) device->activate();
    storages.emplace(nextStorage, std::make_shared<Storage>(
                                      device, buffer ? buffer->layout : p.info.element, count));
    return nextStorage++;
}
Storage& Shading::buffer(int64_t id) const {
    const auto it = storages.find(id);
    if (it == storages.end()) throw std::runtime_error("invalid buffer handle");
    return *it->second;
}
void Shading::freeBuffer(int64_t id) {
    buffer(id);
    if (device) {
        device->activate();
        device->flush();
    }
    // Shaders that read it keep the elements.
    storages.erase(id);
}
namespace {
std::string described(const std::string& kinds) {
    std::string result;
    for (char kind : kinds)
        result += (result.empty() ? "" : ", ") + std::string(kind == 'f'   ? "Float"
                                                             : kind == 'i' ? "Int"
                                                                           : "Bool");
    return result;
}
} // namespace
void Shading::setBuffer(int64_t id, std::string_view name, int64_t source) {
    auto& instance = single(id);
    const auto& p = *instance.asset;
    const auto* wanted = p.info.buffer(name);
    const auto known = instance.buffers.find(name);
    if (!wanted) {
        // An edited shader may be ahead of the running game.
        if (known != instance.buffers.end()) return;
        throw std::runtime_error(p.file + ": no buffer '" + std::string(name) + "'");
    }
    if (source) {
        const auto& kinds = buffer(source).kinds;
        if (kinds != wanted->layout)
            throw std::runtime_error(p.file + ": the elements of '" + wanted->name + "' are (" +
                                     described(wanted->layout) + "), not (" + described(kinds) +
                                     ")");
        if (known != instance.buffers.end() && known->second == storages.at(source)) return;
    }
    flush(instance);
    if (source)
        instance.buffers[wanted->name] = storages.at(source);
    else
        instance.buffers.erase(wanted->name);
}
void Shading::run(int64_t id, int64_t target) {
    require(id, rksl::Kind::Kernel);
    auto& instance = single(id);
    const auto& p = *instance.asset;
    if (p.info.group[0])
        throw std::runtime_error(p.file + " has workgroups. Use dispatch() instead of run()");
    auto& storage = buffer(target);
    if (storage.kinds != p.info.element)
        throw std::runtime_error(p.file + " changes elements of (" + described(p.info.element) +
                                 "), not (" + described(storage.kinds) + ")");
    if (device) {
        device->activate();
        // Earlier shapes show the earlier elements.
        device->flush();
        bind(id);
        storage.run();
        return;
    }
    auto [layer, work] = workload(instance);
    std::vector<std::vector<int32_t>> copies;
    copies.reserve(work.buffers.size());
    for (auto& [name, values] : work.buffers)
        values = copies.emplace_back(values.begin(), values.end());
    rksl::run(layer, work, storage.values());
}
std::pair<rksl::Layer, rksl::Workload> Shading::workload(const Instance& instance) const {
    const auto& p = *instance.asset;
    rksl::Layer layer{&p.info, {}, {}};
    rksl::Workload work;
    for (const auto& [name, value] : instance.values) {
        if (value.type == rksl::Type::Sampler2D || rksl::isChannel(value.type)) {
            if (!value.image) continue;
            work.images[name] = pixels(value.image);
            work.images[name].smooth = value.smooth;
            if (rksl::isChannel(value.type)) layer.channels[name] = {value.channels, 1};
        } else
            work.uniforms[name] = value.numbers;
    }
    for (const auto& option : p.info.options)
        if (const auto it = instance.options.find(option.name);
            it != instance.options.end() && it->second >= option.low && it->second <= option.high)
            layer.options[option.name] = it->second;
    for (const auto& [name, source] : instance.buffers) {
        const auto* wanted = p.info.buffer(name);
        if (!wanted || wanted->layout != source->kinds) continue;
        work.buffers[name] = source->values();
    }
    work.time = time;
    work.delta = delta;
    work.width = width;
    work.height = height;
    return {std::move(layer), std::move(work)};
}
void Shading::dispatch(int64_t id, std::array<int, 3> size) {
    require(id, rksl::Kind::Kernel);
    auto& instance = single(id);
    const auto& p = *instance.asset;
    const auto& group = p.info.group;
    if (!group[0])
        throw std::runtime_error(
            p.file + " changes the elements of a buffer. Use run() instead of dispatch()");
    if (const auto problem = rksl::misfit(group, size, p.info.barriers); !problem.empty())
        throw std::runtime_error(p.file + ": " + problem);
    if (!computes())
        throw std::runtime_error(
            p.file + " needs compute shaders. Call shader.enableCompute() before window(), and "
                     "check shader.supports(\"compute\")");
    std::map<const Storage*, bool> buffers;
    for (const auto& b : p.info.buffers) {
        const auto it = instance.buffers.find(b.name);
        if (it == instance.buffers.end() || it->second->kinds != b.layout) {
            if (b.mutates)
                throw std::runtime_error(p.file + ": give the kernel the buffer '" + b.name + "'");
            continue;
        }
        const auto [seen, fresh] = buffers.emplace(it->second.get(), b.mutates);
        if (!fresh && (seen->second || b.mutates))
            throw std::runtime_error(p.file + ": '" + b.name +
                                     "' is a buffer that the kernel uses twice and changes");
    }
    std::map<int64_t, bool> images;
    for (const auto& u : p.info.uniforms) {
        const bool target = u.type == rksl::Type::Target;
        const auto it = instance.values.find(u.name);
        const auto image = it == instance.values.end() ? 0 : it->second.image;
        if (!image && target)
            throw std::runtime_error(p.file + ": give the kernel the image '" + u.name + "'");
        if (!image) continue;
        const auto [seen, fresh] = images.emplace(image, target);
        if (!fresh && (seen->second || target))
            throw std::runtime_error(p.file + ": '" + u.name +
                                     "' is an image that the kernel uses twice and changes");
    }
    if (!device) {
        auto [layer, work] = workload(instance);
        std::map<std::string, std::pair<int64_t, std::vector<uint8_t>>> written;
        for (const auto& u : p.info.uniforms) {
            if (u.type != rksl::Type::Target) continue;
            const auto image = instance.values.at(u.name).image;
            const auto from = pixels(image);
            auto& [handle, rgba] = written[u.name];
            handle = image;
            rgba.assign(from.rgba, from.rgba + size_t(from.width) * size_t(from.height) * 4);
            work.targets[u.name] = {from.width, from.height, rgba.data()};
        }
        rksl::dispatch(layer, work, size);
        for (const auto& [name, item] : written)
            keep(item.first, item.second);
        return;
    }
    device->activate();
    // Earlier shapes show the earlier elements and pixels.
    device->flush();
    GLuint unit = 0;
    const auto& passes = resolve(instance);
    for (const auto& u : passes[0].info.uniforms)
        if (u.type == rksl::Type::Target && u.fragment) {
            const auto image = instance.values.at(u.name).image;
            const auto from = pixels(image);
            device->bindTarget(unit++, image, from.width, from.height);
        }
    auto& to = bind(id).main;
    glUniform3i(to.size, size[0], size[1], size[2]);
    std::array<int, 3> groups;
    for (size_t i = 0; i < 3; ++i)
        groups[i] = (size[i] + group[i] - 1) / group[i];
    device->dispatch(groups);
}
void Shading::requireMany(int64_t id) {
    require(id, asset(get(id)).info.kind == rksl::Kind::Surface ? rksl::Kind::Surface
                                                                : rksl::Kind::Sprite);
    if (!resolve(get(id))[0].info.many)
        throw std::runtime_error(
            asset(get(id)).file +
            ": every copy would land in one place. Move them with engine.instance");
}

Shading::Program& Shading::bind(int64_t id, Stage stage, size_t pass) {
    using rksl::Type;
    auto& instance = get(id);
    auto& p = resolve(instance).at(pass);
    auto& state = device->state;
    if (!samplers) samplers.emplace();
    if (stage == Stage::Rich && !p.rich.gl) prepare(p, stage);
    auto& to = stage == Stage::Depth ? p.depth : stage == Stage::Rich ? p.rich : p.main;
    state.use(*to.gl);
    if (to.time >= 0 || to.delta >= 0 || to.canvas >= 0) {
        if (std::exchange(to.tick, tick) != tick) {
            glUniform1f(to.time, time);
            glUniform1f(to.delta, delta);
        }
        const bool resized = to.width != device->width || to.height != device->height;
        to.width = device->width;
        to.height = device->height;
        if (resized) glUniform2f(to.canvas, float(to.width), float(to.height));
    }
    std::vector<uint64_t>& applied = to.applied;
    bool stale = false;
    size_t count = 0;
    each(instance, [&](Instance& layer) {
        if (applied.size() <= count) applied.push_back(0);
        stale |= std::exchange(applied[count++], layer.revision) != layer.revision;
    });
    // Making an image of a buffer uses the units.
    std::vector<std::pair<Storage*, int>> views;
    for (const auto& wanted : p.info.buffers) {
        if (!wanted.vertex && !wanted.fragment) continue;
        const auto& buffers =
            (instance.asset ? instance : *instance.layers[size_t(wanted.layer)]).buffers;
        const auto it = buffers.find(wanted.name);
        if (it != buffers.end() && it->second->kinds == wanted.layout) {
            views.emplace_back(it->second.get(), it->second->count);
        } else {
            if (!noElements) noElements.emplace(device, "i", 1);
            views.emplace_back(&*noElements, 0);
        }
        if (!p.info.group[0]) views.back().first->view();
    }
    GLuint unit = firstUnit;
    std::vector<GLfloat> data;
    for (size_t i = 0; i < p.info.uniforms.size(); ++i) {
        const auto& uniform = p.info.uniforms[i];
        if (!uniform.vertex && !uniform.fragment) continue;
        const auto& values = (instance.asset ? instance : *instance.layers[size_t(uniform.layer)]).values;
        const auto found = values.find(uniform.name);
        const auto* value = found != values.end() && found->second.type == uniform.type &&
                                    (rksl::isSampler(uniform.type) ||
                                     found->second.numbers.size() == uniform.value.size())
                                ? &found->second
                                : nullptr;
        if (uniform.type == Type::Sampler2D || rksl::isChannel(uniform.type)) {
            state.sampler(unit, value && value->smooth ? samplers->smooth : samplers->sharp);
            state.texture(unit++, value && value->image ? device->texture(value->image) : device->white());
            continue;
        }
        if (uniform.type == Type::SamplerCube) {
            auto* cube = value ? value->cube.get() : nullptr;
            if (cube && !cube->texture) {
                cube->texture.emplace();
                upload(*cube->texture, cube->size, cube->pixels.data());
                state.use(*to.gl);
            }
            if (!cube && !whiteCube) {
                whiteCube.emplace();
                const std::vector<uint8_t> white(24, 255);
                upload(*whiteCube, 1, white.data());
                state.use(*to.gl);
            }
            state.sampler(unit, value && value->smooth ? samplers->smooth : samplers->sharp);
            state.cube(unit++, cube ? *cube->texture : *whiteCube);
            continue;
        }
        const auto at = to.locations[i];
        if (!stale || at < 0) continue;
        const auto& numbers = value ? value->numbers : uniform.value;
        const auto size = GLsizei(std::max(1, uniform.count));
        if (uniform.type == Type::Bool || uniform.type == Type::Int) {
            const std::vector<GLint> whole(numbers.begin(), numbers.end());
            glUniform1iv(at, size, whole.data());
            continue;
        }
        data.assign(numbers.begin(), numbers.end());
        switch (uniform.type) {
        case Type::Float: glUniform1fv(at, size, data.data()); break;
        case Type::Vec2: glUniform2fv(at, size, data.data()); break;
        case Type::Vec3: glUniform3fv(at, size, data.data()); break;
        case Type::Vec4: glUniform4fv(at, size, data.data()); break;
        case Type::Mat2: glUniformMatrix2fv(at, size, GL_FALSE, data.data()); break;
        case Type::Mat3: glUniformMatrix3fv(at, size, GL_FALSE, data.data()); break;
        case Type::Mat4: glUniformMatrix4fv(at, size, GL_FALSE, data.data()); break;
        default: break;
        }
    }
    size_t view = 0;
    for (size_t i = 0; i < p.info.buffers.size(); ++i) {
        const auto& wanted = p.info.buffers[i];
        if (!wanted.vertex && !wanted.fragment) continue;
        if (p.info.group[0]) {
            glBindBufferBase(0x90D2 /* GL_SHADER_STORAGE_BUFFER */, GLuint(view),
                             views[view].first->shared());
        } else {
            state.sampler(unit, samplers->sharp);
            state.texture(unit++, views[view].first->view());
        }
        glUniform1i(to.buffers[i].second, views[view++].second);
    }
    return p;
}
} // namespace castrel
