#include "satmodel.h"
#include <algorithm>
#include <cmath>

namespace {
struct V { float x, y, z; };
V operator+(V a, V b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
V operator-(V a, V b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
V operator*(V a, float k) { return { a.x * k, a.y * k, a.z * k }; }
V cross(V a, V b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
V unit(V a) { float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); return l > 1e-9f ? a * (1 / l) : V{ 0, 0, 1 }; }
constexpr float kPi2 = 6.28318531f;

struct Mesh {
    std::vector<SatVertex> v; float rot = 0;
    void vert(V p, V n, float u, float w, int m) { v.push_back({ { p.x, p.y, p.z }, { n.x, n.y, n.z }, { u, w }, (float)m, rot }); }
    // u, w: 太陽電池の升目の数
    void quad(V a, V b, V c, V d, int m, float u = 1, float w = 1) { V n = unit(cross(b - a, c - a)); vert(a, n, 0, 0, m); vert(b, n, u, 0, m); vert(c, n, u, w, m); vert(a, n, 0, 0, m); vert(c, n, u, w, m); vert(d, n, 0, w, m); }
    void box(V c, V h, int m) {
        V p[8]; for (int i = 0; i < 8; i++) p[i] = { c.x + (i & 1 ? h.x : -h.x), c.y + (i & 2 ? h.y : -h.y), c.z + (i & 4 ? h.z : -h.z) };
        quad(p[4], p[5], p[7], p[6], m); quad(p[1], p[0], p[2], p[3], m); quad(p[5], p[1], p[3], p[7], m); quad(p[0], p[4], p[6], p[2], m); quad(p[6], p[7], p[3], p[2], m); quad(p[0], p[1], p[5], p[4], m);
    }
    // a から b へ伸びる筒。太さは ra から rb へ変わる
    void tube(V a, V b, float ra, float rb, int m, bool caps = true, int n = 20) {
        V d = unit(b - a), s = unit(cross(d, std::fabs(d.z) < 0.9f ? V{ 0, 0, 1 } : V{ 1, 0, 0 })), t = cross(d, s); float len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z)), sl = len > 0 ? (ra - rb) / len : 0;
        for (int i = 0; i < n; i++) { float q0 = kPi2 * i / n, q1 = kPi2 * (i + 1) / n; V e0 = s * std::cos(q0) + t * std::sin(q0), e1 = s * std::cos(q1) + t * std::sin(q1), n0 = unit(e0 + d * sl), n1 = unit(e1 + d * sl);
            V p0 = a + e0 * ra, p1 = a + e1 * ra, p2 = b + e1 * rb, p3 = b + e0 * rb; float u0 = (float)i / n * 8, u1 = (float)(i + 1) / n * 8, w = len * 8; vert(p0, n0, u0, 0, m); vert(p1, n1, u1, 0, m); vert(p2, n1, u1, w, m); vert(p0, n0, u0, 0, m); vert(p2, n1, u1, w, m); vert(p3, n0, u0, w, m);
            if (caps) { if (ra > 0) { vert(a, d * -1, 0, 0, m); vert(p1, d * -1, 1, 0, m); vert(p0, d * -1, 0, 1, m); } if (rb > 0) { vert(b, d, 0, 0, m); vert(p3, d, 1, 0, m); vert(p2, d, 0, 1, m); } } }
    }
    void rod(V a, V b, float r, int m = MatMetal) { tube(a, b, r, r, m, false, 6); }
    // c を底とし、d の向きに開くおわん形のアンテナ
    void dish(V c, V d, float r, float depth, int m = MatWhite) {
        d = unit(d); V s = unit(cross(d, std::fabs(d.z) < 0.9f ? V{ 0, 0, 1 } : V{ 1, 0, 0 })), t = cross(d, s); const int N = 28, R = 6; auto at = [&](int i, int k) { float q = kPi2 * i / N, u = (float)k / R; return c + (s * std::cos(q) + t * std::sin(q)) * (r * u) + d * (depth * u * u); }; auto nor = [&](int i, int k) { float q = kPi2 * i / N, u = (float)k / R; return unit(d - (s * std::cos(q) + t * std::sin(q)) * (2 * depth * u / r)); };
        for (int k = 0; k < R; k++) for (int i = 0; i < N; i++) { const int ix[6][2] = { { i, k }, { i + 1, k }, { i + 1, k + 1 }, { i, k }, { i + 1, k + 1 }, { i, k + 1 } }; for (auto& q : ix) vert(at(q[0], q[1]), nor(q[0], q[1]), 0, 0, m); }
        V f = c + d * (depth + r * 0.55f); for (int i = 0; i < 3; i++) { float q = kPi2 * i / 3; rod(c + (s * std::cos(q) + t * std::sin(q)) * (r * 0.85f) + d * (depth * 0.72f), f, r * 0.018f); } tube(f - d * (r * 0.07f), f + d * (r * 0.05f), r * 0.09f, r * 0.06f, MatMetal);
    }
    // 太陽電池。表は +Z を向き、中心 (x, y, 0)、半分の大きさ hx, hy
    void panel(float x, float y, float hx, float hy, float nx, float ny, int back = MatPanelBack) { float z = 0.006f; quad({ x - hx, y - hy, z }, { x + hx, y - hy, z }, { x + hx, y + hy, z }, { x - hx, y + hy, z }, MatCell, nx, ny); quad({ x + hx, y - hy, -z }, { x - hx, y - hy, -z }, { x - hx, y + hy, -z }, { x + hx, y + hy, -z }, back, nx, ny); quad({ x - hx, y - hy, -z }, { x + hx, y - hy, -z }, { x + hx, y - hy, z }, { x - hx, y - hy, z }, MatMetal); quad({ x - hx, y + hy, z }, { x + hx, y + hy, z }, { x + hx, y + hy, -z }, { x - hx, y + hy, -z }, MatMetal); quad({ x - hx, y - hy, -z }, { x - hx, y - hy, z }, { x - hx, y + hy, z }, { x - hx, y + hy, -z }, MatMetal); quad({ x + hx, y - hy, z }, { x + hx, y - hy, -z }, { x + hx, y + hy, -z }, { x + hx, y + hy, z }, MatMetal); }
    // Y 軸の両側へ伸びる翼。from から to までを seg 枚に分ける
    void wings(float from, float to, float hx, int seg, float nx = 6, float ny = 8, bool both = true) { rot = 1; for (float s : { 1.f, -1.f }) { if (s < 0 && !both) break; rod({ 0, s * from * 0.3f, 0 }, { 0, s * from, 0 }, 0.012f); float w = (to - from) / seg; for (int i = 0; i < seg; i++) panel(0, s * (from + w * (i + 0.5f)), hx, w * 0.5f - 0.008f, nx, ny); } rot = 0; }
};

Mesh iss() {
    Mesh m; m.box({ 0, 0, -0.09f }, { 0.035f, 0.98f, 0.03f }, MatMetal); for (int i = -9; i <= 9; i++) m.box({ 0, i * 0.103f, -0.09f }, { 0.04f, 0.012f, 0.036f }, MatWhite);      // トラス
    m.rot = 1; for (float s : { -1.f, 1.f }) for (float y : { 0.60f, 0.90f }) for (float x : { -1.f, 1.f }) { m.rod({ 0, s * y, 0 }, { x * 0.64f, s * y, 0 }, 0.007f); for (float w : { -1.f, 1.f }) m.panel(x * 0.36f, s * y + w * 0.055f, 0.28f, 0.048f, 16, 2, MatGold); } m.rot = 0;
    for (float s : { -1.f, 1.f }) { for (float y : { 0.14f, 0.21f, 0.28f }) m.box({ -0.21f, s * y, -0.13f }, { 0.17f, 0.03f, 0.004f }, MatShield); }      // 放熱板
    auto mod = [&](float a, float b, float y, float z, float r, int k = MatWhite) { m.tube({ a, y, z }, { b, y, z }, r, r, k); m.tube({ b, y, z }, { b + 0.018f, y, z }, r, r * 0.6f, MatMetal); m.tube({ a - 0.018f, y, z }, { a, y, z }, r * 0.6f, r, MatMetal); };
    mod(0.02f, 0.17f, 0, 0, 0.04f); mod(0.21f, 0.33f, 0, 0, 0.042f); mod(-0.12f, -0.02f, 0, 0, 0.04f); mod(-0.38f, -0.16f, 0, 0, 0.037f); mod(-0.62f, -0.42f, 0, 0, 0.036f); m.tube({ -0.50f, 0, 0 }, { -0.42f, 0, 0 }, 0.036f, 0.026f, MatWhite);
    m.tube({ 0.27f, 0.05f, 0 }, { 0.27f, 0.17f, 0 }, 0.04f, 0.04f, MatWhite); m.tube({ 0.27f, -0.05f, 0 }, { 0.27f, -0.25f, 0 }, 0.04f, 0.04f, MatWhite); m.box({ 0.27f, -0.32f, 0.02f }, { 0.05f, 0.06f, 0.008f }, MatWhite); m.tube({ 0.27f, -0.14f, -0.045f }, { 0.27f, -0.14f, -0.11f }, 0.035f, 0.035f, MatWhite);      // コロンバスと、きぼう
    m.tube({ -0.07f, 0, 0.04f }, { -0.07f, 0, 0.12f }, 0.035f, 0.035f, MatWhite); m.tube({ -0.07f, 0, 0.12f }, { -0.07f, 0, 0.14f }, 0.03f, 0.018f, MatDark); m.tube({ -0.52f, 0, 0.04f }, { -0.52f, 0, 0.17f }, 0.032f, 0.032f, MatWhite); m.tube({ 0.37f, 0, 0 }, { 0.47f, 0, 0 }, 0.037f, 0.018f, MatWhite);
    for (float s : { -1.f, 1.f }) { m.box({ -0.58f, s * 0.13f, 0 }, { 0.022f, 0.09f, 0.003f }, MatPanelBack); m.box({ -0.70f, s * 0.09f, 0 }, { 0.016f, 0.06f, 0.003f }, MatPanelBack); } m.tube({ -0.74f, 0, 0 }, { -0.64f, 0, 0 }, 0.024f, 0.028f, MatDark); return m;
}
Mesh starlink() { Mesh m; m.box({ 0, 0, 0 }, { 0.30f, 0.15f, 0.012f }, MatMetal); for (int i = 0; i < 3; i++) for (int j = 0; j < 2; j++) m.box({ -0.19f + i * 0.19f, -0.07f + j * 0.14f, 0.015f }, { 0.085f, 0.06f, 0.004f }, MatWhite); for (float s : { -1.f, 1.f }) m.dish({ s * 0.24f, 0, 0.02f }, { s * 0.5f, 0, 1 }, 0.05f, 0.014f); m.box({ 0, 0, -0.02f }, { 0.12f, 0.1f, 0.012f }, MatDark); m.wings(0.20f, 1.0f, 0.15f, 8, 6, 3); return m; }
Mesh nav() { Mesh m; m.box({ 0, 0, 0 }, { 0.14f, 0.13f, 0.17f }, MatGold); m.box({ 0, 0, 0.175f }, { 0.145f, 0.135f, 0.008f }, MatWhite); for (int i = 0; i < 12; i++) { float r = i < 4 ? 0.045f : 0.105f, q = kPi2 * (i < 4 ? i / 4.f : (i - 4) / 8.f); m.tube({ r * std::cos(q), r * std::sin(q), 0.18f }, { r * std::cos(q), r * std::sin(q), 0.29f }, 0.016f, 0.010f, MatGold, true, 10); } m.box({ 0.145f, 0, 0 }, { 0.006f, 0.1f, 0.12f }, MatMirror); m.wings(0.22f, 0.95f, 0.17f, 3, 8, 6); m.tube({ 0, 0, -0.17f }, { 0, 0, -0.23f }, 0.03f, 0.055f, MatDark); return m; }
Mesh earthObs() { Mesh m; m.box({ 0, 0, 0 }, { 0.26f, 0.15f, 0.15f }, MatGold); m.box({ 0.27f, 0, 0 }, { 0.012f, 0.13f, 0.13f }, MatWhite); m.tube({ 0.10f, 0, 0.12f }, { 0.10f, 0, 0.30f }, 0.085f, 0.085f, MatDark); m.tube({ 0.10f, 0, 0.30f }, { 0.10f, 0, 0.302f }, 0.07f, 0.07f, MatMirror); m.box({ -0.13f, 0.03f, 0.18f }, { 0.07f, 0.08f, 0.035f }, MatMetal); m.dish({ -0.20f, -0.10f, 0.17f }, { 0, 0, 1 }, 0.06f, 0.02f); m.box({ 0, -0.16f, 0 }, { 0.2f, 0.008f, 0.1f }, MatShield); m.wings(0.28f, 1.0f, 0.20f, 4, 8, 5, false); m.rod({ -0.26f, 0, 0 }, { -0.5f, 0, 0 }, 0.008f); m.box({ -0.51f, 0, 0 }, { 0.02f, 0.015f, 0.015f }, MatMetal); return m; }
Mesh geo() { Mesh m; m.box({ 0, 0, 0 }, { 0.11f, 0.11f, 0.17f }, MatGold); m.box({ 0, 0, 0.175f }, { 0.10f, 0.10f, 0.01f }, MatWhite); for (float s : { -1.f, 1.f }) { m.rod({ s * 0.11f, 0, -0.05f }, { s * 0.25f, 0, 0.03f }, 0.008f); m.dish({ s * 0.25f, 0, 0.03f }, { s * -0.25f, 0, 1 }, 0.14f, 0.035f); } for (int i = 0; i < 3; i++) m.tube({ -0.05f + i * 0.05f, 0.04f, 0.185f }, { -0.05f + i * 0.05f, 0.04f, 0.24f }, 0.012f, 0.024f, MatMetal, true, 12); m.box({ 0, 0.115f, 0 }, { 0.09f, 0.005f, 0.15f }, MatMirror); m.box({ 0, -0.115f, 0 }, { 0.09f, 0.005f, 0.15f }, MatMirror); m.wings(0.22f, 1.0f, 0.12f, 5, 7, 5); m.tube({ 0, 0, -0.17f }, { 0, 0, -0.22f }, 0.025f, 0.05f, MatDark); return m; }
Mesh tiangong() {
    Mesh m; m.tube({ -0.42f, 0, 0 }, { -0.08f, 0, 0 }, 0.075f, 0.075f, MatWhite); m.tube({ -0.08f, 0, 0 }, { 0.20f, 0, 0 }, 0.055f, 0.055f, MatWhite); m.tube({ 0.20f, 0, 0 }, { 0.30f, 0, 0 }, 0.062f, 0.045f, MatMetal); m.tube({ -0.62f, 0, 0 }, { -0.45f, 0, 0 }, 0.055f, 0.06f, MatWhite); m.tube({ 0.31f, 0, 0 }, { 0.47f, 0, 0 }, 0.042f, 0.042f, MatMetal);
    for (float s : { -1.f, 1.f }) { m.tube({ 0.25f, s * 0.06f, 0 }, { 0.25f, s * 0.36f, 0 }, 0.07f, 0.07f, MatWhite); m.tube({ 0.25f, s * 0.36f, 0 }, { 0.25f, s * 0.54f, 0 }, 0.045f, 0.045f, MatMetal); m.box({ 0.25f, s * 0.55f, 0 }, { 0.05f, 0.03f, 0.05f }, MatDark); for (float x : { -1.f, 1.f }) { m.panel(0.25f + x * 0.34f, s * 0.58f, 0.27f, 0.075f, 18, 4, MatGold); m.rod({ 0.25f, s * 0.58f, 0 }, { 0.25f + x * 0.62f, s * 0.58f, 0 }, 0.008f); } }
    for (float s : { -1.f, 1.f }) { m.rod({ 0.05f, 0, 0 }, { 0.05f, s * 0.12f, 0 }, 0.008f); m.panel(0.05f, s * 0.24f, 0.045f, 0.12f, 3, 8, MatGold); m.panel(-0.53f, s * 0.20f, 0.035f, 0.12f, 3, 8); } m.tube({ 0.25f, 0, 0.06f }, { 0.25f, 0, 0.23f }, 0.042f, 0.042f, MatMetal); return m;
}
Mesh hubble() { Mesh m; m.tube({ -0.55f, 0, 0 }, { -0.12f, 0, 0 }, 0.19f, 0.19f, MatMirror, true, 32); m.tube({ -0.12f, 0, 0 }, { 0.55f, 0, 0 }, 0.145f, 0.145f, MatMirror, false, 32); m.tube({ 0.50f, 0, 0 }, { 0.505f, 0, 0 }, 0.14f, 0.14f, MatDark, true, 32); for (float x : { -0.54f, -0.33f, -0.12f, 0.1f, 0.33f, 0.54f }) m.tube({ x, 0, 0 }, { x + 0.012f, 0, 0 }, x < -0.1f ? 0.195f : 0.151f, x < -0.1f ? 0.195f : 0.151f, MatMetal, false, 32); m.quad({ 0.55f, -0.12f, -0.145f }, { 0.55f, 0.12f, -0.145f }, { 0.78f, 0.10f, -0.26f }, { 0.78f, -0.10f, -0.26f }, MatMirror); for (float s : { -1.f, 1.f }) { m.rod({ 0, 0, s * 0.15f }, { 0, 0, s * 0.42f }, 0.008f); m.dish({ 0, 0, s * 0.42f }, { 0, 0, s }, 0.06f, 0.02f); } m.wings(0.24f, 0.62f, 0.17f, 2, 8, 8); return m; }
Mesh deepDish() { Mesh m; m.dish({ 0, 0, 0.10f }, { 0, 0, 1 }, 0.42f, 0.13f); m.tube({ 0, 0, -0.06f }, { 0, 0, 0.08f }, 0.22f, 0.22f, MatGold, true, 10); m.rod({ 0.2f, 0, 0 }, { 0.62f, 0, -0.08f }, 0.014f); for (int i = 0; i < 3; i++) { m.tube({ 0.62f + i * 0.11f, 0, -0.08f - i * 0.02f }, { 0.71f + i * 0.11f, 0, -0.095f - i * 0.02f }, 0.05f, 0.05f, MatDark, true, 12); } m.rod({ -0.2f, 0, 0 }, { -1.0f, 0.1f, 0.02f }, 0.008f); m.rod({ -0.1f, -0.15f, 0 }, { -0.35f, -0.62f, 0 }, 0.012f); m.box({ -0.37f, -0.66f, 0 }, { 0.07f, 0.06f, 0.05f }, MatMetal); m.rod({ 0, 0.2f, -0.03f }, { 0.35f, 0.85f, -0.12f }, 0.006f); m.rod({ 0, 0.2f, -0.03f }, { -0.35f, 0.85f, -0.12f }, 0.006f); return m; }
Mesh webb() {
    Mesh m; for (int k = 0; k < 5; k++) { float z = -0.10f - k * 0.022f, a = 1 - k * 0.02f; V p[6] = { { 0.95f * a, 0, z }, { 0.30f * a, 0.58f * a, z }, { -0.35f * a, 0.56f * a, z }, { -0.85f * a, 0, z }, { -0.35f * a, -0.56f * a, z }, { 0.30f * a, -0.58f * a, z } }; for (int i = 1; i < 5; i++) { m.vert(p[0], { 0, 0, 1 }, 0, 0, MatShield); m.vert(p[i], { 0, 0, 1 }, 1, 0, MatShield); m.vert(p[i + 1], { 0, 0, 1 }, 0, 1, MatShield); } }      // 5枚の日よけ
    auto hex = [&](float y, float h) { float r = 0.088f; V c{ -0.05f, y, 0.28f + h }; for (int i = 0; i < 6; i++) { float a = kPi2 * i / 6, b = kPi2 * (i + 1) / 6; auto e = [&](float q) { return V{ c.x + 0.25f * (y * y + h * h), c.y + r * std::cos(q), c.z + r * std::sin(q) }; }; m.vert({ c.x + 0.25f * (y * y + h * h), c.y, c.z }, { 1, 0, 0 }, 0.5f, 0.5f, MatGold + 10); m.vert(e(a), { 1, 0, 0 }, 0, 0, MatGold + 10); m.vert(e(b), { 1, 0, 0 }, 1, 0, MatGold + 10); } };
    for (int q = -2; q <= 2; q++) for (int r = -2; r <= 2; r++) { int s = -q - r; if (std::max({ std::abs(q), std::abs(r), std::abs(s) }) > 2 || (!q && !r)) continue; hex(q * 0.14f, (r + q * 0.5f) * 0.162f); }      // 18枚の主鏡
    for (float y : { -0.25f, 0.25f }) m.rod({ -0.02f, y, 0.10f }, { 0.55f, 0, 0.28f }, 0.007f, MatDark); m.rod({ -0.02f, 0, 0.60f }, { 0.55f, 0, 0.28f }, 0.007f, MatDark); m.tube({ 0.55f, 0, 0.28f }, { 0.535f, 0, 0.28f }, 0.04f, 0.04f, MatGold, true, 18); m.box({ -0.16f, 0, 0.24f }, { 0.07f, 0.16f, 0.16f }, MatDark); m.tube({ 0, 0, -0.20f }, { 0, 0, -0.02f }, 0.05f, 0.05f, MatMetal); m.box({ 0, 0, -0.27f }, { 0.14f, 0.14f, 0.06f }, MatMetal); m.panel(-0.35f, 0, 0.2f, 0.12f, 10, 6); return m;
}
Mesh rocket() { Mesh m; m.tube({ -0.55f, 0, 0 }, { 0.60f, 0, 0 }, 0.19f, 0.19f, MatWhite, true, 28); m.tube({ 0.60f, 0, 0 }, { 0.72f, 0, 0 }, 0.19f, 0.12f, MatDark, true, 28); m.tube({ -0.55f, 0, 0 }, { -0.62f, 0, 0 }, 0.19f, 0.08f, MatMetal, false, 28); m.tube({ -0.62f, 0, 0 }, { -0.95f, 0, 0 }, 0.05f, 0.17f, MatDark, false, 24); for (float x : { -0.3f, 0.1f, 0.45f }) m.tube({ x, 0, 0 }, { x + 0.02f, 0, 0 }, 0.196f, 0.196f, MatMetal, false, 28); return m; }
Mesh capsule() { Mesh m; m.tube({ 0.10f, 0, 0 }, { 0.44f, 0, 0 }, 0.24f, 0.13f, MatWhite, true, 28); m.tube({ 0.44f, 0, 0 }, { 0.56f, 0, 0 }, 0.13f, 0.08f, MatMetal, true, 20); m.tube({ -0.40f, 0, 0 }, { 0.10f, 0, 0 }, 0.23f, 0.24f, MatWhite, true, 28); m.tube({ -0.40f, 0, 0 }, { -0.50f, 0, 0 }, 0.07f, 0.13f, MatDark, false, 20); m.tube({ 0.06f, 0, 0 }, { 0.10f, 0, 0 }, 0.245f, 0.245f, MatDark, false, 28); m.wings(0.30f, 0.98f, 0.14f, 3, 6, 6); return m; }
Mesh probe() { Mesh m; m.box({ 0, 0, 0 }, { 0.15f, 0.14f, 0.15f }, MatGold); m.dish({ 0, 0, 0.16f }, { 0, 0, 1 }, 0.19f, 0.05f); m.box({ 0.16f, 0, 0 }, { 0.01f, 0.10f, 0.10f }, MatMirror); m.box({ -0.13f, 0.05f, -0.18f }, { 0.05f, 0.05f, 0.04f }, MatDark); m.tube({ 0, 0, -0.15f }, { 0, 0, -0.22f }, 0.03f, 0.06f, MatDark); m.rod({ -0.15f, 0, 0 }, { -0.62f, 0, -0.05f }, 0.007f); m.wings(0.24f, 1.0f, 0.17f, 3, 7, 7); return m; }
Mesh generic() { Mesh m; m.box({ 0, 0, 0 }, { 0.16f, 0.15f, 0.19f }, MatGold); m.box({ 0, 0, 0.195f }, { 0.13f, 0.12f, 0.01f }, MatWhite); m.dish({ 0.04f, 0, 0.21f }, { 0, 0, 1 }, 0.085f, 0.025f); m.box({ 0.165f, 0, 0 }, { 0.006f, 0.12f, 0.14f }, MatMirror); for (float s : { -1.f, 1.f }) m.rod({ -0.1f, s * 0.1f, 0.19f }, { -0.16f, s * 0.14f, 0.40f }, 0.006f); m.wings(0.25f, 0.92f, 0.17f, 2, 7, 8); return m; }
Mesh oneweb() { Mesh m; m.box({ 0, 0, 0 }, { 0.15f, 0.17f, 0.20f }, MatMetal); m.box({ 0, 0, 0.21f }, { 0.17f, 0.19f, 0.012f }, MatWhite); for (float s : { -1.f, 1.f }) m.dish({ s * 0.17f, 0, 0.16f }, { s * 0.5f, 0, 1 }, 0.07f, 0.02f); m.box({ 0.155f, 0, 0 }, { 0.006f, 0.13f, 0.15f }, MatMirror); m.wings(0.30f, 0.95f, 0.16f, 2, 6, 7); return m; }
}

std::vector<SatVertex> buildSatModel(int id) {
    Mesh m; switch (id) { case ModelIss: m = iss(); break; case ModelStarlink: m = starlink(); break; case ModelNav: m = nav(); break; case ModelEarthObs: m = earthObs(); break; case ModelGeo: m = geo(); break; case ModelTiangong: m = tiangong(); break; case ModelHubble: m = hubble(); break; case ModelDeepDish: m = deepDish(); break; case ModelWebb: m = webb(); break; case ModelRocket: m = rocket(); break; case ModelCapsule: m = capsule(); break; case ModelProbe: m = probe(); break; case ModelOneWeb: m = oneweb(); break; default: m = generic(); }
    return std::move(m.v);
}
int satModelFor(const std::wstring& name, int kind) {
    auto has = [&](const wchar_t* s) { return name.find(s) != std::wstring::npos; };
    if (has(L"R/B") || has(L" DEB")) return ModelRocket; if (has(L"STARLINK")) return ModelStarlink; if (has(L"ONEWEB")) return ModelOneWeb;
    if (has(L"ISS (") || has(L"ISS(")) return ModelIss; if (has(L"CSS (") || has(L"TIANHE") || has(L"WENTIAN") || has(L"MENGTIAN")) return ModelTiangong; if (has(L"HST") || has(L"HUBBLE")) return ModelHubble;
    if (has(L"SOYUZ") || has(L"PROGRESS") || has(L"DRAGON") || has(L"SHENZHOU") || has(L"TIANZHOU") || has(L"CYGNUS") || has(L"STARLINER") || has(L"HTV")) return ModelCapsule;
    switch (kind) { case 1: return ModelCapsule; case 2: return ModelStarlink; case 3: return ModelNav; case 4: return ModelEarthObs; case 5: return ModelGeo; case 6: return ModelOneWeb; } return ModelGeneric;
}
int probeModelFor(int id) { switch (id) { case -170: return ModelWebb; case -31: case -32: case -98: return ModelDeepDish; } return ModelProbe; }
