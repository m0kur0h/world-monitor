#include "solar.h"

namespace solar {
// 自転軸は IAU の報告値
const Body kBody[BodyCount] = {
    { 10, L"太陽", 695700, 0xFFD27A, 286.13, 63.87, 84.176, 14.1844 },
    { 199, L"水星", 2439.7, 0xB5A79A, 281.0103, 61.4155, 329.5988, 6.1385108 },
    { 299, L"金星", 6051.8, 0xE8CFA0, 272.76, 67.16, 160.20, -1.4813688 },
    { 399, L"地球", 6371.0, 0x5AA9FF, 0, 90, 190.147, 360.9856235 },
    { 499, L"火星", 3389.5, 0xE0764A, 317.68143, 52.88650, 176.630, 350.89198226 },
    { 599, L"木星", 69911, 0xD9B38C, 268.056595, 64.495303, 284.95, 870.5360 },
    { 699, L"土星", 58232, 0xE6D3A3, 40.589, 83.537, 38.90, 810.7939024 },
    { 799, L"天王星", 25362, 0x9FE3E8, 257.311, -15.175, 203.81, -501.1600928 },
    { 899, L"海王星", 24622, 0x5B7FFF, 299.36, 43.46, 249.978, 541.1397757 },
    { 999, L"冥王星", 1188.3, 0xCDB79E, 132.993, -6.163, 302.695, 56.3625225 },
    { 301, L"月", 1737.4, 0xC8C8C8, 269.9949, 66.5392, 38.3213, 13.17635815 },
};
// 低い軌道を回るものほど細かい間隔が必要
const std::vector<Probe> kProbes = {
    { -170, 399, L"James Webb (JWST)", "6h", 10 }, { -680, 399, L"Euclid", "6h", 10 }, { -21, 399, L"SOHO", "6h", 10 }, { -78, 399, L"DSCOVR", "6h", 10 }, { -92, 399, L"ACE", "6h", 10 }, { -8, 399, L"Wind", "6h", 10 }, { -43, 399, L"IMAP", "6h", 10 },
    { -95, 399, L"TESS", "30m", 4 }, { -151, 399, L"Chandra", "15m", 4 },
    { -85, 301, L"Lunar Reconnaissance Orbiter", "5m", 2 }, { -155, 301, L"Danuri", "5m", 2 }, { -152, 301, L"Chandrayaan-2", "5m", 2 },
    { -74, 499, L"Mars Reconnaissance Orbiter", "5m", 2 }, { -143, 499, L"ExoMars TGO", "5m", 2 }, { -41, 499, L"Mars Express", "5m", 2 },
    { -61, 599, L"Juno", "30m", 4 },
    { -96, 10, L"Parker Solar Probe", "3h", 8 }, { -144, 10, L"Solar Orbiter", "12h", 10 }, { -121, 10, L"BepiColombo", "1h", 4 }, { -28, 10, L"JUICE", "12h", 10 }, { -159, 10, L"Europa Clipper", "12h", 10 },
    { -91, 10, L"Hera", "12h", 10 }, { -255, 10, L"Psyche", "12h", 10 }, { -49, 10, L"Lucy", "12h", 10 }, { -64, 10, L"OSIRIS-APEX", "12h", 10 }, { -37, 10, L"Hayabusa2", "12h", 10 },
    { -98, 10, L"New Horizons", "1d", 30 }, { -31, 10, L"Voyager 1", "1d", 30 }, { -32, 10, L"Voyager 2", "1d", 30 },
};
const std::vector<MoonDef> kMoons = {
    { 501, 599, L"イオ", 1821.6, 0xE8D36A, "1h", 8 }, { 502, 599, L"エウロパ", 1560.8, 0xD9CDB8, "1h", 8 }, { 503, 599, L"ガニメデ", 2634.1, 0xA89A88, "2h", 10 }, { 504, 599, L"カリスト", 2410.3, 0x7C7068, "3h", 12 },
    { 601, 699, L"ミマス", 198.2, 0xC9C9C9, "30m", 5 }, { 602, 699, L"エンケラドゥス", 252.1, 0xF2F6FA, "1h", 6 }, { 603, 699, L"テティス", 531.1, 0xD8D6D0, "1h", 8 }, { 604, 699, L"ディオネ", 561.4, 0xC6C4C0, "1h", 8 }, { 605, 699, L"レア", 763.8, 0xBDB8B0, "2h", 10 }, { 606, 699, L"タイタン", 2574.7, 0xE0A64A, "3h", 12 }, { 608, 699, L"イアペトゥス", 734.5, 0x9C8C78, "12h", 20 },
    { 401, 499, L"フォボス", 11.27, 0x8C7B6C, "10m", 3 }, { 402, 499, L"ダイモス", 6.2, 0xA08F7C, "30m", 5 }, { 703, 799, L"チタニア", 788.9, 0xB8ADA6, "3h", 12 }, { 704, 799, L"オベロン", 761.4, 0xA89C96, "3h", 12 }, { 801, 899, L"トリトン", 1353.4, 0xD8C4BC, "3h", 12 }, { 901, 999, L"カロン", 606, 0xA09C98, "3h", 12 },
};
// 国際流星機構(IMO)の一覧による、毎年決まった時期に見られる流星群。極大は年により1日ほど前後する
const std::vector<Meteor> kMeteors = {
    { L"しぶんぎ座流星群", 12, 28, 1, 4, 1, 12, 80, 230, 49, 41 }, { L"4月こと座流星群", 4, 14, 4, 22, 4, 30, 18, 271, 34, 49 }, { L"みずがめ座η流星群", 4, 19, 5, 6, 5, 28, 50, 338, -1, 66 },
    { L"みずがめ座δ南流星群", 7, 12, 7, 31, 8, 23, 25, 340, -16, 41 }, { L"やぎ座α流星群", 7, 3, 7, 31, 8, 15, 5, 307, -10, 23 }, { L"ペルセウス座流星群", 7, 17, 8, 13, 8, 24, 100, 48, 58, 59 },
    { L"10月りゅう座流星群", 10, 6, 10, 8, 10, 10, 5, 262, 54, 21 }, { L"オリオン座流星群", 10, 2, 10, 21, 11, 7, 20, 95, 16, 66 }, { L"おうし座南流星群", 9, 20, 11, 5, 11, 20, 7, 52, 15, 27 }, { L"おうし座北流星群", 10, 20, 11, 12, 12, 10, 5, 58, 22, 29 },
    { L"しし座流星群", 11, 6, 11, 17, 11, 30, 10, 152, 22, 71 }, { L"ふたご座流星群", 12, 4, 12, 14, 12, 20, 150, 112, 33, 35 }, { L"こぐま座流星群", 12, 17, 12, 22, 12, 26, 10, 217, 76, 33 },
};
// JPL "Approximate Positions of the Planets" (1800-2050年)。a, e, 傾斜, 平均黄経, 近日点黄経, 昇交点黄経 と、それぞれの100年あたりの変化
static const double kEl[9][12] = {
    { 0.38709927, 0.20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593, 0.00000037, 0.00001906, -0.00594749, 149472.67411175, 0.16047689, -0.12534081 },
    { 0.72333566, 0.00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255, 0.00000390, -0.00004107, -0.00078890, 58517.81538729, 0.00268329, -0.27769418 },
    { 1.00000261, 0.01671123, -0.00001531, 100.46457166, 102.93768193, 0, 0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364, 0 },
    { 1.52371034, 0.09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891, 0.00001847, 0.00007882, -0.00813131, 19140.30268499, 0.44441088, -0.29257343 },
    { 5.20288700, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909, -0.00011607, -0.00013253, -0.00183714, 3034.74612775, 0.21252668, 0.20469106 },
    { 9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448, -0.00125060, -0.00050991, 0.00193609, 1222.49362201, -0.41897216, -0.28867794 },
    { 19.18916464, 0.04725744, 0.77263783, 313.23810451, 170.95427630, 74.01692503, -0.00196176, -0.00004397, -0.00242939, 428.48202785, 0.40805281, 0.04240589 },
    { 30.06992276, 0.00859048, 1.77004347, -55.12002969, 44.96476227, 131.78422574, 0.00026291, 0.00005105, 0.00035372, 218.45945325, -0.32241464, -0.00508664 },
    { 39.48211675, 0.24882730, 17.14001206, 238.92903833, 224.06891629, 110.30393684, -0.00031596, 0.00005170, 0.00004818, 145.20780515, -0.04062942, -0.01183482 },
};
static double days(double t) { return t / 86400 + 2440587.5 - 2451545.0; }
static Vec3d rotZ(const Vec3d& p, double a) { double c = cos(a), s = sin(a); return { c * p.x - s * p.y, s * p.x + c * p.y, p.z }; }
constexpr double kEps = 23.4392911 * kDeg;
static double precession(double t) { return 1.396971 * days(t) / 36525 * kDeg; }      // 春分点の移動(黄経)

static Vec3d kepler(int i, double t) {
    const double* k = kEl[i]; double T = days(t) / 36525, a = (k[0] + k[6] * T) * kAu, e = k[1] + k[7] * T, I = (k[2] + k[8] * T) * kDeg, L = k[3] + k[9] * T, w = k[4] + k[10] * T, N = k[5] + k[11] * T;
    double M = std::remainder(L - w, 360.0) * kDeg, E = M + e * sin(M); for (int n = 0; n < 12; n++) E -= (E - e * sin(E) - M) / (1 - e * cos(E));
    double x = a * (cos(E) - e), y = a * std::sqrt(1 - e * e) * sin(E), o = (w - N) * kDeg, u = x * cos(o) - y * sin(o), v = x * sin(o) + y * cos(o); N *= kDeg;
    return { cos(N) * u - sin(N) * cos(I) * v, sin(N) * u + cos(N) * cos(I) * v, sin(I) * v };
}
static Vec3d moonApprox(double t) {     // 誤差およそ0.3度
    double T = days(t) / 36525; auto s = [&](double a, double b) { return sin((a + b * T) * kDeg); }; auto c = [&](double a, double b) { return cos((a + b * T) * kDeg); };
    double lo = 218.32 + 481267.881 * T + 6.29 * s(135.0, 477198.87) - 1.27 * s(259.3, -413335.36) + 0.66 * s(235.7, 890534.22) + 0.21 * s(269.9, 954397.74) - 0.19 * s(357.5, 35999.05) - 0.11 * s(186.5, 966404.03);
    double la = 5.13 * s(93.3, 483202.02) + 0.28 * s(228.2, 960400.89) - 0.28 * s(318.3, 6003.15) - 0.17 * s(217.6, -407332.21), px = 0.9508 + 0.0518 * c(135.0, 477198.87) + 0.0095 * c(259.3, -413335.36) + 0.0078 * c(235.7, 890534.22) + 0.0028 * c(269.9, 954397.74);
    double r = 6378.14 / sin(px * kDeg), l = lo * kDeg - precession(t), b = la * kDeg; return { r * cos(b) * cos(l), r * cos(b) * sin(l), r * sin(b) };
}

bool Track::at(double t, Vec3d& p, Vec3d& vel) const {
    if (v.size() < 2 || step <= 0) return false; double q = (t - t0) / step; if (!(q >= 0 && q <= (double)(v.size() - 1))) return false;
    size_t i = std::min((size_t)q, v.size() - 2); double u = q - (double)i, u2 = u * u, u3 = u2 * u, o[6]; auto &a = v[i], &b = v[i + 1];
    for (int k = 0; k < 3; k++) {
        o[k] = (2 * u3 - 3 * u2 + 1) * a[k] + (u3 - 2 * u2 + u) * step * a[k + 3] + (3 * u2 - 2 * u3) * b[k] + (u3 - u2) * step * b[k + 3];
        o[k + 3] = (6 * u2 - 6 * u) * (a[k] - b[k]) / step + (3 * u2 - 4 * u + 1) * a[k + 3] + (3 * u2 - 2 * u) * b[k + 3];
    }
    p = { o[0], o[1], o[2] }; vel = { o[3], o[4], o[5] }; return true;
}
bool parseHorizons(const std::string& s, Track& out) {
    size_t a = s.find("$$SOE"), e = s.find("$$EOE"); if (a == std::string::npos || e == std::string::npos || e < a) return false;
    out = {}; double last = 0;
    for (a = s.find('\n', a); a != std::string::npos && a + 1 < e;) {
        size_t b = s.find('\n', a + 1); std::string l = s.substr(a + 1, (b == std::string::npos ? e : std::min(b, e)) - a - 1); a = b; if (trim(l).empty()) continue;
        double jd = atof(l.c_str()); std::array<double, 6> r; size_t c = l.find(','); if (c != std::string::npos) c = l.find(',', c + 1);
        for (auto& x : r) { if (c == std::string::npos) return false; char* end; const char* from = l.c_str() + c + 1; x = strtod(from, &end); if (end == from || !std::isfinite(x)) return false; c = l.find(',', c + 1); }
        double t = (jd - 2440587.5) * 86400 - 69.184;      // 力学時 → 世界時
        if (out.v.empty()) out.t0 = t; else if (out.v.size() == 1) out.step = t - last; else if (fabs(t - last - out.step) > 1) return false;
        last = t; out.v.push_back(r);
    }
    if (out.v.size() < 2 || out.step <= 0) return false; out.step = (last - out.t0) / (double)(out.v.size() - 1); return true;
}
std::string horizonsUrl(int id, int center, const char* step, int nd, double now) {
    auto q = [](std::string v) { return "%27" + v + "%27"; }; auto when = [](double t) { std::string s = U8(clockText(t, false, true)).substr(0, 16); for (char& c : s) if (c == '/') c = '-'; size_t p = s.find(' '); return p == std::string::npos ? s : s.replace(p, 1, "%20"); };
    return "https://ssd.jpl.nasa.gov/api/horizons.api?format=text&OBJ_DATA=%27NO%27&EPHEM_TYPE=%27VECTORS%27&VEC_TABLE=%272%27&OUT_UNITS=%27KM-S%27&CSV_FORMAT=%27YES%27&REF_PLANE=%27ECLIPTIC%27&COMMAND=" + q(std::to_string(id)) + "&CENTER=" + q("500@" + std::to_string(center)) + "&START_TIME=" + q(when(now - 3600)) + "&STOP_TIME=" + q(when(now + nd * 86400.0)) + "&STEP_SIZE=" + q(step);
}
int bodyIndex(int id) { for (int i = 0; i < BodyCount; i++) if (kBody[i].id == id) return i; return -1; }
const Probe* findProbe(int id) { for (auto& p : kProbes) if (p.id == id) return &p; return nullptr; }
double gm(int id) { switch (id) { case 10: return 1.32712440018e11; case 399: return 398600.4418; case 301: return 4902.800; case 499: return 42828.37; case 599: return 1.26686534e8; case 699: return 3.7931208e7; case 799: return 5.793951e6; case 899: return 6.835100e6; case 999: return 975.5; } return 0; }

void bodyAt(const Ephem& e, int i, double t, Vec3d& p, Vec3d& v) {
    if (i == Sun) { p = v = {}; return; } auto f = e.find(kBody[i].id); bool ok = f != e.end() && f->second->at(t, p, v);
    if (!ok) { auto g = [&](double x) { return i == Moon ? moonApprox(x) : kepler(i - 1, x); }; p = g(t); v = (g(t + 60) - g(t - 60)) * (1 / 120.0); }
    if (i == Moon) { Vec3d q, w; bodyAt(e, Earth, t, q, w); p = p + q; v = v + w; }
}
bool posOf(const Ephem& e, int id, double t, Vec3d& p, Vec3d& v) {
    if (int b = bodyIndex(id); b >= 0) { bodyAt(e, b, t, p, v); return true; }
    auto* q = findProbe(id); int c = q ? q->center : 0; if (!q) for (auto& m : kMoons) if (m.id == id) c = m.center;
    auto f = e.find(id); if (!c || f == e.end() || !f->second->at(t, p, v)) return false;
    Vec3d a, b; bodyAt(e, bodyIndex(c), t, a, b); p = p + a; v = v + b; return true;
}
Vec3d toGlobe(const Vec3d& g, double t) {
    Vec3d p = rotZ(g, precession(t)), q{ p.x, p.y * cos(kEps) - p.z * sin(kEps), p.y * sin(kEps) + p.z * cos(kEps) }; q = rotZ(q, -gmst(t)) * (1 / 6378.137); return { q.x, q.z, -q.y };
}
void axes(int i, double t, Vec3d& x, Vec3d& y, Vec3d& pole) {
    auto& b = kBody[i]; double d = days(t), ra = b.ra, de = b.dec, w = b.w + std::fmod(b.rate * d, 360.0);
    if (i == Moon) { double E = (125.045 - 0.0529921 * d) * kDeg; ra -= 3.8787 * sin(E); de += 1.5419 * cos(E); w += 3.5610 * sin(E); }
    ra *= kDeg; de *= kDeg; w *= kDeg; Vec3d P{ cos(de) * cos(ra), cos(de) * sin(ra), sin(de) }, N{ -sin(ra), cos(ra), 0 }, M = cross(P, N); x = N * cos(w) + M * sin(w); y = cross(P, x); pole = P;
    for (Vec3d* q : { &x, &y, &pole }) *q = { q->x, q->y * cos(kEps) + q->z * sin(kEps), -q->y * sin(kEps) + q->z * cos(kEps) };
}
// 軌道面の座標(近日点の向き=x)を黄道座標へ
static Vec3d fromPlane(const SmallBody& b, double x, double y) { double o = b.w * kDeg, N = b.om * kDeg, I = b.i * kDeg, u = x * cos(o) - y * sin(o), v = x * sin(o) + y * cos(o); return { cos(N) * u - sin(N) * cos(I) * v, sin(N) * u + cos(N) * cos(I) * v, sin(I) * v }; }
static void stumpff(double z, double& C, double& S) {
    if (z > 1e-3) { double r = std::sqrt(z); C = (1 - cos(r)) / z; S = (r - sin(r)) / (r * z); } else if (z < -1e-3) { double r = std::sqrt(-z); C = (cosh(r) - 1) / -z; S = (sinh(r) - r) / (r * -z); } else { C = 0.5 - z / 24 + z * z / 720; S = 1 / 6.0 - z / 120 + z * z / 5040; }
}
// 楕円・放物線・双曲線をまとめて解く(普遍変数)。近日点を出発点にすると、離心率が1に近い彗星でも安定する
void SmallBody::at(double t, Vec3d& p, Vec3d& v) const {
    const double mu = gm(10), sm = std::sqrt(mu), Q = q * kAu, al = (1 - e) / Q, v0 = std::sqrt(mu * (1 + e) / Q); double dt = t - tp; if (al > 0) dt = std::remainder(dt, 2 * kPi / (sm * std::pow(al, 1.5))); double T = fabs(dt), C, S;
    auto f = [&](double x) { double z = al * x * x; stumpff(z, C, S); return x * x * x * S + Q * x * (1 - z * S) - sm * T; };
    double lo = 0, hi = std::sqrt(Q); while (f(hi) < 0 && hi < 1e9) { lo = hi; hi *= 2; } double x = (lo + hi) / 2;
    for (int n = 0; n < 80; n++) { double y = f(x), z = al * x * x, R = x * x * C + Q * (1 - z * C), m; if (y > 0) hi = x; else lo = x; m = x - y / std::max(R, 1.0); if (!(m > lo && m < hi)) m = (lo + hi) / 2; bool done = fabs(m - x) < 1e-10 * (1 + x); x = m; if (done) break; }
    double z = al * x * x; stumpff(z, C, S); double X = Q - x * x * C, Y = (T - x * x * x / sm * S) * v0, R = std::hypot(X, Y), s = dt < 0 ? -1 : 1;
    p = fromPlane(*this, X, s * Y); v = fromPlane(*this, s * sm / R * x * (z * S - 1), (1 - x * x / R * C) * v0);
}
std::vector<Vec3d> SmallBody::path(int n, double maxAu) const {
    std::vector<Vec3d> o; double P = q * (1 + e), c = e > 1e-6 ? (P / maxAu - 1) / e : -1, lim = c <= -1 ? kPi : c >= 1 ? 0 : acos(c); if (lim <= 0) return o;
    for (int k = 0; k <= n; k++) { double a = lim * (2.0 * k / n - 1), r = P / (1 + e * cos(a)); if (r > 0 && r < maxAu * 1.01) o.push_back(fromPlane(*this, r * kAu * cos(a), r * kAu * sin(a))); } return o;
}
double SmallBody::brightness(double sunKm, double earthKm) const { return mag + 5 * std::log10(std::max(1e-6, earthKm / kAu)) + slope * std::log10(std::max(1e-6, sunKm / kAu)); }

static double dateOf(int y, int m, int d) { char b[40]; sprintf_s(b, "%04d-%02d-%02dT00:00:00Z", y, m, d); return parseTime(b); }
// 地点から見た天体と太陽の高度[度]
static double altitudeOf(double la, double lo, double ra, double dec, double t) { double h = gmst(t) + (lo - ra) * kDeg; la *= kDeg; dec *= kDeg; return asin(std::clamp(sin(la) * sin(dec) + cos(la) * cos(dec) * cos(h), -1.0, 1.0)) / kDeg; }
static double sunAlt(double la, double lo, double t) { double a, b; subSolar(t, a, b); return asin(std::clamp(sin(la * kDeg) * sin(a * kDeg) + cos(la * kDeg) * cos(a * kDeg) * cos((lo - b) * kDeg), -1.0, 1.0)) / kDeg; }
MeteorNight meteorNight(const Meteor& m, double la, double lo, double now) {
    MeteorNight r; int y = _wtoi(clockText(now, false, true).substr(0, 4).c_str()); r.peak = dateOf(y, m.mp, m.dp); if (r.peak + 2 * 86400 < now) r.peak = dateOf(y + 1, m.mp, m.dp);
    for (int k = -1; k <= 0; k++) { double a = dateOf(y + k, m.m0, m.d0), b = dateOf(y + k, m.m1, m.d1); if (b < a) b = dateOf(y + k + 1, m.m1, m.d1); r.active |= now >= a && now < b + 86400; }
    double noon = r.peak - 43200 - lo * 240; for (double t = noon; t < noon + 86400; t += 600) if (sunAlt(la, lo, t) < -12) { double h = altitudeOf(la, lo, m.ra, m.dec, t); if (h > r.alt) { r.alt = (float)h; r.best = t; } }
    Ephem none; Vec3d e, n, v; double q = r.best ? r.best : r.peak; bodyAt(none, Earth, q, e, v); bodyAt(none, Moon, q, n, v); Vec3d g = n - e, s = e * -1; r.moon = (float)((1 - dot(g, s) / (len(g) * len(s))) / 2); return r;
}
bool sunTimes(double la, double lo, double t, double& rise, double& set) {
    double noon = std::floor((t + lo * 240) / 86400) * 86400 - lo * 240 + 43200; auto edge = [&](double a, double b) { bool up = sunAlt(la, lo, a) > -0.833; if (up == (sunAlt(la, lo, b) > -0.833)) return 0.0; for (int i = 0; i < 30; i++) { double m = (a + b) / 2; if ((sunAlt(la, lo, m) > -0.833) == up) a = m; else b = m; } return (a + b) / 2; };
    rise = edge(noon - 43200, noon); set = edge(noon, noon + 43200); return rise && set;
}

std::vector<Vec3d> orbitPath(const Vec3d& r, const Vec3d& v, double mu, int n) {
    std::vector<Vec3d> o; double R = len(r), a = 1 / (2 / R - dot(v, v) / mu); Vec3d h = cross(r, v), ev = cross(v, h) * (1 / mu) - r * (1 / R); double e = len(ev), H = len(h);
    if (!(mu > 0) || !(a > 0) || !(e < 0.995) || !(H > 0)) return o; Vec3d P = e > 1e-8 ? ev * (1 / e) : r * (1 / R), Q = cross(h * (1 / H), P); double b = a * std::sqrt(1 - e * e), E0 = atan2(dot(r, Q) / b, dot(r, P) / a + e);
    for (int k = 0; k <= n; k++) { double E = E0 + 2 * kPi * k / n; o.push_back(P * (a * (cos(E) - e)) + Q * (b * sin(E))); } return o;
}
}
