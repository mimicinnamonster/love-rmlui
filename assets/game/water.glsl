// Realistic water shader for 2D
// Features:
//   - Multiple Gerstner-style sine wave layers for organic surface motion
//   - Noise-based displacement for small ripples and surface detail
//   - Animated caustic light patterns
//   - Dynamic foam line along shoreline with ebb & flow
//   - Fresnel-like color blending (deep to shallow)
//   - Screen-space ripple bands

extern Image noiseTex;      // noise texture for surface detail (R=waves, G=foam, B=caustics)
extern vec4 shallowColor;   // light water color
extern vec4 deepColor;      // dark water color
extern vec4 foamColor;      // foam color
extern float time;
extern float waveSpeed;
extern float waveAmplitude; // overall wave intensity
extern float foamHeight;    // normalized height of foam zone from top

// --- Pseudo-random and noise functions ---
float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash(i);
    float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0));
    float d = hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    vec2 shift = vec2(100.0);
    for (int i = 0; i < 5; i++) {
        v += a * noise(p);
        p = p * 2.0 + shift;
        a *= 0.5;
    }
    return v;
}

// --- Gerstner-style wave with horizontal displacement for sharper crests ---
// Returns wave height (y) and horizontal displacement (x_offset)
vec2 gerstnerWave(float x, float y, float wavelength, float amplitude, float speed, float steepness, vec2 dir, float t) {
    float k = 6.2832 / wavelength;          // wave number
    float c = speed * k;                    // phase speed
    float theta = k * dot(dir, vec2(x, y)) + t * c;
    float S = sin(theta);
    float C = cos(theta);
    float q = steepness / (k * amplitude * 4.0);  // steepness factor
    float x_offset = dir.x * q * amplitude * C;
    float y_offset = dir.y * q * amplitude * C;
    float height = amplitude * S;
    return vec2(height, x_offset + y_offset);
}

// Main effect
vec4 effect(vec4 color, Image texture, vec2 tc, vec2 sc) {
    vec2 uv = sc.xy / love_ScreenSize.xy;
    float aspect = love_ScreenSize.x / love_ScreenSize.y;

    // ================================================================
    // 1. MULTI-LAYER GERSTNER WAVES
    // ================================================================
    // Layer 1: large slow swell (horizontal)
    vec2 w1 = gerstnerWave(uv.x * 20.0, uv.y * 10.0 * aspect, 1.5, 0.04 * waveAmplitude, 0.8 * waveSpeed, 0.4, vec2(1.0, 0.3), time);
    // Layer 2: medium wave (diagonal)
    vec2 w2 = gerstnerWave(uv.x * 12.0, uv.y * 8.0 * aspect, 0.8, 0.03 * waveAmplitude, 1.2 * waveSpeed, 0.3, vec2(0.7, 0.7), time * 0.9);
    // Layer 3: small fast chop
    vec2 w3 = gerstnerWave(uv.x * 25.0, uv.y * 15.0 * aspect, 0.4, 0.02 * waveAmplitude, 2.0 * waveSpeed, 0.2, vec2(-0.3, 1.0), time * 1.3);
    // Layer 4: very fine ripple
    vec2 w4 = gerstnerWave(uv.x * 40.0, uv.y * 30.0 * aspect, 0.2, 0.01 * waveAmplitude, 3.0 * waveSpeed, 0.15, vec2(1.0, -0.5), time * 1.7);

    float waveSum = w1.x + w2.x + w3.x + w4.x;
    float displaceSum = w1.y + w2.y + w3.y + w4.y;

    // Normalize to roughly [-1, 1] range
    float waveHeight = waveSum / (0.04 + 0.03 + 0.02 + 0.01) * waveAmplitude * 0.5;
    waveHeight = clamp(waveHeight, -1.0, 1.0);

    // ================================================================
    // 2. SURFACE DISTORTION / RIPPLES via noise texture sampling
    // ================================================================
    // Sample noise texture for fine surface detail - scroll it slowly
    vec2 noiseUV = uv * 5.0;
    noiseUV.x += time * 0.03;
    noiseUV.y += time * 0.02;
    vec4 noiseSample = Texel(noiseTex, noiseUV);

    // Ripple distortion from noise
    float rippleX = (noiseSample.r - 0.5) * 2.0 * waveAmplitude * 0.03;
    float rippleY = (noiseSample.g - 0.5) * 2.0 * waveAmplitude * 0.02;

    // Combine Gerstner displacement with noise ripples
    float distX = displaceSum * 0.5 + rippleX;
    float distY = waveHeight * 0.3 + rippleY;

    // ================================================================
    // 3. WATER COLOR - FRESNEL-STYLE GRADIENT
    // ================================================================
    // Deeper color at bottom, lighter at top (horizon)
    float depthFactor = uv.y;
    // Add wave influence: wave troughs are darker, crests are lighter
    float waveLight = waveHeight * 0.2 + 0.8;

    vec4 waterColor = mix(deepColor, shallowColor, depthFactor * 0.7 + 0.3);
    waterColor *= waveLight;

    // ================================================================
    // 4. CAUSTIC LIGHT PATTERNS
    // ================================================================
    // Use noise B channel for caustic pattern, animated
    vec2 causticUV = uv * 8.0;
    causticUV.x += time * 0.08 + waveHeight * 0.05;
    causticUV.y -= time * 0.06 + waveHeight * 0.03;
    float caustic = Texel(noiseTex, causticUV).b;

    // Second caustic layer
    vec2 causticUV2 = uv * 6.0 + vec2(50.0);
    causticUV2.x -= time * 0.06;
    causticUV2.y += time * 0.07;
    float caustic2 = Texel(noiseTex, causticUV2).b;

    float causticStrength = (caustic * caustic2) * 2.0;
    causticStrength = clamp(causticStrength, 0.0, 1.0);

    // Bright caustic highlights
    vec4 causticColor = vec4(0.8, 0.9, 1.0, 1.0);
    waterColor = mix(waterColor, causticColor, causticStrength * 0.25);

    // ================================================================
    // 5. WAVE RIPPLE BANDS
    // ================================================================
    // Horizontal bands that simulate wave crest lines
    float bandUV = uv.y * 80.0 + waveHeight * 2.0 + sin(uv.x * 30.0 + time * 0.5) * 0.5;
    float band = sin(bandUV * 3.14159) * 0.5 + 0.5;
    band = pow(band, 8.0);  // sharpen to thin lines
    band *= (1.0 - uv.y) * 0.6; // fade toward bottom

    waterColor += vec4(0.6, 0.8, 1.0, 0.0) * band * 0.15;

    // ================================================================
    // 6. REALISTIC FOAM ALONG SHORELINE
    // ================================================================
    // Base foam zone
    float foamZone = smoothstep(foamHeight + 0.06, foamHeight, uv.y);
    foamZone = clamp(foamZone * 3.0, 0.0, 1.0);

    // Animate foam: wave action pushes foam up and down
    float foamWave = sin(time * 0.6 + uv.x * 15.0) * 0.015 +
                     sin(time * 0.4 + uv.x * 8.0 + 1.0) * 0.008;
    float animatedFoamEdge = smoothstep(foamHeight + 0.05 + foamWave, foamHeight - 0.01 + foamWave, uv.y);

    // Foam texture from noise - gives it organic irregular edge
    vec2 foamUV = uv * 18.0;
    foamUV.x += time * 0.08;
    foamUV.y -= time * 0.05;
    float foamNoise = Texel(noiseTex, foamUV).r;
    float foamNoise2 = Texel(noiseTex, foamUV * 1.7 + vec2(30.0)).g;

    // Combine foam mask: animated edge + noise texture
    float foam = animatedFoamEdge * (0.7 + foamNoise * 0.3);
    foam *= (0.6 + foamNoise2 * 0.4);
    foam = clamp(foam, 0.0, 1.0);

    // Foam sparkle animation
    float foamSparkle = sin(uv.x * 60.0 + time * 3.0) * 0.5 + 0.5;
    foamSparkle *= sin(uv.y * 40.0 + time * 2.5 + uv.x * 20.0) * 0.5 + 0.5;
    foam += foamSparkle * 0.15 * animatedFoamEdge;

    // Secondary foam streaks from wave action
    float foamStreak = smoothstep(foamHeight + 0.15, foamHeight - 0.02, uv.y);
    float streakNoise = fbm(vec2(uv.x * 12.0, uv.y * 6.0 + time * 0.2));
    foamStreak *= streakNoise * 0.3 * (1.0 - animatedFoamEdge);
    foamStreak = clamp(foamStreak, 0.0, 1.0);

    // Combine all foam
    float totalFoam = clamp(foam + foamStreak, 0.0, 1.0);

    // Foam picks up some light - whiter near the top, more transparent below
    vec4 finalFoamColor = foamColor;
    finalFoamColor.a = totalFoam * (0.8 + 0.2 * (1.0 - uv.y));

    waterColor = mix(waterColor, finalFoamColor, totalFoam * 0.85);

    // ================================================================
    // 7. ADD WAVE CREST FOAM (whitecaps on bigger waves)
    // ================================================================
    float crest = smoothstep(0.5, 0.9, waveHeight) * (1.0 - uv.y) * 0.3;
    crest *= fbm(vec2(uv.x * 30.0 + time * 0.5, uv.y * 10.0));
    waterColor += vec4(0.9, 0.95, 1.0, 0.0) * crest * 0.2;

    // ================================================================
    // 8. ATMOSPHERIC PERSPECTIVE (haze at horizon)
    // ================================================================
    float haze = smoothstep(0.5, 0.0, uv.y);
    waterColor = mix(waterColor, shallowColor * 1.2, haze * 0.2);

    return waterColor;
}
