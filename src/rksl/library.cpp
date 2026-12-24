#include "ir.hpp"

namespace castrel::rksl {
namespace {
constexpr std::pair<std::string_view, std::string_view> modules[] = {
    {"noise", R"rksl(// Random patterns. The same place always gives the same number.
module noise {
    // Two random numbers from 0 to 1 for a cell of a grid.
    fn random2(cell: Vec2) -> Vec2 {
        var p = fract(mod(floor(cell), 289).xyx * Vec3(0.1031, 0.103, 0.0973))
        p += dot(p, p.yzx + 33.33)
        return fract((p.xx + p.yz) * p.zy)
    }
    fn random(cell: Vec2) -> Float { return random2(cell).x }

    // Soft clouds from 0 to 1.
    fn value(p: Vec2) -> Float {
        let cell = floor(p)
        let part = fract(p)
        let t = part * part * (3 - part * 2)
        return mix(mix(random(cell), random(cell + Vec2(1, 0)), t.x),
            mix(random(cell + Vec2(0, 1)), random(cell + Vec2(1, 1)), t.x), t.y)
    }

    fn slope(cell: Vec2, part: Vec2) -> Float {
        let angle = random(cell) * 6.2831853
        return dot(Vec2(cos(angle), sin(angle)), part)
    }
    // Smooth hills from about -1 to 1 without a visible grid.
    fn gradient(p: Vec2) -> Float {
        let cell = floor(p)
        let part = fract(p)
        let t = part * part * part * (part * (part * 6 - 15) + 10)
        let low = mix(slope(cell, part), slope(cell + Vec2(1, 0), part - Vec2(1, 0)), t.x)
        let high = mix(slope(cell + Vec2(0, 1), part - Vec2(0, 1)),
            slope(cell + Vec2(1, 1), part - Vec2(1, 1)), t.x)
        return mix(low, high, t.y) * 1.4142135
    }

    // Layers of value() with more and more detail, from 0 to 1.
    fn fbm(p: Vec2, octaves: Int) -> Float {
        var place = p
        var sum = 0.0
        var weight = 0.5
        var total = 0.0
        for i in 0..octaves {
            sum += value(place) * weight
            total += weight
            weight *= 0.5
            place = place * 2 + Vec2(17.3, 9.1)
        }
        return sum / max(total, 0.0001)
    }

    // Cells like stones or bubbles: the distance to the nearest center.
    fn cells(p: Vec2) -> Float {
        let cell = floor(p)
        let part = fract(p)
        var nearest = 8.0
        for y in -1..2 {
            for x in -1..2 {
                let side = Vec2(float(x), float(y))
                nearest = min(nearest, distance(side + random2(cell + side), part))
            }
        }
        return nearest
    }

    test "noise stays in range and has no steps" {
        for i in 0..40 {
            let p = Vec2(float(i) * 1.37 - 20, float(i) * -0.71)
            assert(value(p) >= 0 && value(p) <= 1)
            assert(abs(gradient(p)) <= 1.1)
            assert(fbm(p, 4) >= 0 && fbm(p, 4) <= 1)
            assert(cells(p) >= 0 && cells(p) < 1.5)
            assert(near(value(p), value(p + Vec2(0.001, 0)), 0.01))
            assert(near(gradient(p), gradient(p + Vec2(0.001, 0)), 0.02))
        }
        assert(near(gradient(Vec2(3, 4)), 0))
        assert(random(Vec2(1, 2)) != random(Vec2(2, 1)))
    }
}
)rksl"},
    {"color", R"rksl(// Changes to colors.
module color {
    fn luminance(c: Vec3) -> Float { return dot(c, Vec3(0.2126, 0.7152, 0.0722)) }
    // 0 is gray, 1 keeps the color, and more is stronger.
    fn saturation(c: Vec3, amount: Float) -> Vec3 { return max(mix(Vec3(luminance(c)), c, amount), 0) }
    fn contrast(c: Vec3, amount: Float) -> Vec3 { return max((c - Vec3(0.5)) * amount + Vec3(0.5), 0) }
    fn toLinear(c: Vec3) -> Vec3 { return pow(max(c, 0.000001), Vec3(2.2)) }
    fn fromLinear(c: Vec3) -> Vec3 { return pow(max(c, 0.000001), Vec3(1 / 2.2)) }

    // Hue, saturation, and value from 0 to 1.
    fn toHsv(c: Vec3) -> Vec3 {
        let p = select(c.g < c.b, Vec4(c.bg, -1, 2 / 3.0), Vec4(c.gb, 0, -1 / 3.0))
        let q = select(c.r < p.x, Vec4(p.xyw, c.r), Vec4(c.r, p.yzx))
        let range = q.x - min(q.w, q.y)
        return Vec3(abs(q.z + (q.w - q.y) / (6 * range + 0.0000001)), range / (q.x + 0.0000001), q.x)
    }
    fn fromHsv(c: Vec3) -> Vec3 {
        let p = abs(fract(c.xxx + Vec3(1, 2 / 3.0, 1 / 3.0)) * 6 - Vec3(3))
        return c.z * mix(Vec3(1), saturate(p - Vec3(1)), c.y)
    }
    fn shiftHue(c: Vec3, turns: Float) -> Vec3 {
        let hsv = toHsv(c)
        return fromHsv(Vec3(fract(hsv.x + turns), hsv.yz))
    }

    test "conversions go both ways" {
        for i in 0..8 {
            let c = Vec3(float(i % 3) / 2, float(i % 5) / 4, float(i) / 7)
            assert(near(fromHsv(toHsv(c)), c, 0.001))
            assert(near(fromLinear(toLinear(c)), c, 0.003))
        }
        assert(near(shiftHue(Vec3(1, 0, 0), 1 / 3.0), Vec3(0, 1, 0), 0.001))
        assert(near(saturation(Vec3(1, 0, 0), 0), Vec3(0.2126), 0.001))
    }
}
)rksl"},
    {"sdf", R"rksl(// Distances to shapes around the origin: negative inside, zero on the edge.
module sdf {
    fn circle(p: Vec2, radius: Float) -> Float { return length(p) - radius }
    fn box(p: Vec2, half: Vec2) -> Float {
        let d = abs(p) - half
        return length(max(d, 0)) + min(max(d.x, d.y), 0)
    }
    fn roundedBox(p: Vec2, half: Vec2, radius: Float) -> Float {
        return box(p, half - Vec2(radius)) - radius
    }
    fn line(p: Vec2, a: Vec2, b: Vec2, thickness: Float) -> Float {
        let way = b - a
        let t = saturate(dot(p - a, way) / max(dot(way, way), 0.0000001))
        return length(p - a - way * t) - thickness / 2
    }
    fn ring(distance: Float, thickness: Float) -> Float { return abs(distance) - thickness / 2 }
    fn join(a: Float, b: Float) -> Float { return min(a, b) }
    fn cut(a: Float, b: Float) -> Float { return max(a, -b) }
    fn joinSmooth(a: Float, b: Float, size: Float) -> Float {
        let h = saturate(0.5 + 0.5 * (b - a) / size)
        return mix(b, a, h) - size * h * (1 - h)
    }
    // How much of a pixel the shape covers. The softness is in the units of the distance.
    fn cover(distance: Float, softness: Float) -> Float {
        return saturate(0.5 - distance / max(softness, 0.000001))
    }

    test "distances" {
        assert(near(circle(Vec2(3, 4), 2), 3))
        assert(near(box(Vec2(4, 0), Vec2(1, 2)), 3) && box(Vec2(0), Vec2(1, 2)) == -1)
        assert(near(roundedBox(Vec2(1, 1), Vec2(1), 0.5), 0.2071, 0.001))
        assert(near(line(Vec2(5, 1), Vec2(0), Vec2(10, 0), 1), 0.5))
        assert(joinSmooth(1, 1, 0.5) < 1 && cut(-1, -2) == 2)
        assert(cover(-1, 1) == 1 && cover(0, 1) == 0.5 && cover(1, 1) == 0)
    }
}
)rksl"},
    {"easing", R"rksl(// Curves from 0 to 1 for moving, growing, and fading.
module easing {
    fn easeIn(t: Float) -> Float { return t * t }
    fn easeOut(t: Float) -> Float { return 1 - (1 - t) * (1 - t) }
    fn easeInOut(t: Float) -> Float { return t * t * (3 - 2 * t) }
    fn back(t: Float) -> Float {
        let s = 1.70158
        let u = t - 1
        return 1 + (s + 1) * u * u * u + s * u * u
    }
    fn bounce(t: Float) -> Float {
        let k = 7.5625
        if t < 0.3636364 { return k * t * t }
        if t < 0.7272727 { let u = t - 0.5454545; return k * u * u + 0.75 }
        if t < 0.9090909 { let u = t - 0.8181818; return k * u * u + 0.9375 }
        let u = t - 0.9545455
        return k * u * u + 0.984375
    }
    // Goes up and down again once per second of the given time.
    fn pulse(time: Float) -> Float { return 0.5 - 0.5 * cos(time * 6.2831853) }

    test "curves start at 0 and end at 1" {
        assert(easeIn(0) == 0 && easeIn(1) == 1 && easeOut(0) == 0 && easeOut(1) == 1)
        assert(easeInOut(0.5) == 0.5 && near(back(0), 0) && back(1) == 1 && back(0.7) > 1)
        assert(bounce(0) == 0 && near(bounce(1), 1) && near(pulse(0.5), 1))
    }
}
)rksl"},
};
} // namespace

std::string_view library(std::string_view name) {
    for (const auto& [module, source] : modules)
        if (module == name) return source;
    return {};
}
} // namespace castrel::rksl
