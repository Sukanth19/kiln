// Halves the size. The first time it keeps only what shines.
in vec2 vUv;
uniform sampler2D uSource;
uniform bool uFirst;
out vec4 oColor;
vec3 tap(vec2 offset) {
    vec4 c = texture(uSource, vUv + offset);
    return uFirst ? c.rgb * c.a : c.rgb;
}
void main() {
    vec2 t = 1.0 / vec2(textureSize(uSource, 0));
    vec3 sum = tap(vec2(-t.x, -t.y)) + tap(vec2(t.x, -t.y)) + tap(vec2(-t.x, t.y)) + tap(vec2(t.x, t.y));
    oColor = vec4(sum * 0.25, 1.0);
}
