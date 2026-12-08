#version 460 core
// Final pass: blend in bloom, expose, tone map from HDR to the display range, gamma-correct.
in vec2 vUV;

uniform sampler2D uHdr;
uniform sampler2D uBloom;
uniform float uBloomStrength; // 0 = no bloom; mixing (rather than adding) keeps total energy the same
uniform float uExposure;

out vec4 fragColor;

// ACES filmic curve (Narkowicz fit): maps HDR light values into 0..1 without hard clipping.
vec3 tonemapACES(vec3 x) {
    return clamp(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    vec3 hdr = texture(uHdr, vUV).rgb;
    vec3 color = mix(hdr, texture(uBloom, vUV).rgb, uBloomStrength);
    color = tonemapACES(color * uExposure);
    fragColor = vec4(pow(color, vec3(1.0 / 2.2)), 1.0);
}
