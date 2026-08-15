#pragma once
#include <string>

namespace castrel::shader {
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
#define CASTREL_VERT_HEADER "#version 300 es\nprecision highp float;\nprecision highp int;\n"
#define CASTREL_FRAG_HEADER                                                                        \
    "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp "              \
    "sampler2DShadow;\nprecision highp samplerCube;\n"
#else
#define CASTREL_VERT_HEADER "#version 330 core\n"
#define CASTREL_FRAG_HEADER "#version 330 core\n"
#endif

// Keep shader sources inside the platform library so a standalone executable
// can start with only its game assets, independent of its working directory.
// RKSL inserts a game's code between the declarations and main().
#define CASTREL_VERTEX_INPUTS R"glsl(
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in mat4 model;
layout(location=7) in vec4 albedoEmission;
layout(location=8) in vec3 surface;
layout(location=9) in vec4 emissiveOpacityIn;
layout(location=10) in vec3 materialSettingsIn;
layout(location=15) in vec4 castrelJoints;
uniform mat4 viewProjection;
uniform bool castrelSkinned;
uniform highp sampler2D castrelBones;
out vec3 world;
out vec3 direction;
out vec2 texcoord;
flat out vec4 tint;
flat out vec2 material;
flat out vec4 emissiveOpacity;
flat out vec3 materialSettings;
)glsl"
#define CASTREL_VERTEX_MAIN R"glsl(
void main() {
    mat4 placed = model;
    vec3 spot = position, upright = normal;
    if (castrelSkinned) {
        int first = int(placed[0].w) - 1;
        placed[0].w = 0.0;
        vec4 a = vec4(0.0), b = vec4(0.0), c = vec4(0.0);
        float total = 0.0;
        for (int i = 0; i < 4; ++i) {
            float weight = fract(castrelJoints[i]);
            if (weight == 0.0) continue;
            int bone = first + int(castrelJoints[i]);
            ivec2 at = ivec2(bone % 512 * 3, bone / 512);
            a += texelFetch(castrelBones, at, 0) * weight;
            b += texelFetch(castrelBones, at + ivec2(1, 0), 0) * weight;
            c += texelFetch(castrelBones, at + ivec2(2, 0), 0) * weight;
            total += weight;
        }
        a /= total; b /= total; c /= total;
        vec4 whole = vec4(position, 1.0);
        spot = vec3(dot(a, whole), dot(b, whole), dot(c, whole));
        // The cofactors keep normals upright under uneven scales.
        vec3 bent = vec3(dot(cross(b.xyz, c.xyz), normal), dot(cross(c.xyz, a.xyz), normal), dot(cross(a.xyz, b.xyz), normal));
        float size = length(bent);
        if (size > 1e-20) upright = bent * ((dot(a.xyz, cross(b.xyz, c.xyz)) < 0.0 ? -1.0 : 1.0) / size);
    }
    vec4 point = placed * vec4(spot, 1.0);
    // A scaled parent and a rotated child can introduce shear.
    direction = normalize(transpose(inverse(mat3(placed))) * upright);
    texcoord = uv * surface.z;
#ifdef CASTREL_INSTANCE
    CASTREL_INSTANCE
#endif
#ifdef CASTREL_VERTEX_STAGE
    CASTREL_VARYINGS
    point.xyz = fn_main(SurfaceVertex(point.xyz, direction, texcoord, spot));
#endif
    world = point.xyz;
    tint = albedoEmission;
    material = surface.xy;
    emissiveOpacity = emissiveOpacityIn;
    materialSettings = materialSettingsIn;
    gl_Position = viewProjection * point;
}
)glsl"
constexpr auto surfaceVertexInputs = CASTREL_VERTEX_INPUTS;
constexpr auto surfaceVertexMain = CASTREL_VERTEX_MAIN;
constexpr auto vertex = CASTREL_VERT_HEADER CASTREL_VERTEX_INPUTS CASTREL_VERTEX_MAIN;

#define CASTREL_DEPTH_MAIN R"glsl(
in vec2 texcoord;
uniform sampler2D baseMap;
uniform bool textured;
uniform int alphaMode;
flat in vec4 emissiveOpacity;
flat in vec3 materialSettings;
void main() {
    float alpha = textured ? texture(baseMap, texcoord).a : 1.0;
    if (alphaMode == 1 && alpha * emissiveOpacity.a < materialSettings.x) discard;
}
)glsl"
constexpr auto surfaceDepth = CASTREL_DEPTH_MAIN;
constexpr auto depth = CASTREL_FRAG_HEADER CASTREL_DEPTH_MAIN;

// Finished colors for a picture with 8 bits, or light for the lens: 1 plain, 2 for the soft curve.
#define CASTREL_FILM R"glsl(
uniform int film;
vec3 exposed(vec3 color) {
    vec3 light = pow(max(color, vec3(0.0)), vec3(2.2));
    if (film != 2) return light;
    // The soft curve turns these values into the same color again.
    vec3 low = min(light, vec3(1.0));
    return low / (1.0 - 0.52 * low) + (light - low);
}
)glsl"
#define CASTREL_FRAGMENT_INPUTS CASTREL_FILM R"glsl(
in vec3 world;
in vec3 direction;
in vec2 texcoord;
flat in vec4 tint;
flat in vec2 material;
flat in vec4 emissiveOpacity;
flat in vec3 materialSettings;
#ifdef CASTREL_RICH
layout(location=0) out vec4 pixel;
layout(location=1) out vec4 facing;
layout(location=2) out vec4 shine;
uniform int cascades;
uniform mat4 cascadeMatrix[4];
uniform vec4 cascadeBias;
uniform sampler2DShadow lampMap;
uniform vec2 lampShadow[16];
uniform vec2 lampGrid;
uniform samplerCube surroundings;
uniform float reflections;
// Lights beyond the first ones, and panels of light: a set of them for every tile of the picture and every depth.
uniform int lampCount;
uniform mat4 lampView;
uniform vec2 lampDepth;
layout(std140) uniform CastrelLamps { vec4 lampData[960]; };
layout(std140) uniform CastrelCells { uvec4 lampCells[640]; };
#else
out vec4 pixel;
#endif
uniform sampler2D baseMap;
uniform bool textured;
uniform vec3 eye;
uniform vec3 sun;
uniform vec3 radiance;
uniform vec3 horizon;
uniform vec3 zenith;
uniform float ambient;
uniform float fog;
uniform vec2 fogRange;
uniform float shadowBias;
uniform bool shadows;
uniform mat4 lightMatrix;
uniform sampler2DShadow shadowMap;
uniform sampler2D surfaceMap;
uniform sampler2D normalMap;
uniform sampler2D emissiveMap;
uniform sampler2D occlusionMap;
uniform bool surfaceMapEnabled;
uniform bool normalMapEnabled;
uniform bool emissionMapEnabled;
uniform bool occlusionMapEnabled;
uniform int alphaMode;
uniform bool unlit;
uniform int lightCount;
uniform vec4 lightPosition[16];
uniform vec4 lightColor[16];
uniform vec4 lightDirection[16];
uniform float lightInner[16];
)glsl"
#define CASTREL_BUMP R"glsl(        vec3 dp1 = dFdx(world), dp2 = dFdy(world);
        vec2 duv1 = dFdx(texcoord), duv2 = dFdy(texcoord);
        vec3 tangent = dp1 * duv2.y - dp2 * duv1.y;
        vec3 bitangent = -dp1 * duv2.x + dp2 * duv1.x;
        float determinant = duv1.x * duv2.y - duv1.y * duv2.x;
        if (abs(determinant) > 1e-12 && min(length(tangent), length(bitangent)) > 1e-10) {
            tangent = normalize(tangent) * sign(determinant);
            bitangent = normalize(bitangent) * sign(determinant);
            vec3 sampleNormal = texture(normalMap,texcoord).xyz * 2.0 - 1.0;
            // Compressed images keep only two of the three numbers.
            if (sampleNormal.z < -0.999) sampleNormal.z = sqrt(max(1.0 - dot(sampleNormal.xy, sampleNormal.xy), 0.0));
            sampleNormal.xy *= materialSettings.y;
            n = normalize(mat3(tangent,bitangent,n) * sampleNormal);
        }
)glsl"
#define CASTREL_FRAGMENT_MAIN R"glsl(
#ifndef CASTREL_DEPTH_STAGE
#ifdef CASTREL_RICH
float visibility(float cosine) {
    if (!shadows || cosine <= 0.0) return 1.0;
    vec2 part = cascades == 1 ? vec2(1.0) : cascades == 2 ? vec2(0.5, 1.0) : vec2(0.5);
    float texel = 1.0 / (float(textureSize(shadowMap, 0).x) * part.x);
    for (int c = 0; c < cascades; ++c) {
        vec3 p = (cascadeMatrix[c] * vec4(world, 1.0)).xyz * 0.5 + 0.5;
        vec2 border = min(p.xy, 1.0 - p.xy);
        float inside = min(border.x, border.y);
        if (p.z <= 0.0 || p.z >= 1.0 || inside <= (c + 1 < cascades ? texel * 2.0 : 0.0)) continue;
        p.z -= texel * (shadowBias + 1.4 * (1.0 - cosine)) * cascadeBias[c];
        vec2 corner = vec2(float(c & 1), float(c >> 1));
        float sum = 0.0;
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                vec2 place = clamp(p.xy + vec2(x, y) * texel, vec2(texel * 0.5), vec2(1.0 - texel * 0.5));
                sum += texture(shadowMap, vec3((corner + place) * part, p.z));
            }
        }
        return c + 1 < cascades ? sum / 9.0 : mix(1.0, sum / 9.0, smoothstep(0.0, 0.04, inside));
    }
    return 1.0;
}

// The light of a lamp at this place, where `away` leads from the lamp to the surface.
float reached(vec2 shade, float radius, vec3 forward, vec3 away, vec3 n) {
    float tile = shade.x;
    if (tile < 0.0) return 1.0;
    float cone = shade.y;
    // Wide steps from the surface where the light grazes it.
    vec3 way = normalize(away);
    float slant = sqrt(max(1.0 - dot(n, way) * dot(n, way), 0.0));
    away += n * length(away) * lampGrid.y * 2.0 * (cone > 0.0 ? 1.0 / cone : 1.0) * (0.5 + 2.3 * slant);
    vec2 uv;
    float ahead;
    if (cone > 0.0) {
        vec3 right = normalize(cross(abs(forward.y) > 0.99 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0), forward));
        ahead = dot(away, forward);
        if (ahead <= 0.0) return 1.0;
        uv = vec2(dot(away, right), dot(away, cross(forward, right))) * cone / ahead;
    } else {
        vec3 size = abs(away);
        float side;
        if (size.x >= size.y && size.x >= size.z) {
            ahead = size.x; side = away.x > 0.0 ? 0.0 : 1.0; uv = away.zy;
        } else if (size.y >= size.z) {
            ahead = size.y; side = away.y > 0.0 ? 2.0 : 3.0; uv = away.xz;
        } else {
            ahead = size.z; side = away.z > 0.0 ? 4.0 : 5.0; uv = away.xy;
        }
        tile += side;
        uv /= ahead;
        uv *= 1.0 - 4.0 * lampGrid.y;
    }
    float close = radius * 0.01;
    float depth = ((radius + close) - 2.0 * close * radius / max(ahead, close)) / (radius - close) * 0.5 + 0.5;
    vec2 cells = vec2(6.0, lampGrid.x);
    vec2 texel = vec2(lampGrid.y);
    vec2 corner = vec2(mod(tile, 6.0), floor(tile / 6.0));
    uv = uv * 0.5 + 0.5;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 place = clamp(uv + vec2(x, y) * texel, texel * 0.5, 1.0 - texel * 0.5);
            sum += texture(lampMap, vec3((corner + place) / cells, depth - 0.00004));
        }
    }
    return sum / 9.0;
}
#else
float visibility(float cosine) {
    if (!shadows || cosine <= 0.0) return 1.0;
    vec3 p = (lightMatrix * vec4(world, 1.0)).xyz * 0.5 + 0.5;
    if (any(lessThanEqual(p, vec3(0.0))) || any(greaterThanEqual(p, vec3(1.0)))) return 1.0;
    float texel = 1.0 / float(textureSize(shadowMap, 0).x);
    p.z -= texel * (shadowBias + 1.4 * (1.0 - cosine));
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x)
            sum += texture(shadowMap, vec3(p.xy + vec2(x, y) * texel, p.z));
    }
    vec2 border = min(p.xy, 1.0 - p.xy);
    return mix(1.0, sum / 9.0, smoothstep(0.0, 0.04, min(border.x, border.y)));
}
#endif

vec3 illuminate(vec3 base, vec3 n, vec3 v, vec3 l, vec3 intensity,
                 float surfaceRoughness, float surfaceMetal) {
    float cosine = max(0.0, dot(n, l));
    if (cosine == 0.0) return vec3(0.0);
    float roughness = max(surfaceRoughness, 0.07);
    float metal = surfaceMetal;
    vec3 h = (l + v) * inversesqrt(max(dot(l + v, l + v), 1e-8));
    float nh = max(dot(n, h), 0.0);
    float nv = max(dot(n, v), 0.0001);
    float vh = clamp(dot(v, h), 0.0, 1.0);
    // GGX distribution, Smith masking approximation and Schlick Fresnel.
    float a = roughness * roughness;
    float a2 = a * a;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float distribution = a2 / max(3.14159265 * d * d, 1e-7);
    float k = (roughness + 1.0) * (roughness + 1.0) * 0.125;
    float masking = nv / (nv * (1.0 - k) + k) * cosine / (cosine * (1.0 - k) + k);
    vec3 f0 = mix(vec3(0.04), base, metal);
    vec3 fresnel = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
    vec3 specular = distribution * masking * fresnel / max(4.0 * nv * cosine, 0.0001);
    vec3 diffuse = (1.0 - fresnel) * (1.0 - metal) * base / 3.14159265;
    return (diffuse + specular) * intensity * cosine;
}
#ifdef CASTREL_RICH
vec3 side(vec3 a, vec3 b) {
    vec3 across = cross(a, b);
    float sine = length(across);
    return across * (sine > 1e-4 ? atan(sine, dot(a, b)) / sine : 1.0);
}
// A panel shines to one side, with the power of a point of light far away from it.
vec3 panel(vec3 base, vec3 n, vec3 v, vec3 middle, vec3 right, vec3 up, vec3 color, float roughness, float metal) {
    vec3 ahead = cross(up, right);
    float area = length(ahead);
    ahead /= area;
    area *= 4.0;
    float gap = -dot(middle, ahead);
    if (gap <= 0.0) return vec3(0.0);
    vec3 a = normalize(middle - right - up), b = normalize(middle + right - up);
    vec3 c = normalize(middle + right + up), d = normalize(middle - right + up);
    vec3 flow = (side(a, b) + side(b, c) + side(c, d) + side(d, a)) / 6.28318531;
    if (dot(flow, middle) < 0.0) flow = -flow;
    float size = length(flow);
    // The part below the surface does not count.
    float share = max((size * size + dot(flow, n)) / (size + 1.0), 0.0);
    vec3 diffuse = (1.0 - metal) * 0.96 * base * color * share / area;
    // The shine comes from the place of the panel closest to the mirrored view.
    vec3 r = reflect(-v, n);
    float slope = -dot(r, ahead);
    vec3 hit = slope > 1e-3 ? r * (gap / slope) : r * 1e3;
    vec3 off = hit - middle;
    vec2 place = clamp(vec2(dot(off, right) / dot(right, right), dot(off, up) / dot(up, up)), -1.0, 1.0);
    vec3 l = middle + right * place.x + up * place.y;
    float dist2 = max(dot(l, l), 1e-6);
    l *= inversesqrt(dist2);
    float cosine = dot(n, l);
    if (cosine <= 0.0) return diffuse;
    roughness = max(roughness, 0.07);
    float alpha = roughness * roughness;
    float wide = min(alpha + 0.25 * sqrt(area / dist2), 1.0);
    vec3 h = normalize(l + v);
    float nh = max(dot(n, h), 0.0), nv = max(dot(n, v), 0.0001), vh = clamp(dot(v, h), 0.0, 1.0);
    float s = nh * nh * (alpha * alpha - 1.0) + 1.0;
    float k = (roughness + 1.0) * (roughness + 1.0) * 0.125;
    vec3 f0 = mix(vec3(0.04), base, metal);
    vec3 fresnel = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
    float shine = alpha * alpha / max(3.14159265 * s * s, 1e-7) * (alpha * alpha) / (wide * wide) /
        (4.0 * (nv * (1.0 - k) + k) * (cosine * (1.0 - k) + k));
    return diffuse + color * fresnel * (shine * cosine * max(-dot(l, ahead), 0.0) / (dist2 + area / 3.14159265));
}
vec3 lamps(vec3 base, vec3 n, vec3 v, float roughness, float metal) {
    vec4 seen = lampView * vec4(world, 1.0);
    ivec2 tile = ivec2(clamp((seen.xy / seen.w * 0.5 + 0.5) * 16.0, 0.0, 15.0));
    int near2 = (tile.y * 16 + tile.x) * 2;
    int deep = 512 + int(clamp((seen.z - lampDepth.x) * lampDepth.y, 0.0, 63.0)) * 2;
    vec3 sum = vec3(0.0);
    for (int word = 0; word * 32 < lampCount; ++word) {
        uint bits = lampCells[near2 + word / 4][word % 4] & lampCells[deep + word / 4][word % 4];
        while (bits != 0u) {
            uint lowest = bits & (~bits + 1u);
            bits ^= lowest;
            int at = (word * 32 + ((floatBitsToInt(float(lowest)) >> 23) & 255) - 127) * 4;
            vec4 place = lampData[at], dye = lampData[at + 1], way = lampData[at + 2], more = lampData[at + 3];
            vec3 delta = place.xyz - world;
            float dist2 = max(dot(delta, delta), 1e-6);
            float falloff = max(1.0 - dist2 / (place.w * place.w), 0.0);
            if (falloff == 0.0) continue;
            vec3 power = dye.rgb * dye.a * falloff * falloff;
            if (more.w > 0.0) {
                sum += panel(base, n, v, delta, way.xyz, more.xyz, power, roughness, metal);
                continue;
            }
            float cone = way.w < 0.0 ? 1.0 : smoothstep(way.w, more.x, dot(-delta * inversesqrt(dist2), way.xyz));
            power *= cone / (1.0 + dist2);
            if (cone > 0.0 && dot(n, delta) > 0.0) power *= reached(more.yz, place.w, way.xyz, -delta, n);
            sum += illuminate(base, n, v, delta * inversesqrt(dist2), power, roughness, metal);
        }
    }
    return sum;
}
#endif
#endif

void main() {
    vec4 texel = textured ? texture(baseMap, texcoord) : vec4(1.0);
    float alpha = texel.a * emissiveOpacity.a;
#ifndef CASTREL_FRAGMENT_STAGE
    if (alphaMode == 1 && alpha < materialSettings.x) discard;
    if (alphaMode != 2) alpha = 1.0;
#endif
    vec3 base = pow(texel.rgb * tint.rgb, vec3(2.2));
    float roughness = material.x;
    float metal = material.y;
    if (surfaceMapEnabled) {
        vec4 surfaceValues = texture(surfaceMap, texcoord);
        roughness *= surfaceValues.g;
        metal *= surfaceValues.b;
    }
    vec3 n = direction * inversesqrt(max(dot(direction, direction), 1e-8));
    if (normalMapEnabled) {
)glsl" CASTREL_BUMP R"glsl(    }
    vec3 emission = emissiveOpacity.rgb;
    if (emissionMapEnabled) emission *= pow(texture(emissiveMap,texcoord).rgb, vec3(2.2));
#ifdef CASTREL_FRAGMENT_STAGE
    SurfaceInput given = SurfaceInput(world, n, texcoord, eye,
                                      Surface(base, alpha, n, roughness, metal, emission));
#ifdef CASTREL_PIXEL_STAGE
    pixel = fn_main(given);
    alpha = pixel.a;
#else
    Surface finished = fn_main(given);
    base = max(finished.color, vec3(0.0));
    alpha = finished.alpha;
    n = finished.normal * inversesqrt(max(dot(finished.normal, finished.normal), 1e-8));
    roughness = clamp(finished.roughness, 0.0, 1.0);
    metal = clamp(finished.metallic, 0.0, 1.0);
    emission = finished.emission;
#endif
    if (alphaMode == 1 && alpha < materialSettings.x) discard;
    if (alphaMode != 2) alpha = 1.0;
#endif
#ifdef CASTREL_PIXEL_STAGE
    pixel.a = alpha;
#ifdef CASTREL_RICH
    facing = vec4(0.5, 0.5, 1.0, 1.0);
    shine = vec4(0.0, 0.0, 0.0, 1.0);
#endif
    if (film != 0) pixel.rgb = exposed(pixel.rgb);
#elif defined(CASTREL_DEPTH_STAGE)
    pixel = vec4(1.0);
#else
    vec3 toEye = eye - world;
    float distanceToEye = length(toEye);
    vec3 v = toEye / max(distanceToEye, 0.0001);
    vec3 hemi = mix(horizon * 0.32, zenith * 0.5 + vec3(0.55), n.y * 0.5 + 0.5);
    float ao = occlusionMapEnabled ?
        mix(1.0, texture(occlusionMap,texcoord).r, materialSettings.z) : 1.0;
#ifdef CASTREL_RICH
    // How much a surface reflects from this side, for all directions of the light together.
    float nv = max(dot(n, v), 0.0);
    vec4 fit = max(roughness, 0.03) * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float falling = min(fit.x * fit.x, exp2(-9.28 * nv)) * fit.x + fit.y;
    vec2 scale = vec2(-1.04, 1.04) * falling + fit.zw;
    vec3 mirrored = unlit ? vec3(0.0) : clamp(mix(vec3(0.04), base, metal) * scale.x + scale.y, 0.0, 1.0);
    facing = vec4(n * 0.5 + 0.5, 1.0);
    shine = vec4(mirrored * ao, roughness);
    vec3 color;
    if (unlit) {
        color = base;
    } else if (reflections > 0.0) {
        vec3 around = textureLod(surroundings, reflect(-v, n), roughness * 4.0).rgb;
        vec3 below = textureLod(surroundings, n, 5.0).rgb;
        color = base * tint.a + reflections * ao *
            (base * (1.0 - metal) * below * (1.0 - mirrored) + around * mirrored);
    } else {
        color = base * (ambient * hemi * ao + tint.a);
    }
#else
    vec3 color = unlit ? base : base * (ambient * hemi * ao + tint.a);
#endif
    if (!unlit) color += illuminate(base, n, v, sun, radiance, roughness, metal) * visibility(dot(n, sun));
    for (int i = 0; i < lightCount; ++i) {
        vec3 delta = lightPosition[i].xyz - world;
        float dist2 = max(dot(delta, delta), 1e-6);
        float radius = lightPosition[i].w;
        float falloff = max(1.0 - dist2 / (radius * radius), 0.0);
        float cone = lightDirection[i].w < 0.0 ? 1.0 :
            smoothstep(lightDirection[i].w, lightInner[i],
                       dot(-delta * inversesqrt(dist2), lightDirection[i].xyz));
        vec3 power = lightColor[i].rgb * lightColor[i].a * falloff * falloff * cone / (1.0 + dist2);
#ifdef CASTREL_RICH
        if (!unlit && falloff * cone > 0.0 && dot(n, delta) > 0.0) 
            power *= reached(lampShadow[i], radius, lightDirection[i].xyz, -delta, n);
#endif
        if (!unlit) color += illuminate(base, n, v, delta * inversesqrt(dist2), power, roughness, metal);
    }
#ifdef CASTREL_RICH
    if (!unlit && lampCount > 0) color += lamps(base, n, v, roughness, metal);
#endif
    color += emission;
    if (film == 0) {
        if (!unlit) color = color / (1.0 + color * 0.52);
        color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
    } else if (unlit) {
        color = exposed(pow(max(color, vec3(0.0)), vec3(1.0 / 2.2)));
    }
    float haze = fogRange.y > fogRange.x ?
        clamp((distanceToEye - fogRange.x) / (fogRange.y - fogRange.x), 0.0, 1.0) :
        1.0 - exp(-fog * distanceToEye);
    pixel = vec4(mix(color, film == 0 ? horizon : exposed(horizon), haze), alpha);
#endif
}
)glsl"
constexpr auto surfaceFragmentInputs = CASTREL_FRAGMENT_INPUTS;
constexpr auto surfaceFragmentMain = CASTREL_FRAGMENT_MAIN;
constexpr auto fragment = CASTREL_FRAG_HEADER CASTREL_FRAGMENT_INPUTS CASTREL_FRAGMENT_MAIN;
// The same surface with everything that only some scenes use.
inline std::string rich(std::string source) {
    return source.insert(source.find('\n') + 1, "#define CASTREL_RICH\n");
}

// Data instead of colors: 1 albedo, 2 normal, 3 depth, 4 material.
constexpr auto extract = CASTREL_FRAG_HEADER R"glsl(
in vec3 world;
in vec3 direction;
in vec2 texcoord;
flat in vec4 tint;
flat in vec4 emissiveOpacity;
flat in vec3 materialSettings;
out vec4 pixel;
uniform sampler2D baseMap;
uniform sampler2D normalMap;
uniform bool textured;
uniform bool normalMapEnabled;
uniform int alphaMode;
uniform mat4 view;
uniform int kind;
uniform vec2 range;
vec4 whole(float number) {
    uint bits = uint(number);
    return vec4(float(bits >> 16u), float((bits >> 8u) & 255u), float(bits & 255u), 255.0) / 255.0;
}
void main() {
    vec4 texel = textured ? texture(baseMap, texcoord) : vec4(1.0);
    if (alphaMode != 0 && texel.a * emissiveOpacity.a < (alphaMode == 1 ? materialSettings.x : 0.5)) discard;
    if (kind == 1) {
        pixel = vec4(texel.rgb * tint.rgb, 1.0);
    } else if (kind == 2) {
        vec3 n = direction * inversesqrt(max(dot(direction, direction), 1e-8));
        if (normalMapEnabled) {
)glsl" CASTREL_BUMP R"glsl(        }
        // Red points right, green up and blue at the camera.
        pixel = vec4((mat3(view) * n) * vec3(0.5, 0.5, -0.5) + 0.5, 1.0);
    } else if (kind == 3) {
        float depth = (view * vec4(world, 1.0)).z;
        pixel = whole(clamp((depth - range.x) / (range.y - range.x), 0.0, 1.0) * 16777215.0);
    } else {
        pixel = whole(tint.a);
    }
}
)glsl";

#define CASTREL_SCREEN_MAIN R"glsl(
out vec2 screen;
void main() {
    screen = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    gl_Position = vec4(screen, 1.0, 1.0);
}
)glsl"
constexpr auto screenVertex = CASTREL_SCREEN_MAIN;
// A cube from one strip, for questions about what hides it.
constexpr auto boxVertex = CASTREL_VERT_HEADER R"glsl(
uniform mat4 matrix;
void main() {
    int bit = 1 << gl_VertexID;
    gl_Position = matrix * vec4((0x287a & bit) != 0 ? 1.0 : -1.0, (0x02af & bit) != 0 ? 1.0 : -1.0,
                                (0x31e3 & bit) != 0 ? 1.0 : -1.0, 1.0);
}
)glsl";
constexpr auto boxFragment = CASTREL_FRAG_HEADER R"glsl(
out vec4 pixel;
void main() { pixel = vec4(1.0); }
)glsl";
constexpr auto skyVertex = CASTREL_VERT_HEADER CASTREL_SCREEN_MAIN;
constexpr auto skyFragment = CASTREL_FRAG_HEADER R"glsl(
in vec2 screen;
out vec4 pixel;
uniform mat4 view;
uniform vec2 slope;
uniform bool usePanorama;
uniform sampler2D panorama;
// Its colors are light already.
uniform bool ranged;
uniform vec3 zenith;
uniform vec3 horizon;
uniform vec3 sun;
uniform vec3 radiance;
)glsl" CASTREL_FILM R"glsl(
void main() {
    vec3 ray = normalize(transpose(mat3(view)) * vec3(screen * slope, 1.0));
    if (usePanorama) {
        vec2 uv = vec2(0.5 + atan(ray.x, ray.z) / 6.28318531,
                       0.5 - asin(clamp(ray.y,-1.0,1.0)) / 3.14159265);
        pixel = vec4(texture(panorama, uv).rgb, 1.0);
        if (film != 0 && !ranged) pixel.rgb = exposed(pixel.rgb);
        return;
    }
    vec3 base = mix(horizon, zenith, pow(clamp(ray.y * 1.6, 0.0, 1.0), 0.55));
    float alignment = clamp(dot(ray, sun), 0.0, 1.0);
    float halo = 0.025 * pow(alignment, 12.0) + 0.08 * pow(alignment, 260.0);
    float disc = smoothstep(0.99925, 0.99948, alignment);
    if (film == 0) pixel = vec4(base + radiance * (halo + disc), 1.0);
    else pixel = vec4(exposed(base + radiance * halo) + radiance * disc * 4.0, 1.0);
}
)glsl";

// Each line is a quad that faces the camera, with a thickness in units of the canvas.
constexpr auto lineVertex = CASTREL_VERT_HEADER R"glsl(
layout(location=0) in vec3 from;
layout(location=1) in vec3 to;
layout(location=2) in vec4 color;
layout(location=3) in float width;
uniform mat4 viewProjection;
uniform vec2 area;
uniform vec3 eye;
out vec4 dye;
out float distanceToEye;
void main() {
    vec4 a = viewProjection * vec4(from, 1.0), b = viewProjection * vec4(to, 1.0);
    vec3 start = from, end = to;
    float da = a.z + a.w, db = b.z + b.w;
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    dye = color;
    distanceToEye = 0.0;
    if (da <= 0.0 && db <= 0.0) return;
    if (da < 0.0) { float t = da / (da - db); a = mix(a, b, t); start = mix(start, end, t); }
    if (db < 0.0) { float t = db / (db - da); b = mix(b, a, t); end = mix(end, start, t); }
    vec2 p = a.xy / a.w * area, q = b.xy / b.w * area;
    vec2 along = q - p;
    float size = length(along);
    along = size > 1e-6 ? along / size : vec2(1.0, 0.0);
    bool last = gl_VertexID > 1;
    float side = (gl_VertexID & 1) == 0 ? -1.0 : 1.0;
    vec4 here = last ? b : a;
    vec2 place = (last ? q + along * width * 0.5 : p - along * width * 0.5) + vec2(-along.y, along.x) * side * width * 0.5;
    distanceToEye = length((last ? end : start) - eye);
    gl_Position = vec4(place / area * here.w, here.z - 0.00002 * here.w, here.w);
}
)glsl";
constexpr auto lineFragment = CASTREL_FRAG_HEADER CASTREL_FILM R"glsl(
in vec4 dye;
in float distanceToEye;
out vec4 pixel;
uniform vec3 horizon;
uniform float fog;
uniform vec2 fogRange;
void main() {
    float haze = fogRange.y > fogRange.x ?
        clamp((distanceToEye - fogRange.x) / (fogRange.y - fogRange.x), 0.0, 1.0) :
        1.0 - exp(-fog * distanceToEye);
    vec3 color = mix(dye.rgb, horizon, haze);
    pixel = vec4(film == 0 ? color : exposed(color), dye.a);
}
)glsl";

#define CASTREL_HAZE R"glsl(
uniform vec3 horizon;
uniform float fog;
uniform vec2 fogRange;
float hazeAt(float far) {
    return fogRange.y > fogRange.x ? clamp((far - fogRange.x) / (fogRange.y - fogRange.x), 0.0, 1.0)
                                   : 1.0 - exp(-fog * far);
}
)glsl"
constexpr auto cloudVertex = CASTREL_VERT_HEADER R"glsl(
layout(location=0) in vec4 start;
layout(location=1) in vec4 motion;
layout(location=2) in vec4 own;
uniform mat4 viewProjection;
uniform mat4 place;
uniform vec3 right;
uniform vec3 up;
uniform vec3 eye;
uniform vec3 gravity;
uniform float time;
uniform float drag;
uniform float size;
uniform float stretch;
uniform float speed;
uniform ivec3 grid;
uniform vec2 sizes[8];
uniform float places[8];
uniform vec4 colors[8];
uniform ivec2 counts;
out vec2 texcoord;
out vec4 dye;
out float distanceToEye;
void main() {
    float age = time - start.w, life = motion.w;
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    texcoord = vec2(0.0);
    dye = vec4(0.0);
    distanceToEye = 0.0;
    if (age < 0.0 || age >= life) return;
    float t = age / life;
    vec3 position, velocity;
    if (drag > 0.0001) {
        float rest = exp(-drag * age);
        vec3 most = gravity / drag;
        position = start.xyz + (motion.xyz - most) * (1.0 - rest) / drag + most * age;
        velocity = (motion.xyz - most) * rest + most;
    } else {
        position = start.xyz + motion.xyz * age + gravity * (0.5 * age * age);
        velocity = motion.xyz + gravity * age;
    }
    float large = sizes[0].y;
    for (int i = 1; i < counts.x; ++i)
        large = mix(large, sizes[i].y, clamp((t - sizes[i - 1].x) / max(sizes[i].x - sizes[i - 1].x, 0.00001), 0.0, 1.0));
    dye = colors[0];
    for (int i = 1; i < counts.y; ++i)
        dye = mix(dye, colors[i], clamp((t - places[i - 1]) / max(places[i] - places[i - 1], 0.00001), 0.0, 1.0));
    large *= size * own.x;
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    vec2 offset = vec2(corner.x - 0.5, 0.5 - corner.y);
    vec3 center = (place * vec4(position, 1.0)).xyz;
    vec3 across = right, along = up;
    float length_ = large;
    if (stretch > 0.0) {
        // Lies along its way on the screen, longer the faster it is.
        vec3 way = mat3(place) * velocity;
        vec2 seen = vec2(dot(way, right), dot(way, up));
        float fast = length(seen);
        vec2 turned = fast > 0.00001 ? seen / fast : vec2(0.0, 1.0);
        along = right * turned.x + up * turned.y;
        across = right * turned.y - up * turned.x;
        length_ += fast * stretch;
    } else {
        float angle = own.z + own.w * age, c = cos(angle), s = sin(angle);
        offset = vec2(offset.x * c - offset.y * s, offset.x * s + offset.y * c);
    }
    vec3 world = center + across * offset.x * large + along * offset.y * length_;
    int frames = grid.x * grid.y;
    int index = grid.z == 0 ? min(int(t * float(frames)), frames - 1)
              : grid.z == 1 ? min(int(own.y * float(frames)), frames - 1)
                            : int(own.y * float(frames) + age * speed) % frames;
    texcoord = (vec2(index % grid.x, index / grid.x) + corner) / vec2(grid.xy);
    distanceToEye = length(world - eye);
    gl_Position = viewProjection * vec4(world, 1.0);
}
)glsl";
constexpr auto cloudFragment = CASTREL_FRAG_HEADER CASTREL_FILM CASTREL_HAZE R"glsl(
in vec2 texcoord;
in vec4 dye;
in float distanceToEye;
out vec4 pixel;
uniform sampler2D image;
uniform bool textured;
uniform float brightness;
void main() {
    vec4 color = dye;
    if (textured) color *= texture(image, texcoord);
    if (color.a <= 0.002) discard;
    color.rgb = mix(color.rgb, horizon, hazeAt(distanceToEye));
    pixel = film == 0 ? vec4(color.rgb * min(brightness, 1.0), color.a) : vec4(exposed(color.rgb) * brightness, color.a);
}
)glsl";
constexpr auto ribbonVertex = CASTREL_VERT_HEADER R"glsl(
layout(location=0) in vec3 position;
layout(location=1) in vec4 color;
uniform mat4 viewProjection;
uniform vec3 eye;
out vec4 dye;
out float distanceToEye;
void main() {
    dye = color;
    distanceToEye = length(position - eye);
    gl_Position = viewProjection * vec4(position, 1.0);
}
)glsl";
constexpr auto ribbonFragment = CASTREL_FRAG_HEADER CASTREL_FILM CASTREL_HAZE R"glsl(
in vec4 dye;
in float distanceToEye;
out vec4 pixel;
void main() {
    vec3 color = mix(dye.rgb, horizon, hazeAt(distanceToEye));
    pixel = vec4(film == 0 ? color : exposed(color), dye.a);
}
)glsl";

constexpr auto spreadFragment = CASTREL_FRAG_HEADER R"glsl(
in vec2 screen;
out vec4 pixel;
uniform sampler2D source;
uniform vec2 texel;
uniform vec4 range;
uniform int stage;
vec3 take(vec2 uv) { return min(texture(source, uv).rgb, vec3(1000.0)); }
void main() {
    vec2 uv = screen * 0.5 + 0.5;
    if (stage == 2) {
        vec3 sum = take(uv) * 4.0;
        for (int i = 0; i < 4; ++i) {
            vec2 way = vec2(float(i & 1) * 2.0 - 1.0, float(i >> 1) * 2.0 - 1.0);
            sum += take(uv + way * texel) + (take(uv + vec2(way.x, 0.0) * texel) +
                                             take(uv + vec2(0.0, way.y) * texel));
        }
        pixel = vec4(sum / 16.0, 1.0);
        return;
    }
    vec3 sum = vec3(0.0);
    float weights = 0.0;
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 2; ++x) {
            vec3 color = take(uv + (vec2(x, y) * 2.0 - 1.0) * texel);
            // One very bright pixel would flicker as it moves.
            float weight = stage == 0 ? 1.0 / (1.0 + max(max(color.r, color.g), color.b)) : 1.0;
            sum += color * weight;
            weights += weight;
        }
    }
    vec3 color = sum / weights;
    if (stage == 0) {
        float bright = max(max(color.r, color.g), color.b) * range.y;
        color *= max(bright - range.x, 0.0) / max(bright, 1e-4);
    }
    pixel = vec4(color, 1.0);
}
)glsl";

constexpr auto lensFragment = CASTREL_FRAG_HEADER R"glsl(
in vec2 screen;
out vec4 pixel;
uniform sampler2D source;
uniform sampler2D glow;
uniform float exposure;
uniform float bloom;
uniform int curve;
vec3 develop(vec3 light) {
    vec3 c = max(light * exposure, vec3(0.0));
    if (curve == 1) {
        c *= 0.6;
        c = clamp(c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
    } else if (curve == 2) {
        // Leaves dark and medium colors alone and turns bright ones white.
        float least = min(c.r, min(c.g, c.b));
        c -= least < 0.08 ? least - 6.25 * least * least : 0.04;
        float peak = max(c.r, max(c.g, c.b));
        if (peak >= 0.76) {
            float limit = 1.0 - 0.0576 / (peak - 0.52);
            c *= limit / peak;
            c = mix(vec3(limit), c, 1.0 / (0.15 * (peak - limit) + 1.0));
        }
    } else if (curve == 0) {
        c = c / (1.0 + c * 0.52);
    }
    return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
}
void main() {
    vec2 uv = screen * 0.5 + 0.5;
    vec4 light = texture(source, uv);
    vec3 halo = bloom > 0.0 ? texture(glow, uv).rgb * bloom : vec3(0.0);
    float alpha = clamp(light.a, 0.0, 1.0);
    vec3 color = develop(light.rgb / max(alpha, 1e-3) + halo) * alpha;
    if (alpha < 1.0) color += develop(halo) * (1.0 - alpha);
    pixel = vec4(color, alpha);
}
)glsl";
// The six sides of the surroundings: from the sky, blurred for rough surfaces, and all light together.
constexpr auto surroundFragment = CASTREL_FRAG_HEADER R"glsl(
in vec2 screen;
out vec4 pixel;
uniform int side;
uniform int stage;
uniform float roughness;
uniform float width;
uniform sampler2D panorama;
uniform bool usePanorama;
uniform bool ranged;
uniform vec3 zenith;
uniform vec3 horizon;
uniform samplerCube source;
vec3 direction(vec2 p) {
    if (side == 0) return vec3(1.0, -p.y, -p.x);
    if (side == 1) return vec3(-1.0, -p.y, p.x);
    if (side == 2) return vec3(p.x, 1.0, p.y);
    if (side == 3) return vec3(p.x, -1.0, -p.y);
    if (side == 4) return vec3(p.x, -p.y, 1.0);
    return vec3(-p.x, -p.y, -1.0);
}
vec3 light(vec3 ray) {
    if (!usePanorama)
        return pow(mix(horizon, zenith, pow(clamp(ray.y * 1.6, 0.0, 1.0), 0.55)), vec3(2.2));
    vec2 uv = vec2(0.5 + atan(ray.x, ray.z) / 6.28318531, 0.5 - asin(clamp(ray.y, -1.0, 1.0)) / 3.14159265);
    vec3 color = textureLod(panorama, uv, 0.0).rgb;
    return ranged ? min(color, vec3(200.0)) : pow(color, vec3(2.2));
}
float spread(uint bits) {
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}
void main() {
    if (stage == 0) {
        vec3 sum = vec3(0.0);
        for (int i = 0; i < 16; ++i) {
            vec2 shift = (vec2(float(i & 3), float(i >> 2)) - 1.5) * 0.25;
            sum += light(normalize(direction(screen + shift * 2.0 / width)));
        }
        pixel = vec4(sum / 16.0, 1.0);
        return;
    }
    vec3 n = normalize(direction(screen));
    vec3 up = abs(n.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 right = normalize(cross(up, n));
    up = cross(n, right);
    const int count = 64;
    vec3 sum = vec3(0.0);
    float weights = 0.0;
    float a = roughness * roughness;
    for (int i = 0; i < count; ++i) {
        float turn = 6.28318531 * (float(i) + 0.5) / float(count);
        float part = spread(uint(i));
        if (stage == 2) {
            // More rays where the light falls steeply.
            float s = sqrt(part), c = sqrt(1.0 - part);
            sum += textureLod(source, right * (cos(turn) * s) + up * (sin(turn) * s) + n * c, 4.0).rgb;
            weights += 1.0;
            continue;
        }
        float c = sqrt((1.0 - part) / (1.0 + (a * a - 1.0) * part));
        float s = sqrt(1.0 - c * c);
        vec3 h = right * (cos(turn) * s) + up * (sin(turn) * s) + n * c;
        vec3 l = 2.0 * c * h - n;
        float cosine = dot(n, l);
        if (cosine <= 0.0) continue;
        float d = c * c * (a * a - 1.0) + 1.0;
        float density = a * a / (3.14159265 * d * d) * 0.25;
        float level = 0.5 * log2(6.0 * 256.0 * 256.0 / (12.5663706 * float(count) * density)) + 1.0;
        sum += textureLod(source, l, clamp(level, 0.0, 8.0)).rgb * cosine;
        weights += cosine;
    }
    pixel = vec4(sum / max(weights, 1e-4), 1.0);
}
)glsl";

#define CASTREL_SPACE R"glsl(
uniform sampler2D depth;
// How the camera projects: x, y, and depth with a scale and an offset.
uniform vec4 space;
uniform bool flatView;
float ahead(float d) {
    d = d * 2.0 - 1.0;
    return flatView ? (d - space.w) / space.z : space.w / (d - space.z);
}
vec3 placed(vec2 uv, float z) { return vec3((uv * 2.0 - 1.0) / space.xy * (flatView ? 1.0 : z), z); }
vec3 placeAt(vec2 uv) {
    // The middle of the pixel that holds this depth.
    vec2 size = vec2(textureSize(depth, 0));
    uv = (clamp(floor(uv * size), vec2(0.0), size - 1.0) + 0.5) / size;
    return placed(uv, ahead(textureLod(depth, uv, 0.0).r));
}
)glsl"
constexpr auto occlusionFragment = CASTREL_FRAG_HEADER R"glsl(
in vec2 screen;
out vec4 pixel;
uniform int stage;
uniform vec2 texel;
uniform vec3 amount;
uniform vec3 haze;
uniform sampler2D source;
)glsl" CASTREL_SPACE R"glsl(
void main() {
    vec2 uv = screen * 0.5 + 0.5;
    if (stage == 0) uv = (floor(gl_FragCoord.xy) * 2.0 + 0.5) / vec2(textureSize(depth, 0));
    float d = textureLod(depth, uv, 0.0).r;
    if (stage == 0) {
        pixel = vec4(1.0, 60000.0, 0.0, 1.0);
        if (d >= 1.0) return;
        vec3 p = placed(uv, ahead(d));
        // The flatter neighbor on each axis belongs to the same surface.
        vec3 a = placeAt(uv + vec2(texel.x, 0.0)) - p, b = p - placeAt(uv - vec2(texel.x, 0.0));
        vec3 dx = abs(a.z) < abs(b.z) ? a : b;
        a = placeAt(uv + vec2(0.0, texel.y)) - p; b = p - placeAt(uv - vec2(0.0, texel.y));
        vec3 dy = abs(a.z) < abs(b.z) ? a : b;
        vec3 n = normalize(cross(dy, dx));
        float radius = amount.y;
        vec2 reach = radius * space.xy * 0.5 / (flatView ? 1.0 : p.z);
        reach *= min(1.0, 0.25 / max(reach.x, reach.y));
        float turn = 6.28318531 * fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
        float sum = 0.0;
        for (int i = 0; i < 14; ++i) {
            float part = (float(i) + 0.5) / 14.0;
            float angle = turn + part * 6.28318531 * 5.0;
            vec3 v = placeAt(uv + vec2(cos(angle), sin(angle)) * part * reach) - p;
            float near2 = dot(v, v);
            float fade = max(1.0 - near2 / (radius * radius), 0.0);
            sum += fade * max(dot(v, n) - 0.01 * radius - 0.002 * p.z, 0.0) / (sqrt(near2) + 0.05 * radius);
        }
        pixel = vec4(clamp(1.0 - amount.x * sum * 6.5 / 14.0, 0.0, 1.0), min(p.z, 60000.0), 0.0, 1.0);
        return;
    }
    if (stage < 3) {
        vec2 way = stage == 1 ? vec2(texel.x, 0.0) : vec2(0.0, texel.y);
        vec2 middle = textureLod(source, uv, 0.0).rg;
        float sum = middle.r, weights = 1.0;
        for (int i = -3; i <= 3; ++i) {
            if (i == 0) continue;
            vec2 other = textureLod(source, uv + way * float(i), 0.0).rg;
            float weight = max(0.0, 1.0 - abs(other.g - middle.g) / (0.1 * amount.y + 0.02 * middle.g));
            sum += other.r * weight;
            weights += weight;
        }
        pixel = vec4(sum / weights, middle.g, 0.0, 1.0);
        return;
    }
    if (d >= 1.0) discard;
    float z = ahead(d);
    vec2 size = vec2(textureSize(source, 0));
    vec2 at = uv * size - 0.5;
    vec2 base = floor(at), part = at - base;
    float sum = 0.0, weights = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec2 corner = vec2(float(i & 1), float(i >> 1));
        vec2 other = textureLod(source, (base + corner + 0.5) / size, 0.0).rg;
        vec2 near2 = mix(1.0 - part, part, corner);
        float weight = near2.x * near2.y * max(1e-3, 1.0 - abs(other.g - z) / (0.1 * amount.y + 0.02 * z)) + 1e-5;
        sum += other.r * weight;
        weights += weight;
    }
    float far2 = length(placed(uv, z));
    float mist = haze.z > haze.y ? clamp((far2 - haze.y) / (haze.z - haze.y), 0.0, 1.0) : 1.0 - exp(-haze.x * far2);
    pixel = vec4(vec3(mix(sum / weights, 1.0, mist)), 1.0);
}
)glsl";

constexpr auto mirrorFragment = CASTREL_FRAG_HEADER R"glsl(
in vec2 screen;
out vec4 pixel;
uniform sampler2D source;
uniform sampler2D facing;
uniform sampler2D shine;
uniform samplerCube surroundings;
uniform float reflections;
uniform float strength;
uniform mat4 view;
uniform vec3 haze;
)glsl" CASTREL_SPACE R"glsl(
void main() {
    vec2 uv = screen * 0.5 + 0.5;
    vec4 surface = textureLod(shine, uv, 0.0);
    float d = textureLod(depth, uv, 0.0).r;
    float peak = max(max(surface.r, surface.g), surface.b);
    if (d >= 1.0 || peak < 0.01 || surface.a > 0.7) discard;
    vec3 n = normalize(mat3(view) * (textureLod(facing, uv, 0.0).xyz * 2.0 - 1.0));
    vec3 p = placed(uv, ahead(d));
    vec3 toward = flatView ? vec3(0.0, 0.0, 1.0) : normalize(p);
    vec3 ray = reflect(toward, n);
    p += n * p.z * 0.003;
    // A ray towards the camera finds nothing on the screen.
    float reach = ray.z < 0.0 ? min(p.z * 0.9 / -ray.z, p.z * 4.0) : p.z * 4.0 + 10.0;
    vec3 end = p + ray * reach;
    float k0 = flatView ? 1.0 : 1.0 / p.z, k1 = flatView ? 1.0 : 1.0 / end.z;
    vec2 s0 = p.xy * k0 * space.xy, s1 = end.xy * k1 * space.xy;
    vec2 way = s1 - s0;
    // Stop at the edge of the picture.
    vec2 leave = (sign(way) * 1.02 - s0) / (sign(way) * max(abs(way), vec2(1e-6)));
    float last = clamp(min(leave.x, leave.y), 0.0, 1.0);
    const int steps = 48;
    float shake = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
    float before = 0.0, found = -1.0;
    bool open = true;
    for (int i = 0; i < steps; ++i) {
        float t = last * (float(i) + 0.5 + 0.5 * shake) / float(steps);
        float z = flatView ? mix(p.z, end.z, t) : 1.0 / mix(k0, k1, t);
        bool behind = z > ahead(textureLod(depth, (s0 + way * t) * 0.5 + 0.5, 0.0).r);
        if (behind && open) {
            float a = before, b = t, gap = 0.0;
            for (int j = 0; j < 7; ++j) {
                float middle = (a + b) * 0.5;
                z = flatView ? mix(p.z, end.z, middle) : 1.0 / mix(k0, k1, middle);
                gap = z - ahead(textureLod(depth, (s0 + way * middle) * 0.5 + 0.5, 0.0).r);
                if (gap > 0.0) b = middle; else a = middle;
            }
            // Otherwise the ray passes behind something.
            if (abs(gap) < 0.02 * z) { found = b; break; }
        }
        open = !behind;
        before = t;
    }
    if (found < 0.0) discard;
    vec2 hit = (s0 + way * found) * 0.5 + 0.5;
    if (textureLod(depth, hit, 0.0).r >= 1.0) discard;
    // What faces away from the ray would show its other side.
    vec3 other = mat3(view) * (textureLod(facing, hit, 0.0).xyz * 2.0 - 1.0);
    float sure = 1.0 - smoothstep(-0.05, 0.1, dot(other, ray));
    vec2 border = min(hit, 1.0 - hit);
    sure *= smoothstep(0.0, 0.08, min(border.x, border.y)) * (1.0 - smoothstep(0.4, 0.7, surface.a));
    sure *= smoothstep(-0.9, -0.5, ray.z);
    vec3 color = min(textureLod(source, hit, surface.a * 6.0).rgb, vec3(100.0));
    if (reflections > 0.0)
        color -= textureLod(surroundings, transpose(mat3(view)) * ray, surface.a * 4.0).rgb * reflections;
    float far2 = length(p);
    float mist = haze.z > haze.y ? clamp((far2 - haze.y) / (haze.z - haze.y), 0.0, 1.0) : 1.0 - exp(-haze.x * far2);
    pixel = vec4(color * surface.rgb * (sure * strength * (1.0 - mist)), 0.0);
}
)glsl";

constexpr auto silhouetteFragment = CASTREL_FRAG_HEADER R"glsl(
in vec2 texcoord;
flat in vec4 emissiveOpacity;
flat in vec3 materialSettings;
out vec4 pixel;
uniform sampler2D baseMap;
uniform bool textured;
uniform int alphaMode;
uniform vec4 mark;
void main() {
    float alpha = textured ? texture(baseMap, texcoord).a : 1.0;
    if (alphaMode == 1 && alpha * emissiveOpacity.a < materialSettings.x) discard;
    pixel = mark;
}
)glsl";
constexpr auto contourFragment = CASTREL_FRAG_HEADER R"glsl(
in vec2 screen;
out vec4 pixel;
uniform sampler2D source;
uniform vec2 texel;
uniform float width;
void main() {
    vec2 uv = screen * 0.5 + 0.5;
    if (textureLod(source, uv, 0.0).a > 0.0) discard;
    vec3 color = vec3(0.0);
    float cover = 0.0;
    int rings = int(clamp(ceil(width * 0.5), 1.0, 8.0));
    for (int r = 1; r <= rings; ++r) {
        float distance = width * float(r) / float(rings);
        int count = r * 4 + 8;
        for (int i = 0; i < count; ++i) {
            float angle = 6.28318531 * float(i) / float(count);
            vec4 found = textureLod(source, uv + vec2(cos(angle), sin(angle)) * distance * texel, 0.0);
            // The alpha of a mark is the width of its line.
            float inside = clamp(found.a * 256.0 - distance + 0.5, 0.0, 1.0) * step(0.001, found.a);
            if (inside > cover) { cover = inside; color = found.rgb; }
        }
    }
    if (cover <= 0.0) discard;
    pixel = vec4(color, cover);
}
)glsl";
#undef CASTREL_VERT_HEADER
#undef CASTREL_FRAG_HEADER
} // namespace castrel::shader
