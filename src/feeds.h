// 全データ源の取得と保持。UIは Snap/Lazy 経由の読み取りだけを行う。
#pragma once
#include "common.h"
#include "solar.h"
#include <deque>
#include <set>

struct Ring { std::vector<std::pair<float, float>> p; float x0, y0, x1, y1; };   // (lon, lat)
struct Country {
    std::string iso2, iso3;
    std::wstring nameJa, nameEn, region, capital;
    float lat = 0, lon = 0, labelLat = 0, labelLon = 0;     // 首都 / ラベル位置
    double pop = 0, popBase = 0, growth = 0, birth = 0, death = 0; int popYear = 0;
    std::vector<Ring> rings;
    double popNow(double t) const;
};
struct World {
    std::vector<Country> list;                               // 日本語名順
    std::unordered_map<std::string, int> byIso;
    Country total;                                           // 世界全体
    const Country* find(const std::string& iso) const { auto i = byIso.find(iso); return i == byIso.end() ? nullptr : &list[i->second]; }
    const Country* at(double lat, double lon) const;
};
struct Leader { std::wstring head, gov, form; };             // 元首 / 政府の長 / 政体
struct News { std::wstring title, source; std::string link; double time = 0; };
struct Plane {
    std::string hex, squawk, category; std::wstring callsign, country, type, reg, desc, owner, key;   // key = 検索用の小文字連結
    float lat = 0, lon = 0, alt = 0, speed = 0, track = 0, vrate = 0, turn = 0; bool ground = false, military = false; double t = 0;   // t = 位置を実測した時刻
    bool emergency() const { return squawk == "7700" || squawk == "7600" || squawk == "7500"; }
};
struct Airport { std::wstring name, city; std::string iata, icao; float lat = 0, lon = 0; bool large = false; };
struct Route { std::wstring airline; Airport from, to; bool known = false; };
struct Photo { std::string image, link; std::wstring by; };
struct Ship { int mmsi = 0, type = 0; std::wstring name, dest; float lat = 0, lon = 0, sog = 0, cog = 0; double t = 0; };
struct JpQuake { std::wstring place; int scale = 0; float lat = 0, lon = 0, mag = 0, depth = 0; double t = 0; std::wstring tsunami; };
struct Hazard { std::string kind, link; std::wstring title; float lat = 0, lon = 0; double t = 0; std::string id; };
struct Aurora { float lat = 0, lon = 0, p = 0; };             // p = 見える確率[%]
struct Warning { std::wstring text; double t = 0; };         // 緊急地震速報・津波・大きな地震
struct SpaceWx { std::vector<float> kp; float wind = 0; std::wstring flare, flareMax; double t = 0; };
struct Launch { std::wstring name, status, pad; double t = 0; };
struct Pass { double rise = 0, peak = 0, set = 0; float elev = 0, azRise = 0, azSet = 0; bool visible = false; };
struct Vuln { std::wstring date, vendor, name; std::string cve; bool ransom = false; };
struct Cable { std::wstring name; uint32_t color = 0; float lat = 0, lon = 0; std::vector<std::vector<std::pair<float, float>>> parts; };
struct Sat { std::wstring name; int id = 0, kind = 0; Sgp4 orbit; std::wstring intl; };
struct SatState { float p[3], v[3]; bool ok; };              // 描画座標系(地球半径=1), 毎秒
struct SatFrame { double t = 0; std::vector<SatState> s; std::shared_ptr<const std::vector<Sat>> sats; };
struct Cam { std::wstring name, source; std::string id, image, stream; float lat = 0, lon = 0;       // stream: HLS / mjpeg+URL / cars:州:番号:視点
    bool clip() const { return stream.size() > 4 && stream.compare(stream.size() - 4, 4, ".mp4") == 0; } };       // 生中継ではなく数秒の録画
struct Quake { std::wstring place; float lat, lon, depth, mag; double t; std::string url; };
struct Weather { float temp = 0, humidity = 0, wind = 0; int code = 0; };
struct Forecast { std::vector<float> hourly, tmax, tmin, rain; std::vector<int> code; std::vector<std::wstring> day; double now = 0; };
struct Coin { std::string sym; std::wstring name; double price = 0, pct = 0, high = 0, low = 0, vol = 0, t = 0; int dir = 0; std::vector<float> hist; };
struct Candle { double t; float o, h, l, c, v; };
struct Channel { std::wstring name, category, quality; std::vector<std::string> urls; std::string site; bool official = false; };   // urls は優先順
struct TvShow { std::wstring time, channel, title, episode; };
struct Song { std::wstring title, artist, genre; std::string art, url, id; };
struct Radio { std::wstring name, tags, codec; std::string url; };
struct Approach { std::string des; std::wstring name; int id = 0; double t = 0, km = 0, kmMin = 0, speed = 0, h = 99, meters = 0; bool measured = false; };     // 地球に近づく小惑星。id = 位置を示せるときの番号
struct StormPoint { float lat = 0, lon = 0; double t = 0; bool forecast = false; };
struct StormZone { std::vector<std::pair<float, float>> ring; int level = 0; double t = 0; };      // 強風域 level 0: 60km/h以上 1: 90 2: 120
struct Storm { std::string id, link; std::wstring name, alert, area; float lat = 0, lon = 0, wind = 0; double last = 0; std::vector<StormPoint> points; std::vector<std::vector<std::pair<float, float>>> track; std::vector<std::pair<float, float>> cone; std::vector<StormZone> zones; };
struct Ash { std::wstring id, name, fir; std::string dir; int topFt = 0, speedKt = 0; double t0 = 0, t1 = 0; float lat = 0, lon = 0; std::vector<std::pair<float, float>> ring; };      // ring は (経度, 緯度)
struct Volcano { std::wstring name, level; std::string color, link; float lat = 0, lon = 0; double t = 0; };
struct Train { std::string id; std::wstring name, from, to, status, source; float lat = 0, lon = 0, speed = 0, heading = -1; double t = 0; };      // speed[km/h]と heading は不明なら負
// 公開の地図と百科事典に載っている軍事施設。kind 0 陸上 1 航空 2 海軍 3 兵舎 4 レーダー・ミサイル 5 司令部 6 核・研究 7 試験場 8 情報・地下。op = 運用する国(分かるときだけ)。osm = OpenStreetMap に今ある
// listed = src\sites.txt にもある。そのとき conf = 一覧にある確度(A B C、- は記載なし)、checked = 位置を公開情報と照合済み、closed = 閉鎖・跡地、alias = 一覧での日本語名
struct Base { std::string id, iso, op, wiki; std::wstring name, nameEn, nameJa, by, alias; int kind = 0; float lat = 0, lon = 0; bool osm = false, listed = false, checked = false, closed = false; char conf = 0;
    bool sure() const { return !closed && (osm || conf == 'A' || (conf == '-' && checked)); } };
struct WikiPage { std::wstring title, text; std::string image, url; float lat = 0, lon = 0; bool place = false; };
struct Status { std::wstring name, note; double t = 0; int state = 0; };   // state 0待機 1正常 2異常

struct AiModel { std::wstring name, org, country, access; std::string date; float score = 0, lo = 0, hi = 0; double in = -1, out = -1; int ctx = 0; float arena = 0; int rank = 0; };   // 料金は100万トークンあたりのドル
struct ArenaRow { std::wstring name, org; bool open = false; float rating = 0, lo = 0, hi = 0; int rank = 0, votes = 0; std::string date; };
enum class TrackKind { Preview, Full, Archive, Radio };         // Archive は再生時に音声ファイルを調べる
struct Track { TrackKind kind; std::wstring title, artist, album; std::string art, url, id, page; int sec = 0; };
struct Air { int aqi = -1; float pm = 0, uv = 0; };

enum class Watch { X, TikTok, Discord, Keyword };
struct WatchItem { Watch kind; std::wstring value, status; std::wstring line2; std::string image, link; bool err = false; };
struct Post { Watch from; std::wstring author, text, where; double t = 0; std::string link, id; bool alert = false; };
struct Social { std::vector<WatchItem> items; std::deque<Post> posts; int alerts = 0; };

namespace feeds {
extern Snap<World> world;
extern Snap<std::map<std::string, Leader>> leaders;
extern Snap<std::vector<News>> worldNews;
extern Snap<std::vector<Plane>> planes;
extern Snap<SatFrame> sats;
extern Snap<std::vector<Cam>> cams;
extern Snap<std::vector<Quake>> quakes;
extern Snap<std::map<std::string, Weather>> weather;
extern Snap<std::vector<Coin>> coins;
extern Snap<std::map<std::string, std::vector<Channel>>> tv;
extern Snap<Social> social;
extern std::atomic<double> usdJpy;
extern Snap<std::vector<Airport>> airports;
extern Snap<std::vector<Ship>> ships;
extern Snap<std::vector<JpQuake>> jpQuakes;
extern Snap<std::vector<Hazard>> hazards;
extern Snap<Warning> warning;
extern Snap<SpaceWx> spaceWx;
extern Snap<std::vector<Launch>> launches;
extern Snap<std::vector<Vuln>> vulns;
extern Snap<std::vector<Cable>> cables;
extern Snap<std::vector<int>> fearGreed;                 // 新しい順
extern Snap<double> radarTime;
extern Snap<std::vector<AiModel>> aiModels;             // 能力指数の高い順
extern Snap<std::map<std::string, Air>> air;
extern Snap<std::vector<Aurora>> aurora;
extern std::atomic<bool> radarWanted, shipsWanted, auroraWanted, spaceWanted;
extern Snap<solar::Ephem> ephem;                        // 天体と探査機の位置(これから数日分)
std::vector<Hazard> parseHazards(const std::string& json);
std::vector<Aurora> parseAurora(const std::string& json);
// feeds_more.cpp
extern Snap<std::vector<solar::SmallBody>> smallBodies;       // 彗星、続けて小惑星
extern Snap<std::vector<Approach>> approaches;          // 接近する順
extern Snap<std::vector<Storm>> storms;
extern Snap<std::vector<Ash>> ashes;
extern Snap<std::vector<Volcano>> volcanoes;
extern Snap<std::vector<Train>> trains;
extern Snap<std::vector<Ship>> shipsNorth;
extern Snap<std::map<std::string, double>> rates;       // 1米ドルあたり
extern std::atomic<bool> trainsWanted, basesWanted;
extern Snap<std::vector<Base>> bases;
std::vector<Base> parseBases(const std::string& osm, const std::string& wikidata, const World& w, const std::string& list = "");      // list = src\sites.txt の内容
std::vector<Approach> parseApproaches(const std::string& json);
bool parseSmallBody(const std::string& json, solar::SmallBody& b);
std::vector<solar::SmallBody> parseComets(const std::string& json);
bool parseStorm(const std::string& json, Storm& s);
std::vector<Ash> parseAsh(const std::string& json, double now);
std::vector<Train> parseGtfsRt(const std::string& data, const std::set<std::string>& rail);      // rail: 路線番号の先頭3文字。空ならすべて
std::vector<Ship> parseNorway(const std::string& json, double now);
std::shared_ptr<const std::vector<WikiPage>> wiki(const std::string& q, const std::string& lang, bool& busy);
std::shared_ptr<const std::vector<Track>> trending(const std::string& genre, bool& busy);      // 最後まで聴ける人気曲
std::vector<Track> searchMixter(const std::string& q);  // ブロックする

struct Texture { int w = 0, h = 0; std::vector<uint32_t> px; };   // BGRA
struct Patch { Texture tex; float lon0, lat0, lonSpan, latSpan; };
// メインスレッドが受け取ってGPUへ転送する
extern Snap<std::shared_ptr<Texture>> texDay, texNight, texLive, texRain;
constexpr int kBodyTex = solar::BodyCount + 1;          // 最後は土星の環
extern Snap<std::shared_ptr<Texture>> texBody[kBodyTex];
extern Snap<std::shared_ptr<std::vector<float>>> texHeight;       // 2048x1024 [m]
extern Snap<std::shared_ptr<Patch>> texPatch;
extern const int kHgtW, kHgtH;
void requestPatch(float lat, float lon, float latSpan, bool live);
extern std::atomic<bool> liveWanted;

std::string resolveStream(const std::string& s);          // 実際の配信URL(通信あり)
bool decodeImage(const std::string& bytes, Texture& out, int maxDim = 0);

std::vector<Status> statuses();
std::shared_ptr<const std::vector<News>> countryNews(const Country& c, bool& busy);
std::shared_ptr<const std::vector<TvShow>> tvSchedule(const std::string& iso, bool& busy);
std::shared_ptr<const std::vector<Song>> songs(const std::string& iso, bool& busy);
std::shared_ptr<const std::vector<Radio>> radios(const std::string& iso, bool& busy);
std::shared_ptr<const Forecast> forecast(const Country& c, bool& busy);
std::shared_ptr<const std::vector<Candle>> candles(const std::string& sym, const std::string& interval, bool& busy);
std::string songPreview(const std::string& iso, const std::string& id);   // ブロックする

// 航空機: 画面に見えている範囲(中心と角半径[度])と追跡機を優先して受信する
void setPlaneFocus(bool on, float lat, float lon, float radiusDeg, const std::string& hex);
struct PlaneStats { int total = 0, live = 0; float fixesPerSec = 0; };     // live = 15秒以内に実測
PlaneStats planeStats();
std::shared_ptr<const Route> route(const std::string& callsign, bool& busy);
double groundKm(double lat1, double lon1, double lat2, double lon2);
bool routeFits(const Route& r, double lat, double lon);     // 便名から引いた路線が、機体の現在地と矛盾しないか
std::shared_ptr<const Photo> photo(const std::string& hex, bool& busy);
std::shared_ptr<const std::vector<Pass>> passes(const Sat& s, const Country& c, bool& busy);
std::vector<Pass> computePasses(const Sgp4& o, double lat, double lon, double from, double hours);
std::wstring hexCountry(const std::string& hex);

// AI・音楽
std::shared_ptr<const std::vector<ArenaRow>> arena(const std::string& category, bool& busy);
std::wstring aiBase(const std::wstring& name);                  // "GPT-6 (Max)" -> "gpt6"
std::vector<AiModel> parseEci(const std::string& csv);
std::shared_ptr<const std::vector<Track>> searchMusic(const std::string& q, const std::string& iso, bool& busy);
std::string archiveAudio(const std::string& id);                // ブロックする
void languageChanged();                                         // ニュースと指導者名を取り直す

// SNS監視
void addWatch(Watch k, const std::wstring& v);
void removeWatch(size_t i);
void clearAlerts();
void setSecret(const char* key, const std::wstring& v);     // DPAPIで暗号化して保存
bool hasSecret(const char* key);
bool testKeywordMatch(const std::wstring& text, const std::vector<std::wstring>& words);

void start();
bool loadTv(std::wstring& note);
std::vector<Sat> parseSatCsv(const std::string& csv);
}
extern const wchar_t* const kSatKinds[8];
