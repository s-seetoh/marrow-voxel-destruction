#version 460 core
// Diffuse irradiance: the environment's cosine-weighted average over the hemisphere around the normal.
in vec3 vDir;

uniform samplerCube uEnv;

out vec4 fragColor;

const float PI = 3.14159265359;

void main() {
    vec3 n = normalize(vDir);
    vec3 up = abs(n.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 right = normalize(cross(up, n));
    up = cross(n, right);

    vec3 sum = vec3(0.0);
    float count = 0.0;
    const float step = 0.025;
    for (float phi = 0.0; phi < 2.0 * PI; phi += step)
        for (float theta = 0.0; theta < 0.5 * PI; theta += step) {
            vec3 t = vec3(sin(theta) * cos(phi), sin(theta) * sin(phi), cos(theta)); // tangent space
            vec3 dir = t.x * right + t.y * up + t.z * n;
            sum += textureLod(uEnv, dir, 2.0).rgb * cos(theta) * sin(theta); // a lower mip keeps it smooth
            count += 1.0;
        }
    fragColor = vec4(PI * sum / count, 1.0);
}
