// 小惑星・彗星・台風・火山灰・鉄道・北海の船舶・為替・調べもの
#include "feeds_util.h"
#include "i18n.h"
#include <set>

namespace feeds {
Snap<std::vector<solar::SmallBody>> smallBodies; Snap<std::vector<Approach>> approaches; Snap<std::vector<Storm>> storms; Snap<std::vector<Ash>> ashes; Snap<std::vector<Volcano>> volcanoes;
Snap<std::vector<Train>> trains; Snap<std::vector<Ship>> shipsNorth; Snap<std::map<std::string, double>> rates; std::atomic<bool> trainsWanted{ false };
static double fromJd(double jd) { return (jd - 2440587.5) * 86400 - 69.184; }

// ---------------------------------------------------------------- 小惑星・彗星 (NASA JPL)
std::vector<Approach> parseApproaches(const std::string& s) {
    std::vector<Approach> v; Json j; if (!Json::parse(s, j)) return v; std::map<std::string, size_t> f; for (size_t i = 0; i < j["fields"].a.size(); i++) f[j["fields"][i].s] = i;
    for (const char* k : { "des", "jd", "dist", "dist_min", "v_rel", "h" }) if (!f.count(k)) return v;
    auto at = [&](const Json& r, const char* k) -> const Json& { auto i = f.find(k); return i == f.end() ? Json::none() : r[i->second]; };
    for (auto& r : j["data"].a) { Approach a; a.des = at(r, "des").s; a.name = W(trim(at(r, "fullname").s)); if (a.name.size() > 2 && a.name.front() == L'(' && a.name.back() == L')') a.name = a.name.substr(1, a.name.size() - 2); if (a.name.empty()) a.name = W(a.des);
        a.t = fromJd(at(r, "jd").num()); a.km = at(r, "dist").num() * solar::kAu; a.kmMin = at(r, "dist_min").num() * solar::kAu; a.speed = at(r, "v_rel").num(); a.h = at(r, "h").num(99); double d = at(r, "diameter").num();
        a.meters = d > 0 ? d * 1000 : a.h < 90 ? 1329000 / std::sqrt(0.14) * std::pow(10, -a.h / 5) : 0; a.measured = d > 0; if (a.km > 0 && !a.des.empty()) v.push_back(a); }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.t < b.t; }); return v;
}
bool parseSmallBody(const std::string& s, solar::SmallBody& b) {
    Json j; if (!Json::parse(s, j) || j["orbit"]["elements"].a.empty()) return false; b = {}; b.id = (int)j["object"]["spkid"].num(); b.name = W(trim(j["object"]["fullname"].s)); int have = 0;
    for (auto& e : j["orbit"]["elements"].a) { auto& n = e["name"].s; double v = e["value"].num(NAN); if (!std::isfinite(v)) continue; if (n == "e") b.e = v, have |= 1; else if (n == "q") b.q = v, have |= 2; else if (n == "i") b.i = v, have |= 4; else if (n == "om") b.om = v, have |= 8; else if (n == "w") b.w = v, have |= 16; else if (n == "tp") b.tp = fromJd(v), have |= 32; }
    for (auto& p : j["phys_par"].a) { if (p["name"].s == "H") b.mag = p["value"].num(99); if (p["name"].s == "diameter") b.diameter = p["value"].num(); } return have == 63 && b.id > 0 && b.q > 0;
}
std::vector<solar::SmallBody> parseComets(const std::string& s) {
    std::vector<solar::SmallBody> v; Json j; if (!Json::parse(s, j)) return v; static const char* want[] = { "spkid", "full_name", "e", "q", "i", "om", "w", "tp", "M1", "K1" }; auto& f = j["fields"].a; if (f.size() != std::size(want)) return v; for (size_t i = 0; i < f.size(); i++) if (f[i].s != want[i]) return v;
    for (auto& r : j["data"].a) { solar::SmallBody b; b.comet = true; b.id = (int)r[0].num(); b.name = W(trim(r[1].s)); b.e = r[2].num(); b.q = r[3].num(); b.i = r[4].num(); b.om = r[5].num(); b.w = r[6].num(); b.tp = fromJd(r[7].num()); b.mag = r[8].num(99); b.slope = r[9].num(10); if (b.id > 0 && b.q > 0 && b.e > 0) v.push_back(b); }
    return v;
}
static bool loadSmall(std::wstring& note) {
    double now = nowSec(); auto day = [](double t) { std::string s = U8(clockText(t, false, true)).substr(0, 10); for (char& c : s) if (c == '/') c = '-'; return s; }; std::string b; bool ok = true; std::vector<Approach> ap;
    if (cachedGet("https://ssd-api.jpl.nasa.gov/cad.api?dist-max=0.05&date-min=" + day(now - 86400) + "&date-max=" + day(now + 60 * 86400) + "&sort=date&diameter=true&fullname=true", "asteroids.json", 6 * 3600, b)) ap = parseApproaches(b); else ok = false;
    std::vector<solar::SmallBody> v; std::string tp = std::to_string((int)(now / 86400 + 2440587.5) - 300) + "%7C" + std::to_string((int)(now / 86400 + 2440587.5) + 500);
    if (cachedGet("https://ssd-api.jpl.nasa.gov/sbdb_query.api?fields=spkid,full_name,e,q,i,om,w,tp,M1,K1&full-prec=true&sb-kind=c&sb-cdata=%7B%22AND%22%3A%5B%22tp%7CRG%7C" + tp + "%22%2C%22M1%7CDF%22%5D%7D", "comets.json", 86400, b)) v = parseComets(b); ok &= !v.empty();
    Vec3d e, ev; solar::bodyAt(*ephem.get(), solar::Earth, now, e, ev); std::vector<std::pair<double, size_t>> o; for (size_t i = 0; i < v.size(); i++) { Vec3d p, q; v[i].at(now, p, q); o.push_back({ v[i].brightness(solar::len(p), solar::len(solar::operator-(p, e))), i }); } std::sort(o.begin(), o.end()); { std::vector<solar::SmallBody> w; for (size_t i = 0; i < o.size() && i < 60; i++) w.push_back(v[o[i].second]); v.swap(w); }
    size_t comets = v.size(); approaches.set(ap); smallBodies.set(v);
    // 位置を示すため、特に近くを通るものと、よく知られた小惑星の軌道要素を1件ずつ受け取る
    struct Job { std::string des; const wchar_t* name; }; std::vector<Job> jobs{ { "1", L"ケレス" }, { "4", L"ベスタ" }, { "2", L"パラス" }, { "433", L"エロス" }, { "99942", L"アポフィス" }, { "101955", L"ベンヌ" }, { "162173", L"リュウグウ" }, { "25143", L"イトカワ" } };
    std::vector<const Approach*> near_; for (auto& a : ap) if (a.t > now - 3 * 86400) near_.push_back(&a); std::sort(near_.begin(), near_.end(), [](auto* a, auto* b) { return a->km < b->km; }); for (size_t i = 0; i < near_.size() && i < 16; i++) jobs.push_back({ near_[i]->des, nullptr });
    std::map<std::string, int> ids; for (auto& q : jobs) { std::string f = "sb_"; for (char c : q.des) f += isalnum((unsigned char)c) ? c : '_'; solar::SmallBody x; if (!cachedGet("https://ssd-api.jpl.nasa.gov/sbdb.api?full-prec=1&phys-par=1&sstr=" + urlEncode(q.des), f + ".json", 5 * 86400, b) || !parseSmallBody(b, x)) continue;
        if (q.name) x.name = q.name; else if (x.name.size() > 2 && x.name.front() == L'(' && x.name.back() == L')') x.name = x.name.substr(1, x.name.size() - 2); ids[q.des] = x.id; bool dup = false; for (auto& y : v) dup |= y.id == x.id; if (!dup) v.push_back(x); }
    for (auto& a : ap) if (auto i = ids.find(a.des); i != ids.end()) a.id = i->second; note = rawFmt(L"接近する小惑星 %d / 彗星 %d", (int)ap.size(), (int)comets); approaches.set(std::move(ap)); smallBodies.set(std::move(v)); return ok;
}

// ---------------------------------------------------------------- 台風・ハリケーン (GDACS: 米軍 JTWC と NOAA の予報)
bool parseStorm(const std::string& s, Storm& o) {
    Json j; if (!Json::parse(s, j)) return false; std::map<int, StormPoint> pts; double last = 0; int year = 0;
    for (auto& f : j["features"].a) { auto& p = f["properties"]; auto& c = p["Class"].s; auto& g = f["geometry"]; auto ring = [&] { std::vector<std::pair<float, float>> r; const Json* q = &g["coordinates"]; if (g["type"].s == "MultiPolygon") q = &(*q)[0]; if (g["type"].s != "LineString") q = &(*q)[0]; for (auto& x : q->a) r.push_back({ (float)x[0].num(), (float)x[1].num() }); return r; };
        if (c == "Point_Centroid") { o.lon = (float)g["coordinates"][0].num(); o.lat = (float)g["coordinates"][1].num(); o.last = parseTime(p["todate"].s + "Z"); o.wind = (float)p["severitydata"]["severity"].num(); last = o.last; year = atoi(p["todate"].s.c_str()); }
        else if (c.rfind("Line_Line", 0) == 0) { auto r = ring(); if (r.size() > 1) o.track.push_back(r); }
        else if (c == "Poly_Cones") o.cone = ring();
        else if (c.rfind("Point_Polygon_Point_", 0) == 0) { auto r = ring(); if (r.size() < 2) continue; double x = 0, y = 0; for (size_t i = 0; i + 1 < r.size(); i++) { x += r[i].first; y += r[i].second; } StormPoint q; q.lon = (float)(x / (r.size() - 1)); q.lat = (float)(y / (r.size() - 1)); int d, m, H, M; if (sscanf_s(p["polygonlabel"].s.c_str(), "%d/%d %d:%d", &d, &m, &H, &M) != 4) continue; char b[40]; sprintf_s(b, "%04d-%02d-%02dT%02d:%02d:00Z", year ? year : atoi(p["todate"].s.c_str()), m, d, H, M); q.t = parseTime(b); pts[atoi(c.c_str() + 20)] = q; }
        else if (c.rfind("Poly_", 0) == 0 && p["polygonlabel"].s.find("km/h") == std::string::npos) { StormZone z; z.ring = ring(); z.level = c == "Poly_Red" ? 2 : c == "Poly_Orange" ? 1 : 0; z.t = parseTime(p["polygondate"].s + "Z"); if (z.ring.size() > 2) o.zones.push_back(std::move(z)); } }
    for (auto& [n, q] : pts) { if (last && q.t < last - 200 * 86400) q.t += 365 * 86400; if (last && q.t > last + 200 * 86400) q.t -= 365 * 86400; q.forecast = q.t > last; o.points.push_back(q); } std::sort(o.points.begin(), o.points.end(), [](auto& a, auto& b) { return a.t < b.t; }); return last > 0 && !o.points.empty();
}
static bool loadStorms(std::wstring& note) {
    Json j; bool old; int st; if (!keptJson("https://www.gdacs.org/gdacsapi/api/events/geteventlist/SEARCH?eventlist=TC", "storms.json", j, old, &st) || j["features"].isNull()) { note = netNote(st); return false; }
    bool test = GetEnvironmentVariableW(L"WM_STORM_TEST", nullptr, 0) > 0; std::vector<Storm> v; double now = nowSec(); int ok = 0, want = 0;      // WM_STORM_TEST: 台風がない時期に、過去の台風で表示を確認する
    for (auto& f : j["features"].a) { auto& p = f["properties"]; if (p["eventtype"].s != "TC" || !(p["iscurrent"].truthy() || parseTime(p["todate"].s + "Z") > now - 86400 || (test && want < 1))) continue; if (++want > 12) break; Storm s; s.id = std::to_string((long long)p["eventid"].num()); s.name = W(p["eventname"].s); s.alert = W(p["alertlevel"].s); s.area = W(p["country"].s); s.link = p["url"]["report"].s; std::string u = p["url"]["geometry"].s, b; if (u.rfind("https://www.gdacs.org/", 0) != 0) continue;
        if (cachedGet(u, "storm_" + s.id + "_" + std::to_string((int)p["episodeid"].num()) + ".json", 3 * 3600, b) && parseStorm(b, s)) { ok++; v.push_back(std::move(s)); } }
    note = old ? std::wstring(kOld) : want ? rawFmt(L"発生中 %d 個", ok) : std::wstring(L"発生中の台風なし"); storms.set(std::move(v)); return !old && ok == want;
}

// ---------------------------------------------------------------- 火山灰 (世界の航空気象情報 SIGMET) と、噴火警戒レベル (USGS)
std::vector<Ash> parseAsh(const std::string& s, double now) {
    std::vector<Ash> v; Json j; if (!Json::parse(s, j)) return v; for (auto& e : j.a) { if (e["hazard"].s != "VA" || e["coords"].a.size() < 3) continue; Ash a; a.t1 = e["validTimeTo"].num(); if (a.t1 < now) continue; a.t0 = e["validTimeFrom"].num(); a.fir = W(e["firName"].s); a.topFt = (int)e["top"].num(); a.dir = e["dir"].s; a.speedKt = (int)e["spd"].num(); double la = 0, lo = 0; const Json* q = &e["coords"]; if (!q->a[0].a.empty()) q = &q->a[0];
        for (auto& c : q->a) { a.ring.push_back({ (float)c["lon"].num(), (float)c["lat"].num() }); la += c["lat"].num(); lo += a.ring[0].first + std::remainder(c["lon"].num() - a.ring[0].first, 360.0); } if (a.ring.size() < 3) continue; a.lat = (float)(la / a.ring.size()); a.lon = (float)std::remainder(lo / a.ring.size(), 360.0);
        std::string n = e["qualifier"].s, raw = e["rawSigmet"].s; size_t m = raw.find(" MT "); for (const char* k : { "ERUPTION MT ", "ERUPTION ", "MT " }) if (n.rfind(k, 0) == 0) { n = n.substr(strlen(k)); break; } if (n.empty() && m != std::string::npos) { n = raw.substr(m + 4, 30); n = n.substr(0, n.find(" PSN")); } for (size_t i = 1; i < n.size(); i++) if (n[i - 1] != ' ') n[i] = (char)tolower((unsigned char)n[i]); a.name = n.empty() ? L"--" : W(trim(n)); a.id = W(e["firId"].s + e["seriesId"].s + "_" + std::to_string((long long)a.t0)); bool dup = false; for (auto& o : v) dup |= o.name == a.name && o.topFt == a.topFt && fabsf(o.lat - a.lat) + fabsf(o.lon - a.lon) < 0.05f; if (!dup) v.push_back(std::move(a)); }
    return v;
}
static bool loadAsh(std::wstring& note) {
    std::string b; bool old; int st; if (!keptGet("https://aviationweather.gov/api/data/isigmet?format=json", "sigmet.json", b, old, &st)) { note = netNote(st); return false; } auto v = parseAsh(b, nowSec()); int n = (int)v.size(); ashes.set(std::move(v));
    Json w, all; std::vector<Volcano> o; if (bool k; keptJson("https://volcanoes.usgs.gov/hans-public/api/volcano/getElevatedVolcanoes", "volcano_alert.json", w, k) && cachedJson("https://volcanoes.usgs.gov/hans-public/api/volcano/getUSVolcanoes", "volcano_list.json", 30 * 86400, all)) { std::map<std::string, const Json*> at; for (auto& x : all.a) at[x["vnum"].s] = &x; for (auto& x : w.a) { Volcano c; c.name = W(x["volcano_name"].s); c.color = x["color_code"].s; c.level = W(x["alert_level"].s); c.link = x["notice_url"].s; c.t = x["sent_unixtime"].num(); auto i = at.find(x["vnum"].s); if (i == at.end()) continue; c.lat = (float)(*i->second)["latitude"].num(); c.lon = (float)(*i->second)["longitude"].num(); o.push_back(c); } volcanoes.set(std::move(o)); }
    note = old ? std::wstring(kOld) : rawFmt(L"火山灰 %d 件", n); return !old;
}

// ---------------------------------------------------------------- 鉄道
// GTFS Realtime (Protocol Buffers) から必要な項目だけを読む
struct Pb { const uint8_t *p, *e; bool bad = false;
    uint64_t varint() { uint64_t v = 0; for (int s = 0; s < 64; s += 7) { if (p >= e) { bad = true; return 0; } uint8_t b = *p++; v |= (uint64_t)(b & 127) << s; if (!(b & 128)) return v; } bad = true; return 0; }
    bool next(int& field, int& type, Pb& sub, uint64_t& num) { if (bad || p >= e) return false; uint64_t k = varint(); field = (int)(k >> 3); type = (int)(k & 7); if (bad) return false; if (type == 0) num = varint(); else if (type == 1 || type == 5) { size_t n = type == 1 ? 8 : 4; if ((size_t)(e - p) < n) { bad = true; return false; } num = 0; memcpy(&num, p, n); p += n; } else if (type == 2) { uint64_t n = varint(); if (bad || n > (uint64_t)(e - p)) { bad = true; return false; } sub = { p, p + n }; p += n; } else { bad = true; return false; } return !bad; }
    std::string str() const { return std::string((const char*)p, (size_t)(e - p)); } };
static float asFloat(uint64_t v) { uint32_t u = (uint32_t)v; float f; memcpy(&f, &u, 4); return std::isfinite(f) ? f : 0; }
std::vector<Train> parseGtfsRt(const std::string& s, const std::set<std::string>& rail) {
    std::vector<Train> v; Pb m{ (const uint8_t*)s.data(), (const uint8_t*)s.data() + s.size() }, x{}, y{}, z{}; int f, t; uint64_t n;
    while (m.next(f, t, x, n)) { if (f != 2 || t != 2) continue; Train a; std::string route; Pb w{}; while (x.next(f, t, y, n)) { if (f == 1 && t == 2) a.id = y.str(); if (f != 4 || t != 2) continue; while (y.next(f, t, z, n)) { if (f == 5 && t == 0) a.t = (double)n; if (t != 2) continue; int g, h; uint64_t q; int at = f; while (z.next(g, h, w, q)) { if (at == 1 && g == 5 && h == 2) route = w.str(); if (at == 2 && h == 5) { float k = asFloat(q); if (g == 1) a.lat = k; else if (g == 2) a.lon = k; else if (g == 3) a.heading = k; else if (g == 5) a.speed = k * 3.6f; } if (at == 8 && g == 1 && h == 2) a.status = W(w.str()); } } }
        if (!rail.empty() && !rail.count(route.substr(0, 3))) continue; size_t c = route.rfind(':'); a.name = W(c == std::string::npos ? route : route.substr(c + 1)); if (a.lat || a.lon) v.push_back(a); }
    return v;
}
static float compass(const std::string& s) { static const char* k[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" }; for (int i = 0; i < 8; i++) if (s == k[i]) return i * 45.f; return -1; }
static bool loadTrains(std::wstring& note) {
    static std::map<int, std::vector<Train>> got; static double at[5] = {}; static bool good[5] = {}; static const double every[] = { 15, 20, 60, 20, 30 }; double now = nowSec(); if (!trainsWanted) { note = L"待機 (列車表示で起動)"; return true; } bool any = false;
    for (int k = 0; k < 5; k++) { if (now - at[k] < (good[k] ? every[k] : 60)) continue; at[k] = now; any = true; std::vector<Train> v; Json j; bool ok = false;
        if (k == 0 && (ok = getJson("https://rata.digitraffic.fi/api/v1/train-locations/latest/", j))) for (auto& x : j.a) { Train t; t.id = "fi" + std::to_string((int)x["trainNumber"].num()); t.name = fmt(TR(L"列車 %d"), (int)x["trainNumber"].num()); t.lon = (float)x["location"]["coordinates"][0].num(); t.lat = (float)x["location"]["coordinates"][1].num(); t.speed = (float)x["speed"].num(); t.t = parseTime(x["timestamp"].s); t.source = L"Digitraffic (Fintraffic)"; v.push_back(t); }
        if (k == 1) { HttpResult r = httpGet("https://api.entur.io/realtime/v1/gtfs-rt/vehicle-positions"); ok = r.ok(); if (ok) v = parseGtfsRt(r.body, { "VYG", "FLT", "GOA", "SJN", "FLB", "BNR" }); for (auto& t : v) { t.id = "no" + t.id; t.source = L"Entur (NLOD)"; } }
        if (k == 2 && (ok = getJson("https://api.amtraker.com/v3/trains", j))) for (auto& o : j.o) for (auto& x : o.second.a) { Train t; t.id = "us" + x["trainID"].s; t.name = W(x["routeName"].s + " " + x["trainNum"].s); t.from = W(x["origName"].s); t.to = W(x["destName"].s); t.lat = (float)x["lat"].num(); t.lon = (float)x["lon"].num(); t.speed = (float)(x["velocity"].num() * 1.609344); t.heading = compass(x["heading"].s); t.status = W(x["eventName"].s); t.t = parseTime(x["lastValTS"].s); t.source = L"Amtrak (amtraker.com)"; v.push_back(t); }
        if (k == 3 && (ok = getJson("https://api-v3.mbta.com/vehicles?filter[route_type]=0,1,2", j))) for (auto& x : j["data"].a) { auto& a = x["attributes"]; Train t; t.id = "bo" + x["id"].s; t.name = W(x["relationships"]["route"]["data"]["id"].s + " " + a["label"].s); t.lat = (float)a["latitude"].num(); t.lon = (float)a["longitude"].num(); t.heading = a["bearing"].isNull() ? -1.f : (float)a["bearing"].num(); t.speed = (float)(a["speed"].num() * 3.6); t.t = parseTime(a["updated_at"].s); t.source = L"MBTA (Boston)"; v.push_back(t); }
        if (k == 4) { HttpResult r = httpGet("http://api.irishrail.ie/realtime/realtime.asmx/getCurrentTrainsXML"); ok = r.ok() && r.body.find("<objTrainPositions") != std::string::npos; if (ok) xmlEach(r.body, "objTrainPositions", [&](const std::string& b) { if (xmlTag(b, "TrainStatus") != "R") return; Train t; t.id = "ie" + trim(xmlTag(b, "TrainCode")); t.lat = (float)atof(xmlTag(b, "TrainLatitude").c_str()); t.lon = (float)atof(xmlTag(b, "TrainLongitude").c_str()); std::string m = xmlTag(b, "PublicMessage"); size_t p = m.find("\\n"), q = p == std::string::npos ? p : m.find("\\n", p + 2); t.name = W(trim(xmlTag(b, "TrainCode"))); if (p != std::string::npos) t.status = W(m.substr(p + 2, q == std::string::npos ? q : q - p - 2)); t.to = W(xmlTag(b, "Direction")); if (t.to.rfind(L"To ", 0) == 0) t.to = t.to.substr(3); t.speed = -1; t.t = nowSec(); t.source = L"Irish Rail"; v.push_back(t); }); }
        good[k] = ok; if (ok) { std::erase_if(v, [&](auto& t) { return (!t.lat && !t.lon) || (t.t > 0 && now - t.t > 1800); }); got[k] = std::move(v); } }
    int n = 0; for (bool g : good) n += g; std::vector<Train> all; for (auto& g : got) all.insert(all.end(), g.second.begin(), g.second.end()); note = rawFmt(L"%d 本 / %d 地域", (int)all.size(), n); if (any) trains.set(std::move(all)); return n > 0;
}

// ---------------------------------------------------------------- 船舶 (ノルウェー沿岸管理局の AIS)
std::vector<Ship> parseNorway(const std::string& s, double now) {
    std::vector<Ship> v; Json j; if (!Json::parse(s, j)) return v;
    for (auto& f : j["features"].a) { auto& p = f["properties"]; auto& c = f["geometry"]["coordinates"].a; if (c.empty()) continue; Ship q; q.mmsi = (int)p["mmsi"].num(); q.lon = (float)c.back()[0].num(); q.lat = (float)c.back()[1].num(); q.sog = p["speed"].num() >= 102 ? 0 : (float)p["speed"].num(); q.cog = p["cog"].num() >= 360 ? 0 : (float)p["cog"].num(); q.type = (int)p["ship_type"].num(); q.name = W(trim(p["ship_name"].s)); q.dest = W(trim(p["destination"].s)); q.t = parseTime(p["date_time_utc"].s + "Z"); if (q.mmsi > 0 && (q.lat || q.lon) && now - q.t < 3600) v.push_back(q); }
    return v;
}
static bool loadNorway(std::wstring& note) {
    static double got = 0; if (!shipsWanted) { note = L"待機 (船舶表示で起動)"; return true; }
    if (nowSec() - got > 150) { HttpResult r = httpGet("https://kystdatahuset.no/ws/api/ais/realtime/geojson", "", 60000); auto v = parseNorway(r.body, nowSec()); if (!r.ok() || v.empty()) { note = netNote(r.status); return false; } got = nowSec(); shipsNorth.set(std::move(v)); } note = rawFmt(L"%d 隻 (ノルウェー沿岸)", (int)shipsNorth.get()->size()); return true;
}

// ---------------------------------------------------------------- 軍事施設 (OpenStreetMap と Wikidata に公開されているものだけ)
Snap<std::vector<Base>> bases; std::atomic<bool> basesWanted{ false };
static std::string operatorIso(const std::string& s) {      // 運用者の名前から国が明らかなものだけ
    static const std::pair<const char*, const char*> k[] = { { "United States", "US" }, { "US Army", "US" }, { "US Navy", "US" }, { "US Air Force", "US" }, { "U.S. ", "US" }, { "USAF", "US" }, { "British Army", "GB" }, { "British Forces", "GB" }, { "Ministry of Defence (UK)", "GB" }, { "Российск", "RU" }, { "Russian", "RU" } };
    for (auto& p : k) if (s.find(p.first) != std::string::npos) return p.second; return s == "Royal Air Force" || s == "Royal Navy" ? "GB" : "";
}
std::vector<Base> parseBases(const std::string& osm, const std::string& wikidata, const World& w, const std::string& list) {
    std::vector<Base> v; std::unordered_map<std::string, size_t> byWiki; std::map<std::pair<int, int>, std::vector<size_t>> grid; Json j;
    auto cell = [](double la, double lo) { return std::pair((int)std::floor(la * 20), (int)std::floor(lo * 20)); };
    auto near_ = [&](const Base& b, auto same) -> Base* { auto c = cell(b.lat, b.lon); for (int y = -1; y <= 1; y++) for (int x = -2; x <= 2; x++) if (auto i = grid.find({ c.first + y, c.second + x }); i != grid.end()) for (size_t k : i->second) if (same(v[k], groundKm(b.lat, b.lon, v[k].lat, v[k].lon))) return &v[k]; return nullptr; };
    auto add = [&](Base&& b) { if (!b.wiki.empty()) byWiki[b.wiki] = v.size(); grid[cell(b.lat, b.lon)].push_back(v.size()); v.push_back(std::move(b)); };
    auto valid = [](const Base& b) { return std::isfinite(b.lat) && std::isfinite(b.lon) && fabsf(b.lat) <= 90 && fabsf(b.lon) <= 180 && (b.lat || b.lon); };
    if (Json::parse(osm, j)) for (auto& e : j["elements"].a) {
        auto& t = e["tags"]; auto& m = t["military"].s; if (m != "base" && m != "airfield" && m != "naval_base") continue; bool gone = false; for (const char* k : { "disused", "abandoned", "ruins" }) gone |= !t[k].s.empty() && t[k].s != "no"; if (gone || !t["end_date"].s.empty() || t["historic"].s == "ruins") continue;
        Base b; b.osm = true; b.name = W(trim(t["name"].s)); b.nameEn = W(trim(t["name:en"].s)); b.nameJa = W(trim(t["name:ja"].s)); std::wstring n = lower(b.name + L" " + b.nameEn); for (const wchar_t* k : { L"abandoned", L"disused", L"(closed)", L"former ", L"заброш", L"бывш", L"ehemalig", L"(historic" }) gone |= n.find(k) != std::wstring::npos; for (const wchar_t* k : { L"uscgc ", L"noaa r/v " }) gone |= n.rfind(k, 0) == 0; if (gone) continue;      // 船そのものが基地として登録されていることがある
        auto& q = e["lat"].isNull() ? e["center"] : e; b.lat = (float)q["lat"].num(NAN); b.lon = (float)q["lon"].num(NAN); if (!valid(b)) continue; b.id = e["type"].s.substr(0, 1) + std::to_string((long long)e["id"].num()); b.wiki = t["wikidata"].s; if (b.wiki.size() < 2 || b.wiki[0] != 'Q' || b.wiki.find_first_not_of("0123456789", 1) != std::string::npos) b.wiki.clear();
        auto& sv = t["military_service"].s; b.kind = m == "airfield" || sv == "air_force" ? 1 : m == "naval_base" || sv == "navy" ? 2 : sv == "rocket_force" ? 4 : 0; b.by = W(trim(t["operator"].s)); b.op = operatorIso(t["operator"].s);
        if (!b.wiki.empty() && byWiki.count(b.wiki)) continue; if (!b.name.empty() && near_(b, [&](const Base& o, double km) { return km < 3 && o.name == b.name; })) continue;      // 同じ施設が点と面で二重に登録されていることがある
        add(std::move(b)); }
    // 別の種類としても登録されているが、大半が廃止済み・警察・軍以外のもの。OpenStreetMap にもあるときだけ残す
    static const std::set<std::string> old{ "Q7373622", "Q1428515", "Q452020", "Q71754457", "Q7374547", "Q116257904", "Q142174816", "Q142175685", "Q130008763", "Q83554028", "Q5645932", "Q134318865", "Q1308509", "Q7708182", "Q57178953", "Q137258496", "Q137673059" };
    static const std::map<std::string, int> kind{ { "Q695850", 1 }, { "Q1593547", 1 }, { "Q1324633", 2 }, { "Q7619063", 2 }, { "Q331367", 2 }, { "Q141816817", 2 }, { "Q55624858", 2 }, { "Q1745026", 2 }, { "Q4057902", 2 }, { "Q6981985", 2 }, { "Q129004351", 2 }, { "Q131263", 3 }, { "Q11744200", 3 }, { "Q88556", 3 }, { "Q133288241", 4 }, { "Q6646468", 4 }, { "Q21193688", 4 } };
    j = Json(); if (Json::parse(wikidata, j)) for (auto& r : j["results"]["bindings"].a) {
        Base b; auto& u = r["i"]["value"].s; size_t p = u.rfind('/'); if (p == std::string::npos) continue; b.wiki = u.substr(p + 1); double la, lo; if (sscanf_s(r["pt"]["value"].s.c_str(), "Point(%lf %lf)", &lo, &la) != 2) continue; b.lat = (float)la; b.lon = (float)lo; if (!valid(b)) continue;
        bool weak = false; std::string ts = r["ts"]["value"].s + " ", q; for (char c : ts) if (c != ' ') q += c; else { weak |= old.count(q) > 0; if (auto i = kind.find(q); i != kind.end()) b.kind = !b.kind || b.kind == 3 ? i->second : b.kind == 1 && i->second == 2 ? 2 : b.kind; q.clear(); }
        auto cc = [](std::string s) { return s == "SU" ? std::string("RU") : s == "DD" ? std::string("DE") : s; }; b.iso = cc(r["c"]["value"].s); b.op = cc(r["o"]["value"].s); b.nameEn = W(r["e"]["value"].s); b.nameJa = W(r["j"]["value"].s); b.name = W(r["m"]["value"].s); if (b.name.empty()) b.name = b.nameEn.empty() ? b.nameJa : b.nameEn;
        auto into = [&](Base& o) { if (o.wiki.empty()) o.wiki = b.wiki; if (o.iso.empty()) o.iso = b.iso; if (o.op.empty()) o.op = b.op; if (o.name.empty()) o.name = b.name; if (o.nameEn.empty()) o.nameEn = b.nameEn; if (o.nameJa.empty()) o.nameJa = b.nameJa; if (!o.kind) o.kind = b.kind; };
        if (auto i = byWiki.find(b.wiki); i != byWiki.end()) { into(v[i->second]); continue; } if (weak || b.name.empty()) continue;
        if (Base* o = near_(b, [&](const Base& o, double km) { return o.osm && o.wiki.empty() && (km < 1 && (o.kind == b.kind || o.name.empty()) || km < 4 && !o.name.empty() && (o.name == b.name || (!o.nameEn.empty() && o.nameEn == b.nameEn))); })) { into(*o); byWiki[b.wiki] = o - v.data(); continue; }
        b.id = b.wiki; add(std::move(b)); }
    // 手元の一覧。公開データにある施設なら情報を足し、なければ新しく加える
    for (size_t a = 0; a < list.size();) {
        size_t e = std::min(list.find('\n', a), list.size()); std::string s = trim(list.substr(a, e - a)); a = e + 1; if (s.empty() || s[0] == '#') continue; std::vector<std::string> f; for (size_t i = 0;;) { size_t k = s.find('|', i); f.push_back(s.substr(i, k == std::string::npos ? k : k - i)); if (k == std::string::npos) break; i = k + 1; } if (f.size() != 10 || f[2].empty() || f[6].empty()) continue;
        Base b; b.op = f[0]; b.iso = f[0]; b.kind = std::clamp(atoi(f[1].c_str()), 0, 8); b.nameJa = b.alias = W(f[2]); b.name = b.nameEn = W(f[3]); b.lat = (float)atof(f[4].c_str()); b.lon = (float)atof(f[5].c_str()); b.conf = f[6][0]; b.checked = f[7] == "P"; b.closed = f[8] == "x"; b.wiki = f[9]; b.listed = true; b.id = "s:" + f[3]; if (!valid(b)) continue;
        Base* o = nullptr; if (auto i = byWiki.find(b.wiki); !b.wiki.empty() && i != byWiki.end()) o = &v[i->second]; else if (b.kind < 5) { double best = 4; auto c = cell(b.lat, b.lon); for (int y = -1; y <= 1; y++) for (int x = -3; x <= 3; x++) if (auto g = grid.find({ c.first + y, c.second + x }); g != grid.end()) for (size_t k : g->second) { auto& q = v[k]; double km = groundKm(b.lat, b.lon, q.lat, q.lon); if (q.kind == b.kind && q.id[0] != 's' && !q.name.empty() && km < best) { best = km; o = &q; } } }
        if (!o) { add(std::move(b)); continue; } if (o->op.empty()) o->op = b.op; if (o->nameJa.empty()) o->nameJa = b.nameJa; if (o->nameEn.empty()) o->nameEn = b.nameEn; o->alias += (o->alias.empty() ? L"" : L"、") + b.alias; if (b.kind >= 5 && (o->kind == 0 || o->kind == 3)) o->kind = b.kind; o->closed |= b.closed; if (!o->listed || o->conf == '-') o->conf = b.conf; o->listed = o->checked = true; }      // 公開データの位置を使うので照合済み
    for (auto& b : v) if (auto* c = w.at(b.lat, b.lon)) b.iso = c->iso2; std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { auto rank = [](const Base& x) { return x.name.empty() ? 4 : x.listed ? 0 : x.osm && !x.wiki.empty() ? 1 : x.osm ? 2 : 3; }; return rank(a) < rank(b); }); return v;      // 両方に載っている、よく知られた施設を先に
}
static std::string siteList() { if (HRSRC r = FindResourceW(nullptr, L"SITELIST", RT_RCDATA)) if (HGLOBAL g = LoadResource(nullptr, r)) return std::string((const char*)LockResource(g), SizeofResource(nullptr, r)); return {}; }
static bool loadBases(std::wstring& note) {
    static double got = 0, tried = 0; static std::wstring last; static bool good = false; double now = nowSec(); if (!basesWanted) { note = L"待機 (軍事施設の表示で起動)"; return true; } if ((got && now - got < 7 * 86400) || now - tried < 600) { note = last; return good; }
    auto w = world.get(); if (w->list.empty()) { note = L"接続中…"; return true; } tried = now;
    std::string osm, wd; bool a = cachedGet("https://overpass-api.de/api/interpreter?data=" + urlEncode("[out:json][timeout:80];nwr[\"military\"~\"^(base|airfield|naval_base)$\"];out tags center qt;"), "bases_osm.json", 30 * 86400, osm) && osm.find("\"remark\"") == std::string::npos;
    bool b = cachedGet("https://query.wikidata.org/sparql?format=json&query=" + urlEncode("SELECT ?i (SAMPLE(?p) AS ?pt) (GROUP_CONCAT(DISTINCT STRAFTER(STR(?t),\"entity/\");separator=\" \") AS ?ts) (SAMPLE(?cc) AS ?c) (SAMPLE(?oc) AS ?o) (SAMPLE(?en) AS ?e) (SAMPLE(?ja) AS ?j) (SAMPLE(?lo) AS ?m) WHERE { hint:Query hint:optimizer \"None\". ?t wdt:P279* wd:Q245016. ?i wdt:P31 ?t; wdt:P625 ?p. MINUS{?t wdt:P279* wd:Q83554028} FILTER NOT EXISTS{?i wdt:P576 []} FILTER NOT EXISTS{?i wdt:P3999 []} FILTER NOT EXISTS{?i wdt:P582 []} "
        "OPTIONAL{?i wdt:P17/wdt:P297 ?cc} OPTIONAL{?i wdt:P137/wdt:P17/wdt:P297 ?oc} OPTIONAL{?i rdfs:label ?en FILTER(LANG(?en)=\"en\")} OPTIONAL{?i rdfs:label ?ja FILTER(LANG(?ja)=\"ja\")} OPTIONAL{?i rdfs:label ?lo FILTER(LANG(?lo) IN (\"mul\",\"de\",\"fr\",\"ru\",\"zh\",\"es\",\"pl\",\"it\",\"tr\",\"uk\",\"cs\",\"ko\",\"pt\",\"ar\",\"fa\",\"nl\",\"sv\"))} } GROUP BY ?i"), "bases_wd.json", 30 * 86400, wd);
    auto whole = [](const std::string& s) { size_t e = s.find_last_not_of(" \r\n\t"); return e != std::string::npos && s[e] == '}'; }; if (!a || !whole(osm)) { a = false; DeleteFileW((dataDir() + L"\\cache\\bases_osm.json").c_str()); } if (!b || !whole(wd)) { b = false; DeleteFileW((dataDir() + L"\\cache\\bases_wd.json").c_str()); }      // 途中で切れた応答を保存したままにしない
    auto v = parseBases(osm, wd, *w, siteList()); int n = (int)v.size(); if (!n) { note = last = L"取得失敗"; return good = false; } good = a && b; if (good) got = now; std::set<std::string> c; for (auto& x : v) if (!x.iso.empty()) c.insert(x.iso); note = last = good ? rawFmt(L"%d 件 / %d の国・地域", n, (int)c.size()) : rawFmt(L"%d 件 (一部だけ受信)", n); bases.set(std::move(v)); return good;
}

// ---------------------------------------------------------------- 為替・調べもの・音楽
static bool loadRates(std::wstring& note) {
    Json j; if (!cachedJson("https://open.er-api.com/v6/latest/USD", "rates.json", 6 * 3600, j)) { note = L"取得失敗"; return false; } std::map<std::string, double> m; for (auto& p : j["rates"].o) if (p.second.num() > 0) m[p.first] = p.second.num(); note = rawFmt(L"%d 通貨", (int)m.size()); bool ok = m.size() > 20; rates.set(std::move(m)); return ok;
}
std::shared_ptr<const std::vector<WikiPage>> wiki(const std::string& q, const std::string& lang, bool& busy) {
    static Lazy<std::vector<WikiPage>> z; auto r = z.get(lang + "|" + q, 3600, [q, lang](std::vector<WikiPage>& o) { Json j; if (!getJson("https://" + lang + ".wikipedia.org/w/api.php?action=query&format=json&generator=search&gsrlimit=10&prop=extracts%7Cpageimages%7Cinfo%7Ccoordinates&exintro=1&explaintext=1&exchars=420&exlimit=10&piprop=thumbnail&pithumbsize=240&inprop=url&gsrsearch=" + urlEncode(q), j)) return false; std::vector<std::pair<int, WikiPage>> v;
        for (auto& p : j["query"]["pages"].o) { auto& x = p.second; WikiPage w{ W(x["title"].s), W(x["extract"].s), x["thumbnail"]["source"].s, x["fullurl"].s }; if (!x["coordinates"].a.empty()) { w.lat = (float)x["coordinates"][0]["lat"].num(); w.lon = (float)x["coordinates"][0]["lon"].num(); w.place = true; } v.push_back({ (int)x["index"].num(), w }); } std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first < b.first; }); for (auto& x : v) o.push_back(x.second); return true; });
    busy = r.busy; return r.v;
}
static Track audius(const Json& s) { return { TrackKind::Full, W(s["title"].s), W(s["user"]["name"].s), W(s["genre"].s), s["artwork"]["150x150"].s, "https://api.audius.co/v1/tracks/" + s["id"].s + "/stream?app_name=WorldMonitor", s["id"].s, "https://audius.co" + s["permalink"].s, (int)s["duration"].num() }; }
std::shared_ptr<const std::vector<Track>> trending(const std::string& genre, bool& busy) {
    static Lazy<std::vector<Track>> z; auto r = z.get(genre, 3600, [genre](std::vector<Track>& o) { Json j; if (!getJson("https://api.audius.co/v1/tracks/trending?app_name=WorldMonitor&limit=100" + (genre.empty() ? std::string() : "&genre=" + urlEncode(genre)), j)) return false; for (auto& s : j["data"].a) if (s["access"]["stream"].isNull() || s["access"]["stream"].truthy()) o.push_back(audius(s)); return !o.empty(); }); busy = r.busy; return r.v;
}
std::vector<Track> searchMixter(const std::string& q) {
    std::vector<Track> v; Json j; if (!getJson("https://ccmixter.org/api/query?f=json&limit=30&search_type=all&search=" + urlEncode(q), j)) return v;
    for (auto& s : j.a) for (auto& f : s["files"].a) { auto& u = f["download_url"].s; if (u.size() < 5 || u.compare(u.size() - 4, 4, ".mp3") || u.rfind("https://", 0) != 0) continue; int m = 0, c = 0; sscanf_s(f["file_format_info"]["ps"].s.c_str(), "%d:%d", &m, &c); v.push_back({ TrackKind::Full, W(xmlText(s["upload_name"].s)), W(xmlText(s["user_real_name"].s.empty() ? s["user_name"].s : s["user_real_name"].s)), L"ccMixter  " + W(s["license_name"].s), {}, u, {}, s["file_page_url"].s, m * 60 + c }); break; }
    return v;
}

void startMore() {
    loop(L"小惑星・彗星 (JPL)", 6 * 3600, loadSmall);
    loop(L"台風 (GDACS)", 1800, loadStorms);
    loop(L"火山灰・噴火 (SIGMET)", 900, loadAsh);
    loop(L"列車の位置", 5, loadTrains);
    loop(L"船舶 (ノルウェー)", 5, loadNorway);
    loop(L"軍事施設 (OSM・Wikidata)", 3, loadBases);
    loop(L"為替レート", 6 * 3600, loadRates);
}
}
