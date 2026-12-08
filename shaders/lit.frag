#version 460 core
in vec3 vWorldPos;
in vec3 vNormal;

uniform vec3 uAlbedo;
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

    vec3 ambient = 0.08 * uAlbedo;
    vec3 diffuse = max(dot(n, l), 0.0) * uAlbedo * uLightColor;
    vec3 specular = pow(max(dot(n, h), 0.0), uShininess) * uLightColor * 0.5;

    vec3 color = ambient + diffuse + specular;
    fragColor = vec4(pow(color, vec3(1.0 / 2.2)), 1.0); // gamma correct
}
