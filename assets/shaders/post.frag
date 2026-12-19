// The finished picture: the scene with its glow on top.
in vec2 vUv;
uniform sampler2D uScene;
uniform sampler2D uGlow;
uniform float uStrength;
out vec4 oColor;
void main() {
    vec4 scene = texture(uScene, vUv);
    // Less on what shines itself, or it would lose its colour.
    vec3 glow = min(texture(uGlow, vUv).rgb * uStrength * (1.0 - 0.8 * scene.a), 1.0);
    oColor = vec4(1.0 - (1.0 - scene.rgb) * (1.0 - glow), 1.0);  // never brighter than white
}
