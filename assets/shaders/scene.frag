const int MAX_LIGHTS = 8;  // must match renderer_gl.cpp

in vec3 vWorld;
in vec3 vNormal;
in vec3 vLocal;
in vec4 vShadow;
flat in vec4 vColorEmissive;
flat in vec2 vRoughnessGrid;
in vec2 vUv;

uniform vec3 uCamera;
uniform vec3 uSun;
uniform sampler2DShadow uShadowMap;
uniform sampler2D uTexture;
uniform int uLightCount;
uniform vec4 uLightPos[MAX_LIGHTS];  // xyz, radius
uniform vec3 uLightColor[MAX_LIGHTS];

out vec4 oColor;

float sunlight() {
    vec3 p = vShadow.xyz / vShadow.w * 0.5 + 0.5;
    if (any(greaterThan(abs(p - 0.5), vec3(0.5)))) return 1.0;  // outside of the map
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float sum = 0.0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            sum += texture(uShadowMap, vec3(p.xy + vec2(x, y) * texel, p.z - 0.0005));
    return sum / 9.0;
}

// Lines every world unit, on the two axes along the surface.
float gridLine(vec3 n) {
    vec3 a = abs(n);
    vec2 uv = a.y > a.x && a.y > a.z ? vWorld.xz : a.x > a.z ? vWorld.zy : vWorld.xy;
    vec2 d = abs(fract(uv - 0.5) - 0.5) / fwidth(uv);
    return 1.0 - min(min(d.x, d.y) / 1.5, 1.0);
}

// Blinn-Phong. The specular part gets tighter and brighter as surfaces smooth out.
vec3 shade(vec3 albedo, vec3 n, vec3 v, vec3 l, vec3 light) {
    float diffuse = max(dot(n, l), 0.0);
    float smoothness = 1.0 - vRoughnessGrid.x;
    float power = exp2(1.0 + 8.0 * smoothness);
    float specular = pow(max(dot(n, normalize(l + v)), 0.0), power) * smoothness * step(0.0, dot(n, l));
    return (albedo * diffuse + specular) * light;
}

void main() {
    vec3 n = normalize(vNormal);
    vec3 v = normalize(uCamera - vWorld);
    vec3 albedo = vColorEmissive.rgb * texture(uTexture, vUv).rgb;
    if (vRoughnessGrid.y > 0.0) albedo *= 1.0 - gridLine(n) * vRoughnessGrid.y;
    else if (vRoughnessGrid.y < 0.0 && abs(vLocal.y) < 0.09) albedo = vec3(0.95);  // stripe, shows rolling

    vec3 color = albedo * mix(vec3(0.17, 0.15, 0.22), vec3(0.36, 0.44, 0.58), n.y * 0.5 + 0.5);
    color += shade(albedo, n, v, uSun, vec3(2.1, 1.85, 1.5) * sunlight());
    for (int i = 0; i < uLightCount; ++i) {
        vec3 d = uLightPos[i].xyz - vWorld;
        float dist = length(d);
        float fade = max(1.0 - dist / uLightPos[i].w, 0.0);
        color += shade(albedo, n, v, d / max(dist, 0.001), uLightColor[i] * fade * fade);
    }
    color += albedo * vColorEmissive.a;

    float fog = 1.0 - exp(-pow(distance(uCamera, vWorld) * 0.012, 2.0));
    color = mix(color, vec3(0.40, 0.52, 0.70), fog);
    oColor = vec4(pow(color / (1.0 + color * 0.25), vec3(1.0 / 2.2)), min(vColorEmissive.a, 1.0) * (1.0 - fog));  // alpha: how much it glows
}
