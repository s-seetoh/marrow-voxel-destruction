#version 460 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vLightSpacePos;
in vec3 vGlow;                     // particles: light they give off
in vec4 vLayerLook;                 // a > 0: an exposed inner voxel layer (muscle, bone, organ) with its own look

uniform vec4 uBaseColor;
uniform sampler2D uBaseColorTex;   // sRGB texture, so samples arrive in linear space
uniform float uEmissive;           // 1 = texture alpha is a glow mask (transparent pixels glow)
uniform sampler2DShadow uShadowMap;
uniform vec3 uLightDir;            // direction towards the sun
uniform vec3 uLightColor;
uniform vec3 uCameraPos;
uniform float uLightIntensity;     // sun irradiance multiplier
uniform float uMetallic;
uniform float uRoughness;
uniform sampler2D uMetallicRoughnessTex; // linear; G = roughness, B = metallic (glTF)
uniform float uSkyLight;           // environment strength: lighting, reflections and background
uniform samplerCube uEnvMap;        // environment radiance, for the background
uniform samplerCube uIrradianceMap; // diffuse image-based lighting
uniform samplerCube uPrefilterMap;  // specular image-based lighting, one roughness per mip
uniform sampler2D uBrdfLut;         // split-sum environment BRDF: scale and bias on F0
uniform float uPrefilterMaxLod;
uniform bool uDrawSun;             // draw the analytic sun's disc on the background (the baked sky has none)
uniform float uShadowBias;        // slope-scaled depth bias
uniform bool uShadows;
uniform vec3 uGlow;                // unlit light added on top (tracers)
uniform bool uSky;                 // drawing the sky dome itself

out vec4 fragColor;

// 0 = fully shadowed, 1 = fully lit. 3x3 taps, each a hardware-filtered 2x2 comparison.
float shadowFactor(vec3 n, vec3 l) {
    vec3 p = vLightSpacePos.xyz / vLightSpacePos.w * 0.5 + 0.5;
    if (p.z > 1.0) return 1.0; // beyond the light's far plane
    float bias = max(uShadowBias * (1.0 - dot(n, l)), uShadowBias * 0.2);
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float lit = 0.0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            lit += texture(uShadowMap, vec3(p.xy + vec2(x, y) * texel, p.z - bias));
    return lit / 9.0;
}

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

// The sun as seen in the sky: a small hot disc with a soft glow around it.
vec3 sunDisc(vec3 d) {
    float cosA = dot(d, normalize(uLightDir));
    return uLightColor * uLightIntensity * (smoothstep(0.99965, 0.99975, cosA) * 20.0 + pow(max(cosA, 0.0), 400.0) * 0.6);
}
// ACES filmic curve (Narkowicz fit): maps HDR light values into 0..1 without hard clipping.
vec3 tonemapACES(vec3 x) {
    return clamp(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    if (uSky) {
        vec3 d = normalize(vWorldPos - uCameraPos);
        vec3 c = tonemapACES(uSkyLight * texture(uEnvMap, d).rgb + (uDrawSun ? sunDisc(d) : vec3(0.0)));
        fragColor = vec4(pow(c, vec3(1.0 / 2.2)), 1.0);
        return;
    }
    vec3 n = normalize(vNormal);
    vec3 l = normalize(uLightDir);
    vec3 v = normalize(uCameraPos - vWorldPos);
    vec3 h = normalize(l + v);
    vec4 texel = texture(uBaseColorTex, vUV);
    bool layer = vLayerLook.a > 0.0;
    vec3 albedo = layer ? vLayerLook.rgb : uBaseColor.rgb * texel.rgb;
    vec4 mr = texture(uMetallicRoughnessTex, vUV);
    float metallic = layer ? 0.0 : clamp(uMetallic * mr.b, 0.0, 1.0);
    float roughness = clamp(layer ? vLayerLook.a : uRoughness * mr.g, 0.04, 1.0); // fully smooth makes the highlight a singularity

    float NdotL = max(dot(n, l), 0.0), NdotV = max(dot(n, v), 1e-4), NdotH = max(dot(n, h), 0.0);
    vec3 F0 = mix(vec3(0.04), albedo, metallic); // dielectrics reflect ~4%, metals tint by albedo
    vec3 F = fresnelSchlick(max(dot(h, v), 0.0), F0);
    vec3 specular = distributionGGX(NdotH, roughness * roughness) * geometrySmith(NdotV, NdotL, roughness) * F
                    / (4.0 * NdotV * max(NdotL, 1e-4));
    vec3 kD = (1.0 - F) * (1.0 - metallic); // energy not reflected is diffused; metals have no diffuse
    vec3 radiance = uLightColor * uLightIntensity;
    vec3 direct = (kD * albedo / PI + specular) * radiance * NdotL;

    float shadow = uShadows ? shadowFactor(n, l) : 1.0;
    // Image-based lighting (split-sum): diffuse from the irradiance map, specular from the prefiltered map at
    // this roughness's mip, scaled by the BRDF lookup table.
    vec3 R = reflect(-v, n);
    vec3 kS = fresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 envDiffuse = (1.0 - kS) * (1.0 - metallic) * texture(uIrradianceMap, n).rgb * albedo;
    vec2 brdf = texture(uBrdfLut, vec2(NdotV, roughness)).rg;
    vec3 envSpec = textureLod(uPrefilterMap, R, roughness * uPrefilterMaxLod).rgb * (kS * brdf.x + brdf.y);
    vec3 ambient = uSkyLight * (envDiffuse + envSpec);
    vec3 emissive = layer ? vec3(0.0) : uEmissive * (1.0 - texel.a) * texel.rgb * 3.0;

    vec3 color = tonemapACES(ambient + shadow * direct + emissive + uGlow + vGlow);
    fragColor = vec4(pow(color, vec3(1.0 / 2.2)), 1.0); // gamma correct
}