#version 460 core
// Bloom downsample (Jimenez, "Next Generation Post Processing in Call of Duty: Advanced Warfare", 2014):
// 13 taps arranged as five overlapping 2x2 boxes. On the first pass each box is weighted by 1 / (1 + luma)
// (Karis average) so single very bright pixels don't flicker into big blobs.
in vec2 vUV;

uniform sampler2D uSrc;
uniform vec2 uSrcTexel; // 1 / source resolution
uniform bool uFirst;

out vec3 fragColor;

float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

void main() {
    vec2 t = uSrcTexel;
    vec3 a = texture(uSrc, vUV + t * vec2(-2, 2)).rgb, b = texture(uSrc, vUV + t * vec2(0, 2)).rgb;
    vec3 c = texture(uSrc, vUV + t * vec2(2, 2)).rgb, d = texture(uSrc, vUV + t * vec2(-2, 0)).rgb;
    vec3 e = texture(uSrc, vUV).rgb, f = texture(uSrc, vUV + t * vec2(2, 0)).rgb;
    vec3 g = texture(uSrc, vUV + t * vec2(-2, -2)).rgb, h = texture(uSrc, vUV + t * vec2(0, -2)).rgb;
    vec3 i = texture(uSrc, vUV + t * vec2(2, -2)).rgb, j = texture(uSrc, vUV + t * vec2(-1, 1)).rgb;
    vec3 k = texture(uSrc, vUV + t * vec2(1, 1)).rgb, l = texture(uSrc, vUV + t * vec2(-1, -1)).rgb;
    vec3 m = texture(uSrc, vUV + t * vec2(1, -1)).rgb;

    vec3 boxes[5] = vec3[](
        (j + k + l + m) * 0.25, (a + b + d + e) * 0.25, (b + c + e + f) * 0.25,
        (d + e + g + h) * 0.25, (e + f + h + i) * 0.25);
    const float weights[5] = float[](0.5, 0.125, 0.125, 0.125, 0.125);
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int n = 0; n < 5; ++n) {
        float w = weights[n] * (uFirst ? 1.0 / (1.0 + luma(boxes[n])) : 1.0);
        sum += boxes[n] * w;
        total += w;
    }
    fragColor = max(sum / total, vec3(0.0)); // never let a NaN or negative value spread through the chain
}
