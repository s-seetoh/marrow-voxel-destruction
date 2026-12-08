#version 460 core
// Geometry pass of the deferred renderer: no lighting here, only what each surface is made of, written to the
// G-buffer. deferred_light.frag lights every pixel afterwards.
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec3 vGlow;                     // particles: light they give off
in vec4 vLayerLook;                // a > 0: an exposed inner voxel layer (muscle, bone, organ) with its own look

uniform vec4 uBaseColor;
uniform sampler2D uBaseColorTex;   // sRGB texture, so samples arrive in linear space
uniform float uEmissive;           // 1 = texture alpha is a glow mask (transparent pixels glow)
uniform float uMetallic;
uniform float uRoughness;
uniform sampler2D uMetallicRoughnessTex; // linear; G = roughness, B = metallic (glTF)
uniform vec3 uGlow;                // light given off on top (tracers)

// The sky dome is drawn here too, as pure emission.
uniform bool uSky;
uniform vec3 uCameraPos;
uniform samplerCube uEnvMap;
uniform float uSkyLight;
uniform bool uDrawSun;             // draw the sun's disc on the background (the baked sky has none)
uniform vec3 uLightDir;            // direction towards the sun
uniform vec3 uLightColor;
uniform float uLightIntensity;

layout(location = 0) out vec4 gAlbedoMetal;  // linear albedo, metallic
layout(location = 1) out vec4 gNormalRough;  // world normal, roughness
layout(location = 2) out vec4 gEmission;     // emitted light; a = 1: unlit, skip lighting (the sky)

// The sun as seen in the sky: a small hot disc with a soft glow around it.
vec3 sunDisc(vec3 d) {
    float cosA = dot(d, normalize(uLightDir));
    return uLightColor * uLightIntensity * (smoothstep(0.99965, 0.99975, cosA) * 20.0 + pow(max(cosA, 0.0), 400.0) * 0.6);
}

void main() {
    if (uSky) {
        vec3 d = normalize(vWorldPos - uCameraPos);
        gAlbedoMetal = vec4(0.0);
        gNormalRough = vec4(0.0);
        gEmission = vec4(uSkyLight * texture(uEnvMap, d).rgb + (uDrawSun ? sunDisc(d) : vec3(0.0)), 1.0);
        return;
    }
    vec4 texel = texture(uBaseColorTex, vUV);
    bool layer = vLayerLook.a > 0.0;
    vec3 albedo = layer ? vLayerLook.rgb : uBaseColor.rgb * texel.rgb;
    vec4 mr = texture(uMetallicRoughnessTex, vUV);
    float metallic = layer ? 0.0 : clamp(uMetallic * mr.b, 0.0, 1.0);
    float roughness = clamp(layer ? vLayerLook.a : uRoughness * mr.g, 0.04, 1.0); // fully smooth makes the highlight a singularity
    vec3 emissive = layer ? vec3(0.0) : uEmissive * (1.0 - texel.a) * texel.rgb * 3.0;

    gAlbedoMetal = vec4(albedo, metallic);
    gNormalRough = vec4(normalize(vNormal), roughness);
    gEmission = vec4(emissive + uGlow + vGlow, 0.0);
}
