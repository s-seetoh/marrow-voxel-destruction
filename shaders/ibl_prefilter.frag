#version 460 core
// Specular prefilter (split-sum, Karis 2013): the environment convolved with the GGX lobe for one roughness,
// stored in one mip level each. Importance-sampled, reading lower env mips for low-probability samples.
in vec3 vDir;

uniform samplerCube uEnv;
uniform float uRoughness;
uniform float uEnvSize; // env face resolution, for the mip choice

out vec4 fragColor;

const float PI = 3.14159265359;
const uint SAMPLES = 512u;

float radicalInverse(uint bits) {
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}

vec3 importanceSampleGGX(vec2 xi, vec3 n, float a) {
    float phi = 2.0 * PI * xi.x;
    float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (a * a - 1.0) * xi.y));
    float sinTheta = sqrt(1.0 - cosTheta * cosTheta);
    vec3 h = vec3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta);
    vec3 up = abs(n.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, n));
    vec3 bitangent = cross(n, tangent);
    return normalize(tangent * h.x + bitangent * h.y + n * h.z);
}

float distributionGGX(float NdotH, float a) {
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}

void main() {
    vec3 n = normalize(vDir), v = n; // assume view = normal = reflection (the split-sum approximation)
    if (uRoughness == 0.0) { // a perfect mirror is the environment itself (and GGX at a = 0 is 0/0)
        fragColor = vec4(textureLod(uEnv, n, 0.0).rgb, 1.0);
        return;
    }
    float a = max(uRoughness * uRoughness, 1e-3);
    vec3 sum = vec3(0.0);
    float weight = 0.0;
    for (uint i = 0u; i < SAMPLES; ++i) {
        vec3 h = importanceSampleGGX(vec2(float(i) / float(SAMPLES), radicalInverse(i)), n, a);
        vec3 l = normalize(2.0 * dot(v, h) * h - v);
        float NdotL = dot(n, l);
        if (NdotL <= 0.0) continue;
        float NdotH = max(dot(n, h), 0.0), HdotV = max(dot(h, v), 0.0);
        float pdf = distributionGGX(NdotH, a) * NdotH / (4.0 * HdotV) + 1e-4;
        float saTexel = 4.0 * PI / (6.0 * uEnvSize * uEnvSize);
        float saSample = 1.0 / (float(SAMPLES) * pdf + 1e-4);
        float mip = max(0.5 * log2(saSample / saTexel), 0.0);
        sum += textureLod(uEnv, l, mip).rgb * NdotL;
        weight += NdotL;
    }
    fragColor = vec4(sum / max(weight, 1e-4), 1.0);
}
