#version 460 core
// FXAA (after Timothy Lottes' NVIDIA FXAA, the compact PC variant): finds the edge direction from the luma of
// the four diagonal neighbours and blurs along it, unless that would step outside the local luma range.
in vec2 vUV;

uniform sampler2D uLdr;  // tone-mapped, gamma-corrected frame
uniform vec2 uTexel;     // 1 / resolution

out vec4 fragColor;

const float kReduceMul = 1.0 / 8.0, kReduceMin = 1.0 / 128.0, kSpanMax = 8.0;

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

void main() {
    float nw = luma(texture(uLdr, vUV + vec2(-1, -1) * uTexel).rgb);
    float ne = luma(texture(uLdr, vUV + vec2(1, -1) * uTexel).rgb);
    float sw = luma(texture(uLdr, vUV + vec2(-1, 1) * uTexel).rgb);
    float se = luma(texture(uLdr, vUV + vec2(1, 1) * uTexel).rgb);
    vec3 centre = texture(uLdr, vUV).rgb;
    float m = luma(centre);
    float lumaMin = min(m, min(min(nw, ne), min(sw, se))), lumaMax = max(m, max(max(nw, ne), max(sw, se)));

    vec2 dir = vec2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    float reduce = max((nw + ne + sw + se) * 0.25 * kReduceMul, kReduceMin);
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + reduce), -kSpanMax, kSpanMax) * uTexel;

    vec3 a = 0.5 * (texture(uLdr, vUV + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uLdr, vUV + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(uLdr, vUV - dir * 0.5).rgb + texture(uLdr, vUV + dir * 0.5).rgb);
    float lb = luma(b);
    fragColor = vec4(lb < lumaMin || lb > lumaMax ? a : b, 1.0);
}
