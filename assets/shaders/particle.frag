in vec4 vColor;
in vec2 vCorner;
out vec4 oColor;
void main() {
    float alpha = vColor.a * smoothstep(1.0, 0.2, length(vCorner));  // round and soft
    oColor = vec4(vColor.rgb * alpha, alpha);
}
