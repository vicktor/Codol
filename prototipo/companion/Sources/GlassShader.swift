// Metal 2.4. The sky and its distant rain are drawn before the glass.
// Distances below are in 466-point pane coordinates, not drawable pixels.
enum GlassShader {
    static let source = #"""

// Each candidate occupies its own cell, including the antialiased footprint.
// A single integer avalanche supplies independent jitter, size and occupancy.
inline float4 glassNoise(float2 cell, uint salt) {
    int2 ij = int2(cell);
    uint h = uint(ij.x) * 0x9e3779b1u ^ uint(ij.y) * 0x85ebca77u ^ salt;
    h ^= h >> 16u;
    h *= 0x7feb352du;
    h ^= h >> 15u;
    h *= 0x846ca68bu;
    h ^= h >> 16u;
    return (float4(uint4(h, h >> 8u, h >> 16u, h >> 24u) & uint4(255u)) + 0.5f) * (1.0f / 256.0f);
}

// Project a sessile spherical cap with a non-circular contact line. The
// moving cap elongates and narrows above its centre of mass. Transform its
// analytical normal as well, so the lens and reflections follow the shape.
inline void glassCap(thread float4 &wet, float2 uv, float2 delta, float r,
                     float aspect, float taper, float seed, float strength) {
    float2 q = delta / float2(r, r * aspect);
    if (strength <= 0.0f || abs(q.x) > 1.5f || abs(q.y) > 1.5f) return;
    float skew = (seed - 0.5f) * 0.21f;
    float width = 1.0f - taper * q.y;
    float2 p = float2(q.x * width + skew * q.y * q.y, q.y);
    float d = length(p);
    float aa = min(0.65f, 0.69f / r);
    float mask = 1.0f - smoothstep(1.0f - aa, 1.0f + aa, d);
    // Soft shadow under the lower edge, displaced away from the sky light.
    float2 shadowXY = p - float2(0.09f, 0.19f);
    float shadow = (1.0f - smoothstep(0.70f, 1.58f, dot(shadowXY, shadowXY))) * (1.0f - mask);
    wet.w += strength * 0.18f * shadow;
    if (mask <= 0.0f) return;

    float contact = 0.81f + 0.085f * seed;
    float2 slope = float2(p.x * width,
                         (p.y + p.x * (2.0f * skew * q.y - taper * q.x)) / aspect);
    float3 n = normalize(float3(slope * contact, sqrt(max(0.12f, 1.0f - contact * contact * d * d))));
    // Air to water, n = 1.333. The background ray bends toward the centre.
    // The projected distance is shorter for unresolved microdroplets.
    float eta = 0.7502f;
    float bend = sqrt(1.0f - eta * eta * dot(n.xy, n.xy)) - eta * n.z;
    float2 shift = -n.xy * bend * (0.044f + 0.136f * smoothstep(0.5f, 6.8f, r));

    float2 lamp = float2(-0.31f, -0.51f) - (uv - 0.5f) * float2(0.43f, 0.29f);
    float2 reflection = n.xy - lamp;
    float distance2 = dot(reflection, reflection);
    float glint = saturate(1.0f - distance2 * (3.3f + min(r, 7.0f) * 1.65f));
    float sky = saturate(1.0f - distance2 * 1.9f);
    float lower = saturate(1.75f * (n.y + n.x * 0.36f - 0.13f));
    float focus = saturate(1.0f - abs(d - 0.785f) * min(8.4f, 1.25f + r));
    float rim = smoothstep(0.66f, 1.04f, d);
    float specular = 0.77f * glint * glint * glint + 0.139f * sky * sky
                   + lower * lower * ((0.43f + 0.21f * seed) * focus + 0.07f * rim);
    float shade = 0.045f + 0.27f * rim + 0.22f * saturate(-n.y * 1.6f)
                + 0.065f * saturate(n.x - n.y);
    wet = mix(wet, float4(shift, specular, shade), mask * strength);
}

// Fixed contact points. Rotate each lattice independently, then take the
// displacement back to screen space to keep reflections facing one light.
inline void glassPinned(thread float4 &wet, float2 uv, float2 xy, float2 axis,
                        float pitch, float2 radii, float density, float power, uint salt) {
    float2 orth = float2(-axis.y, axis.x);
    float2 grid = float2(dot(xy, axis), dot(xy, orth)) / pitch;
    float4 seed = glassNoise(floor(grid), salt);
    float amount = power * smoothstep(-0.055f, 0.055f, density - seed.w);
    if (amount <= 0.0f) return;
    float radius = mix(radii.x, radii.y, seed.z * seed.z);
    float2 local = (fract(grid) - 0.5f) * pitch
                 - (seed.xy - 0.5f) * (pitch - 2.72f * radius - 1.75f);
    float2 delta = local.x * axis + local.y * orth;
    glassCap(wet, uv, delta, radius, 0.935f + seed.y * 0.19f + radius * 0.009f,
             0.04f + seed.z * 0.085f, seed.x, amount);
}

// A drop briefly pins to the surface, then accelerates as it gathers water.
// The path is a function of height, not time, so shed beads stay on the pane.
inline void glassRun(thread float4 &wet, float2 uv, float2 xy, float t, float intensity, float wind) {
    float x = xy.x + 17.0f - xy.y * wind * 0.052f;
    float lane = floor(x / 49.0f);
    float4 track = glassNoise(float2(lane, 4.0f), 0x5cae135bu);
    float cycle = t * (0.142f + track.x * 0.149f) * (0.77f + intensity * 0.38f) + track.y;
    float4 eventSeed = glassNoise(float2(lane, floor(cycle)), 0x7245a9d1u);
    float power = smoothstep(-0.08f, 0.08f, 0.33f + 0.62f * intensity - eventSeed.w);
    if (power <= 0.0f) return;
    float age = fract(cycle);
    float pauseAt = 0.26f + eventSeed.y * 0.43f;
    float progress = (age - 0.122f * smoothstep(pauseAt - 0.10f, pauseAt + 0.10f, age)) / 0.878f;
    float height = -32.0f + 635.0f * progress * (0.31f + 0.69f * progress);
    float behind = height - xy.y;
    float reach = 58.0f + 72.0f * track.z;
    if (behind < -23.0f || behind > reach) return;

    float dx = x - (lane * 49.0f + 24.5f + 15.0f * (eventSeed.x - 0.5f));
    dx -= 2.2f * sin(xy.y * 0.037f + 6.28f * track.w)
        + 0.68f * sin(xy.y * 0.089f + 6.28f * eventSeed.z);
    float radius = (4.3f + 4.8f * eventSeed.z + progress * 1.14f) * (0.81f + 0.19f * intensity);
    if (abs(dx) > 1.5f * radius) return;
    float slip = (0.35f + 0.65f * progress) * smoothstep(0.0f, 0.093f, abs(age - pauseAt));
    if (behind > 0.0f) {
        float fresh = 1.0f - smoothstep(0.0f, reach, behind);
        float swept = 1.0f - smoothstep(0.42f, 1.05f, abs(dx) / radius);
        wet *= 1.0f - swept * fresh * power;
        // A thin film with rippling edges breaks into residual drops.
        float spread = 0.9f + fresh * radius * (0.14f + 0.05f * sin(xy.y * 0.24f + track.w * 8.0f));
        float side = dx / spread;
        float film = power * fresh * fresh * saturate(1.0f - side * side);
        wet += film * float4(-0.017f * side, 0.001f, 0.11f * saturate(-side), 0.105f);
        float row = floor(xy.y / 14.0f);
        float4 remnant = glassNoise(float2(lane, row), 0x6cb15473u);
        float2 offset = float2(dx + 3.2f * (remnant.x - 0.5f),
                               xy.y - row * 14.0f - 3.9f - 6.2f * remnant.y);
        float size = (0.72f + 2.08f * remnant.z) * (0.58f + 0.42f * fresh);
        glassCap(wet, uv, offset, size, 1.18f, 0.14f, remnant.y,
                 power * fresh * smoothstep(0.08f, 0.60f, remnant.w));
    }
    glassCap(wet, uv, float2(dx, -behind), radius, 1.10f + 0.36f * slip,
             0.15f + 0.24f * slip, eventSeed.y, power);
}

inline float4 wetGlass(float2 uv, float t, float intensity, float wind) {
    float rain = saturate(intensity);
    if (rain <= 0.0f) return float4(0.0f);
    float2 xy = uv * 466.0f;
    float4 wet = float4(0.0f);
    glassPinned(wet, uv, xy, float2(0.8f, 0.6f), 9.7f, float2(0.76f, 1.68f),
                0.033f + 0.115f * rain, 0.49f, 0xf74b8095u);
    glassPinned(wet, uv, xy, float2(0.95630f, -0.29237f), 20.3f, float2(1.48f, 4.10f),
                0.114f + 0.255f * rain, 0.80f, 0x3cee62b7u);
    glassPinned(wet, uv, xy, float2(0.97237f, 0.23345f), 41.3f, float2(2.84f, 9.05f),
                0.207f + 0.403f * rain, 0.96f, 0xa53bf5e9u);
    glassRun(wet, uv, xy, t, rain, clamp(wind, -1.0f, 1.0f));
    return clamp(wet, float4(-0.08f, -0.08f, 0.0f, 0.0f),
                      float4(0.08f, 0.08f, 0.90f, 0.65f)) * smoothstep(0.0f, 0.13f, rain);
}

// Distant rain is integrated along the shutter direction, separately from
// water attached to the pane. Layers have different scale, speed and slant.
inline float glassStreakLayer(float2 xy, float t, float strength, float tilt,
                              float2 pitch, float velocity, uint salt) {
    float across = (xy.x - tilt * xy.y) / pitch.x;
    float lane = floor(across);
    float4 laneSeed = glassNoise(float2(lane, 0.0f), salt);
    float along = (xy.y - t * velocity * (0.73f + 0.53f * laneSeed.x)) / pitch.y + laneSeed.w;
    float4 seed = glassNoise(float2(lane, floor(along)), salt ^ 0x89f302abu);
    float dx = pitch.x * (fract(across) - 0.1f - 0.8f * seed.x);
    float dy = (fract(along) - 0.3f - 0.4f * seed.y) / (0.095f + seed.z * 0.175f);
    float streak = saturate(1.0f - dy * dy) * saturate(1.0f - abs(dx) / (0.052f * pitch.x));
    return streak * smoothstep(-0.08f, 0.08f, strength - seed.w) * (0.38f + 0.62f * seed.z);
}

inline float rainStreaks(float2 uv, float t, float intensity, float wind) {
    float rain = saturate(intensity);
    if (rain <= 0.0f) return 0.0f;
    float2 xy = uv * 466.0f;
    float tilt = clamp(wind, -1.0f, 1.0f) * 0.49f;
    float farRain = glassStreakLayer(xy, t, 0.20f + rain * 0.56f, tilt,
                                     float2(17.2f, 37.5f), 226.0f, 0x2b74ac01u);
    float nearRain = glassStreakLayer(xy, t, 0.10f + rain * 0.53f, tilt * 1.13f,
                                      float2(28.6f, 69.7f), 429.0f, 0xc422913fu);
    return (0.061f * farRain + 0.105f * nearRain) * sqrt(rain);
}

"""#
}
