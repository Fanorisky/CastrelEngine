#pragma once
#include "geometry.hpp"
#include "gl.hpp"
#include <memory>
#include <optional>
#include <span>

namespace castrel {
struct View;

// Particles that the graphics card moves. Each keeps how it started, and its place follows from
// its age, so a frame only sends the ones that are new.
class Cloud {
  public:
    struct Spark {
        Vec3 origin;
        float birth;
        Vec3 velocity;
        float life;
        float scale, chance, angle, spin;
    };
    explicit Cloud(size_t capacity) : sparks(capacity) {}
    // Eleven numbers for each: a place, a velocity, a lifetime, a scale, a number from 0 to 1, an
    // angle and a spin. The oldest particles make room.
    static constexpr size_t stride = 11;
    void emit(std::span<const double> items, double time);
    size_t alive(double time) const;
    void forget() { gpu.reset(); }

    std::vector<Spark> sparks;
    // Births count from here, to stay exact in long games.
    double epoch = 0;
    size_t next = 0, used = 0;
    double last = -1;

  private:
    friend class Clouds;
    struct Store {
        Layout layout;
        Buffer data;
    };
    mutable std::optional<Store> gpu;
    // The part that changed since the last frame, which can go around the end.
    mutable size_t changedFrom = 0, changed = 0;
};
struct CloudDraw {
    std::shared_ptr<const Cloud> cloud;
    Matrix place;
    double time;
    Vec3 gravity;
    float drag, size, brightness, stretch;
    int64_t image;
    int columns, rows, frames;
    float speed;
    bool additive;
    static constexpr size_t stops = 8;
    int sizeCount, colorCount;
    std::array<std::array<float, 2>, stops> sizes;
    std::array<float, stops> places;
    std::array<std::array<float, 4>, stops> colors;

    // Where a particle is after its age, and how fast it is then.
    void at(const Cloud::Spark&, float age, Vec3& position, Vec3& velocity) const;
    float sizeAt(float t) const;
    std::array<float, 4> colorAt(float t) const;
};
struct RibbonVertex {
    Vec3 position;
    std::array<float, 4> color;
};

class Clouds {
    Device& device;
    struct Common {
        GLint matrix, eye, horizon, fog, fogRange, film;
        explicit Common(const Program&);
        void set(const View&, int exposing) const;
    };
    struct Swarm {
        Program program;
        Common common;
        GLint place, right, up, time, gravity, drag, size, brightness, stretch, grid, speed, sizes,
            places, colors, counts, textured;
        Swarm();
    };
    struct Ribbon {
        Program program;
        Common common;
        Layout layout;
        Buffer data;
        Ribbon();
    };
    std::optional<Swarm> swarm;
    std::optional<Ribbon> ribbon;
    void ready(bool additive);

  public:
    explicit Clouds(Device& d) : device(d) {}
    void draw(const View&, int exposing);
};
} // namespace castrel
