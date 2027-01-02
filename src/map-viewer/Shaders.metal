#include <metal_stdlib>
using namespace metal;

struct Vertex { packed_float3 pos; uchar4 tangent, normal; packed_float2 uv; uchar4 colour; };
struct Instance { float4 row[4]; uint material, paint, painted, object; };  // the engine multiplies row vectors
struct Material {
    array<texture2d<float>, 3> colour, normal;  // painted layers use all three: bottom, middle, top
    texture2d<float> masks, extra;
    float4 tint, glow, reflect, metal;
    float2 tile, sharp;
    float rough;
    uint flags;
    float2 pad;
};
// Both lists match recipes.py.
enum { Props, Layers, Alien, Plant, Glass, Unlit, Soldier };
enum { ThreeLayers = 1, SolidTop = 2, MiddleOnly = 4, MaskReflectsBottom = 8, MaskReflectsMiddle = 16,
       GlowSquare = 32, GlowRamp = 64, GlowMask = 128, GlowPaint = 256, GlowColour = 512,
       Metal = 1024, MetalMiddle = 2048, ReflectMap = 4096, Dirt = 8192,
       CutMask = 16384, CutBlue = 32768, CutColour = 65536, Blended = 131072, Dots = 262144, Select = 524288,
       SecondTint = 1048576, Skin = 2097152, Hair = 4194304, Eyes = 8388608, CutGreen = 16777216 };
constant uint family [[function_constant(0)]];
constant bool cuts [[function_constant(1)]];

struct Frame {
    float4x4 view, sun, crowd;  // crowd is the sun's view of the soldiers only
    float4 eye, sunDirection;  // eye.w is the cut height, sunDirection.w the size of a dot in the soldiers' shadow map, or 0
};

struct Varying {
    float4 position [[position]];
    float3 world, normal, tangent;
    float2 uv;
    float4 paint;
    float side [[flat]];
    uint material [[flat]];
};

// The same fields, plus a clip that lifts off everything over the cut height.
struct Clipped {
    float4 position [[position]];
    float above [[clip_distance]][1];
    float3 world, normal, tangent;
    float2 uv;
    float4 paint;
    float side [[flat]];
    uint material [[flat]];
};

vertex Clipped surface_vertex(uint v [[vertex_id]], uint i [[instance_id]],
                              const device Vertex *vertices [[buffer(0)]],
                              const device Instance *instances [[buffer(1)]],
                              const device Material *materials [[buffer(2)]],
                              constant Frame &frame [[buffer(3)]],
                              constant float4x4 &projection [[buffer(4)]],
                              const device uint *shown [[buffer(5)]],
                              const device uchar4 *paint [[buffer(7)]]) {
    const device Vertex &a = vertices[v];
    const device Instance &m = instances[shown[i]];
    float3 p = a.pos, n = float3(a.normal.xyz) / 127.5 - 1, t = float3(a.tangent.xyz) / 127.5 - 1;
    float3x3 r(m.row[0].xyz, m.row[1].xyz, m.row[2].xyz);
    float3 scale2 = float3(length_squared(r[0]), length_squared(r[1]), length_squared(r[2]));
    Clipped o;
    o.world = r * p + m.row[3].xyz;
    o.position = projection * float4(o.world, 1);
    o.above[0] = frame.eye.w - o.world.z;
    o.normal = r * (n / scale2);
    o.tangent = r * t;
    o.side = (a.normal.w > 127 ? 1 : -1) * (determinant(r) < 0 ? -1 : 1);
    o.uv = float2(a.uv) * materials[m.material].tile;
    o.paint = float4(m.painted ? paint[m.paint + v] : a.colour) / 255;
    o.material = m.material;
    return o;
}

struct FigureVertex { packed_float3 pos; uchar4 tangent, normal; packed_float2 uv; uchar4 bones, weights; uint material; };

// Each soldier has room for 256 bones of three rows. The matrices lead straight to the world.
vertex Clipped figure_vertex(uint v [[vertex_id]], uint i [[instance_id]],
                             const device Material *materials [[buffer(2)]],
                             constant Frame &frame [[buffer(3)]],
                             constant float4x4 &projection [[buffer(4)]],
                             const device FigureVertex *vertices [[buffer(8)]],
                             const device float4 *bones [[buffer(9)]]) {
    const device FigureVertex &a = vertices[v];
    float4 x = 0, y = 0, z = 0;
    for (int k = 0; k < 4; k++) {
        const device float4 *b = bones + (i * 256 + a.bones[k]) * 3;
        float w = a.weights[k] / 255.0;
        x += b[0] * w; y += b[1] * w; z += b[2] * w;
    }
    float4 p(a.pos, 1), n(float3(a.normal.xyz) / 127.5 - 1, 0), t(float3(a.tangent.xyz) / 127.5 - 1, 0);
    Clipped o;
    o.world = float3(dot(x, p), dot(y, p), dot(z, p));
    o.position = projection * float4(o.world, 1);
    o.above[0] = frame.eye.w - o.world.z;
    o.normal = float3(dot(x, n), dot(y, n), dot(z, n));
    o.tangent = float3(dot(x, t), dot(y, t), dot(z, t));
    o.side = a.normal.w > 127 ? 1 : -1;
    o.uv = float2(a.uv) * materials[a.material].tile;
    o.paint = 1;
    o.material = a.material;
    return o;
}

constexpr sampler wrap(address::repeat, filter::linear, mip_filter::linear, max_anisotropy(16));
constexpr sampler shadow_sampler(filter::linear, compare_func::less_equal, address::clamp_to_edge);

static bool cut_out(const device Material &m, float2 uv) {
    float a = m.flags & CutColour ? m.colour[0].sample(wrap, uv).a
            : m.flags & CutBlue ? m.masks.sample(wrap, uv).b
            : m.flags & CutGreen ? m.masks.sample(wrap, uv).g : m.masks.sample(wrap, uv).a;
    return a < 1.0 / 3;
}

fragment void shadow_cutout(Varying in [[stage_in]], const device Material *materials [[buffer(2)]]) {
    if (cut_out(materials[in.material], in.uv)) discard_fragment();
}

struct Surface {
    float3 colour, normal, reflect, glow;
    float rough, open, through, alpha;  // open is 1 where nothing blocks the sky
};

static float3 unpack(texture2d<float> map, float2 uv) {
    float2 n = map.sample(wrap, uv).xy * 2 - 1;
    return float3(n, sqrt(saturate(1 - dot(n, n))));
}

// Props: masks hold reflectance, occlusion, tint area and one more job in red, green, blue and alpha.
// The colour texture's alpha is roughness.
static Surface prop(const device Material &m, float2 uv, float4 paint) {
    float4 c = m.colour[0].sample(wrap, uv), k = m.masks.sample(wrap, uv);
    Surface s;
    s.colour = mix(c.rgb, m.tint.rgb, k.b * m.tint.a);
    s.reflect = (family == Alien && m.flags & ReflectMap ? m.extra.sample(wrap, uv).rgb : float3(k.r)) * m.reflect.rgb;
    if (m.flags & Metal) {
        float area = m.flags & MetalMiddle ? saturate(k.a * (1 - k.a) * 6) : k.a;
        s.reflect = mix(s.reflect, m.metal.rgb, area * m.metal.a);
    }
    if (family == Alien && m.flags & Dirt) s.colour = mix(saturate(s.colour - k.a), s.colour, paint.r);
    s.glow = m.flags & GlowSquare ? c.rgb * k.a * k.a
           : m.flags & GlowRamp ? c.rgb * saturate(k.a * 3 - 1.5)
           : m.flags & GlowMask ? float3(m.extra.sample(wrap, uv).r)
           : m.flags & GlowColour ? c.rgb * k.a : float3(0);
    s.glow *= m.glow.rgb;
    s.normal = unpack(m.normal[0], uv);
    s.rough = c.a * m.rough;
    s.open = k.g;
    s.through = 0;
    s.alpha = 1;
    return s;
}

// Ground and walls: paint on the corners, made ragged by a mask, chooses between two or three full surfaces.
static Surface layers(const device Material &m, float2 uv, float4 paint) {
    float4 k = m.masks.sample(wrap, uv);
    float2 w = min(pow(paint.rg * (1 + k.rg), m.sharp), 1.0f);
    if (m.flags & SolidTop) w.y = min(pow(paint.g * k.g, m.sharp.y), 1.0f);
    if (m.flags & MiddleOnly) w.x = 1;
    float4 c = mix(m.colour[0].sample(wrap, uv), m.colour[1].sample(wrap, uv), w.x);
    float3 n = mix(unpack(m.normal[0], uv), unpack(m.normal[1], uv), w.x);
    float r = mix(m.flags & MaskReflectsBottom ? k.b : m.reflect.x, m.flags & MaskReflectsMiddle ? k.b : m.reflect.y, w.x);
    if (m.flags & ThreeLayers) {
        c = mix(c, m.colour[2].sample(wrap, uv), w.y);
        n = mix(n, unpack(m.normal[2], uv), w.y);
        r = mix(r, m.reflect.z, w.y);
    }
    return {c.rgb, n, float3(r), m.flags & GlowPaint ? m.glow.rgb * k.rgb * paint.b : float3(0), c.a * m.rough, 1, 0, 1};
}

static Surface plant(const device Material &m, float2 uv) {
    float4 c = m.colour[0].sample(wrap, uv), k = m.masks.sample(wrap, uv);
    return {c.rgb * 0.6, unpack(m.normal[0], uv), k.r * m.reflect.rgb, float3(0), c.a * m.rough * 0.8f, 1, k.g * m.metal.x, 1};
}

static Surface glass(const device Material &m, float2 uv) {
    float4 c = m.colour[0].sample(wrap, uv);
    float3 n = unpack(m.normal[0], uv);
    if (m.metal.z > 0) n = float3(n.xy * m.metal.z, 1);  // ripples on still water
    return {mix(c.rgb, m.tint.rgb, m.tint.a), n, m.reflect.rgb, float3(0), m.rough, 1, 0, c.a * m.metal.x + m.metal.y};
}

// Armour with two colours, skin, eyes and hair.
static Surface soldier(const device Material &m, float2 uv) {
    float4 c = m.colour[0].sample(wrap, uv), k = m.masks.sample(wrap, uv);
    Surface s = {c.rgb, unpack(m.normal[0], uv), m.reflect.rgb, float3(0), c.a * m.rough, 1, 0, 1};
    if (m.flags & SecondTint) {
        s.colour = mix(mix(c.rgb, m.tint.rgb, k.b), m.metal.rgb, k.a);
        s.reflect *= k.r;
        s.open = k.g;
    } else if (m.flags & Skin) {
        s.colour *= m.tint.rgb;
        s.reflect *= k.g;
    } else if (m.flags & Eyes) {
        s.colour *= mix(float3(1), m.tint.rgb, k.g);
    } else {  // hair: darker at the roots and between strands
        s.colour = m.tint.rgb * mix(m.metal.x, 2.0f, k.r);
        s.rough = m.rough;
    }
    return s;
}

static float4 sign(const device Material &m, float2 uv) {
    float2 dx = dfdx(uv), dy = dfdy(uv), cells = m.metal.xy;
    float dot_light = 1;
    if (m.flags & Dots) {  // a screen made of round lights, which merge into a plain picture far away
        float far = smoothstep(0.25, 0.6, max(length(dx * cells), length(dy * cells)));
        dot_light = mix(smoothstep(0.55, 0.3, length(fract(uv * cells) - 0.5)) * 1.6, 1.0, far);
        uv = mix((floor(uv * cells) + 0.5) / cells, uv, far);
    }
    float4 c = m.colour[0].sample(wrap, uv, gradient2d(dx, dy));
    if (m.flags & Select) return float4(m.tint.rgb, saturate(dot(c.rgb, m.metal.rgb)));
    return float4(c.rgb * m.tint.rgb * m.tint.a * dot_light, 1);
}

static float3 sky(float3 d) {
    return mix(float3(0.30, 0.29, 0.27), float3(0.42, 0.55, 0.78), smoothstep(-0.25, 0.5, d.z));
}

constant float glow_scale = 0.35;  // the game's own exposure for lights in daytime is not known

static float3 finish(float3 c, float away) {
    c = mix(c, float3(0.50, 0.58, 0.68), 1 - exp(-max(0.0, away - 5000) / 22000)) * 1.15;
    c *= 0.45;  // exposure
    return pow(saturate(c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14)), 1 / 2.2);  // the screen expects gamma-coded colour
}

static float4 light(Surface s, Varying in, constant Frame &frame, depth2d<float> shadows, depth2d<float> crowd) {
    float3 v = normalize(frame.eye.xyz - in.world), face = normalize(in.normal);
    if (dot(face, v) < 0) face = -face;
    float3 t = normalize(in.tangent - face * dot(face, in.tangent)), b = cross(face, t) * in.side;
    float3 n = normalize(t * s.normal.x + b * s.normal.y + face * s.normal.z);
    float3 l = frame.sunDirection.xyz, h = normalize(l + v);
    float nl = saturate(dot(n, l)), nv = max(dot(n, v), 1e-3), nh = saturate(dot(n, h)), vh = saturate(dot(v, h));

    float3 p = (frame.sun * float4(in.world + normalize(in.normal) * 3, 1)).xyz;
    float2 at = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
    float lit = 0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++)
            lit += shadows.sample_compare(shadow_sampler, at, p.z - 0.0006, int2(x, y));
    lit = any(abs(p.xy) > 0.998) ? 1 : lit / 9;  // beyond the shadowed square
    float dot_size = frame.sunDirection.w;
    if (dot_size > 0 && lit > 0) {
        p = (frame.crowd * float4(in.world + normalize(in.normal) * (0.5 + dot_size), 1)).xyz;
        if (all(abs(p.xy) < 0.998)) {
            at = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
            float clear = 0;
            for (int y = -1; y <= 1; y++)
                for (int x = -1; x <= 1; x++)
                    clear += crowd.sample_compare(shadow_sampler, at, p.z - (0.5 + dot_size) / 16000, int2(x, y));
            lit = min(lit, clear / 9);
        }
    }

    // The same highlight shape as the game: GGX, with no extra edge reflection on surfaces that reflect under 2%.
    float rough = clamp(s.rough, 0.02, 1.0), a2 = pow(rough, 4), d = nh * nh * (a2 - 1) + 1, k = (rough + 1) * (rough + 1) / 8;
    float3 f = s.reflect + (saturate(50 * s.reflect.g) - s.reflect) * exp2((-5.55473 * vh - 6.98316) * vh);
    float3 highlight = saturate(f * a2 / (M_PI_F * d * d) / (4 * (nl * (1 - k) + k) * (nv * (1 - k) + k)));
    // Reflected sky, with the usual fitted curve in place of the game's lookup table.
    float4 q = rough * float4(-1, -0.0275, -0.572, 0.022) + float4(1, 0.0425, 1.04, -0.04);
    float a = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y;
    float3 mirror = s.reflect * (-1.04 * a + q.z) + saturate(50 * s.reflect.g) * (1.04 * a + q.w);

    float3 sun = float3(3.1, 2.9, 2.5) * lit * (0.25 + 0.75 * s.open);
    float behind = s.through * saturate(-dot(n, l)) / M_PI_F;
    float3 matte = s.colour * (sun * (nl / M_PI_F + behind) + sky(n) * 0.75 * s.open);
    float3 shine = highlight * nl * sun + sky(reflect(-v, n)) * mirror * s.open + s.glow * glow_scale;
    float away = distance(frame.eye.xyz, in.world);
    if (family == Glass) {  // opacity thins the reflection as well as the colour, and the sun adds no highlight
        float edge = s.reflect.g + (saturate(50 * s.reflect.g) - s.reflect.g) * exp2((-5.55473 * nv - 6.98316) * nv);
        return float4(finish(matte * (2 - edge) + sky(reflect(-v, n)) * edge * s.reflect, away) * s.alpha, s.alpha);
    }
    return float4(finish(matte + shine, away), 1);
}

// The pipeline fixes `family` and `cuts`, so each one holds a single short path.
// Discarding stops the GPU from skipping hidden surfaces, so only true cutouts do it.
fragment float4 surface_fragment(Varying in [[stage_in]], const device Material *materials [[buffer(2)]],
                                 constant Frame &frame [[buffer(3)]], depth2d<float> shadows [[texture(0)]],
                                 depth2d<float> crowd [[texture(1)]]) {
    const device Material &m = materials[in.material];
    if (cuts && cut_out(m, in.uv)) discard_fragment();
    if (family == Unlit) {
        float4 c = sign(m, in.uv);
        return float4(finish(c.rgb * glow_scale, distance(frame.eye.xyz, in.world)) * c.a, c.a);
    }
    Surface s = family == Layers ? layers(m, in.uv, in.paint) : family == Plant ? plant(m, in.uv)
              : family == Glass ? glass(m, in.uv) : family == Soldier ? soldier(m, in.uv) : prop(m, in.uv, in.paint);
    return light(s, in, frame, shadows, crowd);
}

struct Mark { float4 corner, along, up, colour; };  // a flat-coloured parallelogram
struct MarkVarying { float4 position [[position]]; float4 colour; };

vertex MarkVarying mark_vertex(uint v [[vertex_id]], uint i [[instance_id]],
                               constant float4x4 &projection [[buffer(4)]], const device Mark *marks [[buffer(6)]]) {
    const device Mark &m = marks[i];
    float2 at = float2(v == 1 || v == 2 || v == 4, v == 2 || v == 4 || v == 5);
    return {projection * float4(m.corner.xyz + m.along.xyz * at.x + m.up.xyz * at.y, 1), m.colour};
}

fragment float4 mark_fragment(MarkVarying in [[stage_in]]) { return float4(in.colour.rgb * in.colour.a, in.colour.a); }
