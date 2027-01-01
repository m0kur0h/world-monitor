// WORLD MONITOR - 世界情勢モニター
#include "calc.h"
#include "feeds.h"
#include "globe.h"
#include "i18n.h"
#include "media.h"
#include "ui.h"
#include "web.h"
#include <d3d11_4.h>
#include <dxgi1_3.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <windowsx.h>
#include <chrono>
#include <set>
#include <sstream>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
using Microsoft::WRL::ComPtr;
using namespace DirectX;
using namespace ui;

enum Tab { TOverview, TAi, TPolitics, TTv, TMusic, TPeople, TWeather, TCrypto, TPlanes, TSats, TShips, TCams, THazard, TSpace, TSolar, TCyber, TSocial, TAlerts, TTools, TSettings, TTrains, TUtil, TBases, TabCount };      // 画面に並ぶ順は kNavOrder
static const wchar_t* kTabs[TabCount] = { L"総合", L"AIモデル", L"政治", L"テレビ", L"音楽", L"人口", L"天気", L"仮想通貨", L"航空機", L"人工衛星", L"船舶", L"カメラ", L"災害", L"宇宙", L"太陽系", L"サイバー", L"SNS監視", L"通知・お気に入り", L"地図ツール", L"設定", L"列車", L"便利ツール", L"軍事施設" };
static const wchar_t* kIcons[TabCount] = { L"\uE80F", L"\uE99A", L"\uE825", L"\uE7F4", L"\uE8D6", L"\uE716", L"\uE706", L"\uE8C7", L"\uE709", L"\uEC05", L"\uE7E3", L"\uE722", L"\uE7BA", L"\uE708", L"\uE706", L"\uEA18", L"\uE8F2", L"\uEA8F", L"\uE707", L"\uE713", L"\uE7C0", L"\uE8EF", L"\uE7C1" };
// 左のメニュー。見出しごとに並べる
static const struct { const wchar_t* name; std::vector<int> tabs; } kNavOrder[] = { { L"情報", { TOverview, TAi, TPolitics, TPeople, TWeather, TCrypto } }, { L"メディア", { TTv, TMusic } }, { L"追跡", { TPlanes, TSats, TShips, TTrains, TCams } }, { L"地球と宇宙", { THazard, TSpace, TSolar } }, { L"監視", { TBases, TCyber, TSocial } }, { L"ツール", { TAlerts, TTools, TUtil, TSettings } } };
static bool gHideUi = false;
constexpr float kNav = 158, kTop = 48, kTick = 26;
enum Kind { KNone, KPlane, KSat, KCam, KCity, KQuake, KShip, KAirport, KHazard, KAi, KPlace, KSpace, KTrain, KStorm, KAsh, KBase };      // お気に入りに番号で保存するので、追加は末尾に
struct Picked { int kind = KNone; std::string id; bool operator==(const Picked& o) const { return kind == o.kind && id == o.id; } };

static HWND gWnd; static ComPtr<ID3D11Device> gDev; static ComPtr<ID3D11DeviceContext> gCtx; static ComPtr<IDXGISwapChain1> gSwap;
static Globe gGlobe; static float gDpi = 96, gW = 0, gH = 0; static bool gResize = false, gShot = false;
static int gTab = TOverview; static std::string gIso = "JP"; static Picked gSel, gHover; static bool gFollow = false, gSpin = false;
static bool gLPlane = true, gLSat = true, gLCam = true, gLQuake = true, gLTemp = false; static int gSatKind = 0; static bool gWall = false; static float gZoomBy = 0;
static bool gLBase = false; static int gBaseKind = 0; static std::string gBaseIso;      // 軍事施設。gBaseIso が空ならすべての国
static bool gLTrain = false, gLStorm = true; static double gCopied = 0; static int gUtilSub = 0, gSpaceSub = 0, gHazSub = 0; static bool gLTrail = true, gLShip = false, gLAirport = false, gLHazard = true; static int gPlaneKind = 0; static bool gChase = false; static float gChaseYaw = 0;
static std::string gCoin = "BTC", gIv = "15m"; static std::wstring gQuery[TabCount]; static Scroll gScroll[TabCount][3];
static std::vector<GlobePoint> gPts; static std::vector<Picked> gIds; static std::vector<GlobeLine> gLines;
static bool gFly = false; static double gFLat, gFLon; static float gFAlt;
static Rect gView;
// 地図ツール
static bool gMeasArea = false; static int gToolSub = 0; static bool gLAurora = false, gMeasure = false, gCapMarks = false; static std::vector<std::pair<double, double>> gMeas; static int gDetail = 1;
static int gCapH = 0; static double gCapT0 = 0, gCapIdle = 0; static bool gCapNow = false; static std::wstring gCapNote, gCapDir; static std::atomic<int> gCapDone{ 0 };      // gCapDone: 1=保存した 2=失敗
// 設定
static bool gFahr = false, gAvia = false, gFx = false, gSound = true, gAuto = true; static int gSvc = 0;
static const uint32_t kAccents[] = { 0x3B82F6, 0x06B6D4, 0x10B981, 0x84CC16, 0xF59E0B, 0xF43F5E, 0xD946EF, 0x8B5CF6, 0x71717A };
static std::wstring tempStr(float c, int d = 1) { float v = gFahr ? c * 1.8f + 32 : c; return d ? fmt(L"%.1f°%c", v, gFahr ? L'F' : L'C') : fmt(L"%.0f°", v); }
static std::wstring altStr(float m) { return gAvia ? commas(m * 3.28084) + L" ft" : commas(m) + L" m"; }
static std::wstring spdStr(float ms) { return gAvia ? fmt(L"%.0f kt", ms * 1.94384f) : fmt(L"%.0f km/h", ms * 3.6f); }
static const std::wstring& cname(const Country& c) {
    static std::string lang; static std::unordered_map<std::string, std::wstring> m; if (lang != i18n::code()) { m.clear(); lang = i18n::code(); } if (lang == "ja") return c.nameJa;
    auto [i, fresh] = m.try_emplace(c.iso2); if (fresh) { i->second = i18n::countryName(c.iso2); if (i->second.empty()) i->second = c.nameEn; } return i->second;
}
static const std::wstring& cname(const Country* c) { return cname(*c); }
// タイムマシン: 航空機の位置を10秒ごとに1時間分ためる
struct Rec { uint32_t id; float la, lo; int16_t alt, trk; }; struct Tape { double t; std::vector<Rec> v; };
static std::deque<Tape> gTape; static bool gReplay = false, gPlay = true; static double gReplayT = 0; static int gSpeed = 60;

// このフレームで使うデータ
static struct Data {
    std::shared_ptr<const World> world; std::shared_ptr<const std::map<std::string, Leader>> leaders; std::shared_ptr<const std::vector<News>> news;
    std::shared_ptr<const std::vector<Plane>> planes; std::shared_ptr<const SatFrame> sats; std::shared_ptr<const std::vector<Cam>> cams; std::shared_ptr<const std::vector<Quake>> quakes;
    std::shared_ptr<const std::map<std::string, Weather>> weather; std::shared_ptr<const std::vector<Coin>> coins; std::shared_ptr<const std::map<std::string, std::vector<Channel>>> tv; std::shared_ptr<const Social> social;
    std::shared_ptr<const std::vector<Ship>> ships; std::shared_ptr<const std::vector<Airport>> airports; std::shared_ptr<const std::vector<Hazard>> hazards; std::shared_ptr<const std::vector<JpQuake>> jp; std::shared_ptr<const std::vector<Cable>> cables; std::shared_ptr<const solar::Ephem> ephem;
    std::shared_ptr<const std::vector<solar::SmallBody>> small_; std::shared_ptr<const std::vector<Approach>> approaches; std::shared_ptr<const std::vector<Storm>> storms; std::shared_ptr<const std::vector<Ash>> ashes; std::shared_ptr<const std::vector<Volcano>> volcanoes; std::shared_ptr<const std::vector<Train>> trains; std::shared_ptr<const std::vector<Base>> bases;
    void sync() { bases = feeds::bases.get(); ephem = feeds::ephem.get(); small_ = feeds::smallBodies.get(); approaches = feeds::approaches.get(); storms = feeds::storms.get(); ashes = feeds::ashes.get(); volcanoes = feeds::volcanoes.get(); trains = feeds::trains.get(); world = feeds::world.get(); leaders = feeds::leaders.get(); news = feeds::worldNews.get(); planes = feeds::planes.get(); sats = feeds::sats.get(); cams = feeds::cams.get(); quakes = feeds::quakes.get();
        weather = feeds::weather.get(); coins = feeds::coins.get(); tv = feeds::tv.get(); social = feeds::social.get();
        ships = feeds::ships.get(); airports = feeds::airports.get(); hazards = feeds::hazards.get(); jp = feeds::jpQuakes.get(); cables = feeds::cables.get(); }
} D;

static void openUrl(const std::string& u);
static void openLink(const std::string& u, const std::wstring&) { openUrl(u); }
static bool gInApp = true, gWebOn = false; static bool gTvBigNow(), palOpen();      // gWebOn: 中央にウェブ画面を出している
static void openExternal(const std::string& u) {     // 外部データ由来のURLなので http/https 以外は開かない
    if (!gShot && (u.rfind("https://", 0) == 0 || u.rfind("http://", 0) == 0)) ShellExecuteW(gWnd, L"open", W(u).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
static void openUrl(const std::string& u) {
    if (u.rfind("https://", 0) != 0 && u.rfind("http://", 0) != 0) return; if (!gInApp || !web::available()) { openExternal(u); return; }
    static std::wstring dir; if (dir.empty()) { if (gShot) { wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); dir = std::wstring(t) + L"wm_webtest"; } else dir = dataDir() + L"\\web"; } web::open(gWnd, dir, u); gWebOn = true;
}
static void flyTo(double la, double lo, float al) { if (gTab == TSolar) gTab = TOverview; gFly = true; gFLat = la; gFLon = lo; gFAlt = al; gSpin = false; }
static uint32_t argb(uint32_t c, float a) { return (uint32_t)(a * 255) << 24 | c; }
static uint32_t mix(uint32_t a, uint32_t b, float t) { t = std::clamp(t, 0.f, 1.f); uint32_t r = 0; for (int s = 0; s < 24; s += 8) r |= (uint32_t)((a >> s & 255) * (1 - t) + (b >> s & 255) * t) << s; return r; }
static uint32_t tempColor(float t) {
    static const struct { float t; uint32_t c; } k[] = { { -30, 0xB48CFF }, { -10, 0x4DA0FF }, { 5, 0x35E0F2 }, { 18, 0x4DFF88 }, { 28, 0xFFD24D }, { 40, 0xFF4060 } };
    for (int i = 1; i < 6; i++) if (t < k[i].t) return mix(k[i - 1].c, k[i].c, (t - k[i - 1].t) / (k[i].t - k[i - 1].t));
    return k[5].c;
}
static const wchar_t* wmo(int c) {
    if (c == 0) return TR(L"快晴"); if (c <= 2) return TR(L"晴れ"); if (c == 3) return TR(L"曇り"); if (c <= 48) return TR(L"霧"); if (c <= 57) return TR(L"霧雨"); if (c <= 67) return TR(L"雨");
    if (c <= 77) return TR(L"雪"); if (c <= 82) return TR(L"にわか雨"); if (c <= 86) return TR(L"にわか雪"); return TR(L"雷雨");
}
static std::wstring money(double v) { return v >= 1000 ? commas(v) + fmt(L"%.2f", v - std::floor(v)).substr(1) : v >= 1 ? fmt(L"%.3f", v) : v >= 0.01 ? fmt(L"%.5f", v) : fmt(L"%.8f", v); }
static std::wstring big(double v) { if (i18n::code() != "ja") return v >= 1e12 ? fmt(L"%.2fT", v / 1e12) : v >= 1e9 ? fmt(L"%.2fB", v / 1e9) : v >= 1e6 ? fmt(L"%.1fM", v / 1e6) : commas(v); return v >= 1e12 ? fmt(TR(L"%.2f兆"), v / 1e12) : v >= 1e8 ? fmt(TR(L"%.2f億"), v / 1e8) : v >= 1e4 ? fmt(TR(L"%.1f万"), v / 1e4) : commas(v); }

// 検索結果のキャッシュ。データか検索語が変わった時だけ絞り込み直す
struct Filter { const void* src = nullptr; std::wstring q; int extra = -1; std::vector<uint32_t> ix;
    template <class V, class F> const std::vector<uint32_t>& run(const V& v, const std::wstring& query, int ex, F match) {
        if (src == &v && q == query && extra == ex) return ix;
        src = &v; q = query; extra = ex; ix.clear(); std::wstring l = lower(query);
        for (size_t i = 0; i < v.size(); i++) if (match(v[i], l)) ix.push_back((uint32_t)i);
        return ix; } };
static bool contains(const std::wstring& s, const std::wstring& q) { return q.empty() || lower(s).find(q) != std::wstring::npos; }

// ------------------------------------------------------------ 位置計算
// 航空機の動き: 実測値から速度・旋回率・昇降率で現在位置を求め、新しい実測が届いたら表示位置とのずれを約0.7秒で吸収する
struct Motion { double fixT = 0, seen = 0, errT = 0; float la = 0, lo = 0, alt = 0, trk = 0, eLa = 0, eLo = 0, eAlt = 0; std::vector<XMFLOAT4> trail; };
static std::unordered_map<std::string, Motion> gMotion; static std::vector<Motion*> gMv;
static struct { int fixes = 0; double first = 0, last = 0, maxGap = 0; float maxStep = 0; std::string id; } gTrackStat;
static void predict(const Plane& p, double now, float& la, float& lo, float& alt, float& trk) {
    double dt = std::clamp(now - p.t, 0.0, p.ground ? 4.0 : 600.0), a = std::min(dt, 12.0), lat = p.lat, lon = p.lon; trk = p.track + p.turn * (float)a;
    auto go = [&](double m, double deg) { lon += m * sin(deg * kDeg) / (111320 * std::max(0.05, cos(lat * kDeg))); lat = std::clamp(lat + m * cos(deg * kDeg) / 111320, -89.0, 89.0); };
    go(p.speed * a, p.track + p.turn * a / 2); if (dt > a) go(p.speed * (dt - a), trk);
    la = (float)lat; lo = (float)std::remainder(lon, 360.0); alt = std::max(0.f, p.alt + p.vrate * (float)std::min(dt, 20.0));
}
static void updateMotion() {
    static std::shared_ptr<const std::vector<Plane>> src; auto& v = *D.planes; double now = nowSec();
    if (src != D.planes) {
        src = D.planes; gMv.resize(v.size());
        for (size_t i = 0; i < v.size(); i++) { auto& p = v[i]; auto& m = gMotion[p.hex]; gMv[i] = &m; if (m.fixT == p.t) continue; float la, lo, alt, trk; predict(p, now, la, lo, alt, trk);
            if (m.fixT > 0) { float dl = std::remainder(m.lo - lo, 360.f); if (fabsf(m.la - la) < 1 && fabsf(dl) < 1.5f) { m.eLa = m.la - la; m.eLo = dl; m.eAlt = m.alt - alt; } else m.eLa = m.eLo = m.eAlt = 0; m.errT = now; }
            m.fixT = p.t; m.seen = now;
            if (!p.ground) { bool sel = gSel.kind == KPlane && gSel.id == p.hex; auto& q = m.trail; if (q.empty() || hypotf(q.back().x - p.lat, q.back().y - p.lon) > (sel ? 0.003f : 0.02f)) { q.push_back({ p.lat, p.lon, p.alt, 0 }); if (q.size() > (sel ? 1500u : 120u)) q.erase(q.begin(), q.begin() + 20); } } else m.trail.clear();
            if (gSel.kind == KPlane && gSel.id == p.hex) { auto& s = gTrackStat; if (s.id != p.hex) s = { 0, now, now, 0, 0, p.hex }; else { s.fixes++; s.maxGap = std::max(s.maxGap, now - s.last); s.last = now; } } }
        if (gMotion.size() > v.size() + 3000) { std::unordered_map<std::string, bool> live; for (auto& p : v) live[p.hex] = true; std::erase_if(gMotion, [&](auto& e) { return !live.count(e.first); }); }
    }
    for (size_t i = 0; i < v.size(); i++) { auto& m = *gMv[i]; float pa = m.la, po = m.lo; predict(v[i], now, m.la, m.lo, m.alt, m.trk); float k = (float)exp(-(now - m.errT) / 0.7); if (k > 0.002f) { m.la += m.eLa * k; m.lo += m.eLo * k; m.alt += m.eAlt * k; }
        if (gTrackStat.fixes > 1 && gTrackStat.id == v[i].hex) gTrackStat.maxStep = std::max(gTrackStat.maxStep, hypotf(m.la - pa, (m.lo - po) * cosf(pa * (float)kDeg)) * 111.32f); }
}
static void recordTape() {
    static double next = 0; double now = nowSec(); if (now >= next && !D.planes->empty()) { next = now + 10; Tape s; s.t = now; s.v.reserve(D.planes->size()); auto& v = *D.planes; for (size_t i = 0; i < v.size(); i++) if (!v[i].ground && now - v[i].t < 400) s.v.push_back({ (uint32_t)strtoul(v[i].hex.c_str(), nullptr, 16), gMv[i]->la, gMv[i]->lo, (int16_t)std::min(32000.f, gMv[i]->alt), (int16_t)gMv[i]->trk }); std::sort(s.v.begin(), s.v.end(), [](auto& a, auto& b) { return a.id < b.id; }); gTape.push_back(std::move(s)); while (gTape.size() > 361) gTape.pop_front(); }
    if (gReplay && gPlay && !gTape.empty()) { gReplayT += gSpeed * ui::step() / 60.0; if (gReplayT >= gTape.back().t) gReplayT = gTape.front().t; }
}
static void planeNow(const Plane& p, float& la, float& lo) { auto i = gMotion.find(p.hex); if (i == gMotion.end()) { la = p.lat; lo = p.lon; } else { la = i->second.la; lo = i->second.lo; } }
static double airRadius(float la, float lo, float alt) { double g = gGlobe.groundRadius(la, lo); return std::max(g, gGlobe.seaRadius() + std::min(0.0008, gGlobe.alt * 0.001) + alt / 6371000.0 * gGlobe.altitudeScale()); }
static bool planeShown(const Plane& p) { switch (gPlaneKind) { case 1: return p.military; case 2: return p.emergency(); case 3: return p.category == "A7"; case 4: return p.category == "A5" || p.category == "A4"; } return true; }
static void shipNow(const Ship& s, float& la, float& lo) { double m = s.sog * 0.514444 * std::clamp(nowSec() - s.t, 0.0, 300.0); la = (float)(s.lat + m * cos(s.cog * kDeg) / 111320); lo = (float)(s.lon + m * sin(s.cog * kDeg) / (111320 * std::max(0.05, cos(s.lat * kDeg)))); }
static XMFLOAT3 heading3(float la, float lo, float deg) { double t = deg * kDeg, o = lo * kDeg, l = la * kDeg; return { (float)(-sin(o) * sin(t) - sin(l) * cos(o) * cos(t)), (float)(cos(l) * cos(t)), (float)(-cos(o) * sin(t) + sin(l) * sin(o) * cos(t)) }; }
static XMFLOAT3 satPos(const SatState& s) { float dt = (float)std::min(3.0, nowSec() - D.sats->t); return { s.p[0] + s.v[0] * dt, s.p[1] + s.v[1] * dt, s.p[2] + s.v[2] * dt }; }
static XMFLOAT3 gSunDir{ 1, 0, 0 };
// 衛星の姿勢: Z を地球へ、X を進行方向へ向ける。地球の影に入ると暗くする
static float closeAlt(const std::wstring& n) { int m = satModelFor(n, 7); return m == ModelIss || m == ModelTiangong ? 0.0175f : 0.011f; }      // 間近で見るときの距離
static ModelDraw satModel(const Sat& s, const SatState& q, const XMFLOAT3& p, double scale) {
    ModelDraw m; m.id = satModelFor(s.name, s.kind); m.c = { p.x, p.y, p.z }; m.scale = scale; XMVECTOR P = XMLoadFloat3(&p), Z = XMVectorNegate(XMVector3Normalize(P)), vv = XMVectorSet(q.v[0] - 7.2921e-5f * -p.z, q.v[1], q.v[2] - 7.2921e-5f * p.x, 0);      // 地球の自転分を戻して、慣性系での進行方向にする
    XMVECTOR Y = XMVector3Cross(Z, vv); if (XMVectorGetX(XMVector3Length(Y)) < 1e-9f) Y = XMVectorSet(0, 1, 0, 0); Y = XMVector3Normalize(Y); XMStoreFloat3(&m.x, XMVector3Cross(Y, Z)); XMStoreFloat3(&m.y, Y); XMStoreFloat3(&m.z, Z); m.sun = gSunDir;
    XMVECTOR S = XMLoadFloat3(&gSunDir); float along = XMVectorGetX(XMVector3Dot(P, S)), side = XMVectorGetX(XMVector3Length(XMVectorSubtract(P, XMVectorScale(S, along)))); m.lit = along > 0 ? 1.f : std::clamp((side - 0.985f) / 0.03f, 0.f, 1.f); float r = XMVectorGetX(XMVector3Length(P)); m.shine = std::clamp(along / r + 0.2f, 0.f, 1.f) * std::min(1.f, 0.9f / (r * r)); return m;
}
static void latLon(const XMFLOAT3& p, float& la, float& lo, float& altKm) {
    Vec3d e{ p.x * 6378.137, -p.z * 6378.137, p.y * 6378.137 }; double a, b, c; ecefToGeodetic(e, a, b, c); la = (float)a; lo = (float)b; altKm = (float)c;
}
static const Plane* findPlane(const std::string& id) { for (auto& p : *D.planes) if (p.hex == id) return &p; return nullptr; }
static int findSat(const std::string& id) { if (!D.sats->sats) return -1; int n = atoi(id.c_str()); auto& v = *D.sats->sats; for (size_t i = 0; i < v.size(); i++) if (v[i].id == n) return (int)i; return -1; }
static const Ship* findShip(const std::string& id) { int n = atoi(id.c_str()); for (auto& s : *D.ships) if (s.mmsi == n) return &s; return nullptr; }
static const Airport* findAirport(const std::string& id) { for (auto& a : *D.airports) if (a.icao == id) return &a; return nullptr; }
static const Hazard* findHazard(const std::string& id) { for (auto& h : *D.hazards) if (h.id == id) return &h; return nullptr; }
static const Base* findBase(const std::string& id) { for (auto& b : *D.bases) if (b.id == id) return &b; return nullptr; }
static const wchar_t* const kBaseKinds[] = { L"すべて", L"陸上の基地", L"航空基地", L"海軍基地", L"兵舎・駐屯地", L"レーダー・ミサイル", L"司令部・中枢", L"核・研究施設", L"試験場・演習場", L"情報・地下施設" }; static const uint32_t kBaseCol[] = { 0xC8E04D, 0x60A5FA, 0x22D3EE, 0xD6B98C, 0xFB7185, 0xFFFFFF, 0xFACC15, 0xFB923C, 0xC084FC }; constexpr int kBaseN = 9;
static std::wstring baseName(const Base& b) { auto& n = i18n::code() == "ja" && !b.nameJa.empty() ? b.nameJa : !b.nameEn.empty() ? b.nameEn : b.name; return n.empty() ? std::wstring(TR(L"名称の登録がない施設")) : n; }
static bool baseShown(const Base& b) { return (!gBaseKind || b.kind == gBaseKind - 1) && (gBaseIso.empty() || b.iso == gBaseIso || b.op == gBaseIso); }
static const Train* findTrain(const std::string& id) { for (auto& t : *D.trains) if (t.id == id) return &t; return nullptr; }
// 観測点と予報点の間を補って、今の台風の中心を求める
static void stormNow(const Storm& s, float& la, float& lo) { la = s.lat; lo = s.lon; double now = nowSec(); const StormPoint* a = nullptr; for (auto& p : s.points) { if (p.t > now && a && p.t > a->t) { float k = (float)((now - a->t) / (p.t - a->t)); la = a->lat + (p.lat - a->lat) * k; lo = a->lon + std::remainder(p.lon - a->lon, 360.f) * k; return; } if (p.t <= now) a = &p; } }
static const Cam* findCam(const std::string& id) { for (auto& c : *D.cams) if (c.id == id) return &c; return nullptr; }

// ------------------------------------------------------------ 月・惑星・探査機
using solar::operator+; using solar::operator-; using solar::operator*;
struct Space { int id, center; const wchar_t* name; uint32_t color; double radius; bool ok, real; Vec3d p, v; int kind = 0; const solar::SmallBody* sb = nullptr; };      // 太陽中心の黄道座標[km]。real = JPL の値。kind: 0 太陽・惑星・月 1 探査機 2 惑星の衛星 3 彗星 4 小惑星
static const wchar_t* keepName(const std::wstring& s) { static std::set<std::wstring> k; return k.insert(s).first->c_str(); }
static std::vector<Space> gSpace; static double gSpaceT = 0;
static std::string gSpFocus = "10"; static double gSpDist = 2.2e10, gSpDistTo = 1.35e10; static float gSpYaw = -70, gSpYawTo = -60, gSpPitch = 20, gSpPitchTo = 32; static Vec3d gSpShift; static bool gSpOrbit = true, gSpProbe = true, gSpName = true, gSpSmall = true;
struct SpLabel { float x, y; std::wstring s; uint32_t c; int rank; }; static std::vector<SpLabel> gSpLabels;
static bool solarOn() { return gTab == TSolar; }
static bool narrow() { return gView.w < 560 && !solarOn(); }        // 小さい窓では、下の操作部を5列に組み替える
static float hudUp() { return narrow() ? 52.f : 0.f; }
static void updateSpace() {
    gSpaceT = nowSec(); gSpace.clear(); auto& e = *D.ephem; auto real = [&](int id) { auto i = e.find(id); Vec3d a, b; return i != e.end() && i->second->at(gSpaceT, a, b); };
    for (int i = 0; i < solar::BodyCount; i++) { auto& b = solar::kBody[i]; Space s{ b.id, i == solar::Moon ? 399 : 10, b.name, b.color, b.radius, true, i == solar::Sun || real(b.id) }; solar::bodyAt(e, i, gSpaceT, s.p, s.v); gSpace.push_back(s); }
    for (auto& q : solar::kProbes) { Space s{ q.id, q.center, q.name, Cyan, 0, false, true }; s.kind = 1; s.ok = solar::posOf(e, q.id, gSpaceT, s.p, s.v); gSpace.push_back(s); }
    for (auto& m : solar::kMoons) { Space s{ m.id, m.center, m.name, m.color, m.radius, false, true }; s.kind = 2; s.ok = solar::posOf(e, m.id, gSpaceT, s.p, s.v); gSpace.push_back(s); }
    for (auto& b : *D.small_) { Space s{ b.id, 10, keepName(b.name), b.comet ? 0x7CF5D0u : 0xD6B98Cu, 0, true, true }; s.kind = b.comet ? 3 : 4; s.sb = &b; b.at(gSpaceT, s.p, s.v); gSpace.push_back(s); }
}
static const Space* findSpace(const std::string& id) { int n = atoi(id.c_str()); for (auto& s : gSpace) if (s.id == n) return &s; return nullptr; }
static const Space& earth() { return gSpace[solar::Earth]; }
static std::wstring spDist(double km) { return km < 1e8 ? commas(km) + L" km" : fmt(L"%.4f AU", km / solar::kAu); }
static std::wstring lightTime(double km) { double s = km / solar::kLight; return s < 60 ? fmt(TR(L"%.2f 秒"), s) : s < 3600 ? fmt(TR(L"%d分%02d秒"), (int)(s / 60), (int)fmod(s, 60)) : fmt(TR(L"%d時間%02d分"), (int)(s / 3600), (int)fmod(s / 60, 60)); }
static double moonElong() { Vec3d m = gSpace[solar::Moon].p - earth().p, s = earth().p * -1; return std::fmod((atan2(m.y, m.x) - atan2(s.y, s.x)) / kDeg + 720, 360); }      // 太陽から月までの黄経の差。0=新月 180=満月
static bool nearEarth(const Space& s) { return s.ok && s.id != 399 && solar::len(s.p - earth().p) < 3e6; }
static XMFLOAT3 globeOf(const Space& s) { Vec3d g = solar::toGlobe(s.p - earth().p, gSpaceT); return { (float)g.x, (float)g.y, (float)g.z }; }
static double spMinDist(const Space& s) { if (s.radius) return s.radius * 1.25; int b = solar::bodyIndex(s.center); return b > 0 && solar::len(s.p - gSpace[b].p) < solar::kBody[b].radius * 20 ? solar::kBody[b].radius * 2.5 : 3000; }
static void focusSpace(const std::string& id, double dist = 0) {
    auto *s = findSpace(id), *o = findSpace(gSpFocus); if (!s || !s->ok) return; if (o && o->ok) gSpShift = o->p + gSpShift - s->p; gSpFocus = id; int b = solar::bodyIndex(s->center); double c = b >= 0 ? solar::len(s->p - gSpace[b].p) : 0;
    gSpDistTo = dist ? dist : s->id == 10 ? 9e6 : s->radius ? s->radius * (s->id == 699 ? 9 : 5) : s->center == 10 ? c * 2.4 : std::max(solar::kBody[b].radius * 6, c * 2.6);
    if (s->id != 10) { gSpYawTo = (float)(atan2(s->p.y, s->p.x) / kDeg) + (s->radius || s->center != 10 ? 35 : 12); gSpYaw = gSpYawTo + std::remainder(gSpYaw - gSpYawTo, 360.f); gSpPitchTo = s->id == 699 ? 18.f : s->radius || s->center != 10 ? 10.f : 8 - (float)(asin(s->p.z / solar::len(s->p)) / kDeg); }      // 遠い探査機は、背景に太陽が入る向きから見る
    else gSpPitchTo = 32;
}
static Vec3d spDir() { double y = gSpYaw * kDeg, p = gSpPitch * kDeg; return { cos(p) * cos(y), cos(p) * sin(y), -sin(p) }; }      // 視線の向き
static Vec3d spEye() { auto* s = findSpace(gSpFocus); return (s ? s->p : Vec3d{}) + gSpShift - spDir() * gSpDist; }
static void applyCamera(RECT view) {
    if (!solarOn()) { gGlobe.updateCamera(view); return; } Vec3d e = spEye(); double c = gSpDist; for (auto& s : gSpace) if (s.radius) c = std::min(c, solar::len(s.p - e) - s.radius); gGlobe.updateSpaceCamera(view, spDir(), std::max(1.0, c));
}

static void select(Picked p, bool fly) {
    if (!(p == gSel)) gFollow = gChase = false;
    gSel = p; if (!fly) return;
    float la, lo, al;
    if (p.kind == KPlane) { if (auto* x = findPlane(p.id)) { planeNow(*x, la, lo); flyTo(la, lo, 0.35f); gFollow = true; } }
    else if (p.kind == KSat) { int i = findSat(p.id); if (i >= 0 && D.sats->s[i].ok) { latLon(satPos(D.sats->s[i]), la, lo, al); flyTo(la, lo, std::clamp(al / 6371 * 1.6f + 0.9f, 1.2f, 120.f)); gFollow = true; } }
    else if (p.kind == KCam) { if (auto* c = findCam(p.id)) flyTo(c->lat, c->lon, 0.0005f); }
    else if (p.kind == KCity) { gIso = p.id; if (auto* c = D.world->find(p.id)) flyTo(c->lat, c->lon, 1.1f); }
    else if (p.kind == KQuake) { for (auto& q : *D.quakes) if (q.url == p.id) flyTo(q.lat, q.lon, 0.7f); }
    else if (p.kind == KShip) { if (auto* s = findShip(p.id)) { shipNow(*s, la, lo); flyTo(la, lo, 0.06f); } }
    else if (p.kind == KAirport) { if (auto* a = findAirport(p.id)) flyTo(a->lat, a->lon, 0.12f); }
    else if (p.kind == KHazard) { if (auto* h = findHazard(p.id)) flyTo(h->lat, h->lon, 0.5f); }
    else if (p.kind == KTrain) { if (auto* t = findTrain(p.id)) flyTo(t->lat, t->lon, 0.02f); }
    else if (p.kind == KBase) { if (auto* b = findBase(p.id)) flyTo(b->lat, b->lon, 0.003f); }
    else if (p.kind == KStorm) { for (auto& s : *D.storms) if (s.id == p.id) { stormNow(s, la, lo); flyTo(la, lo, 0.75f); } }
    else if (p.kind == KAsh) { for (auto& a : *D.ashes) if (U8(a.id) == p.id) flyTo(a.lat, a.lon, 0.35f); }
    else if (p.kind == KSpace) { auto* s = findSpace(p.id); if (!s) return; if (solarOn() || !nearEarth(*s)) { gTab = TSolar; focusSpace(p.id); } else { latLon(globeOf(*s), la, lo, al); flyTo(la * 0.6, lo + 28, std::clamp(al / 6371 * 3.3f, 2.f, Globe::kMaxAlt)); } }      // 横から見て、地球との距離が分かるようにする
    else if (p.kind == KPlace) { gSel = {}; double a, b; float h, t, d; if (sscanf_s(p.id.c_str(), "%lf,%lf,%f,%f,%f", &a, &b, &h, &t, &d) == 5 && fabs(a) <= 90 && fabs(b) <= 180) { flyTo(a, b, std::clamp(h, Globe::kMinAlt, Globe::kMaxAlt)); gGlobe.tilt = std::clamp(t, 0.f, 84.f); gGlobe.heading = std::remainder(d, 360.f); } }
}
static uint32_t hazardColor(const std::string& k) { return k == "wildfires" ? 0xFF7A30 : k == "volcanoes" ? Red : k == "severeStorms" ? Violet : k == "seaLakeIce" ? Blue : k == "floods" ? 0x3D8BFF : Amber; }
static const wchar_t* hazardName(const std::string& k) { return k == "wildfires" ? TR(L"山火事") : k == "volcanoes" ? TR(L"火山") : k == "severeStorms" ? TR(L"暴風雨") : k == "seaLakeIce" ? TR(L"氷山・海氷") : k == "floods" ? TR(L"洪水") : k == "earthquakes" ? TR(L"地震") : k == "landslides" ? TR(L"土砂災害") : k == "drought" ? TR(L"干ばつ") : k == "dustHaze" ? TR(L"砂塵") : TR(L"その他"); }
static uint32_t shipColor(int t) { return t >= 80 && t < 90 ? Red : t >= 70 && t < 80 ? Green : t >= 60 && t < 70 ? Blue : t == 30 ? Amber : t >= 50 && t < 60 ? Violet : 0xB8D8D4; }
static const wchar_t* shipName(int t) { return t >= 80 && t < 90 ? TR(L"タンカー") : t >= 70 && t < 80 ? TR(L"貨物船") : t >= 60 && t < 70 ? TR(L"旅客船") : t == 30 ? TR(L"漁船") : t == 52 ? TR(L"タグボート") : t == 50 ? TR(L"水先船") : t == 35 ? TR(L"軍艦") : t == 36 || t == 37 ? TR(L"ヨット・レジャー") : t >= 40 && t < 50 ? TR(L"高速船") : TR(L"その他"); }

static void buildScene() {
    gPts.clear(); gIds.clear(); gLines.clear(); gSpLabels.clear(); gGlobe.models.clear();
    float s = gDpi / 96, zoom = std::clamp((2.5f - gGlobe.alt) / 2.4f, 0.f, 1.f);
    auto add = [&](XMFLOAT3 p, float size, uint32_t c, GlobeShape shape, Picked id, XMFLOAT3 dir = { 0, 1, 0 }) { gPts.push_back({ p, size * s, dir, c, (float)shape }); gIds.push_back(std::move(id)); };
    if (gLQuake) for (auto& q : *D.quakes) {
        float age = (float)std::clamp((nowSec() - q.t) / 86400, 0.0, 1.0), sz = 6 + (q.mag - 2) * 5; XMFLOAT3 p = globePos(q.lat, q.lon, gGlobe.groundRadius(q.lat, q.lon));
        float pulse = fmodf(ui::time() * 0.6f + q.lat, 1); add(p, sz, argb(mix(Red, Amber, age), 0.85f), ShapeDot, { KQuake, q.url }); add(p, sz * (1 + pulse * 2), argb(Red, 0.6f * (1 - pulse)), ShapeRing, {});
    }
    if (gLTemp) for (auto& c : D.world->list) { auto w = D.weather->find(c.iso2); if (w != D.weather->end()) add(globePos(c.lat, c.lon, gGlobe.groundRadius(c.lat, c.lon)), 16, argb(tempColor(w->second.temp), 0.95f), ShapeDot, { KCity, c.iso2 }); }
    if (gLCam) {        // 数が多いので、見えている側だけを描く
        static std::shared_ptr<const std::vector<Cam>> src; static std::vector<XMFLOAT3> dir; if (src != D.cams) { src = D.cams; dir.clear(); for (auto& c : *src) dir.push_back(globePos(c.lat, c.lon)); }
        XMFLOAT3 e = globePos(gGlobe.lat, gGlobe.lon); float lim = (float)cos(std::min(3.0, acos(1 / (1.0 + gGlobe.alt)) + 0.05));
        for (size_t i = 0; i < dir.size(); i++) { auto& d = dir[i]; if (d.x * e.x + d.y * e.y + d.z * e.z < lim) continue; auto& c = (*src)[i]; bool v = !c.stream.empty(); add(globePos(c.lat, c.lon, gGlobe.groundRadius(c.lat, c.lon)), 4 + zoom * zoom * 10, argb(v ? 0xE879F9 : Violet, 0.5f + zoom * 0.45f), ShapeSquare, { KCam, c.id }); }
    }
    auto seg = [&](XMFLOAT3 a, XMFLOAT3 b, uint32_t c) { gLines.push_back({ a, c }); gLines.push_back({ b, c }); };
    if (gLHazard) for (auto& h : *D.hazards) { add(globePos(h.lat, h.lon, gGlobe.groundRadius(h.lat, h.lon)), 12 + zoom * 10, argb(hazardColor(h.kind), 0.9f), ShapeTriangle, { KHazard, h.id }); }
    auto poly = [&](const std::vector<std::pair<float, float>>& p, double rr, uint32_t c, bool close, bool dash = false) { if (p.size() < 2) return; size_t n = p.size(); XMFLOAT3 pv = globePos(p[0].second, p[0].first, rr); int q = 0;      // (経度, 緯度) の列を地表に沿う線にする
        for (size_t i = 1; i < n + close; i++) { auto &a = p[i - 1], &b = p[i % n]; float dl = std::remainder(b.first - a.first, 360.f), dm = b.second - a.second; int k = std::max(1, (int)(std::max(fabsf(dl), fabsf(dm)) / (dash ? 0.4f : 2.f))); for (int j = 1; j <= k; j++) { float t = (float)j / k; XMFLOAT3 w = globePos(a.second + dm * t, a.first + dl * t, rr); if (!dash || q++ % 2 == 0) seg(pv, w, c); pv = w; } } };
    auto tag = [&](const XMFLOAT3& p, const std::wstring& t, uint32_t c, int rank) { float x, y; if (gGlobe.project(p, x, y)) gSpLabels.push_back({ x / s + 12, y / s - 12, t, c, rank }); };
    if (gLStorm) {
        static const uint32_t zc[] = { 0x67E8F9, Amber, Red }; double now = nowSec(), lift = 1.004;
        for (auto& x : *D.storms) { bool sel = gSel.kind == KStorm && gSel.id == x.id; Picked id{ KStorm, x.id }; float la, lo; stormNow(x, la, lo); double best = 1e18; for (auto& z : x.zones) best = std::min(best, fabs(z.t - now)); for (auto& z : x.zones) { bool cur = fabs(z.t - now) < best + 1; if (cur || sel) poly(z.ring, lift, argb(zc[std::clamp(z.level, 0, 2)], cur ? 0.95f : 0.28f), true); } poly(x.cone, lift, argb(White, 0.35f), true);
            std::vector<std::pair<float, float>> a, b; for (auto& p : x.points) { if (!p.forecast) a.push_back({ p.lon, p.lat }); else { if (b.empty() && !a.empty()) b.push_back(a.back()); b.push_back({ p.lon, p.lat }); } } poly(a, lift, argb(Amber, 0.9f), false); poly(b, lift, argb(White, 0.95f), false, true);
            for (auto& p : x.points) { XMFLOAT3 q = globePos(p.lat, p.lon, lift); add(q, p.forecast ? 9.f : 6.f, argb(p.forecast ? White : Amber, 0.95f), ShapeDot, id); if (p.forecast && p.t > now && gGlobe.alt < 1.6f) tag(q, clockText(p.t, true, true).substr(5, 11), White, 3); }
            XMFLOAT3 c = globePos(la, lo, lift); float pu = fmodf(ui::time() * 0.5f, 1); add(c, 22, argb(Red, 0.95f), ShapeDot, id); add(c, 30 + 30 * pu, argb(Red, 1 - pu), ShapeRing, {}); tag(c, x.name, Red, 0); }
        for (auto& x : *D.ashes) { bool sel = gSel.kind == KAsh && gSel.id == U8(x.id); double rr = 1.002 + x.topFt * 0.3048 / 6371000 * 2; poly(x.ring, rr, argb(0xF97316, sel ? 1.f : 0.75f), true); if (sel || gGlobe.alt < 0.6f) for (auto& p : x.ring) seg(globePos(p.second, p.first, 1.0005), globePos(p.second, p.first, rr), argb(0xF97316, 0.35f)); XMFLOAT3 q = globePos(x.lat, x.lon, rr); add(q, 13 + zoom * 8, argb(0xF97316, 0.95f), ShapeTriangle, { KAsh, U8(x.id) }); if (sel || gGlobe.alt < 1) tag(q, x.name, 0xF97316, sel ? 0 : 2); }
        if (gGlobe.alt < 2.5f) for (auto& x : *D.volcanoes) { XMFLOAT3 q = globePos(x.lat, x.lon, gGlobe.groundRadius(x.lat, x.lon)); add(q, 12 + zoom * 8, argb(x.color == "RED" ? Red : x.color == "ORANGE" ? 0xF97316 : Amber, 0.9f), ShapeTriangle, {}); if (gGlobe.alt < 1) tag(q, x.name, Amber, 2); }
    }
    if (gLBase) {       // カメラと同じく、見えている側だけを描く
        static std::shared_ptr<const std::vector<Base>> src; static std::vector<XMFLOAT3> dir; if (src != D.bases) { src = D.bases; dir.clear(); for (auto& b : *src) dir.push_back(globePos(b.lat, b.lon)); }
        XMFLOAT3 e = globePos(gGlobe.lat, gGlobe.lon); float lim = (float)cos(std::min(3.0, acos(1 / (1.0 + gGlobe.alt)) + 0.05)); bool few = !gBaseIso.empty();
        for (size_t i = 0; i < dir.size(); i++) { auto& b = (*src)[i]; bool sel = gSel.kind == KBase && gSel.id == b.id; auto& q = dir[i]; if ((!sel && !baseShown(b)) || q.x * e.x + q.y * e.y + q.z * e.z < lim) continue; XMFLOAT3 p = globePos(b.lat, b.lon, gGlobe.groundRadius(b.lat, b.lon)); uint32_t c = kBaseCol[b.kind];
            add(p, (few ? 6.5f : 4.5f) + zoom * zoom * 9, argb(c, b.sure() ? 0.95f : 0.5f), ShapeTriangle, { KBase, b.id }); if (sel) add(p, 36, argb(White, 1), ShapeRing, {}); if (sel || gGlobe.alt < 0.06f) tag(p, baseName(b), c, sel ? 0 : 3); }
    } else if (gSel.kind == KBase) if (auto* b = findBase(gSel.id)) add(globePos(b->lat, b->lon, gGlobe.groundRadius(b->lat, b->lon)), 36, argb(White, 1), ShapeRing, {});
    if (gLTrain) for (auto& t : *D.trains) { bool sel = gSel.kind == KTrain && gSel.id == t.id; XMFLOAT3 q = globePos(t.lat, t.lon, gGlobe.groundRadius(t.lat, t.lon)); bool dir = gGlobe.alt < 0.25f && t.heading >= 0 && t.speed > 2; add(q, dir ? 15.f : 5 + zoom * 5, argb(0xA3E635, 0.95f), dir ? ShapeShip : ShapeDot, { KTrain, t.id }, dir ? heading3(t.lat, t.lon, t.heading) : XMFLOAT3{ 0, 1, 0 }); if (sel) add(q, 36, argb(White, 1), ShapeRing, {}); if (sel || gGlobe.alt < 0.02f) tag(q, t.name, 0xA3E635, sel ? 0 : 4); }
    if (gLAurora && gGlobe.alt > 0.05f) { auto a = feeds::aurora.get(); for (auto& x : *a) add(globePos(x.lat, x.lon, 1 + 110 / 6371.0), std::clamp(16 / std::max(0.35f, gGlobe.alt), 7.f, 34.f), argb(mix(Green, 0xF43F9E, (x.p - 40) / 50), std::clamp(x.p / 90, 0.10f, 0.6f)), ShapeDot, {}); }
    for (size_t i = 0; i < gMeas.size(); i++) { auto& b = gMeas[i]; double g = gGlobe.groundRadius(b.first, b.second); add(globePos(b.first, b.second, g), 15, argb(Amber, 1), ShapeDot, {}); size_t from = i ? i - 1 : gMeas.size() - 1; if (!i && (!gMeasArea || gMeas.size() < 3)) continue; auto& a = gMeas[from];
        double km = feeds::groundKm(a.first, a.second, b.first, b.second), w = km / kEarthKm; if (w < 1e-9) continue; XMFLOAT3 p = globePos(a.first, a.second), q = globePos(b.first, b.second); int n = std::clamp((int)(km / 40), 24, 200); XMFLOAT3 pv{};
        for (int k = 0; k <= n; k++) { double s1 = sin((1 - (double)k / n) * w) / sin(w), s2 = sin((double)k / n * w) / sin(w), x = p.x * s1 + q.x * s2, y = p.y * s1 + q.y * s2, z = p.z * s1 + q.z * s2, la = asin(std::clamp(y / std::sqrt(x * x + y * y + z * z), -1.0, 1.0)) / kDeg, lo = atan2(-z, x) / kDeg;
            XMFLOAT3 c = globePos(la, lo, gGlobe.groundRadius(la, lo) + gGlobe.alt * 0.002); if (k) { gLines.push_back({ pv, argb(Amber, 1) }); gLines.push_back({ c, argb(Amber, 1) }); } pv = c; } }
    if (gLShip) for (auto& p : *D.ships) { float la, lo; shipNow(p, la, lo); if (gGlobe.alt > 0.25f || p.sog < 0.3f) add(globePos(la, lo, gGlobe.seaRadius()), 3.5f + zoom * 4, argb(shipColor(p.type), 0.8f), ShapeDot, { KShip, std::to_string(p.mmsi) }); else add(globePos(la, lo, gGlobe.seaRadius()), 17, argb(shipColor(p.type), 0.95f), ShapeShip, { KShip, std::to_string(p.mmsi) }, heading3(la, lo, p.cog)); }
    if (gLAirport) for (auto& a : *D.airports) if (gGlobe.alt < (a.large ? 1.6f : 0.35f)) add(globePos(a.lat, a.lon, gGlobe.groundRadius(a.lat, a.lon)), a.large ? 10.f : 7.f, argb(a.large ? White : Dim, 0.8f), ShapeSquare, { KAirport, a.icao });
    if (gReplay && !gTape.empty()) {       // 記録した2つの時点の間を補間して再生する
        size_t k = 0; while (k + 1 < gTape.size() && gTape[k + 1].t <= gReplayT) k++; auto &A = gTape[k], &B = gTape[std::min(k + 1, gTape.size() - 1)]; float u = B.t > A.t ? (float)std::clamp((gReplayT - A.t) / (B.t - A.t), 0.0, 1.0) : 0; size_t j = 0;
        for (auto& a : A.v) { while (j < B.v.size() && B.v[j].id < a.id) j++; float la = a.la, lo = a.lo, al = a.alt; if (j < B.v.size() && B.v[j].id == a.id) { auto& b = B.v[j]; la += (b.la - la) * u; lo += std::remainder(b.lo - a.lo, 360.f) * u; al += (b.alt - al) * u; } else if (&A != &B && u > 0.5f) continue; add(globePos(la, lo, airRadius(la, lo, al)), 7.5f + zoom * 16.5f, argb(mix(Amber, Violet, al / 11000), 0.9f), ShapePlane, {}, heading3(la, lo, a.trk)); }
    } else if (gLPlane) { double now = nowSec(); auto& v = *D.planes; bool tails = gLTrail && gGlobe.alt < 1.6f;
        for (size_t i = 0; i < v.size(); i++) { auto& p = v[i]; auto& m = *gMv[i]; bool sel = gSel.kind == KPlane && gSel.id == p.hex; if (!sel && ((p.ground && gGlobe.alt > 0.15f) || !planeShown(p))) continue; if (sel && gChase) continue;
            XMFLOAT3 a = globePos(m.la, m.lo, airRadius(m.la, m.lo, m.alt)); double age = now - p.t; bool em = p.emergency();
            uint32_t c = em ? Red : p.military ? 0xC8E04D : mix(Amber, Cyan, m.alt / 11000); if (gGlobe.alt < 0.8f) c = mix(White, c, (float)((now - m.seen) / 0.35));      // 実測が届いた瞬間に光る
            add(a, 7.5f + zoom * 16.5f, argb(c, age < 30 ? 0.97f : age < 150 ? 0.6f : 0.38f), ShapePlane, { KPlane, p.hex }, heading3(m.la, m.lo, m.trk));
            if (em) add(a, 26 + 14 * fmodf(ui::time(), 1), argb(Red, 1 - fmodf(ui::time(), 1)), ShapeRing, {});
            if (tails && !sel && m.trail.size() > 1) { float x, y; if (!gGlobe.project(a, x, y)) continue; size_t n = m.trail.size(), b = n > 40 ? n - 40 : 0; XMFLOAT3 pv{}; for (size_t k = b; k < n; k++) { auto& q = m.trail[k]; XMFLOAT3 w = globePos(q.x, q.y, airRadius(q.x, q.y, q.z)); if (k > b) seg(pv, w, argb(c, 0.5f * (k - b) / (n - b))); pv = w; } seg(pv, a, argb(c, 0.5f)); } } }
    if (gLSat && D.sats->sats) {
        static const uint32_t col[8] = { White, 0xFFFFFF, 0x7FB4FF, Amber, Green, Red, Violet, 0x9FD8D0 }; auto& v = *D.sats->sats;
        { double a, b; subSolar(nowSec(), a, b); gSunDir = globePos(a, b); } const int chosen = gSel.kind == KSat ? atoi(gSel.id.c_str()) : 0; const float px = (float)gGlobe.pxScale(); const Vec3d eye = gGlobe.eye(); const float reach = 0.0032f * px / (5.5f * s); std::vector<std::pair<float, size_t>> close;
        for (size_t i = 0; i < v.size(); i++) { if (!D.sats->s[i].ok || (gSatKind && v[i].kind != gSatKind && v[i].id != chosen)) continue;
            bool man = v[i].kind == 1, sel = v[i].id == chosen; XMFLOAT3 at = satPos(D.sats->s[i]); float dx = (float)(at.x - eye.x), dy = (float)(at.y - eye.y), dz = (float)(at.z - eye.z), d2 = dx * dx + dy * dy + dz * dz, sx, sy;
            if (man && !sel) { if (gChase && gSel.kind == KSat && fabs(std::sqrt(d2) - gGlobe.alt) < 0.004) continue; auto& nm = v[i].name; if ((nm.rfind(L"ISS (", 0) == 0 && nm != L"ISS (ZARYA)") || (nm.rfind(L"CSS (", 0) == 0 && nm != L"CSS (TIANHE)")) continue; }      // 1つの宇宙ステーションに複数の番号がある
            if ((sel || man || d2 < reach * reach) && gGlobe.project(at, sx, sy)) { if (sel || man) gGlobe.models.push_back(satModel(v[i], D.sats->s[i], at, gChase && sel ? 0.0032 : std::max(0.0032, std::sqrt(d2) * (sel ? 30.0 : satModelFor(v[i].name, 1) == ModelCapsule ? 9.0 : 17.0) * s / px))); else close.push_back({ d2, i }); if (sel || man) { if (!gChase || !sel) add(at, man ? 15.f : 8.f, argb(White, 0), ShapeDot, { KSat, std::to_string(v[i].id) }); continue; } }
            add(at, man ? 15.f : gSatKind ? 7.f : 4.2f, argb(col[v[i].kind], man ? 1.f : gSatKind ? 0.95f : 0.6f), man ? ShapeCross : ShapeDot, { KSat, std::to_string(v[i].id) }); }
        if (close.size() > 150) { std::nth_element(close.begin(), close.begin() + 150, close.end()); close.resize(150); } for (auto& c : close) gGlobe.models.push_back(satModel(v[c.second], D.sats->s[c.second], satPos(D.sats->s[c.second]), 0.0032));
    }
    // 選択対象の強調と航跡・軌道
    auto arc = [&](const Airport& f, float la, float lo, uint32_t c, bool dash) {      // 大圏航路
        XMFLOAT3 a = globePos(f.lat, f.lon), b = globePos(la, lo); float d = acosf(std::clamp(a.x * b.x + a.y * b.y + a.z * b.z, -1.f, 1.f)); if (d < 1e-4f) return; int n = std::max(8, (int)(d * 120)); XMFLOAT3 pv{};
        for (int i = 0; i <= n; i++) { float s1 = sinf((1 - (float)i / n) * d) / sinf(d), s2 = sinf((float)i / n * d) / sinf(d); float r = (float)(1 + std::min(0.003, gGlobe.alt * 0.02)) + 9000 / 6371000.f * (float)gGlobe.altitudeScale() * sinf((float)i / n * 3.14159f); XMFLOAT3 w{ (a.x * s1 + b.x * s2) * r, (a.y * s1 + b.y * s2) * r, (a.z * s1 + b.z * s2) * r }; if (i && (!dash || i % 2)) seg(pv, w, c); pv = w; } };
    if (gSel.kind == KPlane) if (auto* p = findPlane(gSel.id)) { auto& m = gMotion[p->hex]; XMFLOAT3 a = globePos(m.la, m.lo, airRadius(m.la, m.lo, m.alt)); if (!gChase) add(a, 44, argb(White, 1), ShapeRing, {}); seg(a, globePos(m.la, m.lo, gGlobe.groundRadius(m.la, m.lo)), argb(White, 0.5f));
        XMFLOAT3 pv = a; for (size_t i = m.trail.size(); i-- > 0;) { auto& q = m.trail[i]; XMFLOAT3 w = globePos(q.x, q.y, airRadius(q.x, q.y, q.z)); seg(pv, w, argb(Amber, 0.95f)); pv = w; }
        bool busy; auto r = feeds::route(U8(p->callsign), busy); if (r && feeds::routeFits(*r, m.la, m.lo)) { arc(r->from, m.la, m.lo, argb(Green, 0.55f), false); arc(r->to, m.la, m.lo, argb(White, 0.75f), true); for (auto* q : { &r->from, &r->to }) add(globePos(q->lat, q->lon, gGlobe.groundRadius(q->lat, q->lon)), 14, argb(Green, 1), ShapeSquare, { KAirport, q->icao }); }
        if (gChase && gSel.kind == KPlane) {       // 機体のワイヤーフレーム
            XMVECTOR U = XMVector3Normalize(XMLoadFloat3(&a)); XMFLOAT3 h = heading3(m.la, m.lo, m.trk); XMVECTOR F = XMLoadFloat3(&h), R = XMVector3Cross(F, U); float roll = std::clamp(atanf(p->speed * p->turn * (float)kDeg / 9.8f), -0.6f, 0.6f), pit = std::clamp(p->vrate / std::max(30.f, p->speed), -0.3f, 0.3f), k = gGlobe.alt * 0.16f;
            XMVECTOR R2 = XMVectorSubtract(XMVectorScale(R, cosf(roll)), XMVectorScale(U, sinf(roll))), U2 = XMVector3Cross(R2, F), F2 = XMVector3Normalize(XMVectorAdd(F, XMVectorScale(U2, pit)));
            auto P = [&](float x, float y, float z) { XMFLOAT3 o; XMStoreFloat3(&o, XMVectorAdd(XMLoadFloat3(&a), XMVectorScale(XMVectorAdd(XMVectorAdd(XMVectorScale(R2, x), XMVectorScale(F2, y)), XMVectorScale(U2, z)), k))); return o; }; uint32_t c = argb(Cyan, 1), w = argb(White, 1);
            static const float st[][2] = { { 1.0f, 0.01f }, { 0.88f, 0.07f }, { 0.65f, 0.1f }, { 0.2f, 0.1f }, { -0.3f, 0.1f }, { -0.7f, 0.06f }, { -1.0f, 0.02f } }; for (int s1 = 0; s1 < 7; s1++) for (int e = 0; e < 8; e++) { float q = e * 0.7854f, q2 = q + 0.7854f, y = st[s1][0], r1 = st[s1][1]; seg(P(cosf(q) * r1, y, sinf(q) * r1), P(cosf(q2) * r1, y, sinf(q2) * r1), c); if (s1) seg(P(cosf(q) * r1, y, sinf(q) * r1), P(cosf(q) * st[s1 - 1][1], st[s1 - 1][0], sinf(q) * st[s1 - 1][1]), c); }
            for (float s1 : { -1.f, 1.f }) { XMFLOAT3 q[] = { P(s1 * 0.1f, 0.32f, -0.03f), P(s1 * 0.95f, -0.18f, 0.06f), P(s1 * 0.95f, -0.3f, 0.06f), P(s1 * 0.1f, -0.12f, -0.03f) }; for (int i = 0; i < 3; i++) seg(q[i], q[i + 1], w); for (int i = 1; i < 6; i++) { float f1 = i / 6.f; seg(P(s1 * (0.1f + 0.85f * f1), 0.32f - 0.5f * f1, -0.03f + 0.09f * f1), P(s1 * (0.1f + 0.85f * f1), -0.12f - 0.18f * f1, -0.03f + 0.09f * f1), c); }
                XMFLOAT3 z[] = { P(s1 * 0.05f, -0.72f, 0.03f), P(s1 * 0.36f, -0.95f, 0.06f), P(s1 * 0.36f, -1.02f, 0.06f), P(s1 * 0.03f, -0.92f, 0.03f) }; for (int i = 0; i < 3; i++) seg(z[i], z[i + 1], w); for (float y : { 0.02f, 0.26f }) { XMFLOAT3 e[8]; for (int i = 0; i < 8; i++) e[i] = P(s1 * 0.36f + cosf(i * 0.7854f) * 0.045f, y, -0.07f + sinf(i * 0.7854f) * 0.045f); for (int i = 0; i < 8; i++) seg(e[i], e[(i + 1) % 8], Amber | 0xFF000000); } }
            XMFLOAT3 q[] = { P(0, -0.62f, 0.07f), P(0, -0.92f, 0.36f), P(0, -1.03f, 0.36f), P(0, -0.95f, 0.03f) }; for (int i = 0; i < 3; i++) seg(q[i], q[i + 1], w);
        }
    }
    if (gSel.kind == KShip) if (auto* s1 = findShip(gSel.id)) { float la, lo; shipNow(*s1, la, lo); add(globePos(la, lo, 1.0012), 36, argb(White, 1), ShapeRing, {}); }
    if (gSel.kind == KAirport) if (auto* q = findAirport(gSel.id)) add(globePos(q->lat, q->lon, gGlobe.groundRadius(q->lat, q->lon)), 36, argb(White, 1), ShapeRing, {});
    if (gSel.kind == KHazard) if (auto* q = findHazard(gSel.id)) add(globePos(q->lat, q->lon, gGlobe.groundRadius(q->lat, q->lon)), 36, argb(White, 1), ShapeRing, {});
    if (gSel.kind == KSat) { int i = findSat(gSel.id); if (i >= 0 && D.sats->s[i].ok) {
        auto& sat = (*D.sats->sats)[i]; double now = nowSec(), T = sat.orbit.periodMin() * 60; XMFLOAT3 cur = satPos(D.sats->s[i]); if (!gChase) add(cur, 82, argb(White, 0.55f), ShapeRing, {});
        static double made = 0; static int madeId = 0; static std::vector<GlobeLine> cache;
        if (now - made > 1 || madeId != sat.id) { made = now; madeId = sat.id; cache.clear(); XMFLOAT3 pa{}, pg{}; bool have = false; constexpr float k = 1 / 6378.137f;
            for (int n = 0; n <= 240; n++) { Vec3d r, v, e, ve; double t = now + T * n / 240; if (!sat.orbit.at(t, r, v)) { have = false; continue; }
                temeToEcef(now, r, v, e, ve); XMFLOAT3 a{ (float)e.x * k, (float)e.z * k, (float)-e.y * k };          // 慣性系の軌道
                temeToEcef(t, r, v, e, ve); double la, lo, al; ecefToGeodetic(e, la, lo, al); XMFLOAT3 g = globePos(la, lo, 1.004);   // 地上軌跡
                if (have) { cache.push_back({ pa, argb(Cyan, 0.9f) }); cache.push_back({ a, argb(Cyan, 0.9f) }); cache.push_back({ pg, argb(Amber, 0.8f) }); cache.push_back({ g, argb(Amber, 0.8f) }); }
                pa = a; pg = g; have = true; } }
        gLines.insert(gLines.end(), cache.begin(), cache.end()); float la, lo, al; latLon(cur, la, lo, al); seg(cur, globePos(la, lo, 1.001), argb(White, 0.45f));
    } } else if (gSel.kind != KPlane) {}
    if (gSel.kind == KCam) if (auto* c = findCam(gSel.id)) add(globePos(c->lat, c->lon, gGlobe.groundRadius(c->lat, c->lon)), 40, argb(White, 1), ShapeRing, {});
    if (auto* c = D.world->find(gIso)) add(globePos(c->lat, c->lon, gGlobe.groundRadius(c->lat, c->lon)), 24, argb(Cyan, 0.9f), ShapeRing, {});
}
// 太陽系モード。視点を原点とする黄道座標[km]で組み立てる
static void buildSolar() {
    gPts.clear(); gIds.clear(); gLines.clear(); gSpLabels.clear(); gGlobe.bodies.clear(); gGlobe.models.clear(); float s = gDpi / 96; Vec3d eye = spEye(), dir = spDir(); double px = gGlobe.pxScale(); auto F = [](const Vec3d& v) { return XMFLOAT3((float)v.x, (float)v.y, (float)v.z); };
    static std::map<int, std::vector<Vec3d>> tracks; static std::shared_ptr<const std::vector<solar::SmallBody>> from; if (from != D.small_) { from = D.small_; tracks.clear(); }
    auto path = [&](const Space& o, uint32_t c, float a) { if (o.sb) { auto& t = tracks[o.id]; if (t.empty()) t = o.sb->path(500, 60); for (size_t i = 1; i < t.size(); i++) for (size_t k : { i - 1, i }) gLines.push_back({ F(t[k] - eye), argb(c, a * 0.7f) }); return; } int b = solar::bodyIndex(o.center); if (b < 0 || o.id == 10) return; auto& q = gSpace[b]; double mu = solar::gm(o.center) + (o.id == 301 ? solar::gm(301) : 0); if (!o.radius && solar::len(o.p - q.p) > (o.center == 399 ? 5e5 : o.center == 10 ? 1e12 : 1e8)) return;
        Vec3d z = q.p - eye; XMFLOAT3 pv{}; auto v = solar::orbitPath(o.p - q.p, o.v - q.v, mu, 360); for (size_t i = 0; i < v.size(); i++) { XMFLOAT3 w = F(v[i] + z); if (i) { uint32_t k = argb(c, a * (1 - 0.75f * i / v.size())); gLines.push_back({ pv, k }); gLines.push_back({ w, k }); } pv = w; } };
    for (size_t i = 0; i < gSpace.size(); i++) {
        auto& o = gSpace[i]; if (!o.ok) continue; std::string id = std::to_string(o.id); bool sel = gSel.kind == KSpace && gSel.id == id, foc = gSpFocus == id, body = o.radius > 0, sb = o.kind >= 3; if (!body && !(sb ? gSpSmall : gSpProbe) && !sel && !foc) continue;
        Vec3d c = o.p - eye; double d = std::max(1.0, solar::len(c)), r = o.radius / d * px; auto* par = &gSpace[std::max(0, solar::bodyIndex(o.center))]; double orb = solar::len(o.p - par->p);
        if (gSpOrbit && (body || sel || foc)) path(o, o.color, (float)std::clamp(d / (orb * 0.04), 0.0, 1.0) * (sel || foc ? 0.95f : 0.5f));
        if (o.kind == 3) { double au = solar::len(o.p) / solar::kAu, L = std::min(0.3, 0.1 / (au * au)) * solar::kAu; if (L > 0.004 * solar::kAu) { Vec3d u = o.p * (1 / solar::len(o.p)), w = solar::cross(u, { 0, 0, 1 }); for (int k = -2; k <= 2; k++) { gLines.push_back({ F(c), argb(o.color, 0.55f) }); gLines.push_back({ F(c + (u + w * (k * 0.06)) * (L * (1 - 0.12 * abs(k)))), argb(o.color, 0) }); } } }      // 尾は太陽と反対へ伸びる(長さは目安)
        if (body) { SpaceBody b; b.tex = o.kind == 2 ? -1 : (int)i; b.c = c; b.r = o.radius; b.color = o.color; b.kind = o.id == 10 ? 1 : o.id == 399 ? 2 : 0; if (o.kind == 2) { /* 惑星の衛星は、いつも同じ面を惑星に向ける */ Vec3d q = par->p - o.p, h = solar::cross(o.p - par->p, o.v - par->v); b.ax = q * (1 / solar::len(q)); b.ap = h * (1 / solar::len(h)); b.ay = solar::cross(b.ap, b.ax); } else solar::axes((int)i, gSpaceT, b.ax, b.ay, b.ap); double l = solar::len(o.p); b.sun = l > 0 ? o.p * (-1 / l) : Vec3d{ 1, 0, 0 }; if (o.id == 699) { b.ringIn = 74500; b.ringOut = 140300; } if (r > 0.3) gGlobe.bodies.push_back(b); }
        float x, y; XMFLOAT3 f = F(c); if (!gGlobe.project(f, x, y)) continue;
        bool hid = false; for (auto& q : gSpace) { if (&q == &o || !q.radius) continue; Vec3d e = q.p - eye; double t = solar::dot(e, c) / (d * d); if (t > 0 && t < 1 && solar::len(e - c * t) < q.radius) { hid = true; break; } } if (hid) continue;      // 天体の裏側
        bool close = o.center != 10 && !sel && !foc && orb / d * px < 9 * s; if (close) continue;      // 親の天体と重なって見分けられない
        if (o.kind == 1 && (sel || foc)) {      // 探査機は、アンテナを地球へ、太陽電池を太陽へ向けた姿で描く
            ModelDraw m; m.id = probeModelFor(o.id); m.c = c; m.scale = d * 62 * s / px; auto U = [](Vec3d a) { return a * (1 / std::max(1e-9, solar::len(a))); }; Vec3d z = U(earth().p - o.p), sn = U(o.p * -1); if (m.id == ModelWebb) z = sn * -1; Vec3d y = solar::cross(z, sn); if (solar::len(y) < 0.02) y = solar::cross(z, { 0, 0, 1 }); y = U(y); m.x = F(solar::cross(y, z)); m.y = F(y); m.z = F(z); m.sun = F(sn); m.shine = 0; gGlobe.models.push_back(m); gPts.push_back({ f, 9 * s, { 0, 1, 0 }, argb(White, 0), (float)ShapeDot });
        } else if (r < 3 * s) gPts.push_back({ f, (o.kind == 4 ? 7.f : body ? o.kind == 2 ? 8.f : 11.f : o.kind == 3 ? 13.f : 8.f) * s, { 0, 1, 0 }, argb(o.color, sb ? 0.85f : 1), (float)(body || sb ? ShapeDot : ShapeSquare) }); else gPts.push_back({ f, 1, { 0, 1, 0 }, argb(0, 0), (float)ShapeDot }); gIds.push_back({ KSpace, id });
        if (sel && r < 12 * s && o.kind != 1) { gPts.push_back({ f, (float)std::max(34.0 * s, r * 2.3), { 0, 1, 0 }, argb(White, 1), (float)ShapeRing }); gIds.push_back({}); }
        if (sel || foc || (gSpName && (!sb || *o.name > 0x3000 || o.sb - D.small_->data() < 8))) gSpLabels.push_back({ x / s + (float)std::min(r / s * 0.72, 400.0) + (sel ? 20 : 9), y / s - (float)std::min(r / s * 0.72, 400.0) - (o.kind == 1 && (sel || foc) ? 58 : 9), TR(o.name), body || sb ? o.color : Cyan, sel ? 0 : foc ? 1 : sb ? 5 : body ? o.kind == 2 ? 3 : 2 : 4 });
    }
    std::stable_sort(gSpLabels.begin(), gSpLabels.end(), [](auto& a, auto& b) { return a.rank < b.rank; });
}
// 地球儀の上の月と、地球の近くにいる探査機
static void addSpace() {
    gGlobe.bodies.clear(); float s = gDpi / 96, a = gGlobe.alt; constexpr double k = 1 / 6378.137; auto& m = gSpace[solar::Moon]; auto g = [&](const Vec3d& v) { return solar::toGlobe(v, gSpaceT) * 6378.137; };
    { SpaceBody b; b.tex = solar::Moon; XMFLOAT3 p = globeOf(m); b.c = { p.x, p.y, p.z }; b.r = m.radius * k; b.color = m.color; Vec3d x, y, z; solar::axes(solar::Moon, gSpaceT, x, y, z); b.ax = g(x); b.ay = g(y); b.ap = g(z); b.sun = g(m.p * (-1 / solar::len(m.p))); gGlobe.bodies.push_back(b); }
    if (a > 14) { size_t n = 0; for (size_t i = 0; i < gPts.size(); i++) { auto& p = gPts[i].pos; if (std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z) < 1 + a * 0.02f) continue; gPts[n] = gPts[i]; gIds[n++] = gIds[i]; } gPts.resize(n); gIds.resize(n); }      // 地球が点に見える距離では、地表の記号を省く
    if (float x, y; a > 30 && gGlobe.project({ 0, 1.0001f, 0 }, x, y)) gSpLabels.push_back({ x / s + 9, y / s - 9, TR(L"地球"), 0x5AA9FF, 0 });
    for (auto& o : gSpace) {
        if (!nearEarth(o)) continue; std::string id = std::to_string(o.id); bool sel = gSel.kind == KSpace && gSel.id == id, moon = o.id == 301; if (!moon && !gLSat && !sel) continue; XMFLOAT3 p = globeOf(o); float x, y; if (!gGlobe.project(p, x, y)) continue;
        if (o.center == 301 && !sel && a > 20) continue; if (!moon || sel || a > 8) { gPts.push_back({ p, (moon ? 12.f : 9.f) * s, { 0, 1, 0 }, argb(o.color, moon ? 0.01f : 1), (float)(moon ? ShapeDot : ShapeSquare) }); gIds.push_back({ KSpace, id }); } if (sel) { gPts.push_back({ p, 40 * s, { 0, 1, 0 }, argb(White, 1), (float)ShapeRing }); gIds.push_back({}); }
        if (a > 6 || sel || moon) gSpLabels.push_back({ x / s + (sel ? 23 : 12), y / s - 12, TR(o.name), o.color, sel ? 0 : moon ? 1 : 3 });
        if ((moon && a > 8) || sel) if (int b = solar::bodyIndex(o.center); b == solar::Earth && solar::len(o.p - earth().p) < 5e5) { XMFLOAT3 pv{}; auto v = solar::orbitPath(o.p - earth().p, o.v - earth().v, solar::gm(399) + (moon ? solar::gm(301) : 0), 240); for (size_t i = 0; i < v.size(); i++) { Vec3d q = solar::toGlobe(v[i], gSpaceT); XMFLOAT3 w{ (float)q.x, (float)q.y, (float)q.z }; if (i) { gLines.push_back({ pv, argb(o.color, 0.5f) }); gLines.push_back({ w, argb(o.color, 0.5f) }); } pv = w; } }
    }
    std::stable_sort(gSpLabels.begin(), gSpLabels.end(), [](auto& x, auto& y) { return x.rank < y.rank; });
}
static Picked nearest(float mx, float my) {     // DIP座標
    float k = gDpi / 96, best = 13 * k; Picked r;
    for (size_t i = 0; i < gPts.size(); i++) { float x, y; if (!gIds[i].kind || !gGlobe.project(gPts[i].pos, x, y)) continue; float d = hypotf(x - mx * k, y - my * k) - (gIds[i].kind == KSat ? 0 : 2); if (d < best) { best = d; r = gIds[i]; } }
    return r;
}
static std::wstring nameOf(const Picked& p) {
    switch (p.kind) {
    case KPlane: if (auto* x = findPlane(p.id)) return (x->callsign.empty() ? W(x->hex) : x->callsign) + L"  " + x->country + L"  " + altStr(x->alt) + L"  " + spdStr(x->speed); break;
    case KSat: { int i = findSat(p.id); if (i >= 0) return (*D.sats->sats)[i].name; break; }
    case KCam: if (auto* c = findCam(p.id)) return c->name + L"  [" + c->source + L"]"; break;
    case KCity: if (auto* c = D.world->find(p.id)) { auto w = D.weather->find(p.id); return cname(c) + (w == D.weather->end() ? L"" : L"  " + tempStr(w->second.temp) + L" " + TR(wmo(w->second.code))); } break;
    case KShip: if (auto* s = findShip(p.id)) return (s->name.empty() ? std::to_wstring(s->mmsi) : s->name) + fmt(TR(L"  %s  %.1fノット"), shipName(s->type), s->sog); break;
    case KAirport: if (auto* a = findAirport(p.id)) return W(a->iata.empty() ? a->icao : a->iata) + L"  " + a->name; break;
    case KHazard: if (auto* h = findHazard(p.id)) return std::wstring(hazardName(h->kind)) + L"  " + h->title; break;
    case KTrain: if (auto* t = findTrain(p.id)) return t->name + (t->to.empty() ? L"" : L"  → " + t->to) + (t->speed >= 0 ? L"  " + spdStr(t->speed / 3.6f) : L""); break;
    case KBase: if (auto* b = findBase(p.id)) return baseName(*b) + L"  " + TR(kBaseKinds[b->kind + 1]); break;
    case KStorm: for (auto& s : *D.storms) if (s.id == p.id) return s.name + fmt(L"  %.0f km/h", s.wind); break;
    case KAsh: for (auto& a : *D.ashes) if (U8(a.id) == p.id) return TR(L"火山灰  ") + a.name; break;
    case KSpace: if (auto* s = findSpace(p.id)) return std::wstring(TR(s->name)) + (s->ok && s->id != 399 ? L"  " + spDist(solar::len(s->p - earth().p)) : std::wstring()); break;
    case KQuake: for (auto& q : *D.quakes) if (q.url == p.id) return fmt(L"M%.1f  %s", q.mag, q.place.c_str()); break;
    }
    return {};
}

// ------------------------------------------------------------ 部品
static bool rowBg(Rect r, bool sel) { bool h = hot(r); Rect b{ r.x, r.y + 1, r.w, r.h - 2 }; if (sel) { fill(b, Accent, 0.16f); stroke(b, Accent, 0.45f); } else { if (h) fill(b, Raise, 1); line(r.x + 4, r.b() - .5f, r.r() - 4, r.b() - .5f, Line, 0.55f); } return clicked(r); }
static void kv(Rect& r, const wchar_t* k, const std::wstring& v, uint32_t c = Text) { Rect a = r.cutTop(23); line(a.x, a.b() - .5f, a.r(), a.b() - .5f, Line, 0.55f); float w = std::min(textWidth(v, Small), a.w * 0.72f); text({ a.x, a.y, a.w - w - 10, a.h }, k, Small, Dim); text({ a.r() - w - 4, a.y, w + 4, a.h }, v, Small, c, Right); }
static void section(Rect& r, const std::wstring& t, const std::wstring& n = L"") { Rect a = r.cutTop(26); float m = n.empty() ? 0 : textWidth(n, Small) + 6; text({ a.x, a.y, a.w - m, a.h }, t, Title, White); if (m) text({ a.r() - m, a.y, m, a.h }, n, Small, Dim, Right); }
static bool chips(Rect& r, const wchar_t* const* names, int n, int cols, int& v) { bool ch = false; int rows = (n + cols - 1) / cols; for (int i = 0; i < n; i++) if (button({ r.x + (i % cols) * (r.w + 4) / cols, r.y + (i / cols) * 29, (r.w - 4 * (cols - 1)) / cols, 25 }, names[i], v == i)) { v = i; ch = true; } r.cutTop(rows * 29.f + 3); return ch; }
static void message(Rect r, bool busy, const wchar_t* none) { text(r.top(60), busy ? TR(L"取得中") + std::wstring((size_t)(ui::time() * 3) % 4, L'.') : none, Small, Dim, Center); }
static void newsList(Rect r, Scroll& s, const std::vector<News>& v) {
    list(r, s, v.size(), 50, [&](size_t i, Rect q) { auto& n = v[i]; if (rowBg(q, false)) openUrl(n.link); Rect t = q; t.x += 6; t.w -= 10; text({ t.x, t.y + 3, t.w, 17 }, n.source, Tiny, Amber); text({ t.x, t.y + 3, t.w, 17 }, agoText(n.time), Tiny, Dim, Right); text({ t.x, t.y + 20, t.w, 26 }, n.title, Small, Text); });
}
static void countryList(Rect r, int tab, const std::function<std::wstring(const Country&)>& right) {
    static Filter f[TabCount]; textbox(("c" + std::to_string(tab)).c_str(), r.cutTop(28), gQuery[tab], TR(L"国名で検索 (日本語 / English / 国コード)")); r.cutTop(5);
    auto& ix = f[tab].run(D.world->list, gQuery[tab], 0, [](const Country& c, const std::wstring& q) { return c.iso2[0] != '~' && (contains(cname(c), q) || contains(c.nameJa, q) || contains(c.nameEn, q) || lower(W(c.iso2)) == q); });
    if (D.world->list.empty()) message(r, true, L"");
    static std::vector<uint32_t> so[TabCount]; static std::wstring key[TabCount]; std::wstring k = gQuery[tab] + L"|" + W(i18n::code()) + std::to_wstring((size_t)D.world.get());
    if (k != key[tab]) { key[tab] = k; so[tab] = ix; std::wstring loc = W(i18n::bcp47()); auto& wl = D.world->list; std::stable_sort(so[tab].begin(), so[tab].end(), [&](uint32_t a, uint32_t b) { return CompareStringEx(loc.c_str(), 0, cname(wl[a]).c_str(), -1, cname(wl[b]).c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; }); }
    list(r, gScroll[tab][0], ix.size(), 25, [&](size_t i, Rect q) { auto& c = D.world->list[so[tab][i]]; if (rowBg(q, c.iso2 == gIso)) { gIso = c.iso2; gScroll[tab][1] = {}; flyTo(c.lat, c.lon, std::max(gGlobe.alt, 1.3f)); } text({ q.x + 8, q.y, 28, q.h }, W(c.iso2), Mono, Dim); text({ q.x + 38, q.y, q.w * 0.55f, q.h }, cname(c), Small, c.iso2 == gIso ? White : Text); text({ q.x, q.y, q.w - 6, q.h }, right(c), Mono, Dim, Right); });
}
static const Country* country() { return D.world->find(gIso); }

// 放送局の再生。失敗したら登録されている次の配信元へ自動で切り替える
static std::vector<std::string> gAlt; static std::wstring gAltTitle;
static std::string gTvUrl; static Zoom gTvZoom;
static void playTv(const Channel& c) { gTvUrl = c.urls[0]; gTvZoom = {}; gAlt.assign(c.urls.begin() + 1, c.urls.end()); gAltTitle = c.name; media::play(c.urls[0], c.name); }
static void tvFallback() {
    static double since = 0; auto s = media::state(); if (s != media::State::Loading) since = nowSec();
    bool stuck = s == media::State::Loading && nowSec() - since > 12;
    if (media::title() != gAltTitle || gAlt.empty() || !(s == media::State::Error || stuck)) return;
    std::string u = gAlt.front(); gAlt.erase(gAlt.begin()); since = nowSec(); media::play(u, gAltTitle);
}

// ------------------------------------------------------------ 左パネル
static void tabOverview(Rect r) {
    double now = nowSec(); section(r, TR(L"世界人口 (推計)")); text(r.cutTop(38), D.world->total.pop ? commas(D.world->total.popNow(now)) : L"---", Huge, White);
    auto cell = [&](Rect c, const wchar_t* k, const std::wstring& v, uint32_t col, int tab) { fill(c, Raise, hot(c) ? 1.f : 0.55f); stroke(c, Line); text({ c.x + 8, c.y + 3, c.w - 16, 18 }, k, Tiny, Dim); text({ c.x + 8, c.y + 20, c.w - 16, 26 }, v, MonoBig, col); if (clicked(c)) gTab = tab; };
    r.cutTop(4); float w = (r.w - 6) / 2; const Coin* btc = D.coins->empty() ? nullptr : &(*D.coins)[0]; int air = 0; for (auto& p : *D.planes) air += !p.ground;
    float hot_ = -99, cold = 99; std::wstring hn, cn; for (auto& x : *D.weather) { if (x.second.temp > hot_) { hot_ = x.second.temp; if (auto* c = D.world->find(x.first)) hn = cname(c); } if (x.second.temp < cold) { cold = x.second.temp; if (auto* c = D.world->find(x.first)) cn = cname(c); } }
    Rect a = r.cutTop(50); cell({ a.x, a.y, w, 50 }, TR(L"飛行中の航空機"), commas(air), Accent, TPlanes); cell({ a.x + w + 6, a.y, w, 50 }, TR(L"稼働中の人工衛星"), D.sats->sats ? commas((double)D.sats->sats->size()) : L"---", Blue, TSats); r.cutTop(6);
    a = r.cutTop(50); cell({ a.x, a.y, w, 50 }, L"BTC / USDT", btc && btc->price ? money(btc->price) : L"---", btc && btc->pct < 0 ? Red : Green, TCrypto); cell({ a.x + w + 6, a.y, w, 50 }, TR(L"公開カメラ"), commas((double)D.cams->size()), Violet, TCams); r.cutTop(6);
    a = r.cutTop(50); cell({ a.x, a.y, w, 50 }, (TR(L"最高気温の首都  ") + hn).c_str(), D.weather->empty() ? L"---" : tempStr(hot_), Red, TWeather); cell({ a.x + w + 6, a.y, w, 50 }, (TR(L"最低気温の首都  ") + cn).c_str(), D.weather->empty() ? L"---" : tempStr(cold), Blue, TWeather); r.cutTop(8);
    section(r, TR(L"地震 24時間 M2.5以上"), fmt(TR(L"%d件"), (int)D.quakes->size())); auto v = *D.quakes; std::sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.mag > y.mag; });
    list(r.cutTop(std::min(r.h * 0.33f, 190.f)), gScroll[TOverview][1], v.size(), 24, [&](size_t i, Rect q) { auto& e = v[i]; if (rowBg(q, gSel.id == e.url)) select({ KQuake, e.url }, true); text({ q.x + 6, q.y, 44, q.h }, fmt(L"M%.1f", e.mag), Title, e.mag >= 5 ? Red : Amber); text({ q.x + 52, q.y, q.w - 120, q.h }, e.place, Small, Text); text({ q.x, q.y, q.w - 6, q.h }, agoText(e.t), Tiny, Dim, Right); });
    r.cutTop(8); section(r, TR(L"世界の政治ニュース"), fmt(TR(L"%d件"), (int)D.news->size())); if (D.news->empty()) message(r, true, L""); newsList(r, gScroll[TOverview][2], *D.news);
}
static void tabPolitics(Rect r) {
    countryList(r.cutTop(r.h * 0.34f), TPolitics, [](const Country& c) { return c.capital; }); r.cutTop(8); auto* c = country(); if (!c) return;
    text(r.cutTop(28), cname(c), Head, White); auto l = D.leaders->find(c->iso2);
    if (l != D.leaders->end()) { kv(r, TR(L"国家元首"), l->second.head.empty() ? L"--" : l->second.head, White); kv(r, TR(L"政府の長"), l->second.gov.empty() ? L"--" : l->second.gov, White); kv(r, TR(L"政体"), l->second.form.empty() ? L"--" : l->second.form); }
    else kv(r, TR(L"指導者データ"), D.leaders->empty() ? TR(L"取得中…") : TR(L"対象外の国・地域"));
    kv(r, TR(L"首都 / 地域"), (c->capital.empty() ? L"--" : c->capital) + L" / " + (c->region.empty() ? L"--" : c->region)); r.cutTop(4);
    bool busy; auto n = feeds::countryNews(*c, busy); section(r, cname(c) + TR(L"の政治ニュース"), n ? fmt(TR(L"%d件"), (int)n->size()) : L""); if (n && !n->empty()) newsList(r, gScroll[TPolitics][1], *n); else message(r, busy, TR(L"記事が見つかりません"));
}
static void tabTv(Rect r) {
    static int sub = 0; static std::wstring q; static Filter f;
    countryList(r.cutTop(r.h * 0.32f), TTv, [](const Country& c) { auto i = D.tv->find(c.iso2); return i == D.tv->end() ? std::wstring(L"-") : fmt(TR(L"%d局"), (int)i->second.size()); }); r.cutTop(8); auto* c = country(); if (!c) return;
    Rect h = r.cutTop(28); text({ h.x, h.y, h.w - 180, h.h }, cname(c), Head, White); if (button({ h.r() - 172, h.y + 1, 84, 25 }, TR(L"チャンネル"), sub == 0)) sub = 0; if (button({ h.r() - 84, h.y + 1, 84, 25 }, TR(L"今日の番組"), sub == 1)) sub = 1; r.cutTop(6);
    if (sub == 0) {
        textbox("tvq", r.cutTop(28), q, TR(L"局名・ジャンル (news, sports, music …)")); r.cutTop(4); auto i = D.tv->find(c->iso2); if (i == D.tv->end()) { message(r, D.tv->empty(), TR(L"登録されている放送局がありません")); return; }
        auto& ix = f.run(i->second, q, 0, [](const Channel& x, const std::wstring& s) { return contains(x.name, s) || contains(x.category, s); });
        list(r, gScroll[TTv][1], ix.size(), 38, [&](size_t k, Rect w) { auto& x = i->second[ix[k]]; bool on = !x.urls.empty() && media::title() == x.name; bool cl = rowBg(w, on); Rect b{ w.r() - 62, w.y + 7, 56, 24 };
            text({ w.x + 8, w.y + 2, w.w - 80, 20 }, x.name, Small, x.urls.empty() ? Dim : White); text({ w.x + 8, w.y + 19, w.w - 80, 16 }, (x.official ? TR(L"公式配信  ") : L"") + x.category + L"  " + x.quality, Tiny, x.official ? Green : Dim);
            if (!x.urls.empty()) { button(b, on ? TR(L"■ 停止") : TR(L"▶ 視聴"), on, Green); if (cl) { if (on) media::stop(); else playTv(x); } } else if (!x.site.empty()) { button(b, TR(L"公式 ↗"), false, Dim); if (cl) openUrl(x.site); } });
    } else { bool busy; auto s = feeds::tvSchedule(c->iso2, busy); if (!s || s->empty()) { message(r, busy, TR(L"TVmazeにこの国の本日の番組情報がありません")); return; }
        list(r, gScroll[TTv][2], s->size(), 42, [&](size_t k, Rect w) { auto& x = (*s)[k]; rowBg(w, false); text({ w.x + 6, w.y, 48, w.h }, x.time.empty() ? L"--:--" : x.time, Title, Amber); text({ w.x + 58, w.y + 3, w.w - 64, 20 }, x.title, Small, White); text({ w.x + 58, w.y + 21, w.w - 64, 17 }, x.channel + (x.episode.empty() ? L"" : L"  /  " + x.episode), Tiny, Dim); }); }
}
#include "tabs_music.inl"
static void tabPeople(Rect r) {
    double now = nowSec(); auto& t = D.world->total; section(r, TR(L"世界人口カウンター")); text(r.cutTop(40), t.pop ? commas(t.popNow(now)) : L"---", Huge, White);
    double y = 365.25 * 86400, day = std::fmod(now, 86400.0), p = t.popNow(now); kv(r, TR(L"今日の出生 (UTC 0時から)"), commas(p * t.birth / 1000 / y * day), Green); kv(r, TR(L"今日の死亡"), commas(p * t.death / 1000 / y * day), Red); kv(r, TR(L"年間増加率"), fmt(L"%.2f %%", t.growth)); kv(r, TR(L"統計の基準"), fmt(TR(L"世界銀行 %d年 年央値から推計"), t.popYear), Dim); r.cutTop(6);
    static std::vector<const Country*> o; static std::shared_ptr<const World> src; if (src != D.world) { src = D.world; o.clear(); for (auto& c : src->list) if (c.pop > 0) o.push_back(&c); std::sort(o.begin(), o.end(), [](auto* a, auto* b) { return a->pop > b->pop; }); }
    section(r, TR(L"国別ランキング"), fmt(L"%d", (int)o.size()));
    list(r, gScroll[TPeople][0], o.size(), 36, [&](size_t i, Rect w) { auto& c = *o[i]; if (rowBg(w, c.iso2 == gIso)) { gIso = c.iso2; flyTo(c.lat, c.lon, 1.3f); } text({ w.x + 2, w.y, 32, w.h - 6 }, fmt(L"%d", (int)i + 1), Mono, Dim, Right); text({ w.x + 42, w.y, w.w - 220, w.h - 6 }, cname(c), Small, White); text({ w.x, w.y, w.w - 66, w.h - 6 }, commas(c.popNow(now)), Mono, Text, Right);
        text({ w.x, w.y, w.w - 6, w.h - 6 }, c.popYear ? fmt(L"%+.2f%%", c.growth) : L"--", Mono, c.growth < 0 ? Red : Green, Right); fill({ w.x + 42, w.b() - 6, (w.w - 50) * (float)std::sqrt(c.pop / o[0]->pop), 2 }, Accent, 0.6f); });
}
static void tabWeather(Rect r) {
    countryList(r.cutTop(r.h * 0.42f), TWeather, [](const Country& c) { auto w = D.weather->find(c.iso2); return w == D.weather->end() ? std::wstring(L"--") : tempStr(w->second.temp) + L" " + TR(wmo(w->second.code)); }); r.cutTop(8); auto* c = country(); if (!c) return;
    text(r.cutTop(28), (c->capital.empty() ? cname(c) : c->capital + L"  (" + cname(c) + L")"), Head, White); auto w = D.weather->find(c->iso2);
    if (w != D.weather->end()) { Rect a = r.cutTop(40); text(a, tempStr(w->second.temp), Huge, tempColor(w->second.temp)); text(a, wmo(w->second.code), Head, Text, Right); kv(r, TR(L"湿度 / 風速"), fmt(L"%.0f %%  /  %.1f km/h", w->second.humidity, w->second.wind)); }
    { auto a = feeds::air.get(); auto x = a->find(c->iso2); if (x != a->end()) { int q = x->second.aqi; kv(r, TR(L"大気質 (米国AQI)"), fmt(L"%d  %s", q, q <= 50 ? TR(L"良好") : q <= 100 ? TR(L"普通") : q <= 150 ? TR(L"敏感な人は注意") : q <= 200 ? TR(L"健康に悪い") : TR(L"非常に悪い")), q <= 50 ? Green : q <= 100 ? Amber : Red); kv(r, TR(L"PM2.5 / 紫外線指数"), fmt(L"%.1f μg/m³  /  %.1f", x->second.pm, x->second.uv)); } }
    bool busy; auto f = feeds::forecast(*c, busy); if (!f) { message(r, busy, TR(L"予報を取得できません")); return; } section(r, TR(L"48時間の気温")); Rect g = r.cutTop(std::min(110.f, r.h * 0.3f)); size_t n = std::min<size_t>(48, f->hourly.size());
    float lo = 99, hi = -99; for (size_t i = 0; i < n; i++) { lo = std::min(lo, f->hourly[i]); hi = std::max(hi, f->hourly[i]); } if (hi - lo < 1) hi = lo + 1; std::vector<D2D1_POINT_2F> p; Rect q{ g.x + 32, g.y + 8, g.w - 38, g.h - 16 };
    for (size_t i = 0; i < n; i++) p.push_back({ q.x + q.w * i / (n - 1), q.b() - (f->hourly[i] - lo) / (hi - lo) * q.h }); polyline(p, Amber, 1.6f, q.b()); text({ g.x, q.y - 8, 30, 16 }, tempStr(hi, 0), Mono, Dim, Right); text({ g.x, q.b() - 8, 30, 16 }, tempStr(lo, 0), Mono, Dim, Right); float nx = q.x + q.w * (float)(f->now / 47); line(nx, q.y, nx, q.b(), Accent, 0.8f); r.cutTop(4); section(r, TR(L"7日間予報"));
    for (size_t i = 0; i < f->day.size() && r.h > 24; i++) { Rect a = r.cutTop(24); text(a, f->day[i], Mono, Dim); text({ a.x + 56, a.y, 80, a.h }, wmo(f->code[i]), Small, Text); text({ a.x + 136, a.y, 70, a.h }, fmt(L"%.0f%%", f->rain[i]), Mono, Blue, Right); text({ a.x, a.y, a.w - 52, a.h }, tempStr(f->tmax[i], 0), Mono, Red, Right); text(a, tempStr(f->tmin[i], 0), Mono, Blue, Right); }
}
static void tabCrypto(Rect r) {
    const Coin* s = nullptr; for (auto& c : *D.coins) if (c.sym == gCoin) s = &c; if (!s || !s->price) { message(r, true, L""); return; } double jpy = feeds::usdJpy;
    Rect h = r.cutTop(26); text(h, s->name + L"  " + W(s->sym) + L"/USDT", Head, White); h = r.cutTop(38); uint32_t col = s->pct < 0 ? Red : Green; float fl = (float)std::max(0.0, 1 - (nowSec() - s->t) * 2); if (fl > 0) fill(h, s->dir < 0 ? Red : Green, fl * 0.15f); text(h, L"$" + money(s->price), Huge, col); text(h, fmt(L"%+.2f%%", s->pct), MonoBig, col, Right);
    if (jpy > 0) kv(r, TR(L"日本円換算 (参考レート)"), L"¥" + money(s->price * jpy)); kv(r, TR(L"24時間 高値 / 安値"), money(s->high) + L" / " + money(s->low)); kv(r, TR(L"24時間 売買代金"), L"$" + big(s->vol)); if (auto g = feeds::fearGreed.get(); !g->empty()) { int x = (*g)[0]; kv(r, TR(L"市場心理 (0=恐怖 100=強欲)"), fmt(L"%d  %s", x, x < 25 ? TR(L"極度の恐怖") : x < 45 ? TR(L"恐怖") : x < 55 ? TR(L"中立") : x < 75 ? TR(L"強欲") : TR(L"極度の強欲")), x < 45 ? Red : x < 55 ? Amber : Green); } r.cutTop(4);
    static const char* iv[] = { "1m", "15m", "1h", "4h", "1d" }; static const wchar_t* il[] = { L"1分", L"15分", L"1時間", L"4時間", L"1日" }; Rect b = r.cutTop(24); for (int i = 0; i < 5; i++) if (button({ b.x + i * (b.w + 4) / 5, b.y, (b.w - 16) / 5, 24 }, il[i], gIv == iv[i])) gIv = iv[i]; r.cutTop(4);
    Rect g = r.cutTop(std::min(190.f, r.h * 0.38f)); fill(g, 0, 0.35f); stroke(g, Line, 0.6f); bool busy; auto k = feeds::candles(gCoin, gIv, busy);
    if (k && !k->empty()) { float lo = 1e30f, hi = 0, vm = 1e-9f; for (auto& c : *k) { lo = std::min(lo, c.l); hi = std::max(hi, c.h); vm = std::max(vm, c.v); } if (hi <= lo) hi = lo + 1e-9f; Rect q{ g.x + 4, g.y + 14, g.w - 8, g.h - 28 }; float cw = q.w / k->size(); auto Y = [&](float v) { return q.b() - (v - lo) / (hi - lo) * q.h; };
        for (size_t i = 0; i < k->size(); i++) { auto& c = (*k)[i]; float x = q.x + cw * (i + .5f); uint32_t cc = c.c < c.o ? Red : Green; float vh = c.v / vm * 26; fill({ x - cw * .35f, g.b() - vh - 1, cw * .7f, vh }, cc, 0.25f); line(x, Y(c.h), x, Y(c.l), cc, 0.8f); float a = Y(std::max(c.o, c.c)), e = Y(std::min(c.o, c.c)); fill({ x - cw * .35f, a, cw * .7f, std::max(1.f, e - a) }, cc); }
        text({ g.x + 6, g.y, g.w, 16 }, money(hi), Tiny, Dim); text({ g.x + 6, g.b() - 17, g.w, 16 }, money(lo), Tiny, Dim); } else message(g, busy, TR(L"取得できません")); r.cutTop(6);
    section(r, TR(L"銘柄"), TR(L"リアルタイム")); list(r, gScroll[TCrypto][0], D.coins->size(), 34, [&](size_t i, Rect w) { auto& c = (*D.coins)[i]; if (rowBg(w, c.sym == gCoin)) gCoin = c.sym; float f = (float)std::max(0.0, 1 - (nowSec() - c.t) * 2); uint32_t cc = c.pct < 0 ? Red : Green; if (f > 0) fill(w, c.dir < 0 ? Red : Green, f * 0.10f);
        text({ w.x + 8, w.y, 50, w.h }, W(c.sym), Title, White); if (c.hist.size() > 1) { float lo = 1e30f, hi = 0; for (float v : c.hist) { lo = std::min(lo, v); hi = std::max(hi, v); } std::vector<D2D1_POINT_2F> p; for (size_t j = 0; j < c.hist.size(); j++) p.push_back({ w.x + 62 + 90.f * j / (c.hist.size() - 1), w.b() - 7 - (c.hist[j] - lo) / std::max(1e-12f, hi - lo) * 20 }); polyline(p, cc); }
        text({ w.x, w.y, w.w - 74, w.h }, money(c.price), Mono, Text, Right); text({ w.x, w.y, w.w - 6, w.h }, fmt(L"%+.2f%%", c.pct), Mono, cc, Right); });
}
static void tabPlanes(Rect r) {
    static Filter f; textbox("plq", r.cutTop(28), gQuery[TPlanes], TR(L"便名・国名・機種・航空会社・機体番号 (例: JAL, B789)")); r.cutTop(5); auto& v = *D.planes; auto s = feeds::planeStats();
    static const wchar_t* kn[] = { L"すべて", L"軍用", L"緊急", L"ヘリ", L"大型機" }; Rect k = r.cutTop(25); for (int i = 0; i < 5; i++) if (button({ k.x + i * (k.w + 4) / 5, k.y, (k.w - 16) / 5, 25 }, kn[i], gPlaneKind == i, i == 2 ? Red : Accent)) { gPlaneKind = i; gScroll[TPlanes][0] = {}; } r.cutTop(6);
    Rect b = r.cutTop(46); fill(b, Green, 0.05f); stroke(b, Green, 0.35f); circle(b.x + 14, b.y + 14, 4, Green, 0.4f + 0.6f * fabsf(sinf(ui::time() * 5))); text({ b.x + 26, b.y + 3, b.w, 22 }, fmt(TR(L"受信中  毎秒 %.0f 測位"), s.fixesPerSec), Small, Green); text({ b.x + 10, b.y + 23, b.w - 20, 20 }, fmt(TR(L"直近15秒に実測 %s 機 / 全 %s 機"), commas(s.live).c_str(), commas(s.total).c_str()), Tiny, Dim); r.cutTop(4);
    auto& ix = f.run(v, gQuery[TPlanes], gPlaneKind, [](const Plane& p, const std::wstring& q) { return planeShown(p) && (q.empty() || p.key.find(q) != std::wstring::npos); });
    section(r, TR(L"航空機"), fmt(L"%d", (int)ix.size())); Rect n = r.cutBottom(50); text(n, TR(L"機体が白く光った瞬間が実測値の受信です。濃い機体は30秒以内の実測、薄い機体は推定位置です。画面内と追跡機を優先して受信します。"), Tiny, Dim, Left, true); if (v.empty()) message(r, true, L""); double now = nowSec();
    list(r, gScroll[TPlanes][0], ix.size(), 38, [&](size_t i, Rect w) { auto& p = v[ix[i]]; auto& m = *gMv[ix[i]]; if (rowBg(w, gSel.kind == KPlane && gSel.id == p.hex)) select({ KPlane, p.hex }, true); double age = now - p.t; circle(w.x + 5, w.y + 12, 2.5f, age < 15 ? Green : age < 120 ? Amber : Dim); text({ w.x + 13, w.y + 2, 120, 20 }, p.callsign.empty() ? W(p.hex) : p.callsign, Title, p.emergency() ? Red : p.military ? 0xC8E04D : White); text({ w.x + 13, w.y + 20, w.w * 0.58f, 16 }, p.country + (p.type.empty() ? L"" : L"  " + p.type), Tiny, Dim);
        text({ w.x, w.y + 2, w.w - 6, 18 }, p.ground ? std::wstring(TR(L"地上")) : altStr(m.alt), Mono, p.ground ? Dim : Accent, Right); text({ w.x, w.y + 19, w.w - 6, 16 }, spdStr(p.speed) + fmt(L"  %03.0f°", std::fmod(m.trk + 360, 360.f)), Tiny, Dim, Right); });
}
static void tabSats(Rect r) {
    static Filter f; textbox("saq", r.cutTop(28), gQuery[TSats], TR(L"衛星名・NORAD番号 (例: ISS, HIMAWARI, 25544)")); r.cutTop(5); for (int i = 0; i < 8; i++) { Rect b{ r.x + (i % 4) * (r.w + 4) / 4, r.y + (i / 4) * 27, (r.w - 12) / 4, 24 }; if (button(b, kSatKinds[i], gSatKind == i)) { gSatKind = i; gLSat = true; gScroll[TSats][0] = {}; } } r.cutTop(58);
    if (!D.sats->sats) { message(r, true, L""); return; } auto& v = *D.sats->sats; auto& ix = f.run(v, gQuery[TSats], gSatKind, [](const Sat& s, const std::wstring& q) { return (!gSatKind || s.kind == gSatKind) && (contains(s.name, q) || std::to_wstring(s.id) == q); });
    section(r, TR(L"稼働中の人工衛星"), fmt(L"%d / %d", (int)ix.size(), (int)v.size()));
    list(r, gScroll[TSats][0], ix.size(), 38, [&](size_t i, Rect w) { auto& s = v[ix[i]]; auto& p = D.sats->s[ix[i]]; std::string id = std::to_string(s.id); if (rowBg(w, gSel.kind == KSat && gSel.id == id)) select({ KSat, id }, true); text({ w.x + 8, w.y + 2, w.w - 110, 20 }, s.name, Small, White); text({ w.x + 8, w.y + 20, 200, 16 }, fmt(L"NORAD %d  %s", s.id, TR(kSatKinds[s.kind])), Tiny, Dim);
        if (p.ok) { float la, lo, al; latLon(satPos(p), la, lo, al); text({ w.x, w.y + 2, w.w - 6, 18 }, commas(al) + L" km", Mono, Accent, Right); text({ w.x, w.y + 19, w.w - 6, 16 }, fmt(L"%.1f, %.1f", la, lo), Tiny, Dim, Right); } });
}
static std::wstring dirName(float az) { static const wchar_t* d[] = { L"北", L"北東", L"東", L"南東", L"南", L"南西", L"西", L"北西" }; return TR(d[(int)std::lround(az / 45) % 8]); }
static std::wstring until(double t) { double d = t - nowSec(); if (d < 0) return TR(L"経過"); return d > 86400 ? fmt(TR(L"あと%d日%d時間"), (int)(d / 86400), (int)fmod(d / 3600, 24)) : fmt(TR(L"あと%02d:%02d:%02d"), (int)(d / 3600), (int)fmod(d / 60, 60), (int)fmod(d, 60)); }
static void tabShips(Rect r) {
    static Filter f; textbox("shq", r.cutTop(28), gQuery[TShips], TR(L"船名・行き先・MMSI番号")); r.cutTop(6); auto& v = *D.ships; auto& ix = f.run(v, gQuery[TShips], 0, [](const Ship& s, const std::wstring& q) { return contains(s.name, q) || contains(s.dest, q) || contains(shipName(s.type), q) || std::to_wstring(s.mmsi) == q; });
    Rect b = r.cutTop(26); if (button({ b.x, b.y, b.w / 2 - 3, 26 }, TR(L"バルト海を表示"))) flyTo(60, 22, 0.28f); if (button({ b.x + b.w / 2 + 3, b.y, b.w / 2 - 3, 26 }, TR(L"ノルウェー沿岸を表示"))) flyTo(65, 10, 0.4f); r.cutTop(4); section(r, TR(L"航行中の船舶"), fmt(L"%d / %d", (int)ix.size(), (int)v.size())); Rect n = r.cutBottom(50); text(n, TR(L"フィンランドとノルウェーの当局が公開するAIS信号です。範囲はバルト海、北海、ノルウェー沿岸で、世界全体のAISは有料または登録制のため含まれていません。"), Tiny, Dim, Left, true); if (v.empty()) message(r, true, L"");
    list(r, gScroll[TShips][0], ix.size(), 38, [&](size_t i, Rect w) { auto& s = v[ix[i]]; std::string id = std::to_string(s.mmsi); if (rowBg(w, gSel.kind == KShip && gSel.id == id)) select({ KShip, id }, true); fill({ w.x + 3, w.y + 7, 3, 22 }, shipColor(s.type)); text({ w.x + 12, w.y + 2, w.w - 100, 20 }, s.name.empty() ? W(id) : s.name, Small, White); text({ w.x + 12, w.y + 20, w.w - 90, 16 }, std::wstring(shipName(s.type)) + (s.dest.empty() ? L"" : L"  → " + s.dest), Tiny, Dim); text({ w.x, w.y + 2, w.w - 6, 18 }, fmt(L"%.1f kn", s.sog), Mono, s.sog > 0.5f ? Accent : Dim, Right); text({ w.x, w.y + 19, w.w - 6, 16 }, agoText(s.t), Tiny, Dim, Right); });
}
static const wchar_t* jpScale(int s) { switch (s) { case 10: return L"1"; case 20: return L"2"; case 30: return L"3"; case 40: return L"4"; case 45: return TR(L"5弱"); case 50: return TR(L"5強"); case 55: return TR(L"6弱"); case 60: return TR(L"6強"); case 70: return L"7"; } return L"-"; }
static void hazardQuakes(Rect r) {
    auto& j = *D.jp; section(r, TR(L"日本の地震 (10秒ごとに確認)"), fmt(L"%d", (int)j.size())); Rect a = r.cutTop(r.h * 0.42f); if (j.empty()) message(a, true, L"");
    list(a, gScroll[THazard][0], j.size(), 42, [&](size_t i, Rect w) { auto& q = j[i]; if (rowBg(w, false)) flyTo(q.lat, q.lon, 0.25f); uint32_t c = q.scale >= 50 ? Red : q.scale >= 40 ? Amber : q.scale >= 30 ? 0xE8E04D : Blue; Rect b{ w.x + 4, w.y + 6, 44, 30 }; fill(b, c, 0.22f); stroke(b, c); text(b, jpScale(q.scale), Body, White, Center); text({ w.x + 58, w.y + 3, w.w - 130, 20 }, q.place, Small, White); text({ w.x + 58, w.y + 22, w.w - 64, 17 }, (q.depth > 0 ? fmt(TR(L"深さ%.0fkm  "), q.depth) : std::wstring(L"")) + TR(q.tsunami), Tiny, Dim); text({ w.x, w.y + 3, w.w - 6, 20 }, q.mag > 0 ? fmt(L"M%.1f", q.mag) : L"M--", Title, c, Right); text({ w.x, w.y + 22, w.w - 6, 17 }, agoText(q.t), Tiny, Dim, Right); }); r.cutTop(8);
    static Filter f; auto& h = *D.hazards; section(r, TR(L"世界で進行中の自然災害"), fmt(L"%d", (int)h.size())); textbox("hzq", r.cutTop(28), gQuery[THazard], TR(L"種類・名称で検索 (例: 火山, storm)")); r.cutTop(4); Rect n = r.cutBottom(34); text(n, TR(L"情報の遅れや欠落があり得ます。避難などの判断は気象庁・自治体の発表に従ってください。"), Tiny, Amber, Left, true); if (h.empty()) message(r, true, L"");
    auto& ix = f.run(h, gQuery[THazard], 0, [](const Hazard& x, const std::wstring& q) { return contains(x.title, q) || contains(hazardName(x.kind), q); });
    list(r, gScroll[THazard][1], ix.size(), 38, [&](size_t i, Rect w) { auto& x = h[ix[i]]; std::string id = x.id; if (rowBg(w, gSel.kind == KHazard && gSel.id == id)) { gLHazard = true; select({ KHazard, id }, true); } fill({ w.x + 3, w.y + 7, 3, 22 }, hazardColor(x.kind)); text({ w.x + 12, w.y + 2, w.w - 20, 20 }, x.title, Small, White); text({ w.x + 12, w.y + 20, 160, 16 }, hazardName(x.kind), Tiny, hazardColor(x.kind)); text({ w.x, w.y + 20, w.w - 6, 16 }, agoText(x.t), Tiny, Dim, Right); });
}
static void passRows(Rect& r, const Sat& s, int rows) {
    auto* c = country(); if (!c) return; bool busy; auto p = feeds::passes(s, *c, busy); if (!p) { if (busy) text(r.cutTop(22), TR(L"計算中…"), Small, Dim); else text(r.cutTop(22), TR(L"高軌道の衛星は対象外です"), Tiny, Dim); return; } if (p->empty()) { text(r.cutTop(22), TR(L"48時間以内に見やすい通過はありません"), Small, Dim); return; }
    for (auto& x : *p) { if (x.set < nowSec()) continue; if (rows-- <= 0 || r.h < 34) break; Rect w = r.cutTop(34); line(w.x, w.b(), w.r(), w.b(), Line, 0.35f); text({ w.x, w.y + 1, w.w, 18 }, clockText(x.rise, true, true).substr(5, 11), Mono, White); text({ w.x, w.y + 1, w.w, 18 }, until(x.rise), Mono, Accent, Right); text({ w.x, w.y + 17, w.w, 16 }, dirName(x.azRise) + L" → " + dirName(x.azSet) + fmt(TR(L"  最大仰角 %.0f°  %d分間"), x.elev, (int)((x.set - x.rise) / 60 + 0.5)), Tiny, Dim); if (x.visible) text({ w.x, w.y + 17, w.w, 16 }, TR(L"★ 肉眼で見える可能性"), Tiny, Amber, Right); }
}
static void spaceWeather(Rect r) {
    auto s = feeds::spaceWx.get(); section(r, TR(L"宇宙天気"), s->t ? agoText(s->t) : L""); Rect g = r.cutTop(86); size_t n = std::min<size_t>(s->kp.size(), 40), o = s->kp.size() - n; for (size_t i = 0; i < n; i++) { float k = s->kp[o + i], h = std::max(2.f, k / 9 * 62); uint32_t c = k >= 6 ? Red : k >= 5 ? Amber : k >= 4 ? 0xE8E04D : Green; fill({ g.x + g.w * i / n, g.y + 66 - h, g.w / n - 2, h }, c, 0.8f); } line(g.x, g.y + 66 - 5 / 9.f * 62, g.r(), g.y + 66 - 5 / 9.f * 62, Red, 0.4f); text({ g.x, g.y + 68, g.w, 17 }, TR(L"地磁気指数 Kp (3時間ごと・赤線以上は磁気嵐)"), Tiny, Dim);
    float kp = s->kp.empty() ? 0 : s->kp.back(); kv(r, TR(L"現在のKp"), fmt(L"%.1f  %s", kp, kp >= 7 ? TR(L"強い磁気嵐") : kp >= 5 ? TR(L"磁気嵐") : kp >= 4 ? TR(L"やや活発") : TR(L"静穏")), kp >= 5 ? Red : Green); kv(r, TR(L"太陽風の速度"), fmt(L"%.0f km/s", s->wind), s->wind > 600 ? Red : Text); kv(r, TR(L"太陽フレア 現在 / 直近最大"), s->flare + L" / " + s->flareMax);
    double age = moonElong() / 360 * 29.530588853; static const wchar_t* ph[] = { L"新月", L"三日月", L"上弦の月", L"十三夜", L"満月", L"居待月", L"下弦の月", L"有明月" }; kv(r, TR(L"月齢"), fmt(L"%.1f  %s", age, TR(ph[(int)(age / 29.530588853 * 8 + 0.5) % 8]))); r.cutTop(4);
    if (auto* c = country()) { section(r, TR(L"ISSの通過予報  ") + (c->capital.empty() ? cname(c) : c->capital), TR(L"端末の時刻")); int i = findSat("25544"); if (i >= 0) { Rect p = r.cutTop(std::min(r.h * 0.4f, 172.f)); passRows(p, (*D.sats->sats)[i], 5); } else message(r.cutTop(40), true, L""); } r.cutTop(4);
    auto l = feeds::launches.get(); section(r, TR(L"ロケット打ち上げ予定"), fmt(L"%d", (int)l->size())); if (l->empty()) message(r, true, L""); list(r, gScroll[TSpace][0], l->size(), 52, [&](size_t i, Rect w) { auto& x = (*l)[i]; rowBg(w, false); text({ w.x + 6, w.y + 2, w.w - 12, 19 }, x.name, Small, White); text({ w.x + 6, w.y + 19, w.w - 12, 16 }, x.pad, Tiny, Dim); text({ w.x + 6, w.y + 34, 200, 16 }, clockText(x.t, true, true).substr(0, 16) + L"  " + x.status, Tiny, x.status == L"Go" ? Green : Amber); text({ w.x, w.y + 34, w.w - 6, 16 }, until(x.t), Mono, Accent, Right); });
}
#include "tabs_more.inl"
static void tabSolar(Rect r) {
    section(r, TR(L"太陽系"), clockText(gSpaceT, false, true) + L" UTC"); text(r.cutTop(34), TR(L"NASA JPL の軌道データから、今この瞬間の位置を毎フレーム計算しています。大きさと距離は実際の比率です。"), Tiny, Dim, Left, true); r.cutTop(4); Rect n = r.cutBottom(34); int real = 0; for (auto& s : gSpace) real += s.ok && s.real; text(n, fmt(TR(L"JPLの値を受信済み %d / %d。未受信の惑星と月は概算式で表示します。"), real, (int)gSpace.size()), Tiny, Dim, Left, true);
    textbox("slq", r.cutTop(28), gQuery[TSolar], TR(L"天体・探査機を検索 (例: 火星, Voyager)")); r.cutTop(5); static int cat = 0; static const wchar_t* cn[] = { L"すべて", L"惑星・衛星", L"探査機", L"小天体" }; if (chips(r, cn, 4, 4, cat)) gScroll[TSolar][0] = {}; std::wstring q = lower(gQuery[TSolar]); std::vector<size_t> ix; for (size_t i = 0; i < gSpace.size(); i++) if ((!cat || (cat == 1 ? gSpace[i].radius > 0 : cat == 2 ? gSpace[i].kind == 1 : gSpace[i].kind >= 3)) && (contains(TR(gSpace[i].name), q) || contains(gSpace[i].name, q))) ix.push_back(i);
    list(r, gScroll[TSolar][0], ix.size(), 38, [&](size_t i, Rect w) { auto& s = gSpace[ix[i]]; std::string id = std::to_string(s.id); if (rowBg(w, gSpFocus == id)) { select({ KSpace, id }, false); focusSpace(id); } circle(w.x + 10, w.y + 19, s.radius ? 5.f : 3.f, s.color, s.ok ? 1 : 0.3f); text({ w.x + 24, w.y + 2, w.w - 140, 20 }, s.name, Small, White); int b = solar::bodyIndex(s.center);
        text({ w.x + 24, w.y + 20, w.w - 130, 16 }, s.kind == 1 && s.center != 10 ? fmt(TR(L"探査機  %s付近"), TR(solar::kBody[b].name)) : s.kind == 2 ? fmt(TR(L"%sの衛星"), TR(solar::kBody[b].name)) : std::wstring(spKind(s)), Tiny, Dim); if (!s.ok) { text({ w.x, w.y, w.w - 6, w.h }, TR(L"受信中…"), Tiny, Amber, Right); return; }
        double d = solar::len(s.p - earth().p); if (s.id == 399) { text({ w.x, w.y, w.w - 6, w.h }, TR(L"あなたがいる星"), Tiny, Dim, Right); return; } text({ w.x, w.y + 2, w.w - 6, 18 }, spDist(d), Mono, Accent, Right); text({ w.x, w.y + 20, w.w - 6, 16 }, TR(L"光で ") + lightTime(d), Tiny, Dim, Right); });
}
static void tabCyber(Rect r) {
    static Filter f, g; static std::wstring q2; auto v = feeds::vulns.get(); section(r, TR(L"悪用が確認された脆弱性 (米CISA)"), fmt(L"%d", (int)v->size())); textbox("cvq", r.cutTop(28), gQuery[TCyber], TR(L"製品名・CVE番号 (例: Microsoft, Chrome)")); r.cutTop(4); auto& ix = f.run(*v, gQuery[TCyber], 0, [](const Vuln& x, const std::wstring& q) { return contains(x.vendor, q) || contains(x.name, q) || contains(W(x.cve), q); }); Rect a = r.cutTop(r.h * 0.52f); if (v->empty()) message(a, true, L"");
    list(a, gScroll[TCyber][0], ix.size(), 50, [&](size_t i, Rect w) { auto& x = (*v)[ix[i]]; if (rowBg(w, false)) openUrl("https://nvd.nist.gov/vuln/detail/" + urlEncode(x.cve)); text({ w.x + 6, w.y + 2, 150, 17 }, W(x.cve), Title, x.ransom ? Red : Amber); text({ w.x, w.y + 2, w.w - 6, 17 }, (x.ransom ? L"ランサムウェアで使用  " : L"") + x.date, Tiny, x.ransom ? Red : Dim, Right); text({ w.x + 6, w.y + 18, w.w - 12, 16 }, x.vendor, Small, White); text({ w.x + 6, w.y + 33, w.w - 12, 15 }, x.name, Tiny, Dim); }); r.cutTop(8);
    auto& c = *D.cables; section(r, TR(L"世界の海底ケーブル"), fmt(TR(L"%d本"), (int)c.size())); Rect b = r.cutTop(28); textbox("cbq", { b.x, b.y, b.w - 96, 28 }, q2, TR(L"ケーブル名で検索")); if (button({ b.r() - 90, b.y, 90, 28 }, TR(L"地球に表示"), gGlobe.showCables, Amber)) gGlobe.showCables = !gGlobe.showCables; r.cutTop(4); Rect n = r.cutBottom(18); text(n, TR(L"出典: TeleGeography (CC BY-NC-SA 3.0)"), Tiny, Dim); auto& iy = g.run(c, q2, 0, [](const Cable& x, const std::wstring& q) { return contains(x.name, q); });
    list(r, gScroll[TCyber][1], iy.size(), 25, [&](size_t i, Rect w) { auto& x = c[iy[i]]; if (rowBg(w, false)) { gGlobe.showCables = true; flyTo(x.lat, x.lon, 0.7f); } fill({ w.x + 6, w.y + 11, 16, 3 }, x.color); text({ w.x + 30, w.y, w.w - 36, w.h }, x.name, Small, Text); });
}
static bool gCamVideo = false, gCamBig = false;
static const std::vector<uint32_t>& camFilter() { static Filter f; return f.run(*D.cams, gQuery[TCams], gCamVideo, [](const Cam& c, const std::wstring& q) { return (!gCamVideo || !c.stream.empty()) && (contains(c.name, q) || contains(c.source, q)); }); }
static int gWallPage = 0;
static void tabCams(Rect r) {
    if (textbox("caq", r.cutTop(28), gQuery[TCams], TR(L"地名・道路名で検索 (例: ロンドン, 香港, Oakland)"))) gWallPage = 0; r.cutTop(5);
    static const wchar_t* src[] = { L"すべて", L"台湾", L"カリフォルニア", L"ミネソタ", L"アイオワ", L"カンザス", L"デラウェア", L"コロラド", L"インディアナ", L"ロンドン", L"香港", L"シンガポール", L"スペイン", L"フィンランド", L"アイスランド", L"ニュージーランド", L"オレゴン", L"ケンタッキー", L"ネブラスカ" };
    static std::shared_ptr<const std::vector<Cam>> seen; static bool has[19]; if (seen != D.cams) { seen = D.cams; for (int i = 0; i < 19; i++) { has[i] = !i; if (i) for (auto& c : *seen) if (c.source.rfind(src[i], 0) == 0) { has[i] = true; break; } } }
    Rect b0 = r.cutTop(26); if (button({ b0.x, b0.y, b0.w / 2 - 2, 25 }, TR(L"映像のみ"), gCamVideo, 0xE879F9)) { gCamVideo = !gCamVideo; gScroll[TCams][0] = {}; gWallPage = 0; } if (button({ b0.x + b0.w / 2 + 2, b0.y, b0.w / 2 - 2, 25 }, TR(L"9分割ウォール"), gWall, Amber)) { gWall = !gWall; gCamBig = false; } r.cutTop(4); int k = 0;
    for (int i = 0; i < 19; i++) { if (!has[i]) continue; Rect b{ r.x + (k % 4) * (r.w + 4) / 4, r.y + (k / 4) * 26, (r.w - 12) / 4, 23 }; k++; std::wstring q = i ? src[i] : L""; if (button(b, TR(src[i]), gQuery[TCams] == q)) { gQuery[TCams] = q; gScroll[TCams][0] = {}; gWallPage = 0; if (i && camFilter().empty()) gCamVideo = false; for (auto& c : *D.cams) if (i && c.source.rfind(q, 0) == 0) { flyTo(c.lat, c.lon, 0.12f); break; } } }
    r.cutTop((k + 3) / 4 * 26 + 2.f); auto& v = *D.cams; auto& ix = camFilter(); section(r, TR(L"公開カメラ"), fmt(L"%d / %d", (int)ix.size(), (int)v.size()));
    Rect n = r.cutBottom(36); text(n, TR(L"交通・道路管理機関が一般公開しているカメラのみを対象にしています。"), Tiny, Dim, Left, true); if (v.empty()) message(r, true, L"");
    list(r, gScroll[TCams][0], ix.size(), 38, [&](size_t i, Rect w) { auto& c = v[ix[i]]; if (rowBg(w, gSel.kind == KCam && gSel.id == c.id)) select({ KCam, c.id }, true); text({ w.x + 8, w.y + 2, w.w - 70, 20 }, c.name, Small, White); text({ w.x + 8, w.y + 20, w.w - 70, 16 }, c.source, Tiny, Dim); text({ w.x, w.y, w.w - 6, w.h }, c.stream.empty() ? TR(L"静止画") : c.clip() ? TR(L"短い録画") : TR(L"● ライブ"), Tiny, c.stream.empty() ? Dim : c.clip() ? Amber : Red, Right); });
}
static void tabSocial(Rect r) {
    static int kind = 0; static std::wstring v, tx, td; static const wchar_t* names[] = { L"X", L"TikTok", L"Discord", L"警告ワード" };
    static const wchar_t* hint[] = { L"検索語 / #タグ / from:公式アカウント", L"@アカウント名 または 動画URL", L"招待リンク または チャンネルID", L"通知したい単語" };
    Rect b = r.cutTop(26); for (int i = 0; i < 4; i++) if (button({ b.x + i * (b.w + 4) / 4, b.y, (b.w - 12) / 4, 26 }, names[i], kind == i)) kind = i; r.cutTop(5); Rect a = r.cutTop(28); bool go = textbox("sov", { a.x, a.y, a.w - 66, 28 }, v, hint[kind]); if (button({ a.r() - 60, a.y, 60, 28 }, TR(L"追加"), false, Green) || go) { feeds::addWatch((Watch)kind, v); v.clear(); } r.cutTop(6);
    auto& s = *D.social; section(r, TR(L"監視対象"), fmt(L"%d", (int)s.items.size())); Rect l = r.cutTop(std::min(r.h * 0.34f, std::max(60.f, s.items.size() * 54.f))); if (s.items.empty()) text(l, TR(L"監視する公開アカウント・検索語・サーバーを上で追加してください。"), Small, Dim, Left, true); int del = -1; std::string open;
    list(l, gScroll[TSocial][0], s.items.size(), 54, [&](size_t i, Rect w) { auto& x = s.items[i]; Rect d{ w.r() - 26, w.y + 5, 22, 20 }; bool dh = hot(d), cl = rowBg(w, false); float tx0 = w.x + 8; if (!x.image.empty()) { image({ w.x + 4, w.y + 4, 44, 46 }, x.image, 0, true); tx0 += 46; } text({ tx0, w.y + 3, w.r() - 36 - tx0, 19 }, std::wstring(TR(names[(int)x.kind])) + L"  " + x.value, Small, White); text({ tx0, w.y + 20, w.r() - 10 - tx0, 16 }, i18n::trNote(x.status), Tiny, x.err ? Amber : Green); text({ tx0, w.y + 35, w.r() - 10 - tx0, 16 }, x.line2, Tiny, Dim); button(d, L"×", false, Red); if (cl) { if (dh) del = (int)i; else open = x.link; } });
    if (del >= 0) feeds::removeWatch(del); if (!open.empty()) openUrl(open); r.cutTop(6);
    Rect k = r.cutBottom(112); section(k, TR(L"APIキー (この端末内に暗号化保存)")); auto key = [&](const char* id, const wchar_t* n, std::wstring& t) { Rect q = k.cutTop(28); k.cutTop(5); bool set = feeds::hasSecret(id); bool e = textbox(id, { q.x, q.y, q.w - 66, 28 }, t, std::wstring(n) + (set ? TR(L" : 登録済み") : TR(L" : 未登録")), true); if (button({ q.r() - 60, q.y, 60, 28 }, t.empty() && set ? TR(L"削除") : TR(L"保存"), false, t.empty() && set ? Red : Accent) || e) { if (!t.empty() || set) feeds::setSecret(id, t); t.clear(); } }; key("x_bearer", L"X Bearer Token", tx); key("discord_bot", L"Discord Bot Token", td);
    section(r, TR(L"検出した投稿"), s.alerts ? fmt(TR(L"警告 %d"), s.alerts) : fmt(L"%d", (int)s.posts.size())); if (s.alerts && gTab == TSocial) { static double t0 = 0; if (nowSec() - t0 > 6) { if (t0 > 0) feeds::clearAlerts(); t0 = nowSec(); } } if (s.posts.empty()) message(r, false, TR(L"まだありません"));
    list(r, gScroll[TSocial][1], s.posts.size(), 58, [&](size_t i, Rect w) { auto& p = s.posts[i]; if (rowBg(w, false)) openUrl(p.link); if (p.alert) fill(w, Red, 0.13f); text({ w.x + 6, w.y + 3, w.w - 90, 16 }, std::wstring(p.from == Watch::Keyword ? L"NEWS" : names[(int)p.from]) + L"  " + p.author + L"  " + p.where, Tiny, p.alert ? Red : Accent); text({ w.x, w.y + 3, w.w - 6, 16 }, agoText(p.t), Tiny, Dim, Right); text({ w.x + 6, w.y + 19, w.w - 12, 36 }, p.text, Small, Text, Left, true); });
}

static std::string gAiCat;
static void rangeBar(Rect q, float v, float lo, float hi, float a, float b, uint32_t c) { auto X = [&](float x) { return q.x + q.w * std::clamp((x - a) / std::max(1e-3f, b - a), 0.f, 1.f); }; float y = q.y + q.h / 2; round({ q.x, y - 1.5f, q.w, 3 }, 1.5f, Line); round({ X(lo), y - 2.5f, std::max(3.f, X(hi) - X(lo)), 5 }, 2.5f, c, 0.45f); circle(X(v), y, 4.5f, c); }
static uint32_t orgColor(const std::wstring& o) { static const uint32_t k[] = { 0x3B82F6, 0x10B981, 0xF59E0B, 0xD946EF, 0x06B6D4, 0xF43F5E, 0x84CC16, 0x8B5CF6, 0xEC4899, 0x14B8A6 }; unsigned h = 2166136261u; for (wchar_t c : lower(o.substr(0, 5))) h = (h ^ c) * 16777619u; return k[h % 10]; }
static void selectAi(const std::wstring& n) { select({ KAi, U8(n) }, false); auto v = feeds::aiModels.get(); for (auto& m : *v) if (m.name == n) for (auto& c : D.world->list) if (c.nameEn == m.country) flyTo(c.lat, c.lon, std::max(gGlobe.alt, 1.6f)); }
static void tabAi(Rect r) {
    static int cat = 0; static std::wstring q; static Scroll sc; static Filter f, g; static const wchar_t* cn[] = { L"総合知能", L"対話", L"Web開発", L"画像理解", L"画像生成", L"動画生成", L"検索", L"文書" }; static const char* cc[] = { "", "text", "webdev", "vision", "text_to_image", "text_to_video", "search", "document" };
    if (chips(r, cn, 8, 4, cat)) sc = {}; if (textbox("aiq", r.cutTop(28), q, TR(L"モデル名・開発元 (例: Claude, GPT, Google)"))) sc = {}; r.cutTop(6); Rect n = r.cutBottom(52); auto match = [](auto& m, const std::wstring& s) { return contains(m.name, s) || contains(m.org, s); };
    if (cat == 0) {
        auto v = feeds::aiModels.get(); text(n, TR(L"多数の試験結果をまとめた能力指数です。帯は推定の誤差で、帯が重なるモデル同士の順位は確定的ではありません。出典: Epoch AI (CC BY)"), Tiny, Dim, Left, true); if (v->empty()) { message(r, true, L""); return; } auto& ix = f.run(*v, q, 0, match); section(r, TR(L"賢いAIモデル順"), fmt(TR(L"%d モデル"), (int)ix.size())); float a = (*v)[std::min<size_t>(v->size() - 1, 60)].lo, b = (*v)[0].hi; for (size_t i = 0; i < std::min<size_t>(v->size(), 20); i++) b = std::max(b, (*v)[i].hi);
        list(r, sc, ix.size(), 52, [&](size_t i, Rect w) { auto& m = (*v)[ix[i]]; int k = (int)ix[i] + 1; if (rowBg(w, gSel.kind == KAi && gSel.id == U8(m.name))) selectAi(m.name); text({ w.x, w.y + 4, 30, 22 }, fmt(L"%d", k), k <= 3 ? Body : Small, k <= 3 ? Amber : Dim, Right); float bx = w.r() - 60; if (m.access == L"Limited access" || m.access == L"Unknown") bx -= badge(bx, w.y + 6, TR(L"限定公開"), Amber) + 4;
            text({ w.x + 38, w.y + 4, bx - w.x - 40, 22 }, m.name, Body, White); text({ w.x, w.y + 4, w.w - 6, 22 }, fmt(L"%.1f", m.score), Title, White, Right); circle(w.x + 42, w.y + 36, 3, orgColor(m.org)); text({ w.x + 50, w.y + 27, w.w * 0.44f, 18 }, m.org + L" · " + W(m.date), Tiny, Dim); rangeBar({ w.x + w.w * 0.62f, w.y + 28, w.w * 0.38f - 8, 16 }, m.score, m.lo, m.hi, a, b, orgColor(m.org)); });
    } else {
        text(n, TR(L"利用者が2つの回答を見比べて投票した結果です。帯は誤差の範囲です。出典: LMArena"), Tiny, Dim, Left, true); bool busy; auto v = feeds::arena(cc[cat], busy); if (!v) { message(r, busy, TR(L"取得できません")); return; } auto& ix = g.run(*v, q, cat, match); section(r, cn[cat], v->empty() ? L"" : W((*v)[0].date) + L" · " + fmt(TR(L"%d モデル"), (int)ix.size())); float a = v->back().lo, b = 0; for (auto& x : *v) { a = std::min(a, x.lo); b = std::max(b, x.hi); }
        list(r, sc, ix.size(), 52, [&](size_t i, Rect w) { auto& m = (*v)[ix[i]]; auto base = m.name.substr(0, m.name.find(L" (")); if (rowBg(w, gSel.kind == KAi && gSel.id == U8(base))) selectAi(base); text({ w.x, w.y + 4, 30, 22 }, fmt(L"%d", m.rank), m.rank <= 3 ? Body : Small, m.rank <= 3 ? Amber : Dim, Right); float bx = w.r() - 60; if (m.open) bx -= badge(bx, w.y + 6, TR(L"オープン"), Green) + 4;
            text({ w.x + 38, w.y + 4, bx - w.x - 40, 22 }, m.name, Body, White); text({ w.x, w.y + 4, w.w - 6, 22 }, fmt(L"%.0f", m.rating), Title, White, Right); circle(w.x + 42, w.y + 36, 3, orgColor(m.org)); text({ w.x + 50, w.y + 27, w.w * 0.5f, 18 }, m.org + L" · " + fmt(TR(L"%s 票"), commas(m.votes).c_str()), Tiny, Dim); rangeBar({ w.x + w.w * 0.62f, w.y + 28, w.w * 0.38f - 8, 16 }, m.rating, m.lo, m.hi, a, b, orgColor(m.org)); });
    }
}
static void aiDetail(Rect r) {
    auto v = feeds::aiModels.get(); std::wstring n = W(gSel.id), key = feeds::aiBase(n); const AiModel* m = nullptr; size_t k = 0; for (; k < v->size(); k++) if (feeds::aiBase((*v)[k].name) == key) { m = &(*v)[k]; break; } text(r.cutTop(28), m ? m->name : n, Head, White); if (!m) { text(r, TR(L"このモデルの総合指数はまだ公表されていません。"), Small, Dim, Left, true); return; }
    kv(r, TR(L"総合順位"), fmt(TR(L"%d位 / %d"), (int)k + 1, (int)v->size()), Amber); kv(r, TR(L"能力指数 (誤差範囲)"), fmt(L"%.1f  (%.1f–%.1f)", m->score, m->lo, m->hi), White); kv(r, TR(L"対話の人気評価"), m->rank ? fmt(TR(L"%.0f  (%d位)"), m->arena, m->rank) : L"--"); kv(r, TR(L"開発元"), m->org); kv(r, TR(L"国"), m->country); kv(r, TR(L"公開日"), W(m->date)); kv(r, TR(L"提供形態"), m->access);
    kv(r, TR(L"料金 入力 / 出力 (100万トークン)"), m->in >= 0 ? fmt(L"$%.2f / $%.2f", m->in, m->out) : L"--"); kv(r, TR(L"一度に扱える量"), m->ctx ? commas(m->ctx) + L" tokens" : L"--"); r.cutTop(8);
    section(r, TR(L"同じ開発元のモデル")); static Scroll sc; std::vector<size_t> ix; for (size_t i = 0; i < v->size(); i++) if ((*v)[i].org == m->org) ix.push_back(i); std::wstring go; list(r, sc, ix.size(), 25, [&](size_t i, Rect w) { auto& x = (*v)[ix[i]]; if (rowBg(w, &x == m)) go = x.name; text({ w.x + 6, w.y, w.w - 110, w.h }, x.name, Small, Text); text({ w.x, w.y, w.w - 6, w.h }, fmt(TR(L"%d位   %.1f"), (int)ix[i] + 1, x.score), Small, Dim, Right); }); if (!go.empty()) selectAi(go);
}

// ---- 通知
struct Rule { int kind; double val; std::wstring arg; bool armed = false; double last = 0; };     // 0 価格以上 1 価格以下 2 航空機 3 地震 4 衛星通過 5 磁気嵐 6 災害 7 打ち上げ直前 8 小惑星。番号で保存するので、追加は末尾に
struct Fired { double t; std::wstring text; int tab; }; static std::vector<Rule> gRules; static std::deque<Fired> gFired; static std::vector<std::pair<Picked, std::wstring>> gFavs;
static const wchar_t* kRule[] = { L"価格が以上", L"価格が以下", L"航空機", L"地震", L"衛星の通過", L"磁気嵐", L"災害", L"打ち上げ直前", L"小惑星の接近" }; constexpr int kRules = (int)std::size(kRule);
// 通知音。種類ごとに選べる。短い音を計算で作る
static const wchar_t* kSound[] = { L"標準", L"チャイム", L"ベル", L"警報", L"ソナー", L"鳴らさない" }; static int gRuleSound[kRules] = { 0, 0, 1, 3, 4, 2, 3, 1, 4 };
static void playSound(int k) {
    if (k <= 0) { MessageBeep(MB_ICONASTERISK); return; } if (k >= 5) return; static std::vector<char> wav[5]; auto& w = wav[k];
    if (w.empty()) { constexpr int R = 44100; struct N { double f, t, len; }; static const std::vector<N> tune[] = { {}, { { 659.3, 0, 1.0 }, { 830.6, 0.16, 1.0 }, { 987.8, 0.32, 1.3 } }, { { 1318.5, 0, 1.6 } }, { { 740, 0, 0.22 }, { 988, 0.25, 0.22 }, { 740, 0.5, 0.22 }, { 988, 0.75, 0.3 } }, { { 523.3, 0, 1.5 }, { 523.3, 0.75, 1.0 } } };
        double len = 0; for (auto& n : tune[k]) len = std::max(len, n.t + n.len); int n = (int)(len * R); std::vector<double> v(n); for (auto& q : tune[k]) for (int i = 0; i < (int)(q.len * R) && i + (int)(q.t * R) < n; i++) { double t = (double)i / R, e = std::min(1.0, t * 200) * (k == 3 ? std::min(1.0, (q.len - t) * 40) : exp(-t * (k == 4 ? 4 : 3.2))), s = sin(2 * kPi * q.f * t) + (k == 2 ? 0.5 * sin(2 * kPi * q.f * 2.76 * t) * exp(-t * 4) : 0.2 * sin(4 * kPi * q.f * t)); v[i + (int)(q.t * R)] += s * e; }
        double m = 1e-9; for (double x : v) m = std::max(m, fabs(x)); struct H { char a[4]; uint32_t size; char b[8]; uint32_t sixteen; uint16_t fmt, ch; uint32_t rate, bytes; uint16_t align, bits; char d[4]; uint32_t data; } h{ { 'R', 'I', 'F', 'F' }, 36u + n * 2, { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' }, 16, 1, 1, R, R * 2, 2, 16, { 'd', 'a', 't', 'a' }, (uint32_t)n * 2 }; w.resize(sizeof h + n * 2); memcpy(w.data(), &h, sizeof h); for (int i = 0; i < n; i++) { int16_t x = (int16_t)(v[i] / m * 11000); memcpy(w.data() + sizeof h + i * 2, &x, 2); } }
    PlaySoundW((LPCWSTR)w.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
static std::wstring storePath(const wchar_t* n) { return dataDir() + L"\\" + n; }
static void saveSettings();
static void saveStore() { if (gShot) return; std::string a, b; for (auto& x : gRules) a += std::to_string(x.kind) + "\t" + std::to_string(x.val) + "\t" + U8(x.arg) + "\n"; for (auto& x : gFavs) b += std::to_string(x.first.kind) + "\t" + x.first.id + "\t" + U8(x.second) + "\n"; writeFile(storePath(L"alerts.txt"), a); writeFile(storePath(L"favorites.txt"), b); }
static void loadStore() { std::string b; if (readFile(storePath(L"alerts.txt"), b)) { std::istringstream s(b); for (std::string l; std::getline(s, l);) { size_t p = l.find('\t'), q = l.find('\t', p + 1); if (q == std::string::npos) continue; int k = atoi(l.c_str()); if (k >= 0 && k < (int)std::size(kRule)) gRules.push_back({ k, atof(l.c_str() + p + 1), W(l.substr(q + 1)) }); } }
    if (readFile(storePath(L"favorites.txt"), b)) { std::istringstream s(b); for (std::string l; std::getline(s, l);) { size_t p = l.find('\t'), q = l.find('\t', p + 1); if (q != std::string::npos) gFavs.push_back({ { atoi(l.c_str()), l.substr(p + 1, q - p - 1) }, W(l.substr(q + 1)) }); } } }
static void notify(const std::wstring& s, int tab, int rule = -1) {
    gFired.push_front({ nowSec(), s, tab }); if (gFired.size() > 200) gFired.pop_back(); if (gShot) return; if (gSound) playSound(rule >= 0 && rule < kRules ? gRuleSound[rule] : 0);
    static bool made = false; NOTIFYICONDATAW n{ sizeof n }; n.hWnd = gWnd; n.uID = 1; n.uFlags = NIF_ICON | NIF_TIP | NIF_INFO; n.hIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED); wcscpy_s(n.szTip, L"WORLD MONITOR"); wcscpy_s(n.szInfoTitle, L"WORLD MONITOR"); wcsncpy_s(n.szInfo, s.c_str(), _TRUNCATE); n.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND; Shell_NotifyIconW(made ? NIM_MODIFY : NIM_ADD, &n); made = true;
}
static void tickTimer();
static void tickRules() {      // 最小化中も動く
    tickTimer(); static double next = 0; double now = nowSec(); if (now < next) return; next = now + 2; static std::unordered_map<std::string, double> hexes; static std::map<std::string, bool> quakes; static bool q0 = false;
    for (auto& x : gRules) {
        if (x.kind < 2) { for (auto& c : *D.coins) if (lower(W(c.sym)) == lower(x.arg) && c.price > 0) { bool hit = x.kind == 0 ? c.price >= x.val : c.price <= x.val; if (hit && !x.armed) notify(W(c.sym) + L"  $" + money(c.price) + L"  (" + TR(kRule[x.kind]) + L" $" + money(x.val) + L")", TCrypto, x.kind); x.armed = hit; } }
        else if (x.kind == 2) { std::wstring q = lower(x.arg), names; int n = 0; for (auto& p : *D.planes) if (!p.ground && now - p.t < 120 && (p.key.rfind(q, 0) == 0 || p.key.find(L" " + q) != std::wstring::npos)) { double& s = hexes[U8(q) + p.hex]; if (now - s > 1800 && n++ < 3) names += (names.empty() ? L"" : L", ") + (p.callsign.empty() ? W(p.hex) : p.callsign); s = now; } if (n) notify(fmt(TR(L"航空機「%s」を検出: %d 機"), x.arg.c_str(), n) + L"  " + names, TPlanes, 2); }
        else if (x.kind == 4) { if (auto* c = country()) { int i = -1; if (D.sats->sats) for (size_t k = 0; k < D.sats->sats->size(); k++) if (contains((*D.sats->sats)[k].name, lower(x.arg))) { i = (int)k; break; } if (i >= 0) { bool b; if (auto p = feeds::passes((*D.sats->sats)[i], *c, b)) for (auto& s : *p) if (s.rise > now && s.rise - now < 600 && fabs(x.last - s.rise) > 900) { x.last = s.rise; notify((*D.sats->sats)[i].name + L"  " + fmt(TR(L"あと%d分で上空を通過 (最大仰角 %.0f°)"), (int)((s.rise - now) / 60) + 1, s.elev), TSpace, 4); break; } } } }
        else if (x.kind == 7) { static std::map<std::wstring, double> done; auto l = feeds::launches.get(); for (auto& q : *l) { double d = q.t - now; if (d < 0 || d > x.val * 60) continue; std::wstring k = q.name + fmt(L"|%g", x.val); double& t = done[k]; if (fabs(t - q.t) < 3600) continue; t = q.t; notify(fmt(TR(L"あと%d分で打ち上げ  %s"), (int)(d / 60) + 1, q.name.c_str()) + L"  (" + q.status + L")", TSpace, 7); } }
        else if (x.kind == 8) { static std::set<std::string> done; for (auto& a : *D.approaches) { double d = a.t - now; if (d < 0 || d > 86400 || a.km > x.val * 384400 || !done.insert(a.des + "|" + std::to_string(x.val)).second) continue; notify(fmt(TR(L"小惑星 %s が接近  月の%.2f倍の距離"), a.name.c_str(), a.km / 384400) + L"  " + clockText(a.t, true, true).substr(5, 11), TSpace, 8); } }
    }
    if (auto s = feeds::spaceWx.get(); !s->kp.empty() && now - s->t < 3 * 3600) for (auto& x : gRules) if (x.kind == 5) { float kp = s->kp.back(); bool hit = kp >= x.val - 0.005; if (hit && !x.armed) notify(fmt(TR(L"磁気嵐 Kp %.1f  (基準 %.1f 以上)"), kp, x.val), TSpace, 5); x.armed = hit; }
    static std::map<std::string, bool> haz; static bool h0 = false; if (!D.hazards->empty()) { int n = 0; for (auto& h : *D.hazards) { if (!haz.emplace(h.id, true).second || !h0) continue; for (auto& x : gRules) if (x.kind == 6 && (contains(h.title, lower(x.arg)) || contains(hazardName(h.kind), lower(x.arg)))) { if (n++ < 3) notify(std::wstring(hazardName(h.kind)) + L"  " + h.title, THazard, 6); break; } } h0 = true; }
    if (!D.quakes->empty()) { for (auto& q : *D.quakes) { if (quakes.count(q.url)) continue; quakes[q.url] = true; if (q0 && now - q.t < 7200) for (auto& x : gRules) if (x.kind == 3 && q.mag >= x.val) { notify(fmt(TR(L"地震 M%.1f  %s"), q.mag, q.place.c_str()), THazard, 3); break; } } q0 = true; }
    if (hexes.size() > 60000) hexes.clear();
}
static void drawToasts() { double now = nowSec(); if (now - gCopied < 1.6) { float w = textWidth(TR(L"コピーしました"), Small) + 28; Rect b{ gW / 2 - w / 2, gH - 80, w, 30 }; round(b, 15, Raise, 0.97f); stroke(b, Line); text(b, TR(L"コピーしました"), Small, White, Center); } float y = gView.y + 58; int n = 0; for (auto& f : gFired) { double a = now - f.t; if (a > 8 || n++ > 3) break; float k = (float)std::min({ 1.0, a * 5, (8 - a) * 2 }), w = std::min(360.f, gView.w - 24); Rect b{ gView.r() - w - 12 + (1 - k) * 30, y, w, 46 }; block(b); round(b, 8, Raise, 0.97f * k); stroke(b, Accent, 0.6f * k); text({ b.x + 10, b.y, 24, b.h }, L"\uEA8F", Icon, Accent, Center, false, k); text({ b.x + 42, b.y + 5, b.w - 52, 38 }, f.text, Small, White, Left, true, k); if (clicked(b)) gTab = f.tab; y += 52; } }
static bool isFav(const Picked& p) { for (auto& f : gFavs) if (f.first == p) return true; return false; }
static void toggleFav(const Picked& p, const std::wstring& n) { for (size_t i = 0; i < gFavs.size(); i++) if (gFavs[i].first == p) { gFavs.erase(gFavs.begin() + i); saveStore(); return; } gFavs.push_back({ p, n }); saveStore(); }
static void tabAlerts(Rect r) {
    static int kind = 0; static std::wstring v, err; static const wchar_t* hint[] = { L"例: BTC 60000", L"例: BTC 40000", L"例: JAL、B789、Japan", L"例: 6.0 (マグニチュード)", L"例: ISS (選択中の国の首都を通過)", L"例: 5 (Kp指数。5以上が磁気嵐)", L"例: 火山、暴風雨、Iceland", L"例: 30 (打ち上げの何分前に知らせるか)", L"例: 1 (月までの距離の何倍以内か)" }; section(r, TR(L"通知を追加")); if (chips(r, kRule, kRules, 3, kind)) err.clear();
    Rect a = r.cutTop(28); float bw = std::max(64.f, textWidth(L"追加", Small) + 18); bool go = textbox("alv", { a.x, a.y, a.w - bw - 6, 28 }, v, hint[kind]); if (button({ a.r() - bw, a.y, bw, 28 }, TR(L"追加"), true) || go) { Rule x{ kind, 0, {} }; std::wstring s = W(trim(U8(v))); size_t p = s.find_first_of(L" \u3000"); if (kind < 2) { x.arg = s.substr(0, p); x.val = p == std::wstring::npos ? 0 : _wtof(s.c_str() + p + 1); bool known = false; for (auto& c : *D.coins) known |= lower(W(c.sym)) == lower(x.arg); if (!known || x.val <= 0) x.arg.clear(); } else if (kind == 3) { x.val = _wtof(s.c_str()); if (x.val > 0) x.arg = L"M"; } else if (kind == 5) { x.val = _wtof(s.c_str()); if (x.val >= 1 && x.val <= 9) x.arg = L"Kp"; } else if (kind >= 7) { x.val = _wtof(s.c_str()); if (x.val > 0 && x.val <= (kind == 7 ? 1440 : 20)) x.arg = kind == 7 ? L"min" : L"LD"; } else x.arg = s; if (x.arg.empty()) err = TR(L"例のとおりに入力してください"); else { gRules.push_back(x); v.clear(); err.clear(); saveStore(); } }
    r.cutTop(4); if (!err.empty()) text(r.cutTop(20), err, Tiny, Red); section(r, fmt(TR(L"「%s」の通知音"), TR(kRule[kind])), gSound ? L"" : TR(L"設定で消音中")); if (chips(r, kSound, 6, 3, gRuleSound[kind])) { if (!gShot) playSound(gRuleSound[kind]); saveSettings(); } r.cutTop(4); int del = -1; section(r, TR(L"有効な通知"), fmt(L"%d", (int)gRules.size())); Rect l = r.cutTop(std::min(r.h * 0.26f, std::max(30.f, gRules.size() * 32.f))); if (gRules.empty()) text(l.top(24), TR(L"まだありません"), Small, Dim);
    list(l, gScroll[TAlerts][0], gRules.size(), 32, [&](size_t i, Rect w) { auto& x = gRules[i]; rowBg(w, false); text({ w.x + 6, w.y, w.w - 40, w.h }, TR(kRule[x.kind]) + (L"   " + (x.kind < 2 ? x.arg + L"  $" + money(x.val) : x.kind == 3 ? fmt(L"M%.1f+", x.val) : x.kind == 5 ? fmt(L"Kp %.1f+", x.val) : x.kind == 7 ? fmt(TR(L"%.0f分前"), x.val) : x.kind == 8 ? fmt(TR(L"月の%.1f倍以内"), x.val) : x.arg)), Small, Text); if (iconButton({ w.r() - 30, w.y + 4, 24, 24 }, L"\uE8BB", Dim)) del = (int)i; }); if (del >= 0) { gRules.erase(gRules.begin() + del); saveStore(); } r.cutTop(8);
    section(r, TR(L"お気に入り"), fmt(L"%d", (int)gFavs.size())); l = r.cutTop(std::min(r.h * 0.42f, std::max(44.f, gFavs.size() * 32.f))); if (gFavs.empty()) text(l.top(40), TR(L"対象を選び、右上の☆を押すと追加できます。"), Small, Dim, Left, true); static const wchar_t* ic[] = { L"", L"\uE709", L"\uEC05", L"\uE722", L"\uE774", L"\uE7BA", L"\uE7E3", L"\uE81D", L"\uE7BA", L"\uE99A", L"\uE707", L"\uE706", L"\uE7C0", L"\uE7BA", L"\uE7BA", L"\uE7C1" }; int rm = -1; Picked open;
    list(l, gScroll[TAlerts][1], gFavs.size(), 32, [&](size_t i, Rect w) { auto& x = gFavs[i]; Rect d{ w.r() - 30, w.y + 4, 24, 24 }; bool dh = hot(d); if (rowBg(w, gSel == x.first) && !dh) open = x.first; text({ w.x + 4, w.y, 26, w.h }, ic[std::clamp(x.first.kind, 0, (int)KBase)], Icon, Accent, Center); text({ w.x + 36, w.y, w.w - 72, w.h }, x.second, Small, Text); if (iconButton(d, L"\uE8BB", Dim)) rm = (int)i; }); if (rm >= 0) { gFavs.erase(gFavs.begin() + rm); saveStore(); } if (open.kind == KAi) selectAi(W(open.id)); else if (open.kind) select(open, true); r.cutTop(8);
    section(r, TR(L"通知の履歴"), fmt(L"%d", (int)gFired.size())); if (gFired.empty()) text(r.top(24), TR(L"まだありません"), Small, Dim); list(r, gScroll[TAlerts][2], gFired.size(), 42, [&](size_t i, Rect w) { auto& x = gFired[i]; if (rowBg(w, false)) gTab = x.tab; text({ w.x + 6, w.y + 3, w.w - 12, 20 }, x.text, Small, Text); text({ w.x + 6, w.y + 22, w.w - 12, 16 }, agoText(x.t), Tiny, Dim); });
}

// ---- 地図ツール
static void startCapture(int h) { gCapH = h; gCapT0 = nowSec(); gCapIdle = 0; gCapNow = false; gCapNote.clear(); gGlobe.captureH = h; gGlobe.captureW = h * 16 / 9; }
static void stopCapture() { gCapH = gGlobe.captureW = gGlobe.captureH = 0; }
static std::wstring viewId() { return fmt(L"%.6f,%.6f,%.7f,%.1f,%.1f", gGlobe.lat, gGlobe.lon, gGlobe.alt, gGlobe.tilt, gGlobe.heading); }
static double measured() { double s = 0; for (size_t i = 1; i < gMeas.size(); i++) s += feeds::groundKm(gMeas[i - 1].first, gMeas[i - 1].second, gMeas[i].first, gMeas[i].second); return s; }
static std::wstring distStr(double km) { return km < 10 ? commas(std::round(km * 1000)) + L" m" : km < 1000 ? fmt(L"%.1f km", km) : commas(km) + L" km"; }
static bool covered();
#include "tabs_map.inl"
static void toolPlaces(Rect r);
static void tabTools(Rect r) {
    static const wchar_t* sub[] = { L"画像・保存", L"計測・経路", L"昔の写真", L"場所" }; chips(r, sub, 4, 4, gToolSub); r.cutTop(4); if (gToolSub == 1) { toolMeasure(r); return; } if (gToolSub == 2) { toolEra(r); return; } if (gToolSub == 3) { toolPlaces(r); return; }
    section(r, TR(L"表示中の地図を画像で保存")); Rect b = r.cutTop(28); float w = (b.w - 8) / 3;
    if (!gCapH) { if (button({ b.x, b.y, w, 28 }, L"4K (3840×2160)")) startCapture(2160); if (button({ b.x + w + 4, b.y, w, 28 }, L"8K (7680×4320)")) startCapture(4320); if (button({ b.x + 2 * (w + 4), b.y, w, 28 }, TR(L"保存先を開く")) && !gCapDir.empty()) ShellExecuteW(gWnd, L"open", gCapDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
    else { if (button({ b.x, b.y, b.w * 0.6f - 2, 28 }, TR(L"今の状態で保存"), true)) gCapNow = true; if (button({ b.x + b.w * 0.6f + 2, b.y, b.w * 0.4f - 2, 28 }, TR(L"中止"), false, Red)) stopCapture(); }
    Rect a = r.cutTop(30); text({ a.x, a.y, a.w - 46, a.h }, TR(L"航空機やカメラなどの記号も入れる"), Small, Text); toggle(a, gCapMarks);
    text(r.cutTop(32), gCapH ? fmt(TR(L"細かい画像を受信中… 残り %d"), (int)gGlobe.pending()) : gCapNote.empty() ? TR(L"必要な画像がそろうまで待ってから保存します。元の画像より細かくはなりません。") : gCapNote, Tiny, gCapH ? Accent : Dim, Left, true); r.cutTop(4);
    float v = tilenet::rate(); section(r, TR(L"画像の細かさ"), v > 0 ? fmt(TR(L"受信速度 %.1f Mbps"), v * 8 / 1e6) : L""); static const wchar_t* q[] = { L"通信節約", L"標準", L"高精細" }; if (chips(r, q, 3, 3, gDetail)) saveSettings();
    text(r.cutTop(32), tilenet::slow() ? TR(L"低速回線向けに動作中: 粗い画像から順に表示し、同時に受信する数を減らしています。") : TR(L"回線が遅いときは、自動で粗い画像から順に表示します。"), Tiny, tilenet::slow() ? Amber : Dim, Left, true); r.cutTop(4);
    auto s = tilenet::area(); section(r, TR(L"通信なしで見る"), s.total ? fmt(L"%d / %d", s.done, s.total) : L""); b = r.cutTop(28); if (s.busy) { if (button(b, TR(L"保存を中止"), false, Red)) tilenet::cancelArea(); } else if (button(b, TR(L"この範囲の地図を保存"))) tilenet::saveArea(gGlobe.lat, gGlobe.lon, gGlobe.alt);
    b = r.cutTop(12); round({ b.x, b.y + 5, b.w, 4 }, 2, Line); if (s.total) round({ b.x, b.y + 5, b.w * s.done / s.total, 4 }, 2, s.failed ? Amber : Green);
    text(r.cutTop(32), s.failed ? fmt(TR(L"%d 枚を受信できませんでした。もう一度押すと、足りない分だけ取得します。"), s.failed) : TR(L"表示範囲の画像と標高を最大1,000地点分保存します。狭い範囲ほど細かく保存できます。"), Tiny, s.failed ? Amber : Dim, Left, true); r.cutTop(4);
}
static void toolPlaces(Rect r) {
    Rect a = r.cutTop(30), b; text({ a.x, a.y, a.w - 46, a.h }, TR(L"オーロラ予報を地球に表示"), Small, Text); if (toggle(a, gLAurora) && gLAurora && gGlobe.alt < 1) flyTo(gGlobe.lat < 0 ? -68 : 65, gGlobe.lon, 1.8f); text(r.cutTop(18), TR(L"出典: NOAA SWPC。色が赤いほど見える確率が高い"), Tiny, Dim); r.cutTop(6);
    static std::wstring nm; section(r, TR(L"場所を保存")); b = r.cutTop(28); float bw = std::max(60.f, textWidth(L"保存", Small) + 18); bool go = textbox("plc", { b.x, b.y, b.w - bw - 6, 28 }, nm, TR(L"名前 (空欄なら国名と座標)"));
    if (button({ b.r() - bw, b.y, bw, 28 }, TR(L"保存"), true) || go) { std::wstring n = W(trim(U8(nm))); for (auto& c : n) if (c == L'\t') c = L' '; if (n.empty()) { auto* c = D.world->at(gGlobe.lat, gGlobe.lon); n = (c ? cname(c) + L"  " : std::wstring()) + fmt(L"%.3f, %.3f", gGlobe.lat, gGlobe.lon); } gFavs.push_back({ { KPlace, U8(viewId()) }, n }); nm.clear(); saveStore(); } r.cutTop(4);
    static Scroll sc; std::vector<size_t> ix; for (size_t i = 0; i < gFavs.size(); i++) if (gFavs[i].first.kind == KPlace) ix.push_back(i); int del = -1, open = -1; if (ix.empty()) text(r.top(22), TR(L"まだありません"), Small, Dim);
    list(r, sc, ix.size(), 28, [&](size_t i, Rect q) { Rect d{ q.r() - 28, q.y + 2, 24, 24 }; bool dh = hot(d); if (rowBg(q, false) && !dh) open = (int)ix[i]; text({ q.x + 6, q.y, q.w - 40, q.h }, gFavs[ix[i]].second, Small, Text); if (iconButton(d, L"\uE8BB", Dim)) del = (int)ix[i]; }); if (del >= 0) { gFavs.erase(gFavs.begin() + del); saveStore(); } else if (open >= 0) { Picked p = gFavs[open].first; select(p, true); }
}

#include "tabs_util.inl"
// ---- 設定
static void applyLang(const std::string& c) { i18n::set(c, gAuto); ui::setLocale(i18n::bcp47()); feeds::languageChanged(); }
static void tabSettings(Rect r) {
    bool ch = false; static std::wstring q; auto& L = i18n::languages(); section(r, TR(L"言語"), fmt(TR(L"%d 言語"), (int)L.size())); textbox("lgq", r.cutTop(28), q, TR(L"言語を検索 (例: English, 中文, Español)")); r.cutTop(4); std::wstring s = lower(q); static std::vector<int> ix; static std::wstring key; std::wstring k = s + L"|" + W(i18n::code()); if (k != key || ix.empty()) { key = k; ix.clear(); for (int i = 0; i < (int)L.size(); i++) if (contains(L[i].native, s) || contains(i18n::displayName(L[i].code), s) || lower(W(L[i].code)).rfind(s, 0) == 0) ix.push_back(i); }
    const bool tight = r.h < 530; std::string pick; list(r.cutTop(std::max(96.f, r.h - (tight ? 358 : 420))), gScroll[TSettings][0], ix.size(), 32, [&](size_t i, Rect w) { auto& x = L[ix[i]]; if (rowBg(w, x.code == i18n::code())) pick = x.code; text({ w.x + 8, w.y, w.w * 0.42f, w.h }, x.native, Small, White); float bw = x.builtin ? badge(w.r() - 6, w.y + 7, TR(L"同梱"), Green) : badge(w.r() - 6, w.y + 7, TR(L"自動翻訳"), Dim); text({ w.x + w.w * 0.46f, w.y, w.w * 0.54f - bw - 14, w.h }, i18n::displayName(x.code), Tiny, Dim); }); if (!pick.empty()) { applyLang(pick); ch = true; }
    auto p = i18n::progress(); Rect b = r.cutTop(34); round({ b.x, b.y + 6, b.w, 4 }, 2, Line); round({ b.x, b.y + 6, b.w * p.have / std::max(1, p.total), 4 }, 2, Accent); text({ b.x, b.y + 13, b.w, 18 }, p.busy ? fmt(TR(L"翻訳中 %d / %d"), p.have, p.total) : !p.note.empty() ? p.note : fmt(TR(L"翻訳済み %d / %d"), p.have, p.total), Tiny, p.note.empty() ? Dim : Amber);
    auto row = [&](const wchar_t* n, bool& v) { Rect a = r.cutTop(30); line(a.x, a.b() - .5f, a.r(), a.b() - .5f, Line, 0.55f); text({ a.x, a.y, a.w - 46, a.h }, n, Small, Text); if (toggle(a, v)) ch = true; }; auto pair = [&](const wchar_t* n, const wchar_t* a0, const wchar_t* a1, bool& v) { Rect a = r.cutTop(32); line(a.x, a.b() - .5f, a.r(), a.b() - .5f, Line, 0.55f); text({ a.x, a.y, a.w - 190, a.h }, n, Small, Text); if (button({ a.r() - 184, a.y + 4, 90, 24 }, a0, !v)) { v = false; ch = true; } if (button({ a.r() - 90, a.y + 4, 90, 24 }, a1, v)) { v = true; ch = true; } };
    bool was = gAuto; row(TR(L"足りない訳を自動翻訳で補う"), gAuto); if (gAuto && !was) i18n::set(i18n::code(), true); r.cutTop(6); section(r, TR(L"表示")); Rect a = r.cutTop(32); text({ a.x, a.y, 110, a.h }, TR(L"テーマ色"), Small, Text); for (int i = 0; i < 9; i++) { float x = a.r() - 12 - (8 - i) * (a.w < 330 ? 22.f : 26.f), y = a.y + 16; if (kAccents[i] == Accent) circle(x, y, 11, White); circle(x, y, 8.5f, kAccents[i]); if (clicked({ x - 12, y - 12, 24, 24 })) { Accent = kAccents[i]; ch = true; } }
    pair(TR(L"気温"), L"°C", L"°F", gFahr); pair(TR(L"高度と速度"), L"m · km/h", L"ft · kt", gAvia); row(TR(L"ハッカー風の走査線と起動画面"), gFx); row(TR(L"通知音"), gSound); row(TR(L"リンクをアプリの中で開く"), gInApp); if (!tight) { r.cutTop(4); Rect k = r.cutTop(30); text(k, TR(L"Ctrl+K 検索   F9 パネルを隠す   F11 全画面   Space 音楽の一時停止"), Tiny, Dim, Left, true); } r.cutTop(4); section(r, TR(L"音楽の全曲を開くサービス")); static const wchar_t* sv[] = { L"YouTube Music", L"Spotify", L"Apple Music" }; if (chips(r, sv, 3, 3, gSvc)) ch = true;
    if (r.h >= 28) text(r.cutTop(34), TR(L"画面デザインは Tremor (Apache License 2.0) を C++ に移植したものです。自動翻訳は MyMemory を使い、画面の固定文言だけを送信します。"), Tiny, Dim, Left, true); if (ch && !gShot) saveSettings();
}

// ---- 全体検索 (Ctrl+K)
static bool gPal = false; static std::wstring gPalQ; struct Hit { const wchar_t* icon; std::wstring title, sub; std::function<void()> go; };
static void goTab(int i) { gTab = i; if (i == TBases) gLBase = true; if (i == TPlanes) gLPlane = true; if (i == TSats) gLSat = true; if (i == TCams) gLCam = true; if (i == TWeather) gLTemp = true; if (i == TShips) gLShip = true; if (i == TTrains) gLTrain = true; if (i == THazard) gLHazard = true; if (i == TCyber) gGlobe.showCables = true; }
static std::vector<Hit> findAll(const std::wstring& raw) {
    std::vector<Hit> h; std::wstring q = lower(raw); for (int i = 0; i < TabCount; i++) if (contains(TR(kTabs[i]), q)) h.push_back({ kIcons[i], TR(kTabs[i]), TR(L"画面"), [i] { goTab(i); } }); if (q.empty()) return h; { double a, b; std::wstring c = q; for (auto& x : c) if (x == L',' || x == L'、' || x == L'，') x = L' '; wchar_t rest[2]; if (swscanf_s(c.c_str(), L"%lf %lf %1s", &a, &b, rest, 2) == 2 && fabs(a) <= 90 && fabs(b) <= 180) h.push_back({ L"\uE707", fmt(L"%.5f, %.5f", a, b), TR(L"この座標へ移動"), [a, b] { gSel = {}; gFollow = false; flyTo(a, b, 0.01f); } }); } auto cap = [&, n = size_t(0)](bool reset = false) mutable { if (reset) n = h.size(); return h.size() - n >= 6; };
    cap(true); for (auto& c : D.world->list) if (!cap() && c.iso2[0] != '~' && (contains(cname(c), q) || contains(c.nameEn, q) || contains(c.nameJa, q) || contains(c.capital, q))) h.push_back({ L"\uE774", cname(c), c.capital, [id = c.iso2] { gIso = id; gSel = {}; if (auto* x = D.world->find(id)) flyTo(x->lat, x->lon, 1.2f); } });
    cap(true); auto ai = feeds::aiModels.get(); for (size_t i = 0; i < ai->size(); i++) if (!cap() && (contains((*ai)[i].name, q) || contains((*ai)[i].org, q))) h.push_back({ kIcons[TAi], (*ai)[i].name, fmt(TR(L"%d位   %.1f"), (int)i + 1, (*ai)[i].score), [n = (*ai)[i].name] { gTab = TAi; selectAi(n); } });
    cap(true); for (auto& a : *D.airports) if (!cap() && (lower(W(a.iata)) == q || contains(a.name, q) || contains(a.city, q))) h.push_back({ L"\uE81D", W(a.iata) + L"  " + a.name, TR(L"空港"), [id = a.icao] { gLAirport = true; select({ KAirport, id }, true); } });
    cap(true); for (auto& p : *D.planes) if (!cap() && p.key.find(q) != std::wstring::npos) h.push_back({ kIcons[TPlanes], p.callsign.empty() ? W(p.hex) : p.callsign, p.country + L"  " + p.type, [id = p.hex] { gLPlane = true; select({ KPlane, id }, true); } });
    cap(true); if (D.sats->sats) for (auto& s : *D.sats->sats) if (!cap() && contains(s.name, q)) h.push_back({ kIcons[TSats], s.name, TR(L"人工衛星"), [id = std::to_string(s.id)] { gLSat = true; select({ KSat, id }, true); } });
    cap(true); for (auto& s : gSpace) if (!cap() && (contains(TR(s.name), q) || contains(s.name, q))) h.push_back({ kIcons[TSolar], TR(s.name), TR(L"太陽系"), [id = std::to_string(s.id)] { gTab = TSolar; select({ KSpace, id }, true); } });
    cap(true); for (auto& s : *D.ships) if (!cap() && contains(s.name, q)) h.push_back({ kIcons[TShips], s.name, TR(L"船舶"), [id = std::to_string(s.mmsi)] { gLShip = true; select({ KShip, id }, true); } });
    cap(true); for (auto& t : *D.trains) if (!cap() && (contains(t.name, q) || contains(t.to, q))) h.push_back({ kIcons[TTrains], t.name, t.to, [id = t.id] { gLTrain = true; select({ KTrain, id }, true); } });
    cap(true); for (auto& b : *D.bases) if (!cap() && (contains(b.name, q) || contains(b.nameEn, q) || contains(b.nameJa, q) || (!b.alias.empty() && contains(b.alias, q))) && !b.name.empty()) h.push_back({ kIcons[TBases], baseName(b), TR(L"軍事施設"), [id = b.id] { gTab = TBases; gLBase = true; select({ KBase, id }, true); } });
    cap(true); for (auto& c : *D.coins) if (!cap() && (contains(c.name, q) || contains(W(c.sym), q))) h.push_back({ kIcons[TCrypto], c.name + L"  " + W(c.sym), L"$" + money(c.price), [s = c.sym] { gTab = TCrypto; gCoin = s; } });
    cap(true); for (auto& c : *D.cams) { if (cap()) break; if (contains(c.name, q)) h.push_back({ kIcons[TCams], c.name, c.source, [id = c.id] { gLCam = true; select({ KCam, id }, true); } }); }
    cap(true); for (auto& p : *D.tv) for (auto& c : p.second) { if (cap()) break; if (!c.urls.empty() && contains(c.name, q)) h.push_back({ kIcons[TTv], c.name, W(p.first) + L"  " + c.category, [c] { playTv(c); } }); }
    h.push_back({ kIcons[TMusic], raw, TR(L"音楽を検索"), [raw] { gTab = TMusic; gMusicQ = raw; } });
    return h;
}
static void drawPalette() {
    Rect full{ 0, 0, gW, gH }; block(full); rect(full, 0, 0.62f); Rect p{ gW / 2 - 310, 96, 620, std::min(520.f, gH - 140) }; round(p, 12, Card, 1); stroke(p, 0x3F3F46); static std::vector<Hit> h; static std::wstring q0 = L"\1"; static double t0 = 0; static int cur = 0; static Scroll sc; Rect a = p.in(12); bool go = textbox("pal", a.cutTop(38), gPalQ, TR(L"国・便名・衛星・空港・AIモデル・曲名など、すべてを検索")); a.cutTop(8);
    if (gPalQ != q0 || nowSec() - t0 > 3) { if (gPalQ != q0) { cur = 0; sc = {}; } q0 = gPalQ; t0 = nowSec(); h = findAll(gPalQ); } cur = std::clamp(cur + in.nav, 0, std::max(0, (int)h.size() - 1)); if (in.nav) sc.target = std::clamp(sc.target, cur * 40.f - a.h + 70, cur * 40.f); Rect foot = a.cutBottom(22); text(foot, TR(L"↑↓ 選択   Enter 開く   Esc 閉じる"), Tiny, Dim); int hit = -1;
    list(a, sc, h.size(), 40, [&](size_t i, Rect w) { auto& x = h[i]; if (rowBg(w, (int)i == cur)) hit = (int)i; text({ w.x + 6, w.y, 28, w.h }, x.icon, Icon, Accent, Center); text({ w.x + 42, w.y, w.w * 0.56f - 42, w.h }, x.title, Small, White); text({ w.x + w.w * 0.56f, w.y, w.w * 0.44f - 10, w.h }, x.sub, Tiny, Dim, Right); }); if (go && !h.empty()) hit = cur; if (h.empty()) message(a, false, TR(L"見つかりませんでした"));
    if (hit >= 0) { auto f = h[hit].go; gPal = false; f(); } else if (in.esc || (in.pressed && !hot(p))) gPal = false;
}

// ------------------------------------------------------------ テレビの拡大
static int gTvBig = 0, gTvPrev = 0; static bool gTvOwnFull = false;      // 0 通常 1 中央に拡大 2 全画面
static bool gTvBigNow() { return gTvBig == 2; } static bool palOpen() { return gPal; }
static bool covered() { return gWall || gCamBig || gTvBig || gWebOn; }        // 地球の上を映像が覆っている
static bool tvOn() { return media::state() != media::State::Idle && (media::hasVideo() || (!gAltTitle.empty() && media::title() == gAltTitle)); }
static bool windowIsFull() { return !(GetWindowLongW(gWnd, GWL_STYLE) & WS_CAPTION); }
static void windowFull(bool on) {
    static WINDOWPLACEMENT p{ sizeof p }; DWORD st = GetWindowLongW(gWnd, GWL_STYLE); if (on == windowIsFull()) return;
    if (on) { MONITORINFO mi{ sizeof mi }; GetWindowPlacement(gWnd, &p); GetMonitorInfoW(MonitorFromWindow(gWnd, MONITOR_DEFAULTTONEAREST), &mi); SetWindowLongW(gWnd, GWL_STYLE, st & ~WS_OVERLAPPEDWINDOW); SetWindowPos(gWnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED); }
    else { SetWindowLongW(gWnd, GWL_STYLE, st | WS_OVERLAPPEDWINDOW); SetWindowPlacement(gWnd, &p); SetWindowPos(gWnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED); }
}
static void setTv(int m) {
    if (m == gTvBig) return; if (m) gCamBig = gWall = false;
    if (m == 2) { gTvPrev = gTvBig; if (!gShot && !windowIsFull()) { windowFull(true); gTvOwnFull = true; } SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED); }      // 視聴中は画面を消さない
    else if (gTvBig == 2) { if (gTvOwnFull) windowFull(false); gTvOwnFull = false; SetThreadExecutionState(ES_CONTINUOUS); }
    gTvBig = m; gTvZoom = {};
}
// 同じ国の、配信のある前後の局へ切り替える
static void tvStep(int d) {
    auto go = [&](const std::vector<Channel>& v) { int n = (int)v.size(), at = -1; for (int i = 0; i < n; i++) if (!v[i].urls.empty() && v[i].urls[0] == gTvUrl && v[i].name == gAltTitle) { at = i; break; } if (at < 0) return false; for (int k = 1; k < n; k++) { auto& c = v[((at + d * k) % n + n) % n]; if (!c.urls.empty()) { playTv(c); break; } } return true; };
    auto i = D.tv->find(gIso); if (i != D.tv->end() && go(i->second)) return; for (auto& x : *D.tv) if (go(x.second)) return;
}
// 映像の上でホイール拡大、押したまま動かして移動
static void zoomInput(Rect v, Zoom& z, bool over) {
    static float lx, ly; static bool grab = false; if (!in.down) grab = false; else if (in.pressed) grab = over;
    if (over && in.wheel) { float k = std::clamp(z.k * powf(1.18f, in.wheel), 1.f, 12.f), ux = (in.mx - v.x) / v.w - 0.5f, uy = (in.my - v.y) / v.h - 0.5f; z.cx += ux * (1 / z.k - 1 / k); z.cy += uy * (1 / z.k - 1 / k); z.k = k; }
    if (grab && !in.pressed) { z.cx -= (in.mx - lx) / v.w / z.k; z.cy -= (in.my - ly) / v.h / z.k; } lx = in.mx; ly = in.my; float e = 0.5f / z.k; z.cx = std::clamp(z.cx, e, 1 - e); z.cy = std::clamp(z.cy, e, 1 - e);
}
static bool doubleClick(bool over) {
    static double t = 0; static float x, y; if (!in.pressed) return false; if (!over) { t = 0; return false; }
    double n = nowSec(); bool two = n - t < GetDoubleClickTime() / 1000.0 && fabsf(in.mx - x) < 6 && fabsf(in.my - y) < 6; t = two ? 0 : n; x = in.mx; y = in.my; return two;
}

// ------------------------------------------------------------ 右パネル
static void drawPicture(Rect r, Zoom z = {}) {
    auto st = media::state(); float asp = 1; auto* t = media::frame(asp); if (t && st != media::State::Error) surface(r, t, asp, false, z);
    if (st == media::State::Error) text({ r.x + 10, r.y + r.h / 2 - 24, r.w - 20, 48 }, media::error(), Small, Red, Center, true); else if (st == media::State::Loading) text(r, TR(L"接続中") + std::wstring((size_t)(ui::time() * 3) % 4, L'.'), Small, Accent, Center);
    else if (!t && st == media::State::Playing) for (int i = 0; i < 40; i++) { float h = (0.15f + 0.85f * fabsf(sinf(ui::time() * (2 + i % 7) + i * 1.7f))) * r.h * 0.5f; fill({ r.x + 12 + (r.w - 24) * i / 40, r.y + r.h / 2 - h / 2, (r.w - 24) / 40 - 3, h }, Accent, 0.65f); }
}
static void drawMedia(Rect r) {
    if (tvOn()) { Rect b = r.cutBottom(34); b.y += 6; b.h = 28; if (button({ b.x, b.y, b.w / 2 - 3, 28 }, gTvBig ? TR(L"拡大を閉じる") : TR(L"拡大表示"), gTvBig != 0, Green)) setTv(gTvBig ? 0 : 1); if (button({ b.x + b.w / 2 + 3, b.y, b.w / 2 - 3, 28 }, TR(L"全画面"))) setTv(2); }
    fill(r, 0, 0.8f); Rect bar = r.cutBottom(30); if (gTvBig) text(r, TR(L"中央に拡大表示中"), Small, Dim, Center); else { drawPicture(r); if (tvOn() && clicked(r)) setTv(1); }
    text({ bar.x + 8, bar.y, bar.w - 184, 30 }, media::title(), Small, White); float v = media::volume(); text({ bar.r() - 172, bar.y, 34, 30 }, TR(L"音量"), Tiny, Dim); static float vol; vol = v; if (slider({ bar.r() - 136, bar.y + 4, 66, 22 }, vol, 0, 1)) media::setVolume(vol); if (button({ bar.r() - 58, bar.y + 3, 54, 24 }, TR(L"停止"), false, Red)) media::stop(); stroke({ r.x, r.y, r.w, r.h + 30 }, Line);
}
// カメラ1台分。映像があれば自動で流し、つながらない間は静止画を出す
static void camView(Rect r, const Cam& c, bool cover, Zoom z = {}) {
    fill(r, 0, 0.85f); media::LiveView v; if (!c.stream.empty()) v = media::live(c.id, c.stream); std::wstring s; uint32_t col = Dim; double now = nowSec();
    if (v.tex) { surface(r, v.tex, v.aspect, cover, z); bool ok = now - v.lastFrame < 12; s = c.clip() ? TR(L"短い録画") : ok ? L"LIVE" : TR(L"再接続中"); col = c.clip() || !ok ? Amber : Red; }
    else { auto st = c.image.empty() ? ImageState::Failed : image(r, c.image, 10, cover, z); s = c.stream.empty() ? TR(L"静止画") : v.failed ? TR(L"映像停止中") : TR(L"映像に接続中"); col = c.stream.empty() ? Dim : Amber; if (st != ImageState::Ready) text(r, !c.stream.empty() && !v.failed ? TR(L"接続中") + std::wstring((size_t)(ui::time() * 3) % 4, L'.') : st == ImageState::Loading ? TR(L"受信中…") : L"NO SIGNAL", Mono, Dim, Center); }
    float w = textWidth(s, Tiny) + 24; Rect b{ r.x + 6, r.y + 6, w, 18 }; fill(b, 0, 0.7f); circle(b.x + 9, b.y + 9, 3.5f, col, col == Red && fmodf(ui::time(), 1.2f) > 0.7f ? 0.3f : 1); text({ b.x + 17, b.y, w, 18 }, s, Tiny, White);
}
static void drawDetail(Rect r) {
    auto follow = [&] { if (button(r.cutTop(28), gFollow ? TR(L"● 追跡中 (クリックで解除)") : TR(L"追跡する"), gFollow, Amber)) { gFollow = !gFollow; if (gFollow) { select(gSel, true); gFollow = true; } } };
    if (gSel.kind == KSpace) { auto* s = findSpace(gSel.id); if (!s) return; text(r.cutTop(28), TR(s->name), Head, White); if (!s->ok) { text(r, TR(L"位置データを受信中です。"), Small, Amber, Left, true); return; } std::string id = gSel.id; bool nr = nearEarth(*s); Rect b = r.cutTop(28); if (button({ b.x, b.y, nr ? b.w / 2 - 3 : b.w, 28 }, TR(L"太陽系モードで見る"), solarOn() && gSpFocus == id, Green)) { gTab = TSolar; focusSpace(id); } if (nr && button({ b.x + b.w / 2 + 3, b.y, b.w / 2 - 3, 28 }, TR(L"地球から見る"))) { gTab = TOverview; select({ KSpace, id }, true); } r.cutTop(5);
        double d = solar::len(s->p - earth().p), h = solar::len(s->p); if (s->id != 399) { kv(r, TR(L"地球からの距離"), spDist(d), Accent); kv(r, TR(L"光が届く時間"), lightTime(d)); } if (s->id != 10) kv(r, TR(L"太陽からの距離"), fmt(L"%.5f AU", h / solar::kAu));
        if (int c = solar::bodyIndex(s->center); c >= 0 && s->id != 10) { kv(r, fmt(TR(L"速度 (%sに対して)"), TR(solar::kBody[c].name)).c_str(), fmt(L"%.3f km/s", solar::len(s->v - gSpace[c].v))); if (!s->radius && c > 0) kv(r, fmt(TR(L"%sの中心から"), TR(solar::kBody[c].name)).c_str(), spDist(solar::len(s->p - gSpace[c].p))); } if (s->radius) kv(r, TR(L"平均半径"), commas(s->radius) + L" km");
        if (s->id == 301) { double e = moonElong(); kv(r, TR(L"輝面比 / 月齢"), fmt(L"%.1f%% / %.1f", (1 - cos(e * kDeg)) * 50, e / 360 * 29.530588853)); } if (nr) { float la, lo, al; latLon(globeOf(*s), la, lo, al); kv(r, TR(L"直下点"), fmt(L"%.2f, %.2f", la, lo)); } if (auto* b = s->sb) { if (b->comet) kv(r, TR(L"予想の明るさ"), fmt(TR(L"%.1f等"), b->brightness(h, d)), Amber); else if (b->diameter > 0) kv(r, TR(L"直径"), fmt(L"%.2f km", b->diameter)); else if (b->mag < 90) kv(r, TR(L"直径 (明るさから推定)"), fmt(TR(L"約%.0f m"), 1329000 / std::sqrt(0.14) * pow(10, -b->mag / 5))); kv(r, TR(L"近日点距離 / 離心率"), fmt(L"%.3f AU / %.4f", b->q, b->e)); if (b->e < 0.999) kv(r, TR(L"公転周期"), fmt(TR(L"%.1f 年"), pow(b->q / (1 - b->e), 1.5))); kv(r, b->tp > nowSec() ? TR(L"次に太陽へ最接近") : TR(L"太陽への最接近"), clockText(b->tp, false, true).substr(0, 10)); for (auto& a : *D.approaches) if (a.id == s->id) { kv(r, TR(L"地球に最接近"), clockText(a.t, true, true).substr(5, 11) + fmt(TR(L"  月の%.2f倍"), a.km / 384400), Amber); break; } }
        kv(r, TR(L"計算時刻"), clockText(gSpaceT, false, true) + L" UTC"); kv(r, TR(L"位置の出典"), s->sb ? TR(L"NASA JPL の軌道要素から計算") : s->real ? L"NASA JPL Horizons" : TR(L"概算式")); if (s->kind == 2 && r.h > 20) text(r.cutTop(32), TR(L"表面の模様は雰囲気を示すもので、実際の地形ではありません。"), Tiny, Dim, Left, true); return; }
    if (moreDetail(r)) return;
    if (gSel.kind == KAi) { aiDetail(r); return; }
    if (gSel.kind == KPlane) { auto* p = findPlane(gSel.id); if (!p) { text(r, TR(L"信号が途絶えました。受信範囲に戻ると再表示します。"), Small, Amber, Left, true); return; } auto& m = gMotion[p->hex]; double age = nowSec() - p->t; Rect h = r.cutTop(28); text(h, p->callsign.empty() ? W(p->hex) : p->callsign, MonoBig, White); text(h, age < 60 ? fmt(TR(L"実測 %.1f秒前"), age) : TR(L"実測 ") + agoText(p->t), Mono, age < 5 ? Green : age < 60 ? Amber : Red, Right);
        Rect b = r.cutTop(28); if (button({ b.x, b.y, b.w / 2 - 3, 28 }, gFollow ? TR(L"● 追跡中") : TR(L"追跡する"), gFollow, Amber)) { gFollow = !gFollow; gChase = false; if (gFollow) { select(gSel, true); gFollow = true; } } if (button({ b.x + b.w / 2 + 3, b.y, b.w / 2 - 3, 28 }, gChase ? TR(L"機体視点を終了") : TR(L"機体視点 (3D)"), gChase, Green)) { gChase = !gChase; gChaseYaw = 0; gFollow = true; gFly = true; gFAlt = gChase ? 0.0035f : 0.1f; } r.cutTop(5);
        bool busy; auto rt = feeds::route(U8(p->callsign), busy); if (rt && rt->known && !feeds::routeFits(*rt, m.la, m.lo)) rt = nullptr; if (rt && rt->known) { double d1 = feeds::groundKm(rt->from.lat, rt->from.lon, m.la, m.lo), d2 = feeds::groundKm(m.la, m.lo, rt->to.lat, rt->to.lon); float k = (float)(d1 / std::max(1.0, d1 + d2)); Rect q = r.cutTop(64); fill(q, Accent, 0.05f); stroke(q, Line, 0.6f);
            text({ q.x + 8, q.y + 2, 80, 24 }, W(rt->from.iata), MonoBig, Green); text({ q.x, q.y + 2, q.w - 8, 24 }, W(rt->to.iata), MonoBig, White, Right); text({ q.x + 8, q.y + 24, q.w / 2 - 10, 16 }, rt->from.city, Tiny, Dim); text({ q.x + q.w / 2, q.y + 24, q.w / 2 - 8, 16 }, rt->to.city, Tiny, Dim, Right); fill({ q.x + 66, q.y + 14, q.w - 132, 2 }, Line); fill({ q.x + 66, q.y + 14, (q.w - 132) * k, 2 }, Green); circle(q.x + 66 + (q.w - 132) * k, q.y + 15, 4, White);
            std::wstring eta = p->speed > 60 ? fmt(TR(L"残り %s km  約%d時間%02d分"), commas(d2).c_str(), (int)(d2 * 1000 / p->speed / 3600), (int)fmod(d2 * 1000 / p->speed / 60, 60)) : TR(L"残り ") + commas(d2) + L" km"; text({ q.x + 8, q.y + 43, q.w - 16, 18 }, eta, Tiny, Accent, Center); r.cutTop(4); }
        kv(r, TR(L"運航"), rt && !rt->airline.empty() ? rt->airline : p->owner.empty() ? L"--" : p->owner); kv(r, TR(L"機種"), p->desc.empty() ? (p->type.empty() ? L"--" : p->type) : p->desc); kv(r, TR(L"登録"), (p->reg.empty() ? L"--" : p->reg) + L"  " + p->country + (p->military ? TR(L"  軍用") : L"")); kv(r, TR(L"現在地"), fmt(L"%.4f, %.4f", m.la, m.lo), Accent); kv(r, TR(L"高度 / 昇降率"), altStr(m.alt) + fmt(L" / %+.1f m/s", p->vrate)); kv(r, TR(L"速度 / 針路"), spdStr(p->speed) + fmt(L" / %.0f°", std::fmod(m.trk + 360, 360.f))); bool em = p->emergency(); kv(r, TR(L"スコーク"), (p->squawk.empty() ? L"--" : W(p->squawk)) + (p->squawk == "7700" ? TR(L"  緊急事態") : p->squawk == "7600" ? TR(L"  通信故障") : p->squawk == "7500" ? TR(L"  ハイジャック") : L""), em ? Red : Text);
        if (r.h > 70) { auto ph = feeds::photo(p->hex, busy); if (ph && !ph->image.empty()) { Rect im = r.cutTop(std::min(r.h - 18, r.w * 0.56f)); if (image(im, ph->image) == ImageState::Ready) { Rect c = r.cutTop(16); text(c, L"© " + ph->by + L" / airport-data.com ↗", Tiny, Dim, Right); if (clicked(im) || clicked(c)) openUrl(ph->link); } } } }
    else if (gSel.kind == KShip) { auto* s = findShip(gSel.id); if (!s) return; float la, lo; shipNow(*s, la, lo); text(r.cutTop(28), s->name.empty() ? std::to_wstring(s->mmsi) : s->name, Head, White); kv(r, TR(L"種類"), shipName(s->type), shipColor(s->type)); kv(r, TR(L"行き先"), s->dest.empty() ? L"--" : s->dest); kv(r, TR(L"現在地"), fmt(L"%.4f, %.4f", la, lo), Accent); kv(r, TR(L"速度 / 針路"), fmt(TR(L"%.1f ノット / %.0f°"), s->sog, s->cog)); kv(r, L"MMSI", std::to_wstring(s->mmsi)); kv(r, TR(L"最終受信"), agoText(s->t)); }
    else if (gSel.kind == KAirport) { auto* a = findAirport(gSel.id); if (!a) return; text(r.cutTop(28), W(a->iata.empty() ? a->icao : a->iata), MonoBig, White); text(r.cutTop(22), a->name, Small, White); kv(r, TR(L"都市"), a->city); kv(r, L"ICAO", W(a->icao)); std::vector<std::pair<float, size_t>> near_; auto& v = *D.planes; for (size_t i = 0; i < v.size(); i++) { float d = hypotf(gMv[i]->la - a->lat, std::remainder(gMv[i]->lo - a->lon, 360.f) * cosf(a->lat * (float)kDeg)) * 111.3f; if (d < 80) near_.push_back({ d, i }); } std::sort(near_.begin(), near_.end()); section(r, TR(L"周辺80kmの航空機"), fmt(L"%d", (int)near_.size())); static Scroll sc; std::string pick; list(r, sc, near_.size(), 24, [&](size_t i, Rect w) { auto& p = v[near_[i].second]; if (rowBg(w, false)) pick = p.hex; text({ w.x + 4, w.y, 100, w.h }, p.callsign.empty() ? W(p.hex) : p.callsign, Title, White); text({ w.x + 96, w.y, 90, w.h }, p.ground ? TR(L"地上") : p.vrate < -2 ? TR(L"降下中") : p.vrate > 2 ? TR(L"上昇中") : TR(L"水平"), Tiny, p.vrate < -2 ? Amber : Green); text({ w.x, w.y, w.w - 4, w.h }, fmt(L"%.0fkm  %.0fm", near_[i].first, p.alt), Mono, Dim, Right); }); if (!pick.empty()) select({ KPlane, pick }, true); }
    else if (gSel.kind == KHazard) { auto* h = findHazard(gSel.id); if (!h) return; text(r.cutTop(26), hazardName(h->kind), Head, hazardColor(h->kind)); text(r.cutTop(40), h->title, Small, White, Left, true); kv(r, TR(L"位置"), fmt(L"%.2f, %.2f", h->lat, h->lon)); kv(r, TR(L"最終更新"), clockText(h->t, true, true).substr(0, 16)); if (button(r.cutTop(28), TR(L"情報源を開く ↗"))) openUrl(h->link); }
    else if (gSel.kind == KSat) { int i = findSat(gSel.id); if (i < 0) return; auto& s = (*D.sats->sats)[i]; auto& p = D.sats->s[i]; text(r.cutTop(28), s.name, Head, White); { Rect q = r.cutTop(28); if (button({ q.x, q.y, q.w / 2 - 3, 28 }, gChase ? TR(L"間近の表示を終える") : TR(L"間近で見る"), gChase, Green) && p.ok) { if (gChase) { gFollow = gChase = false; select(gSel, true); } else { gFollow = gChase = true; gChaseYaw = 35; gFAlt = closeAlt(s.name); gFly = true; } } if (button({ q.x + q.w / 2 + 3, q.y, q.w / 2 - 3, 28 }, gFollow ? TR(L"● 追跡中") : TR(L"追跡する"), gFollow, Amber)) { gFollow = !gFollow; if (gFollow) { select(gSel, true); gFollow = true; } } } r.cutTop(5); if (!p.ok) { text(r, TR(L"軌道を計算できません(再突入の可能性)"), Small, Amber); return; } float la, lo, al; latLon(satPos(p), la, lo, al);
        auto* c = D.world->at(la, lo); kv(r, TR(L"直下点"), fmt(L"%.3f, %.3f", la, lo), Accent); kv(r, TR(L"通過中"), c ? cname(c) : TR(L"海上")); kv(r, TR(L"高度"), commas(al) + L" km"); Vec3d a, b; double sp = 0; if (s.orbit.at(nowSec(), a, b)) sp = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z); kv(r, TR(L"速度"), commas(sp * 3600) + L" km/h"); kv(r, TR(L"周期"), fmt(TR(L"%.1f 分"), s.orbit.periodMin())); kv(r, TR(L"NORAD / 国際識別"), fmt(L"%d / %s", s.id, s.intl.c_str())); kv(r, TR(L"軌道要素の時刻"), agoText(s.orbit.epoch())); kv(r, TR(L"線の色"), TR(L"水色=軌道 / 橙=地上軌跡"), Dim); text(r.cutTop(32), TR(L"姿は種類ごとの代表的な形を3Dで再現したもので、見やすいよう実際より大きく表示しています。"), Tiny, Dim, Left, true); if (auto* q = country(); q && r.h > 60) { section(r, TR(L"通過予報  ") + (q->capital.empty() ? cname(q) : q->capital), TR(L"端末の時刻")); passRows(r, s, 6); } }
    else if (gSel.kind == KCam) { auto* c = findCam(gSel.id); if (!c) return; Rect im = r.cutTop(std::min(r.w * 0.62f, r.h - 118)); if (gCamBig) { fill(im, 0, 0.8f); text(im, TR(L"中央に拡大表示中"), Small, Dim, Center); } else camView(im, *c, false); stroke(im, Line); if (clicked(im)) gCamBig = !gCamBig; r.cutTop(6); Rect b = r.cutTop(28); if (button({ b.x, b.y, b.w / 2 - 3, 28 }, gCamBig ? TR(L"拡大を閉じる") : TR(L"拡大表示"), gCamBig, Green)) { gCamBig = !gCamBig; gWall = false; } if (button({ b.x + b.w / 2 + 3, b.y, b.w / 2 - 3, 28 }, TR(L"地図で場所を見る"))) { gCamBig = gWall = false; flyTo(c->lat, c->lon, 0.00025f); } r.cutTop(4); text(r.cutTop(24), c->name, Small, White); kv(r, TR(L"提供"), c->source); kv(r, TR(L"位置"), fmt(L"%.4f, %.4f", c->lat, c->lon)); }
    else if (gSel.kind == KQuake) { for (auto& q : *D.quakes) if (q.url == gSel.id) { text(r.cutTop(30), fmt(L"M %.1f", q.mag), MonoBig, Red); text(r.cutTop(24), q.place, Small, White); kv(r, TR(L"発生"), clockText(q.t, true, true)); kv(r, TR(L"深さ"), fmt(L"%.1f km", q.depth)); kv(r, TR(L"震源"), fmt(L"%.2f, %.2f", q.lat, q.lon)); if (button(r.cutTop(28), TR(L"USGSの詳細を開く ↗"))) openUrl(q.url); break; } }
    else if (auto* c = country()) { text(r.cutTop(28), cname(c), Head, White); text(r.cutTop(18), c->nameEn, Mono, Dim); r.cutTop(3); auto l = D.leaders->find(c->iso2); if (l != D.leaders->end()) { kv(r, TR(L"元首"), l->second.head); kv(r, TR(L"政府の長"), l->second.gov); } kv(r, TR(L"首都"), c->capital.empty() ? L"--" : c->capital); kv(r, TR(L"人口 (推計)"), commas(c->popNow(nowSec())), Accent); kv(r, TR(L"増加率 / 年"), c->popYear ? fmt(L"%+.2f %%", c->growth) : L"--", c->growth < 0 ? Red : Green); auto w = D.weather->find(c->iso2); if (w != D.weather->end()) kv(r, TR(L"首都の天気"), tempStr(w->second.temp) + L"  " + TR(wmo(w->second.code)), tempColor(w->second.temp));
        auto t = D.tv->find(c->iso2); kv(r, TR(L"テレビ局"), t == D.tv->end() ? L"--" : fmt(TR(L"%d 局"), (int)t->second.size())); Rect b = r.cutTop(30); b.y += 4; float bw = (b.w - 12) / 4; const int tb[] = { TPolitics, TTv, TMusic, TWeather }; for (int i = 0; i < 4; i++) if (button({ b.x + i * (bw + 4), b.y, bw, 26 }, kTabs[tb[i]], gTab == tb[i])) gTab = tb[i]; }
}
static void drawRight(Rect r) {
    if (!gWebOn && web::state() == web::State::Ready) { Rect m = r.cutTop(44); panel(m, L"", L""); text({ m.x + 12, m.y, 22, 44 }, L"\uE774", Icon, Accent, Center); text({ m.x + 40, m.y, m.w - 172, 44 }, web::title(), Small, White); if (button({ m.r() - 126, m.y + 9, 56, 26 }, TR(L"表示"), true, Green)) gWebOn = true; if (button({ m.r() - 64, m.y + 9, 54, 26 }, TR(L"終了"), false, Red)) web::close(); r.cutTop(8); }
    if (musicOn() && !media::hasVideo()) { drawPlayer(r.cutTop(kPlayerH)); r.cutTop(8); } else if (media::state() != media::State::Idle) { Rect m = r.cutTop(r.w * 0.5625f + (tvOn() ? 82 : 48)); panel(m, TR(L"受信モニター"), L"LIVE"); m.cutTop(28); drawMedia(m.in(5)); r.cutTop(8); }
    auto st = feeds::statuses(); float sh = std::min(r.h * 0.42f, st.size() * 19.f + 40); Rect s = r.cutBottom(sh); r.cutBottom(8); panel(r, TR(L"詳細"), gSel.kind ? L"" : TR(L"国")); Rect d = r; d.cutTop(34); d.x += 12; d.w -= 24; d.h -= 8; clip(d); drawDetail(d); unclip();
    if (gSel.kind) { bool fv = isFav(gSel); if (iconButton({ r.r() - 62, r.y + 5, 24, 24 }, fv ? L"\uE735" : L"\uE734", fv ? Amber : Dim)) { std::wstring n = gSel.kind == KAi ? W(gSel.id) : gSel.kind == KPlane ? [&] { auto* p = findPlane(gSel.id); return p && !p->callsign.empty() ? p->callsign : W(gSel.id); }() : nameOf(gSel); toggleFav(gSel, n.empty() ? W(gSel.id) : n); } if (iconButton({ r.r() - 34, r.y + 5, 24, 24 }, L"\uE8BB")) { gSel = {}; gFollow = false; } } int ok = 0; for (auto& x : st) ok += x.state == 1; panel(s, TR(L"通信リンク"), fmt(L"%d/%d", ok, (int)st.size())); s.cutTop(33); s.x += 12; s.w -= 24; s.h -= 5; static Scroll sc;
    list(s, sc, st.size(), 19, [&](size_t i, Rect w) { auto& x = st[i]; uint32_t c = x.state == 1 ? Green : x.state == 2 ? Red : Amber; circle(w.x + 5, w.y + 9.5f, 3, c, x.state == 1 ? 0.9f : 0.5f + 0.5f * sinf(ui::time() * 6)); text({ w.x + 16, w.y, 132, w.h }, x.name, Tiny, Text); text({ w.x + 150, w.y, w.w - 154, w.h }, i18n::trNote(x.note), Tiny, x.state == 2 ? Red : Dim, Right); });
}

// 保存する画像に入れる出典
static std::wstring credits() {
    if (solarOn()) return L"WORLD MONITOR  |  NASA/JPL Horizons / NASA SVS / Solar System Scope (CC BY 4.0)"; std::wstring s = L"WORLD MONITOR"; auto& t = gGlobe.tiles().credit(); if (gGlobe.mode != 2) s += gGlobe.mode == 1 ? L"  |  NASA GIBS" : L"  |  NASA Blue Marble"; if (gGlobe.alt < 0.95f && !t.empty() && gGlobe.mode != 2) s += L" / " + t; if (gGlobe.era && gGlobe.alt < 0.95f && gGlobe.mode != 2) s += std::wstring(L" / ") + kEras[gGlobe.era - 1].credit; if (gGlobe.terrain) s += L" / Terrain Tiles"; if (gCapMarks && gLBase) s += L" / © OpenStreetMap contributors (ODbL) / Wikidata"; if (gGlobe.showRain) s += L" / RainViewer"; if (gGlobe.showCables) s += L" / TeleGeography"; if (gCapMarks && gLAurora) s += L" / NOAA SWPC"; return s;
}
static bool savePng(const std::vector<BYTE>& px, UINT w, UINT h, const std::wstring& path) {
    ComPtr<IWICImagingFactory> f; ComPtr<IWICStream> st; ComPtr<IWICBitmapEncoder> e; ComPtr<IWICBitmapFrameEncode> fr; ComPtr<IWICBitmap> b; WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR;
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) && SUCCEEDED(f->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) && SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e)) && SUCCEEDED(e->Initialize(st.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(e->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetSize(w, h)) && SUCCEEDED(fr->SetPixelFormat(&pf))
        && SUCCEEDED(f->CreateBitmapFromMemory(w, h, GUID_WICPixelFormat32bppBGR, w * 4, (UINT)px.size(), const_cast<BYTE*>(px.data()), &b)) && SUCCEEDED(fr->WriteSource(b.Get(), nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(e->Commit());
}
// 必要な画像がそろったら、画面とは別の大きな画像に描いて保存する。圧縮と書き込みは裏で行う
static void tickCapture(RECT view) {
    if (int d = gCapDone.exchange(0)) { if (d == 2) gCapNote = TR(L"画像を保存できませんでした"); notify(gCapNote, TTools); }
    if (!gCapH) return; double now = nowSec(); if ((!solarOn() && gGlobe.pending()) || now - gCapT0 < 1) gCapIdle = 0; else if (!gCapIdle) gCapIdle = now;
    if (!gCapNow && !(gCapIdle && now - gCapIdle > 0.6) && now - gCapT0 < 300) return;
    int h = gCapH, w = gGlobe.captureW; float k = (float)h / std::max(1L, view.bottom - view.top); std::vector<GlobePoint> pts; std::vector<GlobeLine> lines; if (gCapMarks) { pts = gPts; for (auto& p : pts) p.size *= k; lines = gLines; }
    ComPtr<ID3D11Texture2D> t, s; bool ok = gGlobe.capture(pts, lines, t); stopCapture(); applyCamera(view); gCapNote = TR(L"画像を保存中…");
    if (ok) { ui::caption(t.Get(), 96.f * h / 1080, credits()); D3D11_TEXTURE2D_DESC d; t->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; D3D11_MAPPED_SUBRESOURCE m; ok = SUCCEEDED(gDev->CreateTexture2D(&d, nullptr, &s)); if (ok) { gCtx->CopyResource(s.Get(), t.Get()); ok = SUCCEEDED(gCtx->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m)); }
        if (ok) { auto px = std::make_shared<std::vector<BYTE>>((size_t)w * h * 4); for (int y = 0; y < h; y++) memcpy(px->data() + (size_t)y * w * 4, (BYTE*)m.pData + (size_t)y * m.RowPitch, (size_t)w * 4); gCtx->Unmap(s.Get(), 0);
            captureDir();
            SYSTEMTIME c; GetLocalTime(&c); wchar_t n[80]; swprintf_s(n, L"\\map_%04d%02d%02d_%02d%02d%02d_%s.png", c.wYear, c.wMonth, c.wDay, c.wHour, c.wMinute, c.wSecond, h > 3000 ? L"8K" : L"4K"); std::wstring path = gCapDir + n; gCapNote = TR(L"保存しました: ") + path; post([px, w, h, path] { gCapDone = savePng(*px, w, h, path) ? 1 : 2; }); } }
    if (!ok) gCapDone = 2;
}

// ------------------------------------------------------------ 地球上のHUD
static void drawWarning(Rect v) { if (auto w = feeds::warning.get(); w->t > 0 && nowSec() - w->t < 1800) { Rect b{ v.x + v.w / 2 - 200, v.y + 56, 400, 34 }; fill(b, Red, 0.35f + 0.25f * sinf(ui::time() * 6)); stroke(b, Red, 1, 2); text(b, w->text, Body, White, Center); if (clicked(b)) gTab = THazard; } }
static void drawSpLabels(Rect v) { std::vector<Rect> used; clip(v); for (auto& l : gSpLabels) { Rect b{ l.x, l.y - 8, textWidth(l.s, Tiny) + 6, 17 }; bool bad = !v.has(l.x, l.y); for (auto& u : used) if (b.x < u.r() && u.x < b.r() && b.y < u.b() && u.y < b.b()) { bad = true; break; } if (bad) continue; used.push_back(b); text({ b.x + 1, b.y + 1, b.w, b.h }, l.s, Tiny, 0); text(b, l.s, Tiny, mix(l.c, White, 0.45f)); } unclip(); }
static void drawHover(Rect v, bool over) { if (over && !in.down) { gHover = nearest(in.mx, in.my); if (gHover.kind) { std::wstring n = nameOf(gHover); float w = textWidth(n, Small) + 20; Rect t{ std::min(in.mx + 14, v.r() - w), in.my + 14, w, 26 }; fill(t, Bg, 0.93f); stroke(t, Accent, 0.8f); text({ t.x + 10, t.y, t.w, 26 }, n, Small, White); } } else gHover = {}; }
static void drawSolarHud() {
    Rect v = gView; if (!covered()) { auto* f = findSpace(gSpFocus); drawSpLabels(v); float w = std::min(360.f, v.w - 16); fill({ v.x + 8, v.y + 8, w, 40 }, Bg, 0.7f); text({ v.x + 14, v.y + 10, w, 18 }, std::wstring(TR(L"太陽系モード")) + L"   " + clockText(gSpaceT, true, true), Mono, White); text({ v.x + 14, v.y + 27, w, 18 }, fmt(TR(L"中心 %s   視点まで %s"), f ? TR(f->name) : L"", spDist(gSpDist).c_str()), Tiny, Text);
        float bx = v.r() - 46, by = v.b() - 192; block({ bx, by, 34, 72 }); for (int i = 0; i < 2; i++) { Rect b{ bx, by + i * 38, 34, 34 }; round(b, 8, Card, 0.9f); stroke(b, Line); if (iconButton(b, i ? L"\uE738" : L"\uE710", White)) gZoomBy = i ? -2.f : 2.f; }
        if (gMeasure) gMeasure = false; drawHover(v, v.has(in.mx, in.my) && !blocked(in.mx, in.my)); }
    drawWarning(v); Rect c{ v.x + 12, v.b() - 103, v.w - 24, 93 }; block(c); round(c, 10, Card, 0.9f); stroke(c, Line); Rect a{ c.x + 8, c.y + 6, c.w - 16, 24 }; float w = (a.w - 30) / 7; static const struct { const wchar_t* n; const char* id; double d; } go[] = { { L"全体", "10", 1.35e10 }, { L"内側", "10", 8e8 }, { L"太陽", "10", 0 }, { L"地球と月", "399", 1.3e6 }, { L"火星", "499", 0 }, { L"木星", "599", 0 }, { L"土星", "699", 0 } };
    for (int i = 0; i < 7; i++) if (button({ a.x + i * (w + 5), a.y, w, 24 }, TR(go[i].n), gSpFocus == go[i].id && (i > 2 || fabs(gSpDistTo / (go[i].d ? go[i].d : 9e6) - 1) < 0.01))) focusSpace(go[i].id, go[i].d); a.y += 29; w = (a.w - 20) / 5; struct { const wchar_t* n; bool* v; } t[] = { { TR(L"軌道"), &gSpOrbit }, { TR(L"探査機"), &gSpProbe }, { TR(L"小天体"), &gSpSmall }, { TR(L"名前"), &gSpName } };
    for (int i = 0; i < 4; i++) if (button({ a.x + i * (w + 5), a.y, w, 24 }, t[i].n, *t[i].v, Blue)) *t[i].v = !*t[i].v; if (button({ a.x + 4 * (w + 5), a.y, w, 24 }, TR(L"地球に戻る"), false, Green)) { gTab = TOverview; gSel = {}; flyTo(gGlobe.lat, gGlobe.lon, 2.6f); }
    text({ a.x, a.y + 29, a.w, 24 }, TR(L"ドラッグで回転・ホイールで拡大・選択中の天体をもう一度クリックで中心に"), Tiny, Dim, Center);
}
static void drawGlobeHud() {
    if (solarOn()) { drawSolarHud(); return; } if (!covered()) drawSpLabels(gView);
    if (!covered()) fill({ gView.x + 8, gView.y + 8, 282, 40 }, Bg, 0.7f);
    Rect v = gView; bool over = v.has(in.mx, in.my) && !blocked(in.mx, in.my); static float sx = 0; sx = v.x + 14; if (!covered()) {
    bool near_ = gGlobe.alt < 0.02f; double km = gGlobe.eyeKm(); text({ sx, v.y + 10, 300, 18 }, near_ ? fmt(L"LAT %+09.5f  LON %+010.5f", gGlobe.lat, gGlobe.lon) : fmt(L"LAT %+07.3f   LON %+08.3f", gGlobe.lat, gGlobe.lon), Mono, White); text({ sx, v.y + 27, 340, 18 }, fmt(TR(L"視点の高さ %s   描画対象 %s"), (km < 10 ? commas(std::round(km * 1000)) + L" m" : commas(km) + L" km").c_str(), commas((double)gPts.size()).c_str()), Tiny, Text);
    { float bx = v.r() - 46, by = v.b() - 344 - hudUp(); block({ bx, by, 34, 224 }); static const wchar_t* ic[] = { L"\uE710", L"\uE738", L"\uE809", L"\uE74A", L"\uE706", L"\uE740" }; for (int i = 0; i < 6; i++) { Rect b{ bx, by + i * 38, 34, 34 }; round(b, 8, Card, 0.9f); stroke(b, Line); if (iconButton(b, ic[i], White)) { if (i < 2) gZoomBy = i ? -2.f : 2.f; else if (i == 2) { gGlobe.tilt = gGlobe.tilt > 20 ? 0.f : 65.f; } else if (i == 3) gGlobe.heading = 0; else if (i == 5) gHideUi = !gHideUi; else gTab = TSolar; } } } }
    if (gGlobe.alt < 0.9f && gGlobe.mode != 2 && !gReplay && !covered()) {      // 画像の提供元と縮尺
        double mpp = 0.7279 * gGlobe.alt * 6371000 / v.h, m = mpp * 110, p = pow(10, floor(log10(m))), n = m / p >= 5 ? 5 : m / p >= 2 ? 2 : 1; float w = (float)(n * p / mpp), y = v.b() - hudUp() - (gChase ? 162 : 113); line(v.x + 16, y, v.x + 16 + w, y, White, 0.9f, 2); line(v.x + 16, y - 5, v.x + 16, y, White, 0.9f, 2); line(v.x + 16 + w, y - 5, v.x + 16 + w, y, White, 0.9f, 2); text({ v.x + 20, y - 20, 120, 16 }, n * p < 1000 ? fmt(L"%.0f m", n * p) : fmt(L"%.0f km", n * p / 1000), Tiny, White);
        auto& t = gGlobe.tiles(); std::wstring s = TR(L"画像: ") + (gGlobe.era ? std::wstring(kEras[gGlobe.era - 1].credit) + L" | " : std::wstring()) + t.credit() + (gGlobe.alt < 0.02f ? TR(L" (撮影時期は場所により異なります)") : L""); float tw = textWidth(s, Tiny) + 12; Rect b{ std::max(v.x + 24 + w, v.r() - 60 - tw), y - 14, std::min(tw, v.w - w - 90), 17 }; if (!t.credit().empty()) { fill(b, Bg, 0.55f); text({ b.x + 6, b.y, b.w - 8, b.h }, s, Tiny, Text); }
        if (gGlobe.pending() > 3) text({ v.x + 16, y - 38, 260, 16 }, fmt(TR(L"高精細画像を受信中… 残り %d"), (int)gGlobe.pending()), Tiny, White);
    }
    float cx = v.x + v.w / 2, cy = v.y + v.h / 2; if (gFollow && !gChase && gSel.kind != KSat) { for (int i = -1; i <= 1; i += 2) { line(cx + i * 30, cy, cx + i * 60, cy, Amber, 0.7f); line(cx, cy + i * 30, cx, cy + i * 60, Amber, 0.7f); } text({ cx - 100, cy + 64, 200, 18 }, L"TARGET LOCK", Title, Amber, Center); if (gSel.kind == KPlane) if (auto* p = findPlane(gSel.id)) { double age = nowSec() - p->t; text({ cx - 100, cy + 82, 200, 18 }, age < 100 ? fmt(TR(L"実測 %.1f 秒前"), age) : TR(L"推定位置"), Mono, age < 5 ? Green : Amber, Center); } }
    if (gLTemp || gGlobe.alt < 1.2f) {       // 人口の多い国から、重ならない範囲でラベルを置く
        static std::vector<const Country*> o; static std::shared_ptr<const World> src; if (src != D.world) { src = D.world; o.clear(); for (auto& c : src->list) o.push_back(&c); std::sort(o.begin(), o.end(), [](auto* a, auto* b) { return a->pop > b->pop; }); }
        std::vector<Rect> used{ { v.x + 8, v.y + 8, 282, 40 } }; float k = 96 / gDpi; clip(v);
        for (auto* c : o) { float x, y; if (!gGlobe.project(globePos(c->lat, c->lon, gGlobe.groundRadius(c->lat, c->lon)), x, y)) continue; x *= k; y *= k; if (blocked(x + 30, y)) continue; auto w = D.weather->find(c->iso2); bool tp = gLTemp && w != D.weather->end(); Rect b{ x + 8, y - 9, 108, 18 }; bool bad = false; for (auto& u : used) if (b.x < u.r() && u.x < b.r() && b.y < u.b() && u.y < b.b()) { bad = true; break; } if (bad) continue; used.push_back(b); if (used.size() > 70) break;
            std::wstring t = (tp ? tempStr(w->second.temp, 0) + L" " : std::wstring()) + cname(c); text({ b.x + 1, b.y + 1, b.w, b.h }, t, Tiny, 0); text(b, t, Tiny, tp ? tempColor(w->second.temp) : White, Left, false, 0.9f); }
        unclip();
    }
    if (gLAirport && gGlobe.alt < 0.5f) { float k = 96 / gDpi; clip(v); int n = 0; for (auto& a : *D.airports) { float x, y; if (n > 60 || (!a.large && gGlobe.alt > 0.15f) || fabsf(a.lat - gGlobe.lat) > 25 || !gGlobe.project(globePos(a.lat, a.lon, gGlobe.groundRadius(a.lat, a.lon)), x, y)) continue; n++; text({ x * k + 7, y * k - 8, 60, 16 }, W(a.iata.empty() ? a.icao : a.iata), Tiny, White); } unclip(); }
    if (gChase) if (auto* p = findPlane(gSel.id)) {      // 計器表示
        auto& m = gMotion[p->hex]; float y = v.b() - 150 - hudUp(); auto box = [&](float x, const wchar_t* k, const std::wstring& s, uint32_t c) { Rect b{ x, y, 118, 40 }; fill(b, Bg, 0.7f); stroke(b, Accent, 0.5f); text({ b.x + 6, b.y + 1, 106, 15 }, k, Tiny, Dim); text({ b.x + 6, b.y + 15, 106, 24 }, s, MonoBig, c); };
        float x = cx - 2 * 124 + 3; double age = nowSec() - p->t; box(x, TR(L"速度"), spdStr(p->speed), White); box(x + 124, TR(L"高度"), altStr(m.alt), White); box(x + 248, TR(L"針路"), fmt(L"%03.0f°", std::fmod(m.trk + 360, 360.f)), Accent); box(x + 372, TR(L"実測からの秒数"), age < 1000 ? fmt(L"%.1f", age) : L"--", age < 5 ? Green : Amber); }
    if (gMeasure || gMeas.size() > 1) { std::wstring s = gMeas.size() > 1 ? measureStr() : TR(L"計測する地点をクリック (Escで終了)"); float w = textWidth(s, Small) + 24; Rect b{ cx - w / 2, v.y + 12, w, 26 }; fill(b, Bg, 0.8f); stroke(b, Amber, 0.8f); text(b, s, Small, White, Center); }
    if (gMeasure && in.esc && !ui::typing()) gMeasure = false;
    if (gGlobe.showRain) { double t = *feeds::radarTime.get(); text({ v.r() - 262, v.y + 10, 250, 18 }, t > 0 ? TR(L"雨雲 ") + clockText(t, true).substr(0, 5) + TR(L" 観測 (RainViewer)") : TR(L"雨雲レーダー受信中…"), Tiny, White, Right); }
    drawSplit(v); drawWarning(v); drawHover(v, over);
    if (gReplay && !gTape.empty()) { double a0 = gTape.front().t, a1 = gTape.back().t; gReplayT = std::clamp(gReplayT, a0, a1); Rect b{ v.x + 12, v.b() - 151 - hudUp(), v.w - 24, 42 }; block(b); round(b, 8, Card, 0.95f); stroke(b, Violet, 0.7f); if (iconButton({ b.x + 8, b.y + 9, 24, 24 }, gPlay ? L"\uE769" : L"\uE768", White)) gPlay = !gPlay; text({ b.x + 40, b.y, 74, b.h }, clockText(gReplayT, true), Title, White); static float k = 0; k = a1 > a0 ? (float)((gReplayT - a0) / (a1 - a0)) : 0; if (b.w > 440 && slider({ b.x + 122, b.y + 10, b.w - 372, 22 }, k, 0, 1)) gReplayT = a0 + (a1 - a0) * k;
        float x = b.r() - 238; for (int s : { 10, 60, 300 }) { if (button({ x, b.y + 9, 46, 24 }, fmt(L"x%d", s), gSpeed == s, Violet)) gSpeed = s; x += 50; } if (button({ x, b.y + 9, 82, 24 }, TR(L"ライブへ"), false, Green)) gReplay = false; }
    // 下部コントロール
    Rect c{ v.x + 12, v.b() - 103 - hudUp(), v.w - 24, 93 + hudUp() }; block(c); round(c, 10, Card, 0.9f); stroke(c, Line); Rect a{ c.x + 8, c.y + 6, c.w - 16, 24 }; float w = (a.w - 7 * 5) / 8; struct L { const wchar_t* n; bool* v; uint32_t c; } ly[] = { { TR(L"航空機"), &gLPlane, Accent }, { TR(L"航跡"), &gLTrail, Accent }, { TR(L"空港"), &gLAirport, Accent }, { TR(L"衛星"), &gLSat, Blue }, { TR(L"船舶"), &gLShip, Green }, { TR(L"列車"), &gLTrain, Green }, { TR(L"カメラ"), &gLCam, Violet }, { TR(L"地震"), &gLQuake, Red }, { TR(L"災害"), &gLHazard, Red }, { TR(L"台風・灰"), &gLStorm, Amber }, { TR(L"雨雲"), &gGlobe.showRain, Blue }, { TR(L"気温"), &gLTemp, Amber }, { TR(L"海底ケーブル"), &gGlobe.showCables, Amber }, { TR(L"国境"), &gGlobe.showBorders, Green }, { TR(L"経緯線"), &gGlobe.showGrid, Green }, { TR(L"3D地形"), &gGlobe.terrain, Green } };
    auto front = [] { gGlobe.tilt = gGlobe.heading = 0; gFollow = gChase = false; flyTo(gGlobe.lat, gGlobe.lon, 2.6f); }; auto tape = [] { gReplay = !gReplay; gPlay = true; if (gReplay && !gTape.empty()) { gReplayT = gTape.front().t; gSel = {}; gFollow = gChase = false; } }; static const wchar_t* md[] = { L"地図", L"衛星(雲)", L"ホログラム" };
    if (narrow()) { float q = (a.w - 20) / 5; auto at = [&](int i) { return Rect{ a.x + (i % 5) * (q + 5), a.y + (i / 5) * 27, q, 23 }; }; for (int i = 0; i < 16; i++) if (button(at(i), ly[i].n, *ly[i].v, ly[i].c)) *ly[i].v = !*ly[i].v; for (int i = 0; i < 3; i++) if (button(at(16 + i), md[i], gGlobe.mode == i)) gGlobe.mode = i; if (button(at(19), TR(L"自動回転"), gSpin)) gSpin = !gSpin; if (button(at(20), TR(L"正面に戻す"))) front(); if (button(at(21), TR(L"タイムマシン"), gReplay, Violet)) tape();
        Rect e{ a.x + 2 * (q + 5), a.y + 108, a.w - 2 * (q + 5), 23 }; text({ e.x, e.y, 62, e.h }, TR(L"標高の強調"), Tiny, Dim); slider({ e.x + 66, e.y, e.w - 108, 22 }, gGlobe.exaggeration, 1, 40); text({ e.r() - 36, e.y, 36, e.h }, fmt(gGlobe.heightScale() < 9.95 ? L"x%.1f" : L"x%.0f", gGlobe.heightScale()), Mono, Accent, Right); return; }
    for (int i = 0; i < 16; i++) if (button({ a.x + (i % 8) * (w + 5), a.y + (i / 8) * 29, w, 24 }, ly[i].n, *ly[i].v, ly[i].c)) *ly[i].v = !*ly[i].v; a.y += 58; w = std::min(78.f, a.w / 8); for (int i = 0; i < 3; i++) if (button({ a.x + i * (w + 5), a.y, w, 24 }, md[i], gGlobe.mode == i)) gGlobe.mode = i;
    float x = a.x + 3 * (w + 5) + 8; if (button({ x, a.y, w, 24 }, TR(L"自動回転"), gSpin)) gSpin = !gSpin; x += w + 5; if (button({ x, a.y, w, 24 }, TR(L"正面に戻す"))) front(); x += w + 5; if (button({ x, a.y, w + 18, 24 }, TR(L"タイムマシン"), gReplay, Violet)) tape(); x += w + 32; text({ x, a.y, 62, 24 }, TR(L"標高の強調"), Tiny, Dim); if (a.r() - x - 104 > 30) slider({ x + 64, a.y + 1, a.r() - x - 104, 22 }, gGlobe.exaggeration, 1, 40); text({ a.r() - 36, a.y, 36, 24 }, fmt(gGlobe.heightScale() < 9.95 ? L"x%.1f" : L"x%.0f", gGlobe.heightScale()), Mono, Accent, Right);
}
static void drawWall() {
    Rect r = gView; r = r.in(12); r.h -= 107 + hudUp(); panel(r, TR(L"カメラウォール"), fmt(TR(L"%d 台が中継中"), media::liveStats().playing)); r.cutTop(32); Rect f = r.cutBottom(34); auto& ix = camFilter(); int pages = std::max(1, (int)(ix.size() + 8) / 9); if (!ix.empty()) gWallPage = std::clamp(gWallPage, 0, pages - 1); if (button({ f.x + 8, f.y + 4, 80, 25 }, TR(L"◀ 前へ"))) gWallPage = (gWallPage + pages - 1) % pages; if (button({ f.x + 94, f.y + 4, 80, 25 }, TR(L"次へ ▶"))) gWallPage = (gWallPage + 1) % pages; text(f, fmt(L"%d / %d", gWallPage + 1, pages), Mono, Dim, Center); if (button({ f.r() - 88, f.y + 4, 80, 25 }, TR(L"閉じる"), false, Red)) gWall = false;
    float w = (r.w - 24) / 3, h = (r.h - 18) / 3; for (int i = 0; i < 9; i++) { size_t k = (size_t)gWallPage * 9 + i; Rect c{ r.x + 6 + (i % 3) * (w + 6), r.y + 3 + (i / 3) * (h + 6), w, h }; fill(c, 0, 0.7f); if (k < ix.size()) { auto& m = (*D.cams)[ix[k]]; camView(c, m, true); fill({ c.x, c.b() - 20, c.w, 20 }, 0, 0.65f); text({ c.x + 6, c.b() - 20, c.w - 12, 20 }, m.name, Tiny, White); if (hot(c)) stroke(c, Accent, 1, 2); if (clicked(c)) { select({ KCam, m.id }, true); gWall = false; gCamBig = true; } } stroke(c, Line); }
}
// 1台を大きく表示。ホイールで映像を拡大し、ドラッグで動かす
static void drawCamBig() {
    auto* c = findCam(gSel.id); if (gSel.kind != KCam || !c) { gCamBig = false; return; } static Zoom z; static std::string id; if (id != c->id) { id = c->id; z = {}; }
    Rect r = gView; r = r.in(12); r.h -= 107 + hudUp(); panel(r, c->name, c->source); r.cutTop(34); Rect f = r.cutBottom(34), v = r.in(6); bool over = v.has(in.mx, in.my);
    zoomInput(v, z, over);
    camView(v, *c, false, z); auto& ix = camFilter(); auto step = [&](int d) { size_t n = ix.size(), at = 0; if (!n) return; for (size_t i = 0; i < n; i++) if ((*D.cams)[ix[i]].id == c->id) at = i; select({ KCam, (*D.cams)[ix[(at + n + d) % n]].id }, true); };
    text(f, z.k > 1.01f ? fmt(L"x%.1f", z.k) : TR(L"ホイールで拡大・ドラッグで移動"), Tiny, Dim, Center); if (button({ f.x + 8, f.y + 4, 80, 25 }, TR(L"◀ 前へ"))) step(-1); else if (button({ f.x + 94, f.y + 4, 80, 25 }, TR(L"次へ ▶"))) step(1); if (button({ f.r() - 88, f.y + 4, 80, 25 }, TR(L"閉じる"), false, Red)) gCamBig = false;
}
// テレビを地球の上に大きく表示
static void drawTvBig() {
    Rect r = gView; r = r.in(12); r.h -= 107 + hudUp(); panel(r, media::title(), L"LIVE"); r.cutTop(34); Rect f = r.cutBottom(34), v = r.in(6); bool over = v.has(in.mx, in.my); fill(v, 0, 0.85f);
    zoomInput(v, gTvZoom, over); drawPicture(v, gTvZoom); stroke(v, Line); bool dbl = doubleClick(over);
    std::wstring h = gTvZoom.k > 1.01f ? fmt(L"x%.1f", gTvZoom.k) : TR(L"ダブルクリックで全画面・ホイールで拡大"); Rect m{ f.x + 180, f.y, f.w - 360, f.h }; if (textWidth(h, Tiny) < m.w) text(m, h, Tiny, Dim, Center);
    if (button({ f.x + 8, f.y + 4, 80, 25 }, TR(L"◀ 前へ"))) tvStep(-1); else if (button({ f.x + 94, f.y + 4, 80, 25 }, TR(L"次へ ▶"))) tvStep(1);
    if (button({ f.r() - 174, f.y + 4, 80, 25 }, TR(L"全画面"), false, Green) || dbl) setTv(2); else if (button({ f.r() - 88, f.y + 4, 80, 25 }, TR(L"閉じる"), false, Red)) setTv(0);
}
// 画面いっぱいに表示。操作バーは、マウスを止めると消える
static void drawTvFull(Rect r) {
    static double moved = 0; static float mx, my; static bool drawn = false; double now = nowSec(); if (fabsf(in.mx - mx) + fabsf(in.my - my) > 1 || in.down || in.wheel || !drawn) moved = now; mx = in.mx; my = in.my; drawn = true;
    bool show = now - moved < 2.5; Rect bar{ r.x, r.b() - 56, r.w, 56 }; bool over = r.has(in.mx, in.my) && !(show && bar.has(in.mx, in.my)); rect(r, 0, 1); zoomInput(r, gTvZoom, over); drawPicture(r, gTvZoom); int to = doubleClick(over) ? gTvPrev : 2;
    if (show) {
        rect(bar, 0, 0.78f); float y = bar.y + 14; if (button({ bar.x + 16, y, 80, 28 }, TR(L"◀ 前へ"))) tvStep(-1); else if (button({ bar.x + 102, y, 80, 28 }, TR(L"次へ ▶"))) tvStep(1);
        text({ bar.x + 198, bar.y, bar.w - 660, bar.h }, media::title() + (gTvZoom.k > 1.01f ? fmt(L"   x%.1f", gTvZoom.k) : L""), Title, White);
        static float vol; vol = media::volume(); text({ bar.r() - 440, bar.y, 50, bar.h }, TR(L"音量"), Tiny, Dim, Right); if (slider({ bar.r() - 380, y + 3, 130, 22 }, vol, 0, 1)) media::setVolume(vol);
        if (button({ bar.r() - 232, y, 130, 28 }, TR(L"全画面を終了"), false, Green)) to = gTvPrev; if (button({ bar.r() - 96, y, 80, 28 }, TR(L"停止"), false, Red)) media::stop();
    } else { POINT p; if (GetCursorPos(&p) && WindowFromPoint(p) == gWnd) SetCursor(nullptr); }
    if (to != 2) { drawn = false; setTv(to); }
}

// ------------------------------------------------------------ フレーム
static void frameUi() {
    double now = nowSec(); Input real = in; if (gPal) { in = Input(); in.down = real.down; }        // 検索窓を開いている間は背後を操作しない
    if (gTvBig && (!tvOn() || gCamBig || gWall)) setTv(0); if (gTvBig && in.esc && !ui::typing()) setTv(gTvBig == 2 ? gTvPrev : 0);
    static bool web0 = false; if (gWebOn && !web0) { gWall = gCamBig = false; if (gTvBig) setTv(0); } else if (gWebOn && (gWall || gCamBig || gTvBig)) gWebOn = false; web0 = gWebOn; placeWeb();
    if (gTvBig == 2) { Rect all{ 0, 0, gW, gH }; block(all); drawTvFull(all); media::liveTick(); drawToasts(); if (gPal) { in = real; drawPalette(); } return; }
    Rect full{ 0, 0, gW, gH }, r = full, top = r.cutTop(kTop); block(top); rect(top, Bg, 0.97f); line(0, kTop - .5f, gW, kTop - .5f, Line); ui::logo({ 11, 8, 32, 32 }); text({ 50, 0, 130, kTop }, L"WORLD MONITOR", Title, White); float x = kNav + 14; auto stat = [&](const wchar_t* k, const std::wstring& v, uint32_t c, float w) { text({ x, 7, w - 8, 15 }, k, Tiny, Dim); text({ x, 21, w - 6, 20 }, v, Title, c); x += w; };
    stat(TR(L"世界人口"), D.world->total.pop ? commas(D.world->total.popNow(now)) : L"---", Text, 122); for (size_t i = 0; i < 3 && i < D.coins->size(); i++) { auto& c = (*D.coins)[i]; stat(W(c.sym).c_str(), c.price ? money(c.price) + fmt(L" %+.1f%%", c.pct) : L"---", c.pct < 0 ? Red : Green, 142); } if (feeds::usdJpy > 0) stat(L"USD/JPY", fmt(L"%.2f", feeds::usdJpy.load()), Text, 72);
    float tx = gW - 300; text({ tx, 7, 136, 15 }, L"UTC", Tiny, Dim, Right); text({ tx, 21, 136, 20 }, clockText(now, false, true), Small, Text, Right); text({ gW - 156, 7, 142, 15 }, TR(L"現地時刻"), Tiny, Dim, Right); text({ gW - 156, 21, 142, 20 }, clockText(now, true, true), Small, White, Right);
    if (D.social->alerts) { tx -= 112; if (button({ tx, 11, 106, 26 }, fmt(TR(L"警告 %d 件"), D.social->alerts), true, Red)) gTab = TSocial; }
    { float w = std::min(300.f, tx - x - 12); if (w > 60) { Rect s{ tx - w - 4, 10, w, 28 }; round(s, 8, hot(s) ? Raise : Card, 1); stroke(s, Line); text({ s.x + 6, s.y, 24, s.h }, L"\uE721", Icon, Dim, Center); bool key = s.w > 190; text({ s.x + 34, s.y, s.w - (key ? 90 : 38), s.h }, TR(L"すべてを検索"), Small, Dim); if (key) text({ s.x, s.y, s.w - 10, s.h }, L"Ctrl K", Tiny, Dim, Right); if (clicked(s)) { gPal = true; gPalQ.clear(); ui::focus("pal"); } } }
    Rect tick = r.cutBottom(kTick); block(tick); rect(tick, Bg, 0.97f); line(0, tick.y + .5f, gW, tick.y + .5f, Line); static std::shared_ptr<const std::vector<News>> src; static std::wstring tape; static float tw = 0; if (src != D.news) { src = D.news; tape.clear(); for (size_t i = 0; i < src->size() && i < 18; i++) tape += L"●  " + (*src)[i].title + L"  [" + (*src)[i].source + L"]        "; tw = textWidth(tape, Small); }
    if (tw > 0) { float o = (float)std::fmod(ui::time() * 45.0, (double)tw); clip({ kNav, tick.y, gW - kNav, kTick }); for (float p = kNav + 8 - o; p < gW; p += tw) text({ p, tick.y, tw, kTick }, tape, Small, Dim); unclip(); } text({ 16, tick.y, kNav - 24, kTick }, TR(L"最新ニュース"), Tiny, White);
    if (gHideUi) { drawGlobeHud(); if (gWebOn) drawWeb(); else if (gTvBig) drawTvBig(); else if (gCamBig) drawCamBig(); else if (gWall) drawWall(); media::liveTick(); if (button({ gW - 166, kTop + 10, 156, 28 }, TR(L"パネルを表示 (F9)"))) gHideUi = false; drawToasts(); if (gPal) { in = real; drawPalette(); } return; }
    Rect nav = r.cutLeft(kNav); block(nav); rect(nav, Bg, 0.95f); line(nav.r() - .5f, nav.y, nav.r() - .5f, nav.b(), Line); const int groups = (int)std::size(kNavOrder); bool heads = (nav.h - 12 - groups * 21) / TabCount >= 30; float gap = heads ? 21.f : 7.f, nh = std::min(36.f, (nav.h - 12 - (heads ? groups : groups - 1) * gap) / TabCount), ny = nav.y + 6;
    for (int g = 0; g < groups; g++) { if (heads) { text({ nav.x + 16, ny + 4, kNav - 24, 16 }, kNavOrder[g].name, Tiny, 0x71717A); ny += gap; } else if (g) { line(nav.x + 16, ny + 3, nav.r() - 16, ny + 3, Line); ny += gap; }
        for (int i : kNavOrder[g].tabs) { Rect b{ nav.x + 8, ny, kNav - 16, nh - 2 }; ny += nh; bool on = gTab == i, h = hot(b); if (on) { fill(b, Accent, 0.16f); round({ b.x, b.y + b.h * 0.25f, 3, b.h * 0.5f }, 1.5f, Accent); } else if (h) fill(b, Raise); text({ b.x + 8, b.y, 24, b.h }, kIcons[i], Icon, on ? Accent : h ? White : Dim, Center); text({ b.x + 40, b.y, b.w - 42, b.h }, kTabs[i], Small, on || h ? White : Text); if (clicked(b)) goTab(i); } }
    r = r.in(8); float side = std::clamp(gW * 0.235f, 320.f, 420.f); Rect left = r.cutLeft(side), right = r.cutRight(std::min(side, 372.f)); drawGlobeHud(); if (gWebOn) drawWeb(); else if (gTvBig) drawTvBig(); else if (gCamBig) drawCamBig(); else if (gWall) drawWall(); media::liveTick();
    panel(left, kTabs[gTab], L""); left.cutTop(36); left.x += 13; left.w -= 26; left.h -= 12; static void (*const f[TabCount])(Rect) = { /* Tab の番号順 */ tabOverview, tabAi, tabPolitics, tabTv, tabMusic, tabPeople, tabWeather, tabCrypto, tabPlanes, tabSats, tabShips, tabCams, tabHazard, tabSpace, tabSolar, tabCyber, tabSocial, tabAlerts, tabTools, tabSettings, tabTrains, tabUtil, tabBases }; clip({ left.x - 6, left.y - 2, left.w + 12, left.h + 8 }); f[gTab](left); unclip(); drawRight(right); drawToasts();
    if (gPal) { in = real; drawPalette(); } if (gFx) scanlines(full);
    if (!gFx) { float a = std::clamp((1.4f - ui::time()) * 1.6f, 0.f, 1.f); if (a > 0) { rect(full, 0, a); ui::logo({ gW / 2 - 48, gH / 2 - 100, 96, 96 }, a); text({ gW / 2 - 200, gH / 2 + 8, 400, 30 }, L"WORLD MONITOR", Head, White, Center, false, a); } }
    else if (ui::time() < 3.2f) { float a = std::clamp((3.2f - ui::time()) * 1.6f, 0.f, 1.f); rect(full, 0, a); int n = (int)(ui::time() * 9); static const wchar_t* boot[] = { L"> WORLD MONITOR", L"> Direct3D 11 .................. OK", L"> TLS .......................... OK", L"> SGP4 ......................... OK", L"> DATA LINK ....................", L"> AIR / SAT / WX / MARKET / NEWS", L"> EARTH MODEL ..................", L"> ACCESS GRANTED" }; for (int i = 0; i < 8 && i < n; i++) text({ gW / 2 - 190, gH / 2 - 110 + i * 26.f, 500, 24 }, boot[i], Mono, i == 7 ? Green : Accent, Left, false, a); }
}
static void updateSolarView() {
    const float st = ui::step(); static bool drag = false; static float lx, ly, travel = 0; float dx = in.pressed ? 0 : in.mx - lx, dy = in.pressed ? 0 : in.my - ly; lx = in.mx; ly = in.my; bool over = gView.has(in.mx, in.my) && !blocked(in.mx, in.my) && !covered(); static bool rd = false; if ((in.pressed || (in.rdown && !rd)) && over) { drag = true; travel = 0; dx = dy = 0; } rd = in.rdown; gFollow = gChase = gFly = gSpin = false;
    if (drag && (in.down || in.rdown)) { travel += fabsf(dx) + fabsf(dy); if (travel > 4) { gSpYawTo -= dx * 0.3f; gSpPitchTo = std::clamp(gSpPitchTo + dy * 0.3f, -88.f, 88.f); gSpYaw = gSpYawTo; gSpPitch = gSpPitchTo; } }
    if (drag && in.released && travel <= 4) { Picked p = nearest(in.mx, in.my); if (p.kind) { if (p == gSel) focusSpace(p.id); gSel = p; } } if (!in.down && !in.rdown) drag = false;
    if (over && in.wheel) gSpDistTo *= pow(0.82, in.wheel); if (gZoomBy) { gSpDistTo *= pow(0.75, gZoomBy); gZoomBy = 0; } auto* f = findSpace(gSpFocus); if (!f || !f->ok) { gSpFocus = "10"; f = &gSpace[0]; } gSpDistTo = std::clamp(gSpDistTo, spMinDist(*f), 5e10);
    double k = 1 - pow(0.9, st); gSpDist *= pow(gSpDistTo / gSpDist, k); gSpShift = gSpShift * pow(0.88, st); if (solar::len(gSpShift) < gSpDist * 1e-7) gSpShift = {}; gSpYaw += (gSpYawTo - gSpYaw) * (float)k; gSpPitch += (gSpPitchTo - gSpPitch) * (float)k;
    feeds::spaceWanted = true; feeds::radarWanted = feeds::shipsWanted = feeds::trainsWanted = feeds::auroraWanted = feeds::liveWanted = false;
}
static void updateView() {
    if (solarOn()) { updateSolarView(); return; }
    const float st = ui::step();
    static bool dragG = false, dragT = false; static float lx, ly, vx = 0, vy = 0; float dx = in.mx - lx, dy = in.my - ly; bool over = gView.has(in.mx, in.my) && !blocked(in.mx, in.my); static float travel = 0;
    if (in.pressed) dx = dy = 0; if (in.pressed && over) { dragG = true; travel = 0; } static bool rp = false; if (in.rdown && !rp && over) dragT = true; rp = in.rdown; if (!in.rdown) dragT = false;
    float deg = std::min(0.32f, gGlobe.alt * 0.7279f / std::max(200.f, gView.h) * 57.3f);
    if (dragG && in.down) { travel += fabsf(dx) + fabsf(dy); if (travel > 4) { gFly = gFollow = gSpin = false; float h = gGlobe.heading * (float)kDeg, ex = -dx * cosf(h) + dy * sinf(h), ny = dy * cosf(h) + dx * sinf(h); vx = ex * deg / std::max(0.15f, cosf((float)(gGlobe.lat * kDeg))); vy = ny * deg; gGlobe.lon += vx; gGlobe.lat += vy; vx /= st; vy /= st; } }
    else { if (!gFly) { gGlobe.lon += vx * st; gGlobe.lat += vy * st; } vx *= powf(0.92f, st); vy *= powf(0.92f, st); }
    if (in.released && dragG) { dragG = false; if (travel <= 4 && gMeasure) { vx = vy = 0; double la, lo; float k = gDpi / 96; if (gMeas.size() < 500 && gGlobe.pick(in.mx * k, in.my * k, la, lo)) gMeas.push_back({ la, lo }); } else if (travel <= 4) { vx = vy = 0; Picked p = nearest(in.mx, in.my); if (p.kind) { select(p, false); if (p.kind == KCity) gIso = p.id; } else { double la, lo; float k = gDpi / 96; if (gGlobe.pick(in.mx * k, in.my * k, la, lo)) if (auto* c = D.world->at(la, lo)) { gIso = c->iso2; gSel = {}; gFollow = false; } } } }
    if (dragT && gChase) gChaseYaw = std::remainder(gChaseYaw + dx * 0.35f, 360.f); else if (dragT) { gGlobe.heading = std::remainder(gGlobe.heading + dx * 0.35f, 360.f); gGlobe.tilt = std::clamp(gGlobe.tilt - dy * 0.35f, 0.f, 84.f); }
    static float zv = 0; if (over && in.wheel) { zv -= in.wheel * 0.075f; if (!gFollow) gFly = false; } if (gZoomBy) { zv -= gZoomBy * 0.11f; gZoomBy = 0; gFly = false; } if (fabsf(zv) > 1e-4f) { float a0 = gGlobe.alt, z = powf(std::max(0.2f, 1 + zv), st); gGlobe.alt = std::max(a0 * z, std::min(a0, gGlobe.minAlt())); z = gGlobe.alt / a0; gFAlt *= z; zv *= powf(0.8f, st); double la, lo; float k = gDpi / 96; if (!gFollow && over && a0 < 1 && gGlobe.pick(in.mx * k, in.my * k, la, lo)) { gGlobe.lat += (la - gGlobe.lat) * (1 - z); gGlobe.lon += std::remainder(lo - gGlobe.lon, 360.0) * (1 - z); } } if (gSpin) gGlobe.lon -= 0.05f * st;
    if (gFollow) { float la, lo, al; if (gSel.kind == KPlane) { if (auto* p = findPlane(gSel.id)) { planeNow(*p, la, lo); if (!gFly) gFAlt = gGlobe.alt; gFly = true; gFLat = la; gFLon = lo; } else gChase = false; } else if (gSel.kind == KSat && gChase) {} else if (gSel.kind == KSat) { int i = findSat(gSel.id); if (i >= 0 && D.sats->s[i].ok) { latLon(satPos(D.sats->s[i]), la, lo, al); if (!gFly) gFAlt = gGlobe.alt; gFly = true; gFLat = la; gFLon = lo; } } else if (gSel.kind == KTrain) { if (auto* t = findTrain(gSel.id)) { if (!gFly) gFAlt = gGlobe.alt; gFly = true; gFLat = t->lat; gFLon = t->lon; } } }
    if (gFly) { float k = 1 - powf(0.915f, st), dl = (float)std::remainder(gFLon - gGlobe.lon, 360.0), far_ = hypotf(dl * cosf((float)(gGlobe.lat * kDeg)), (float)(gFLat - gGlobe.lat)), eps = std::min(0.01f, gGlobe.alt * 0.3f); gGlobe.lat += (gFLat - gGlobe.lat) * k; gGlobe.lon += dl * k; gGlobe.alt *= powf(std::clamp(std::max(gFAlt, std::min(0.5f, far_ * 0.03f)), gChase ? 0.0012f : Globe::kMinAlt, Globe::kMaxAlt) / gGlobe.alt, k); if (!gFollow && far_ < eps && fabsf(gFAlt / gGlobe.alt - 1) < 0.005f) gFly = false; }
    if (!gChase) if (float lo = gGlobe.minAlt(); gGlobe.alt < lo) { gGlobe.alt *= powf(lo / gGlobe.alt, 1 - powf(0.9f, st)); if (gFAlt < lo) gFAlt = lo; }
    if (!gFollow || (gSel.kind != KPlane && gSel.kind != KSat)) gChase = false;
    static bool was = false; if (gChase && gSel.kind == KSat) { int i = findSat(gSel.id); if (i < 0 || !D.sats->s[i].ok) gChase = false; else { auto& q = D.sats->s[i]; XMFLOAT3 p = satPos(q); float la, lo, al; latLon(p, la, lo, al); XMFLOAT3 n{ q.p[0] + q.v[0] * 30, q.p[1] + q.v[1] * 30, q.p[2] + q.v[2] * 30 }; float la2, lo2, al2; latLon(n, la2, lo2, al2); double want = std::sqrt((double)p.x * p.x + (double)p.y * p.y + (double)p.z * p.z), hd = hypot(la2 - la, std::remainder(lo2 - lo, 360.f)) < 0.01 ? 0 : atan2(std::remainder(lo2 - lo, 360.f) * cos(la * kDeg), la2 - la) / kDeg; float k = 1 - powf(0.93f, st);
        if (!was || fabs(want - gGlobe.targetRadius) > 1) gGlobe.targetRadius = want; gGlobe.targetRadius += (want - gGlobe.targetRadius) * 0.5; gGlobe.lat = la; gGlobe.lon = lo; gFly = false; gGlobe.alt *= powf(std::clamp(gFAlt, 0.0055f, 0.12f) / gGlobe.alt, k); gFAlt = std::clamp(gFAlt, 0.0055f, 0.12f); gGlobe.tilt += (64 - gGlobe.tilt) * k; gGlobe.heading += std::remainder((float)hd + gChaseYaw - gGlobe.heading, 360.f) * k; } }
    else if (gChase) { auto& m = gMotion[gSel.id]; float k = 1 - powf(0.93f, st), kr = 1 - powf(0.8f, st); double want = airRadius(m.la, m.lo, m.alt); if (!was) gGlobe.targetRadius = want; gGlobe.targetRadius += (want - gGlobe.targetRadius) * kr; gGlobe.tilt += (74 - gGlobe.tilt) * k; gGlobe.heading += std::remainder(m.trk + gChaseYaw - gGlobe.heading, 360.f) * k; }
    else if (was) { gGlobe.targetRadius = 0; gGlobe.tilt = gGlobe.heading = 0; } was = gChase;
    lx = in.mx; ly = in.my; feeds::radarWanted = gGlobe.showRain; feeds::shipsWanted = gLShip; feeds::trainsWanted = gLTrain; feeds::basesWanted = gLBase || gTab == TBases; feeds::auroraWanted = gLAurora; tilenet::saving = gDetail == 0; gGlobe.detail = gDetail == 0 ? 0.6f : gDetail == 2 ? 1.6f : 1.f; feeds::liveWanted = gGlobe.mode == 1; feeds::setPlaneFocus(gLPlane, (float)gGlobe.lat, (float)gGlobe.lon, std::min((float)(acos(1 / (1 + gGlobe.alt)) / kDeg), gGlobe.alt * 30 + 1), gSel.kind == KPlane ? gSel.id : std::string());
}
static bool saveShot(ID3D11Texture2D* bb, const std::wstring& path) {
    D3D11_TEXTURE2D_DESC d; bb->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.MiscFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; ComPtr<ID3D11Texture2D> s; if (FAILED(gDev->CreateTexture2D(&d, nullptr, &s))) return false; gCtx->CopyResource(s.Get(), bb); D3D11_MAPPED_SUBRESOURCE m; if (FAILED(gCtx->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m))) return false;
    ComPtr<IWICImagingFactory> f; ComPtr<IWICStream> st; ComPtr<IWICBitmapEncoder> e; ComPtr<IWICBitmapFrameEncode> fr; WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGR; CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)); f->CreateStream(&st);
    bool ok = SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) && SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e)) && SUCCEEDED(e->Initialize(st.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(e->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetSize(d.Width, d.Height));
    if (ok) { ComPtr<IWICBitmap> b; ComPtr<IWICFormatConverter> c; f->CreateBitmapFromMemory(d.Width, d.Height, GUID_WICPixelFormat32bppBGR, m.RowPitch, m.RowPitch * d.Height, (BYTE*)m.pData, &b); fr->SetPixelFormat(&pf); ok = SUCCEEDED(fr->WriteSource(b.Get(), nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(e->Commit()); }
    gCtx->Unmap(s.Get(), 0); return ok;
}

static std::wstring settingsPath() { return dataDir() + L"\\settings.txt"; }
static void saveSettings() { std::ostringstream o; o << "layers=" << ((int)gLPlane | gLSat << 1 | gLCam << 2 | gLQuake << 3 | gLTemp << 4 | (int)gGlobe.showBorders << 5 | (int)gGlobe.showGrid << 6 | (int)gGlobe.terrain << 7 | (int)!gLTrail << 8 | (int)gLShip << 9 | (int)gLAirport << 10 | (int)!gLHazard << 11 | (int)gGlobe.showRain << 12 | (int)gGlobe.showCables << 13 | (int)gLAurora << 14 | (int)gLTrain << 15 | (int)!gLStorm << 16 | (int)gLBase << 17) << "\nsounds=" << [] { std::string s; for (int k : gRuleSound) s += (char)('0' + k); return s; }() << "\nmode=" << gGlobe.mode << "\nexag=" << gGlobe.exaggeration << "\nvolume=" << media::volume() << "\niso=" << gIso << "\nlang=" << i18n::code() << "\naccent=" << Accent << "\nflags=" << ((int)gFahr | gAvia << 1 | gFx << 2 | (int)!gSound << 3 | (int)!gAuto << 4 | (int)!gInApp << 5) << "\nservice=" << gSvc << "\ndetail=" << gDetail << "\n"; writeFile(settingsPath(), o.str()); }
static std::string osLang() { wchar_t b[LOCALE_NAME_MAX_LENGTH]; LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), b, LOCALE_NAME_MAX_LENGTH, 0); std::string s = U8(b); if (s.rfind("zh", 0) == 0) return s.find("TW") != std::string::npos || s.find("HK") != std::string::npos ? "zh_Hant" : "zh_Hans"; s = s.substr(0, s.find('-')); for (auto& l : i18n::languages()) if (l.code == s) return s; return "en"; }
static std::string gStartLang;
static void loadSettings() {
    std::string b; if (!readFile(settingsPath(), b)) return; std::istringstream s(b);
    for (std::string l; std::getline(s, l);) { size_t p = l.find('='); if (p == std::string::npos) continue; std::string k = l.substr(0, p), v = trim(l.substr(p + 1)); double d = atof(v.c_str());
        if (k == "layers") { int n = (int)d; gLPlane = n & 1; gLSat = n & 2; gLCam = n & 4; gLQuake = n & 8; gLTemp = n & 16; gGlobe.showBorders = n & 32; gGlobe.showGrid = n & 64; gGlobe.terrain = n & 128; gLTrail = !(n & 256); gLShip = n & 512; gLAirport = n & 1024; gLHazard = !(n & 2048); gGlobe.showRain = n & 4096; gGlobe.showCables = n & 8192; gLAurora = n & 16384; gLTrain = n & 32768; gLStorm = !(n & 65536); gLBase = n & 131072; } else if (k == "sounds") { for (size_t i = 0; i < v.size() && i < (size_t)kRules; i++) gRuleSound[i] = std::clamp(v[i] - '0', 0, 5); } else if (k == "mode") gGlobe.mode = std::clamp((int)d, 0, 2); else if (k == "exag") gGlobe.exaggeration = std::clamp((float)d, 1.f, 40.f); else if (k == "volume") media::setVolume((float)d); else if (k == "iso" && v.size() == 2) gIso = v; else if (k == "lang") { for (auto& x : i18n::languages()) if (x.code == v) gStartLang = v; } else if (k == "accent") { for (uint32_t c : kAccents) if (c == (uint32_t)d) Accent = c; } else if (k == "flags") { int n = (int)d; gFahr = n & 1; gAvia = n & 2; gFx = n & 4; gSound = !(n & 8); gAuto = !(n & 16); gInApp = !(n & 32); } else if (k == "detail") gDetail = std::clamp((int)d, 0, 2); else if (k == "service") gSvc = std::clamp((int)d, 0, 2); }
}

static LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (gShot && ((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || m == WM_CHAR)) return 0;      // 撮影中は操作を受け付けない
    float k = 96 / gDpi; auto mouse = [&] { in.mx = GET_X_LPARAM(l) * k; in.my = GET_Y_LPARAM(l) * k; };
    switch (m) {
    case WM_MOUSEMOVE: mouse(); return 0;
    case WM_APPCOMMAND: { int c = GET_APPCOMMAND_LPARAM(l); if (!musicOn()) break; if (c == APPCOMMAND_MEDIA_PLAY_PAUSE) media::pause(!media::paused()); else if (c == APPCOMMAND_MEDIA_NEXTTRACK) musicStep(1); else if (c == APPCOMMAND_MEDIA_PREVIOUSTRACK) musicStep(-1); else if (c == APPCOMMAND_MEDIA_STOP) media::stop(); else break; return TRUE; }
    case WM_LBUTTONDOWN: SetFocus(h); mouse(); in.down = in.pressed = true; SetCapture(h); return 0;
    case WM_LBUTTONUP: mouse(); in.down = false; in.released = true; if (!in.rdown) ReleaseCapture(); return 0;
    case WM_RBUTTONDOWN: mouse(); in.rdown = true; SetCapture(h); return 0;
    case WM_RBUTTONUP: in.rdown = false; if (!in.down) ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED: in.down = in.rdown = false; return 0;
    case WM_MOUSEWHEEL: in.wheel += GET_WHEEL_DELTA_WPARAM(w) / 120.f; return 0;
    case WM_CHAR: if (w == 8) in.back = true; else if (w == 13) in.enter = true; else if (w == 27) in.esc = true; else if (w == 22) in.paste = true; else if (w >= 32) in.chars += (wchar_t)w; return 0;
    case WM_KEYDOWN: if (w == VK_UP) in.nav--; else if (w == VK_DOWN) in.nav++; else if (w == 'K' && GetKeyState(VK_CONTROL) < 0) { gPal = !gPal; gPalQ.clear(); if (gPal) ui::focus("pal"); } else if (w == VK_F11) windowFull(!windowIsFull()); else if (w == VK_F9) gHideUi = !gHideUi; else if (w == VK_SPACE && !ui::typing() && musicOn() && !(l & 0x40000000)) media::pause(!media::paused()); return 0;
    case WM_SIZE: if (w != SIZE_MINIMIZED) gResize = true; return 0;
    case WM_DPICHANGED: { gDpi = (float)HIWORD(w); RECT* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = { (LONG)(1240 * gDpi / 96), (LONG)(720 * gDpi / 96) }; return 0;
    case WM_ERASEBKGND: return 1;
    case WM_APP + 1: { std::unique_ptr<std::pair<std::string, std::wstring>> p((std::pair<std::string, std::wstring>*)l); if (media::title() == p->second) media::play(p->first, p->second); return 0; }
    case WM_DESTROY: { NOTIFYICONDATAW n{ sizeof n }; n.hWnd = h; n.uID = 1; Shell_NotifyIconW(NIM_DELETE, &n); } PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    std::wstring snap;        // テスト用: 途中の画面を保存する先
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    // 動作確認用の引数: --shot out.png --wait 秒 --tab 番号 --at 緯度,経度,高度,傾き --mode n --play URL --pick 種類:ID --iso JP --wall --tvtest 番号 --do "x,y;t:文字;enter"
    std::map<std::wstring, std::wstring> arg; int n = 0; LPWSTR* av = CommandLineToArgvW(GetCommandLineW(), &n); for (int i = 1; i < n; i++) if (av[i][0] == L'-' && av[i][1] == L'-') arg[av[i] + 2] = i + 1 < n && wcsncmp(av[i + 1], L"--", 2) ? av[i + 1] : L"1"; LocalFree(av); bool shot = gShot = arg.count(L"shot") > 0;
    WNDCLASSEXW wc{ sizeof wc, 0, wndProc, 0, 0, inst, (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED), LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr, L"WorldMonitor", (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED) }; RegisterClassExW(&wc); gDpi = (float)GetDpiForSystem(); RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); int ww = std::min((int)(1640 * gDpi / 96), (int)(wa.right - wa.left)), wh = std::min((int)(960 * gDpi / 96), (int)(wa.bottom - wa.top)); if (arg.count(L"size")) swscanf_s(arg[L"size"].c_str(), L"%dx%d", &ww, &wh);
    gWnd = CreateWindowExW(shot ? WS_EX_NOACTIVATE : 0, L"WorldMonitor", L"WORLD MONITOR", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, nullptr, nullptr, inst, nullptr); gDpi = (float)GetDpiForWindow(gWnd);
    UINT fl = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT; D3D_FEATURE_LEVEL lv[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 }; HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, fl, lv, 2, D3D11_SDK_VERSION, &gDev, nullptr, &gCtx); if (FAILED(hr)) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, lv, 2, D3D11_SDK_VERSION, &gDev, nullptr, &gCtx);
    auto fail = [&](const wchar_t* t) { if (!shot) MessageBoxW(gWnd, t, L"WORLD MONITOR", MB_ICONERROR); return 1; }; if (FAILED(hr)) return fail(TR(L"Direct3D 11 を初期化できませんでした。グラフィックドライバーを更新してください。"));
    ComPtr<ID3D11Multithread> mt; if (SUCCEEDED(gCtx.As(&mt))) mt->SetMultithreadProtected(TRUE); ComPtr<IDXGIDevice1> dx; ComPtr<IDXGIAdapter> ad; ComPtr<IDXGIFactory2> fa; gDev.As(&dx); dx->GetAdapter(&ad); ad->GetParent(IID_PPV_ARGS(&fa));
    DXGI_SWAP_CHAIN_DESC1 sd{}; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; if (FAILED(fa->CreateSwapChainForHwnd(gDev.Get(), gWnd, &sd, nullptr, nullptr, &gSwap))) return fail(TR(L"画面を初期化できませんでした。")); fa->MakeWindowAssociation(gWnd, DXGI_MWA_NO_ALT_ENTER);
    if (!ui::init(gDev.Get()) || !gGlobe.init(gDev.Get(), gCtx.Get())) return fail(TR(L"描画エンジンを初期化できませんでした。")); media::init(gDev.Get()); if (!shot) { loadSettings(); loadStore(); } if (gStartLang.empty()) { std::string old; gStartLang = shot || readFile(dataDir() + L"\\settings.txt", old) ? "ja" : osLang(); }       // 以前の版から更新した場合は日本語のまま
    if (arg.count(L"lang")) gStartLang = U8(arg[L"lang"]); if (arg.count(L"noauto")) gAuto = false; i18n::set(gStartLang, gAuto); ui::setLocale(i18n::bcp47()); feeds::start();
    if (arg.count(L"tab")) gTab = std::clamp(_wtoi(arg[L"tab"].c_str()), 0, TabCount - 1); if (gTab == TWeather) gLTemp = true; if (gTab == TShips) gLShip = true; if (gTab == TTrains) gLTrain = true; if (gTab == TBases) gLBase = true; if (arg.count(L"bkind")) gBaseKind = std::clamp(_wtoi(arg[L"bkind"].c_str()), 0, kBaseN); if (arg.count(L"biso")) gBaseIso = U8(arg[L"biso"]); if (arg.count(L"sub")) gToolSub = gUtilSub = gSpaceSub = gHazSub = _wtoi(arg[L"sub"].c_str()); if (arg.count(L"era")) gGlobe.era = std::clamp(_wtoi(arg[L"era"].c_str()), 0, (int)kEras.size()); if (gTab == TCyber) gGlobe.showCables = true; if (arg.count(L"capdir")) gCapDir = arg[L"capdir"]; if (arg.count(L"detail")) gDetail = std::clamp(_wtoi(arg[L"detail"].c_str()), 0, 2); if (arg.count(L"aurora")) gLAurora = true; if (arg.count(L"rain")) gGlobe.showRain = true; if (arg.count(L"airport")) gLAirport = true; if (arg.count(L"mode")) gGlobe.mode = _wtoi(arg[L"mode"].c_str()); if (arg.count(L"iso")) gIso = U8(arg[L"iso"]); if (arg.count(L"wall")) gWall = true; if (arg.count(L"big")) gCamBig = true; if (arg.count(L"video")) gCamVideo = true; if (arg.count(L"wpage")) gWallPage = _wtoi(arg[L"wpage"].c_str()); if (arg.count(L"sat")) gSatKind = std::clamp(_wtoi(arg[L"sat"].c_str()), 0, 7); if (arg.count(L"q")) gQuery[gTab] = arg[L"q"];
    if (arg.count(L"at")) swscanf_s(arg[L"at"].c_str(), L"%lf,%lf,%f,%f,%f", &gGlobe.lat, &gGlobe.lon, &gGlobe.alt, &gGlobe.tilt, &gGlobe.heading); if (arg.count(L"play")) media::play(U8(arg[L"play"]), TR(L"テスト再生")); if (arg.count(L"mute")) media::setVolume(0);
    if (shot) SetWindowPos(gWnd, nullptr, -20000, 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); ShowWindow(gWnd, shot ? SW_SHOWNOACTIVATE : SW_SHOW); double t0 = nowSec(), wait = arg.count(L"wait") ? _wtof(arg[L"wait"].c_str()) : 15; bool picked = false; int frames = 0; double work = 0;
    for (MSG m;;) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) { if (!shot) saveSettings(); media::stop(); ExitProcess(0); } TranslateMessage(&m); DispatchMessageW(&m); }
        if (IsIconic(gWnd)) { D.sync(); updateSpace(); updateMotion(); recordTape(); tickRules(); autoNext(); Sleep(50); continue; }
        if (gResize) { gResize = false; gCtx->ClearState(); gCtx->Flush(); gSwap->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0); } ComPtr<ID3D11Texture2D> bb; if (FAILED(gSwap->GetBuffer(0, IID_PPV_ARGS(&bb)))) return fail(TR(L"画面バッファを取得できませんでした。")); double f0 = nowSec();
        D3D11_TEXTURE2D_DESC bd; bb->GetDesc(&bd); gW = bd.Width * 96 / gDpi; gH = bd.Height * 96 / gDpi; float side = std::clamp(gW * 0.235f, 320.f, 420.f); gView = { kNav + 8 + side, kTop, gW - kNav - 16 - side - std::min(side, 372.f), gH - kTop - kTick }; if (gHideUi) gView = { 0, kTop, gW, gH - kTop - kTick }; float k = gDpi / 96; RECT vr{ (LONG)(gView.x * k), (LONG)(gView.y * k), (LONG)(gView.r() * k), (LONG)(gView.b() * k) };
        if (shot && arg.count(L"do")) {      // 操作の自動再生: "x,y" でクリック、"t:文字" で入力、"enter"
            static std::vector<std::wstring> steps; static size_t at = 0; static double next = t0 + (arg.count(L"from") ? _wtof(arg[L"from"].c_str()) : wait * 0.4); if (steps.empty()) { std::wstringstream ss(arg[L"do"]); for (std::wstring s; std::getline(ss, s, L';');) steps.push_back(s); }
            static float ddx = 0, ddy = 0; if (in.down && (ddx || ddy)) { in.mx += ddx; in.my += ddy; ddx = ddy = 0; } else if (in.down) { in.down = false; in.released = true; } else if (at < steps.size() && nowSec() > next) { auto& s = steps[at++]; next = nowSec() + 0.6; float x, y; if (s == L"enter") in.enter = true; else if (s == L"esc") in.esc = true; else if (s == L"pal") { gPal = true; gPalQ.clear(); ui::focus("pal"); } else if (s.rfind(L"cap:", 0) == 0) startCapture(_wtoi(s.c_str() + 4) == 8 ? 4320 : 2160); else if (s.rfind(L"area", 0) == 0) tilenet::saveArea(gGlobe.lat, gGlobe.lon, gGlobe.alt); else if (s.rfind(L"space:", 0) == 0) { int id = 0; double d = 0; swscanf_s(s.c_str() + 6, L"%d:%lf", &id, &d); gTab = TSolar; select({ KSpace, std::to_string(id) }, false); focusSpace(std::to_string(id), d); } else if (s.rfind(L"drag:", 0) == 0) { swscanf_s(s.c_str() + 5, L"%f,%f", &ddx, &ddy); in.mx = gView.x + gView.w / 2; in.my = gView.y + gView.h * 0.3f; in.down = in.pressed = true; } else if (s.rfind(L"sub:", 0) == 0) gToolSub = gUtilSub = gSpaceSub = gHazSub = _wtoi(s.c_str() + 4); else if (s.rfind(L"meas:", 0) == 0) { double a = 0, b = 0; swscanf_s(s.c_str() + 5, L"%lf,%lf", &a, &b); gMeas.push_back({ a, b }); } else if (s.rfind(L"kp:", 0) == 0) { SpaceWx x = *feeds::spaceWx.get(); x.kp.push_back((float)_wtof(s.c_str() + 3)); x.t = nowSec(); feeds::spaceWx.set(x); } else if (s.rfind(L"haz:", 0) == 0) { auto v = *feeds::hazards.get(); Hazard h; h.kind = "volcanoes"; h.title = s.substr(4); h.id = "test"; h.t = nowSec(); v.push_back(h); feeds::hazards.set(v); } else if (s.rfind(L"web:", 0) == 0) openUrl(U8(s.substr(4))); else if (s.rfind(L"webcap:", 0) == 0) web::capture(s.substr(7)); else if (s == L"hide") gHideUi = !gHideUi; else if (s.rfind(L"msub:", 0) == 0) gMusicSub = _wtoi(s.c_str() + 5); else if (s.rfind(L"rule:", 0) == 0) { size_t c = s.find(L':', 5); gRules.push_back({ _wtoi(s.c_str() + 5), _wtof(s.c_str() + c + 1), s.substr(c + 1) }); } else if (s.rfind(L"shot:", 0) == 0) snap = s.substr(5); else if (s.rfind(L"wheel:", 0) == 0) { in.mx = gView.x + gView.w / 2; in.my = gView.y + gView.h * 0.4f; in.wheel = (float)_wtof(s.c_str() + 6); next = nowSec() + 0.15; } else if (s.rfind(L"tab:", 0) == 0) { goTab(_wtoi(s.c_str() + 4)); gSel = {}; } else if (s.rfind(L"lang:", 0) == 0) applyLang(U8(s.substr(5))); else if (s.rfind(L"wait:", 0) == 0) next = nowSec() + _wtof(s.c_str() + 5); else if (s.rfind(L"t:", 0) == 0) in.chars = s.substr(2); else if (swscanf_s(s.c_str(), L"%f,%f", &x, &y) == 2) { in.mx = x; in.my = y; in.down = in.pressed = true; } }
        }
        D.sync(); updateSpace(); updateMotion(); recordTape(); tickRules(); tvFallback(); autoNext(); updateView(); gGlobe.syncTextures(); applyCamera(vr); if (solarOn()) buildSolar(); else { buildScene(); addSpace(); } if (!picked && arg.count(L"pick") && nowSec() - t0 > wait * 0.5) { picked = true; std::string s = U8(arg[L"pick"]); size_t c = s.find(':'); std::string id = s.substr(c + 1); int kd = atoi(s.c_str()); if (id == "first" && kd == KPlane) { float best = 1e9f; for (auto& p : *D.planes) { float d = hypotf(p.lat - gGlobe.lat, p.lon - gGlobe.lon); if (!p.ground && p.speed > 150 && p.alt > 3000 && p.callsign.size() > 4 && nowSec() - p.t < 400 && d < best) { best = d; id = p.hex; } } } if (id == "first" && kd == KCam) { auto& ix = camFilter(); if (!ix.empty()) id = (*D.cams)[ix[0]].id; } select({ kd, id }, true); if (arg.count(L"chase")) { gChase = gFollow = true; gFAlt = kd == KSat ? closeAlt(nameOf(gSel)) : 0.0035f; if (kd == KSat) gChaseYaw = 35; } if (kd == KCam) if (auto* q = findCam(id); q && !q->stream.empty() && arg.count(L"video")) media::play(q->stream, q->name); }
        if (!picked && arg.count(L"tvtest") && !D.tv->empty()) { picked = true; auto i = D.tv->find(gIso); if (i != D.tv->end()) { int k = _wtoi(arg[L"tvtest"].c_str()); if (k < (int)i->second.size() && !i->second[k].urls.empty()) playTv(i->second[k]); } }
        tickCapture(vr); if (gTvBig != 2) gGlobe.render(bb.Get(), vr, gPts, gLines); ui::begin(bb.Get(), gDpi); frameUi(); ui::end(); frames++; work += nowSec() - f0;
        if (!snap.empty()) { saveShot(bb.Get(), snap); snap.clear(); }
        if (shot && nowSec() - t0 > wait) { bool ok = saveShot(bb.Get(), arg[L"shot"]); std::ostringstream o; o << "tiles=" << gGlobe.tiles().drawn() << " z=" << gGlobe.tiles().finest() << " pending=" << gGlobe.tiles().pending() << " alt_m=" << gGlobe.eyeKm() * 1000 << " cams=" << D.cams->size() << [] { std::map<std::wstring, int> n; int c[3] = {}; for (auto& x : *D.cams) { int k = x.stream.empty() ? 2 : x.clip() ? 1 : 0; c[k]++; n[x.source + (k == 0 ? L":live" : k == 1 ? L":clip" : L":still")]++; } std::ostringstream o; o << "(" << c[0] << "/" << c[1] << "/" << c[2]; for (auto& x : n) o << "; " << U8(x.first) << " " << x.second; o << ")"; return o.str(); }() << " live_open=" << media::liveStats().open << " live_playing=" << media::liveStats().playing << " wall_page=" << gWallPage << " ok=" << ok << " fps=" << frames / (nowSec() - t0) << " cpu_ms=" << work / frames * 1000 << " points=" << gPts.size() << " live=" << feeds::planeStats().live << "/" << feeds::planeStats().total << " fix_s=" << feeds::planeStats().fixesPerSec << [&] { std::vector<double> in, all; double now = nowSec(); float rad = (float)(acos(1 / (1 + gGlobe.alt)) / kDeg); rad = std::min(rad, gGlobe.alt * 30 + 1); for (auto& p : *D.planes) { if (p.ground) continue; double g = now - p.t; all.push_back(g); if (hypotf(p.lat - gGlobe.lat, (p.lon - gGlobe.lon) * cosf(gGlobe.lat * (float)kDeg)) < rad) in.push_back(g); } std::ostringstream o; for (auto* v : { &in, &all }) { std::sort(v->begin(), v->end()); o << (v == &in ? " view" : " world") << "[n=" << v->size(); if (!v->empty()) o << " med=" << (*v)[v->size() / 2] << " p90=" << (*v)[v->size() * 9 / 10]; o << "]"; } return o.str(); }() << " track[" << gTrackStat.id << "] fixes=" << gTrackStat.fixes << " mean_gap=" << (gTrackStat.fixes ? (gTrackStat.last - gTrackStat.first) / gTrackStat.fixes : 0) << " max_gap=" << gTrackStat.maxGap << " max_step_km=" << gTrackStat.maxStep << " tape=" << gTape.size() << " fired=" << gFired.size() << (gFired.empty() ? std::string() : "(" + U8(gFired[0].text) + ")") << " kbps=" << tilenet::rate() * 8 / 1000 << " area=" << tilenet::area().done << "/" << tilenet::area().total << "-" << tilenet::area().failed << " aurora=" << feeds::aurora.get()->size() << " capture=" << gCapH << " " << U8(gCapNote) << " lang=" << i18n::code() << ":" << i18n::progress().have << "/" << i18n::progress().total << " media=" << (int)media::state() << " title=" << U8(media::title()) << " video=" << media::hasVideo() << " pos=" << media::position() << "/" << media::duration() << " web=" << (int)web::state() << ":" << U8(web::title()) << "\n"; for (auto& s : feeds::statuses()) o << s.state << "\t" << U8(s.name) << "\t" << U8(s.note) << "\n"; writeFile(arg[L"shot"] + L".txt", o.str()); ExitProcess(ok ? 0 : 1); }
        hr = gSwap->Present(1, 0); if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) return fail(TR(L"グラフィックデバイスが切断されました。アプリを再起動してください。")); if (hr == DXGI_STATUS_OCCLUDED) Sleep(30);
    }
}
