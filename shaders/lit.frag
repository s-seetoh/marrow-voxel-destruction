#version 460 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vLightSpacePos;

uniform vec4 uBaseColor;
uniform sampler2D uBaseColorTex;   // sRGB texture, so samples arrive in linear space
uniform float uEmissive;           // 1 = texture alpha is a glow mask (transparent pixels glow)
uniform sampler2DShadow uShadowMap;
uniform vec3 uLightDir;            // direction towards the sun
uniform vec3 uLightColor;
uniform vec3 uCameraPos;
uniform float uShininess;
uniform float uAmbient;
uniform float uShadowBias;        // slope-scaled depth bias
uniform bool uShadows;
uniform bool uUnlit;               // the sun marker: flat light colour, no shading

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

// Blinn-Phong. Replaced by PBR later.
void main() {
    if (uUnlit) { fragColor = vec4(uLightColor, 1.0); return; }
    vec3 n = normalize(vNormal);
    vec3 l = normalize(uLightDir);
    vec3 v = normalize(uCameraPos - vWorldPos);
    vec3 h = normalize(l + v);
    vec4 texel = texture(uBaseColorTex, vUV);
    vec3 albedo = uBaseColor.rgb * texel.rgb;

    float shadow = uShadows ? shadowFactor(n, l) : 1.0;
    vec3 ambient = uAmbient * albedo;
    vec3 diffuse = max(dot(n, l), 0.0) * albedo * uLightColor;
    vec3 specular = pow(max(dot(n, h), 0.0), uShininess) * uLightColor * 0.5;
    vec3 emissive = uEmissive * (1.0 - texel.a) * texel.rgb * 3.0;

    vec3 color = ambient + shadow * (diffuse + specular) + emissive;
    fragColor = vec4(pow(color, vec3(1.0 / 2.2)), 1.0); // gamma correct
}
