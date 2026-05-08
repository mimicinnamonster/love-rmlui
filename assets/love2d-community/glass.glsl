#version 330

// ---------------------------------------------------------------------------
// Glass button — animated iridescent glass surface shader.
// Renders on top of backdrop-filter: blur() for the full glass effect.
//
// The moving highlight always starts from the top-left corner when the
// user hovers over the element — _startTime is captured when the
// decorator instance is created (aka hover begins).
// ---------------------------------------------------------------------------

in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;

uniform vec2 _dimensions;
uniform float _time;
uniform float _startTime;

void main() {
    vec2 uv = fragTexCoord;

    // ── Animated rainbow shimmer (reset to start on every hover) ────
    float t = (_time - _startTime) * 0.3;
    float hue = sin(uv.x * 6.0 + uv.y * 4.0 + t) * 0.5 + 0.5;
    vec3 tint = 0.5 + 0.5 * cos(6.283 * (hue + vec3(0.0, 0.33, 0.67)));

    // ── Moving highlight (starts at top-left corner, sweeps diagonally) ─
    // At t=0 the band sits at the top-left (diagDist = 0).
    // As local time increases, it travels toward the bottom-right.
    float localTime = _time - _startTime;
    float diagDist  = length(uv);                      // 0 at top-left, increases outward
    float bandPos   = localTime * 0.6;                  // how far the band has traveled
    float sweep     = exp(-pow((diagDist - bandPos) * 6.0, 2.0));
    sweep *= 0.6;

    // ── Edge glow ────────────────────────────────────────────────────
    float dx = 1.0 - abs(uv.x - 0.5) * 2.0;
    float dy = 1.0 - abs(uv.y - 0.5) * 2.0;
    float d   = min(dx, dy);
    float edge_glow = exp(-pow(d * 6.0, 2.0)) * 0.4;

    // ── Compose ──────────────────────────────────────────────────────
    vec3 base     = vec3(0.90, 0.93, 0.98);
    vec3 shimmer  = tint * 0.20;
    vec3 hl       = vec3(1.0) * sweep;
    vec3 glow     = vec3(1.0) * edge_glow;

    vec3 col = base + shimmer + hl + glow;
    float alpha = clamp(0.65 + edge_glow * 0.3 + sweep * 0.25, 0.0, 1.0);

    // Premultiplied-alpha output
    finalColor = vec4(col * alpha, alpha) * fragColor;
}
