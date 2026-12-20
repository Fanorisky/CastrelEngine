#pragma once
#include "clouds.hpp"
#include "collide.hpp"
#include "model.hpp"
#include "shadows.hpp"
#include <map>
#include <memory>
#include <optional>
#include <unordered_map>

namespace rook {
class Raster;
}

namespace castrel {
struct Camera {
    Vec3 eye, target;
    float fov, nearPlane, farPlane;
    float orthoHeight = 0;
};
// How the light of a scene turns into a picture, on the GPU.
struct Lens {
    bool hdr = false;
    int curve = 0;
    float exposure = 1, bloom = 0, threshold = 1;
    // Darkens corners within a radius, and adds what a shiny surface reflects of the picture.
    float occlusion = 0, occlusionRadius = 0.5f, mirror = 0;
};
struct Sky {
    Vec3 sun, light;
    float intensity, ambient;
    Vec3 zenith, horizon;
    float fog, shadowRadius;
    int shadowSize;
    bool background;
    int64_t panorama = 0;
    float fogStart = 0, fogEnd = 0;
    float shadowBias = 0.35f;
    Lens lens{};
    // 0 reads textures at full size, 1 shrinks them with the distance, more adds slanted samples.
    int filtering = 0;
    // How strongly surfaces reflect the sky. Zero uses the ambient light.
    float reflections = 0;
    int cascades = 1, lampSize = 512;
};
struct Light {
    Vec3 position;
    float radius;
    Vec3 color;
    float power;
    Vec3 direction{};
    float outer = -1, inner = -1;
    bool casts = false;
    // Half of the sides of a panel, which shines along cross(up, right).
    Vec3 right{}, up{};
    bool panel() const { return right.dot(right) > 0; }
};
struct Pose {
    Vec3 position, rotation, scale;
};

struct Instance {
    Matrix model;
    Vec3 albedo;
    float emission;
    float roughness, metallic, repeat;
    Vec3 emissive;
    float opacity;
    float cutoff, normalScale, occlusionStrength;
};
enum class Pass { Color, Albedo, Normal, Depth, MaterialId };
struct GpuMesh {
    Layout layout;
    Buffer vertices, indices, influences;
    bool skinned = false;
    GLsizei count;
    GpuMesh(const Geometry&, GLuint instances, GLuint own);
    void update(const std::vector<Vertex>&) const;
};
struct Mesh {
    Sphere bounds;
    std::unique_ptr<GpuMesh> gpu;
    std::unique_ptr<Geometry> cpu;
    // Finds triangles quickly. Built with the first question.
    std::unique_ptr<Tree> tree;
    // Around the vertices that each joint moves, before it moves them.
    std::vector<std::pair<size_t, Sphere>> reach;
    // The vertices with these weights of the shapes, before a skin moves them.
    std::vector<Vertex> shaped;
    std::vector<float> weights;
};
// One clip of a pose. Those without a node share the whole model by weight. The others cover a node and
// what hangs on it.
struct Layer {
    std::string clip;
    float time = 0, weight = 1;
    int node = -1;
};
// The clips of another model with the same names for its nodes.
struct Lent {
    int64_t source;
    std::shared_ptr<const Motion> motion;
    std::vector<ModelNode> nodes;
    // The node of this model for each one there, or -1.
    std::vector<int> to;
};
// Bones that follow the movement of a model like hair or a tail.
struct Swing {
    std::vector<size_t> bones;
    std::vector<Vec3> tips, speeds;
};
struct Model {
    uint64_t references = 1;
    std::vector<std::shared_ptr<Mesh>> meshes;
    std::vector<int64_t> textures;
    std::vector<Part> parts;
    std::vector<ModelNode> nodes;
    std::shared_ptr<const Motion> motion;
    // The transform of every node inside the model.
    std::vector<Matrix> places;
    Sphere bounds;
    // The model whose meshes and textures this copy uses, or zero.
    int64_t source = 0;
    // Models whose textures a merged one uses.
    std::vector<int64_t> holds{};
    std::vector<Layer> stance{};
    std::vector<Lent> lent{};
    std::map<std::string, float, std::less<>> shapes{};
    // Turned after the clips, and placed by a swing instead of a clip.
    std::map<size_t, Matrix> turned{}, swung{};
    std::vector<Swing> swings{};
    bool moved = false;
    // The joints of each skin, and where a frame keeps them for the graphics card.
    std::vector<std::vector<Matrix>> joints{};
    std::vector<int> bones{};
    uint64_t bonesFrame = 0;
    // Whether the vertices on the processor are those of an earlier pose.
    bool stale = false;
};
struct Maps {
    int64_t shader;
    int64_t base, surface, normal, emission, occlusion;
    int alphaMode;
    bool wireframe, unlit, nearest, mirrored;
    Rules rules;
    auto operator<=>(const Maps&) const = default;
};
struct Draw {
    const Mesh* mesh;
    int64_t id;
    size_t part;
    Maps maps;
    bool visible;
    // One bit for each sun cascade and then for each tile of the lamps.
    uint32_t shadow;
    float distance;
    Instance instance;
    // The values of a shader for this object in the list of the view.
    int own = -1;
    // How many copies the shader places, or zero for one object.
    int many = 0;
    // The outline in the list of the view.
    int contour = -1;
};
struct Contour {
    Vec3 color;
    float width;
    bool onTop;
};
// A line of the scene with its thickness in units of the canvas.
struct Segment {
    Vec3 from, to;
    std::array<float, 4> color;
    float width;
};
struct RayHit {
    float distance;
    Vec3 point, normal;
    float u, v;
    size_t part;
};
struct View {
    Camera camera;
    Sky sky;
    Matrix view, projection;
    std::array<Matrix, maxCascades> suns;
    std::array<float, maxCascades> sunBias{};
    std::vector<Matrix> tiles;
    // The first tile of each light, or -1, and the scale of a cone.
    std::vector<std::pair<int, float>> lamps;
    std::shared_ptr<const std::vector<uint16_t>> panorama;
    int panoramaWidth = 0, panoramaHeight = 0;
    std::vector<Contour> contours;
    std::vector<Light> lights;
    std::vector<Draw> draws;
    std::vector<std::array<float, 16>> own;
    // Three rows for each joint of the skins in the picture.
    std::vector<std::array<float, 12>> bones;
    // Hidden behind objects, and in front of everything.
    std::vector<Segment> lines, marks;
    std::vector<CloudDraw> clouds;
    // Triangles of trails, and those that add their light.
    std::array<std::vector<RibbonVertex>, 2> ribbons;
    // Boxes that something may hide.
    std::vector<std::pair<int64_t, Matrix>> veils;
    Pass pass = Pass::Color;
    bool nearest = false;
};

class Pipeline;
class Scene {
    Device* device;
    SDL_Surface* surface;
    SDL_Renderer* renderer;
    rook::Raster& raster;
    Canvas& canvas;
    std::unique_ptr<Pipeline> pipeline;
    std::unordered_map<int64_t, Model> models;
    int64_t next = 0;
    View frame;
    std::optional<Frustum> cameraVolume;
    std::vector<Frustum> sunVolumes, lampVolumes;
    uint32_t shadows(const Material&, const Sphere&) const;
    int64_t nextVeil = 0;
    int veiled = 0;
    int contour = -1;
    std::vector<int> outerContours;
    bool active = false;
    std::vector<Matrix> transforms;
    std::optional<Mesh> particle;
    int copies = 0;
    std::unordered_map<int64_t, std::shared_ptr<Cloud>> clouds;
    int64_t nextCloud = 1;

    void preview();
    void previewRibbons();
    void previewLines(const std::vector<Segment>&, bool hidden);
    const Tree& tree(const Mesh&, bool moving, std::optional<Tree>& temporary) const;
    void requirePass() const;
    void disguise();
    void queue(int64_t handle, size_t part, const Mesh&, const Sphere& bounds, const Matrix&, const Material&,
               int bones = 0);
    void clearTextures(Model&);
    void store(Mesh&, Geometry);
    // The first number of the materials that the next objects show in Pass::MaterialId.
    int64_t look = 0;
    Model& find(int64_t handle);
    uint64_t frames = 1;
    void separate(Model&);
    // Whether the graphics card moves the vertices of a part.
    bool light(const Model&, const Part&) const;
    std::vector<Matrix> stand(const Model&, std::vector<std::vector<float>>* weights) const;
    void settle(Model&);
    void reshape(Mesh& own, const Mesh& rest, const std::vector<float>& weights);
    // Moves the vertices on the processor, which rays and exact bounds need.
    void bend(Model&);
    void measure(Model&);
    int boneRow(Model&, size_t skin);
    Model copy(int64_t handle);
    Model& rigged(int64_t handle);
    Lent lend(const Model& to, int64_t from);
    static std::pair<const Clip*, const Lent*> clip(const Model&, std::string_view name);
    size_t nodeOf(const Model&, int64_t node) const;

  public:
    void retarget(SDL_Surface* pixels, SDL_Renderer* software) {
        surface = pixels;
        renderer = software;
    }
    Scene(Device*, SDL_Surface*, SDL_Renderer*, rook::Raster&, Canvas&);
    ~Scene();
    // Upload every mesh again after the device recovered from a lost context.
    void restore();
    int64_t upload(Geometry, int64_t replace = 0);
    int64_t upload(ModelData, int64_t replace = 0);
    // Keeps the buffers when only the vertices of a mesh change.
    int64_t make(Geometry, int64_t replace);
    // The first triangle of a placed model on a ray whose direction sets the unit of distance.
    std::optional<RayHit> cast(int64_t handle, const Matrix&, Vec3 origin, Vec3 direction, float limit);
    // The nearest place on a placed model within a radius.
    std::optional<RayHit> touch(int64_t handle, const Matrix&, Vec3 center, float radius);
    void lines(std::span<const double> items, float width, float alpha, bool onTop);
    int64_t makeCloud(int64_t capacity);
    Cloud& cloud(int64_t id);
    void releaseCloud(int64_t id);
    // The curves are rows of a place from 0 to 1 with a size, or with a color and its alpha.
    void drawCloud(int64_t id, CloudDraw settings, std::span<const double> sizes, std::span<const double> colors,
                   bool local);
    // Each point is a place, half a width, a color and its alpha.
    void ribbon(std::span<const double> points, bool additive);
    int64_t primitive(int64_t kind, int64_t segments, int64_t rings, double radius);
    const Model& model(int64_t handle);
    // A copy with its own pose. It keeps the original alive.
    int64_t rig(int64_t handle);
    void pose(int64_t handle, std::vector<Layer>);
    // Adds the clips of a model whose nodes have the same names.
    std::vector<float> decal(int64_t handle, const Matrix& place, const Matrix& group, Vec3 point, Vec3 normal, float turn,
                             Vec3 size);
    int64_t merge(std::span<const int64_t> handles, std::span<const Matrix> places);
    // Objects until unveil() only cast shadows while something hides the box. Returns the number of the
    // box, which is negative then.
    int64_t veil(int64_t id, Vec3 low, Vec3 high);
    void unveil();
    void learn(int64_t handle, int64_t from);
    // The clips of a model and those it learned.
    std::vector<const Clip*> clips(int64_t handle);
    std::vector<std::string> shapes(int64_t handle);
    void shape(int64_t handle, const std::string& name, float weight);
    void turn(int64_t handle, int64_t node, Vec3 angles);
    int64_t swing(int64_t handle, int64_t node);
    void sway(int64_t handle, int64_t swing, const Matrix& place, float dt, std::span<const double> settings);
    // The model with vertices and bounds that fit its pose exactly.
    const Model& exact(int64_t handle);
    Sphere partBounds(int64_t handle, size_t part);
    void show(int64_t handle, size_t part, bool visible);
    void filter(int64_t handle, bool nearest);
    void only(Pass, bool nearest);
    void number(int64_t first) { look = first; }
    // Draws an outline around the next objects, until a width of zero returns to the one before.
    void outline(Vec3 color, float width, bool onTop);
    void retain(int64_t handle);
    void release(int64_t handle);
    bool drawing() const { return active; }
    bool ranged();
    void begin(const Camera&, const Sky&);
    void illuminate(const Light&);
    // Each copy takes a position, a rotation, a scale and a tint.
    static constexpr size_t copyStride = 10;
    void each(int64_t handle, std::span<const double> items, const Material&);
    float push(const Pose&);
    void pop();
    // The next objects are copies that their shader places. Zero ends that.
    void many(int count);
    const Matrix& current() const;
    void billboard(Vec3 position, float size, const Material&);
    void submit(int64_t handle, const Pose&, const Material&);
    void drawModel(int64_t handle, const Pose&);
    void draw(int64_t handle, const Matrix&, const Material* overrideMaterial,
              bool wireframe = false);
    void end();
    RenderStats previewStats{};
};
} // namespace castrel
