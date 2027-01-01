#include "tiles.h"
#include "net.h"
#include <map>
#include <set>
#include <thread>
using namespace DirectX;

namespace {
constexpr int kGrid = 32, kMaxZ = 18, kBaseZ = 14, kDemMax = 14, kRoot = 2, kSynth = 16;      // kSynth: 航空写真がない地域で、10m画像を拡大して作る最大ズーム
struct Provider { const char* iso; const char* key; const char* url; int maxZ; const wchar_t* credit; float la0, lo0, la1, lo1; };
// ズーム14以上で使う、各国の公的機関が公開している航空写真。{b} は EPSG:3857 の範囲
const Provider kProv[] = {
    { "", "eox", "https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless-2024_3857/default/g/{z}/{y}/{x}.jpg", kBaseZ, L"Sentinel-2 cloudless 2024 © EOX", -90, -180, 90, 180 },
    { "JP", "gsi", "https://cyberjapandata.gsi.go.jp/xyz/seamlessphoto/{z}/{x}/{y}.jpg", 18, L"国土地理院", 20, 122, 46, 154 },
    { "US", "usgs", "https://basemap.nationalmap.gov/arcgis/rest/services/USGSImageryOnly/MapServer/tile/{z}/{y}/{x}", 16, L"USGS", 17, -180, 72, -64 },
    { "FR", "ign", "https://data.geopf.fr/wmts?SERVICE=WMTS&REQUEST=GetTile&VERSION=1.0.0&LAYER=ORTHOIMAGERY.ORTHOPHOTOS&STYLE=normal&TILEMATRIXSET=PM&FORMAT=image/jpeg&TILEMATRIX={z}&TILEROW={y}&TILECOL={x}", 18, L"IGN France", -90, -180, 90, 180 },
    { "ES", "pnoa", "https://www.ign.es/wmts/pnoa-ma?SERVICE=WMTS&REQUEST=GetTile&VERSION=1.0.0&LAYER=OI.OrthoimageCoverage&STYLE=default&TILEMATRIXSET=GoogleMapsCompatible&FORMAT=image/jpeg&TILEMATRIX={z}&TILEROW={y}&TILECOL={x}", 18, L"IGN España", 27, -19, 44, 5 },
    { "NL", "pdok", "https://service.pdok.nl/hwh/luchtfotorgb/wmts/v1_0/Actueel_orthoHR/EPSG:3857/{z}/{x}/{y}.jpeg", 18, L"PDOK", 50.7f, 3.2f, 53.7f, 7.3f },
    { "CH", "swiss", "https://wmts.geo.admin.ch/1.0.0/ch.swisstopo.swissimage/default/current/3857/{z}/{x}/{y}.jpeg", 18, L"swisstopo", 45.7f, 5.8f, 47.9f, 10.6f },
    { "AT", "bmat", "https://mapsneu.wien.gv.at/basemap/bmaporthofoto30cm/normal/google3857/{z}/{y}/{x}.jpeg", 18, L"basemap.at", 46.3f, 9.4f, 49.1f, 17.2f },
    { "HK", "hk", "https://mapapi.geodata.gov.hk/gs/api/v1.0.0/xyz/imagery/WGS84/{z}/{x}/{y}.png", 18, L"香港 地政總署", 22.1f, 113.8f, 22.6f, 114.5f },
    { "TW", "nlsc", "https://wmts.nlsc.gov.tw/wmts/PHOTO2/default/GoogleMapsCompatible/{z}/{y}/{x}", 18, L"內政部國土測繪中心", 21.8f, 118, 26.5f, 122.2f },
    { "CZ", "cuzk", "https://ags.cuzk.cz/arcgis1/rest/services/ORTOFOTO_WM/MapServer/tile/{z}/{y}/{x}", 18, L"ČÚZK", 48.5f, 12, 51.1f, 18.9f },
    { "PL", "gugik", "https://mapy.geoportal.gov.pl/wss/service/PZGIK/ORTO/WMS/StandardResolution?SERVICE=WMS&REQUEST=GetMap&VERSION=1.1.1&LAYERS=Raster&STYLES=&SRS=EPSG:3857&BBOX={b}&WIDTH=256&HEIGHT=256&FORMAT=image/jpeg", 18, L"GUGiK", 49, 14, 54.9f, 24.2f },
    { "EE", "maa", "https://tiles.maaamet.ee/tm/wmts/1.0.0/foto/default/GMC/{z}/{y}/{x}.jpg", 18, L"Maa-amet", 57.5f, 21.7f, 59.8f, 28.3f },
    { "BE", "vl", "https://geo.api.vlaanderen.be/OMWRGBMRVL/wmts?SERVICE=WMTS&REQUEST=GetTile&VERSION=1.0.0&LAYER=omwrgbmrvl&STYLE=&TILEMATRIXSET=GoogleMapsVL&FORMAT=image/png&TILEMATRIX={z}&TILEROW={y}&TILECOL={x}", 18, L"Digitaal Vlaanderen", 50.67f, 2.5f, 51.51f, 5.95f },
    { "DE", "nrw", "https://www.wms.nrw.de/geobasis/wms_nw_dop?SERVICE=WMS&REQUEST=GetMap&VERSION=1.1.1&LAYERS=nw_dop_rgb&STYLES=&SRS=EPSG:3857&BBOX={b}&WIDTH=256&HEIGHT=256&FORMAT=image/jpeg", 18, L"Geobasis NRW", 50.3f, 5.85f, 52.55f, 9.5f },
    { "AU", "nsw", "https://maps.six.nsw.gov.au/arcgis/rest/services/public/NSW_Imagery/MapServer/tile/{z}/{y}/{x}", 18, L"NSW Spatial Services", -37.5f, 140.9f, -28.1f, 153.7f },
    { "AU", "qld", "https://spatial-img.information.qld.gov.au/arcgis/rest/services/Basemaps/LatestStateProgram_AllUsers/ImageServer/exportImage?bbox={b}&bboxSR=3857&imageSR=3857&size=256,256&format=jpg&f=image", 18, L"State of Queensland", -29.2f, 137.9f, -9, 153.6f },
    { "AU", "tas", "https://services.thelist.tas.gov.au/arcgis/rest/services/Basemaps/Orthophoto/MapServer/tile/{z}/{y}/{x}", 18, L"the LIST © State of Tasmania", -43.8f, 143.8f, -39.5f, 148.6f },
    { "DK PT HU RO SK LV LT HR CY MT ME AL LI DE LU BE", "vt", "https://tiles.versatiles.org/tiles/satellite/{z}/{x}/{y}", 17, L"VersaTiles (versatiles.org/sources)", -90, -180, 90, 180 },      // 512画素。ズーム12以下は全世界(Sentinel-2)
};
constexpr int kProvN = (int)std::size(kProv); constexpr int kVt = kProvN - 1, kVtBase = 12; static_assert(kProvN <= 32);      // 提供元は32ビットの集合で扱う

uint64_t keyOf(int z, int x, int y) { return (uint64_t)z << 48 | (uint64_t)x << 24 | (uint64_t)y; }
void unkey(uint64_t k, int& z, int& x, int& y) { z = (int)(k >> 48 & 255); x = (int)(k >> 24 & 0xFFFFFF); y = (int)(k & 0xFFFFFF); }
void dirOf(double la, double lo, double* o) { la *= kDeg; lo *= kDeg; o[0] = cos(la) * cos(lo); o[1] = sin(la); o[2] = -cos(la) * sin(lo); }
double latOfRow(double y, int z) { return atan(sinh(kPi * (1 - 2 * y / (double)(1u << z)))) / kDeg; }
// 祖先タイルの中での位置(原点xy, 拡大率zw)
XMFLOAT4 sub(int z, int x, int y, int az) { int d = z - az; float s = 1.f / (1u << d); return { (x & ((1 << d) - 1)) * s, (y & ((1 << d) - 1)) * s, s, s }; }

// 対象範囲にかかる国の配信元をビットで返す。海岸線の粗さを補うため周辺も調べる
uint32_t providersFor(const World& w, int z, int x, int y) {
    double a0, o0, a1, o1; tilemath::bounds(z, x, y, a0, o0, a1, o1); double la = (a0 + a1) / 2, lo = (o0 + o1) / 2, ha = std::max((a1 - a0) / 2, 0.04), ho = std::max((o1 - o0) / 2, 0.05);
    uint32_t r = 0;
    for (int i = 0; i < 9; i++) if (auto* c = w.at(la + (i / 3 - 1) * ha, lo + (i % 3 - 1) * ho))
        for (int p = 1; p < kProvN; p++) if (c->iso2.size() == 2 && strstr(kProv[p].iso, c->iso2.c_str()) && a1 > kProv[p].la0 && a0 < kProv[p].la1 && o1 > kProv[p].lo0 && o0 < kProv[p].lo1) r |= 1u << p;
    return r;
}
std::string urlFor(const char* t, int z, int x, int y) {
    std::string s; for (const char* c = t; *c; c++) {
        if (*c != '{') { s += *c; continue; }
        char k = c[1]; c += 2;
        if (k == 'z') s += std::to_string(z); else if (k == 'x') s += std::to_string(x); else if (k == 'y') s += std::to_string(y);
        else { double R = 20037508.342789244, e = 2 * R / (1u << z); char b[160]; sprintf_s(b, "%.4f,%.4f,%.4f,%.4f", -R + x * e, R - (y + 1) * e, -R + (x + 1) * e, R - y * e); s += b; }
    } return s;
}
std::wstring cacheDir() { static std::wstring d = [] { std::wstring s = dataDir() + L"\\cache"; CreateDirectoryW(s.c_str(), nullptr); s += L"\\tiles"; CreateDirectoryW(s.c_str(), nullptr); return s; }(); return d; }
// 通信中だった時間だけを数えて、受信速度を測る
struct Meter {
    std::mutex m; int active = 0; double since = 0, busy = 0, bytes = 0; std::atomic<float> rate{ 0 };
    void enter() { std::lock_guard<std::mutex> l(m); if (!active++) since = nowSec(); }
    void leave(size_t n) { std::lock_guard<std::mutex> l(m); double t = nowSec(); busy += t - since; since = t; bytes += (double)n; active--; if (busy < 2 && bytes < 2e6) return; float v = (float)(bytes / std::max(busy, 0.01)), o = rate; rate = o > 0 ? o * 0.6f + v * 0.4f : v; busy = bytes = 0; }
} gMeter;
// 同じ画像を複数のスレッドが同時に受信しないようにする
std::mutex gFlM; std::condition_variable gFlC; std::set<std::string> gFl;
struct Claim { const std::string& f; Claim(const std::string& x) : f(x) { std::unique_lock<std::mutex> l(gFlM); gFlC.wait(l, [&] { return !gFl.count(f); }); gFl.insert(f); } ~Claim() { { std::lock_guard<std::mutex> l(gFlM); gFl.erase(f); } gFlC.notify_all(); } };
// 1=成功 0=通信失敗(後で再試行) -1=その場所のデータはない
int fetch(const std::string& url, const std::string& file, feeds::Texture& t, bool cacheOnly = false) {
    std::wstring path = cacheDir() + L"\\" + W(file); std::string b;
    auto cached = [&](double age) { if (fileAge(path) >= age || !readFile(path, b)) return 0; if (b == "none") return -1; return feeds::decodeImage(b, t) ? 1 : 0; };
    if (int c = cached(120 * 86400)) return c; if (cacheOnly) return cached(1e17) == 1 ? 1 : 0; Claim claim(file); if (int c = cached(120 * 86400)) return c;
    gMeter.enter(); HttpResult r; try { r = httpGet(url, "", tilenet::slow() ? 45000 : 20000); } catch (...) {} gMeter.leave(r.body.size());
    if (r.status >= 400 && r.status < 500 && r.status != 408 && r.status != 429) { writeFile(path, "none"); return -1; }
    if (!r.ok()) return cached(1e17) == 1 ? 1 : 0;      // 圏外なら、期限切れでも保存済みの画像を使う
    if (!feeds::decodeImage(r.body, t)) { writeFile(path, "none"); return -1; }
    writeFile(path, r.body); return 1;
}
// EOX は TLS 1.3 が必要で、Windows 10 ではつながらない。失敗が続いたら10分間は保存済みの画像だけを使い、VersaTiles に任せる
std::atomic<int> gEoxFail{ 0 }; std::atomic<double> gEoxWait{ 0 };
int fetchFrom(int p, int z, int x, int y, feeds::Texture& t) {
    bool rest = p == 0 && nowSec() < gEoxWait; int r = fetch(urlFor(kProv[p].url, z, x, y), std::string(kProv[p].key) + "_" + std::to_string(z) + "_" + std::to_string(x) + "_" + std::to_string(y), t, rest);
    if (p == 0 && !rest) { if (r) gEoxFail = 0; else if (++gEoxFail >= 3) gEoxWait = nowSec() + 600; } return r == 1 && (t.w != t.h || (t.w != 256 && t.w != 512)) ? -1 : r;
}
// 全世界をおおう画像。EOX(10m)を優先し、なければ VersaTiles
bool pickBase(int z, int x, int y, feeds::Texture& out, int& prov, bool& net) {
    int r = fetchFrom(0, z, x, y, out); if (r == 1 && out.px[0] >> 24 >= 8) { prov = 0; return true; } if (z > kVtBase) { net |= r == 0 && nowSec() >= gEoxWait; return false; }
    r = fetchFrom(kVt, z, x, y, out); if (r == 1) { prov = kVt; return true; } net |= r == 0; return false;
}
// その場所で使える最も良い画像を1枚選ぶ。net: 通信失敗があった(後で再試行する) synth: 粗い画像を拡大して作った
bool pickImage(const World& world, int z, int x, int y, feeds::Texture& out, int& prov, bool& net, bool& synth) {
    synth = false; if (z >= kBaseZ) { uint32_t p = providersFor(world, z, x, y); for (int i = 1; i < kProvN; i++) { if (!(p >> i & 1) || z > kProv[i].maxZ) continue; feeds::Texture t; int r = fetchFrom(i, z, x, y, t); net |= r == 0; if (r != 1 || tilemath::blank(t.px)) continue; out = std::move(t); prov = i; return true; } }
    if (net) return false; bool miss = false; if (z <= kBaseZ && pickBase(z, x, y, out, prov, miss)) return true; if (z <= kVtBase || z > kSynth) { net |= miss; return false; }
    for (int b : { kBaseZ, kVtBase }) { if (b >= z) continue; int d = z - b; feeds::Texture t; if (!pickBase(b, x >> d, y >> d, t, prov, miss)) continue; out = tilemath::enlarge(t, d, x & ((1 << d) - 1), y & ((1 << d) - 1)); synth = true; return !out.px.empty(); }
    net |= miss; return false;
}
// 昔の写真を1枚読む。ない場所は今の写真と見間違えないよう、しま模様にする
bool loadEra(int era, int z, int x, int y, feeds::Texture& t, bool& net, bool& none) {
    auto& e = kEras[era - 1]; int r = z < e.z0 ? -1 : fetch(urlFor(e.url, z, x, y), "era" + std::to_string(era) + "_" + std::to_string(z) + "_" + std::to_string(x) + "_" + std::to_string(y), t); if (r == 0) { net = true; return false; }
    auto stripe = [](size_t i) { return ((i % 256 + i / 256) >> 4) & 1 ? 0xFF1B2230u : 0xFF151B27u; }; auto bad = [&](uint32_t p) { uint32_t a = p >> 16 & 255, b = p >> 8 & 255, c = p & 255; return p >> 24 < 128 || (p & 0xFCFCFC) == 0xFCFCFC || (!e.japan && a + b + c < 5); };
    size_t n = 0; if (r == 1 && t.w == 256 && t.h == 256) for (uint32_t p : t.px) n += bad(p); else n = 65536; none = n > 65536 * 97 / 100; if (none) { t.w = t.h = 256; t.px.assign(65536, 0); } if (none || n > 2600) for (size_t i = 0; i < 65536; i++) if (none || bad(t.px[i])) t.px[i] = stripe(i); return true;
}
// 古いタイルから消して容量を抑える
void prune() {
    struct F { std::wstring n; uint64_t t, s; }; std::vector<F> v; uint64_t sum = 0; WIN32_FIND_DATAW f; std::wstring d = cacheDir(); HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return;
    do { if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue; uint64_t s = (uint64_t)f.nFileSizeHigh << 32 | f.nFileSizeLow; v.push_back({ f.cFileName, (uint64_t)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime, s }); sum += s; } while (FindNextFileW(h, &f)); FindClose(h);
    if (sum < 2000ull << 20) return; std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.t < b.t; });
    for (auto& x : v) { if (sum < 1400ull << 20) break; if (DeleteFileW((d + L"\\" + x.n).c_str())) sum -= x.s; }
}
}

const std::vector<Era> kEras = {
    { L"1945〜1950年頃", "https://cyberjapandata.gsi.go.jp/xyz/ort_USA10/{z}/{x}/{y}.png", 10, 17, L"国土地理院 空中写真 (1945〜1950年頃)", true },
    { L"1961〜1969年頃", "https://cyberjapandata.gsi.go.jp/xyz/ort_old10/{z}/{x}/{y}.png", 10, 17, L"国土地理院 空中写真 (1961〜1969年頃)", true },
    { L"1974〜1978年頃", "https://cyberjapandata.gsi.go.jp/xyz/gazo1/{z}/{x}/{y}.jpg", 10, 17, L"国土地理院 空中写真 (1974〜1978年頃)", true },
    { L"1987〜1990年頃", "https://cyberjapandata.gsi.go.jp/xyz/gazo4/{z}/{x}/{y}.jpg", 10, 17, L"国土地理院 空中写真 (1987〜1990年頃)", true },
    { L"1989年", "https://gibs.earthdata.nasa.gov/wmts/epsg3857/best/Landsat_WELD_CorrectedReflectance_TrueColor_Global_Annual/default/1989-12-01/GoogleMapsCompatible_Level12/{z}/{y}/{x}.jpg", 2, 12, L"NASA GIBS / USGS Landsat (1989)", false },
    { L"1999年", "https://gibs.earthdata.nasa.gov/wmts/epsg3857/best/Landsat_WELD_CorrectedReflectance_TrueColor_Global_Annual/default/1999-12-01/GoogleMapsCompatible_Level12/{z}/{y}/{x}.jpg", 2, 12, L"NASA GIBS / USGS Landsat (1999)", false },
};
namespace tilemath {
double areaKm2(const std::vector<std::pair<double, double>>& p) { if (p.size() < 3) return 0; double s = 0; for (size_t i = 0; i < p.size(); i++) { auto &a = p[i], &b = p[(i + 1) % p.size()]; double d = std::remainder(b.second - a.second, 360.0) * kDeg; s += 2 * atan2(tan(d / 2) * (sin(a.first * kDeg / 2) * cos(b.first * kDeg / 2) + cos(a.first * kDeg / 2) * sin(b.first * kDeg / 2)), cos(a.first * kDeg / 2) * cos(b.first * kDeg / 2) + sin(a.first * kDeg / 2) * sin(b.first * kDeg / 2)); } s = fabs(s); return std::min(s, 4 * kPi - s) * 6371.0072 * 6371.0072; }      // 各辺(大圏)と赤道の間の面積を足し引きする
void tileOf(double la, double lo, int z, int& x, int& y) {
    la = std::clamp(la, -85.05, 85.05) * kDeg; double n = (double)(1u << z); lo = (lo + 180) / 360; lo -= floor(lo);
    x = std::clamp((int)(lo * n), 0, (int)n - 1); y = std::clamp((int)((1 - log(tan(la) + 1 / cos(la)) / kPi) / 2 * n), 0, (int)n - 1);
}
void bounds(int z, int x, int y, double& a0, double& o0, double& a1, double& o1) { double n = (double)(1u << z); o0 = x / n * 360 - 180; o1 = (x + 1) / n * 360 - 180; a1 = latOfRow(y, z); a0 = latOfRow(y + 1, z); }
// 補間(Catmull-Rom)に、ぼかし(B-spline)との差を足して輪郭を保つ。周囲の明るさの範囲に収めて縁取りを防ぐ。元にない細部は増えない
feeds::Texture enlarge(const feeds::Texture& s, int d, int tx, int ty) {
    feeds::Texture o; if (s.w < 4 || s.w != s.h || d < 0 || (s.w >> d) < 4 || s.px.size() != (size_t)s.w * s.h) return o; constexpr int N = 256; o.w = o.h = N; o.px.resize(N * N);
    struct W { int i[4]; float c[4], b[4]; }; std::vector<W> wx(N), wy(N); double span = (double)s.w / (1 << d);
    auto fillW = [&](std::vector<W>& w, int t) { for (int k = 0; k < N; k++) { double p = (t + (k + 0.5) / N) * span - 0.5; int a = (int)floor(p); float f = (float)(p - a), f2 = f * f, f3 = f2 * f; W& q = w[k]; for (int j = 0; j < 4; j++) q.i[j] = std::clamp(a - 1 + j, 0, s.w - 1);
        q.c[0] = (-f + 2 * f2 - f3) / 2; q.c[1] = (2 - 5 * f2 + 3 * f3) / 2; q.c[2] = (f + 4 * f2 - 3 * f3) / 2; q.c[3] = (f3 - f2) / 2; q.b[0] = (1 - 3 * f + 3 * f2 - f3) / 6; q.b[1] = (4 - 6 * f2 + 3 * f3) / 6; q.b[2] = (1 + 3 * f + 3 * f2 - 3 * f3) / 6; q.b[3] = f3 / 6; } };
    fillW(wx, tx); fillW(wy, ty);
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) { auto &a = wx[x], &b = wy[y]; float c[3] = {}, m[3] = {}, lo[3] = { 255, 255, 255 }, hi[3] = {};
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { uint32_t p = s.px[(size_t)b.i[j] * s.w + a.i[i]]; float k = a.c[i] * b.c[j], g = a.b[i] * b.b[j]; bool in = i % 3 && j % 3; for (int ch = 0; ch < 3; ch++) { float v = (float)(p >> ch * 8 & 255); c[ch] += v * k; m[ch] += v * g; if (in) { lo[ch] = std::min(lo[ch], v); hi[ch] = std::max(hi[ch], v); } } }
        uint32_t r = 0xFF000000; for (int ch = 0; ch < 3; ch++) r |= (uint32_t)(std::clamp(c[ch] + 0.6f * (c[ch] - m[ch]), std::max(0.f, lo[ch] - 6), std::min(255.f, hi[ch] + 6)) + 0.5f) << ch * 8; o.px[(size_t)y * N + x] = r; }
    return o;
}
double terrarium(uint32_t v) { return (v >> 16 & 255) * 256.0 + (v >> 8 & 255) + (v & 255) / 256.0 - 32768.0; }
double gsiDem(uint32_t v, bool& ok) { uint32_t x = v & 0xFFFFFF; ok = x != 0x800000 && v >> 24 > 127; return !ok ? 0 : x < 0x800000 ? x * 0.01 : ((double)x - 16777216.0) * 0.01; }
bool blank(const std::vector<uint32_t>& px) {
    size_t n = px.size(), st = std::max<size_t>(1, n / 1021), cnt = 0, bad = 0; uint32_t seen[4]; int k = 0;
    for (size_t i = 0; i < n; i += st) { uint32_t p = px[i], r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255; cnt++; bad += p >> 24 < 8 || (r > 252 && g > 252 && b > 252) || r + g + b < 5; bool f = false; for (int j = 0; j < k; j++) f |= seen[j] == p; if (!f && k < 4) seen[k++] = p; }
    return !n || bad * 100 > cnt * 35 || k < 4;
}
}

// ---------------------------------------------------------------- 範囲の保存
namespace tilenet {
std::atomic<bool> saving{ false };
static std::mutex gAM; static AreaSave gArea; static std::atomic<int> gAreaGen{ 0 };
float rate() { return gMeter.rate; }
bool slow() { float r = gMeter.rate; return saving || (r > 0 && r < 200e3f); }
AreaSave area() { std::lock_guard<std::mutex> l(gAM); return gArea; }
void cancelArea() { gAreaGen++; std::lock_guard<std::mutex> l(gAM); gArea.busy = false; }
std::vector<std::array<int, 3>> areaTiles(double la, double lo, float alt, int maxZ, size_t cap) {
    std::vector<std::array<int, 3>> v; double ha = std::clamp(alt * 24.0, 0.002, 30.0), ho = std::min(60.0, ha * 1.6 / std::max(0.2, cos(la * kDeg)));
    for (int z = kRoot; z <= maxZ; z++) { int x0, y0, x1, y1, n = 1 << z; tilemath::tileOf(la + ha, lo - ho, z, x0, y0); tilemath::tileOf(la - ha, lo + ho, z, x1, y1); int w = (x1 - x0 + n) % n + 1, h = y1 - y0 + 1; if (v.size() + (size_t)w * h > cap) break;
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) v.push_back({ z, (x0 + i) % n, y0 + j }); }
    return v;
}
std::vector<float> elevations(const std::vector<std::pair<double, double>>& p, double km) {
    int z = kDemMax; while (z > 3 && km / (40000.0 / (1 << z)) > 5) z--; std::map<std::pair<int, int>, feeds::Texture> t; std::vector<float> o;
    for (auto& q : p) { int x, y; double lo = std::remainder(q.second, 360.0); tilemath::tileOf(q.first, lo, z, x, y); auto [i, fresh] = t.try_emplace({ x, y }); if (fresh) { std::string a = std::to_string(z), b = std::to_string(x), c = std::to_string(y); if (t.size() > 40 || fetch("https://s3.amazonaws.com/elevation-tiles-prod/terrarium/" + a + "/" + b + "/" + c + ".png", "dem_" + a + "_" + b + "_" + c + ".png", i->second) != 1 || i->second.w != 256 || i->second.h != 256) return {}; }
        double a0, o0, a1, o1; tilemath::bounds(z, x, y, a0, o0, a1, o1); auto my = [](double la) { return log(tan(kPi / 4 + la * kDeg / 2)); }; double u = std::clamp((lo - o0) / (o1 - o0) * 256 - 0.5, 0.0, 254.999), v = std::clamp((my(a1) - my(q.first)) / (my(a1) - my(a0)) * 256 - 0.5, 0.0, 254.999); int a = (int)u, b = (int)v; double s = u - a, r = v - b; auto h = [&](int i2, int j) { return tilemath::terrarium(i->second.px[(size_t)j * 256 + i2]); }; o.push_back((float)std::max(0.0, (h(a, b) * (1 - s) + h(a + 1, b) * s) * (1 - r) + (h(a, b + 1) * (1 - s) + h(a + 1, b + 1) * s) * r)); }
    return o;
}
void saveArea(double la, double lo, float alt) {
    int gen = ++gAreaGen; auto v = std::make_shared<std::vector<std::array<int, 3>>>(areaTiles(la, lo, alt, kMaxZ, 1000)); { std::lock_guard<std::mutex> l(gAM); gArea = { 0, (int)v->size(), 0, !v->empty() }; }
    auto next = std::make_shared<std::atomic<size_t>>(0); auto dems = std::make_shared<std::pair<std::mutex, std::set<std::array<int, 3>>>>();
    for (int k = 0; k < 3; k++) std::thread([=] {      // 配信元に負担をかけないよう3本だけ
        CoInitializeEx(nullptr, COINIT_MULTITHREADED); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST); auto world = feeds::world.get();
        for (size_t i; gen == gAreaGen && (i = (*next)++) < v->size();) {
            auto [z, x, y] = (*v)[i]; bool net = false; int prov = -1;
            try { if (z <= kBaseZ || providersFor(*world, z, x, y)) { feeds::Texture t; bool synth; pickImage(*world, z, x, y, t, prov, net, synth); }
                int dz = std::max(0, std::min(z - 2, kDemMax)), s = z - dz; std::array<int, 3> q{ dz, x >> s, y >> s }; bool fresh; { std::lock_guard<std::mutex> l(dems->first); fresh = dems->second.insert(q).second; }
                if (fresh) { feeds::Texture t; std::string a = std::to_string(q[0]), b = std::to_string(q[1]), c = std::to_string(q[2]); fetch("https://s3.amazonaws.com/elevation-tiles-prod/terrarium/" + a + "/" + b + "/" + c + ".png", "dem_" + a + "_" + b + "_" + c + ".png", t); } } catch (...) { net = true; }
            std::lock_guard<std::mutex> l(gAM); if (gen != gAreaGen) return; gArea.done++; gArea.failed += net; if (gArea.done >= gArea.total) gArea.busy = false;
        }
    }).detach();
}
}

bool Tiles::init(ID3D11Device* d, int workers) {
    dev_ = d; std::vector<uint16_t> ix; const int N = kGrid + 1;
    auto quad = [&](int a, int b, int c, int e) { for (int i : { a, b, c, c, b, e }) ix.push_back((uint16_t)i); };
    for (int y = 0; y < kGrid; y++) for (int x = 0; x < kGrid; x++) { int a = y * N + x; quad(a, a + N, a + 1, a + N + 1); }
    int s = N * N; auto edge = [&](auto at) { for (int i = 0; i < kGrid; i++) quad(at(i), s + i, at(i + 1), s + i + 1); s += N; };      // 隣とのすき間を隠す縁
    edge([&](int i) { return i; }); edge([&](int i) { return kGrid * N + i; }); edge([&](int i) { return i * N; }); edge([&](int i) { return i * N + kGrid; });
    indexCount_ = (UINT)ix.size(); D3D11_BUFFER_DESC bd{ (UINT)(ix.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER }; D3D11_SUBRESOURCE_DATA sd{ ix.data() };
    if (FAILED(d->CreateBuffer(&bd, &sd, &ib_))) return false;
    for (int i = 0; i < workers; i++) std::thread([this] { worker(); }).detach();
    if (workers == 12) std::thread([] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST); Sleep(30000); prune(); }).detach();
    return true;
}

// ---------------------------------------------------------------- 受信(裏のスレッド)
void Tiles::worker() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        Want w{}; {
            std::unique_lock<std::mutex> l(m_); cv_.wait(l, [&] { return !queue_.empty() && active_ < (tilenet::slow() ? 6 : 12); });      // 低速時は数を絞り、1枚ずつ早く届ける
            size_t b = 0; for (size_t i = 1; i < queue_.size(); i++) if (queue_[i].prio < queue_[b].prio) b = i;
            w = queue_[b]; queue_[b] = queue_.back(); queue_.pop_back(); if (!busy_.insert(w.key << 1 | (uint64_t)w.dem).second) continue; active_++;
        }
        Done d{ w.key, w.dem }; d.prov = -1; d.permanent = false; d.era = w.era; try { d.ok = w.dem ? loadDem(w.key, d) : loadImage(w.key, d); } catch (...) { d.ok = false; }
        { std::lock_guard<std::mutex> l(m_); done_.push_back(std::move(d)); active_--; } cv_.notify_one();
    }
}
bool Tiles::loadImage(uint64_t key, Done& d) {
    int z, x, y; unkey(key, z, x, y); auto world = feeds::world.get(); bool net = false; int p = -1; feeds::Texture t;
    bool got = d.era ? loadEra(d.era, z, x, y, t, net, d.synth) : pickImage(*world, z, x, y, t, p, net, d.synth); if (d.era) p = 0;
    if (got) {
        if (p && !d.synth && z >= kBaseZ) { size_t n = 0; auto white = [](uint32_t v) { return (v & 0xFCFCFC) == 0xFCFCFC; }; for (auto v : t.px) n += white(v); if (n * 100 > t.px.size() * 4) for (auto& v : t.px) if (white(v)) v = 0; }     // 国境の外側の余白は下の画像を透かす
        std::vector<std::vector<uint32_t>> mip; mip.push_back(std::move(t.px)); std::vector<D3D11_SUBRESOURCE_DATA> sd; UINT w = (UINT)t.w;
        for (UINT s = w; s > 1; s /= 2) { auto& a = mip.back(); std::vector<uint32_t> b((size_t)(s / 2) * (s / 2)); for (UINT j = 0; j < s / 2; j++) for (UINT i = 0; i < s / 2; i++) { uint32_t q[4] = { a[(size_t)2 * j * s + 2 * i], a[(size_t)2 * j * s + 2 * i + 1], a[(size_t)(2 * j + 1) * s + 2 * i], a[(size_t)(2 * j + 1) * s + 2 * i + 1] }, o = 0; for (int k = 0; k < 32; k += 8) o |= (((q[0] >> k & 255) + (q[1] >> k & 255) + (q[2] >> k & 255) + (q[3] >> k & 255) + 2) / 4) << k; b[(size_t)j * (s / 2) + i] = o; } mip.push_back(std::move(b)); }
        for (size_t i = 0; i < mip.size(); i++) sd.push_back({ mip[i].data(), (w >> i) * 4, 0 });
        D3D11_TEXTURE2D_DESC td{ w, w, (UINT)mip.size(), 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE }; P<ID3D11Texture2D> tx;
        if (FAILED(dev_->CreateTexture2D(&td, sd.data(), &tx)) || FAILED(dev_->CreateShaderResourceView(tx.Get(), nullptr, &d.srv))) return false; d.prov = p; return true;
    }
    d.permanent = !net && !world->list.empty(); return false;
}
bool Tiles::loadDem(uint64_t key, Done& d) {
    int z, x, y; unkey(key, z, x, y); feeds::Texture t; std::string id = std::to_string(z) + "/" + std::to_string(x) + "/" + std::to_string(y) + ".png", fn = "_" + std::to_string(z) + "_" + std::to_string(x) + "_" + std::to_string(y) + ".png"; d.h.clear();
    if (z >= 12 && providersFor(*feeds::world.get(), z, x, y) >> 1 & 1) if (fetch("https://cyberjapandata.gsi.go.jp/xyz/dem_png/" + id, "gsidem" + fn, t) == 1 && t.w == 256 && t.h == 256) { d.h.resize(65536); bool ok; for (size_t i = 0; i < 65536; i++) d.h[i] = (float)tilemath::gsiDem(t.px[i], ok); }
    if (d.h.empty()) { int r = fetch("https://s3.amazonaws.com/elevation-tiles-prod/terrarium/" + id, "dem" + fn, t); if (r != 1 || t.w != 256 || t.h != 256) { d.permanent = r != 0; return false; } d.h.resize(65536); for (size_t i = 0; i < 65536; i++) d.h[i] = (float)tilemath::terrarium(t.px[i]); }
    D3D11_TEXTURE2D_DESC td{ 256, 256, 1, 1, DXGI_FORMAT_R32_FLOAT, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE }; D3D11_SUBRESOURCE_DATA sd{ d.h.data(), 1024 }; P<ID3D11Texture2D> tx;
    return SUCCEEDED(dev_->CreateTexture2D(&td, &sd, &tx)) && SUCCEEDED(dev_->CreateShaderResourceView(tx.Get(), nullptr, &d.srv));
}
void Tiles::drain() {
    std::deque<Done> q; { std::lock_guard<std::mutex> l(m_); q.swap(done_); for (auto& d : q) busy_.erase(d.key << 1 | (uint64_t)d.dem); }
    double now = nowSec();
    for (auto& d : q) if (d.dem) { auto& e = dems_[d.key]; e.srv = d.srv; e.h = std::move(d.h); e.st = d.ok ? Ready : Failed; e.permanent = d.permanent; e.t = now; e.used = frame_; }
        else if (d.era == era_) { auto& e = imgs_[d.key]; e.srv = d.srv; e.st = d.ok ? Ready : Failed; e.permanent = d.permanent; e.t = now; e.prov = d.prov; e.synth = d.synth; e.used = frame_; }
}
void Tiles::evict() {
    auto cut = [&](auto& m, size_t keep) { if (m.size() <= keep) return; std::vector<std::pair<uint32_t, uint64_t>> v; for (auto& e : m) if (frame_ - e.second.used > 90) v.push_back({ e.second.used, e.first }); std::sort(v.begin(), v.end()); size_t n = std::min(v.size(), m.size() - keep * 3 / 4); for (size_t i = 0; i < n; i++) m.erase(v[i].second); };
    cut(imgs_, 800); cut(dems_, 220); cut(meshes_, 1600);
}

// ---------------------------------------------------------------- 形
Tiles::Mesh& Tiles::mesh(int z, int x, int y) {
    auto [it, fresh] = meshes_.try_emplace(keyOf(z, x, y)); Mesh& m = it->second; m.used = frame_;
    if (fresh) {
        tilemath::bounds(z, x, y, m.lat0, m.lon0, m.lat1, m.lon1); dirOf((m.lat0 + m.lat1) / 2, (m.lon0 + m.lon1) / 2, m.c); m.rad = 0;
        for (int i = 0; i < 9; i++) { double p[3]; dirOf(m.lat0 + (m.lat1 - m.lat0) * (i / 3) / 2, m.lon0 + (m.lon1 - m.lon0) * (i % 3) / 2, p); m.rad = std::max(m.rad, std::sqrt((p[0] - m.c[0]) * (p[0] - m.c[0]) + (p[1] - m.c[1]) * (p[1] - m.c[1]) + (p[2] - m.c[2]) * (p[2] - m.c[2]))); }
    }
    if (!m.provsKnown && z >= kBaseZ && !world_->list.empty()) { m.provs = providersFor(*world_, z, x, y); m.provsKnown = true; }
    return m;
}
void Tiles::build(Mesh& m, int z, int x, int y) {
    const int N = kGrid + 1; std::vector<TileVertex> v((size_t)N * N + 4 * N); double cl[N], sl[N], co[N], so[N], la[N], lo[N];
    for (int i = 0; i < N; i++) { la[i] = latOfRow(y + (double)i / kGrid, z); lo[i] = m.lon0 + (m.lon1 - m.lon0) * i / kGrid; cl[i] = cos(la[i] * kDeg); sl[i] = sin(la[i] * kDeg); co[i] = cos(lo[i] * kDeg); so[i] = sin(lo[i] * kDeg); }
    auto put = [&](size_t at, int i, int j, float sk) { double d[3] = { cl[j] * co[i], sl[j], -cl[j] * so[i] }; v[at] = { { (float)(d[0] - m.c[0]), (float)(d[1] - m.c[1]), (float)(d[2] - m.c[2]) }, { (float)d[0], (float)d[1], (float)d[2] }, { (float)i / kGrid, (float)j / kGrid }, { (float)((lo[i] + 180) / 360), (float)((90 - la[j]) / 180) }, sk }; };
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) put((size_t)j * N + i, i, j, 0);
    size_t s = (size_t)N * N; for (int i = 0; i < N; i++) { put(s + i, i, 0, 1); put(s + N + i, i, kGrid, 1); put(s + 2 * N + i, 0, i, 1); put(s + 3 * N + i, kGrid, i, 1); }
    D3D11_BUFFER_DESC bd{ (UINT)(v.size() * sizeof(TileVertex)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER }; D3D11_SUBRESOURCE_DATA sd{ v.data() }; dev_->CreateBuffer(&bd, &sd, &m.vb);
}
bool Tiles::height(double la, double lo, float& out) const {
    if (dems_.empty() || fabs(la) > 85) return false; double n = 1 << kDemMax, fx = (lo + 180) / 360, fy; fx -= floor(fx); double r = la * kDeg; fy = (1 - log(tan(r) + 1 / cos(r)) / kPi) / 2;
    for (int z = kDemMax; z >= 0; z--, n /= 2) { double px = fx * n, py = fy * n; auto i = dems_.find(keyOf(z, (int)px, (int)py)); if (i == dems_.end() || i->second.st != Ready) continue;
        double u = std::clamp((px - floor(px)) * 256 - 0.5, 0.0, 254.999), v = std::clamp((py - floor(py)) * 256 - 0.5, 0.0, 254.999); int a = (int)u, b = (int)v; float s = (float)(u - a), t = (float)(v - b); auto& h = i->second.h; size_t k = (size_t)b * 256 + a;
        out = std::max(0.f, (h[k] * (1 - s) + h[k + 1] * s) * (1 - t) + (h[k + 256] * (1 - s) + h[k + 257] * s) * t); return true; }
    return false;
}
// 細かい標高が届くまでは、実際に描かれる粗い地形の高さを使う。画面外のタイルを大量に要求しないために必要
bool Tiles::roughHeight(double la, double lo, float& out) const {
    if (height(la, lo, out)) return true; if (!rough_ || !*rough_ || (*rough_)->empty()) return false; int W = feeds::kHgtW, H = feeds::kHgtH, x = ((int)floor((lo + 180) / 360 * W) % W + W) % W, y = std::clamp((int)((90 - la) / 180 * H), 0, H - 1); out = std::max(0.f, (**rough_)[(size_t)y * W + x]); return true;
}
int Tiles::maxZoomAt(double la, double lo) {
    int x, y; tilemath::tileOf(la, lo, kBaseZ, x, y); if (!world_ || world_->list.empty()) return kMaxZ; if (fabs(la) > 85) return kBaseZ; uint32_t p = mesh(kBaseZ, x, y).provs; int mz = kBaseZ + 1;      // 10m画像だけの地域も、拡大処理で1段深く寄れる
    for (int i = 1; i < kProvN; i++) if (p >> i & 1) mz = std::max(mz, kProv[i].maxZ);
    for (int z = kBaseZ + 1; z <= mz; z++) { tilemath::tileOf(la, lo, z, x, y); auto i = imgs_.find(keyOf(z, x, y)); if (i != imgs_.end() && i->second.st == Failed && i->second.permanent) return z - 1; if (i != imgs_.end() && i->second.st == Ready && i->second.synth) return kBaseZ + 1; } return mz;
}

// ---------------------------------------------------------------- 選択
void Tiles::want(uint64_t key, bool dem, double prio) { next_.push_back({ key, dem, prio, dem ? 0 : era_ }); }
void Tiles::visit(const TileView& v, int z, int x, int y, std::vector<TileDraw>& out) {
    Mesh& m = mesh(z, x, y); double pad = 9000 * v.heightK, rad = m.rad + pad, up = 1; float hc;
    if (z >= 8 && roughHeight((m.lat0 + m.lat1) / 2, (m.lon0 + m.lon1) / 2, hc)) { up = 1 + hc * v.heightK; rad = m.rad + std::min(pad, std::min(m.rad + 400 * v.heightK, (30 + 1.5 * m.rad * 6371000) * v.heightK)); }      // 標高が分かれば包む球を小さくできる
    double r[3] = { m.c[0] * up - v.eye[0], m.c[1] * up - v.eye[1], m.c[2] * up - v.eye[2] };
    double vx = r[0] * v.right.x + r[1] * v.right.y + r[2] * v.right.z, vy = r[0] * v.up.x + r[1] * v.up.y + r[2] * v.up.z, vz = r[0] * v.fwd.x + r[1] * v.fwd.y + r[2] * v.fwd.z;
    if (vz < -rad || fabs(vx) > vz * v.tx + rad * std::sqrt(1 + v.tx * v.tx) || fabs(vy) > vz * v.ty + rad * std::sqrt(1 + v.ty * v.ty)) return;
    double er = std::sqrt(v.eye[0] * v.eye[0] + v.eye[1] * v.eye[1] + v.eye[2] * v.eye[2]);
    double ang = acos(std::clamp((m.c[0] * v.eye[0] + m.c[1] * v.eye[1] + m.c[2] * v.eye[2]) / er, -1.0, 1.0)); if (ang > acos(std::min(1.0, 1 / er)) + acos(1 / (1 + pad)) + 2 * asin(std::min(1.0, m.rad / 2))) return;      // 地平線の向こう
    double eo = (m.lon0 + m.lon1) / 2 + std::remainder(atan2(-v.eye[2], v.eye[0]) / kDeg - (m.lon0 + m.lon1) / 2, 360.0), nl = std::clamp(asin(std::clamp(v.eye[1] / er, -1.0, 1.0)) / kDeg, m.lat0, m.lat1), no = std::clamp(eo, m.lon0, m.lon1), p[3], h = 0; float hm;
    if (roughHeight(nl, no, hm)) h = hm * v.heightK; dirOf(nl, no, p); double dx = p[0] * (1 + h) - v.eye[0], dy = p[1] * (1 + h) - v.eye[1], dz = p[2] * (1 + h) - v.eye[2], dist = std::max(1e-7, std::sqrt(dx * dx + dy * dy + dz * dz));
    double px = 2 * kPi * cos(nl * kDeg) / (1u << z) / dist * v.pxScale * v.detail; bool deeper = z < kSynth;
    if (z >= kBaseZ && z < kMaxZ) { for (int i = 1; i < kProvN; i++) if (m.provs >> i & 1 && z < kProv[i].maxZ) deeper = true; if (z > kBaseZ) { auto i = imgs_.find(keyOf(z, x, y)); if (i != imgs_.end() && i->second.st == Failed && i->second.permanent) deeper = false; } }
    if (era_) { auto& e = kEras[era_ - 1]; deeper = z < e.z1; if (z >= e.z0) { auto i = imgs_.find(keyOf(z, x, y)); if (i != imgs_.end() && i->second.st == Ready && i->second.synth) deeper = false; } }
    if (deeper && px > 340 && out.size() < v.maxDraw) for (int i = 0; i < 4; i++) visit(v, z + 1, x * 2 + (i & 1), y * 2 + (i >> 1), out); else emit(v, m, z, x, y, dist, out);
}
void Tiles::emit(const TileView& v, Mesh& m, int z, int x, int y, double dist, std::vector<TileDraw>& out) {
    if (!m.vb) build(m, z, x, y); if (!m.vb) return; double now = nowSec(); TileDraw d{}; d.vb = m.vb.Get(); d.uvBase = { 0, 0, 1, 1 }; d.uvDem = { 0, 0, 1, 1 };
    auto again = [&](auto& e) { return e.st == None || (e.st == Failed && !e.permanent && now - e.t > 20); };
    if (v.images) {
        uint64_t k = keyOf(z, x, y); Img& own = imgs_[k]; own.used = frame_; if (again(own)) want(k, false, dist); bool full = false;
        if (own.st == Ready) { d.img = own.srv.Get(); d.fade = (float)std::min(1.0, (now - own.t) / 0.35); full = d.fade >= 1; usedProv_ |= 1u << own.prov; finest_ = std::max(finest_, z); }
        int bz = -1; for (int a = z - 1; a >= kRoot; a--) { auto i = imgs_.find(keyOf(a, x >> (z - a), y >> (z - a))); if (i == imgs_.end() || i->second.st != Ready) continue; i->second.used = frame_; d.base = i->second.srv.Get(); d.uvBase = sub(z, x, y, a); if (own.st != Ready) usedProv_ |= 1u << i->second.prov; bz = a; break; }
        if (!full && z - bz > 3) { int a = std::max(kRoot, z - 3); uint64_t q = keyOf(a, x >> (z - a), y >> (z - a)); Img& e = imgs_[q]; e.used = frame_; if (again(e)) want(q, false, dist * 0.1); }      // まず粗い画像で埋める
        if (!full && tilenet::slow() && z - bz > 1 && z - 1 > kRoot) { uint64_t q = keyOf(z - 1, x >> 1, y >> 1); Img& e = imgs_[q]; e.used = frame_; if (again(e)) want(q, false, dist * 0.3); }      // 低速時は中間の細かさを先に出す
    }
    int dz = std::clamp(z - 2, 0, kDemMax); uint64_t dk = keyOf(dz, x >> (z - dz), y >> (z - dz)); { Dem& e = dems_[dk]; e.used = frame_; if (again(e)) want(dk, true, dist * (tilenet::slow() ? 2 : 0.5)); }
    for (int a = dz; a >= 0; a--) { auto i = dems_.find(keyOf(a, x >> (z - a), y >> (z - a))); if (i == dems_.end() || i->second.st != Ready) continue; i->second.used = frame_; d.dem = i->second.srv.Get(); d.uvDem = sub(z, x, y, a); d.demTexel = (float)(2 * kPi * cos((m.lat0 + m.lat1) / 2 * kDeg) / (1u << a) / 256); break; }
    d.org = { (float)(m.c[0] - v.eye[0]), (float)(m.c[1] - v.eye[1]), (float)(m.c[2] - v.eye[2]) }; d.skirt = (float)(m.rad * 0.12); out.push_back(d);
}
void Tiles::update(const TileView& v, std::vector<TileDraw>& out) {
    frame_++; world_ = feeds::world.get(); rough_ = feeds::texHeight.get(); drain(); if (frame_ % 60 == 0) evict(); next_.clear(); out.clear(); usedProv_ = 0; finest_ = 0;
    for (int y = 0; y < 1 << kRoot; y++) for (int x = 0; x < 1 << kRoot; x++) visit(v, kRoot, x, y, out); drawn_ = out.size();
    credit_.clear(); for (int i = 0; i < kProvN; i++) if (usedProv_ >> i & 1) credit_ += (credit_.empty() ? L"" : L" / ") + std::wstring(kProv[i].credit); if (era_) credit_ = kEras[era_ - 1].credit;
    { std::lock_guard<std::mutex> l(m_); std::unordered_set<uint64_t> dup; queue_.clear(); for (auto& w : next_) { uint64_t k = w.key << 1 | (uint64_t)w.dem; if (!busy_.count(k) && dup.insert(k).second) queue_.push_back(w); } wants_ = queue_.size() + busy_.size(); } if (!next_.empty()) cv_.notify_all();
}
