// Popping Bubbles v2 - everything is drawn here, on the graphics card.
// One small square per thing on screen; the pixel program paints it.
cbuffer Frame : register(b0) { float2 screen; float time; float turb; float colorMode; float3 pad; };

struct Inst { float2 c : POS; float size : SIZE; float kind : KIND; float4 p : PRM; float4 q : COL; };
struct V {
    float4 pos : SV_Position; float2 off : OFF;
    nointerpolation float kind : KIND; nointerpolation float4 p : PRM; nointerpolation float4 q : COL;
};

V vs(uint vid : SV_VertexID, Inst i) {
    float2 k = float2((vid & 1) ? 1.0 : -1.0, (vid & 2) ? 1.0 : -1.0);
    float2 px = i.c + k * i.size;
    V o;
    o.pos = float4(px.x * 2.0 / screen.x - 1.0, 1.0 - px.y * 2.0 / screen.y, 0, 1);
    o.off = k * i.size; o.kind = i.kind; o.p = i.p; o.q = i.q;
    return o;
}

// ---- turbulence (smooth noise, a few layers = "octaves") ----
float hash(float3 p) {
    p = frac(p * 0.3183099 + float3(0.71, 0.113, 0.419));
    p *= 17.0;
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
}
float vnoise(float3 x) {
    float3 i = floor(x), f = frac(x);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(lerp(hash(i), hash(i + float3(1, 0, 0)), f.x),
                     lerp(hash(i + float3(0, 1, 0)), hash(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(hash(i + float3(0, 0, 1)), hash(i + float3(1, 0, 1)), f.x),
                     lerp(hash(i + float3(0, 1, 1)), hash(i + float3(1, 1, 1)), f.x), f.y), f.z);
}
float turbulence(float3 p) {
    float s = 0.0, a = 0.5;
    [unroll] for (int k = 0; k < 3; k++) { s += a * vnoise(p); p = p * 2.03 + float3(1.7, 9.2, 3.1); a *= 0.5; }
    return s * (1.0 / 0.875);
}

// ---- soap film colour: light bouncing off both sides of a very thin layer ----
float3 film(float nm, float cosT) {
    float opd = 2.0 * 1.33 * nm * cosT;
    return 0.5 - 0.5 * cos(6.2831853 * opd / float3(650.0, 532.0, 450.0));
}

float3 hsv(float h, float s, float v) {
    float3 k = saturate(abs(frac(h + float3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0);
    return v * lerp(float3(1, 1, 1), k, s);
}

float4 bubble(V v, float2 u, float d, float fw) {
    float edge = saturate((1.0 - d) / max(fw, 1e-4) + 0.5);
    if (edge <= 0.0) discard;
    d = min(d, 0.9995);
    float nz = sqrt(1.0 - d * d);
    float3 n = float3(u, nz);
    float cosT = sqrt(1.0 - d * d * (1.0 / 1.769));
    float F = 0.015 + 0.985 * smoothstep(0.70, 0.99, d) * (0.35 + 0.65 * pow(1.0 - nz, 1.5));   // clear glass middle, rainbow only near the edge

    float cr = cos(v.p.y), sr = sin(v.p.y);
    float2 r = float2(cr * u.x - sr * u.y, sr * u.x + cr * u.y);
    float t = time * turb, seed = v.p.z;
    float2 w = r + 0.25 * sin(float2(r.y * 3.1 + seed + t * 1.7, r.x * 2.7 - seed + t * 1.3));      // swirl
    float3 front = float3(0, 0, 0), back = float3(0, 0, 0);
    [branch] if (d > 0.69) {             // the clear middle shows no colour, so skip the swirl work there
    float t1 = turbulence(float3(w * 2.0 + seed, t + seed * 0.37));          // near side
    float t2 = turbulence(float3(-w * 2.0 + seed * 1.3, t + 11.0));          // far side
    if (colorMode > 0.5) {               // rainbow soap film
        front = film(200.0 + 620.0 * t1 + 150.0 * u.y, cosT);
        back  = film(200.0 + 620.0 * t2 - 150.0 * u.y, cosT);
    } else {                             // each bubble its own colour, gently swirling
        float hue = v.q.w;
        front = hsv(hue + (t1 - 0.5) * 0.18, 0.55 + 0.35 * t2, 0.45 + 0.75 * t1);
        back  = hsv(hue + 0.06 + (t2 - 0.5) * 0.18, 0.7, 0.4 + 0.6 * t2);
    }
    }

    float sky = 0.6 + 0.5 * saturate(0.35 - n.y * 0.9);          // more light from above
    float3 L1 = normalize(float3(-0.5, -0.62, 0.62)), H1 = normalize(L1 + float3(0, 0, 1));
    float3 L2 = normalize(float3(0.62, 0.5, 0.6)),    H2 = normalize(L2 + float3(0, 0, 1));
    float k1 = saturate(dot(n, H1)), k2 = saturate(dot(n, H2));
    float k1_2 = k1 * k1, k1_4 = k1_2 * k1_2, k1_16 = k1_4 * k1_4 * k1_4 * k1_4;
    float spec = pow(k1, 70.0) * 1.5 + k1_16 * 0.2 + pow(k2, 140.0) * 0.5;

    float3 col = front * F * sky * 1.05 + back * F * 0.35 + spec;
    float alpha = saturate(F * 0.8 + spec);
    float g = v.p.w * edge;
    return float4(col * g, alpha * g);
}

float4 ps(V v) : SV_Target {
    // bubble position, worked out first so the edge smoothing works everywhere
    float ca = cos(v.q.x), sa = sin(v.q.x);
    float2 a = float2(ca * v.off.x + sa * v.off.y, -sa * v.off.x + ca * v.off.y) / max(v.q.yz, 0.01);   // undo the squish
    float2 u = float2(ca * a.x - sa * a.y, sa * a.x + ca * a.y) / max(v.p.x, 0.01);
    float d = length(u);
    float fw = fwidth(d);
    if (v.kind < 0.5) return bubble(v, u, d, fw);
    float R = v.p.x, lw = v.p.y, al = v.p.z, cov;
    if (v.kind < 2.5) {                                      // pop flash ring / torn arc of skin
        float2 o = v.off;
        if (v.kind > 1.5) o += R * float2(cos(v.p.w), sin(v.p.w));
        float L = length(o);
        cov = saturate(lw * 0.5 + 0.5 - abs(L - R));
        if (v.kind > 1.5) {
            float an = atan2(o.y, o.x);
            float da = abs(frac((an - v.p.w) / 6.2831853 + 0.5) - 0.5) * 6.2831853;
            cov *= saturate((v.q.w * 0.5 - da) * R + 0.5);
        }
    } else {                                                 // droplet
        cov = saturate(R + 0.5 - length(v.off));
    }
    if (cov <= 0.0) discard;
    float A = al * cov;
    return float4(v.q.rgb * A, A);
}
