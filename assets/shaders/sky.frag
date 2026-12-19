in vec3 vDirection;
uniform vec3 uSun;
out vec4 oColor;
void main() {
    vec3 d = normalize(vDirection);
    vec3 color = mix(vec3(0.40, 0.52, 0.70), vec3(0.04, 0.13, 0.38), smoothstep(0.0, 0.7, d.y));
    color = mix(color, vec3(0.07, 0.09, 0.20), smoothstep(0.0, -0.8, d.y));
    color += vec3(1.0, 0.85, 0.6) * pow(max(dot(d, uSun), 0.0), 300.0);
    oColor = vec4(pow(color / (1.0 + color * 0.25), vec3(1.0 / 2.2)), 0.0);  // does not glow
}
