// per instance, the four corners come from the vertex number
layout(location = 0) in vec4 aPositionSize;
layout(location = 1) in vec4 aColor;
uniform mat4 uViewProj;
uniform vec3 uRight, uUp;
out vec4 vColor;
out vec2 vCorner;
void main() {
    vCorner = vec2(gl_VertexID % 2 == 0 ? -1.0 : 1.0, gl_VertexID < 2 ? -1.0 : 1.0);
    vColor = aColor;
    vec3 world = aPositionSize.xyz + (uRight * vCorner.x + uUp * vCorner.y) * aPositionSize.w;
    gl_Position = uViewProj * vec4(world, 1.0);
}
