#include "globe.h"
#include <d3dcompiler.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
using namespace DirectX;

static const char* kShader = R"(
cbuffer CB : register(b0) {
    float4x4 VP;     // 視点を原点とする
    float4 EyeHi;    // xyz, time
    float4 EyeLo;    // xyz(floatで表せない端数), 視点の高さ[km]
    float4 RayX; float4 RayY; float4 RayF;   // 画面の端を通る向き
    float4 Sun;      // xyz, mode
    float4 View;     // w, h, 標高→半径の係数[1/m], grid
    float4 PatchBox; // lon0, lat0, lonSpan, latSpan [rad]
    float4 Flag;     // patch, night, height, live
    float4 Extra;    // rain, 国境線の濃さ, タイル層の濃さ, 近景の度合い
    float4 Extra2;   // 等高線の間隔[m], 線の浮き, 1=タイル範囲を抜く, タイル画像の濃さ
};
cbuffer TB : register(b1) { float4 Org; float4 UvBase; float4 UvDem; float4 T; };   // Org.w=縁の深さ, T: fade, 下地あり, 標高1画素[rad], 標高あり
Texture2D Day : register(t0); Texture2D Night : register(t1); Texture2D Live : register(t2); Texture2D<float> Hgt : register(t3); Texture2D Patch : register(t4); Texture2D Rain : register(t5);
Texture2D TBase : register(t6); Texture2D TImg : register(t7); Texture2D<float> Dem : register(t8);
SamplerState S : register(s0); SamplerState C : register(s1);
static const float PI = 3.14159265;

float3 toEye(float3 p) { return (p - EyeHi.xyz) - EyeLo.xyz; }
float3 skyColor(float3 d) { float e = dot(d, normalize(EyeHi.xyz)); return lerp(float3(0.56, 0.69, 0.82), float3(0.10, 0.26, 0.52), pow(saturate(e * 1.4), 0.55)); }
float3 dirOf(float lat, float lon) { return float3(cos(lat) * cos(lon), sin(lat), -cos(lat) * sin(lon)); }

// ---- 背景: 星と大気光
struct SkyV { float4 p : SV_Position; float2 q : TEXCOORD; };
SkyV vsSky(uint i : SV_VertexID) { SkyV o; o.q = float2((i << 1) & 2, i & 2) * 2 - 1; o.p = float4(o.q, 0.5, 1); return o; }
float hash(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float4 psSky(SkyV i) : SV_Target {
    float3 d = normalize(RayF.xyz + RayX.xyz * i.q.x + RayY.xyz * i.q.y);
    float3 g = d * 160, c = floor(g);
    float h = hash(c);
    float star = h > 0.988 ? smoothstep(0.32, 0.0, length(frac(g) - 0.5)) * (h - 0.988) / 0.012 : 0;
    float3 col = float3(0.004, 0.010, 0.016) + star * float3(0.65, 0.85, 1) * (0.6 + 0.4 * sin(EyeHi.w * 2 + h * 900));
    if (Sun.w > 2.5) return float4(col, 1);    // 太陽系モード
    float t = max(-dot(EyeHi.xyz, d), 0);      // 上向きの視線では、最も近いのは視点そのもの
    {
        float3 n = EyeHi.xyz + d * t; float b = length(n);
        float lit = 0.35 + 0.65 * smoothstep(-0.35, 0.5, dot(n / b, Sun.xyz));
        float3 tint = Sun.w > 1.5 ? float3(0.05, 1.0, 0.75) : float3(0.18, 0.62, 1.0);
        col += tint * lit * (exp(-max(b - 1, 0) * 45) * 0.75 + exp(-max(b - 1, 0) * 9) * 0.16);
    }
    if (Sun.w < 1.5) col = lerp(col, skyColor(d), exp(-EyeLo.w / 14));      // 大気圏の中からは空が見える
    return float4(col, 1);
}

// ---- 地表
struct EV { float4 p : SV_Position; float3 w : TEXCOORD0; float2 uv : TEXCOORD1; };      // w = 視点からの位置
EV vsEarth(float2 uv : POSITION) {
    EV o; float lat = (0.5 - uv.y) * PI, lon = (uv.x - 0.5) * 2 * PI;
    float h = Flag.z > 0 ? max(Hgt.SampleLevel(S, uv, 0), 0) : 0;
    o.w = toEye(dirOf(lat, lon) * (1 + h * View.z)); o.uv = uv; o.p = mul(float4(o.w, 1), VP); return o;
}
float gridLine(float v, float stepv) { float g = v / stepv; float d = abs(frac(g - 0.5) - 0.5) / max(fwidth(g), 1e-5); return 1 - saturate(d); }
float4 surf(float2 uv, float3 w, float3 up, float3 east, float3 north, float h, float3 n, float4 tile);
float4 psEarth(EV i) : SV_Target {
    float lat = (0.5 - i.uv.y) * PI, lon = (i.uv.x - 0.5) * 2 * PI;
    if (Extra2.z > 0 && abs(lat) < 1.4825) discard;
    float3 up = dirOf(lat, lon), east = float3(-sin(lon), 0, -cos(lon)), north = cross(up, east);
    float h = 0; float3 n = up;
    if (Flag.z > 0) {
        float2 e = float2(1.0 / 2048, 1.0 / 1024); h = Hgt.Sample(S, i.uv);
        float dx = max(Hgt.Sample(S, i.uv + float2(e.x, 0)), 0) - max(Hgt.Sample(S, i.uv - float2(e.x, 0)), 0);
        float dy = max(Hgt.Sample(S, i.uv - float2(0, e.y)), 0) - max(Hgt.Sample(S, i.uv + float2(0, e.y)), 0);
        float k = View.z / (2 * 2 * PI / 2048);
        n = normalize(up - east * dx * k / max(cos(lat), 0.08) - north * dy * k);
    }
    return surf(i.uv, i.w, up, east, north, h, n, 0);
}

// ---- 拡大用タイル
struct TV { float4 p : SV_Position; float3 w : TEXCOORD0; float2 uv : TEXCOORD1; float2 g : TEXCOORD2; float3 up : TEXCOORD3; };
TV vsTile(float3 pos : POSITION, float3 up : UP, float2 uv : UV, float2 g : GUV, float skirt : SKIRT) {
    TV o; float a = Flag.z > 0 ? max(Hgt.SampleLevel(S, g, 0), 0) : 0, h = T.w > 0 ? max(Dem.SampleLevel(C, uv * UvDem.zw + UvDem.xy, 0), 0) : a;
    h = lerp(a, h, Extra.z);
    o.w = pos + Org.xyz + up * (h * View.z - skirt * Org.w); o.p = mul(float4(o.w, 1), VP); o.uv = uv; o.g = g; o.up = up; return o;
}
float4 psTile(TV i) : SV_Target {
    float3 up = normalize(i.up), east = normalize(float3(up.z, 0, -up.x)), north = cross(up, east), n = up; float h = 0;
    if (T.w > 0) {
        float2 q = i.uv * UvDem.zw + UvDem.xy; float e = 1.0 / 256; h = Dem.Sample(C, q);
        float2 a = max(q - e, 0.5 / 256), b = min(q + e, 1 - 0.5 / 256);      // タイルの端では片側だけの差を使う
        float dx = (max(Dem.Sample(C, float2(b.x, q.y)), 0) - max(Dem.Sample(C, float2(a.x, q.y)), 0)) / max((b.x - a.x) * 256, 0.5);
        float dy = (max(Dem.Sample(C, float2(q.x, a.y)), 0) - max(Dem.Sample(C, float2(q.x, b.y)), 0)) / max((b.y - a.y) * 256, 0.5);
        n = normalize(up - (east * dx + north * dy) * View.z / T.z);
    } else if (Flag.z > 0) h = Hgt.Sample(S, i.g);
    float4 c = 0; if (T.y > 0) c = TBase.Sample(C, i.uv * UvBase.zw + UvBase.xy); if (T.x > 0) { float4 t = TImg.Sample(C, i.uv); c = lerp(c, float4(t.rgb / max(t.a, 0.01), 1), T.x * t.a); }
    return surf(i.g, i.w, up, east, north, h, n, float4(c.rgb, c.a * Extra2.w));
}

float4 surf(float2 uv, float3 w, float3 up, float3 east, float3 north, float h, float3 n, float4 tile) {
    float lat = (0.5 - uv.y) * PI, lon = (uv.x - 0.5) * 2 * PI, near_ = Extra.w; float3 v = normalize(-w);
    float sunUp = dot(up, Sun.xyz), day = smoothstep(-0.12, 0.18, sunUp), rim = pow(1 - saturate(dot(up, v)), 3);
    float3 c;
    if (Sun.w > 1.5) {          // ホログラム: 等高線
        float land = saturate(h / 50);
        float slope = saturate(1 - dot(n, up)) * 6;
        c = lerp(float3(0.002, 0.022, 0.035) + float3(0, 0.05, 0.07) * saturate(1 + h / 6000), float3(0.005, 0.10, 0.085), land);
        float g = max(h, 0) / Extra2.x, fw = fwidth(g);
        c += land * float3(0.05, 0.95, 0.70) * (1 - saturate(abs(frac(g - 0.5) - 0.5) / max(fw, 1e-4))) * saturate(0.55 / max(fw, 0.2)) * 0.5;
        c += land * float3(0.1, 0.8, 0.7) * slope * 0.5;
        c *= 0.65 + 0.6 * lerp(day, 1, near_);
        c += float3(0.05, 0.9, 0.7) * rim * 0.7;
    } else {
        c = Day.Sample(S, uv).rgb;
        float2 q = float2((lon - PatchBox.x) / PatchBox.z, 1 - (lat - PatchBox.y) / PatchBox.w);
        float2 e = min(q, 1 - q); float pa = Flag.x * smoothstep(0, 0.06, min(e.x, e.y));
        float3 pc = Patch.SampleLevel(S, saturate(q), 0).rgb;
        if (Sun.w > 0.5) { float3 l = Live.Sample(S, uv).rgb; float has = Flag.w * smoothstep(0.02, 0.06, max(l.r, max(l.g, l.b))); c = lerp(c, l, has); pa *= smoothstep(0.02, 0.06, max(pc.r, max(pc.g, pc.b))); }
        c = lerp(c, pc, pa);
        c = c * c * 1.25 + c * 0.35;                                    // コントラスト強調
        float3 t = tile.rgb, tn = saturate(lerp(dot(t, float3(0.3, 0.59, 0.11)), t, 1.18)); tn = saturate((tn - 0.5) * 1.10 + 0.485); c = lerp(c, lerp(pow(t, 0.9), tn, near_), tile.a);
        float diff = saturate(dot(n, Sun.xyz) + 0.15), relief = 0.75 + 0.5 * saturate(dot(n, normalize(up + north * 0.6 - east * 0.6)));
        float water = Flag.z > 0 && Sun.w < 0.5 ? saturate(-h / 80) : 0;
        float spec = pow(saturate(dot(reflect(-Sun.xyz, up), v)), 40) * water * 0.35;
        float3 nightC = c * float3(0.10, 0.17, 0.25) * relief;
        if (Flag.y > 0) { float3 l = Night.Sample(S, uv).rgb; nightC += pow(saturate(l - 0.12), 1.3) * float3(2.2, 1.7, 1.0); }
        float3 L = normalize(up * 0.9 + north * 0.7 - east * 0.7);
        float shade = clamp(1 + 0.85 * (dot(n, L) - dot(up, L)), 0.5, 1.4);      // 近景は北西からの光で起伏を見せる。夜でも明るいまま
        float3 far_ = lerp(nightC, c * (0.35 + 0.95 * diff) * relief + spec, day);
        far_ = lerp(far_, far_ * float3(0.75, 1.02, 1.08), 0.6) + float3(0.10, 0.45, 0.8) * rim * (0.25 + 0.75 * day);
        c = lerp(far_, c * shade, near_);
        float km = length(w) * 6371, u = max(EyeLo.w, 0.01) / 8, air = km * (1 - exp(-u)) / u;      // 大気の厚みを通った距離だけ霞ませる
        c = lerp(c, skyColor(normalize(w)) * lerp(0.25 + 0.75 * day, 1, near_), (1 - exp(-air / 75)) * smoothstep(1500, 200, EyeLo.w));
    }
    if (Extra.x > 0) { float4 r = Rain.Sample(S, uv); c = c * (1 - r.a * 0.85) + r.rgb * 0.95 * Extra.x; }
    float la = degrees(lat), lo = degrees(lon);
    float gr = max(gridLine(la, 15), abs(la) < 84 ? gridLine(lo, 15) : 0);
    c += float3(0.05, 0.75, 0.75) * gr * View.w * (1 - near_);
    return float4(c, 1);
}

// ---- 点(航空機・衛星・カメラなど)
struct PI_ { float3 pos : POSITION; float size : SIZE; float3 dir : DIR; float4 col : COLOR; float shape : SHAPE; };
struct PV { float4 p : SV_Position; float2 q : TEXCOORD0; float4 c : COLOR; nointerpolation float s : SHAPE; };
PV vsPoint(PI_ i, uint id : SV_VertexID) {
    PV o; float2 q = float2(id & 1, id >> 1) * 2 - 1; o.q = q; o.c = i.col; o.s = i.shape;
    float3 e = toEye(i.pos); float4 p = mul(float4(e, 1), VP);
    if ((i.shape > 0.5 && i.shape < 1.5) || (i.shape > 4.5 && i.shape < 5.5)) {
        float4 t = mul(float4(e + i.dir * length(e) * 0.004, 1), VP);
        float2 d = (t.xy / t.w - p.xy / p.w) * View.xy; float l = length(d); d = l > 1e-6 ? d / l : float2(0, 1);
        q = float2(q.x * d.y + q.y * d.x, -q.x * d.x + q.y * d.y);
    }
    float sz = i.size * (i.shape > 0.5 && i.shape < 1.5 ? lerp(1, clamp(0.006 / length(e), 0.35, 1), Extra.w) : 1); p.xy += q * sz / View.xy * p.w; p.z = min(p.z * 1.03, p.w); o.p = p; return o;      // 地面に半分埋まらないよう少し手前に
}
float seg(float2 p, float2 a, float2 b, float r) { float2 pa = p - a, ba = b - a; return length(pa - ba * saturate(dot(pa, ba) / dot(ba, ba))) - r; }
float4 psPoint(PV i) : SV_Target {
    float a, w = fwidth(i.q.x) + 1e-4; float3 c = i.c.rgb; float r = length(i.q);
    if (i.s < 0.5) a = smoothstep(1, 0.75, r * 1.9) + 0.45 * pow(saturate(1 - r), 2);
    else if (i.s < 1.5) {
        float2 p = float2(abs(i.q.x), i.q.y);
        float d = min(seg(p, float2(0, 0.8), float2(0, -0.75), 0.10), min(seg(p, float2(0, 0.22), float2(0.82, -0.22), 0.09), seg(p, float2(0, -0.62), float2(0.34, -0.80), 0.07)));
        a = saturate(0.5 - d / w); float o = saturate(0.5 - (d - 0.13) / w) * 0.75; c *= a; a = max(a, o); if (a > 0) c /= a;
    }
    else if (i.s < 2.5) { float d = abs(r - 0.85); a = saturate(1.2 - d / w * 0.7) * (frac(atan2(i.q.y, i.q.x) / 1.5708 + EyeHi.w * 0.25) < 0.72 ? 1 : 0.1); }
    else if (i.s < 3.5) { float m = max(abs(i.q.x), abs(i.q.y)); a = m < 0.42 ? 1 : (m < 0.62 ? 0.55 * step(m, 0.60) : 0); c *= m < 0.42 ? 1 : 0.25; }
    else if (i.s > 4.5 && i.s < 5.5) { float2 p = float2(abs(i.q.x), i.q.y); float hw = p.y > 0.1 ? 0.36 * saturate((0.95 - p.y) / 0.85) : 0.36; float d = max(p.x - hw, -0.85 - p.y); a = saturate(0.5 - d / w); float o = saturate(0.5 - (d - 0.12) / w) * 0.7; c *= a; a = max(a, o); if (a > 0) c /= a; }
    else if (i.s > 5.5) { float2 p = float2(abs(i.q.x), -i.q.y); float d = max(p.x * 0.87 + (-p.y) * 0.5 - 0.42, p.y - 0.5); a = d < 0 ? (d > -0.16 ? 1 : 0.35) : 0; }
    else { float2 p = abs(i.q); a = min(p.x, p.y) < 0.16 && max(p.x, p.y) < 0.9 ? 1 : 0; }
    clip(a - 0.01);
    return float4(c, saturate(a) * i.c.a);
}

// ---- 線
struct LV { float4 p : SV_Position; float4 c : COLOR; };
LV vsLine(float3 pos : POSITION, float4 col : COLOR) { LV o; o.p = mul(float4(toEye(pos), 1), VP); o.c = col; return o; }
LV vsBorder(float3 pos : POSITION, float4 col : COLOR) {     // 国境線・海底ケーブルは地形に沿わせ、線より細かい地面が見える高さでは消す
    LV o; float3 d = normalize(pos); float2 uv = float2(atan2(-d.z, d.x) / (2 * PI) + 0.5, 0.5 - asin(clamp(d.y, -1, 1)) / PI);
    d *= 1 + Extra2.y + (Flag.z > 0 ? max(Hgt.SampleLevel(S, uv, 0), 0) : 0) * View.z;
    o.p = mul(float4(toEye(d), 1), VP); o.c = float4(col.rgb, col.a * Extra.y); return o;
}
float4 psLine(LV i) : SV_Target { return i.c; }
)" R"(
// ---- 月・惑星・太陽: 視点を向いた板に、光線と球の交点を求めて描く
cbuffer BB : register(b2) { float4 BC; float4 BR; float4 BU; float4 AX; float4 AY; float4 AP; float4 BS; float4 BCol; float4 BRing; };   // BC.w=半径 BR.w=板の半分の大きさ BS.w=種類 BCol.w=画像あり
Texture2D BTex : register(t9);
struct BV { float4 p : SV_Position; float2 q : TEXCOORD0; float3 w : TEXCOORD1; };
BV vsBody(uint id : SV_VertexID) { BV o; float2 q = float2(id & 1, id >> 1) * 2 - 1; o.w = BC.xyz + (BR.xyz * q.x + BU.xyz * q.y) * BR.w; o.q = q * BR.w / BC.w; o.p = mul(float4(o.w, 1), VP); return o; }
float vnoise(float3 p) { float3 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f); i += 37; float2 o = float2(0, 1); return lerp(lerp(lerp(hash(i), hash(i + o.yxx), f.x), lerp(hash(i + o.xyx), hash(i + o.yyx), f.x), f.y), lerp(lerp(hash(i + o.xxy), hash(i + o.yxy), f.x), lerp(hash(i + o.xyy), hash(i + 1), f.x), f.y), f.z); }
float4 psBody(BV i) : SV_Target {
    float3 c = BC.xyz / BC.w, n; float d = length(c), b;
    if (d > 50) { b = length(i.q); n = BR.xyz * i.q.x + BU.xyz * i.q.y - c / d * sqrt(saturate(1 - b * b)); }
    else { float3 r = normalize(i.w), m = r * dot(r, c) - c; b = length(m); n = m - r * sqrt(saturate(1 - b * b)); }
    float a = saturate(0.5 + (1 - b) / max(fwidth(b), 1e-6)); n = normalize(n);
    float2 uv = float2(atan2(dot(n, AY.xyz), dot(n, AX.xyz)) / (2 * PI) + 0.5, 0.5 - asin(clamp(dot(n, AP.xyz), -1, 1)) / PI), gx = ddx(uv), gy = ddy(uv); gx.x -= round(gx.x); gy.x -= round(gy.x);
    float3 t = BCol.w > 0 ? BTex.SampleGrad(S, uv, gx, gy).rgb : BCol.rgb; if (BCol.w < 0.5 && BS.w < 0.5) { float3 s = float3(dot(n, AX.xyz), dot(n, AY.xyz), dot(n, AP.xyz)) + BCol.rgb * 9; t *= 0.55 + 0.45 * vnoise(s * 2.3) + 0.28 * vnoise(s * 6) + 0.16 * vnoise(s * 15); } float mu = saturate(dot(n, -c / d));
    if (BS.w > 0.5 && BS.w < 1.5) { float g = pow(saturate(1 - (b - 1) / 3), 4) * 0.55; return float4(lerp(float3(1, 0.72, 0.35), t * 1.15 * (0.55 + 0.45 * mu) + float3(0.25, 0.14, 0.02), a), max(a, g)); }
    clip(a - 0.01); float l = dot(n, BS.xyz); float3 col = t * (0.025 + 1.1 * pow(saturate(l), 0.8));
    if (BS.w > 1.5) { col = t * (0.03 + 1.25 * saturate(l + 0.05)); if (Flag.y > 0) col += pow(saturate(Night.SampleGrad(S, uv, gx, gy).rgb - 0.12), 1.3) * float3(2.2, 1.7, 1.0) * smoothstep(0.1, -0.12, l); col += float3(0.15, 0.45, 0.9) * pow(1 - mu, 3) * saturate(l + 0.3); }
    return float4(col, a);
}
BV vsRing(uint id : SV_VertexID) { BV o; float2 q = float2(id & 1, id >> 1) * 2 - 1; o.w = BC.xyz + (AX.xyz * q.x + AY.xyz * q.y) * BRing.y; o.q = q; o.p = mul(float4(o.w, 1), VP); return o; }
float4 psRing(BV i) : SV_Target {
    float r = length(i.q) * BRing.y, u = (r - BRing.x) / (BRing.y - BRing.x), w = fwidth(u); clip(u); clip(1 - u); float4 t = BCol.w > 0 ? BTex.SampleGrad(C, float2(u, 0.5), float2(w, 0), 0) : float4(BCol.rgb * 0.5, 0.5);
    float3 p = (AX.xyz * i.q.x + AY.xyz * i.q.y) * BRing.y / BC.w; float k = dot(p, BS.xyz), lit = k < 0 && length(p - BS.xyz * k) < 1 ? 0.06 : 1;      // 本体の影
    return float4(t.rgb / max(t.a, 0.01) * lit, t.a);
}
)" R"(
// ---- 人工衛星と探査機の立体モデル
cbuffer MB : register(b3) { float4 MC; float4 MX; float4 MY; float4 MZ; float4 MS; float4 MR; };      // MC.w=大きさ MS.w=日なたの割合 MR: 太陽電池の角度(cos, sin), 地球の照り返し
struct MV { float4 p : SV_Position; float3 w : TEXCOORD0; float3 n : TEXCOORD1; float2 uv : TEXCOORD2; float3 o : TEXCOORD3; nointerpolation float m : MAT; };
MV vsSat(float3 p : POSITION, float3 n : NORMAL, float2 uv : UV, float m : MAT, float r : ROT) {
    MV o; if (r > 0.5) { p = float3(MR.x * p.x + MR.y * p.z, p.y, -MR.y * p.x + MR.x * p.z); n = float3(MR.x * n.x + MR.y * n.z, n.y, -MR.y * n.x + MR.x * n.z); }
    o.o = p; o.w = MC.xyz + (MX.xyz * p.x + MY.xyz * p.y + MZ.xyz * p.z) * MC.w; o.n = MX.xyz * n.x + MY.xyz * n.y + MZ.xyz * n.z; o.uv = uv; o.m = m; o.p = mul(float4(o.w, 1), VP); return o;
}
float4 psSat(MV i) : SV_Target {
    float3 v = normalize(-i.w), n = normalize(i.n), l = MS.xyz, alb = 0.78, sc = 0.25; float gloss = 24, k = 1; if (dot(n, v) < 0) n = -n;
    int m = (int)(i.m + 0.5); if (m >= 10) { alb = float3(0.95, 0.66, 0.20); sc = float3(1.3, 0.95, 0.4); gloss = 50; }
    else if (m == 1 || m == 7) { float3 q = i.o * (m == 1 ? 46 : 20); float3 g = float3(vnoise(q), vnoise(q + 17.3), vnoise(q + 41.9)) - 0.5; n = normalize(n + g * (m == 1 ? 0.95 : 0.07)); alb = m == 1 ? float3(0.86, 0.58, 0.20) : float3(0.60, 0.57, 0.64); sc = m == 1 ? float3(1.5, 1.05, 0.45) : 0.5; gloss = m == 1 ? 22 : 30; }
    else if (m == 2) { float2 f = abs(frac(i.uv) - 0.5) * 2, fw = fwidth(i.uv) * 2; float line_ = max(smoothstep(0.90 - fw.x, 0.97, f.x), smoothstep(0.90 - fw.y, 0.97, f.y)) * saturate(1.3 - max(fw.x, fw.y)); alb = lerp(float3(0.045, 0.075, 0.24) * (0.85 + 0.3 * hash(floor(float3(i.uv, 3)))), float3(0.55, 0.60, 0.68), line_ * 0.8); sc = float3(0.5, 0.7, 1.2); gloss = 70; }
    else if (m == 3) { alb = 0.07; sc = 0.15; } else if (m == 4) { alb = float3(0.52, 0.54, 0.57); sc = 0.6; gloss = 40; }
    else if (m == 5) { alb = float3(0.42, 0.38, 0.32); sc = 0.1; } else if (m == 6) { alb = float3(0.70, 0.73, 0.78); sc = 1.1; gloss = 60; k = 0.85 + 0.15 * vnoise(i.o * 30); }
    else { float pn = max(smoothstep(0.96, 0.99, abs(frac(i.uv.x) - 0.5) * 2), smoothstep(0.96, 0.99, abs(frac(i.uv.y) - 0.5) * 2)); k = 1 - 0.18 * pn * saturate(1 - fwidth(i.uv.x) * 4); }
    float d = saturate(dot(n, l)), s = pow(saturate(dot(n, normalize(l + v))), gloss) * step(0.001, d), e = saturate(dot(n, MZ.xyz) * 0.6 + 0.4), rim = pow(1 - saturate(dot(n, v)), 3);
    float3 c = alb * k * (d * 1.25 * MS.w + float3(0.32, 0.46, 0.66) * e * MR.z + float3(0.15, 0.17, 0.22) * (0.55 + 0.45 * saturate(dot(n, v)))) + sc * s * MS.w + float3(0.25, 0.5, 0.9) * rim * 0.10;
    c = c * (1 + c * 0.15) / (1 + c * 0.42); return float4(pow(saturate(c), 0.82), 1);
}
)";

struct CBData { XMFLOAT4X4 vp; XMFLOAT4 eyeHi, eyeLo, rayX, rayY, rayF, sun, view, patch, flag, extra, extra2; };
struct BBData { XMFLOAT4 c, r, u, ax, ay, ap, sun, col, ring; };
struct TBData { XMFLOAT4 org, uvBase, uvDem, t; };
static double smooth(double a, double b, double x) { x = std::clamp((x - a) / (b - a), 0.0, 1.0); return x * x * (3 - 2 * x); }

XMFLOAT3 globePos(double la, double lo, double r) {
    la *= kDeg; lo *= kDeg;
    return { (float)(r * cos(la) * cos(lo)), (float)(r * sin(la)), (float)(-r * cos(la) * sin(lo)) };
}

bool Globe::init(ID3D11Device* d, ID3D11DeviceContext* c) {
    dev_ = d; ctx_ = c;
    auto compile = [&](const char* fn, const char* target) {
        P<ID3DBlob> b, e;
        if (FAILED(D3DCompile(kShader, strlen(kShader), "globe", nullptr, nullptr, fn, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e))) {
            if (e) { OutputDebugStringA((char*)e->GetBufferPointer()); writeFile(dataDir() + L"\\shader_error.txt", std::string((char*)e->GetBufferPointer(), e->GetBufferSize())); }
            b.Reset();
        }
        return b;
    };
    auto vsS = compile("vsSky", "vs_5_0"), psS = compile("psSky", "ps_5_0"), vsE = compile("vsEarth", "vs_5_0"), psE = compile("psEarth", "ps_5_0"),
         vsP = compile("vsPoint", "vs_5_0"), psP = compile("psPoint", "ps_5_0"), vsL = compile("vsLine", "vs_5_0"), psL = compile("psLine", "ps_5_0"), vsB = compile("vsBorder", "vs_5_0"), vsT = compile("vsTile", "vs_5_0"), psT = compile("psTile", "ps_5_0");
    if (!vsB || !vsT || !psT || !vsS || !psS || !vsE || !psE || !vsP || !psP || !vsL || !psL) return false;
    auto VS = [&](P<ID3DBlob>& b, P<ID3D11VertexShader>& o) { d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &o); };
    auto PS = [&](P<ID3DBlob>& b, P<ID3D11PixelShader>& o) { d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &o); };
    VS(vsS, vsSky_); PS(psS, psSky_); VS(vsE, vsEarth_); PS(psE, psEarth_); VS(vsP, vsPoint_); PS(psP, psPoint_); VS(vsL, vsLine_); PS(psL, psLine_); VS(vsB, vsBorder_); VS(vsT, vsTile_); PS(psT, psTile_);
    D3D11_INPUT_ELEMENT_DESC ie[] = { { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
    d->CreateInputLayout(ie, 1, vsE->GetBufferPointer(), vsE->GetBufferSize(), &ilEarth_);
    auto vsBo = compile("vsBody", "vs_5_0"), psBo = compile("psBody", "ps_5_0"), vsRi = compile("vsRing", "vs_5_0"), psRi = compile("psRing", "ps_5_0"); if (!vsBo || !psBo || !vsRi || !psRi) return false; VS(vsBo, vsBody_); PS(psBo, psBody_); VS(vsRi, vsRing_); PS(psRi, psRing_);
    auto vsSa = compile("vsSat", "vs_5_0"), psSa = compile("psSat", "ps_5_0"); if (!vsSa || !psSa) return false; VS(vsSa, vsSat_); PS(psSa, psSat_);
    { const auto V0 = D3D11_INPUT_PER_VERTEX_DATA; D3D11_INPUT_ELEMENT_DESC im[] = { { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, V0, 0 }, { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, V0, 0 }, { "UV", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, V0, 0 }, { "MAT", 0, DXGI_FORMAT_R32_FLOAT, 0, 32, V0, 0 }, { "ROT", 0, DXGI_FORMAT_R32_FLOAT, 0, 36, V0, 0 } }; d->CreateInputLayout(im, 5, vsSa->GetBufferPointer(), vsSa->GetBufferSize(), &ilSat_);
      for (int i = 0; i < SatModelCount; i++) { auto q = buildSatModel(i); satN_[i] = (UINT)q.size(); D3D11_BUFFER_DESC bd{ satN_[i] * (UINT)sizeof(SatVertex), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER }; D3D11_SUBRESOURCE_DATA sd{ q.data() }; d->CreateBuffer(&bd, &sd, &satVb_[i]); } D3D11_BUFFER_DESC bd{ 96, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE }; d->CreateBuffer(&bd, nullptr, &satCb_); }
    const auto I = D3D11_INPUT_PER_INSTANCE_DATA;
    D3D11_INPUT_ELEMENT_DESC ip[] = { { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, I, 1 }, { "SIZE", 0, DXGI_FORMAT_R32_FLOAT, 0, 12, I, 1 },
        { "DIR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 16, I, 1 }, { "COLOR", 0, DXGI_FORMAT_B8G8R8A8_UNORM, 0, 28, I, 1 }, { "SHAPE", 0, DXGI_FORMAT_R32_FLOAT, 0, 32, I, 1 } };
    d->CreateInputLayout(ip, 5, vsP->GetBufferPointer(), vsP->GetBufferSize(), &ilPoint_);
    D3D11_INPUT_ELEMENT_DESC il[] = { { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }, { "COLOR", 0, DXGI_FORMAT_B8G8R8A8_UNORM, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
    d->CreateInputLayout(il, 2, vsL->GetBufferPointer(), vsL->GetBufferSize(), &ilLine_);

    const auto V = D3D11_INPUT_PER_VERTEX_DATA;
    D3D11_INPUT_ELEMENT_DESC it[] = { { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, V, 0 }, { "UP", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, V, 0 }, { "UV", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, V, 0 }, { "GUV", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 32, V, 0 }, { "SKIRT", 0, DXGI_FORMAT_R32_FLOAT, 0, 40, V, 0 } };
    d->CreateInputLayout(it, 5, vsT->GetBufferPointer(), vsT->GetBufferSize(), &ilTile_); if (!tiles_.init(d)) return false;

    constexpr UINT NX = 1080, NY = 540;
    std::vector<XMFLOAT2> v; std::vector<UINT> ix;
    v.reserve((NX + 1) * (NY + 1)); ix.reserve(NX * NY * 6);
    for (UINT y = 0; y <= NY; y++) for (UINT x = 0; x <= NX; x++) v.push_back({ (float)x / NX, (float)y / NY });
    for (UINT y = 0; y < NY; y++) for (UINT x = 0; x < NX; x++) { UINT a = y * (NX + 1) + x, b = a + NX + 1; ix.insert(ix.end(), { a, b, a + 1, a + 1, b, b + 1 }); }
    indexCount_ = (UINT)ix.size();
    auto buf = [&](UINT bytes, UINT bind, const void* data, bool dyn, P<ID3D11Buffer>& o) {
        D3D11_BUFFER_DESC bd{ bytes, dyn ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_IMMUTABLE, bind, dyn ? (UINT)D3D11_CPU_ACCESS_WRITE : 0u };
        D3D11_SUBRESOURCE_DATA sd{ data }; return SUCCEEDED(d->CreateBuffer(&bd, data ? &sd : nullptr, &o));
    };
    if (!buf((UINT)(v.size() * 8), D3D11_BIND_VERTEX_BUFFER, v.data(), false, mesh_) || !buf((UINT)(ix.size() * 4), D3D11_BIND_INDEX_BUFFER, ix.data(), false, index_)) return false;
    buf(sizeof(CBData), D3D11_BIND_CONSTANT_BUFFER, nullptr, true, cb_); buf(sizeof(TBData), D3D11_BIND_CONSTANT_BUFFER, nullptr, true, tb_); buf(sizeof(BBData), D3D11_BIND_CONSTANT_BUFFER, nullptr, true, bb_);

    D3D11_BLEND_DESC bl{}; bl.RenderTarget[0] = { TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL };
    d->CreateBlendState(&bl, &blend_);
    D3D11_DEPTH_STENCIL_DESC ds{ TRUE, D3D11_DEPTH_WRITE_MASK_ALL, D3D11_COMPARISON_GREATER_EQUAL }; d->CreateDepthStencilState(&ds, &depthOn_);
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; d->CreateDepthStencilState(&ds, &depthRead_);
    ds.DepthEnable = FALSE; d->CreateDepthStencilState(&ds, &depthOff_);
    D3D11_RASTERIZER_DESC rs{ D3D11_FILL_SOLID, D3D11_CULL_NONE }; rs.DepthClipEnable = TRUE; rs.MultisampleEnable = TRUE; d->CreateRasterizerState(&rs, &rs_); rs.ScissorEnable = TRUE; d->CreateRasterizerState(&rs, &rsCut_);
    D3D11_SAMPLER_DESC sm{ D3D11_FILTER_ANISOTROPIC, D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP, 0, 8, D3D11_COMPARISON_NEVER, {}, 0, D3D11_FLOAT32_MAX };
    d->CreateSamplerState(&sm, &samp_); sm.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP; sm.MaxAnisotropy = 16; d->CreateSamplerState(&sm, &sampC_);
    return true;
}

Globe::P<ID3D11ShaderResourceView> Globe::upload(const feeds::Texture& t) {
    P<ID3D11Texture2D> x; P<ID3D11ShaderResourceView> s;
    D3D11_TEXTURE2D_DESC td{ (UINT)t.w, (UINT)t.h, 0, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, D3D11_RESOURCE_MISC_GENERATE_MIPS };
    if (FAILED(dev_->CreateTexture2D(&td, nullptr, &x)) || FAILED(dev_->CreateShaderResourceView(x.Get(), nullptr, &s))) return nullptr;
    ctx_->UpdateSubresource(x.Get(), 0, nullptr, t.px.data(), t.w * 4, 0);
    ctx_->GenerateMips(s.Get());
    return s;
}

void Globe::syncTextures() {
    syncCables();
    auto take = [&](auto& snap, auto& seen, P<ID3D11ShaderResourceView>& dst) {
        auto n = snap.get(); if (n == seen || !*n) return false;
        seen = n; if (auto s = upload(**n)) dst = s; return true;
    };
    if (take(feeds::texDay, sDay_, day_)) hasDay_ = true; for (int i = 0; i < feeds::kBodyTex; i++) take(feeds::texBody[i], sBody_[i], bodyTex_[i]);
    take(feeds::texNight, sNight_, night_); take(feeds::texLive, sLive_, live_); take(feeds::texRain, sRain_, rain_);
    if (auto n = feeds::texPatch.get(); n != sPatch_ && *n) {
        sPatch_ = n; auto& p = **n;
        if (auto s = upload(p.tex)) { patch_ = s; patchBox_[0] = p.lon0; patchBox_[1] = p.lat0; patchBox_[2] = p.lonSpan; patchBox_[3] = p.latSpan; patchAlpha_ = 0; }
    }
    if (auto n = feeds::texHeight.get(); n != sHeight_ && *n) {
        sHeight_ = n; cpuHeight_ = *n; P<ID3D11Texture2D> x;
        D3D11_TEXTURE2D_DESC td{ (UINT)feeds::kHgtW, (UINT)feeds::kHgtH, 1, 1, DXGI_FORMAT_R32_FLOAT, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE };
        D3D11_SUBRESOURCE_DATA sd{ cpuHeight_->data(), (UINT)feeds::kHgtW * 4 };
        if (SUCCEEDED(dev_->CreateTexture2D(&td, &sd, &x))) dev_->CreateShaderResourceView(x.Get(), nullptr, &height_);
    }
    if (auto w = feeds::world.get(); w != sWorld_ && !w->list.empty()) {
        sWorld_ = w; std::vector<GlobeLine> l;
        for (auto& c : w->list) for (auto& r : c.rings) for (size_t i = 1; i < r.p.size(); i++) {
            auto &a = r.p[i - 1], &b = r.p[i];
            if ((a.second < -89 && b.second < -89) || (fabs(a.first) > 179.9 && fabs(b.first) > 179.9)) continue;   // 地図の継ぎ目
            int n = 1 + (int)(std::max(fabs(a.first - b.first), fabs(a.second - b.second)) / 2);
            for (int k = 0; k < n; k++) for (int e = 0; e < 2; e++) { float t = (float)(k + e) / n; l.push_back({ globePos(a.second + (b.second - a.second) * t, a.first + (b.first - a.first) * t), 0xB033F0D0 }); }
        }
        borderCount_ = (UINT)l.size(); borders_.Reset();
        D3D11_BUFFER_DESC bd{ borderCount_ * (UINT)sizeof(GlobeLine), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER }; D3D11_SUBRESOURCE_DATA sd{ l.data() };
        if (borderCount_) dev_->CreateBuffer(&bd, &sd, &borders_);
    }
}

// 海底ケーブルは変化しないので一度だけGPUへ送る
void Globe::syncCables() {
    auto w = feeds::cables.get(); if (w == sCables_ || w->empty()) return;
    sCables_ = w; std::vector<GlobeLine> l;
    for (auto& c : *w) for (auto& p : c.parts) for (size_t i = 1; i < p.size(); i++) { auto &a = p[i - 1], &b = p[i]; if (fabsf(a.first - b.first) > 180) continue; int n = 1 + (int)(std::max(fabsf(a.first - b.first), fabsf(a.second - b.second)) / 2);
        for (int k = 0; k < n; k++) for (int e = 0; e < 2; e++) { float t = (float)(k + e) / n; l.push_back({ globePos(a.second + (b.second - a.second) * t, a.first + (b.first - a.first) * t), 0xD0000000 | c.color }); } }
    cableCount_ = (UINT)l.size(); cables_.Reset(); D3D11_BUFFER_DESC bd{ cableCount_ * (UINT)sizeof(GlobeLine), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER }; D3D11_SUBRESOURCE_DATA sd{ l.data() }; if (cableCount_) dev_->CreateBuffer(&bd, &sd, &cables_);
}

// 拡大するほど標高を実際の比率に近づける
double Globe::heightScale() const { double near_ = std::max(1.0, exaggeration / 12.0); return near_ + std::max(0.0, exaggeration - near_) * pow(smooth(log(0.008), log(0.7), log(std::max(1e-6f, alt))), 1.3); }
double Globe::surfaceGap() const { return std::min(0.0012, alt * 0.0015); }
double Globe::seaRadius() const { return 1 + surfaceGap(); }
float Globe::groundMeters(double la, double lo) const {
    if (!terrain) return 0; float coarse = 0, fine;
    if (cpuHeight_) { int x = ((int)((lo + 180) / 360 * feeds::kHgtW) % feeds::kHgtW + feeds::kHgtW) % feeds::kHgtW, y = std::clamp((int)((90 - la) / 180 * feeds::kHgtH), 0, feeds::kHgtH - 1); coarse = std::max(0.f, (*cpuHeight_)[(size_t)y * feeds::kHgtW + x]); }
    if (alt < 0.4f && fabs(la - lat) < alt * 100 + 1 && fabs(std::remainder(lo - lon, 360.0)) * cos(lat * kDeg) < alt * 100 + 1 && tiles_.height(la, lo, fine)) return fine;      // 表示中の地形と同じ高さにそろえる
    return coarse;
}
double Globe::groundRadius(double la, double lo) const { return 1 + surfaceGap() + groundMeters(la, lo) / 6371000.0 * heightScale(); }

void Globe::updateCamera(RECT view) {
    view_ = view; space_ = false;
    lat = std::clamp(lat, -89.0, 89.0); lon = std::remainder(lon, 360.0); alt = std::clamp(alt, kMinAlt, kMaxAlt);
    double w = (double)std::max(1L, view.right - view.left), h = (double)std::max(1L, view.bottom - view.top), la = lat * kDeg, lo = lon * kDeg;
    double U[3] = { cos(la) * cos(lo), sin(la), -cos(la) * sin(lo) }, E[3] = { -sin(lo), 0, -cos(lo) }, N[3] = { U[1] * E[2] - U[2] * E[1], U[2] * E[0] - U[0] * E[2], U[0] * E[1] - U[1] * E[0] };
    // 遠景では傾きを抑え、地球が画面中央に収まるようにする
    double t = tilt * std::clamp((2.2 - alt) / 1.6, 0.0, 1.0) * kDeg, hd = heading * kDeg, want = targetRadius > 0 ? targetRadius : 1 + (groundRadius(lat, lon) - 1) * smooth(0.9, 0.5, alt);
    ground_ = targetRadius > 0 || ground_ < 1 ? want : ground_ + (want - ground_) * 0.18;      // 細かい標高が届いたときに画面が跳ねないようにする
    double F[3], eye[3], up[3], fw[3], rt[3], len = 0;
    for (int i = 0; i < 3; i++) { F[i] = N[i] * cos(hd) + E[i] * sin(hd); eye[i] = U[i] * ground_ + (U[i] * cos(t) - F[i] * sin(t)) * alt; len += eye[i] * eye[i]; } len = sqrt(len);
    double ela = asin(std::clamp(eye[1] / len, -1.0, 1.0)) / kDeg, elo = atan2(-eye[2], eye[0]) / kDeg, floor_ = groundRadius(ela, elo) + std::max(1.2e-5, alt * 0.02);
    if (len < floor_) { for (auto& e : eye) e *= floor_ / len; len = floor_; }      // 山の中にもぐらない
    double fl = 0; for (int i = 0; i < 3; i++) { fw[i] = U[i] * ground_ - eye[i]; fl += fw[i] * fw[i]; } fl = sqrt(fl); for (auto& f : fw) f /= fl;
    for (int i = 0; i < 3; i++) up[i] = F[i] * cos(t) + U[i] * sin(t);
    rt[0] = fw[1] * up[2] - fw[2] * up[1]; rt[1] = fw[2] * up[0] - fw[0] * up[2]; rt[2] = fw[0] * up[1] - fw[1] * up[0]; double rl = sqrt(rt[0] * rt[0] + rt[1] * rt[1] + rt[2] * rt[2]); for (auto& r : rt) r /= rl;
    up[0] = rt[1] * fw[2] - rt[2] * fw[1]; up[1] = rt[2] * fw[0] - rt[0] * fw[2]; up[2] = rt[0] * fw[1] - rt[1] * fw[0];
    for (int i = 0; i < 3; i++) { eye_[i] = eye[i]; fw_[i] = fw[i]; rt_[i] = rt[i]; up_[i] = up[i]; }
    eyeLen_ = len; ty_ = tan(20 * kDeg); tx_ = ty_ * w / h; clear_ = std::max(1e-6, len - groundRadius(ela, elo)); const double front = targetRadius > 0 ? std::min(clear_, (double)alt) : clear_;
    // 近くも遠くも同時に描けるよう、奥行きは逆向き(近=1, 遠=0)のfloatで持つ
    XMMATRIX V = XMMatrixLookToRH(XMVectorZero(), XMVectorSet((float)fw[0], (float)fw[1], (float)fw[2], 0), XMVectorSet((float)up[0], (float)up[1], (float)up[2], 0));
    XMStoreFloat4x4(&vp_, V * XMMatrixPerspectiveFovRH(40 * (float)kDeg, (float)(w / h), (float)std::max(len + 12, 2500.0), (float)std::clamp(front * 0.2, 5e-7, 0.2)));
}

void Globe::updateSpaceCamera(RECT view, const Vec3d& dir, double clear) {
    using solar::cross; view_ = view; space_ = true; spaceDir_ = dir; spaceClear_ = clear; double w = (double)std::max(1L, view.right - view.left), h = (double)std::max(1L, view.bottom - view.top);
    Vec3d f = solar::operator*(dir, 1 / solar::len(dir)), r = cross(f, { 0, 0, 1 }); r = solar::operator*(r, 1 / std::max(1e-9, solar::len(r))); Vec3d u = cross(r, f);
    double *o[3] = { fw_, rt_, up_ }; const Vec3d* s[3] = { &f, &r, &u }; for (int i = 0; i < 3; i++) { o[i][0] = s[i]->x; o[i][1] = s[i]->y; o[i][2] = s[i]->z; eye_[i] = 0; }
    ty_ = tan(20 * kDeg); tx_ = ty_ * w / h; XMMATRIX V = XMMatrixLookToRH(XMVectorZero(), XMVectorSet((float)f.x, (float)f.y, (float)f.z, 0), XMVectorSet((float)u.x, (float)u.y, (float)u.z, 0));
    XMStoreFloat4x4(&vp_, V * XMMatrixPerspectiveFovRH(40 * (float)kDeg, (float)(w / h), 3e11f, (float)std::max(1.0, clear * 0.05)));
}
void Globe::drawModels() {
    if (models.empty() || !satCb_) return; ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ctx_->IASetInputLayout(ilSat_.Get()); ctx_->VSSetShader(vsSat_.Get(), nullptr, 0); ctx_->PSSetShader(psSat_.Get(), nullptr, 0); ctx_->OMSetDepthStencilState(depthOn_.Get(), 0); ID3D11Buffer* q[] = { satCb_.Get() }; ctx_->VSSetConstantBuffers(3, 1, q); ctx_->PSSetConstantBuffers(3, 1, q); UINT stride = sizeof(SatVertex), off = 0;
    for (auto& m : models) { if (m.id < 0 || m.id >= SatModelCount || !satVb_[m.id]) continue; auto dot = [&](const XMFLOAT3& a) { return a.x * m.sun.x + a.y * m.sun.y + a.z * m.sun.z; }; float a = atan2f(dot(m.x), dot(m.z));      // 太陽電池を太陽へ向ける
        XMFLOAT4 k[6] = { { (float)(m.c.x - eye_[0]), (float)(m.c.y - eye_[1]), (float)(m.c.z - eye_[2]), (float)m.scale }, { m.x.x, m.x.y, m.x.z, 0 }, { m.y.x, m.y.y, m.y.z, 0 }, { m.z.x, m.z.y, m.z.z, 0 }, { m.sun.x, m.sun.y, m.sun.z, m.lit }, { cosf(a), sinf(a), m.shine, 0 } };
        D3D11_MAPPED_SUBRESOURCE p; if (FAILED(ctx_->Map(satCb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &p))) continue; memcpy(p.pData, k, sizeof k); ctx_->Unmap(satCb_.Get(), 0); ctx_->IASetVertexBuffers(0, 1, satVb_[m.id].GetAddressOf(), &stride, &off); ctx_->Draw(satN_[m.id], 0); }
}
// 遠いものから順に描く
void Globe::drawBodies() {
    Vec3d eye{ eye_[0], eye_[1], eye_[2] }; using namespace solar; std::vector<std::pair<double, const SpaceBody*>> o; for (auto& b : bodies) o.push_back({ len(b.c - eye), &b }); std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.first > b.first; });
    ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); ctx_->IASetInputLayout(nullptr); ID3D11Buffer* q[] = { bb_.Get() }; ctx_->VSSetConstantBuffers(2, 1, q); ctx_->PSSetConstantBuffers(2, 1, q);
    for (auto& [d, p] : o) {
        auto& b = *p; if (d <= b.r * 1.0005) continue; Vec3d c = b.c - eye, f = c * (1 / d), r = solar::cross(f, fabs(f.y) < 0.9 ? Vec3d{ 0, 1, 0 } : Vec3d{ 1, 0, 0 }); r = r * (1 / len(r)); Vec3d u = solar::cross(r, f);
        auto F = [](const Vec3d& v, double w) { return XMFLOAT4((float)v.x, (float)v.y, (float)v.z, (float)w); }; double s = b.r * d / std::sqrt(d * d - b.r * b.r) * 1.02 + d * 2 / pxScale(); ID3D11ShaderResourceView* t = b.kind == 2 ? day_.Get() : b.tex < 0 ? nullptr : bodyTex_[b.tex].Get();
        BBData k{ F(c, b.r), F(r, b.kind == 1 ? b.r * 4 : s), F(u, 0), F(b.ax, 0), F(b.ay, 0), F(b.ap, 0), F(b.sun, b.kind), { (b.color >> 16 & 255) / 255.f, (b.color >> 8 & 255) / 255.f, (b.color & 255) / 255.f, t ? 1.f : 0.f }, { (float)b.ringIn, (float)b.ringOut, 0, 0 } };
        auto put = [&] { D3D11_MAPPED_SUBRESOURCE m; if (FAILED(ctx_->Map(bb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false; memcpy(m.pData, &k, sizeof k); ctx_->Unmap(bb_.Get(), 0); return true; };
        if (!put()) continue; ctx_->OMSetDepthStencilState(b.kind == 1 ? depthRead_.Get() : depthOn_.Get(), 0); ctx_->VSSetShader(vsBody_.Get(), nullptr, 0); ctx_->PSSetShader(psBody_.Get(), nullptr, 0); ctx_->PSSetShaderResources(9, 1, &t); ctx_->Draw(4, 0);
        if (b.ringOut > 0) { t = bodyTex_[feeds::kBodyTex - 1].Get(); k.col.w = t ? 1.f : 0.f; if (!put()) continue; ctx_->OMSetDepthStencilState(depthRead_.Get(), 0); ctx_->VSSetShader(vsRing_.Get(), nullptr, 0); ctx_->PSSetShader(psRing_.Get(), nullptr, 0); ctx_->PSSetShaderResources(9, 1, &t); ctx_->Draw(4, 0); }
    }
}

bool Globe::project(const XMFLOAT3& p, float& x, float& y) const {
    double d[3] = { p.x - eye_[0], p.y - eye_[1], p.z - eye_[2] }, z = d[0] * fw_[0] + d[1] * fw_[1] + d[2] * fw_[2]; if (z <= 0) return false;
    double cx = (d[0] * rt_[0] + d[1] * rt_[1] + d[2] * rt_[2]) / (z * tx_), cy = (d[0] * up_[0] + d[1] * up_[1] + d[2] * up_[2]) / (z * ty_); if (cx < -1 || cx > 1 || cy < -1 || cy > 1) return false;
    double dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2], t = -(eye_[0] * d[0] + eye_[1] * d[1] + eye_[2] * d[2]) / dd;
    if (!space_ && t > 0 && t < 1) { double q = 0; for (int i = 0; i < 3; i++) { double a = eye_[i] + d[i] * t; q += a * a; } if (q < (alt < 0.05f ? 0.9995 : 0.995)) return false; }
    x = (float)(view_.left + (cx + 1) / 2 * (view_.right - view_.left)); y = (float)(view_.top + (1 - cy) / 2 * (view_.bottom - view_.top));
    return true;
}
bool Globe::pick(float px, float py, double& la, double& lo) const {
    double cx = ((px - view_.left) / (view_.right - view_.left) * 2 - 1) * tx_, cy = (1 - (py - view_.top) / (view_.bottom - view_.top) * 2) * ty_, d[3], n = 0, b = 0;
    for (int i = 0; i < 3; i++) { d[i] = fw_[i] + rt_[i] * cx + up_[i] * cy; n += d[i] * d[i]; } n = sqrt(n); for (int i = 0; i < 3; i++) { d[i] /= n; b += eye_[i] * d[i]; }
    double R = std::max(1.0, targetRadius > 0 ? 1.0 : ground_), k = b * b - (eyeLen_ * eyeLen_ - R * R), t; if (k < 0 || (t = -b - sqrt(k)) < 0) return false;
    double h[3]; for (int i = 0; i < 3; i++) h[i] = (eye_[i] + d[i] * t) / R; la = asin(std::clamp(h[1], -1.0, 1.0)) / kDeg; lo = atan2(-h[2], h[0]) / kDeg; return true;
}
float Globe::minAlt() { switch (tiles_.maxZoomAt(lat, lon)) { case 18: return kMinAlt; case 17: return 8e-5f; case 16: return 1.4e-4f; case 15: return 2.6e-4f; default: return 7e-4f; } }      // 画像が粗くなりすぎない高さ

// 拡大時、表示範囲だけ高解像度の衛星画像を重ねる
void Globe::patchLogic() {
    patchAlpha_ = std::min(1.f, patchAlpha_ + 0.02f);
    if (alt > 0.9f || alt < 0.03f || mode != 1) return;
    float span = std::clamp(alt * 110, 4.f, 80.f);
    float moved = (float)std::max(fabs(lat - reqLat_), fabs(std::remainder(lon - reqLon_, 360.0)) * cos(lat * kDeg));
    if (reqMode_ == mode && moved < reqSpan_ * 0.2f && span > reqSpan_ * 0.6f && span < reqSpan_ * 1.5f) return;
    if (nowSec() - reqT_ < 1.2) return;
    reqLat_ = (float)lat; reqLon_ = (float)lon; reqSpan_ = span; reqMode_ = mode; reqT_ = nowSec();
    feeds::requestPatch((float)lat, (float)lon, span, true);
}

bool Globe::capture(const std::vector<GlobePoint>& pts, const std::vector<GlobeLine>& lines, P<ID3D11Texture2D>& out) {
    D3D11_TEXTURE2D_DESC td{ (UINT)captureW, (UINT)captureH, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE };
    if (captureW <= 0 || captureH <= 0 || FAILED(dev_->CreateTexture2D(&td, nullptr, &out))) return false;
    RECT r{ 0, 0, captureW, captureH }; if (space_) updateSpaceCamera(r, spaceDir_, spaceClear_); else updateCamera(r); render(out.Get(), r, pts, lines); bool ok = rtv_ && dsv_; w_ = h_ = 0; color_.Reset(); depth_.Reset(); rtv_.Reset(); dsv_.Reset(); return ok;
}
void Globe::render(ID3D11Texture2D* target, RECT view, const std::vector<GlobePoint>& pts, const std::vector<GlobeLine>& lines) {
    D3D11_TEXTURE2D_DESC td; target->GetDesc(&td);
    if (td.Width != w_ || td.Height != h_) {
        w_ = td.Width; h_ = td.Height; color_.Reset(); depth_.Reset(); rtv_.Reset(); dsv_.Reset();
        for (UINT n : { 4u, 2u, 1u }) {      // 8Kではメモリーが足りないことがあるので、なめらかさを下げて試す
            UINT q = 0; dev_->CheckMultisampleQualityLevels(td.Format, n, &q); if (!q && n > 1) continue; samples_ = n; color_.Reset(); depth_.Reset();
            D3D11_TEXTURE2D_DESC c{ w_, h_, 1, 1, td.Format, { samples_, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET };
            dev_->CreateTexture2D(&c, nullptr, &color_); c.Format = DXGI_FORMAT_D32_FLOAT; c.BindFlags = D3D11_BIND_DEPTH_STENCIL; dev_->CreateTexture2D(&c, nullptr, &depth_); if (color_ && depth_) break; }
        if (!color_ || !depth_) return;
        dev_->CreateRenderTargetView(color_.Get(), nullptr, &rtv_); dev_->CreateDepthStencilView(depth_.Get(), nullptr, &dsv_);
    }
    if (!rtv_ || !dsv_) return;
    if (!space_) patchLogic();
    const float lower = alt, alt = targetRadius > 0 && !space_ ? std::max(lower, (float)clear_) : lower;      // 衛星を間近で見ているときは、地表の描き方を視点の高さに合わせる
    float bg[4] = { 0.004f, 0.010f, 0.016f, 1 };
    ctx_->ClearRenderTargetView(rtv_.Get(), bg); ctx_->ClearDepthStencilView(dsv_.Get(), D3D11_CLEAR_DEPTH, 0, 0);

    double sla, slo; subSolar(nowSec(), sla, slo); XMFLOAT3 sun = globePos(sla, slo);
    float vw = (float)(view.right - view.left), vh = (float)(view.bottom - view.top); const float D = (float)kDeg;
    CBData cb; XMStoreFloat4x4(&cb.vp, XMMatrixTranspose(XMLoadFloat4x4(&vp_)));
    float eh[3] = { (float)eye_[0], (float)eye_[1], (float)eye_[2] }, hs = terrain ? (float)(heightScale() / 6371000.0) : 0.f, layer = space_ ? 0.f : (float)smooth(0.95, 0.55, alt), near_ = space_ ? 0.f : era && mode == 0 && alt < 0.5f ? 1.f : (float)smooth(log(0.14), log(0.02), log(alt));
    cb.eyeHi = { eh[0], eh[1], eh[2], (float)fmod(nowSec(), 3600.0) }; cb.eyeLo = { (float)(eye_[0] - eh[0]), (float)(eye_[1] - eh[1]), (float)(eye_[2] - eh[2]), (float)((eyeLen_ - 1) * 6371) };
    cb.rayX = { (float)(rt_[0] * tx_), (float)(rt_[1] * tx_), (float)(rt_[2] * tx_), 0 }; cb.rayY = { (float)(up_[0] * ty_), (float)(up_[1] * ty_), (float)(up_[2] * ty_), 0 }; cb.rayF = { (float)fw_[0], (float)fw_[1], (float)fw_[2], 0 };
    cb.sun = { sun.x, sun.y, sun.z, space_ ? 3.f : (float)mode };
    cb.view = { vw, vh, hs, showGrid ? 0.22f : 0.f };
    cb.patch = { patchBox_[0] * D, patchBox_[1] * D, std::max(1e-4f, patchBox_[2] * D), std::max(1e-4f, patchBox_[3] * D) };
    cb.flag = { patch_ && mode == 1 && alt < 1.1f ? patchAlpha_ * std::clamp((1.1f - alt) * 5, 0.f, 1.f) : 0.f, night_ ? 1.f : 0.f, height_ ? 1.f : 0.f, live_ ? 1.f : 0.f };
    cb.extra = { showRain && rain_ ? 1.f : 0.f, (float)smooth(0.006, 0.03, alt), layer, near_ };
    cb.extra2 = { alt > 0.2f ? 400.f : alt > 0.05f ? 200.f : alt > 0.012f ? 100.f : alt > 0.003f ? 40.f : 10.f, (float)surfaceGap(), layer > 0 ? 1.f : 0.f, mode == 1 ? (float)smooth(0.10, 0.04, alt) : layer };
    if (layer > 0) {
        TileView tv{}; for (int i = 0; i < 3; i++) tv.eye[i] = eye_[i]; tv.right = { (float)rt_[0], (float)rt_[1], (float)rt_[2] }; tv.up = { (float)up_[0], (float)up_[1], (float)up_[2] }; tv.fwd = { (float)fw_[0], (float)fw_[1], (float)fw_[2] };
        tv.tx = (float)tx_; tv.ty = (float)ty_; tv.pxScale = (float)(vh / (2 * ty_)); tv.lat = lat; tv.lon = lon; tv.alt = alt; tv.heightK = hs; tv.images = mode == 0 || (mode == 1 && alt < 0.1f); tv.detail = detail;
        if (captureH) { tv.detail = std::max(1.f, detail); tv.pxScale = std::max(tv.pxScale, (float)(captureH / (2 * ty_))); tv.tx = std::max(tv.tx, (float)(ty_ * captureW / captureH)); tv.maxDraw = 1600; } else if (vh > 1500) tv.maxDraw = 1000;
        tiles_.update(tv, draws_); oldDraws_.clear();
        if (era && mode != 2) { if (!oldReady_) oldReady_ = old_.init(dev_.Get(), 6); if (oldReady_) { old_.setEra(era); tv.images = true; old_.update(tv, oldDraws_); } }
    } else { draws_.clear(); oldDraws_.clear(); }
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx_->Map(cb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof cb); ctx_->Unmap(cb_.Get(), 0); }

    D3D11_VIEWPORT vp{ (float)view.left, (float)view.top, vw, vh, 0, 1 };
    ctx_->RSSetViewports(1, &vp); ctx_->RSSetState(rs_.Get()); ctx_->OMSetRenderTargets(1, rtv_.GetAddressOf(), dsv_.Get()); ctx_->OMSetBlendState(blend_.Get(), nullptr, ~0u);
    ID3D11Buffer* cbs[] = { cb_.Get() }; ID3D11Buffer* tbs[] = { tb_.Get() }; ctx_->VSSetConstantBuffers(0, 1, cbs); ctx_->PSSetConstantBuffers(0, 1, cbs); ctx_->VSSetConstantBuffers(1, 1, tbs); ctx_->PSSetConstantBuffers(1, 1, tbs);
    ID3D11ShaderResourceView* sr[] = { day_.Get(), night_.Get(), live_.Get(), height_.Get(), patch_.Get(), rain_.Get() }; ctx_->VSSetShaderResources(0, 6, sr); ctx_->PSSetShaderResources(0, 6, sr);
    ctx_->VSSetSamplers(0, 1, samp_.GetAddressOf()); ctx_->PSSetSamplers(0, 1, samp_.GetAddressOf()); ctx_->VSSetSamplers(1, 1, sampC_.GetAddressOf()); ctx_->PSSetSamplers(1, 1, sampC_.GetAddressOf()); ctx_->GSSetShader(nullptr, nullptr, 0);

    ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ctx_->IASetInputLayout(nullptr); ctx_->OMSetDepthStencilState(depthOff_.Get(), 0);
    ctx_->VSSetShader(vsSky_.Get(), nullptr, 0); ctx_->PSSetShader(psSky_.Get(), nullptr, 0); ctx_->Draw(3, 0);

    UINT stride = 8, off = 0; if (!space_) { ctx_->OMSetDepthStencilState(depthOn_.Get(), 0); ctx_->IASetInputLayout(ilEarth_.Get());
    ctx_->IASetVertexBuffers(0, 1, mesh_.GetAddressOf(), &stride, &off); ctx_->IASetIndexBuffer(index_.Get(), DXGI_FORMAT_R32_UINT, 0);
    ctx_->VSSetShader(vsEarth_.Get(), nullptr, 0); ctx_->PSSetShader(psEarth_.Get(), nullptr, 0); ctx_->DrawIndexed(indexCount_, 0, 0); }
    if (!draws_.empty()) {
        ctx_->IASetInputLayout(ilTile_.Get()); ctx_->IASetIndexBuffer(tiles_.indexBuffer(), DXGI_FORMAT_R16_UINT, 0); ctx_->VSSetShader(vsTile_.Get(), nullptr, 0); ctx_->PSSetShader(psTile_.Get(), nullptr, 0); stride = sizeof(TileVertex);
        const bool cut = !oldDraws_.empty(); const LONG sx = view.left + (LONG)(vw * split); if (cut) ctx_->RSSetState(rsCut_.Get());
        for (int side = 0; side < (cut ? 2 : 1); side++) { if (cut) { D3D11_RECT sr2 = side ? D3D11_RECT{ view.left, view.top, sx, view.bottom } : D3D11_RECT{ sx, view.top, view.right, view.bottom }; ctx_->RSSetScissorRects(1, &sr2); }
        for (auto& t : side ? oldDraws_ : draws_) {
            TBData b{ { t.org.x, t.org.y, t.org.z, t.skirt }, t.uvBase, t.uvDem, { t.img ? t.fade : 0.f, t.base ? 1.f : 0.f, t.demTexel, t.dem ? 1.f : 0.f } };
            if (FAILED(ctx_->Map(tb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) continue; memcpy(m.pData, &b, sizeof b); ctx_->Unmap(tb_.Get(), 0);
            ID3D11ShaderResourceView* v[] = { t.base, t.img, t.dem }; ctx_->PSSetShaderResources(6, 3, v); ctx_->VSSetShaderResources(8, 1, &v[2]); ctx_->IASetVertexBuffers(0, 1, &t.vb, &stride, &off); ctx_->DrawIndexed(tiles_.indexCount(), 0, 0);
        } }
        ctx_->RSSetState(rs_.Get());
    }

    drawBodies(); drawModels();
    auto dynamic = [&](P<ID3D11Buffer>& b, const void* data, size_t bytes) {
        D3D11_BUFFER_DESC bd{}; if (b) b->GetDesc(&bd);
        if (bd.ByteWidth < bytes) { b.Reset(); bd = { (UINT)(bytes * 3 / 2), D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE }; if (FAILED(dev_->CreateBuffer(&bd, nullptr, &b))) return false; }
        D3D11_MAPPED_SUBRESOURCE x; if (FAILED(ctx_->Map(b.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &x))) return false;
        memcpy(x.pData, data, bytes); ctx_->Unmap(b.Get(), 0); return true;
    };
    ctx_->OMSetDepthStencilState(depthRead_.Get(), 0);
    ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST); ctx_->IASetInputLayout(ilLine_.Get()); ctx_->VSSetShader(vsBorder_.Get(), nullptr, 0); ctx_->PSSetShader(psLine_.Get(), nullptr, 0);
    stride = sizeof(GlobeLine);
    if (!space_ && alt < 14 && showBorders && borders_) { ctx_->IASetVertexBuffers(0, 1, borders_.GetAddressOf(), &stride, &off); ctx_->Draw(borderCount_, 0); }
    if (!space_ && showCables && cables_) { ctx_->IASetVertexBuffers(0, 1, cables_.GetAddressOf(), &stride, &off); ctx_->Draw(cableCount_, 0); }
    ctx_->VSSetShader(vsLine_.Get(), nullptr, 0);
    if (!lines.empty() && dynamic(lines_, lines.data(), lines.size() * sizeof(GlobeLine))) { ctx_->IASetVertexBuffers(0, 1, lines_.GetAddressOf(), &stride, &off); ctx_->Draw((UINT)lines.size(), 0); }
    if (!pts.empty() && dynamic(points_, pts.data(), pts.size() * sizeof(GlobePoint))) {
        stride = sizeof(GlobePoint); ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); ctx_->IASetInputLayout(ilPoint_.Get());
        ctx_->IASetVertexBuffers(0, 1, points_.GetAddressOf(), &stride, &off); ctx_->VSSetShader(vsPoint_.Get(), nullptr, 0); ctx_->PSSetShader(psPoint_.Get(), nullptr, 0); ctx_->DrawInstanced(4, (UINT)pts.size(), 0, 0);
    }
    if (samples_ > 1) ctx_->ResolveSubresource(target, 0, color_.Get(), 0, td.Format); else ctx_->CopyResource(target, color_.Get());
    ctx_->OMSetRenderTargets(0, nullptr, nullptr);
}
