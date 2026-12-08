#version 460 core
// Bloom upsample: a 3x3 tent filter over the smaller mip, added (blend ONE, ONE) onto the next larger one.
in vec2 vUV;

uniform sampler2D uSrc;
uniform float uRadius; // in UV units

out vec3 fragColor;

void main() {
    vec2 r = vec2(uRadius);
    vec3 sum = texture(uSrc, vUV).rgb * 4.0;
    sum += (texture(uSrc, vUV + vec2(-r.x, 0)).rgb + texture(uSrc, vUV + vec2(r.x, 0)).rgb +
            texture(uSrc, vUV + vec2(0, -r.y)).rgb + texture(uSrc, vUV + vec2(0, r.y)).rgb) * 2.0;
    sum += texture(uSrc, vUV + vec2(-r.x, -r.y)).rgb + texture(uSrc, vUV + vec2(r.x, -r.y)).rgb +
           texture(uSrc, vUV + vec2(-r.x, r.y)).rgb + texture(uSrc, vUV + vec2(r.x, r.y)).rgb;
    fragColor = sum / 16.0;
}
