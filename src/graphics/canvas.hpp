#pragma once
#include "blocks.hpp"
#include "layers.hpp"
#include <map>
#include <optional>
#include <cmath>
#include <memory>
#include <utility>

namespace castrel {
struct Bitmap {
    int width = 0, height = 0;
    std::vector<uint8_t> pixels;
    // Red, green and blue as 16-bit floating point light, for images with a high dynamic range.
    std::shared_ptr<const std::vector<uint16_t>> light{};
    // The image in a form for the graphics card. Then there are no pixels.
    std::shared_ptr<const Packed> packed{};
    bool deep = false; // Whether 3D draws it.
};

using SoftwareTexture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;

struct Sprite : Bitmap {
    SoftwareTexture texture{nullptr, SDL_DestroyTexture};
};

struct Point2 {
    double x, y;
};

struct Affine {
    double a = 1, b = 0, c = 0, d = 1, x = 0, y = 0;
    Point2 apply(Point2 p) const { return {a * p.x + c * p.y + x, b * p.x + d * p.y + y}; }
    Affine compose(Affine local) const;
};

// Whether a place lies inside the outlines of a path.
bool inPath(std::span<const double> commands, Point2 at);
class Canvas {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    Surface read(const SDL_Rect& area) const;
    // One color of a pixel over another, with whole numbers up to 255.
    static uint8_t blended(int mode, int below, int color, int alpha);
    struct State {
        Affine transform;
        SDL_Rect clip{-1, -1, -1, -1};
        // Where the rectangles of clips lie, inside of a view.
        std::optional<Affine> view;
        int blend = 1;
        double opacity = 1;
        uint32_t color = 0xffffff;
        int64_t shader = 0;
    };
    State state;
    std::vector<State> stack;
    std::vector<Sprite> images;
    Device* gpu = nullptr;
    SDL_Renderer* renderer = nullptr;
    int width = 0, height = 0;
    std::vector<SDL_Vertex> buffer, softened;
    std::span<const SDL_Vertex> varied(std::span<const SDL_Vertex> vertices);
    struct Gradient {
        std::vector<double> key;
        int64_t image = 0;
        uint64_t used = 0;
    };
    std::vector<Gradient> gradients;
    std::vector<int64_t> filtered;
    float edgeOfLetters = 0;
    uint64_t gradientClock = 0;
    int64_t gradient(bool round, std::span<const double> stops);
    // Small shapes of smooth interfaces, drawn once with fine edges and kept like letters.
    struct Stamp {
        size_t page = 0;
        SDL_Rect place{};
        int left = 0, top = 0;
    };
    struct Sheet {
        Bitmap picture;
        int64_t image = 0;
        int x = 1, y = 1, row = 0;
    };
    std::vector<Sheet> sheets;
    std::map<std::vector<double>, Stamp> stamps;
    bool stamp(std::span<const double> commands, double thickness, std::span<const Point2> points,
               uint32_t rgb, double alpha);
    // What fills a shape: texture coordinates for each place, and where to look them up.
    struct Fill {
        int kind;
        double u0, ux, uy, v0, vx, vy;
        int64_t image;
    };
    void mix(std::span<const SDL_Vertex> vertices, SDL_Texture* texture, const Fill* fill = nullptr);
    uint32_t dye(uint32_t rgb) const;
    // Shapes since a push that meet again as one picture.
    struct Group {
        size_t depth;
        State outer;
        std::vector<double> filters;
        double left = 1e30, top = 1e30, right = -1e30, bottom = -1e30;
        SoftwareTexture texture{nullptr, SDL_DestroyTexture};
        SDL_Texture* below = nullptr;
        // A single image under color filters needs no picture of its own, so wait for a second shape.
        bool waits = false;
        struct Held {
            castrel::Quad quad;
            int64_t image;
            SDL_Rect clip;
        };
        std::optional<Held> held;
    };
    std::vector<Group> groups;
    // Opens the pictures of all groups that still wait.
    void settle();
    std::unique_ptr<Layers> layers;
    void finishGroup();
    void blendGroup(filter::Pixels&, const State& outer);
    void touch(double x, double y) {
        auto& g = groups.back();
        g.left = std::min(g.left, x);
        g.top = std::min(g.top, y);
        g.right = std::max(g.right, x);
        g.bottom = std::max(g.bottom, y);
    }
    SoftwareTexture createTexture(SDL_Renderer* software, const Sprite& sprite) const;
    SDL_Vertex vertex(Point2 point, SDL_FColor color, float u = 0, float v = 0) const;
    SDL_FColor tint(uint32_t rgb, double alpha) const;
    void triangles(std::span<const SDL_Vertex> vertices, int64_t handle = 0);

  public:
    uint64_t calls = 0, triangleCount = 0, uploads = 0, uploadBytes = 0;
    double cameraX = 0, cameraY = 0;
    void open(Device* device, SDL_Renderer* software, int width, int height);
    // Rebuild software textures for a new renderer, before the old one goes away.
    void resize(SDL_Renderer* software, int width, int height);
    // Upload every image again after the device recovered from a lost context.
    void restore();
    int64_t upload(Bitmap bitmap, int64_t replace = 0);
    // Shows rows of opaque RGBA in an image that changes in every frame, or in a new one.
    int64_t stream(int64_t handle, int width, int height, const uint8_t* rgba);
    int64_t streamTexture(int64_t handle, int width, int height, uint32_t name);
    void update(int64_t handle, const Bitmap& bitmap, SDL_Rect area);
    void release(int64_t handle);
    const Sprite& image(int64_t handle) const;
    bool active() const {
        return !stack.empty() || state.blend != 1 || state.opacity != 1 || state.clip.w >= 0 ||
               state.shader || state.color != 0xffffff;
    }
    // Draws on top of the screen, whatever the game has set or left on the stack.
    template <typename Draw> void overlay(Draw draw) {
        const auto own = std::exchange(state, {});
        auto saved = std::exchange(stack, {});
        const double x = std::exchange(cameraX, 0), y = std::exchange(cameraY, 0);
        draw();
        state = own;
        stack = std::move(saved);
        cameraX = x;
        cameraY = y;
    }
    // What follows becomes one picture until the matching pop, and then goes through filters.
    void group(std::span<const double> filters);
    bool grouped() const { return !groups.empty(); }
    void touchAll() {
        if (groups.empty()) return;
        settle();
        touch(0, 0);
        touch(width, height);
    }
    void push(Affine local = {});
    void pop();
    void view(double x, double y, double zoom);
    void clip(double x, double y, double w, double h);
    void blend(int64_t mode);
    void opacity(double alpha);
    // Adds to what is set already, unlike opacity() and blend(). Mode zero keeps the current one.
    void inherit(double alpha, uint32_t rgb, int64_t mode);
    // The next images hold distances to the outline of letters, which are filled from this value.
    // Zero returns to usual images.
    void letters(float edge) { edgeOfLetters = edge; }
    bool shapesLetters() const { return gpu && !state.shader; }
    // Filters an image that is drawn larger or smaller.
    void smooth(int64_t handle);
    int64_t memory() const;
    void steps(int64_t bytes);
    void limit(int64_t side);
    // How much larger the current transform draws.
    double magnification() const {
        const auto& t = state.transform;
        return std::sqrt(std::abs(t.a * t.d - t.b * t.c));
    }
    void shader(int64_t instance) { state.shader = instance; }
    int64_t shader() const { return state.shader; }
    // Pixels for each unit of the canvas.
    double density() const { return gpu ? gpu->density() : 1; }
    // Letters take whole pixels of the window, for canvases as large as the window.
    bool aligned = false;
    bool uiPixels = false, snap = true, curves = false;
    bool staticUI() const {
        const auto& t = state.transform;
        return uiPixels && !cameraX && !cameraY && !t.x && !t.y &&
               t.a == 1 && t.b == 0 && t.c == 0 && t.d == 1;
    }
    bool alignsLetters() const {
        const auto& t = state.transform;
        if (uiPixels) return snap && staticUI();
        return aligned && gpu && t.a == 1 && t.b == 0 && t.c == 0 && t.d == 1;
    }
    // The nearest place that starts a pixel.
    Point2 onPixel(double x, double y) const {
        const auto& t = state.transform;
        const double across = double(gpu->wide) / gpu->width, down = double(gpu->high) / gpu->height;
        return {std::round((x + t.x) * across) / across - t.x, std::round((y + t.y) * down) / down - t.y};
    }
    void quad(const std::array<Point2, 4>& corners, uint32_t rgb, double alpha, int64_t handle = 0,
              float u0 = 0, float v0 = 0, float u1 = 0, float v1 = 0, float radius = 0);
    void rect(double x, double y, double w, double h, double radius, uint32_t rgb, double alpha);
    // Commands: 0 move, 1 line, 2 and 3 curves, 4 arc, 5 close. A thickness of zero fills.
    void path(std::span<const double> commands, double thickness, uint32_t rgb, double alpha,
              std::span<const double> paint);
    void segment(Point2 from, Point2 to, double thickness, uint32_t rgb, double alpha);
    // One local unit is one tile pixel, starting at the given position.
    void tiles(TileWindow& window, const TileGrid& grid, double x, double y);
    // Copies of an image around the origin, which the shader moves to their places.
    void many(int64_t shader, int64_t handle, int count, double w, double h, uint32_t rgb,
              double alpha);
    void polygon(std::span<const Point2> points, uint32_t rgb, double alpha);
    // Each sprite takes x, y, rotation, two scales, the index of its region, its tint and alpha.
    static constexpr size_t spriteStride = 8;
    void sprites(int64_t handle, std::span<const double> items, std::span<const int64_t> regions,
                 double pivotX, double pivotY);
    void sprite(int64_t handle, SDL_Rect source, double x, double y, double w, double h,
                double rotation, double pivotX, double pivotY, bool flipX, bool flipY, uint32_t rgb,
                double alpha, bool glyph = false);
};
} // namespace castrel
