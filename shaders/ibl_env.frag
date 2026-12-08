#version 460 core
// Environment radiance for one cubemap direction: an equirectangular HDR image, or the procedural sky.
in vec3 vDir;

uniform bool uFromImage;
uniform sampler2D uEquirect; // linear HDR, longitude across, latitude down

out vec4 fragColor;

// Blue zenith, pale horizon, dark ground. No sun: the sun is the analytic shadow-casting light, and baking it in
// as well would light everything twice.
vec3 proceduralSky(vec3 d) {
    const vec3 zenith = vec3(0.12, 0.28, 0.65), horizon = vec3(0.70, 0.78, 0.90), ground = vec3(0.16, 0.14, 0.12);
    return d.y > 0.0 ? mix(horizon, zenith, sqrt(d.y)) : mix(horizon, ground, pow(-d.y, 0.4));
}

void main() {
    vec3 d = normalize(vDir);
    if (uFromImage) {
        vec2 uv = vec2(atan(d.z, d.x) / (2.0 * 3.14159265) + 0.5, acos(clamp(d.y, -1.0, 1.0)) / 3.14159265);
        fragColor = vec4(texture(uEquirect, uv).rgb, 1.0);
    } else {
        fragColor = vec4(proceduralSky(d), 1.0);
    }
}
