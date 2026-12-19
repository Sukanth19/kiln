// Doubles the size with a soft 3 x 3 filter, and is added to what is there.
in vec2 vUv;
uniform sampler2D uSource;
out vec4 oColor;
void main() {
    vec2 t = 1.0 / vec2(textureSize(uSource, 0));
    vec3 sum = vec3(0.0);
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            sum += texture(uSource, vUv + vec2(x, y) * t).rgb * float((2 - abs(x)) * (2 - abs(y)));
    oColor = vec4(sum / 16.0, 1.0);
}
