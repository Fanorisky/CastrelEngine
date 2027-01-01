#include "canvas.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace castrel {
namespace {
constexpr size_t pointLimit = 65536;

double cross(Point2 a, Point2 b, Point2 c) {
    return (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
}
bool same(Point2 a, Point2 b) {
    return std::abs(a.x - b.x) < 1e-9 && std::abs(a.y - b.y) < 1e-9;
}

struct Outline {
    std::vector<Point2> points;
    bool closed = false;
};

class Flattener {
    std::span<const double> data;
    double detail;
    std::vector<Outline> result;
    size_t total = 0;

    double take(size_t& at) const {
        if (at >= data.size()) throw std::runtime_error("incomplete path");
        const double value = data[at++];
        if (!(std::abs(value) <= 1e7)) throw std::runtime_error("path coordinate outside range");
        return value;
    }
    void add(Point2 p) {
        if (++total > pointLimit) throw std::runtime_error("path has too many points");
        auto& points = result.back().points;
        if (points.empty() || !same(points.back(), p)) points.push_back(p);
    }
    Point2 pen() const {
        if (result.empty() || result.back().points.empty())
            throw std::runtime_error("a path starts with moveTo");
        return result.back().points.back();
    }
    // Continues after close() from where the closed outline began.
    void open() {
        if (result.empty() || !result.back().closed) return;
        const auto start = result.back().points.front();
        result.push_back({});
        add(start);
    }
    int steps(double length) const {
        return int(std::clamp(std::ceil(std::sqrt(length * detail) * 2.2), 2., 512.));
    }

  public:
    Flattener(std::span<const double> d, double scale) : data(d), detail(scale) {}
    std::vector<Outline> run() {
        for (size_t at = 0; at < data.size();) {
            const int kind = int(data[at++]);
            if (kind == 0) {
                const double x = take(at), y = take(at);
                result.push_back({});
                add({x, y});
            } else if (kind == 1) {
                const double x = take(at), y = take(at);
                open();
                pen();
                add({x, y});
            } else if (kind == 2 || kind == 3) {
                open();
                const auto a = pen();
                Point2 b{take(at), take(at)}, c{take(at), take(at)}, d = c;
                if (kind == 2) {
                    const auto q = b;
                    b = {a.x + (q.x - a.x) * 2 / 3, a.y + (q.y - a.y) * 2 / 3};
                    c = {d.x + (q.x - d.x) * 2 / 3, d.y + (q.y - d.y) * 2 / 3};
                } else {
                    d = {take(at), take(at)};
                }
                const int count = steps(std::hypot(b.x - a.x, b.y - a.y) +
                                        std::hypot(c.x - b.x, c.y - b.y) +
                                        std::hypot(d.x - c.x, d.y - c.y));
                for (int i = 1; i <= count; ++i) {
                    const double t = double(i) / count, s = 1 - t;
                    const double p = s * s * s, q = 3 * s * s * t, r = 3 * s * t * t, u = t * t * t;
                    add({p * a.x + q * b.x + r * c.x + u * d.x,
                         p * a.y + q * b.y + r * c.y + u * d.y});
                }
            } else if (kind == 4) {
                const double x = take(at), y = take(at), rx = take(at), ry = take(at),
                             from = take(at), to = take(at);
                if (rx < 0 || ry < 0) throw std::runtime_error("negative radius");
                open();
                if (result.empty()) result.push_back({});
                const double turn = std::clamp(to - from, -2 * std::numbers::pi, 2 * std::numbers::pi);
                const int count = std::max(steps(std::max(rx, ry) * std::abs(turn)),
                                           int(std::ceil(std::abs(turn) * 2)));
                for (int i = 0; i <= count; ++i) {
                    const double angle = from + turn * i / count;
                    add({x + std::cos(angle) * rx, y + std::sin(angle) * ry});
                }
            } else if (kind == 5) {
                pen();
                auto& last = result.back();
                last.closed = true;
                while (last.points.size() > 1 && same(last.points.front(), last.points.back()))
                    last.points.pop_back();
            } else {
                throw std::runtime_error("invalid path command");
            }
        }
        return std::move(result);
    }
};

// Splits the inside into bands between the corners and crossings of all outlines.
void bands(const std::vector<Outline>& outlines, std::vector<Point2>& out) {
    struct Edge {
        Point2 top, bottom;
        double at(double y) const {
            return top.x + (bottom.x - top.x) * ((y - top.y) / (bottom.y - top.y));
        }
    };
    std::vector<Edge> edges;
    std::vector<double> levels;
    for (const auto& outline : outlines) {
        const auto& p = outline.points;
        if (p.size() < 3) continue;
        for (size_t i = 0; i < p.size(); ++i) {
            auto a = p[i], b = p[(i + 1) % p.size()];
            levels.push_back(a.y);
            if (a.y == b.y) continue;
            if (a.y > b.y) std::swap(a, b);
            edges.push_back({a, b});
        }
    }
    if (edges.size() > 4096) throw std::runtime_error("path is too detailed to fill");
    std::ranges::sort(edges, {}, [](const Edge& e) { return e.top.y; });
    for (size_t i = 0; i < edges.size(); ++i)
        for (size_t j = i + 1; j < edges.size() && edges[j].top.y < edges[i].bottom.y; ++j) {
            const auto &a = edges[i], &b = edges[j];
            const double lo = std::max(a.top.y, b.top.y), hi = std::min(a.bottom.y, b.bottom.y);
            const double first = a.at(lo) - b.at(lo), last = a.at(hi) - b.at(hi);
            if (first * last < 0) levels.push_back(lo + (hi - lo) * first / (first - last));
        }
    std::ranges::sort(levels);
    levels.erase(std::unique(levels.begin(), levels.end(),
                             [](double a, double b) { return b - a < 1e-9; }),
                 levels.end());
    std::vector<const Edge*> active;
    for (size_t i = 0; i + 1 < levels.size(); ++i) {
        const double top = levels[i], bottom = levels[i + 1], middle = (top + bottom) / 2;
        active.clear();
        for (const auto& edge : edges) {
            if (edge.top.y > middle) break;
            if (edge.bottom.y > middle) active.push_back(&edge);
        }
        std::ranges::sort(active, {}, [&](const Edge* e) { return e->at(middle); });
        for (size_t j = 0; j + 1 < active.size(); j += 2) {
            const auto &left = *active[j], &right = *active[j + 1];
            const Point2 a{left.at(top), top}, b{right.at(top), top}, c{right.at(bottom), bottom},
                d{left.at(bottom), bottom};
            if (!same(a, b)) out.insert(out.end(), {a, b, c});
            if (!same(c, d)) out.insert(out.end(), {a, c, d});
        }
    }
}

bool clipEars(std::vector<Point2> ring, std::vector<Point2>& out) {
    double winding = 0;
    for (size_t i = 0; i < ring.size(); ++i)
        winding += cross({}, ring[i], ring[(i + 1) % ring.size()]);
    if (winding < 0) std::ranges::reverse(ring);
    const auto before = out.size();
    size_t i = 0;
    for (size_t misses = 0; ring.size() >= 3;) {
        const size_t n = ring.size();
        i %= n;
        const auto a = ring[(i + n - 1) % n], b = ring[i], c = ring[(i + 1) % n];
        const double turn = cross(a, b, c);
        bool ear = turn > 0;
        for (size_t j = 2; ear && j < n - 1; ++j) {
            const auto p = ring[(i + j) % n];
            ear = !(cross(a, b, p) >= 0 && cross(b, c, p) >= 0 && cross(c, a, p) >= 0);
        }
        if (ear) out.insert(out.end(), {a, b, c});
        if (ear || turn == 0) {
            ring.erase(ring.begin() + ptrdiff_t(i));
            misses = 0;
            continue;
        }
        ++i;
        if (++misses > n) {
            out.resize(before);
            return false;
        }
    }
    return true;
}

bool convex(const std::vector<Point2>& ring) {
    const size_t n = ring.size();
    int sign = 0, turns = 0;
    double direction = 0;
    for (size_t i = 0; i < n; ++i) {
        const double z = cross(ring[i], ring[(i + 1) % n], ring[(i + 2) % n]);
        const int now = z > 0 ? 1 : z < 0 ? -1 : 0;
        if (now && sign && now != sign) return false;
        if (now) sign = now;
        const double dx = ring[(i + 1) % n].x - ring[i].x;
        if (dx && direction && (dx > 0) != (direction > 0)) ++turns;
        if (dx) direction = dx;
    }
    return turns <= 2;
}

void inside(const std::vector<Outline>& outlines, std::vector<Point2>& out) {
    const Outline* only = nullptr;
    size_t count = 0;
    for (const auto& outline : outlines)
        if (outline.points.size() >= 3) only = &outline, ++count;
    if (!count) return;
    if (count == 1) {
        const auto& p = only->points;
        if (convex(p)) {
            for (size_t i = 1; i + 1 < p.size(); ++i)
                out.insert(out.end(), {p[0], p[i], p[i + 1]});
            return;
        }
        if (p.size() <= 512 && clipEars(p, out)) return;
    }
    bands(outlines, out);
}

// Neighbouring pieces share their corners, so translucent lines do not cover themselves.
void border(const Outline& outline, double thickness, std::vector<Point2>& out) {
    const auto& p = outline.points;
    const size_t n = p.size();
    const bool closed = outline.closed && n > 2;
    if (n < 2) return;
    const double half = thickness / 2;
    struct Side {
        Point2 left, right;
    };
    const size_t count = closed ? n : n - 1;
    std::vector<Side> starts(count), ends(count);
    std::vector<Point2> normals(count);
    std::vector<double> lengths(count);
    for (size_t i = 0; i < count; ++i) {
        const auto a = p[i], b = p[(i + 1) % n];
        const double dx = b.x - a.x, dy = b.y - a.y;
        lengths[i] = std::hypot(dx, dy);
        const Point2 m{dy / lengths[i] * half, -dx / lengths[i] * half};
        normals[i] = m;
        starts[i] = {{a.x + m.x, a.y + m.y}, {a.x - m.x, a.y - m.y}};
        ends[i] = {{b.x + m.x, b.y + m.y}, {b.x - m.x, b.y - m.y}};
    }
    for (size_t i = closed ? 0 : 1; i < count; ++i) {
        const size_t before = (i + count - 1) % count;
        const auto m = normals[before], k = normals[i], corner = p[i];
        const Point2 sum{m.x + k.x, m.y + k.y};
        const double square = sum.x * sum.x + sum.y * sum.y;
        const double turn = m.x * k.y - m.y * k.x;
        // The corner of a miter lies at twice the half width, divided by the length of the sum.
        const double stretch = square > 1e-12 ? 2 * half * half / square : 0;
        const Point2 miter{sum.x * stretch, sum.y * stretch};
        const double reach = std::hypot(miter.x, miter.y);
        const bool sharp = !stretch || reach > 4 * half;
        const bool fits = stretch && reach <= std::hypot(std::min(lengths[before], lengths[i]), half);
        const Point2 left{corner.x + miter.x, corner.y + miter.y},
            right{corner.x - miter.x, corner.y - miter.y};
        // A positive turn bends towards the right side.
        const bool leftOutside = turn > 0;
        if (fits) (leftOutside ? ends[before].right : ends[before].left) =
                      (leftOutside ? starts[i].right : starts[i].left) = leftOutside ? right : left;
        if (!sharp) {
            (leftOutside ? ends[before].left : ends[before].right) =
                (leftOutside ? starts[i].left : starts[i].right) = leftOutside ? left : right;
        } else {
            const auto inner = fits ? (leftOutside ? right : left) : corner;
            out.insert(out.end(), {inner, leftOutside ? ends[before].left : ends[before].right,
                                   leftOutside ? starts[i].left : starts[i].right});
        }
    }
    for (size_t i = 0; i < count; ++i)
        out.insert(out.end(), {starts[i].left, ends[i].left, ends[i].right, starts[i].left,
                               ends[i].right, starts[i].right});
}

struct Corner {
    Point2 p;
    double u, v;
};
using Piece = std::vector<Corner>;

// The part of a piece on one side of a texture coordinate.
Piece cut(const Piece& piece, bool vertical, double limit, bool above) {
    Piece result;
    const auto value = [&](const Corner& c) { return ((vertical ? c.v : c.u) - limit) * (above ? 1 : -1); };
    for (size_t i = 0; i < piece.size(); ++i) {
        const auto &a = piece[i], &b = piece[(i + 1) % piece.size()];
        const double x = value(a), y = value(b);
        if (x >= 0) result.push_back(a);
        if ((x > 0 && y < 0) || (x < 0 && y > 0)) {
            const double t = x / (x - y);
            result.push_back({{a.p.x + (b.p.x - a.p.x) * t, a.p.y + (b.p.y - a.p.y) * t},
                              a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t});
        }
    }
    return result;
}
} // namespace

int64_t Canvas::gradient(bool round, std::span<const double> stops) {
    if (stops.size() < 6 || stops.size() % 3 || stops.size() > 96)
        throw std::runtime_error("a gradient needs 2 to 32 colors");
    std::vector<double> key(stops.begin(), stops.end());
    key.push_back(round);
    ++gradientClock;
    for (auto& known : gradients)
        if (known.key == key) {
            known.used = gradientClock;
            return known.image;
        }
    for (size_t i = 0; i < stops.size(); i += 3)
        if (!(stops[i] >= (i ? stops[i - 3] : 0) && stops[i] <= 1 && stops[i + 1] >= 0 &&
              stops[i + 1] <= 0xffffff && stops[i + 2] >= 0 && stops[i + 2] <= 1))
            throw std::runtime_error("gradient colors need places from 0 to 1, in order");
    const auto colorAt = [&](double t, uint8_t* out) {
        size_t i = 0;
        while (i + 3 < stops.size() && stops[i + 3] < t)
            i += 3;
        const size_t j = t <= stops[i] ? i : std::min(i + 3, stops.size() - 3);
        const double span = stops[j] - stops[i], k = span > 0 ? (t - stops[i]) / span : 0;
        const auto a = uint32_t(stops[i + 1]), b = uint32_t(stops[j + 1]);
        for (int c = 0; c < 3; ++c) {
            const int shift = 16 - 8 * c;
            const double from = (a >> shift) & 255, to = (b >> shift) & 255;
            out[c] = uint8_t(std::lround(from + (to - from) * k));
        }
        out[3] = uint8_t(std::lround((stops[i + 2] + (stops[j + 2] - stops[i + 2]) * k) * 255));
    };
    Bitmap bitmap;
    bitmap.width = 512;
    bitmap.height = round ? 512 : 1;
    bitmap.pixels.resize(size_t(bitmap.width) * size_t(bitmap.height) * 4);
    for (int y = 0; y < bitmap.height; ++y)
        for (int x = 0; x < bitmap.width; ++x) {
            const double t = round ? std::hypot(x - 255.5, y - 255.5) / 255.5 : x / 511.;
            colorAt(std::min(t, 1.), &bitmap.pixels[size_t(y * bitmap.width + x) * 4]);
        }
    int64_t replace = 0;
    size_t slot = gradients.size();
    if (gradients.size() >= 64) {
        slot = size_t(std::ranges::min_element(gradients, {}, &Gradient::used) - gradients.begin());
        replace = gradients[slot].image;
    }
    const auto image = upload(std::move(bitmap), replace);
    if (gpu) gpu->smooth(image);
    if (slot == gradients.size()) gradients.push_back({});
    gradients[slot] = {std::move(key), image, gradientClock};
    return image;
}

bool inPath(std::span<const double> commands, Point2 at) {
    bool result = false;
    for (const auto& outline : Flattener(commands, 4).run()) {
        const auto& p = outline.points;
        for (size_t i = 0, j = p.size() - 1; p.size() > 2 && i < p.size(); j = i++)
            if ((p[i].y > at.y) != (p[j].y > at.y) &&
                at.x < (p[j].x - p[i].x) * (at.y - p[i].y) / (p[j].y - p[i].y) + p[i].x)
                result = !result;
    }
    return result;
}
bool Canvas::stamp(std::span<const double> commands, double thickness, std::span<const Point2> points,
                   uint32_t rgb, double alpha) {
    constexpr int largest = 128, side = 512, places = 4;
    constexpr size_t most = 8;
    const auto& t = state.transform;
    if (!gpu || !uiPixels || !curves || state.shader || t.b || t.c) return false;
    const double across = double(gpu->wide) / gpu->width, down = double(gpu->high) / gpu->height;
    // Shapes may start at a quarter of a pixel, so that a moving one needs few pictures.
    const auto split = [](double at, double& rest) {
        const double quarter = std::round(at * places);
        const double whole = std::floor(quarter / places);
        rest = quarter / places - whole;
        return whole;
    };
    double restX = 0, restY = 0;
    const double wholeX = split((t.x - cameraX) * across, restX),
                 wholeY = split((t.y - cameraY) * down, restY);
    std::vector<double> key(commands.begin(), commands.end());
    key.insert(key.end(), {thickness, t.a * across, t.d * down, restX, restY});
    auto known = stamps.find(key);
    if (known == stamps.end()) {
        std::vector<Point2> fine;
        fine.reserve(points.size());
        double left = 1e30, top = 1e30, right = -1e30, bottom = -1e30;
        for (const auto p : points) {
            const Point2 at{p.x * t.a * across + restX, p.y * t.d * down + restY};
            left = std::min(left, at.x), right = std::max(right, at.x);
            top = std::min(top, at.y), bottom = std::max(bottom, at.y);
            fine.push_back(at);
        }
        left = std::floor(left), top = std::floor(top);
        if (!(right - left <= largest && bottom - top <= largest)) return false;
        const int w = std::max(1, int(std::ceil(right - left))), h = std::max(1, int(std::ceil(bottom - top)));
        const int grain = std::max(w, h) <= 48 ? 16 : 8;
        // Pieces that overlap count once.
        std::vector<uint8_t> inside(size_t(w * grain) * size_t(h * grain));
        for (size_t i = 0; i + 2 < fine.size(); i += 3) {
            const auto *corners = &fine[i];
            const double low = std::min({corners[0].y, corners[1].y, corners[2].y}),
                         high = std::max({corners[0].y, corners[1].y, corners[2].y});
            const int first = std::max(0, int(std::ceil((low - top) * grain - 0.5))),
                      last = std::min(h * grain, int(std::ceil((high - top) * grain - 0.5)));
            for (int row = first; row < last; ++row) {
                const double y = top + (row + 0.5) / grain;
                double from = 1e30, to = -1e30;
                for (size_t j = 0; j < 3; ++j) {
                    const auto a = corners[j], b = corners[(j + 1) % 3];
                    if ((a.y > y) == (b.y > y)) continue;
                    const double x = a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y);
                    from = std::min(from, x), to = std::max(to, x);
                }
                const int begin = std::max(0, int(std::ceil((from - left) * grain - 0.5))),
                          end = std::min(w * grain, int(std::ceil((to - left) * grain - 0.5)));
                if (begin < end) std::fill_n(&inside[size_t(row) * size_t(w * grain) + size_t(begin)], end - begin, uint8_t(1));
            }
        }
        const auto fits = [&](Sheet& sheet) {
            if (sheet.x + w + 1 > side) sheet.x = 1, sheet.y += sheet.row + 1, sheet.row = 0;
            return sheet.y + h + 1 <= side;
        };
        if (sheets.empty() || !fits(sheets.back())) {
            if (sheets.size() == most) {
                for (const auto& sheet : sheets)
                    release(sheet.image);
                sheets.clear();
                stamps.clear();
            }
            Sheet sheet;
            sheet.picture.width = sheet.picture.height = side;
            sheet.picture.pixels.resize(size_t(side) * side * 4);
            sheet.image = upload(sheet.picture);
            sheets.push_back(std::move(sheet));
        }
        auto& sheet = sheets.back();
        const SDL_Rect place{sheet.x, sheet.y, w, h};
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                int covered = 0;
                for (int row = 0; row < grain; ++row) {
                    const auto* from = &inside[size_t(y * grain + row) * size_t(w * grain) + size_t(x * grain)];
                    covered += std::accumulate(from, from + grain, 0);
                }
                auto* out = &sheet.picture.pixels[(size_t(place.y + y) * side + size_t(place.x + x)) * 4];
                out[0] = out[1] = out[2] = 255;
                out[3] = uint8_t((covered * 255 + grain * grain / 2) / (grain * grain));
            }
        sheet.x += w + 1;
        sheet.row = std::max(sheet.row, h);
        update(sheet.image, sheet.picture, place);
        known = stamps.emplace(std::move(key), Stamp{sheets.size() - 1, place, int(left), int(top)}).first;
    }
    const auto& found = known->second;
    const auto own = std::exchange(state.transform, {});
    const double x = std::exchange(cameraX, 0), y = std::exchange(cameraY, 0);
    sprite(sheets[found.page].image, found.place, (wholeX + found.left) / across, (wholeY + found.top) / down,
           found.place.w / across, found.place.h / down, 0, 0, 0, false, false, rgb, alpha, true);
    state.transform = own;
    cameraX = x;
    cameraY = y;
    return true;
}
void Canvas::path(std::span<const double> commands, double thickness, uint32_t rgb, double alpha,
                  std::span<const double> paint) {
    const auto& t = state.transform;
    const double scale = std::max(std::hypot(t.a, t.b), std::hypot(t.c, t.d)) * density();
    const auto outlines = Flattener(commands, std::max(scale, 1e-3)).run();
    std::vector<Point2> points;
    if (thickness > 0)
        for (const auto& outline : outlines)
            border(outline, thickness, points);
    else
        inside(outlines, points);
    if (points.empty()) return;
    if (paint.empty() && stamp(commands, thickness, points, rgb, alpha)) return;
    const auto ink = tint(rgb, alpha);
    buffer.clear();
    if (paint.empty()) {
        buffer.reserve(points.size());
        for (const auto p : points)
            buffer.push_back(vertex(p, ink));
        return triangles(buffer);
    }
    const int kind = int(paint[0]);
    if (paint.size() < 5 || kind < 1 || kind > 3) throw std::runtime_error("invalid paint");
    int64_t handle;
    // Texture coordinates of the origin and along both axes.
    double u0, ux, uy, v0 = 0.5, vx = 0, vy = 0;
    if (kind == 1) {
        const double dx = paint[3] - paint[1], dy = paint[4] - paint[2], square = dx * dx + dy * dy;
        if (!(square > 0)) throw std::runtime_error("a linear gradient needs two different places");
        ux = dx / square;
        uy = dy / square;
        u0 = -(paint[1] * ux + paint[2] * uy);
        handle = gradient(false, paint.subspan(5));
    } else {
        const double w = kind == 2 ? 2 * paint[3] : paint[3], h = kind == 2 ? 2 * paint[4] : paint[4];
        if (!(w > 0 && h > 0)) throw std::runtime_error("a fill needs a size above zero");
        const double left = kind == 2 ? paint[1] - paint[3] : paint[1],
                     top = kind == 2 ? paint[2] - paint[4] : paint[2];
        ux = 1 / w;
        uy = 0;
        u0 = -left / w;
        vx = 0;
        vy = 1 / h;
        v0 = -top / h;
        if (kind == 3) {
            if (paint.size() != 6) throw std::runtime_error("invalid paint");
            handle = int64_t(paint[5]);
            image(handle);
        } else {
            handle = gradient(gpu != nullptr, paint.subspan(5));
        }
    }
    if (!gpu) {
        for (const auto p : points)
            buffer.push_back(vertex(p, ink));
        if (!state.clip.w || !state.clip.h) return;
        ++calls;
        triangleCount += buffer.size() / 3;
        const Fill fill{kind, u0, ux, uy, v0, vx, vy, handle};
        return mix(buffer, nullptr, &fill);
    }
    const auto emit = [&](const Piece& piece, double left, double top) {
        for (size_t i = 1; i + 1 < piece.size(); ++i)
            for (const auto* c : {&piece[0], &piece[i], &piece[i + 1]})
                buffer.push_back(vertex(c->p, ink, float(std::clamp(c->u - left, 0., 1.)),
                                        float(std::clamp(c->v - top, 0., 1.))));
    };
    Piece piece;
    for (size_t i = 0; i < points.size(); i += 3) {
        piece.clear();
        double lu = 1e30, hu = -1e30, lv = 1e30, hv = -1e30;
        for (size_t j = i; j < i + 3; ++j) {
            const auto p = points[j];
            const double u = u0 + ux * p.x + uy * p.y, v = v0 + vx * p.x + vy * p.y;
            piece.push_back({p, u, v});
            lu = std::min(lu, u), hu = std::max(hu, u), lv = std::min(lv, v), hv = std::max(hv, v);
        }
        if (kind < 3) {
            // Colors stay the same beyond both ends.
            for (int across = 0; across < 3; ++across) {
                if ((across == 0 && lu >= 0) || (across == 2 && hu <= 1)) continue;
                auto part = piece;
                if (across > 0) part = cut(part, false, across == 1 ? 0 : 1, true);
                if (across < 2) part = cut(part, false, across == 0 ? 0 : 1, false);
                if (kind == 1 || part.size() < 3) {
                    emit(part, 0, 0);
                    continue;
                }
                for (int along = 0; along < 3; ++along) {
                    auto inner = part;
                    if (along > 0) inner = cut(inner, true, along == 1 ? 0 : 1, true);
                    if (along < 2) inner = cut(inner, true, along == 0 ? 0 : 1, false);
                    emit(inner, 0, 0);
                }
            }
            continue;
        }
        const double firstU = std::floor(lu), firstV = std::floor(lv);
        if ((std::ceil(hu) - firstU) * (std::ceil(hv) - firstV) > 65536)
            throw std::runtime_error("the image repeats too often in this fill");
        for (double v = firstV; v < hv; ++v) {
            const auto row = cut(cut(piece, true, v, true), true, v + 1, false);
            if (row.size() < 3) continue;
            for (double u = firstU; u < hu; ++u)
                emit(cut(cut(row, false, u, true), false, u + 1, false), u, v);
        }
    }
    triangles(buffer, handle);
}

// SDL's software renderer has neither all modes nor exact texture coordinates, so the canvas is read, mixed and written back.
uint8_t Canvas::blended(int mode, int d, int pure, int a) {
    const int s = (pure * a + 127) / 255;
    int result = 0;
    switch (mode) {
    case 1: result = s + (d * (255 - a) + 127) / 255; break;
    case 2: result = d + s; break;
    case 3: result = (d * pure + d * (255 - a) + 127) / 255; break;
    case 4: result = pure; break;
    case 5: result = s + (d * (255 - s) + 127) / 255; break;
    case 6: result = (d * (255 - a) + 127) / 255; break;
    case 7: result = std::max(d, s); break;
    case 8: result = std::min(d, 255 - a + s); break;
    default: result = std::max(0, d - s);
    }
    return uint8_t(std::min(result, 255));
}
void Canvas::mix(std::span<const SDL_Vertex> vertices, SDL_Texture* texture, const Fill* fill) {
    SDL_FRect bounds{vertices[0].position.x, vertices[0].position.y, 0, 0};
    float right = bounds.x, bottom = bounds.y;
    for (const auto& v : vertices) {
        bounds.x = std::min(bounds.x, v.position.x);
        bounds.y = std::min(bounds.y, v.position.y);
        right = std::max(right, v.position.x);
        bottom = std::max(bottom, v.position.y);
    }
    SDL_Rect area{int(std::floor(std::max(bounds.x, 0.f))), int(std::floor(std::max(bounds.y, 0.f))), 0, 0};
    area.w = int(std::ceil(std::min(right, float(width)))) - area.x;
    area.h = int(std::ceil(std::min(bottom, float(height)))) - area.y;
    if (state.clip.w >= 0 && !SDL_GetRectIntersection(&area, &state.clip, &area)) return;
    if (area.w <= 0 || area.h <= 0) return;
    const auto check = [](bool ok) {
        if (!ok) throw std::runtime_error(std::string("SDL canvas: ") + SDL_GetError());
    };
    if (!groups.empty()) {
        touch(area.x, area.y);
        touch(area.x + area.w, area.y + area.h);
    }
    const auto below = read(area);
    SoftwareTexture layer{SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                            SDL_TEXTUREACCESS_TARGET, width, height),
                          SDL_DestroyTexture};
    check(layer && SDL_SetRenderTarget(renderer, layer.get()));
    if (texture)
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    else
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
    vertices = varied(vertices);
    const bool drawn = SDL_RenderGeometry(renderer, texture, vertices.data(), int(vertices.size()),
                                          nullptr, 0);
    const auto above = read(area);
    if (texture) SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    check(SDL_SetRenderTarget(renderer, groups.empty() ? nullptr : groups.back().texture.get()) && drawn);
    const Sprite* picture = fill ? &image(fill->image) : nullptr;
    const auto& t = state.transform;
    const double det = t.a * t.d - t.b * t.c;
    if (fill && !det) return;
    // The color of the fill at the middle of a pixel.
    const auto shade = [&](int px, int py) {
        const double x = px + 0.5 + cameraX - t.x, y = py + 0.5 + cameraY - t.y;
        const double lx = (t.d * x - t.c * y) / det, ly = (t.a * y - t.b * x) / det;
        const double u = fill->u0 + fill->ux * lx + fill->uy * ly,
                     v = fill->v0 + fill->vx * lx + fill->vy * ly;
        const int w = picture->width, h = picture->height;
        int column, row = 0;
        if (fill->kind == 3) {
            column = std::min(int((u - std::floor(u)) * w), w - 1);
            row = std::min(int((v - std::floor(v)) * h), h - 1);
        } else {
            const double place = fill->kind == 1 ? u : 2 * std::hypot(u - 0.5, v - 0.5);
            column = int(std::lround(std::clamp(place, 0., 1.) * (w - 1)));
        }
        return &picture->pixels[(size_t(row) * size_t(w) + size_t(column)) * 4];
    };
    for (int y = 0; y < area.h; ++y) {
        auto* out = static_cast<uint8_t*>(below->pixels) + y * below->pitch;
        const auto* in = static_cast<const uint8_t*>(above->pixels) + y * above->pitch;
        for (int x = 0; x < area.w; ++x, out += 4, in += 4) {
            std::array<int, 4> ink{in[0], in[1], in[2], in[3]};
            if (!ink[3]) continue;
            if (fill) {
                const auto* own = shade(area.x + x, area.y + y);
                for (int c = 0; c < 4; ++c)
                    ink[size_t(c)] = (ink[size_t(c)] * own[c] + 127) / 255;
            }
            const int a = ink[3];
            for (int c = 0; c < 3; ++c) {
                out[c] = blended(state.blend, out[c], ink[size_t(c)], a);
            }
        }
    }
    SoftwareTexture mixed{SDL_CreateTextureFromSurface(renderer, below.get()), SDL_DestroyTexture};
    const SDL_FRect to{float(area.x), float(area.y), float(area.w), float(area.h)};
    check(mixed && SDL_SetTextureBlendMode(mixed.get(), SDL_BLENDMODE_NONE) &&
          SDL_RenderTexture(renderer, mixed.get(), nullptr, &to));
    // The temporary textures must outlive the commands that use them.
    check(SDL_FlushRenderer(renderer));
}
} // namespace castrel
