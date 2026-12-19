#version 330 core
uniform vec3 uForward, uRight, uUp;
out vec3 vDirection;
// One triangle that covers the screen, just in front of the far plane.
void main() {
    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    vDirection = uForward + uRight * p.x + uUp * p.y;
    gl_Position = vec4(p, 0.999999, 1.0);
}
