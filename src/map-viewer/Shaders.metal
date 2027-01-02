#include <metal_stdlib>
using namespace metal;

struct Vertex { packed_float3 pos; uchar4 tangent, normal; packed_float2 uv; uchar4 colour; };
struct Instance { float4 row[4]; uint material; uint pad[3]; };  // the engine multiplies row vectors
struct Material {
    texture2d<float> diffuse, normal, masks;
    float4 tint, glow;
    float2 tile;
    uint flags;
    uint pad;
};
enum { HasDiffuse = 1, HasNormal = 2, HasMasks = 4, Masked = 8, Blended = 16, GlowMask = 32 };

struct Frame {
    float4x4 view, sun;
    float4 eye, sunDirection;  // eye.w is the cut height
};

struct Varying {
    float4 position [[position]];
    float3 world, normal, tangent;
    float2 uv;
    float side [[flat]];
    uint material [[flat]];
};

vertex Varying surface_vertex(uint v [[vertex_id]], uint i [[instance_id]],
                              const device Vertex *vertices [[buffer(0)]],
                              const device Instance *instances [[buffer(1)]],
                              const device Material *materials [[buffer(2)]],
                              constant Frame &frame [[buffer(3)]],
                              constant float4x4 &projection [[buffer(4)]]) {
    const device Vertex &a = vertices[v];
    const device Instance &m = instances[i];
    float3 p = a.pos, n = float3(a.normal.xyz) / 127.5 - 1, t = float3(a.tangent.xyz) / 127.5 - 1;
    float3x3 r(m.row[0].xyz, m.row[1].xyz, m.row[2].xyz);
    float3 scale2 = float3(length_squared(r[0]), length_squared(r[1]), length_squared(r[2]));
    Varying o;
    o.world = r * p + m.row[3].xyz;
    o.position = projection * float4(o.world, 1);
    o.normal = r * (n / scale2);
    o.tangent = r * t;
    o.side = (a.normal.w > 127 ? 1 : -1) * (determinant(r) < 0 ? -1 : 1);
    o.uv = float2(a.uv) * materials[m.material].tile;
    o.material = m.material;
    return o;
}

constexpr sampler wrap(address::repeat, filter::linear, mip_filter::linear, max_anisotropy(8));
constexpr sampler shadow_sampler(filter::linear, compare_func::less_equal, address::clamp_to_edge);

fragment void shadow_fragment(Varying in [[stage_in]],
                              const device Material *materials [[buffer(2)]],
                              constant Frame &frame [[buffer(3)]]) {
    const device Material &m = materials[in.material];
    if (in.world.z > frame.eye.w || (m.flags & Masked && m.flags & HasDiffuse && m.diffuse.sample(wrap, in.uv).a < 0.33))
        discard_fragment();
}

static float3 sky(float3 d) {
    return mix(float3(0.30, 0.29, 0.27), float3(0.42, 0.55, 0.78), smoothstep(-0.25, 0.5, d.z));
}

fragment float4 surface_fragment(Varying in [[stage_in]],
                                 const device Material *materials [[buffer(2)]],
                                 constant Frame &frame [[buffer(3)]],
                                 depth2d<float> shadows [[texture(0)]]) {
    const device Material &m = materials[in.material];
    if (in.world.z > frame.eye.w) discard_fragment();
    float4 base = m.flags & HasDiffuse ? m.diffuse.sample(wrap, in.uv) : float4(0.32, 0.36, 0.38, 0.45);
    if (m.flags & Masked && base.a < 0.33) discard_fragment();
    // Props keep reflectance, occlusion, tint area and glow area in the four mask channels,
    // and roughness in the colour texture's alpha.
    float4 k = m.flags & HasMasks ? m.masks.sample(wrap, in.uv) : float4(0.25, 1, 0, 0);
    float3 colour = mix(base.rgb, dot(base.rgb, float3(0.2126, 0.7152, 0.0722)) * m.tint.rgb * 1.6, k.b * m.tint.a);
    float rough = m.flags & (Masked | Blended) ? 0.7 : clamp(base.a, 0.15, 1.0);

    float3 v = normalize(frame.eye.xyz - in.world), n = normalize(in.normal);
    if (dot(n, v) < 0) n = -n;
    if (m.flags & HasNormal) {
        float3 t = normalize(in.tangent - n * dot(n, in.tangent)), b = cross(n, t) * in.side;
        float2 xy = m.normal.sample(wrap, in.uv).xy * 2 - 1;
        n = normalize(t * xy.x + b * xy.y + n * sqrt(saturate(1 - dot(xy, xy))));
    }
    float3 l = frame.sunDirection.xyz, h = normalize(l + v);
    float nl = saturate(dot(n, l)), nv = max(dot(n, v), 1e-3), nh = saturate(dot(n, h));
    float3 s = (frame.sun * float4(in.world + normalize(in.normal) * 3, 1)).xyz;
    float2 at = float2(s.x * 0.5 + 0.5, 0.5 - s.y * 0.5);
    float lit = 0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++)
            lit += shadows.sample_compare(shadow_sampler, at, s.z - 0.0006, int2(x, y));
    if (any(abs(s.xy) > 0.998)) lit = 9;  // beyond the shadowed square
    lit *= nl / 9;

    float a2 = pow(rough, 4), d = nh * nh * (a2 - 1) + 1, kr = rough * rough * 0.5;
    float f0 = k.r * k.r * 0.6, f = f0 + (1 - f0) * pow(1 - saturate(dot(v, h)), 5.0) * (1 - rough);
    float spec = f * a2 / (M_PI_F * d * d) / (4 * (nl * (1 - kr) + kr) * (nv * (1 - kr) + kr) + 1e-4) * nv;
    float3 sun = float3(3.1, 2.9, 2.5);
    float3 out = colour * (1 - f0) * (sun * lit / M_PI_F + sky(n) * 0.75 * k.g)
               + min(spec, 8.0) * sun * lit
               + sky(reflect(-v, n)) * (f0 + (1 - f0) * pow(1 - nv, 5.0) * (1 - rough)) * k.g * (1 - rough * 0.6);
    if (m.flags & GlowMask) out += m.glow.rgb * m.glow.a * k.a * 0.35;
    float fog = 1 - exp(-max(0.0, distance(frame.eye.xyz, in.world) - 5000) / 22000);
    out = mix(out, float3(0.50, 0.58, 0.68), fog);
    out *= 1.15;
    out = saturate(out * (2.51 * out + 0.03) / (out * (2.43 * out + 0.59) + 0.14));
    return float4(out, m.flags & Blended ? base.a : 1);
}
