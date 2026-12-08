#version 460 core
// Split-sum environment BRDF lookup table: for (NdotV, roughness), the scale and bias applied to F0.
in vec2 vUV;

out vec2 fragColor;

const float PI = 3.14159265359;
const uint SAMPLES = 1024u;

float radicalInverse(uint bits) {
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}

vec3 importanceSampleGGX(vec2 xi, float a) {
    float phi = 2.0 * PI * xi.x;
    float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (a * a - 1.0) * xi.y));
    float sinTheta = sqrt(1.0 - cosTheta * cosTheta);
    return vec3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta); // around +Z
}

float geometrySchlickIBL(float NdotX, float roughness) {
    float k = roughness * roughness / 2.0; // IBL remapping (direct light uses (r+1)^2/8)
    return NdotX / (NdotX * (1.0 - k) + k);
}

void main() {
    float NdotV = max(vUV.x, 1e-3), roughness = vUV.y;
    vec3 v = vec3(sqrt(1.0 - NdotV * NdotV), 0.0, NdotV);
    float a = roughness * roughness, scale = 0.0, bias = 0.0;
    for (uint i = 0u; i < SAMPLES; ++i) {
        vec3 h = importanceSampleGGX(vec2(float(i) / float(SAMPLES), radicalInverse(i)), a);
        vec3 l = normalize(2.0 * dot(v, h) * h - v);
        float NdotL = max(l.z, 0.0), NdotH = max(h.z, 0.0), VdotH = max(dot(v, h), 0.0);
        if (NdotL <= 0.0) continue;
        float g = geometrySchlickIBL(NdotV, roughness) * geometrySchlickIBL(NdotL, roughness);
        float gVis = g * VdotH / (NdotH * NdotV);
        float fc = pow(1.0 - VdotH, 5.0);
        scale += (1.0 - fc) * gVis;
        bias += fc * gVis;
    }
    fragColor = vec2(scale, bias) / float(SAMPLES);
}
