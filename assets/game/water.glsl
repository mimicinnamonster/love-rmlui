// Sharp moving checkerboard (no floor = smooth motion)
extern float time;

vec4 effect(vec4 color, Image texture, vec2 tc, vec2 sc) {
    float size = 40.0;
    vec2 pos = sc + vec2(time * 20.0, time * 12.0);
    // fract is continuous, so the edge moves smoothly across pixels
    float sx = step(0.5, fract(pos.x / size));
    float sy = step(0.5, fract(pos.y / size));
    // XOR: 0+0=dark, 0+1=light, 1+0=light, 1+1=dark
    float check = 1.0 - abs(sx + sy - 1.0);
    float b = mix(0.15, 0.85, check);
    return vec4(b, b, b, 1.0);
}
