#include "feeds_util.h"
#include "i18n.h"
#include <condition_variable>
#include <dpapi.h>
#include <future>
#include <set>
#include <sstream>
#include <thread>
#include <wincodec.h>
#include <wrl/client.h>
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
using Microsoft::WRL::ComPtr;

const wchar_t* const kSatKinds[8] = { L"すべて", L"有人", L"Starlink", L"測位", L"気象・地球観測", L"静止軌道", L"OneWeb他通信", L"その他" };

namespace feeds {
Snap<World> world;
Snap<std::map<std::string, Leader>> leaders;
Snap<std::vector<News>> worldNews;
Snap<std::vector<Plane>> planes;
Snap<SatFrame> sats;
Snap<std::vector<Cam>> cams;
Snap<std::vector<Quake>> quakes;
Snap<std::map<std::string, Weather>> weather;
Snap<std::vector<Coin>> coins;
Snap<std::map<std::string, std::vector<Channel>>> tv;
Snap<Social> social;
std::atomic<double> usdJpy{ 0 };
Snap<std::vector<Airport>> airports; Snap<std::vector<Ship>> ships; Snap<std::vector<JpQuake>> jpQuakes; Snap<std::vector<Hazard>> hazards; Snap<Warning> warning; Snap<SpaceWx> spaceWx;
Snap<std::vector<Launch>> launches; Snap<std::vector<Vuln>> vulns; Snap<std::vector<Cable>> cables; Snap<std::vector<int>> fearGreed; Snap<double> radarTime; Snap<std::vector<AiModel>> aiModels; Snap<std::map<std::string, Air>> air; std::atomic<bool> radarWanted{ false }, shipsWanted{ false }, auroraWanted{ false }, spaceWanted{ false }; Snap<std::vector<Aurora>> aurora; Snap<solar::Ephem> ephem; Snap<std::shared_ptr<Texture>> texBody[kBodyTex];
Snap<std::shared_ptr<Texture>> texDay, texNight, texLive, texRain;
Snap<std::shared_ptr<std::vector<float>>> texHeight;
Snap<std::shared_ptr<Patch>> texPatch;
const int kHgtW = 2048, kHgtH = 1024;
std::atomic<bool> liveWanted{ false };

// ---------------------------------------------------------------- 状態表示
static std::mutex gStatM;
static std::vector<Status> gStat;
static void report(const std::wstring& name, bool ok, const std::wstring& note) {
    std::lock_guard<std::mutex> l(gStatM);
    for (auto& s : gStat) if (s.name == name) { s.state = ok ? 1 : 2; s.note = note; if (ok) s.t = nowSec(); return; }
    gStat.push_back({ name, note, ok ? nowSec() : 0, ok ? 1 : 2 });
}
std::vector<Status> statuses() { std::lock_guard<std::mutex> l(gStatM); return gStat; }

static std::atomic<int> gLang{ 0 };
void languageChanged() { gLang++; }
void loop(const wchar_t* name, double everySec, std::function<bool(std::wstring&)> f, bool lang) {
    { std::lock_guard<std::mutex> l(gStatM); gStat.push_back({ name, L"接続中…", 0, 0 }); }
    std::thread([=] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        for (;;) {
            std::wstring note; bool ok = false; int gen = gLang;
            try { ok = f(note); } catch (...) { note = L"解析エラー"; }
            report(name, ok, note);
            double w = ok ? everySec : std::max(30.0, std::min(everySec, 300.0)); if (!lang) { Sleep((DWORD)(1000 * w)); continue; }
            for (double e = nowSec() + w; nowSec() < e && gen == gLang;) Sleep(300);       // 言語が変わったらすぐ取り直す
        }
    }).detach();
}
bool getJson(const std::string& url, Json& j, int* status, const std::string& hdr) {
    HttpResult r = httpGet(url, hdr);
    if (status) *status = r.status;
    return r.ok() && Json::parse(r.body, j);
}
std::wstring netNote(int status) { return status ? rawFmt(L"HTTP %d", status) : std::wstring(L"通信できません"); }
bool keptGet(const std::string& url, const std::string& file, std::string& out, bool& old, int* status) {
    HttpResult r = httpGet(url); if (status) *status = r.status; std::wstring path = dataDir() + L"\\cache\\" + W(file); old = !(r.ok() && !r.body.empty()); if (!old) { out = std::move(r.body); writeFile(path, out); return true; } return readFile(path, out) && !out.empty();
}
bool keptJson(const std::string& url, const std::string& file, Json& j, bool& old, int* status) { std::string b; return keptGet(url, file, b, old, status) && Json::parse(b, j); }
bool cachedJson(const std::string& url, const std::string& file, double age, Json& j) {
    std::string b; return cachedGet(url, file, age, b) && Json::parse(b, j);
}

// ---------------------------------------------------------------- 画像
bool decodeImage(const std::string& bytes, Texture& out, int maxDim) {
    ComPtr<IWICImagingFactory> f; ComPtr<IWICStream> st; ComPtr<IWICBitmapDecoder> d; ComPtr<IWICBitmapFrameDecode> fr; ComPtr<IWICFormatConverter> cv;
    if (bytes.empty() || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) return false;
    if (FAILED(f->CreateStream(&st)) || FAILED(st->InitializeFromMemory((BYTE*)bytes.data(), (DWORD)bytes.size()))) return false;
    if (FAILED(f->CreateDecoderFromStream(st.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &d)) || FAILED(d->GetFrame(0, &fr))) return false;
    UINT w = 0, h = 0; fr->GetSize(&w, &h);
    if (!w || !h || w > 16384 || h > 16384) return false;
    ComPtr<IWICBitmapSource> src = fr;
    if (maxDim && (int)std::max(w, h) > maxDim) {
        ComPtr<IWICBitmapScaler> sc; double k = (double)maxDim / std::max(w, h);
        w = std::max(1u, (UINT)(w * k)); h = std::max(1u, (UINT)(h * k));
        if (FAILED(f->CreateBitmapScaler(&sc)) || FAILED(sc->Initialize(src.Get(), w, h, WICBitmapInterpolationModeFant))) return false;
        src = sc;
    }
    if (FAILED(f->CreateFormatConverter(&cv)) || FAILED(cv->Initialize(src.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    out.w = (int)w; out.h = (int)h; out.px.resize((size_t)w * h);
    return SUCCEEDED(cv->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE*)out.px.data()));
}

static std::string gibs(const char* layer, int w, int h, float lat0, float lon0, float lat1, float lon1, const std::string& time) {
    char b[600];
    sprintf_s(b, "https://gibs.earthdata.nasa.gov/wms/epsg4326/best/wms.cgi?SERVICE=WMS&REQUEST=GetMap&VERSION=1.3.0&CRS=EPSG:4326&FORMAT=image/jpeg&LAYERS=%s&WIDTH=%d&HEIGHT=%d&BBOX=%.4f,%.4f,%.4f,%.4f%s%s",
        layer, w, h, lat0, lon0, lat1, lon1, time.empty() ? "" : "&TIME=", time.c_str());
    return b;
}
static const char* kDayLayer = "BlueMarble_ShadedRelief_Bathymetry";
static const char* kLiveLayer = "VIIRS_NOAA21_CorrectedReflectance_TrueColor";
static std::string liveDate() {     // 全球が埋まっている直近の日(約30時間前)
    return U8(clockText(nowSec() - 30 * 3600, false, true).substr(0, 10));
}
static bool loadTexture(const std::string& url, const std::string& file, double age, Snap<std::shared_ptr<Texture>>& dst) {
    std::string b; auto t = std::make_shared<Texture>();
    if (!cachedGet(url, file, age, b) || !decodeImage(b, *t)) return false;
    dst.set(t);
    return true;
}

// Terrarium標高タイル(Webメルカトル z=3, 8x8枚)を正距円筒 2048x1024 に再投影する
static bool loadHeight() {
    constexpr int N = 8, S = 2048;
    std::vector<float> merc((size_t)S * S);
    std::vector<std::future<bool>> jobs; std::atomic<int> next{ 0 };
    auto work = [&] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        for (int i; (i = next++) < N * N;) {
            int x = i % N, y = i / N; std::string b; Texture t;
            std::string p = std::to_string(x) + "/" + std::to_string(y);
            if (!cachedGet("https://s3.amazonaws.com/elevation-tiles-prod/terrarium/3/" + p + ".png", "dem3_" + std::to_string(x) + "_" + std::to_string(y) + ".png", 1e12, b) || !decodeImage(b, t) || t.w != 256 || t.h != 256) return false;
            for (int r = 0; r < 256; r++) for (int c = 0; c < 256; c++) {
                uint32_t v = t.px[(size_t)r * 256 + c];
                merc[(size_t)(y * 256 + r) * S + x * 256 + c] = (float)(((v >> 16) & 255) * 256.0 + ((v >> 8) & 255) + (v & 255) / 256.0 - 32768.0);
            }
        }
        return true;
    };
    for (int i = 0; i < 6; i++) jobs.push_back(std::async(std::launch::async, work));
    bool ok = true; for (auto& j : jobs) ok &= j.get();
    if (!ok) return false;
    auto out = std::make_shared<std::vector<float>>((size_t)kHgtW * kHgtH);
    for (int y = 0; y < kHgtH; y++) {
        double lat = std::clamp((0.5 - (y + 0.5) / kHgtH) * kPi, -85.05 * kDeg, 85.05 * kDeg);
        double my = (1 - std::log(std::tan(lat) + 1 / std::cos(lat)) / kPi) / 2 * S - 0.5;
        int y0 = std::clamp((int)std::floor(my), 0, S - 2); float fy = (float)std::clamp(my - y0, 0.0, 1.0);
        for (int x = 0; x < kHgtW; x++) (*out)[(size_t)y * kHgtW + x] = merc[(size_t)y0 * S + x] * (1 - fy) + merc[(size_t)(y0 + 1) * S + x] * fy;
    }
    texHeight.set(out);
    return true;
}

static std::mutex gPatchM; static std::condition_variable gPatchCv; static bool gPatchReq = false; static float gPatchV[3]; static bool gPatchLive;
void requestPatch(float lat, float lon, float span, bool live) {
    std::lock_guard<std::mutex> l(gPatchM);
    gPatchV[0] = lat; gPatchV[1] = lon; gPatchV[2] = span; gPatchLive = live; gPatchReq = true;
    gPatchCv.notify_one();
}
static void patchThread() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    for (;;) {
        float la, lo, sp; bool live;
        { std::unique_lock<std::mutex> l(gPatchM); gPatchCv.wait(l, [] { return gPatchReq; }); gPatchReq = false; la = gPatchV[0]; lo = gPatchV[1]; sp = gPatchV[2]; live = gPatchLive; }
        float a0 = std::max(-90.f, la - sp / 2), a1 = std::min(90.f, la + sp / 2);
        float ls = std::min(170.f, sp * 1.5f / std::max(0.25f, (float)std::cos(la * kDeg)));
        float o0 = std::max(-180.f, lo - ls / 2), o1 = std::min(180.f, lo + ls / 2);
        auto p = std::make_shared<Patch>();
        p->lat0 = a0; p->lon0 = o0; p->latSpan = a1 - a0; p->lonSpan = o1 - o0;
        HttpResult r = httpGet(gibs(live ? kLiveLayer : kDayLayer, 2560, 1706, a0, o0, a1, o1, live ? liveDate() : ""), "", 40000);
        if (r.ok() && decodeImage(r.body, p->tex)) texPatch.set(p);
    }
}

// ---------------------------------------------------------------- 国・人口・政治
double Country_popNow(const Country& c, double t) {
    if (!c.popYear) return c.pop;
    double mid = parseTime(std::to_string(c.popYear) + "-07-01T00:00:00Z");     // 世界銀行の値は年央推計
    return c.popBase * std::pow(1 + c.growth / 100, (t - mid) / (365.25 * 86400));
}

static bool loadWorld(std::wstring& note) {
    Json ne, wb, ind[4];
    if (!cachedJson("https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/ne_50m_admin_0_countries.geojson", "countries.geojson", 30 * 86400, ne)) { note = L"国境データ取得失敗"; return false; }
    World w;
    for (auto& f : ne["features"].a) {
        auto& p = f["properties"]; Country c;
        c.iso2 = p["ISO_A2_EH"].s; if (c.iso2.size() != 2) c.iso2 = p["ISO_A2"].s;
        if (c.iso2.size() != 2) c.iso2 = "~" + p["ADM0_A3"].s;      // ISO未割当地域
        c.iso3 = p["ADM0_A3"].s; c.nameEn = W(p["NAME"].s); c.nameJa = W(p["NAME_JA"].s);
        if (c.nameJa.empty()) c.nameJa = c.nameEn;
        c.labelLat = c.lat = (float)p["LABEL_Y"].num(); c.labelLon = c.lon = (float)p["LABEL_X"].num();
        c.pop = p["POP_EST"].num();
        auto poly = [&](const Json& g) {
            for (auto& r : g.a) {
                Ring q{ {}, 1e9f, 1e9f, -1e9f, -1e9f };
                for (auto& v : r.a) {
                    float x = (float)v[(size_t)0].num(), y = (float)v[(size_t)1].num();
                    q.p.push_back({ x, y });
                    q.x0 = std::min(q.x0, x); q.x1 = std::max(q.x1, x); q.y0 = std::min(q.y0, y); q.y1 = std::max(q.y1, y);
                }
                c.rings.push_back(std::move(q));
            }
        };
        auto& g = f["geometry"];
        if (g["type"].s == "Polygon") poly(g["coordinates"]); else for (auto& q : g["coordinates"].a) poly(q);
        if (w.byIso.count(c.iso2)) {    // 同じISOの海外領などは本国に形状だけ統合
            auto& m = w.list[w.byIso[c.iso2]];
            if (c.pop > m.pop) std::swap(c, m);
            m.rings.insert(m.rings.end(), c.rings.begin(), c.rings.end());
        } else { w.byIso[c.iso2] = (int)w.list.size(); w.list.push_back(std::move(c)); }
    }
    static const char* id[4] = { "SP.POP.TOTL", "SP.POP.GROW", "SP.DYN.CBRT.IN", "SP.DYN.CDRT.IN" };
    std::vector<std::future<bool>> fs;
    for (int i = 0; i < 4; i++) fs.push_back(std::async(std::launch::async, [&, i] {
        return cachedJson(std::string("https://api.worldbank.org/v2/country/all/indicator/") + id[i] + "?format=json&per_page=400&mrnev=1", std::string("wb_") + id[i] + ".json", 7 * 86400, ind[i]); }));
    bool okC = cachedJson("https://api.worldbank.org/v2/country?format=json&per_page=400", "wb_country.json", 30 * 86400, wb);
    bool okI = true; for (auto& f : fs) okI &= f.get();
    std::unordered_map<std::string, int> by3;
    for (size_t i = 0; i < w.list.size(); i++) by3[w.list[i].iso3] = (int)i;
    for (auto& c : wb[(size_t)1].a) {
        auto it = w.byIso.find(c["iso2Code"].s);
        if (it == w.byIso.end()) continue;
        auto& x = w.list[it->second];
        by3[c["id"].s] = it->second;
        x.region = W(trim(c["region"]["value"].s));
        if (!c["capitalCity"].s.empty() && !c["latitude"].s.empty()) { x.capital = W(c["capitalCity"].s); x.lat = (float)c["latitude"].num(); x.lon = (float)c["longitude"].num(); }
    }
    w.total.nameJa = L"世界";
    for (int i = 0; i < 4; i++) for (auto& r : ind[i][(size_t)1].a) {
        Country* c = nullptr; auto& k = r["countryiso3code"].s;
        if (k == "WLD") c = &w.total; else { auto it = by3.find(k); if (it != by3.end()) c = &w.list[it->second]; }
        if (!c || r["value"].isNull()) continue;
        double v = r["value"].num();
        if (i == 0) { c->pop = c->popBase = v; c->popYear = atoi(r["date"].s.c_str()); }
        else if (i == 1) c->growth = v; else if (i == 2) c->birth = v; else c->death = v;
    }
    std::sort(w.list.begin(), w.list.end(), [](auto& a, auto& b) { return CompareStringEx(L"ja-JP", 0, a.nameJa.c_str(), -1, b.nameJa.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; });
    w.byIso.clear();
    for (size_t i = 0; i < w.list.size(); i++) w.byIso[w.list[i].iso2] = (int)i;
    note = rawFmt(L"%d 国・地域%s", (int)w.list.size(), okC && okI ? L"" : L" (人口統計は一部欠落)");
    world.set(std::move(w));
    return okC && okI;
}

static bool loadLeaders(std::wstring& note) {
    // P35=元首 P6=政府の長 P122=政体。退任済みを除き、就任日が最も新しい人物を採用する
    std::map<std::string, Leader> m; std::string lg = i18n::bcp47(); if (lg == "zh-Hant") lg = "zh-tw"; else if (lg == "zh-Hans") lg = "zh-cn";
    for (const char* p : { "P35", "P6", "P122" }) {
        std::string P = p, q = "SELECT ?iso ?vLabel ?start WHERE { ?c wdt:P297 ?iso; wdt:P31 wd:Q3624078; p:" + P + " ?s. ?s ps:" + P + " ?v. FILTER NOT EXISTS { ?s pq:P582 ?e } "
            "FILTER NOT EXISTS { ?s wikibase:rank wikibase:DeprecatedRank } OPTIONAL { ?s pq:P580 ?start } SERVICE wikibase:label { bd:serviceParam wikibase:language \"" + (lg == "ja" ? "ja,en" : lg + ",en") + "\". } }";
        Json j;
        if (!cachedJson("https://query.wikidata.org/sparql?format=json&query=" + urlEncode(q), "leaders_" + (lg == "ja" ? "" : lg + "_") + P + ".json", 86400, j)) { note = L"Wikidata取得失敗"; return false; }
        std::map<std::string, std::string> best;
        for (auto& b : j["results"]["bindings"].a) {
            auto& iso = b["iso"]["value"].s; auto& start = b["start"]["value"].s; std::wstring v = W(b["vLabel"]["value"].s); auto& l = m[iso];
            if (v.empty() || (v[0] == L'Q' && v.size() > 1 && iswdigit(v[1]))) continue;
            if (P == "P122") { if (l.form.find(v) == std::wstring::npos && l.form.size() < 24) l.form += (l.form.empty() ? L"" : L" / ") + v; continue; }
            if (best.count(iso) && start <= best[iso]) continue;
            best[iso] = start;
            (P == "P35" ? l.head : l.gov) = v + (start.size() >= 7 ? fmt(L" (%s年〜)", W(start.substr(0, 4)).c_str()) : L"");
        }
    }
    note = rawFmt(L"%d か国 (Wikidata)", (int)m.size());
    leaders.set(std::move(m));
    return true;
}
static std::vector<News> parseRss(const std::string& xml, const wchar_t* src) {
    std::vector<News> v;
    xmlEach(xml, "item", [&](const std::string& it) {
        News n; n.title = W(xmlTag(it, "title")); n.link = xmlTag(it, "link"); n.time = parseTime(xmlTag(it, "pubDate"));
        std::string s = xmlTag(it, "source"); n.source = s.empty() ? src : W(s);
        std::wstring tail = L" - " + n.source;      // Googleニュースは題名末尾に媒体名が付く
        if (n.title.size() > tail.size() && n.title.compare(n.title.size() - tail.size(), tail.size(), tail) == 0) n.title.resize(n.title.size() - tail.size());
        if (!n.title.empty()) v.push_back(std::move(n));
    });
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.time > b.time; });
    return v;
}
static std::string gnewsLocale() {
    static const std::map<std::string, std::string> k = { { "ja", "hl=ja&gl=JP&ceid=JP:ja" }, { "en", "hl=en-US&gl=US&ceid=US:en" }, { "zh_Hans", "hl=zh-CN&gl=CN&ceid=CN:zh-Hans" }, { "zh", "hl=zh-CN&gl=CN&ceid=CN:zh-Hans" }, { "zh_Hant", "hl=zh-TW&gl=TW&ceid=TW:zh-Hant" }, { "pt", "hl=pt-BR&gl=BR&ceid=BR:pt-419" }, { "es", "hl=es&gl=ES&ceid=ES:es" }, { "nb", "hl=no&gl=NO&ceid=NO:no" }, { "ar", "hl=ar&gl=EG&ceid=EG:ar" } };
    std::string c = i18n::code(); auto i = k.find(c); if (i != k.end()) return i->second; c = c.substr(0, c.find('_')); std::string g = i18n::region(); return "hl=" + c + "&gl=" + g + "&ceid=" + g + ":" + c;
}
static std::string gnews(const std::wstring& q) { return "https://news.google.com/rss/search?q=" + urlEncode(U8(q)) + "&" + gnewsLocale(); }
static void scanNews(const std::vector<News>& v);

static bool loadNews(std::wstring& note) {
    struct S { std::string url; const wchar_t* name; };
    std::vector<S> src = { { "https://www.nhk.or.jp/rss/news/cat4.xml", L"NHK 政治" }, { "https://www.nhk.or.jp/rss/news/cat6.xml", L"NHK 国際" },
        { "https://feeds.bbci.co.uk/news/world/rss.xml", L"BBC World" }, { gnews(L"国際 政治 when:1d"), L"Google News" } };
    if (i18n::code() != "ja") src = { { "https://news.google.com/rss/headlines/section/topic/WORLD?" + gnewsLocale(), L"Google News" }, { "https://feeds.bbci.co.uk/news/world/rss.xml", L"BBC World" } };
    std::vector<std::future<std::vector<News>>> f; std::atomic<int> live{ 0 }; int no = 0;
    for (auto& s : src) f.push_back(std::async(std::launch::async, [&live, s, file = "news_" + i18n::code() + std::to_string(no++) + ".xml"] { std::string b; bool old; if (!keptGet(s.url, file, b, old)) return std::vector<News>(); live += !old; return parseRss(b, s.name); }));
    std::vector<News> all; int ok = 0;
    for (auto& x : f) { auto v = x.get(); ok += !v.empty(); if (v.size() > 40) v.resize(40); all.insert(all.end(), v.begin(), v.end()); }
    if (all.empty()) { note = L"取得失敗"; return false; }
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.time > b.time; }); if (!live) { note = kOld; worldNews.set(std::move(all)); return false; }
    note = rawFmt(L"%d 件 / %d 媒体", (int)all.size(), ok);
    scanNews(all);
    worldNews.set(std::move(all));
    return true;
}
std::shared_ptr<const std::vector<News>> countryNews(const Country& c, bool& busy) {
    static Lazy<std::vector<News>> z; std::wstring n = i18n::code() == "ja" ? c.nameJa : i18n::countryName(c.iso2), q = (n.empty() ? c.nameEn : n) + L" " + TR(L"政治") + L" when:14d";
    auto r = z.get(c.iso2 + i18n::code(), 900, [q](std::vector<News>& o) { auto h = httpGet(gnews(q)); if (!h.ok()) return false; o = parseRss(h.body, L"Google News"); return true; });
    busy = r.busy; return r.v;
}

// ---------------------------------------------------------------- 航空機
static std::mutex gPlaneM; static std::unordered_map<std::string, Plane> gPlanes; static std::deque<std::pair<double, int>> gFixes;
static std::mutex gFocusM; static struct { bool on = false; float lat = 0, lon = 0, radius = 60; std::string hex; } gFocus;
static std::atomic<int> gLive{ 0 }, gTotal{ 0 }; static std::atomic<float> gRate{ 0 };
void setPlaneFocus(bool on, float lat, float lon, float radius, const std::string& hex) { std::lock_guard<std::mutex> l(gFocusM); gFocus.on = on; gFocus.lat = lat; gFocus.lon = lon; gFocus.radius = radius; gFocus.hex = hex; }
PlaneStats planeStats() { return { gTotal, gLive, gRate }; }

// ICAO 24bitアドレスの国別割当(主な国)
std::wstring hexCountry(const std::string& hex) {
    static const struct { unsigned a, b; const wchar_t* n; } k[] = { { 0x008000, 0x00FFFF, L"South Africa" }, { 0x010000, 0x017FFF, L"Egypt" }, { 0x020000, 0x027FFF, L"Morocco" }, { 0x040000, 0x040FFF, L"Ethiopia" }, { 0x060000, 0x0603FF, L"Mauritius" }, { 0x06A000, 0x06A3FF, L"Qatar" },
        { 0x0D0000, 0x0D7FFF, L"Mexico" }, { 0x100000, 0x1FFFFF, L"Russian Federation" }, { 0x300000, 0x33FFFF, L"Italy" }, { 0x340000, 0x37FFFF, L"Spain" }, { 0x380000, 0x3BFFFF, L"France" }, { 0x3C0000, 0x3FFFFF, L"Germany" }, { 0x400000, 0x43FFFF, L"United Kingdom" },
        { 0x440000, 0x447FFF, L"Austria" }, { 0x448000, 0x44FFFF, L"Belgium" }, { 0x450000, 0x457FFF, L"Bulgaria" }, { 0x458000, 0x45FFFF, L"Denmark" }, { 0x460000, 0x467FFF, L"Finland" }, { 0x468000, 0x46FFFF, L"Greece" }, { 0x470000, 0x477FFF, L"Hungary" }, { 0x478000, 0x47FFFF, L"Norway" },
        { 0x480000, 0x487FFF, L"Netherlands" }, { 0x488000, 0x48FFFF, L"Poland" }, { 0x490000, 0x497FFF, L"Portugal" }, { 0x498000, 0x49FFFF, L"Czech Republic" }, { 0x4A0000, 0x4A7FFF, L"Romania" }, { 0x4A8000, 0x4AFFFF, L"Sweden" }, { 0x4B0000, 0x4B7FFF, L"Switzerland" }, { 0x4B8000, 0x4BFFFF, L"Turkey" },
        { 0x4CA000, 0x4CAFFF, L"Ireland" }, { 0x4D0000, 0x4D03FF, L"Luxembourg" }, { 0x4D2000, 0x4D2FFF, L"Malta" }, { 0x508000, 0x50FFFF, L"Ukraine" }, { 0x710000, 0x717FFF, L"Saudi Arabia" }, { 0x718000, 0x71FFFF, L"Republic of Korea" }, { 0x738000, 0x73FFFF, L"Israel" }, { 0x750000, 0x757FFF, L"Malaysia" },
        { 0x758000, 0x75FFFF, L"Philippines" }, { 0x760000, 0x767FFF, L"Pakistan" }, { 0x768000, 0x76FFFF, L"Singapore" }, { 0x780000, 0x7BFFFF, L"China" }, { 0x7C0000, 0x7FFFFF, L"Australia" }, { 0x800000, 0x83FFFF, L"India" }, { 0x840000, 0x87FFFF, L"Japan" }, { 0x880000, 0x887FFF, L"Thailand" }, { 0x888000, 0x88FFFF, L"Viet Nam" },
        { 0x896000, 0x896FFF, L"United Arab Emirates" }, { 0x899000, 0x8993FF, L"Taiwan" }, { 0x8A0000, 0x8A7FFF, L"Indonesia" }, { 0xA00000, 0xAFFFFF, L"United States" }, { 0xC00000, 0xC3FFFF, L"Canada" }, { 0xC80000, 0xC87FFF, L"New Zealand" }, { 0xE00000, 0xE3FFFF, L"Argentina" }, { 0xE40000, 0xE7FFFF, L"Brazil" }, { 0xE80000, 0xE80FFF, L"Chile" } };
    unsigned v = (unsigned)strtoul(hex.c_str(), nullptr, 16);
    for (auto& r : k) if (v >= r.a && v <= r.b) return r.n;
    return {};
}

static void publishPlanes() {
    static std::mutex pm; std::lock_guard<std::mutex> pl(pm);      // 複数の受信スレッドからの公開順を守る
    std::vector<Plane> v; double now = nowSec(); int live = 0, fixes = 0;
    { std::lock_guard<std::mutex> l(gPlaneM); v.reserve(gPlanes.size());
      for (auto i = gPlanes.begin(); i != gPlanes.end();) { if (now - i->second.t > 900) i = gPlanes.erase(i); else { live += now - i->second.t < 15; v.push_back(i->second); ++i; } }
      while (!gFixes.empty() && now - gFixes.front().first > 20) gFixes.pop_front(); for (auto& f : gFixes) fixes += f.second; }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { bool x = !a.callsign.empty() && iswalpha(a.callsign[0]) && !a.ground, y = !b.callsign.empty() && iswalpha(b.callsign[0]) && !b.ground; return x != y ? x : a.callsign != b.callsign ? a.callsign < b.callsign : a.hex < b.hex; });
    gLive = live; gTotal = (int)v.size(); gRate = fixes / 20.f; planes.set(std::move(v));
}
static void finishPlane(Plane& p) { if (p.country.empty()) p.country = hexCountry(p.hex); p.key = lower(p.callsign + L"|" + p.country + L"|" + p.reg + L"|" + W(p.hex) + L"|" + p.type + L"|" + p.desc + L"|" + p.owner); }

static bool loadOpenSky(std::wstring& note) {       // 全体像の把握用。細かい更新は下の planeWorker が担う
    Json j; int st = 0; std::string b; std::wstring file = dataDir() + L"\\cache\\opensky.json";
    bool have = fileAge(file) < 240 && readFile(file, b) && Json::parse(b, j);      // 再起動で無料枠を浪費しない
    if (!have) { HttpResult h = httpGet("https://opensky-network.org/api/states/all"); st = h.status; j = Json(); have = h.ok() && Json::parse(h.body, j); if (have) writeFile(file, h.body); }
    if (!have) { note = st == 429 ? L"本日の無料枠を使い切りました" : netNote(st); return false; }
    int n = 0;
    { std::lock_guard<std::mutex> l(gPlaneM);
      for (auto& s : j["states"].a) {
          if (s[5].isNull() || s[6].isNull() || nowSec() - s[3].num() > 900) continue;
          Plane& p = gPlanes[s[0].s]; double t = s[3].num(); n++;
          if (p.t > t) continue;          // adsb側の新しい値を古い値で上書きしない
          p.hex = s[0].s; p.callsign = W(trim(s[1].s)); p.country = W(s[2].s); p.lon = (float)s[5].num(); p.lat = (float)s[6].num();
          p.alt = (float)(s[7].isNull() ? s[13].num() : s[7].num()); p.ground = s[8].truthy(); p.speed = (float)s[9].num(); p.track = (float)s[10].num(); p.vrate = (float)s[11].num(); p.turn = 0;
          p.squawk = s[14].s; p.t = t; finishPlane(p);
      } }
    publishPlanes(); note = rawFmt(L"%d 機 (全体把握)", n);
    return true;
}
static int mergeAdsb(const Json& j, double sampled) {       // sampled = サーバーが応答を作った時刻の推定値
    int n = 0; std::lock_guard<std::mutex> l(gPlaneM);
    for (auto& a : (j["ac"].isNull() ? j["aircraft"] : j["ac"]).a) {
        auto& hex = a["hex"].s; if (a["lat"].isNull() || hex.empty() || hex[0] == '~') continue;
        double t = sampled - a["seen_pos"].num(); Plane& p = gPlanes[hex];
        if (p.t >= t - 0.05) continue;
        p.hex = hex; p.lat = (float)a["lat"].num(); p.lon = (float)a["lon"].num();
        if (!a["flight"].s.empty()) p.callsign = W(trim(a["flight"].s));
        if (!a["r"].s.empty()) p.reg = W(a["r"].s); if (!a["t"].s.empty()) p.type = W(a["t"].s); if (!a["desc"].s.empty()) p.desc = W(a["desc"].s); if (!a["ownOp"].s.empty()) p.owner = W(a["ownOp"].s);
        if (!a["category"].s.empty()) p.category = a["category"].s; if ((int)a["dbFlags"].num() & 1) p.military = true;
        p.ground = a["alt_baro"].s == "ground"; p.alt = p.ground ? 0 : (float)((a["alt_baro"].isNull() ? a["alt_geom"] : a["alt_baro"]).num() * 0.3048);
        p.speed = (float)(a["gs"].num() * 0.514444); if (!a["track"].isNull()) p.track = (float)a["track"].num(); p.turn = (float)std::clamp(a["track_rate"].num(), -4.0, 4.0);
        p.vrate = (float)((a["baro_rate"].isNull() ? a["geom_rate"] : a["baro_rate"]).num() * 0.00508); if (!a["squawk"].s.empty()) p.squawk = a["squawk"].s;
        p.t = t; finishPlane(p); n++;
    }
    if (n) gFixes.push_back({ nowSec(), n });
    return n;
}

// 地球を半径250海里の円で敷き詰め、「見えているか・機数・前回からの経過」で優先度を決めて巡回する
struct Tile { float lat, lon; int n = 0; double t = 0; };
static std::mutex gTileM; static std::vector<Tile> gTiles; static std::vector<std::pair<int, int>> gRows;      // 行ごとの(先頭, 個数)
constexpr float kTileStep = 5.8f, kTileLat0 = -58;
static void countTiles() {
    if (gTiles.empty()) for (float la = kTileLat0; la < 80; la += kTileStep) { int n = std::max(1, (int)std::ceil(360 * cos(la * kDeg) / kTileStep)); gRows.push_back({ (int)gTiles.size(), n }); for (int i = 0; i < n; i++) gTiles.push_back({ la, -180 + 360.f * (i + 0.5f) / n }); }
    for (auto& t : gTiles) t.n = 0;
    std::lock_guard<std::mutex> l(gPlaneM);
    for (auto& p : gPlanes) { int r = (int)std::lround((p.second.lat - kTileLat0) / kTileStep); if (r < 0 || r >= (int)gRows.size()) continue; int c = std::clamp((int)((p.second.lon + 180) / 360 * gRows[r].second), 0, gRows[r].second - 1); gTiles[gRows[r].first + c].n++; }
}
static float angle(float a, float b, float c, float d) { double x = sin(a * kDeg) * sin(c * kDeg) + cos(a * kDeg) * cos(c * kDeg) * cos((b - d) * kDeg); return (float)(acos(std::clamp(x, -1.0, 1.0)) / kDeg); }
static void nextTarget(unsigned tick, bool primary, float& lat, float& lon) {
    decltype(gFocus) f; { std::lock_guard<std::mutex> l(gFocusM); f = gFocus; }
    if (primary && f.on && tick % 4 != 3) {      // 4回中3回は追跡機、または拡大地域の中心に使う
        if (!f.hex.empty()) { std::lock_guard<std::mutex> l(gPlaneM); auto i = gPlanes.find(f.hex); if (i != gPlanes.end()) { lat = i->second.lat; lon = i->second.lon; return; } }
        if (f.radius < 5) { lat = f.lat; lon = f.lon; return; }
    }
    std::lock_guard<std::mutex> l(gTileM); double now = nowSec(), best = -1; Tile* pick = nullptr;
    static double counted = 0; if (now - counted > 5) { counted = now; countTiles(); }
    bool viewOnly = primary && f.on && tick % 4 != 3;       // 主回線の4回中3回は画面内だけを巡回する
    for (auto& t : gTiles) { if (viewOnly && angle(t.lat, t.lon, f.lat, f.lon) > f.radius + 2.5f) continue; double s = std::min(now - t.t, 1800.0) * std::pow(t.n + 0.05, 0.6); if (s > best) { best = s; pick = &t; } }
    if (!pick) pick = &gTiles[tick % gTiles.size()];
    pick->t = now; lat = pick->lat; lon = pick->lon;
}
static void planeWorker(const wchar_t* name, const char* url, double period, bool primary) {
    report(name, false, L"接続中…"); double back = 0; unsigned tick = 0;
    for (;; tick++) {
        double t0 = nowSec(); float la = 0, lo = 0; char u[200]; Json j; bool mil = !primary && tick % 12 == 1;
        if (mil) sprintf_s(u, "https://api.adsb.lol/v2/mil"); else { nextTarget(tick, primary, la, lo); sprintf_s(u, url, la, lo); }
        HttpResult r = httpGet(u, "", 8000); double t1 = nowSec();
        if (r.ok() && Json::parse(r.body, j)) { mergeAdsb(j, (t0 + t1) / 2); publishPlanes(); back = 0; auto s = planeStats(); report(name, true, primary ? rawFmt(L"%.0f 測位/秒", s.fixesPerSec) : std::wstring(L"補助受信・軍用機")); }
        else { back = std::min(60.0, back ? back * 2 : r.status == 429 ? 10 : 3); report(name, false, r.status == 429 ? L"混雑のため間隔を調整中" : r.status ? fmt(L"HTTP %d", r.status) : L"応答なし"); }
        Sleep((DWORD)(1000 * std::max(0.05, period + back - (nowSec() - t0))));
    }
}

double groundKm(double la1, double lo1, double la2, double lo2) {
    return acos(std::clamp(sin(la1 * kDeg) * sin(la2 * kDeg) + cos(la1 * kDeg) * cos(la2 * kDeg) * cos((lo1 - lo2) * kDeg), -1.0, 1.0)) * kEarthKm;
}
// 現在地を経由した距離が、直行距離の1.6倍+300kmを超えたら別の便とみなす。
// 空域の閉鎖による大回り(東京〜ヘルシンキの北極経由で約1.4倍)や、空港周辺の迂回・待機は許す
bool routeFits(const Route& r, double lat, double lon) {
    if (!r.known) return false;
    double via = groundKm(r.from.lat, r.from.lon, lat, lon) + groundKm(lat, lon, r.to.lat, r.to.lon);
    return via <= groundKm(r.from.lat, r.from.lon, r.to.lat, r.to.lon) * 1.6 + 300;
}
std::shared_ptr<const Route> route(const std::string& cs, bool& busy) {
    static Lazy<Route> z; if (cs.empty()) { busy = false; return nullptr; }
    auto r = z.get(cs, 6 * 3600, [cs](Route& o) {
        Json j; int st = 0; if (!getJson("https://api.adsbdb.com/v0/callsign/" + urlEncode(cs), j, &st)) return st == 404;
        auto& f = j["response"]["flightroute"]; auto port = [](const Json& p) { Airport a; a.name = W(p["name"].s); a.city = W(p["municipality"].s); a.iata = p["iata_code"].s; a.icao = p["icao_code"].s; a.lat = (float)p["latitude"].num(); a.lon = (float)p["longitude"].num(); return a; };
        o.airline = W(f["airline"]["name"].s); o.from = port(f["origin"]); o.to = port(f["destination"]); o.known = !o.from.icao.empty() && !o.to.icao.empty(); return true;
    });
    busy = r.busy; return r.v;
}
std::shared_ptr<const Photo> photo(const std::string& hex, bool& busy) {
    static Lazy<Photo> z;
    auto r = z.get(hex, 12 * 3600, [hex](Photo& o) { Json j; if (!getJson("https://airport-data.com/api/ac_thumb.json?n=1&m=" + urlEncode(hex), j)) return false; auto& p = j["data"][0]; o.image = p["image"].s; o.link = p["link"].s; o.by = W(p["photographer"].s); return true; });
    busy = r.busy; return r.v;
}
static std::vector<std::string> csvLine(const std::string& l) {
    std::vector<std::string> f(1); bool q = false;
    for (char c : l) { if (c == '"') q = !q; else if (c == ',' && !q) f.emplace_back(); else if (c != '\r') f.back() += c; }
    return f;
}
static bool loadAirports(std::wstring& note) {
    std::string b, l; if (!cachedGet("https://davidmegginson.github.io/ourairports-data/airports.csv", "airports.csv", 30 * 86400, b)) { note = L"取得失敗"; return false; }
    std::istringstream in(b); std::vector<Airport> v; std::getline(in, l); auto h = csvLine(l); std::map<std::string, size_t> c; for (size_t i = 0; i < h.size(); i++) c[h[i]] = i;
    while (std::getline(in, l)) { if (l.find("e_airport") == std::string::npos && l.find("m_airport") == std::string::npos) continue; auto f = csvLine(l); if (f.size() < h.size()) continue; auto& ty = f[c["type"]]; bool big = ty == "large_airport"; if (!big && !(ty == "medium_airport" && f[c["scheduled_service"]] == "yes")) continue;
        v.push_back({ W(f[c["name"]]), W(f[c["municipality"]]), f[c["iata_code"]], f[c["ident"]], (float)atof(f[c["latitude_deg"]].c_str()), (float)atof(f[c["longitude_deg"]].c_str()), big }); }
    note = rawFmt(L"%d 空港", (int)v.size()); bool ok = !v.empty(); airports.set(std::move(v)); return ok;
}

// ---------------------------------------------------------------- 人工衛星
static int satKind(const std::string& n, const Sgp4& o) {
    auto has = [&](const char* k) { return n.find(k) != std::string::npos; };
    if (has("ISS (") || has("TIANHE") || has("WENTIAN") || has("MENGTIAN") || has("CREW DRAGON") || has("SOYUZ-MS") || has("SHENZHOU")) return 1;
    if (has("STARLINK")) return 2;
    if (has("NAVSTAR") || has("GPS ") || has("GALILEO") || has("GSAT0") || has("COSMOS 2") && o.periodMin() > 670 && o.periodMin() < 680 || has("BEIDOU") || has("QZS")) return 3;
    if (has("NOAA") || has("GOES") || has("METEO") || has("HIMAWARI") || has("SENTINEL") || has("LANDSAT") || has("TERRA") || has("AQUA") || has("SUOMI") || has("GCOM") || has("ALOS") || has("FENGYUN") || has("METOP")) return 4;
    if (o.periodMin() > 1400 && o.periodMin() < 1470) return 5;
    if (has("ONEWEB") || has("IRIDIUM") || has("KUIPER") || has("GLOBALSTAR") || has("ORBCOMM") || has("QIANFAN")) return 6;
    return 7;
}
std::vector<Sat> parseSatCsv(const std::string& csv) {
    std::vector<Sat> v; std::istringstream in(csv); std::string line; std::map<std::string, int> col;
    auto split = [](const std::string& l) {
        std::vector<std::string> f(1); bool q = false;
        for (char c : l) { if (c == '"') q = !q; else if (c == ',' && !q) f.emplace_back(); else if (c != '\r') f.back() += c; }
        return f;
    };
    if (!std::getline(in, line)) return v;
    auto h = split(line); for (size_t i = 0; i < h.size(); i++) col[h[i]] = (int)i;
    for (const char* k : { "OBJECT_NAME", "OBJECT_ID", "EPOCH", "MEAN_MOTION", "ECCENTRICITY", "INCLINATION", "RA_OF_ASC_NODE", "ARG_OF_PERICENTER", "MEAN_ANOMALY", "NORAD_CAT_ID", "BSTAR" }) if (!col.count(k)) return v;
    while (std::getline(in, line)) {
        auto f = split(line); if (f.size() < h.size()) continue;
        auto d = [&](const char* k) { return atof(f[col[k]].c_str()); };
        Sat s; std::string n = f[col["OBJECT_NAME"]];
        if (!s.orbit.init(parseTime(f[col["EPOCH"]]), d("MEAN_MOTION"), d("ECCENTRICITY"), d("INCLINATION"), d("RA_OF_ASC_NODE"), d("ARG_OF_PERICENTER"), d("MEAN_ANOMALY"), d("BSTAR"))) continue;
        s.name = W(n); s.intl = W(f[col["OBJECT_ID"]]); s.id = atoi(f[col["NORAD_CAT_ID"]].c_str()); s.kind = satKind(n, s.orbit);
        v.push_back(std::move(s));
    }
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.kind < b.kind; });
    return v;
}
static Snap<std::shared_ptr<const std::vector<Sat>>> gSatList;
static bool loadSats(std::wstring& note) {
    std::string b;
    // CelesTrakは2時間以内の再取得を禁じているため6時間キャッシュする
    if (!cachedGet("https://celestrak.org/NORAD/elements/gp.php?GROUP=active&FORMAT=csv", "active.csv", 6 * 3600, b)) { note = L"取得失敗"; return false; }
    auto v = std::make_shared<const std::vector<Sat>>(parseSatCsv(b));
    if (v->empty()) { note = L"軌道データが不正"; return false; }
    note = rawFmt(L"%d 機 (軌道要素)", (int)v->size());
    gSatList.set(v);
    return true;
}
static void satThread() {
    for (;; Sleep(1000)) {
        auto list = *gSatList.get();
        if (!list) continue;
        SatFrame f; f.t = nowSec(); f.sats = list; f.s.resize(list->size());
        for (size_t i = 0; i < list->size(); i++) {
            Vec3d r, v, re, ve; auto& o = f.s[i];
            o.ok = (*list)[i].orbit.at(f.t, r, v);
            if (!o.ok) continue;
            temeToEcef(f.t, r, v, re, ve);
            constexpr double k = 1 / 6378.137;
            o.p[0] = (float)(re.x * k); o.p[1] = (float)(re.z * k); o.p[2] = (float)(-re.y * k);
            o.v[0] = (float)(ve.x * k); o.v[1] = (float)(ve.z * k); o.v[2] = (float)(-ve.y * k);
        }
        sats.set(std::move(f));
    }
}

// ---------------------------------------------------------------- 公開カメラ(運営機関が一般公開しているものだけ)
// 期限付きの配信URLは再生の直前に取り直す
std::string resolveStream(const std::string& s) {
    if (s.rfind("cars:", 0) != 0) return s; size_t a = s.find(':', 5), b = s.find(':', a + 1); if (b == std::string::npos) return {}; Json j;
    return getJson("https://" + s.substr(5, a - 5) + ".carsprogram.org/cameras_v1/api/cameras/" + s.substr(a + 1, b - a - 1), j) ? j["views"][(size_t)atoi(s.c_str() + b + 1)]["url"].s : std::string();
}
// 配信サーバーごとに数台を試し、応答がないサーバーの映像は載せない(静止画があれば静止画として残す)
static void dropDeadStreams(std::vector<Cam>& v) {
    std::map<std::string, std::vector<std::string>> by; auto host = [](const std::string& u) { size_t a = u.find("://"); return a == std::string::npos ? u : u.substr(0, u.find('/', a + 3)); };
    std::map<std::string, std::string> real; for (auto& c : v) if (!c.stream.empty()) by[host(c.stream)].push_back(c.stream);
    std::vector<std::future<std::pair<std::string, bool>>> f; for (auto& h : by) f.push_back(std::async(std::launch::async, [h] { bool ok = false; for (int i = 0; i < 3 && !ok; i++) { std::string u = resolveStream(h.second[h.second.size() * (i * 2 + 1) / 6]); if (!u.empty()) { HttpResult r = httpGet(u, "", 6000); ok = r.ok() && r.body.find("#EXTM3U") != std::string::npos; } } return std::pair(h.first, ok); }));
    std::map<std::string, bool> up; for (auto& x : f) up.insert(x.get()); for (auto& c : v) if (!c.stream.empty() && !up[host(c.stream)]) c.stream.clear();
}
static std::vector<Cam> carsProgram(const char* st, const wchar_t* source) {
    std::vector<Cam> v; Json j; if (!cachedJson(std::string("https://") + st + ".carsprogram.org/cameras_v1/api/cameras", std::string("cam_") + st + ".json", 6 * 3600, j)) return v;
    for (auto& p : j.a) { if (!p["public"].truthy()) continue; int n = 0, still = 0; for (size_t i = 0; i < p["views"].a.size(); i++) { auto& w = p["views"].a[i]; bool vid = w["type"].s == "WMP" && w["url"].s.find(".m3u8") != std::string::npos; if (!vid && (w["type"].s != "STILL_IMAGE" || still++)) continue;
        Cam c; std::string id = std::to_string((long long)p["id"].num()); c.id = std::string(st) + ":" + id + ":" + std::to_string(i); c.name = W(p["name"].s); if (n++ && w["name"].s != p["name"].s) c.name += L" / " + W(w["name"].s); c.source = source; c.lat = (float)p["location"]["latitude"].num(); c.lon = (float)p["location"]["longitude"].num();
        c.image = vid ? w["videoPreviewUrl"].s : w["url"].s; if (vid) c.stream = w["url"].s.find("token=") != std::string::npos ? "cars:" + c.id : w["url"].s; v.push_back(c); } }
    dropDeadStreams(v); return v;
}
static bool loadCams(std::wstring& note) {
    std::vector<std::future<std::vector<Cam>>> f;
    auto run = [&](auto fn) { f.push_back(std::async(std::launch::async, [fn] { try { return fn(); } catch (...) { return std::vector<Cam>(); } })); };
    run([] { std::vector<Cam> v; Json j;
        if (cachedJson("https://api.tfl.gov.uk/Place/Type/JamCam", "cam_tfl.json", 86400, j)) for (auto& p : j.a) {
            Cam c; c.name = W(p["commonName"].s); c.source = L"ロンドン TfL"; c.id = p["id"].s; c.lat = (float)p["lat"].num(); c.lon = (float)p["lon"].num();
            for (auto& a : p["additionalProperties"].a) { if (a["key"].s == "imageUrl") c.image = a["value"].s; if (a["key"].s == "videoUrl") c.stream = a["value"].s; }
            v.push_back(c);
        } return v; });
    for (int d = 1; d <= 12; d++) run([d] { std::vector<Cam> v; Json j; char u[128];
        sprintf_s(u, "https://cwwp2.dot.ca.gov/data/d%d/cctv/cctvStatusD%02d.json", d, d);
        if (cachedJson(u, "cam_ca" + std::to_string(d) + ".json", 86400, j)) for (auto& x : j["data"].a) {
            auto& k = x["cctv"]; if (k["inService"].s != "true") continue;
            Cam c; c.name = W(k["location"]["locationName"].s); c.source = L"カリフォルニア Caltrans"; c.lat = (float)k["location"]["latitude"].num(); c.lon = (float)k["location"]["longitude"].num();
            c.image = k["imageData"]["static"]["currentImageURL"].s; c.stream = k["imageData"]["streamingVideoURL"].s; c.id = c.image; v.push_back(c);
        } return v; });
    run([] { std::vector<Cam> v; std::string b;
        if (cachedGet("https://static.data.gov.hk/td/traffic-snapshot-images/code/Traffic_Camera_Locations_En.xml", "cam_hk.xml", 86400, b)) xmlEach(b, "image", [&](const std::string& s) {
            Cam c; c.id = xmlTag(s, "key"); c.name = W(xmlTag(s, "description")); c.source = L"香港 運輸署"; c.lat = (float)atof(xmlTag(s, "latitude").c_str()); c.lon = (float)atof(xmlTag(s, "longitude").c_str()); c.image = xmlTag(s, "url"); v.push_back(c); });
        return v; });
    run([] { std::vector<Cam> v; Json j;
        if (getJson("https://api.data.gov.sg/v1/transport/traffic-images", j)) for (auto& p : j["items"][(size_t)0]["cameras"].a) {
            Cam c; c.id = p["camera_id"].s; c.name = L"Camera " + W(c.id); c.source = L"シンガポール LTA"; c.lat = (float)p["location"]["latitude"].num(); c.lon = (float)p["location"]["longitude"].num(); c.image = p["image"].s; v.push_back(c);
        } return v; });
    run([] { std::vector<Cam> v; Json j;
        if (cachedJson("https://tie.digitraffic.fi/api/weathercam/v1/stations", "cam_fi.json", 86400, j)) for (auto& p : j["features"].a) {
            auto& q = p["properties"]; if (q["collectionStatus"].s != "GATHERING") continue;
            Cam c; c.id = q["id"].s; c.name = W(q["name"].s); c.source = L"フィンランド Fintraffic"; c.lon = (float)p["geometry"]["coordinates"][(size_t)0].num(); c.lat = (float)p["geometry"]["coordinates"][(size_t)1].num();
            for (auto& r : q["presets"].a) if (r["inCollection"].truthy()) { c.image = "https://weathercam.digitraffic.fi/" + r["id"].s + ".jpg"; break; }
            v.push_back(c);
        } return v; });
    run([] { std::vector<Cam> v; std::string b;
        if (cachedGet("https://trafficnz.info/service/traffic/rest/4/cameras/all", "cam_nz.xml", 86400, b)) xmlEach(b, "camera", [&](const std::string& s) {
            if (xmlTag(s, "offline") == "true") return;
            Cam c; c.image = "https://trafficnz.info" + xmlTag(s, "imageUrl"); c.id = c.image; c.source = L"ニュージーランド NZTA"; c.lat = (float)atof(xmlTag(s, "latitude").c_str()); c.lon = (float)atof(xmlTag(s, "longitude").c_str());
            c.name = W(xmlTag(s, "description")); v.push_back(c); });
        return v; });
    struct St { const char* k; const wchar_t* n; }; for (St s : { St{ "mntg", L"ミネソタ MnDOT" }, St{ "iatg", L"アイオワ Iowa DOT" }, St{ "kstg", L"カンザス KDOT" }, St{ "cotg", L"コロラド CDOT" }, St{ "intg", L"インディアナ INDOT" }, St{ "netg", L"ネブラスカ NDOT" } }) run([s] { return carsProgram(s.k, s.n); });
    run([] { std::vector<Cam> v; Json j;
        if (cachedJson("https://tmc.deldot.gov/json/videocamera.json", "cam_de.json", 86400, j)) for (auto& p : j["videoCameras"].a) {
            if (!p["enabled"].truthy() || p["status"].s != "Active") continue;
            Cam c; c.id = "de:" + p["id"].s; c.name = W(p["title"].s); c.source = L"デラウェア DelDOT"; c.lat = (float)p["lat"].num(); c.lon = (float)p["lon"].num(); c.stream = p["urls"]["m3u8s"].s; v.push_back(c);
        } dropDeadStreams(v); return v; });
    run([] { std::vector<Cam> v; std::string b;       // 映像はMJPEG
        if (cachedGet("https://cctv-maintain.thb.gov.tw/opendataCCTVs.xml", "cam_tw.xml", 86400, b)) xmlEach(b, "CCTV", [&](const std::string& s) {
            Cam c; c.id = xmlTag(s, "CCTVID"); c.name = W(xmlTag(s, "SurveillanceDescription")); c.source = L"台湾 公路局"; c.lat = (float)atof(xmlTag(s, "PositionLat").c_str()); c.lon = (float)atof(xmlTag(s, "PositionLon").c_str()); c.image = xmlTag(s, "VideoImageURL"); std::string u = xmlTag(s, "VideoStreamURL"); if (u.rfind("http", 0) != 0) return; c.stream = "mjpeg+" + u; if (c.name.empty()) c.name = W(xmlTag(s, "RoadName") + " " + xmlTag(s, "LocationMile")); v.push_back(c); });
        return v; });
    run([] { std::vector<Cam> v; std::string b;
        if (cachedGet("https://nap.dgt.es/datex2/v3/dgt/DevicePublication/camaras_datex2_v36.xml", "cam_es.xml", 86400, b)) xmlEach(b, "ns2:device", [&](const std::string& s) {
            Cam c; c.image = xmlTag(s, "fse:deviceUrl"); c.id = c.image; c.source = L"スペイン DGT"; c.lat = (float)atof(xmlTag(s, "loc:latitude").c_str()); c.lon = (float)atof(xmlTag(s, "loc:longitude").c_str()); c.name = W(xmlTag(s, "loc:roadName") + " km " + xmlTag(s, "lse:kilometerPoint") + " " + xmlTag(s, "lse:province")); v.push_back(c); });
        return v; });
    run([] { std::vector<Cam> v; Json j;
        if (cachedJson("https://gagnaveita.vegagerdin.is/api/vefmyndavelar2014_1", "cam_is.json", 86400, j)) for (auto& p : j.a) { Cam c; c.image = p["Slod"].s; c.id = c.image; c.name = W(p["Skyring"].s.empty() ? p["Myndavel"].s : p["Skyring"].s); c.source = L"アイスランド Vegagerðin"; c.lat = (float)p["Breidd"].num(); c.lon = (float)p["Lengd"].num(); v.push_back(c); }
        return v; });
    run([] { std::vector<Cam> v; Json j;
        if (cachedJson("https://tripcheck.com/Scripts/map/data/cctvinventory.js", "cam_or.json", 86400, j)) for (auto& p : j["features"].a) { auto& q = p["attributes"]; std::string n = q["filename"].s, e; for (char ch : n) if (ch == ' ') e += "%20"; else e += ch; Cam c; c.image = "https://tripcheck.com/RoadCams/cams/" + e; c.id = c.image; c.name = W(q["title"].s); c.source = L"オレゴン ODOT"; c.lat = (float)q["latitude"].num(); c.lon = (float)q["longitude"].num(); if (!n.empty()) v.push_back(c); }
        return v; });
    run([] { std::vector<Cam> v; Json j;
        if (cachedJson("https://services2.arcgis.com/CcI36Pduqd0OR4W9/arcgis/rest/services/trafficCamerasCur_Prd/FeatureServer/0/query?where=1%3D1&outFields=*&f=json", "cam_ky.json", 86400, j)) for (auto& p : j["features"].a) { auto& q = p["attributes"]; Cam c; c.image = q["snapshot"].s; c.id = c.image; c.name = W(q["description"].s); c.source = L"ケンタッキー KYTC"; c.lat = (float)q["latitude"].num(); c.lon = (float)q["longitude"].num(); v.push_back(c); }
        return v; });
    // 遅い提供元を待たず、届いた分から表示する
    std::vector<Cam> got; std::vector<char> done(f.size()); int video = 0; size_t left = f.size(), shown = 0; bool first = cams.get()->empty();
    auto publish = [&] {      // ライブ映像、短い録画、静止画の順。同じ種類の中では各地のカメラを交互に並べる
        std::map<std::pair<int, std::wstring>, int> cnt; std::vector<std::pair<std::pair<int, int>, size_t>> ord; for (size_t i = 0; i < got.size(); i++) { int k = got[i].stream.empty() ? 2 : got[i].clip() ? 1 : 0; ord.push_back({ { k, cnt[{ k, got[i].source }]++ }, i }); }
        std::stable_sort(ord.begin(), ord.end(), [](auto& a, auto& b) { return a.first < b.first; }); std::vector<Cam> o; o.reserve(got.size()); for (auto& x : ord) o.push_back(got[x.second]); cams.set(std::move(o)); shown = got.size(); };
    for (double t = nowSec(); left; Sleep(100)) {
        for (size_t i = 0; i < f.size(); i++) if (!done[i] && f[i].wait_for(std::chrono::seconds(0)) == std::future_status::ready) { done[i] = 1; left--; for (auto& c : f[i].get()) if ((c.lat || c.lon) && (c.image.rfind("http", 0) == 0 || !c.stream.empty())) { video += !c.stream.empty(); got.push_back(std::move(c)); } }
        if (first && left && got.size() > shown && nowSec() - t > 2.5) { t = nowSec(); publish(); } }
    note = rawFmt(L"%d 台 / うち映像 %d", (int)got.size(), video);
    if (got.empty()) return false;
    publish(); return true;
}

// ---------------------------------------------------------------- 地震・天気
static bool loadQuakes(std::wstring& note) {
    Json j; int st; bool old;
    if (!keptJson("https://earthquake.usgs.gov/earthquakes/feed/v1.0/summary/2.5_day.geojson", "quakes.json", j, old, &st)) { note = netNote(st); return false; }
    std::vector<Quake> v;
    for (auto& f : j["features"].a) { auto& p = f["properties"]; auto& c = f["geometry"]["coordinates"];
        v.push_back({ W(p["place"].s), (float)c[(size_t)1].num(), (float)c[(size_t)0].num(), (float)c[(size_t)2].num(), (float)p["mag"].num(), p["time"].num() / 1000, p["url"].s }); }
    note = rawFmt(L"24時間 %d 件", (int)v.size()); quakes.set(std::move(v)); if (old) note = kOld;
    return !old;
}
static bool loadWeather(std::wstring& note) {
    std::shared_ptr<const World> w;
    for (int i = 0; i < 240 && (w = world.get())->list.empty(); i++) Sleep(250);
    if (w->list.empty()) { note = L"国データ待ち"; return false; }
    std::map<std::string, Weather> m; const size_t step = 90; int st = 0; bool old = false;
    for (size_t b = 0; b < w->list.size(); b += step) {
        std::string la, lo; size_t e = std::min(w->list.size(), b + step); char t[32];
        for (size_t i = b; i < e; i++) { sprintf_s(t, "%s%.3f", i > b ? "," : "", w->list[i].lat); la += t; sprintf_s(t, "%s%.3f", i > b ? "," : "", w->list[i].lon); lo += t; }
        Json j; std::string raw;     // 25分以内の再起動では取り直さない
        std::wstring path = dataDir() + L"\\cache\\weather_" + std::to_wstring(b) + L".json";
        if (fileAge(path) < 1500 && readFile(path, raw) && Json::parse(raw, j)) {}
        else if (HttpResult h = httpGet("https://api.open-meteo.com/v1/forecast?latitude=" + la + "&longitude=" + lo + "&current=temperature_2m,relative_humidity_2m,wind_speed_10m,weather_code"); st = h.status, h.ok() && Json::parse(h.body, j)) writeFile(path, h.body);
        else if (raw.clear(), j = Json(), readFile(path, raw) && Json::parse(raw, j)) old = true;
        else continue;
        for (size_t i = b; i < e; i++) { auto& c = j[i - b]["current"]; if (c["temperature_2m"].isNull()) continue;
            m[w->list[i].iso2] = { (float)c["temperature_2m"].num(), (float)c["relative_humidity_2m"].num(), (float)c["wind_speed_10m"].num(), (int)c["weather_code"].num() }; }
    }
    if (m.empty()) { note = netNote(st); return false; }
    note = rawFmt(L"%d / %d 都市", (int)m.size(), (int)w->list.size()); bool all = m.size() * 10 > w->list.size() * 9; weather.set(std::move(m)); if (old) note = kOld;
    return all && !old;
}
std::shared_ptr<const Forecast> forecast(const Country& c, bool& busy) {
    static Lazy<Forecast> z; char u[400];
    sprintf_s(u, "https://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f&hourly=temperature_2m&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&forecast_days=7&timezone=auto", c.lat, c.lon);
    std::string url = u;
    auto r = z.get(c.iso2, 1800, [url](Forecast& f) {
        Json j; if (!getJson(url, j)) return false;
        for (auto& x : j["hourly"]["temperature_2m"].a) f.hourly.push_back((float)x.num());
        auto& d = j["daily"];
        for (size_t i = 0; i < d["time"].a.size(); i++) {
            f.day.push_back(W(d["time"][i].s.substr(5))); f.code.push_back((int)d["weather_code"][i].num()); f.tmax.push_back((float)d["temperature_2m_max"][i].num());
            f.tmin.push_back((float)d["temperature_2m_min"][i].num()); f.rain.push_back((float)d["precipitation_probability_max"][i].num());
        }
        f.now = std::fmod(nowSec() + j["utc_offset_seconds"].num(), 86400.0) / 3600;
        return !f.hourly.empty();
    });
    busy = r.busy; return r.v;
}

// ---------------------------------------------------------------- 仮想通貨
struct CoinDef { const char* sym; const wchar_t* name; };
static const CoinDef kCoins[] = { { "BTC", L"Bitcoin" }, { "ETH", L"Ethereum" }, { "BNB", L"BNB" }, { "SOL", L"Solana" }, { "XRP", L"XRP" }, { "DOGE", L"Dogecoin" }, { "ADA", L"Cardano" }, { "TRX", L"TRON" },
    { "AVAX", L"Avalanche" }, { "LINK", L"Chainlink" }, { "DOT", L"Polkadot" }, { "LTC", L"Litecoin" }, { "BCH", L"Bitcoin Cash" }, { "SUI", L"Sui" }, { "XLM", L"Stellar" }, { "HBAR", L"Hedera" }, { "SHIB", L"Shiba Inu" },
    { "UNI", L"Uniswap" }, { "NEAR", L"NEAR" }, { "APT", L"Aptos" }, { "ICP", L"Internet Computer" }, { "ETC", L"Ethereum Classic" }, { "ATOM", L"Cosmos" }, { "FIL", L"Filecoin" } };
static std::mutex gCoinM; static std::vector<Coin> gCoins;
static void updateCoin(const std::string& pair, double price, double pct, double hi, double lo, double vol) {
    if (pair.size() < 5 || price <= 0) return;
    std::string s = pair.substr(0, pair.size() - 4);
    std::lock_guard<std::mutex> l(gCoinM);
    for (auto& c : gCoins) if (c.sym == s) {
        if (c.price > 0 && price != c.price) c.dir = price > c.price ? 1 : -1;
        c.price = price; c.pct = pct; c.high = hi; c.low = lo; c.vol = vol; c.t = nowSec();
        return;
    }
}
static void publishCoins() { std::vector<Coin> v; { std::lock_guard<std::mutex> l(gCoinM); v = gCoins; } coins.set(std::move(v)); }
static bool loadCoins(std::wstring& note) {
    std::string list;
    for (auto& d : kCoins) list += std::string(list.empty() ? "" : ",") + "\"" + d.sym + "USDT\"";
    Json j; int st;
    if (!getJson("https://data-api.binance.vision/api/v3/ticker/24hr?symbols=" + urlEncode("[" + list + "]"), j, &st)) { note = netNote(st); return false; }
    for (auto& x : j.a) updateCoin(x["symbol"].s, x["lastPrice"].num(), x["priceChangePercent"].num(), x["highPrice"].num(), x["lowPrice"].num(), x["quoteVolume"].num());
    std::vector<std::future<void>> f; std::atomic<int> next{ 0 };
    for (int t = 0; t < 4; t++) f.push_back(std::async(std::launch::async, [&] {
        for (int i; (i = next++) < (int)std::size(kCoins);) {
            Json k; if (!getJson(std::string("https://data-api.binance.vision/api/v3/klines?interval=30m&limit=48&symbol=") + kCoins[i].sym + "USDT", k)) continue;
            std::vector<float> h; for (auto& c : k.a) h.push_back((float)c[4].num());
            std::lock_guard<std::mutex> l(gCoinM); gCoins[i].hist = std::move(h);
        } }));
    for (auto& x : f) x.get();
    Json fx; if (cachedJson("https://open.er-api.com/v6/latest/USD", "fx.json", 6 * 3600, fx)) usdJpy = fx["rates"]["JPY"].num();
    publishCoins();
    note = rawFmt(L"%d 銘柄", (int)std::size(kCoins));
    return true;
}
static void coinStream() {
    std::string s;
    for (auto& d : kCoins) { std::string x = d.sym; for (char& c : x) c = (char)tolower(c); s += (s.empty() ? "" : "/") + x + "usdt@ticker"; }
    report(L"仮想通貨 WebSocket", false, L"接続中…");
    for (;;) {
        double last = 0; int n = 0;
        webSocketRun("wss://data-stream.binance.vision/stream?streams=" + s, [&](const std::string& m) {
            Json j; if (!Json::parse(m, j)) return;
            auto& d = j["data"]; updateCoin(d["s"].s, d["c"].num(), d["P"].num(), d["h"].num(), d["l"].num(), d["q"].num()); n++;
            double t = nowSec();
            if (t - last > 0.25) { last = t; publishCoins(); report(L"仮想通貨 WebSocket", true, rawFmt(L"LIVE %d 更新", n)); }
        });
        report(L"仮想通貨 WebSocket", false, L"再接続中…");
        Sleep(5000);
    }
}
std::shared_ptr<const std::vector<Candle>> candles(const std::string& sym, const std::string& iv, bool& busy) {
    static Lazy<std::vector<Candle>> z;
    auto r = z.get(sym + iv, 10, [=](std::vector<Candle>& o) {
        Json j; if (!getJson("https://data-api.binance.vision/api/v3/klines?limit=72&interval=" + iv + "&symbol=" + sym + "USDT", j)) return false;
        for (auto& k : j.a) o.push_back({ k[(size_t)0].num() / 1000, (float)k[1].num(), (float)k[2].num(), (float)k[3].num(), (float)k[4].num(), (float)k[5].num() });
        return !o.empty();
    });
    busy = r.busy; return r.v;
}

// ---------------------------------------------------------------- テレビ・音楽
static std::string iptvIso(const std::string& c) { return c == "UK" ? "GB" : c; }
// "https://live.france24.com/x" -> "france24" (登録ドメインの主要部)
static std::string siteName(const std::string& u) {
    size_t a = u.find("://"); if (a == std::string::npos) return {};
    std::string h = u.substr(a + 3, u.find_first_of("/:?", a + 3) - a - 3); std::vector<std::string> p(1);
    for (char c : h) if (c == '.') p.emplace_back(); else p.back() += (char)tolower((unsigned char)c);
    int i = (int)p.size() - 2;
    if (i > 0 && (p[i] == "co" || p[i] == "com" || p[i] == "or" || p[i] == "org" || p[i] == "ne" || p[i] == "net" || p[i] == "gov" || p[i] == "go" || p[i] == "ac" || p[i] == "edu")) i--;
    return i >= 0 ? p[i] : std::string();
}
bool loadTv(std::wstring& note) {
    Json ch, st, bl; std::string b = "https://iptv-org.github.io/api/";
    auto f1 = std::async(std::launch::async, [&] { return cachedJson(b + "channels.json", "tv_channels.json", 86400, ch); });
    auto f2 = std::async(std::launch::async, [&] { return cachedJson(b + "streams.json", "tv_streams.json", 86400, st); });
    bool ok3 = cachedJson(b + "blocklist.json", "tv_blocklist.json", 86400, bl), ok1 = f1.get(), ok2 = f2.get();
    if (!ok1 || !ok2 || !ok3) { note = L"取得失敗"; return false; }
    std::set<std::string> blocked; for (auto& x : bl.a) blocked.insert(x["channel"].s);    // 権利者の申立て等で除外された局
    std::unordered_map<std::string, std::vector<const Json*>> url;
    for (auto& s : st.a) if (!s["channel"].s.empty() && s["user_agent"].isNull() && s["referrer"].isNull()) url[s["channel"].s].push_back(&s);   // 専用ヘッダが必要な配信は除外
    std::map<std::string, std::vector<Channel>> m; int n = 0, live = 0;
    for (auto& c : ch.a) {
        if (c["is_nsfw"].truthy() || !c["closed"].isNull() || blocked.count(c["id"].s)) continue;
        Channel k; k.name = W(c["name"].s); k.site = c["website"].s;
        for (auto& g : c["categories"].a) k.category += (k.category.empty() ? L"" : L",") + W(g.s);
        auto u = url.find(c["id"].s);
        if (u != url.end()) {   // 局の公式ドメイン > 24時間配信 > https の順に試す
            std::string site = siteName(k.site);
            auto official = [&](const Json* s) { return site.size() > 2 && siteName((*s)["url"].s) == site; };
            auto score = [&](const Json* s) { return (official(s) ? 4 : 0) + ((*s)["labels"].a.empty() ? 2 : 0) + ((*s)["url"].s.rfind("https", 0) == 0 ? 1 : 0); };
            std::stable_sort(u->second.begin(), u->second.end(), [&](auto* a, auto* b) { return score(a) > score(b); });
            for (auto* s : u->second) if (k.urls.size() < 5) k.urls.push_back((*s)["url"].s);
            k.quality = W((*u->second[0])["quality"].s); k.official = official(u->second[0]); live++;
        }
        m[iptvIso(c["country"].s)].push_back(std::move(k)); n++;
    }    for (auto& p : m) std::stable_sort(p.second.begin(), p.second.end(), [](auto& a, auto& b) { return (a.urls.empty() ? 2 : a.official ? 0 : 1) < (b.urls.empty() ? 2 : b.official ? 0 : 1); });
    note = rawFmt(L"%d 局 / 配信 %d / %d か国", n, live, (int)m.size());
    tv.set(std::move(m));
    return true;
}
std::shared_ptr<const std::vector<TvShow>> tvSchedule(const std::string& iso, bool& busy) {
    static Lazy<std::vector<TvShow>> z;
    auto r = z.get(iso, 3600, [iso](std::vector<TvShow>& o) {
        Json j; if (!getJson("https://api.tvmaze.com/schedule?country=" + iso, j)) return false;
        for (auto& e : j.a) { auto& s = e["show"]; auto& n = s["network"].isNull() ? s["webChannel"] : s["network"]; o.push_back({ W(e["airtime"].s), W(n["name"].s), W(s["name"].s), W(e["name"].s) }); }
        std::stable_sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.time < b.time; });
        return true;
    });
    busy = r.busy; return r.v;
}
static std::string lowerA(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }
std::shared_ptr<const std::vector<Song>> songs(const std::string& iso, bool& busy) {
    static Lazy<std::vector<Song>> z;
    auto r = z.get(iso, 3600, [iso](std::vector<Song>& o) {
        Json j; int st = 0;
        if (!getJson("https://rss.applemarketingtools.com/api/v2/" + lowerA(iso) + "/music/most-played/50/songs.json", j, &st)) return st == 404 || st == 400;     // 未提供の国は空
        for (auto& s : j["feed"]["results"].a) o.push_back({ W(s["name"].s), W(s["artistName"].s), W(s["genres"][(size_t)0]["name"].s), s["artworkUrl100"].s, s["url"].s, s["id"].s });
        return true;
    });
    busy = r.busy; return r.v;
}
std::string songPreview(const std::string& iso, const std::string& id) {
    Json j; return getJson("https://itunes.apple.com/lookup?country=" + lowerA(iso) + "&id=" + urlEncode(id), j) ? j["results"][(size_t)0]["previewUrl"].s : std::string();
}
std::shared_ptr<const std::vector<Radio>> radios(const std::string& iso, bool& busy) {
    static Lazy<std::vector<Radio>> z;
    auto r = z.get(iso, 3600, [iso](std::vector<Radio>& o) {
        Json j; bool ok = false;
        for (const char* h : { "de1", "de2", "fi1", "at1" })
            if ((ok = getJson(std::string("https://") + h + ".api.radio-browser.info/json/stations/bycountrycodeexact/" + iso + "?limit=150&order=clickcount&reverse=true&hidebroken=true", j))) break;
        for (auto& s : j.a) o.push_back({ W(trim(s["name"].s)), W(s["tags"].s), W(s["codec"].s) + fmt(L" %dk", (int)s["bitrate"].num()), s["url_resolved"].s.empty() ? s["url"].s : s["url_resolved"].s });
        return ok;
    });
    busy = r.busy; return r.v;
}

// ---------------------------------------------------------------- AIモデルの順位
std::wstring aiBase(const std::wstring& n) { std::wstring o; for (wchar_t c : lower(n.substr(0, n.find(L" (")))) if (iswalnum(c) || c == L'.') o += c; return o; }
std::vector<AiModel> parseEci(const std::string& csv) {
    std::istringstream in(csv); std::string l; std::vector<AiModel> v; if (!std::getline(in, l)) return v; auto h = csvLine(l); std::map<std::string, size_t> c; for (size_t i = 0; i < h.size(); i++) c[h[i]] = i;
    for (const char* k : { "Display name", "eci", "eci_ci_low", "eci_ci_high", "date", "Organization", "Country (of organization)", "Model accessibility" }) if (!c.count(k)) return v;
    while (std::getline(in, l)) { auto f = csvLine(l); if (f.size() < h.size() || f[c["eci"]].empty()) continue; AiModel m; m.name = W(f[c["Display name"]]); m.score = (float)atof(f[c["eci"]].c_str()); m.lo = (float)atof(f[c["eci_ci_low"]].c_str()); m.hi = (float)atof(f[c["eci_ci_high"]].c_str());
        m.date = f[c["date"]]; m.org = W(f[c["Organization"]]); m.country = W(f[c["Country (of organization)"]]); m.access = W(f[c["Model accessibility"]]); v.push_back(m); }
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.score > b.score; }); return v;
}
static bool arenaRows(const std::string& cat, std::vector<ArenaRow>& o) {
    Json j; if (!cachedJson("https://datasets-server.huggingface.co/filter?dataset=lmarena-ai/leaderboard-dataset&config=" + cat + "&split=latest&where=%22category%22%3D%27overall%27&offset=0&length=100", "arena_" + cat + ".json", 3 * 3600, j)) return false;
    for (auto& e : j["rows"].a) { auto& r = e["row"]; o.push_back({ W(r["model_name"].s), W(r["organization"].s), r["license"].s != "Proprietary", (float)r["rating"].num(), (float)r["rating_lower"].num(), (float)r["rating_upper"].num(), (int)r["rank"].num(), (int)r["vote_count"].num(), r["leaderboard_publish_date"].s }); }
    std::stable_sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.rank < b.rank; }); return !o.empty();
}
std::shared_ptr<const std::vector<ArenaRow>> arena(const std::string& cat, bool& busy) { static Lazy<std::vector<ArenaRow>> z; auto r = z.get(cat, 3 * 3600, [cat](std::vector<ArenaRow>& o) { return arenaRows(cat, o); }); busy = r.busy; return r.v; }
static bool loadAi(std::wstring& note) {
    std::string b; if (!cachedGet("https://epoch.ai/data/eci_scores.csv", "ai_eci.csv", 3 * 3600, b)) { note = L"取得失敗"; return false; } auto v = parseEci(b); if (v.empty()) { note = L"データなし"; return false; }
    Json j; if (cachedJson("https://openrouter.ai/api/v1/models", "ai_openrouter.json", 6 * 3600, j)) { std::map<std::wstring, const Json*> m;
        for (auto& e : j["data"].a) { auto& id = e["id"].s; if (id.find(':') != std::string::npos || id[0] == '~') continue; std::string n = e["name"].s; size_t p = n.find(": "); m.emplace(aiBase(W(p == std::string::npos ? n : n.substr(p + 2))), &e); }
        for (auto& x : v) { auto i = m.find(aiBase(x.name)); if (i == m.end()) continue; auto& e = *i->second; x.in = atof(e["pricing"]["prompt"].s.c_str()) * 1e6; x.out = atof(e["pricing"]["completion"].s.c_str()) * 1e6; x.ctx = (int)e["context_length"].num(); } }
    std::vector<ArenaRow> a; if (arenaRows("text", a)) for (auto& x : v) { auto k = aiBase(x.name); for (auto& r : a) if (aiBase(r.name) == k) { x.arena = r.rating; x.rank = r.rank; break; } }
    note = rawFmt(L"%d モデル", (int)v.size()); aiModels.set(std::move(v)); return true;
}

// ---------------------------------------------------------------- 音楽の横断検索
std::string archiveAudio(const std::string& id) {
    Json j; if (!getJson("https://archive.org/metadata/" + urlEncode(id) + "/files", j)) return {};
    for (const char* ext : { ".mp3", ".m4a" }) for (auto& f : j["result"].a) { auto& n = f["name"].s; if (n.size() > 4 && lowerA(n).rfind(ext) == n.size() - 4) { std::string p; for (size_t i = 0, k; i <= n.size(); i = k + 1) { k = std::min(n.find('/', i), n.size()); p += "/" + urlEncode(n.substr(i, k - i)); } return "https://archive.org/download/" + urlEncode(id) + p; } }
    return {};
}
std::shared_ptr<const std::vector<Track>> searchMusic(const std::string& q, const std::string& iso, bool& busy) {
    static Lazy<std::vector<Track>> z; auto r = z.get(iso + "|" + q, 1800, [q, iso](std::vector<Track>& o) {
        std::string e = urlEncode(q); using V = std::vector<Track>; auto L = std::launch::async;
        auto a = std::async(L, [&] { V v; Json j; for (std::string c : { iso, std::string("US") }) if (getJson("https://itunes.apple.com/search?media=music&entity=song&limit=60&country=" + c + "&term=" + e, j) && !j["results"].a.empty()) break;
            for (auto& s : j["results"].a) if (!s["previewUrl"].s.empty()) v.push_back({ TrackKind::Preview, W(s["trackName"].s), W(s["artistName"].s), W(s["collectionName"].s), s["artworkUrl100"].s, s["previewUrl"].s, {}, s["trackViewUrl"].s, (int)(s["trackTimeMillis"].num() / 1000) }); return v; });
        auto b = std::async(L, [&] { V v; Json j; getJson("https://api.audius.co/v1/tracks/search?app_name=WorldMonitor&limit=40&query=" + e, j);
            for (auto& s : j["data"].a) if (s["access"]["stream"].isNull() || s["access"]["stream"].truthy()) v.push_back({ TrackKind::Full, W(s["title"].s), W(s["user"]["name"].s), W(s["genre"].s), s["artwork"]["150x150"].s, "https://api.audius.co/v1/tracks/" + s["id"].s + "/stream?app_name=WorldMonitor", s["id"].s, "https://audius.co" + s["permalink"].s, (int)s["duration"].num() }); return v; });
        auto c = std::async(L, [&] { V v; Json j; getJson("https://archive.org/advancedsearch.php?q=%28title%3A%28" + e + "%29+OR+creator%3A%28" + e + "%29%29+AND+mediatype%3Aaudio+AND+collection%3A%28netlabels+OR+etree+OR+musopen%29&fl%5B%5D=identifier&fl%5B%5D=title&fl%5B%5D=creator&sort%5B%5D=downloads+desc&rows=30&output=json", j);
            for (auto& s : j["response"]["docs"].a) v.push_back({ TrackKind::Archive, W(s["title"].s), W(s["creator"].s.empty() ? s["creator"][(size_t)0].s : s["creator"].s), L"Internet Archive", "https://archive.org/services/img/" + s["identifier"].s, {}, s["identifier"].s, "https://archive.org/details/" + s["identifier"].s, 0 }); return v; });
        auto d = std::async(L, [&] { V v; Json j; for (const char* h : { "de1", "de2", "fi1" }) if (getJson(std::string("https://") + h + ".api.radio-browser.info/json/stations/search?limit=30&order=clickcount&reverse=true&hidebroken=true&name=" + e, j)) break;
            for (auto& s : j.a) v.push_back({ TrackKind::Radio, W(trim(s["name"].s)), W(s["country"].s), W(s["tags"].s), s["favicon"].s, s["url_resolved"].s.empty() ? s["url"].s : s["url_resolved"].s, {}, s["homepage"].s, 0 }); return v; });
        auto g = std::async(L, [&] { return searchMixter(q); });
        V songs = a.get(); size_t lead = std::min<size_t>(songs.size(), 6); o.assign(songs.begin(), songs.begin() + lead);      // 市販の曲の上位、全曲聴ける曲、残りの順
        for (auto* x : { &b, &g, &c }) { auto v = x->get(); o.insert(o.end(), v.begin(), v.end()); } o.insert(o.end(), songs.begin() + lead, songs.end()); auto v = d.get(); o.insert(o.end(), v.begin(), v.end()); return !o.empty(); });
    busy = r.busy; return r.v;
}

// ---------------------------------------------------------------- 大気質
static bool loadAir(std::wstring& note) {
    std::shared_ptr<const World> w; for (int i = 0; i < 240 && (w = world.get())->list.empty(); i++) Sleep(250); if (w->list.empty()) { note = L"国データ待ち"; return false; }
    std::map<std::string, Air> m; const size_t step = 90;
    for (size_t b = 0; b < w->list.size(); b += step) { std::string la, lo; size_t e = std::min(w->list.size(), b + step); char t[32]; for (size_t i = b; i < e; i++) { sprintf_s(t, "%s%.3f", i > b ? "," : "", w->list[i].lat); la += t; sprintf_s(t, "%s%.3f", i > b ? "," : "", w->list[i].lon); lo += t; }
        Json j; if (!cachedJson("https://air-quality-api.open-meteo.com/v1/air-quality?current=us_aqi,pm2_5,uv_index&latitude=" + la + "&longitude=" + lo, "air_" + std::to_string(b) + ".json", 1500, j)) continue;
        for (size_t i = b; i < e; i++) { auto& c = j[i - b]["current"]; if (!c["us_aqi"].isNull()) m[w->list[i].iso2] = { (int)c["us_aqi"].num(), (float)c["pm2_5"].num(), (float)c["uv_index"].num() }; } }
    note = rawFmt(L"%d / %d 都市", (int)m.size(), (int)w->list.size()); bool ok = m.size() >= w->list.size() * 9 / 10; if (m.size() >= air.get()->size()) air.set(std::move(m)); return ok;       // 一部だけなら早めに取り直す
}

// ---------------------------------------------------------------- 船舶(フィンランド交通インフラ庁のAIS: バルト海周辺)
static bool loadShips(std::wstring& note) {
    static std::unordered_map<int, Ship> all; static double meta = 0, last = 0; double now = nowSec(); Json j;
    if (!shipsWanted) { note = L"待機 (船舶表示で起動)"; return true; }
    if (now - meta > 1800) { if (!getJson("https://meri.digitraffic.fi/api/ais/v1/vessels", j)) { note = L"取得失敗"; return false; } meta = now;
        for (auto& x : j.a) { auto& s = all[(int)x["mmsi"].num()]; s.mmsi = (int)x["mmsi"].num(); s.name = W(trim(x["name"].s)); s.dest = W(trim(x["destination"].s)); s.type = (int)x["shipType"].num(); } j = Json(); }
    std::string u = "https://meri.digitraffic.fi/api/ais/v1/locations"; if (last > 0) u += "?from=" + std::to_string((long long)((last - 20) * 1000));     // 2回目以降は差分だけ
    if (!getJson(u, j)) { note = L"取得失敗"; return false; } last = now;
    for (auto& f : j["features"].a) { auto& p = f["properties"]; auto& s = all[(int)f["mmsi"].num()]; s.mmsi = (int)f["mmsi"].num(); s.lon = (float)f["geometry"]["coordinates"][0].num(); s.lat = (float)f["geometry"]["coordinates"][1].num();
        s.sog = p["sog"].num() >= 102 ? 0 : (float)p["sog"].num(); s.cog = p["cog"].num() >= 360 ? 0 : (float)p["cog"].num(); s.t = p["timestampExternal"].num() / 1000; }
    std::vector<Ship> v; for (auto& s : all) if (s.second.t > now - 1800 && (s.second.lat || s.second.lon)) v.push_back(s.second);
    for (auto& s : *shipsNorth.get()) if (auto i = all.find(s.mmsi); i == all.end() || i->second.t <= now - 1800) v.push_back(s);
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.name.empty() != b.name.empty() ? b.name.empty() : a.name != b.name ? a.name < b.name : a.mmsi < b.mmsi; });
    note = rawFmt(L"%d 隻 (バルト海周辺)", (int)v.size()); ships.set(std::move(v)); return true;
}

// ---------------------------------------------------------------- 災害
static double jst(const std::string& s) { int y, m, d, H, M, S = 0; if (sscanf_s(s.c_str(), "%d/%d/%d %d:%d:%d", &y, &m, &d, &H, &M, &S) < 5) return 0; char b[40]; sprintf_s(b, "%04d-%02d-%02dT%02d:%02d:%02d+09:00", y, m, d, H, M, S); return parseTime(b); }
static const wchar_t* scaleName(int s) { switch (s) { case 10: return L"1"; case 20: return L"2"; case 30: return L"3"; case 40: return L"4"; case 45: return L"5弱"; case 50: return L"5強"; case 55: return L"6弱"; case 60: return L"6強"; case 70: return L"7"; } return L"-"; }
static bool loadJpQuake(std::wstring& note) {
    char alt[200] = ""; GetEnvironmentVariableA("WM_QUAKE_URL", alt, sizeof alt);      // 模擬データでの動作確認用
    Json j; int st; bool old; if (!keptJson(*alt ? alt : "https://api.p2pquake.net/v2/history?codes=551&codes=552&codes=556&limit=60", *alt ? "jpquake_test.json" : "jpquake.json", j, old, &st)) { note = netNote(st); return false; }
    std::vector<JpQuake> v; static double warned = 0; Warning w; double now = nowSec();
    for (auto& e : j.a) { int code = (int)e["code"].num(); double t = jst(e["time"].s);
        if (code == 551) { auto& q = e["earthquake"]; auto& h = q["hypocenter"]; if (h["name"].s.empty() || h["latitude"].num() < -90) continue; JpQuake x{ W(h["name"].s), (int)q["maxScale"].num(), (float)h["latitude"].num(), (float)h["longitude"].num(), (float)h["magnitude"].num(), (float)h["depth"].num(), jst(q["time"].s) };
            auto& ts = q["domesticTsunami"].s; x.tsunami = ts == "None" ? L"津波の心配なし" : ts == "Warning" || ts == "Watch" ? L"津波予報を発表中" : ts == "NonEffective" ? L"若干の海面変動" : L"津波を調査中";
            bool dup = false; for (auto& o : v) dup |= o.t == x.t && o.place == x.place; if (!dup) v.push_back(x);
            if (x.scale >= 45 && now - t < 900 && t > w.t) w = { TR(L"震度") + (L" " + std::wstring(TR(scaleName(x.scale)))) + L"  " + x.place + fmt(L"  M%.1f", x.mag), t }; }
        else if (code == 556 && !e["cancelled"].truthy() && !e["test"].truthy() && now - t < 180 && t > w.t) w = { TR(L"緊急地震速報(警報)  ") + W(e["earthquake"]["hypocenter"]["name"].s), t };
        else if (code == 552 && !e["cancelled"].truthy() && now - t < 3600 && t > w.t) { std::wstring a; for (auto& x : e["areas"].a) if (a.size() < 40) a += (a.empty() ? L"" : TR(L"・")) + W(x["name"].s); w = { TR(L"津波予報  ") + a, t }; } }
    if (w.t > warned) { warned = w.t; MessageBeep(MB_ICONHAND); }
    warning.set(w); note = v.empty() ? std::wstring(L"記録なし") : rawFmt(L"最新 %s 震度%s", clockText(v[0].t, true, true).substr(5, 11).c_str(), scaleName(v[0].scale)); jpQuakes.set(std::move(v)); if (old) note = kOld; return !old;
}
std::vector<Hazard> parseHazards(const std::string& s) {
    std::vector<Hazard> v; Json j; if (!Json::parse(s, j)) return v;
    for (auto& e : j["events"].a) { if (e["geometry"].a.empty()) continue; auto& g = e["geometry"].a.back(); const Json* c = &g["coordinates"]; while (!c->a.empty() && c->a[0].type == Json::Arr) c = &c->a[0]; if (c->a.size() < 2) continue;
        v.push_back({ e["categories"][0]["id"].s, e["sources"][0]["url"].s, W(e["title"].s), (float)(*c)[1].num(), (float)(*c)[0].num(), parseTime(g["date"].s), e["id"].s }); }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.t > b.t; }); return v;
}
static bool loadHazards(std::wstring& note) {
    std::string b; bool old; int st; if (!keptGet("https://eonet.gsfc.nasa.gov/api/v3/events?status=open&days=30", "hazards.json", b, old, &st) || b.find("\"events\"") == std::string::npos) { note = netNote(st); return false; } auto v = parseHazards(b); note = old ? std::wstring(kOld) : rawFmt(L"進行中 %d 件", (int)v.size()); hazards.set(std::move(v)); return !old;
}

// ---------------------------------------------------------------- 雨雲レーダー(メルカトル 8x8枚 -> 正距円筒)
static bool loadRadar(std::wstring& note) {
    static std::string shown; if (!radarWanted) { note = L"待機 (雨雲表示で起動)"; return true; }
    static double checked = 0; if (!shown.empty() && nowSec() - checked < 240) { note = rawFmt(L"%s 観測", clockText(*radarTime.get(), true).c_str()); return true; }
    Json j; if (!getJson("https://api.rainviewer.com/public/weather-maps.json", j)) { note = L"取得失敗"; return false; } checked = nowSec();
    auto& past = j["radar"]["past"]; if (past.a.empty()) { note = L"データなし"; return false; } auto& f = past.a.back(); std::string host = j["host"].s; if (host.rfind("https://", 0) != 0) return false; double t = f["time"].num(); note = rawFmt(L"%s 観測", clockText(t, true).c_str()); if (f["path"].s == shown) return true;
    constexpr int S = 4096; std::vector<uint32_t> merc((size_t)S * S); std::vector<std::future<bool>> jobs; std::atomic<int> next{ 0 };
    for (int k = 0; k < 6; k++) jobs.push_back(std::async(std::launch::async, [&] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); bool ok = true;
        for (int i; (i = next++) < 64;) { int x = i % 8, y = i / 8; HttpResult r = httpGet(host + f["path"].s + "/512/3/" + std::to_string(x) + "/" + std::to_string(y) + "/2/1_1.png"); Texture q; if (!r.ok() || !decodeImage(r.body, q) || q.w != 512 || q.h != 512) { ok = false; continue; } for (int l = 0; l < 512; l++) memcpy(&merc[(size_t)(y * 512 + l) * S + x * 512], &q.px[(size_t)l * 512], 2048); } return ok; }));
    bool ok = true; for (auto& x : jobs) ok &= x.get(); if (!ok) { note = L"一部取得失敗"; return false; }
    auto o = std::make_shared<Texture>(); o->w = 4096; o->h = 2048; o->px.resize(4096 * 2048);
    for (int y = 0; y < 2048; y++) { double la = (0.5 - (y + 0.5) / 2048) * kPi; if (fabs(la) > 85 * kDeg) continue; int m = std::clamp((int)((1 - std::log(std::tan(la) + 1 / std::cos(la)) / kPi) / 2 * S), 0, S - 1); memcpy(&o->px[(size_t)y * 4096], &merc[(size_t)m * S], 4096 * 4); }
    texRain.set(o); radarTime.set(t); shown = f["path"].s; return true;
}

// ---------------------------------------------------------------- 宇宙
static bool loadSpace(std::wstring& note) {
    SpaceWx s; Json k, w, x; bool o1, o2, o3, a = keptJson("https://services.swpc.noaa.gov/products/noaa-planetary-k-index.json", "space_kp.json", k, o1), b = keptJson("https://services.swpc.noaa.gov/products/summary/solar-wind-speed.json", "space_wind.json", w, o2), c = keptJson("https://services.swpc.noaa.gov/json/goes/primary/xray-flares-latest.json", "space_flare.json", x, o3);
    for (auto& e : k.a) s.kp.push_back((float)e["Kp"].num()); s.wind = (float)w[0]["proton_speed"].num(); s.flare = W(x[0]["current_class"].s); s.flareMax = W(x[0]["max_class"].s); s.t = nowSec() - (o1 && a ? fileAge(dataDir() + L"\\cache\\space_kp.json") : 0);
    if (!a && !b && !c) { note = L"取得失敗"; return false; } note = rawFmt(L"Kp %.1f / 太陽風 %.0f km/s", s.kp.empty() ? 0.f : s.kp.back(), s.wind); spaceWx.set(std::move(s)); if (o1 && o2 && o3) note = kOld; return a && b && c && !(o1 || o2 || o3);
}
std::vector<Aurora> parseAurora(const std::string& s) {      // 1度間隔の格子から、見える可能性のある所だけを取り出す
    std::vector<Aurora> v; Json j; if (!Json::parse(s, j)) return v;
    for (auto& c : j["coordinates"].a) { if (c.a.size() < 3) continue; int lo = (int)c[(size_t)0].num(), la = (int)c[1].num(); float p = (float)c[2].num(); if (p < 5 || abs(la) < 30 || abs(la) > 89 || (lo & 1)) continue; v.push_back({ (float)la, (float)(lo > 180 ? lo - 360 : lo), std::min(p, 100.f) }); }
    return v;
}
static bool loadAurora(std::wstring& note) {
    static double got = 0; if (!auroraWanted) { note = L"待機 (オーロラ表示で起動)"; return true; }
    if (nowSec() - got > 600) { HttpResult r = httpGet("https://services.swpc.noaa.gov/json/ovation_aurora_latest.json", "", 60000); if (!r.ok() || r.body.find("\"coordinates\"") == std::string::npos) { note = L"取得失敗"; return false; } aurora.set(parseAurora(r.body)); got = nowSec(); }
    note = rawFmt(L"%s 受信", clockText(got, true).c_str()); return true;
}
// 天体と探査機の位置を JPL から1件ずつ受け取る(同時の要求は断られる)。期間の半分を過ぎたら取り直す
static bool loadEphem(std::wstring& note) {
    struct Job { int id, center; const char* step; int days; }; static const std::vector<Job> jobs = [] { std::vector<Job> v{ { 301, 399, "1h", 8 } }; for (auto& b : solar::kBody) if (b.id != 10 && b.id != 301) v.push_back({ b.id, 10, b.id == 199 ? "12h" : "1d", 20 }); for (auto& p : solar::kProbes) v.push_back({ p.id, p.center, p.step, p.days }); for (auto& m : solar::kMoons) v.push_back({ m.id, m.center, m.step, m.days }); return v; }();
    solar::Ephem e = *ephem.get(); int ok = 0; for (auto& j : jobs) {
        std::string file = "eph_" + std::to_string(j.id) + ".txt", b; auto t = std::make_shared<solar::Track>(); double now = nowSec(); Vec3d p, v; bool got = cachedGet(solar::horizonsUrl(j.id, j.center, j.step, j.days, now), file, j.days * 43200.0, b) && solar::parseHorizons(b, *t);
        if (!got && !b.empty()) DeleteFileW((dataDir() + L"\\cache\\" + W(file)).c_str()); if (got && t->at(now, p, v)) { ok++; e[j.id] = t; ephem.set(e); } }
    note = rawFmt(L"%d / %d 天体・探査機", ok, (int)jobs.size()); return ok * 2 > (int)jobs.size();
}
static bool loadBodyTex(std::wstring& note) {     // 月はNASA、ほかは Solar System Scope (CC BY 4.0)
    static const char* f[kBodyTex] = { "sun", "mercury", "venus_atmosphere", nullptr, "mars", "jupiter", "saturn", "uranus", "neptune", nullptr, "moon", "saturn_ring_alpha" }; static bool done[kBodyTex] = {}; bool ok = true; int n = 0;
    for (int i = 0; i < kBodyTex; i++) { if (!f[i] || done[i]) continue; if (i != solar::Moon && !spaceWanted) continue; std::string u = i == solar::Moon ? "https://svs.gsfc.nasa.gov/vis/a000000/a004700/a004720/lroc_color_2k.jpg" : std::string("https://www.solarsystemscope.com/textures/download/2k_") + f[i] + (i == kBodyTex - 1 ? ".png" : ".jpg");
        done[i] = loadTexture(u, std::string("body_") + f[i] + (i == kBodyTex - 1 ? ".png" : ".jpg"), 1e12, texBody[i]); ok &= done[i]; }
    for (bool d : done) n += d; note = ok ? rawFmt(L"%d 枚", n) : L"一部取得失敗"; return ok;
}
static bool loadLaunches(std::wstring& note) {
    Json j; if (!cachedJson("https://ll.thespacedevs.com/2.2.0/launch/upcoming/?limit=20&mode=list", "launches.json", 3000, j)) { note = L"取得失敗"; return false; }      // 匿名枠は1時間15回
    std::vector<Launch> v; for (auto& e : j["results"].a) v.push_back({ W(e["name"].s), W(e["status"]["abbrev"].s), W(e["location"].s.empty() ? e["pad"].s : e["location"].s), parseTime(e["net"].s) });
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.t < b.t; }); note = rawFmt(L"予定 %d 件", (int)v.size()); launches.set(std::move(v)); return true;
}
std::vector<Pass> computePasses(const Sgp4& o, double lat, double lon, double from, double hours) {
    std::vector<Pass> out; double la = lat * kDeg, lo = lon * kDeg, sl = sin(la), cl = cos(la), so = sin(lo), co = cos(lo); constexpr double a = 6378.137, e2 = 0.00669437999014; double N = a / std::sqrt(1 - e2 * sl * sl); Vec3d ob{ N * cl * co, N * cl * so, N * (1 - e2) * sl };
    auto look = [&](double t, double& el, double& az, bool& vis) { Vec3d r, v, e, ev; if (!o.at(t, r, v)) return false; temeToEcef(t, r, v, e, ev); double x = e.x - ob.x, y = e.y - ob.y, z = e.z - ob.z, E = -so * x + co * y, Nn = -sl * co * x - sl * so * y + cl * z, U = cl * co * x + cl * so * y + sl * z;
        el = atan2(U, std::hypot(E, Nn)) / kDeg; az = std::fmod(atan2(E, Nn) / kDeg + 360, 360); double sa, sn; subSolar(t, sa, sn); sa *= kDeg; sn *= kDeg; Vec3d s{ cos(sa) * cos(sn), cos(sa) * sin(sn), sin(sa) };
        double sunEl = asin(cl * co * s.x + cl * so * s.y + sl * s.z) / kDeg, p = e.x * s.x + e.y * s.y + e.z * s.z, d2 = e.x * e.x + e.y * e.y + e.z * e.z - p * p; vis = sunEl < -6 && (p > 0 || d2 > a * a); return true; };      // 地上は夜・衛星は日照中
    Pass p; bool up = false; for (double t = from; t < from + hours * 3600 && out.size() < 12; t += 20) { double el, az; bool vis; if (!look(t, el, az, vis)) break;
        if (el > 0) { if (!up) { up = true; p = Pass(); p.rise = t; p.azRise = (float)az; } if (el > p.elev) { p.elev = (float)el; p.peak = t; } p.visible |= vis && el > 10; p.set = t; p.azSet = (float)az; if (t - p.rise > 7200) break; }
        else { if (up && p.elev >= 10) out.push_back(p); up = false; if (el < -25) t += 60; } }
    return out;
}
std::shared_ptr<const std::vector<Pass>> passes(const Sat& s, const Country& c, bool& busy) {
    static Lazy<std::vector<Pass>> z; Sgp4 o = s.orbit; float la = c.lat, lo = c.lon; if (o.deep()) { busy = false; return nullptr; }
    auto r = z.get(std::to_string(s.id) + c.iso2, 600, [=](std::vector<Pass>& v) { v = computePasses(o, la, lo, nowSec(), 48); return true; }); busy = r.busy; return r.v;
}

// ---------------------------------------------------------------- サイバー・通信網・市場心理
static bool loadVulns(std::wstring& note) {
    Json j; if (!cachedJson("https://www.cisa.gov/sites/default/files/feeds/known_exploited_vulnerabilities.json", "kev.json", 3 * 3600, j)) { note = L"取得失敗"; return false; } std::vector<Vuln> v;
    for (auto& e : j["vulnerabilities"].a) v.push_back({ W(e["dateAdded"].s), W(e["product"].s.rfind(e["vendorProject"].s, 0) == 0 ? e["product"].s : e["vendorProject"].s + " " + e["product"].s), W(e["vulnerabilityName"].s), e["cveID"].s, e["knownRansomwareCampaignUse"].s == "Known" });
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.date > b.date; }); note = rawFmt(L"%d 件", (int)v.size()); vulns.set(std::move(v)); return true;
}
static bool loadCables(std::wstring& note) {
    Json j; if (!cachedJson("https://www.submarinecablemap.com/api/v3/cable/cable-geo.json", "cables.json", 30 * 86400, j)) { note = L"取得失敗"; return false; } std::map<std::wstring, Cable> m;
    for (auto& f : j["features"].a) { auto& p = f["properties"]; auto& c = m[W(p["name"].s)]; c.name = W(p["name"].s); if (p["color"].s.size() == 7) c.color = strtoul(p["color"].s.c_str() + 1, nullptr, 16); if (c.parts.empty()) { c.lon = (float)p["coordinates"][0].num(); c.lat = (float)p["coordinates"][1].num(); }
        for (auto& l : f["geometry"]["coordinates"].a) { std::vector<std::pair<float, float>> q; for (auto& x : l.a) q.push_back({ (float)x[0].num(), (float)x[1].num() }); if (q.size() > 1) c.parts.push_back(std::move(q)); } }
    std::vector<Cable> v; for (auto& c : m) v.push_back(std::move(c.second)); note = rawFmt(L"%d 本", (int)v.size()); cables.set(std::move(v)); return true;
}
static bool loadFear(std::wstring& note) { Json j; if (!getJson("https://api.alternative.me/fng/?limit=30", j)) { note = L"取得失敗"; return false; } std::vector<int> v; for (auto& e : j["data"].a) v.push_back((int)e["value"].num()); if (v.empty()) return false; note = rawFmt(L"%d / 100", v[0]); fearGreed.set(std::move(v)); return true; }

// ---------------------------------------------------------------- 秘密情報 (DPAPI: このWindowsユーザーだけが復号できる)
static std::mutex gSecM; static std::map<std::string, std::string> gSec; static bool gSecLoaded = false;
static std::wstring secretPath() { return dataDir() + L"\\secrets.dat"; }
static void loadSecrets() {
    if (gSecLoaded) return;
    gSecLoaded = true;
    std::string enc; if (!readFile(secretPath(), enc) || enc.empty()) return;
    DATA_BLOB in{ (DWORD)enc.size(), (BYTE*)enc.data() }, out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return;
    std::istringstream s(std::string((char*)out.pbData, out.cbData)); LocalFree(out.pbData);
    for (std::string l; std::getline(s, l);) { size_t p = l.find('='); if (p != std::string::npos) gSec[l.substr(0, p)] = l.substr(p + 1); }
}
static std::string secret(const char* k) { std::lock_guard<std::mutex> l(gSecM); loadSecrets(); auto i = gSec.find(k); return i == gSec.end() ? std::string() : i->second; }
bool hasSecret(const char* k) { return !secret(k).empty(); }
static void recheckSocial();
void setSecret(const char* k, const std::wstring& v) {
    struct After { ~After() { recheckSocial(); } } after;
    std::lock_guard<std::mutex> l(gSecM); loadSecrets();
    std::string t; for (char c : U8(v)) if ((unsigned char)c > 32 && c != 127) t += c;   // 改行混入によるヘッダ注入を防ぐ
    gSec[k] = t;
    std::string all; for (auto& p : gSec) if (!p.second.empty()) all += p.first + "=" + p.second + "\n";
    DATA_BLOB in{ (DWORD)all.size(), (BYTE*)all.data() }, out{};
    if (CryptProtectData(&in, L"WorldMonitor", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) { writeFile(secretPath(), std::string((char*)out.pbData, out.cbData)); LocalFree(out.pbData); }
}

// ---------------------------------------------------------------- SNS監視
static std::mutex gSocM; static Social gSoc; static std::set<std::string> gSeen; static std::condition_variable gSocCv; static bool gSocWake = false, gSocReset = false;
static const char* kWatchKeys = "XTDK";
static void saveWatch() { std::string s; for (auto& i : gSoc.items) s += std::string(1, kWatchKeys[(int)i.kind]) + "\t" + U8(i.value) + "\n"; writeFile(dataDir() + L"\\watch.txt", s); }
static void loadWatch() {
    std::string b; if (!readFile(dataDir() + L"\\watch.txt", b)) return;
    std::istringstream s(b);
    for (std::string l; std::getline(s, l);) { if (l.size() < 3) continue; const char* k = strchr(kWatchKeys, l[0]); if (k) gSoc.items.push_back({ (Watch)(k - kWatchKeys), W(trim(l.substr(2))), L"待機中" }); }
}
static void recheckSocial() { std::lock_guard<std::mutex> l(gSocM); gSocReset = gSocWake = true; gSocCv.notify_all(); }
static void wake() { gSocWake = true; gSocCv.notify_all(); }
void addWatch(Watch k, const std::wstring& raw) {
    std::wstring v = W(trim(U8(raw))); if (v.empty()) return;
    std::lock_guard<std::mutex> l(gSocM);
    for (auto& i : gSoc.items) if (i.kind == k && i.value == v) return;
    gSoc.items.push_back({ k, v, k == Watch::Keyword ? L"有効" : L"確認中…" });
    saveWatch(); social.set(gSoc); wake();
}
void removeWatch(size_t i) { std::lock_guard<std::mutex> l(gSocM); if (i < gSoc.items.size()) { gSoc.items.erase(gSoc.items.begin() + i); saveWatch(); social.set(gSoc); } }
void clearAlerts() { std::lock_guard<std::mutex> l(gSocM); gSoc.alerts = 0; social.set(gSoc); }
bool testKeywordMatch(const std::wstring& t, const std::vector<std::wstring>& words) {
    std::wstring x = lower(t);
    for (auto& w : words) if (!w.empty() && x.find(lower(w)) != std::wstring::npos) return true;
    return false;
}
static std::vector<std::wstring> keywords() { std::vector<std::wstring> v; for (auto& i : gSoc.items) if (i.kind == Watch::Keyword) v.push_back(i.value); return v; }
static void addPost(Post p, bool first) {     // gSocM保持中に呼ぶ
    if (!gSeen.insert(p.id).second) return;
    p.alert = testKeywordMatch(p.text, keywords());
    if (p.alert && !first) { gSoc.alerts++; MessageBeep(MB_ICONEXCLAMATION); }
    auto at = std::find_if(gSoc.posts.begin(), gSoc.posts.end(), [&](auto& q) { return q.t < p.t; });
    gSoc.posts.insert(at, std::move(p));
    if (gSoc.posts.size() > 400) gSoc.posts.pop_back();
}
static void scanNews(const std::vector<News>& v) {
    static bool first = true;
    std::lock_guard<std::mutex> l(gSocM); auto k = keywords(); if (k.empty()) { first = false; return; }
    for (auto& n : v) if (testKeywordMatch(n.title, k)) addPost({ Watch::Keyword, n.source, n.title, L"ニュース", n.time, n.link, n.link }, first);
    first = false; social.set(gSoc);
}
static void setItem(const WatchItem& w) { std::lock_guard<std::mutex> l(gSocM); for (auto& i : gSoc.items) if (i.kind == w.kind && i.value == w.value) i = w; social.set(gSoc); }

static void pollX(WatchItem& w, bool first) {
    std::string tok = secret("x_bearer");
    w.link = "https://x.com/search?f=live&q=" + urlEncode(U8(w.value));
    if (tok.empty()) { w.status = L"Bearer Token未設定 (下で登録)"; w.err = true; return; }
    Json j; int st = 0;
    bool ok = getJson("https://api.x.com/2/tweets/search/recent?max_results=10&tweet.fields=created_at,public_metrics&expansions=author_id&user.fields=username,name&query=" + urlEncode(U8(w.value)), j, &st, "Authorization: Bearer " + tok + "\r\n");
    w.err = !ok;
    if (!ok) { w.status = st == 401 ? L"認証エラー: トークンを確認" : st == 402 || st == 403 ? L"このトークンの契約では検索できません" : st == 429 ? L"利用上限に到達" : fmt(L"HTTP %d", st); return; }
    std::map<std::string, const Json*> u; for (auto& x : j["includes"]["users"].a) u[x["id"].s] = &x;
    std::lock_guard<std::mutex> l(gSocM);
    for (auto& t : j["data"].a) { auto a = u.find(t["author_id"].s); std::string n = a == u.end() ? "" : (*a->second)["username"].s;
        addPost({ Watch::X, L"@" + W(n), W(t["text"].s), w.value, parseTime(t["created_at"].s), "https://x.com/i/web/status/" + t["id"].s, "x" + t["id"].s }, first); }
    w.status = rawFmt(L"監視中  直近 %d 件", (int)j["data"].a.size());
}
static void pollDiscord(WatchItem& w, bool first) {
    std::string v = U8(w.value); int st = 0; Json j;
    bool channel = !v.empty() && v.find_first_not_of("0123456789") == std::string::npos;
    if (!channel) {     // 招待リンク: 公開されているサーバー概要(人数)だけ
        size_t s = v.find_last_of('/'); std::string code = s == std::string::npos ? v : v.substr(s + 1);
        w.link = "https://discord.gg/" + urlEncode(code);
        if (!getJson("https://discord.com/api/v10/invites/" + urlEncode(code) + "?with_counts=true", j, &st)) { w.err = true; w.status = st == 404 ? L"無効または期限切れの招待" : fmt(L"HTTP %d", st); return; }
        w.err = false; w.status = W(j["guild"]["name"].s);
        w.line2 = TR(L"メンバー ") + commas(j["approximate_member_count"].num()) + TR(L" / オンライン ") + commas(j["approximate_presence_count"].num());
        return;
    }
    std::string tok = secret("discord_bot");
    if (tok.empty()) { w.status = L"Bot Token未設定 (下で登録)"; w.err = true; return; }
    if (!getJson("https://discord.com/api/v10/channels/" + v + "/messages?limit=30", j, &st, "Authorization: Bot " + tok + "\r\n")) {
        w.err = true; w.status = st == 401 ? L"認証エラー: トークンを確認" : st == 403 || st == 404 ? L"Botがこのチャンネルを閲覧できません" : fmt(L"HTTP %d", st); return; }
    w.err = false; w.status = L"監視中  5〜15秒更新";
    std::lock_guard<std::mutex> l(gSocM);
    for (auto& m : j.a) { std::wstring t = W(m["content"].s); if (t.empty()) t = m["attachments"].a.empty() ? L"(本文なし。Message Content Intentを確認)" : L"(添付ファイル)";
        addPost({ Watch::Discord, W(m["author"]["username"].s), t, L"#" + w.value, parseTime(m["timestamp"].s), "", "d" + m["id"].s }, first); }
}
static void pollTikTok(WatchItem& w) {
    std::string v = U8(w.value);
    if (v[0] == '@') v = "https://www.tiktok.com/" + v;
    if (v.rfind("https://", 0) != 0 || v.find("tiktok.com/") == std::string::npos) { w.err = true; w.status = L"@アカウント名 か 動画URLを入力"; return; }
    w.link = v; Json j; int st = 0;
    if (!getJson("https://www.tiktok.com/oembed?url=" + urlEncode(v), j, &st)) { w.err = true; w.status = st == 400 || st == 404 ? L"非公開・削除済み、または存在しません" : fmt(L"HTTP %d", st); return; }
    std::wstring title = W(j["title"].s);
    bool changed = !w.line2.empty() && w.line2 != title;
    w.err = false; w.status = TR(L"公開中  ") + W(j["author_name"].s); w.line2 = title; w.image = j["thumbnail_url"].s;
    if (changed) { std::lock_guard<std::mutex> l(gSocM); addPost({ Watch::TikTok, W(j["author_name"].s), TR(L"公開情報が変わりました: ") + title, w.value, nowSec(), v, "t" + v + std::to_string((long long)nowSec()) }, false); }
}
static void socialThread() {
    std::map<std::wstring, double> next; std::set<std::wstring> polled;
    for (;;) {
        std::vector<WatchItem> items; { std::lock_guard<std::mutex> l(gSocM); items = gSoc.items; }
        std::erase_if(next, [&](auto& n) { return std::none_of(items.begin(), items.end(), [&](auto& i) { return std::to_wstring((int)i.kind) + i.value == n.first; }); });
        int fail = 0, act = 0;
        for (auto& w : items) {
            if (w.kind == Watch::Keyword) { w.status = L"有効 (X / Discord / ニュース)"; setItem(w); continue; }
            std::wstring key = std::to_wstring((int)w.kind) + w.value; act++;
            if (nowSec() < next[key]) { fail += w.err; continue; }
            bool first = polled.insert(key).second; double every = 300;
            try { if (w.kind == Watch::X) pollX(w, first); else if (w.kind == Watch::TikTok) { pollTikTok(w); every = 600; }
                else { pollDiscord(w, first); every = w.link.empty() && !w.err ? 10 : 300; } } catch (...) { w.err = true; w.status = L"応答を解析できません"; }
            next[key] = nowSec() + every; fail += w.err; setItem(w);
        }
        report(L"SNS監視", !fail, act ? rawFmt(L"%d 件監視 / %d 件要対応", act, fail) : L"監視対象なし");
        std::unique_lock<std::mutex> l(gSocM);
        if (gSocCv.wait_for(l, std::chrono::seconds(5), [] { return gSocWake; })) { gSocWake = false; if (gSocReset) { gSocReset = false; next.clear(); } }
    }
}

// ----------------------------------------------------------------
void start() {
    for (auto& d : kCoins) { Coin c; c.sym = d.sym; c.name = d.name; gCoins.push_back(c); }
    loadWatch(); social.set(gSoc);
    loop(L"国・人口統計", 86400, loadWorld);
    loop(L"NASA 衛星画像", 3600, [](std::wstring& n) {
        static bool day = false, night = false;
        if (!day) { // まず軽い画像を出し、続けて高解像度に差し替える
            loadTexture(gibs(kDayLayer, 2048, 1024, -90, -180, 90, 180, ""), "day2k.jpg", 1e12, texDay);
            day = loadTexture(gibs(kDayLayer, 8192, 4096, -90, -180, 90, 180, ""), "day8k.jpg", 1e12, texDay);
        }
        if (!night) night = loadTexture(gibs("VIIRS_Black_Marble", 4096, 2048, -90, -180, 90, 180, ""), "night4k.jpg", 1e12, texNight);
        n = day && night ? L"地表 8K / 夜景 4K" : L"一部取得失敗"; return day && night; });
    loop(L"雲画像 (VIIRS)", 2, [](std::wstring& n) {
        static std::string got; static bool ok = false; std::string d = liveDate();
        if (!liveWanted) { n = L"待機 (衛星表示で起動)"; return true; }
        if (got != d || !ok) { ok = loadTexture(gibs(kLiveLayer, 4096, 2048, -90, -180, 90, 180, d), "live_" + d + ".jpg", 1e12, texLive); got = d; }
        n = ok ? rawFmt(L"%s 撮影", W(d).c_str()) : L"取得失敗"; return ok; });
    loop(L"標高データ", 86400 * 30, [](std::wstring& n) { bool ok = loadHeight(); n = ok ? L"2048x1024 3D地形" : L"取得失敗"; return ok; });
    loop(L"政治指導者", 21600, loadLeaders, true);
    loop(L"世界ニュース", 300, loadNews, true);
    loop(L"AIモデル順位 (Epoch AI)", 3 * 3600, loadAi);
    loop(L"大気質 (Open-Meteo)", 3600, loadAir);
    // 主: adsb.fi は毎秒1回まで。副: adsb.lol は連続要求に厳しいため6秒間隔
    if (!GetEnvironmentVariableW(L"WM_NOADSB", nullptr, 0)) std::thread([] { planeWorker(L"航空機 (adsb.fi)", "https://opendata.adsb.fi/api/v3/lat/%.3f/lon/%.3f/dist/250", 1.08, true); }).detach();
    if (!GetEnvironmentVariableW(L"WM_NOADSB", nullptr, 0)) std::thread([] { planeWorker(L"航空機 (adsb.lol)", "https://api.adsb.lol/v2/point/%.3f/%.3f/250", 6, false); }).detach();
    loop(L"航空機 (OpenSky)", 300, loadOpenSky);        // 匿名枠は1日400クレジット、全球取得は1回4クレジット(約8時間分)。尽きても上の2回線で続行
    loop(L"空港", 86400, loadAirports);
    loop(L"船舶 AIS", 10, loadShips);
    startMore();
    loop(L"日本の地震・津波", 10, loadJpQuake);
    loop(L"自然災害 (NASA)", 900, loadHazards);
    loop(L"雨雲レーダー", 3, loadRadar);
    loop(L"宇宙天気 (NOAA)", 300, loadSpace);
    loop(L"オーロラ予報 (NOAA)", 3, loadAurora);
    loop(L"太陽系の位置 (JPL)", 1800, loadEphem);
    loop(L"月と惑星の画像", 3, loadBodyTex);
    loop(L"ロケット打上げ", 3600, loadLaunches);
    loop(L"脆弱性 (CISA)", 10800, loadVulns);
    loop(L"海底ケーブル", 86400, loadCables);
    loop(L"市場心理指数", 3600, loadFear);
    loop(L"人工衛星 (CelesTrak)", 3600, loadSats);
    loop(L"公開カメラ", 1800, loadCams);
    loop(L"地震 (USGS)", 180, loadQuakes);
    loop(L"天気 (Open-Meteo)", 3600, loadWeather);
    loop(L"仮想通貨 (Binance)", 300, loadCoins);
    loop(L"テレビ局 (iptv-org)", 21600, loadTv);
    std::thread(satThread).detach();
    std::thread(coinStream).detach();
    std::thread(patchThread).detach();
    std::thread(socialThread).detach();
}
}

double Country::popNow(double t) const { return feeds::Country_popNow(*this, t); }
const Country* World::at(double lat, double lon) const {
    for (auto& c : list) {
        bool in = false;
        for (auto& r : c.rings) {
            if (lon < r.x0 || lon > r.x1 || lat < r.y0 || lat > r.y1) continue;
            for (size_t i = 0, j = r.p.size() - 1; i < r.p.size(); j = i++) {
                auto &a = r.p[i], &b = r.p[j];
                if ((a.second > lat) != (b.second > lat) && lon < (b.first - a.first) * (lat - a.second) / (b.second - a.second) + a.first) in = !in;
            }
        }
        if (in) return &c;
    }
    return nullptr;
}
