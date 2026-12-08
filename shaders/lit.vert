#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aLayerLook; // exposed voxel layer or particle: linear albedo + roughness; a = 0 for textured surfaces
layout(location = 4) in vec4 aInstance;  // particles only: xyz position, w size
layout(location = 5) in vec3 aGlow;      // particles only: light they give off

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProj;
uniform mat4 uLightSpace;
uniform bool uInstanced;                 // drawing particles: one cube per instance, no model matrix

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vLightSpacePos;
out vec4 vLayerLook;
out vec3 vGlow;

void main() {
    vUV = aUV;
    vLayerLook = aLayerLook;
    vec4 world = uInstanced ? vec4(aPos * aInstance.w + aInstance.xyz, 1.0) : uModel * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    vNormal = uInstanced ? aNormal : mat3(transpose(inverse(uModel))) * aNormal;
    vGlow = uInstanced ? aGlow : vec3(0.0);
    vLightSpacePos = uLightSpace * world;
    gl_Position = uProj * uView * world;
}
