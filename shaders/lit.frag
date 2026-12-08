#version 460 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;

uniform vec4 uBaseColor;
uniform sampler2D uBaseColorTex; // sRGB texture, so samples arrive in linear space
uniform float uEmissive;         // 1 = texture alpha is a glow mask (transparent pixels glow)
uniform vec3 uLightPos;
uniform vec3 uLightColor;
uniform vec3 uCameraPos;
uniform float uShininess;

out vec4 fragColor;

// Blinn-Phong. Replaced by PBR in week 3.
void main() {
    vec3 n = normalize(vNormal);
    vec3 l = normalize(uLightPos - vWorldPos);
    vec3 v = normalize(uCameraPos - vWorldPos);
    vec3 h = normalize(l + v);
    vec4 texel = texture(uBaseColorTex, vUV);
    vec3 albedo = uBaseColor.rgb * texel.rgb;

    vec3 ambient = 0.08 * albedo;
    vec3 diffuse = max(dot(n, l), 0.0) * albedo * uLightColor;
    vec3 specular = pow(max(dot(n, h), 0.0), uShininess) * uLightColor * 0.5;

    vec3 emissive = uEmissive * (1.0 - texel.a) * texel.rgb * 3.0;

    vec3 color = ambient + diffuse + specular + emissive;
    fragColor = vec4(pow(color, vec3(1.0 / 2.2)), 1.0); // gamma correct
}
