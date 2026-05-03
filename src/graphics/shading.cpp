#include "shading.hpp"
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
void Shading::open(Device* gpu) {
    device = gpu;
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
    device->activate();
    const auto& source = p.info.source(nativeProfile());
    const char* engine = p.info.kind == rksl::Kind::Sprite    ? "atlas"
                         : p.info.kind == rksl::Kind::Surface ? "baseMap"
                                                              : "source";
    auto prepare = [&](Linked& to, const std::string& fragment) {
        to = {};
        to.gl.emplace(source.vertex.c_str(), fragment.c_str());
        to.gl->use();
        // A driver may drop what a stage does not need.
        auto find = [&](const char* name) { return glGetUniformLocation(to.gl->name(), name); };
        glUniform1i(find(engine), 0);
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
    };
    try {
        prepare(p.main, source.fragment);
        if (!source.depth.empty()) prepare(p.depth, source.depth);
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
            if (it == layer->values.end() || it->second.type != uniform.type || !it->second.image) continue;
            const auto& value = it->second;
            const int image =
                images.try_emplace({value.image, value.smooth}, int(images.size()) + 1).first->second;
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
    for (auto& [key, entry] : cache)
        for (auto& pass : *entry.passes)
            link(pass);
}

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
        throw std::runtime_error(p.file + " is a " + rksl::name(p.info.kind) + " shader, not a " +
                                 rksl::name(kind) + " shader");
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
            old.smooth == value.smooth && old.channels == value.channels && !old.cube && !value.cube)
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
void Shading::setChannel(int64_t id, std::string_view name, int64_t image, std::string_view components,
                         bool smooth) {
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

Shading::Program& Shading::bind(int64_t id, bool depth, size_t pass) {
    using rksl::Type;
    auto& instance = get(id);
    auto& p = resolve(instance).at(pass);
    auto& state = device->state;
    if (!samplers) samplers.emplace();
    auto& to = depth ? p.depth : p.main;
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
    return p;
}
} // namespace castrel
