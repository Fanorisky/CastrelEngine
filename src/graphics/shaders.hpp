#pragma once

namespace castrel::shader {
// Keep shader sources inside the platform library so a standalone executable
// can start with only its game assets, independent of its working directory.
constexpr auto vertex = R"glsl(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in mat4 model;
layout(location=7) in vec4 albedoEmission;
layout(location=8) in vec3 surface;
layout(location=9) in vec4 emissiveOpacityIn;
layout(location=10) in vec3 materialSettingsIn;
uniform mat4 viewProjection;
out vec3 world;
out vec3 direction;
out vec2 texcoord;
flat out vec4 tint;
flat out vec2 material;
flat out vec4 emissiveOpacity;
flat out vec3 materialSettings;
void main() {
    vec4 point = model * vec4(position, 1.0);
    world = point.xyz;
    // Rotation and non-uniform scale have orthogonal columns.
    mat3 basis = mat3(model);
    vec3 lengths = vec3(dot(basis[0], basis[0]), dot(basis[1], basis[1]), dot(basis[2], basis[2]));
    direction = normalize(basis * (normal / lengths));
    texcoord = uv * surface.z;
    tint = albedoEmission;
    material = surface.xy;
    emissiveOpacity = emissiveOpacityIn;
    materialSettings = materialSettingsIn;
    gl_Position = viewProjection * point;
}
)glsl";

constexpr auto depth = R"glsl(#version 330 core
in vec2 texcoord;
uniform sampler2D baseMap;
uniform bool textured;
void main() {
    if (textured && texture(baseMap, texcoord).a < 0.5) discard;
}
)glsl";

constexpr auto fragment = R"glsl(#version 330 core
in vec3 world;
in vec3 direction;
in vec2 texcoord;
flat in vec4 tint;
flat in vec2 material;
flat in vec4 emissiveOpacity;
flat in vec3 materialSettings;
out vec4 pixel;
uniform sampler2D baseMap;
uniform bool textured;
uniform vec3 eye;
uniform vec3 sun;
uniform vec3 radiance;
uniform vec3 horizon;
uniform vec3 zenith;
uniform float ambient;
uniform float fog;
uniform bool shadows;
uniform mat4 lightMatrix;
uniform sampler2DShadow shadowMap;
uniform sampler2D surfaceMap;
uniform sampler2D normalMap;
uniform sampler2D emissiveMap;
uniform sampler2D occlusionMap;
uniform bool baseMapEnabled;
uniform bool surfaceMapEnabled;
uniform bool normalMapEnabled;
uniform bool emissionMapEnabled;
uniform bool occlusionMapEnabled;
uniform int alphaMode;
uniform float alphaCutoff;
uniform float normalScale;
uniform float occlusionStrength;
uniform bool unlit;
uniform int lightCount;
uniform vec4 lightPosition[16];
uniform vec4 lightColor[16];
uniform vec4 lightDirection[16];

float visibility(float cosine) {
    if (!shadows || cosine <= 0.0) return 1.0;
    vec3 p = (lightMatrix * vec4(world, 1.0)).xyz * 0.5 + 0.5;
    if (any(lessThanEqual(p, vec3(0.0))) || any(greaterThanEqual(p, vec3(1.0)))) return 1.0;
    float texel = 1.0 / float(textureSize(shadowMap, 0).x);
    p.z -= texel * (0.35 + 1.4 * (1.0 - cosine));
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x)
            sum += texture(shadowMap, vec3(p.xy + vec2(x, y) * texel, p.z));
    }
    vec2 border = min(p.xy, 1.0 - p.xy);
    return mix(1.0, sum / 9.0, smoothstep(0.0, 0.04, min(border.x, border.y)));
}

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

void main() {
    vec4 texel = textured ? texture(baseMap, texcoord) : vec4(1.0);
    float alpha = texel.a * emissiveOpacity.a;
    if (!baseMapEnabled) alpha = emissiveOpacity.a;
    if (alphaMode == 1 && alpha < max(alphaCutoff, materialSettings.x)) discard;
    if (alphaMode == 0) alpha = 1.0;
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
        vec3 dp1 = dFdx(world), dp2 = dFdy(world);
        vec2 duv1 = dFdx(texcoord), duv2 = dFdy(texcoord);
        vec3 tangent = dp1 * duv2.y - dp2 * duv1.y;
        vec3 bitangent = -dp1 * duv2.x + dp2 * duv1.x;
        float determinant = length(tangent);
        if (determinant > 1e-8) {
            tangent /= determinant;
            bitangent = normalize(bitangent);
            vec3 sampleNormal = texture(normalMap,texcoord).xyz * 2.0 - 1.0;
            sampleNormal.xy *= normalScale * materialSettings.y;
            n = normalize(mat3(tangent,bitangent,n) * sampleNormal);
        }
    }
    vec3 toEye = eye - world;
    float distanceToEye = length(toEye);
    vec3 v = toEye / max(distanceToEye, 0.0001);
    vec3 hemi = mix(horizon * 0.32, zenith * 0.5 + vec3(0.55), n.y * 0.5 + 0.5);
    vec3 color = unlit ? base + emissiveOpacity.rgb : base * (ambient * hemi + tint.a);
    if (!unlit) color += illuminate(base, n, v, sun, radiance, roughness, metal) * visibility(dot(n, sun));
    for (int i = 0; i < lightCount; ++i) {
        vec3 delta = lightPosition[i].xyz - world;
        float dist2 = max(dot(delta, delta), 1e-6);
        float radius = lightPosition[i].w;
        float falloff = max(1.0 - dist2 / (radius * radius), 0.0);
        float cone = lightDirection[i].w < 0.0 ? 1.0 :
            smoothstep(lightDirection[i].w, min(1.0, lightDirection[i].w + 0.12),
                       dot(normalize(world-lightPosition[i].xyz),normalize(lightDirection[i].xyz)));
        vec3 power = lightColor[i].rgb * lightColor[i].a * falloff * falloff * cone / (1.0 + dist2);
        if (!unlit) color += illuminate(base, n, v, delta * inversesqrt(dist2), power, roughness, metal);
    }
    // A soft highlight shoulder preserves the hue of the diffuse range.
    color = color / (1.0 + color * 0.52);
    color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
    if (emissionMapEnabled) color += pow(texture(emissiveMap,texcoord).rgb,vec3(2.2)) * emissiveOpacity.rgb;
    else color += emissiveOpacity.rgb;
    if (occlusionMapEnabled)
        color *= mix(1.0, texture(occlusionMap,texcoord).r, occlusionStrength * materialSettings.z);
    float haze = 1.0 - exp(-fog * distanceToEye);
    pixel = vec4(mix(color, horizon, haze), alpha);
}
)glsl";

constexpr auto skyVertex = R"glsl(#version 330 core
out vec2 screen;
void main() {
    screen = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    gl_Position = vec4(screen, 1.0, 1.0);
}
)glsl";
constexpr auto skyFragment = R"glsl(#version 330 core
in vec2 screen;
out vec4 pixel;
uniform mat4 view;
uniform vec2 slope;
uniform vec3 zenith;
uniform vec3 horizon;
uniform vec3 sun;
uniform vec3 radiance;
void main() {
    vec3 ray = normalize(transpose(mat3(view)) * vec3(screen * slope, 1.0));
    vec3 base = mix(horizon, zenith, pow(clamp(ray.y * 1.6, 0.0, 1.0), 0.55));
    float alignment = clamp(dot(ray, sun), 0.0, 1.0);
    float halo = 0.025 * pow(alignment, 12.0) + 0.08 * pow(alignment, 260.0);
    float disc = smoothstep(0.99925, 0.99948, alignment);
    pixel = vec4(base + radiance * (halo + disc), 1.0);
}
)glsl";
} // namespace castrel::shader
