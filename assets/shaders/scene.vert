#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
// per instance
layout(location = 2) in mat4 aModel;
layout(location = 6) in vec4 aColorEmissive;
layout(location = 7) in vec2 aRoughnessGrid;

uniform mat4 uViewProj;
uniform mat4 uLightViewProj;

out vec3 vWorld;
out vec3 vNormal;
out vec3 vLocal;
out vec4 vShadow;
flat out vec4 vColorEmissive;
flat out vec2 vRoughnessGrid;

void main() {
    vec4 world = aModel * vec4(aPosition, 1.0);
    vWorld = world.xyz;
    vLocal = aPosition;
    // Inverse transpose, so normals survive non uniform scale.
    vNormal = normalize(transpose(inverse(mat3(aModel))) * aNormal);
    // Moved along the normal a little, against self shadowing.
    vShadow = uLightViewProj * vec4(world.xyz + vNormal * 0.04, 1.0);
    // Colours are written as srgb, light adds up in linear space.
    vColorEmissive = vec4(pow(aColorEmissive.rgb, vec3(2.2)), aColorEmissive.a);
    vRoughnessGrid = aRoughnessGrid;
    gl_Position = uViewProj * world;
}
