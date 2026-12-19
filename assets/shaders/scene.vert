#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
// per instance
layout(location = 2) in mat4 aModel;
layout(location = 6) in vec4 aColorEmissive;
layout(location = 7) in vec3 aRoughnessGridTile;
layout(location = 8) in vec2 aUv;  // per vertex again

uniform mat4 uViewProj;
uniform mat4 uLightViewProj;

out vec3 vWorld;
out vec3 vNormal;
out vec3 vLocal;
out vec4 vShadow;
flat out vec4 vColorEmissive;
flat out vec2 vRoughnessGrid;
out vec2 vUv;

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
    vRoughnessGrid = aRoughnessGridTile.xy;
    vUv = aUv;
    if (aRoughnessGridTile.z > 0.0) {
        // Boxes: measured in world units, so it does not stretch with the size.
        vec3 p = aPosition * vec3(length(aModel[0]), length(aModel[1]), length(aModel[2])) / aRoughnessGridTile.z;
        vUv = abs(aNormal.y) > 0.5 ? p.xz : abs(aNormal.x) > 0.5 ? vec2(-p.z * aNormal.x, -p.y) : vec2(p.x * aNormal.z, -p.y);
    }
    gl_Position = uViewProj * world;
}
