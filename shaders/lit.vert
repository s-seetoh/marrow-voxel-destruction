#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aLayerLook; // exposed voxel layer: linear albedo + roughness; a = 0 for textured surfaces

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProj;
uniform mat4 uLightSpace;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vLightSpacePos;
out vec4 vLayerLook;

void main() {
    vUV = aUV;
    vLayerLook = aLayerLook;
    vec4 world = uModel * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    vNormal = mat3(transpose(inverse(uModel))) * aNormal;
    vLightSpacePos = uLightSpace * world;
    gl_Position = uProj * uView * world;
}
