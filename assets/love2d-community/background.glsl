// Faint moving checkerboard over the example browser's blue background
extern float time;

vec4 effect(vec4 color, Image texture, vec2 tc, vec2 sc) {
    float size = 40.0;
    vec2 pos = sc + vec2(time * 120.0, time * 112.0);
    float sx = step(0.5, fract(pos.x / size));
    float sy = step(0.5, fract(pos.y / size));
    // XOR pattern: 0+0=dark, 0+1=light, 1+0=light, 1+1=dark
    float check = 1.0 - abs(sx + sy - 1.0);

    // Blue background: (0.21, 0.67, 0.97)
    vec3 blueBg = vec3(0.21, 0.67, 0.97);

    // Subtle checkerboard variation
    float checkerStrength = 0.06;
    float offset = mix(-checkerStrength, checkerStrength, check);

    vec3 col = blueBg + offset;
    return vec4(col, 1.0);
}
