#version 460 core
// Lighting pass of the deferred renderer: one fullscreen pass reads the G-buffer and lights every pixel once with
// the sun (with shadows), image-based lighting and up to kMaxLights point lights. Output is linear HDR.
in vec2 vUV;

uniform sampler2D gAlbedoMetal;
uniform sampler2D gNormalRough;
uniform sampler2D gEmission;
uniform sampler2D gDepth;
uniform mat4 uInvViewProj;         // clip space back to world, to rebuild positions from depth
uniform vec3 uCameraPos;

uniform vec3 uLightDir;            // direction towards the sun
uniform vec3 uLightColor;
uniform float uLightIntensity;
uniform sampler2DShadow uShadowMap;
uniform mat4 uLightSpace;
uniform bool uShadows;
uniform float uShadowBias;         // slope-scaled depth bias

uniform float uSkyLight;           // environment strength
uniform samplerCube uIrradianceMap; // diffuse image-based lighting
uniform samplerCube uPrefilterMap;  // specular image-based lighting, one roughness per mip
uniform sampler2D uBrdfLut;         // split-sum environment BRDF: scale and bias on F0
uniform float uPrefilterMaxLod;

const int kMaxLights = 64;
uniform int uPointCount;
uniform vec4 uPointPosRadius[kMaxLights]; // world position, radius of influence
uniform vec3 uPointColor[kMaxLights];     // radiance scale

out vec4 fragColor;

const float PI = 3.14159265359;

// Cook-Torrance microfacet BRDF terms (GGX distribution, Smith-Schlick geometry, Schlick Fresnel).
float distributionGGX(float NdotH, float a) {
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}
float geometrySmith(float NdotV, float NdotL, float roughness) {
    float k = (roughness + 1.0) * (roughness + 1.0) / 8.0; // direct-light remapping
    return NdotV / (NdotV * (1.0 - k) + k) * NdotL / (NdotL * (1.0 - k) + k);
}
vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(1.0 - cosTheta, 5.0);
}
// Fresnel for image-based lighting: rough surfaces get less of the grazing-angle boost.
vec3 fresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness) {
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(1.0 - cosTheta, 5.0);
}

// Light reflected towards v from radiance arriving along l.
vec3 shade(vec3 n, vec3 v, vec3 l, vec3 radiance, vec3 albedo, float metallic, float roughness, vec3 F0) {
    vec3 h = normalize(l + v);
    float NdotL = max(dot(n, l), 0.0), NdotV = max(dot(n, v), 1e-4), NdotH = max(dot(n, h), 0.0);
    vec3 F = fresnelSchlick(max(dot(h, v), 0.0), F0);
    vec3 specular = distributionGGX(NdotH, roughness * roughness) * geometrySmith(NdotV, NdotL, roughness) * F
                    / (4.0 * NdotV * max(NdotL, 1e-4));
    vec3 kD = (1.0 - F) * (1.0 - metallic); // energy not reflected is diffused; metals have no diffuse
    return (kD * albedo / PI + specular) * radiance * NdotL;
}

// 0 = fully shadowed, 1 = fully lit. 3x3 taps, each a hardware-filtered 2x2 comparison.
float shadowFactor(vec3 pos, vec3 n, vec3 l) {
    vec4 ls = uLightSpace * vec4(pos, 1.0);
    vec3 p = ls.xyz / ls.w * 0.5 + 0.5;
    if (p.z > 1.0) return 1.0; // beyond the light's far plane
    float bias = max(uShadowBias * (1.0 - dot(n, l)), uShadowBias * 0.2);
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float lit = 0.0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            lit += texture(uShadowMap, vec3(p.xy + vec2(x, y) * texel, p.z - bias));
    return lit / 9.0;
}

void main() {
    vec4 emission = texture(gEmission, vUV);
    if (emission.a > 0.5) { // sky: already final light
        fragColor = vec4(emission.rgb, 1.0);
        return;
    }
    float depth = texture(gDepth, vUV).r;
    if (depth >= 1.0) { // nothing drawn here
        fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec4 world = uInvViewProj * vec4(vUV * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec3 pos = world.xyz / world.w;

    vec4 am = texture(gAlbedoMetal, vUV), nr = texture(gNormalRough, vUV);
    vec3 albedo = am.rgb, n = normalize(nr.xyz);
    float metallic = am.a, roughness = nr.a;
    vec3 v = normalize(uCameraPos - pos);
    vec3 F0 = mix(vec3(0.04), albedo, metallic); // dielectrics reflect ~4%, metals tint by albedo

    // Sun, with shadows.
    vec3 l = normalize(uLightDir);
    float shadow = uShadows ? shadowFactor(pos, n, l) : 1.0;
    vec3 color = shadow * shade(n, v, l, uLightColor * uLightIntensity, albedo, metallic, roughness, F0);

    // Point lights: windowed inverse-square falloff (Karis 2013), zero at the radius.
    for (int i = 0; i < uPointCount; ++i) {
        vec3 toLight = uPointPosRadius[i].xyz - pos;
        float d = length(toLight), r = uPointPosRadius[i].w;
        if (d >= r) continue;
        float window = clamp(1.0 - pow(d / r, 4.0), 0.0, 1.0);
        vec3 radiance = uPointColor[i] * window * window / (d * d + 1.0);
        color += shade(n, v, toLight / d, radiance, albedo, metallic, roughness, F0);
    }

    // Image-based lighting (split-sum).
    float NdotV = max(dot(n, v), 1e-4);
    vec3 kS = fresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 envDiffuse = (1.0 - kS) * (1.0 - metallic) * texture(uIrradianceMap, n).rgb * albedo;
    vec2 brdf = texture(uBrdfLut, vec2(NdotV, roughness)).rg;
    vec3 envSpec = textureLod(uPrefilterMap, reflect(-v, n), roughness * uPrefilterMaxLod).rgb * (kS * brdf.x + brdf.y);
    color += uSkyLight * (envDiffuse + envSpec);

    fragColor = vec4(color + emission.rgb, 1.0);
}
