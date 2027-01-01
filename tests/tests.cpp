// 単体テスト。引数なし: オフライン検証 / --iss <unix時刻> <csv>: 指定時刻のISS位置を出力
#include "../src/calc.h"
#include "../src/feeds.h"
#include "../src/i18n.h"
#include "../src/json.h"
#include "../src/media.h"
#include "../src/net.h"
#include "../src/satmodel.h"
#include "../src/tiles.h"
#include <cstdio>

static int fails = 0, total = 0;
#define CHECK(c) do { total++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool nearly(double a, double b, double e) { return std::fabs(a - b) <= e; }

int main(int argc, char** argv) {
    if (argc == 4 && !strcmp(argv[1], "--iss")) {
        std::string b; if (!readFile(W(argv[3]), b)) return 2;
        double t = atof(argv[2]);
        for (auto& s : feeds::parseSatCsv(b)) if (s.id == 25544) { Vec3d r, v, e, ev; if (!s.orbit.at(t, r, v)) return 3; temeToEcef(t, r, v, e, ev); double la, lo, al; ecefToGeodetic(e, la, lo, al); printf("%.4f %.4f %.2f\n", la, lo, al); return 0; }
        return 4;
    }
    if (argc == 3 && !strcmp(argv[1], "--tv")) {     // 登録局から等間隔に抽出し、マニフェストが取得できる割合を調べる
        std::wstring note; if (!feeds::loadTv(note)) return 2;
        std::vector<Channel> all; for (auto& p : *feeds::tv.get()) for (auto& c : p.second) if (!c.urls.empty() && c.urls[0].find(".m3u8") != std::string::npos) all.push_back(c);
        int n = atoi(argv[2]); std::atomic<int> ok{ 0 }, off{ 0 }, offOk{ 0 }, done{ 0 };
        for (int i = 0; i < n; i++) post([&, i] { auto& c = all[all.size() * i / n]; auto r = httpGet(c.urls[0], "", 8000); bool good = r.ok() && r.body.find("#EXTM3U") != std::string::npos; ok += good; if (c.official) { off++; offOk += good; } done++; });
        for (int i = 0; i < 500 && done < n; i++) Sleep(100);
        int nOff = 0; for (auto& c : all) nOff += c.official;
        printf("streams %zu (official %d)  sampled %d  reachable %d  official %d/%d\n", all.size(), nOff, done.load(), ok.load(), offOk.load(), off.load()); fflush(stdout); ExitProcess(0);
    }
    if (argc == 3 && !strcmp(argv[1], "--get")) { auto r = httpGet(argv[2]); printf("status %d  bytes %zu  error %lu\n", r.status, r.body.size(), r.error); return !r.ok(); }
    Json j;
    std::string src = "{\"a\":[1,-2.5e3,\"x\\n\\" "u3042\\" "ud83d\\" "ude00\"],\"b\":{\"c\":true,\"d\":null},\"n\":\"12.5\"}";
    CHECK(Json::parse(src, j));
    CHECK(j["a"][(size_t)1].num() == -2500); CHECK(j["a"][(size_t)2].s == "x\n\xE3\x81\x82\xF0\x9F\x98\x80");
    CHECK(j["b"]["c"].truthy()); CHECK(j["b"]["d"].isNull()); CHECK(j["n"].num() == 12.5); CHECK(j["zz"]["y"][(size_t)3].num(7) == 7);
    for (const char* bad : { "", "{", "[1,", "{\"a\"}", "\"abc", "[1 2]", "tru", "1.2.3", "{} x", "\"\\u12\"" }) { Json k; CHECK(!Json::parse(bad, k)); }
    { Json k; CHECK(!Json::parse(std::string(100000, '['), k)); }      // 深い入れ子でスタックを溢れさせない

    CHECK(parseTime("Thu, 31 Dec 2026 03:55:37 GMT") == 1798689337); CHECK(parseTime("Thu, 31 Dec 2026 12:55:37 +0900") == 1798689337);
    CHECK(parseTime("2026-12-31T03:55:37Z") == 1798689337); CHECK(parseTime("2026-12-31T12:55:37.000+09:00") == 1798689337); CHECK(parseTime("junk") == 0);
    CHECK(commas(1234567) == L"1,234,567"); CHECK(commas(-1000) == L"-1,000"); CHECK(commas(999) == L"999");
    CHECK(urlEncode("a b&\xE3\x81\x82") == "a%20b%26%E3%81%82");
    CHECK(xmlText("<![CDATA[a<b]]>") == "a<b"); CHECK(xmlText("A&amp;B &#x3042; &bogus x") == "A&B \xE3\x81\x82 &bogus x");
    CHECK(xmlTag("<item><title a=\"1\">T</title></item>", "title") == "T"); int n = 0; xmlEach("<image-list><image><k>1</k></image><image><k>2</k></image></image-list>", "image", [&](const std::string& s) { n += atoi(xmlTag(s, "k").c_str()); }); CHECK(n == 3);

    // Vallado "Revisiting Spacetrack Report #3" の検証用衛星 00005 (WGS72)
    Sgp4 s; CHECK(s.init(0, 10.82419157, 0.1859667, 34.2682, 348.7242, 331.7664, 19.3264, 0.28098e-4)); Vec3d r, v;
    CHECK(s.at(0, r, v)); CHECK(nearly(r.x, 7022.46529266, 0.01) && nearly(r.y, -1400.08296755, 0.01) && nearly(r.z, 0.03995155, 0.01)); CHECK(nearly(v.x, 1.893841015, 1e-5) && nearly(v.y, 6.405893759, 1e-5) && nearly(v.z, 4.534807250, 1e-5));
    CHECK(s.at(360 * 60, r, v)); CHECK(nearly(r.x, -7154.03120202, 0.05) && nearly(r.y, -3783.17682504, 0.05) && nearly(r.z, -3536.19412294, 0.05));
    CHECK(nearly(gmst(946728000.0) / kDeg, 280.4606, 0.001)); double la, lo, al;
    subSolar(parseTime("2026-06-21T12:00:00Z"), la, lo); CHECK(nearly(la, 23.44, 0.05) && nearly(lo, 0.4, 0.6)); ecefToGeodetic({ 6378.137 + 400, 0, 0 }, la, lo, al); CHECK(nearly(la, 0, 1e-9) && nearly(al, 400, 1e-6));

    CHECK(feeds::hexCountry("86e4a2") == L"Japan"); CHECK(feeds::hexCountry("a67bd3") == L"United States"); CHECK(feeds::hexCountry("zz").empty());
    // ISS相当の軌道: 東京から48時間で複数回見え、どの通過も時刻順で2〜12分に収まる
    Sgp4 iss; CHECK(iss.init(1798600000, 15.5, 0.0006, 51.63, 48, 184, 175, 0.0001)); auto ps = feeds::computePasses(iss, 35.68, 139.76, 1798600000, 48); CHECK(ps.size() >= 3); for (auto& q : ps) CHECK(q.rise < q.peak && q.peak < q.set && q.set - q.rise > 100 && q.set - q.rise < 720 && q.elev >= 10 && q.elev <= 90);
    CHECK(feeds::computePasses(iss, 85, 0, 1798600000, 24).empty());     // 軌道傾斜角の外からは見えない
    CHECK(feeds::testKeywordMatch(L"Breaking: TOKYO news", { L"tokyo" })); CHECK(!feeds::testKeywordMatch(L"abc", { L"" })); CHECK(!feeds::testKeywordMatch(L"abc", {})); CHECK(feeds::parseSatCsv("garbage\n1,2").empty());
    World w; Country c; c.iso2 = "AA"; c.rings.push_back({ { { 0.f, 0.f }, { 10.f, 0.f }, { 10.f, 10.f }, { 0.f, 10.f }, { 0.f, 0.f } }, 0, 0, 10, 10 }); w.list.push_back(c); CHECK(w.at(5, 5) && !w.at(5, 15));
    // 訳文: 全言語で書式指定子が原文と一致し(不一致だとクラッシュの恐れ)、切り替えが効き、知らない言語でも落ちない
    auto ja = i18n::readLines("ja"), en = i18n::readLines("en"); CHECK(ja.size() > 500 && ja.size() == en.size()); int builtin = 0;
    for (auto& l : i18n::languages()) { auto v = i18n::readLines(l.code); if (v.empty()) continue; builtin++; bool ok = v.size() <= ja.size(); for (size_t i = 0; ok && i < v.size(); i++) if (v[i].empty() || i18n::specs(v[i]) != i18n::specs(ja[i])) { ok = false; printf("bad translation: %s line %d\n", l.code.c_str(), (int)i + 1); } CHECK(ok); }
    CHECK(builtin == 20); CHECK(i18n::languages().size() > 150); CHECK(i18n::specs(L"%s %5.1f%% %d") == "%s %5.1f %% %d "); CHECK(i18n::specs(L"%d") != i18n::specs(L"%s"));
    CHECK(std::wstring(TR(L"設定")) == L"設定"); i18n::set("en", false); CHECK(std::wstring(TR(L"設定")) == L"Settings"); CHECK(fmt(L"%d秒前", 5) == L"5 s ago"); CHECK(std::wstring(TR(L"未知の語")) == L"未知の語"); CHECK(i18n::countryName("JP") == L"Japan" && i18n::countryName("~1").empty());
    CHECK(i18n::trNote(rawFmt(L"%d 国・地域%s", 240, L"")) == L"240 countries/regions"); CHECK(i18n::trNote(rawFmt(L"%d 国・地域%s", 9, L" (人口統計は一部欠落)")) == L"9 countries/regions (some population data missing)"); CHECK(i18n::trNote(rawFmt(L"Kp %.1f / 太陽風 %.0f km/s", 3.3, 520.0)) == L"Kp 3.3 / solar wind 520 km/s"); CHECK(i18n::trNote(rawFmt(L"最新 %s 震度%s", L"12-31 09:12", L"5強")) == L"Latest 12-31 09:12, intensity 5 upper"); CHECK(i18n::trNote(L"無関係の文") == L"無関係の文");
    i18n::set("fr", false); CHECK(std::wstring(TR(L"設定")) == L"Paramètres"); CHECK(std::wstring(TR(L"宇宙天気")) == L"Space weather"); CHECK(i18n::region() == "FR"); i18n::set("zh_Hant", false); CHECK(i18n::bcp47() == "zh-Hant" && i18n::region() == "TW"); i18n::set("xx", false); CHECK(std::wstring(TR(L"設定")) == L"Settings"); i18n::set("ja", false); CHECK(std::wstring(TR(L"設定")) == L"設定");
    auto ai = feeds::parseEci("Model,Display name,eci,eci_ci_low,eci_ci_high,date,Organization,Country (of organization),Model accessibility,Accessibility group,model_versions\na,\"A, one\",150.5,148,153,2026-01-02,Org,Japan,Open,Open,x\nb,B,170,169,171,2026-02-02,Org,Japan,API,API,y\nc,C,,,,2026-02-02,Org,Japan,API,API,y\n");
    CHECK(ai.size() == 2 && ai[0].name == L"B" && ai[1].name == L"A, one" && ai[1].lo == 148.f); CHECK(feeds::parseEci("garbage").empty()); CHECK(feeds::aiBase(L"GPT-6.3 Astra (Max)") == L"gpt6.3astra"); CHECK(feeds::aiBase(L"Claude Opus 5.6") != feeds::aiBase(L"Claude Opus 5"));
    // 地図タイル: 既知の番号と一致し、範囲が元の地点を含む。日付変更線と極付近でも番号が範囲外にならない
    int tx, ty; tilemath::tileOf(35.6812, 139.7671, 10, tx, ty); CHECK(tx == 909 && ty == 403); tilemath::tileOf(0, 0, 1, tx, ty); CHECK(tx == 1 && ty == 1);
    for (int z : { 2, 9, 14, 18 }) for (auto [a, o] : { std::pair(35.6586, 139.7454), std::pair(-33.8568, 151.2153), std::pair(64.1, -21.9), std::pair(84.9, 179.99) }) { double a0, o0, a1, o1; tilemath::tileOf(a, o, z, tx, ty); tilemath::bounds(z, tx, ty, a0, o0, a1, o1); CHECK(a0 <= a && a <= a1 && o0 <= o && o <= o1); }
    tilemath::tileOf(90, 180, 5, tx, ty); CHECK(tx >= 0 && tx < 32 && ty == 0); tilemath::tileOf(-90, -180, 5, tx, ty); CHECK(tx == 0 && ty == 31);
    bool ok; CHECK(tilemath::terrarium(0xFF806480) == 100.5); CHECK(tilemath::gsiDem(0xFF05C300, ok) == 3776 && ok); CHECK(tilemath::gsiDem(0xFFFFFF9C, ok) == -1 && ok); CHECK(tilemath::gsiDem(0xFF800000, ok) == 0 && !ok);
    std::vector<uint32_t> px(65536, 0xFFFFFFFF); CHECK(tilemath::blank(px)); CHECK(tilemath::blank({})); std::fill(px.begin(), px.end(), 0xFF62605F); CHECK(tilemath::blank(px)); for (size_t i = 0; i < px.size(); i++) px[i] = 0xFF000000 | (uint32_t)(i * 2654435761u >> 8); CHECK(!tilemath::blank(px)); for (size_t i = 0; i < px.size() / 5; i++) px[i] = 0xFFFFFFFF; CHECK(!tilemath::blank(px));
    // 10m画像の拡大: 無地は無地のまま、隣の区画と滑らかにつながり、壊れた入力は空を返す
    { feeds::Texture t; t.w = t.h = 256; t.px.assign(65536, 0xFF336699); auto e = tilemath::enlarge(t, 2, 3, 1); CHECK(e.w == 256 && e.px.size() == 65536 && std::all_of(e.px.begin(), e.px.end(), [](uint32_t v) { return v == 0xFF336699; }));
      for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) t.px[(size_t)y * 256 + x] = 0xFF000000 | (uint32_t)x << 16 | (uint32_t)y << 8 | 128; auto a = tilemath::enlarge(t, 1, 0, 0), b = tilemath::enlarge(t, 1, 1, 0); int jump = 0; for (int y = 0; y < 256; y++) jump = std::max(jump, std::abs((int)(a.px[(size_t)y * 256 + 255] >> 16 & 255) - (int)(b.px[(size_t)y * 256] >> 16 & 255))); CHECK(jump <= 2); CHECK((a.px[0] >> 16 & 255) <= 1 && (b.px[255] >> 16 & 255) >= 254);
      CHECK(tilemath::enlarge(feeds::Texture{}, 1, 0, 0).px.empty()); t.px.resize(10); CHECK(tilemath::enlarge(t, 1, 0, 0).px.empty()); }
    // 範囲の保存: 上限を守り、粗い順で、中心のタイルを含む。日付変更線でも番号が範囲外にならない
    for (auto [a, o] : { std::pair(35.68, 139.76), std::pair(-17.0, 179.99), std::pair(84.0, 0.0) }) { auto q = tilenet::areaTiles(a, o, 0.01f, 18, 1000); CHECK(!q.empty() && q.size() <= 1000); int z = q.back()[0]; tilemath::tileOf(a, o, z, tx, ty); bool has = false, in = true, order = true; for (size_t i = 0; i < q.size(); i++) { has |= q[i] == std::array<int, 3>{ z, tx, ty }; in &= q[i][1] >= 0 && q[i][1] < 1 << q[i][0] && q[i][2] >= 0 && q[i][2] < 1 << q[i][0]; if (i) order &= q[i - 1][0] <= q[i][0]; } CHECK(has && in && order); }
    // 災害は一覧の順番が変わっても同じ識別子を保つ。オーロラは低い確率を除き、経度を -180〜180 に直す
    auto hz = feeds::parseHazards(R"({"events":[{"id":"E1","title":"Old","categories":[{"id":"volcanoes"}],"sources":[{"url":"https://a"}],"geometry":[{"date":"2026-12-01T00:00:00Z","coordinates":[10,20]}]},{"id":"E2","title":"New","categories":[{"id":"severeStorms"}],"sources":[],"geometry":[{"date":"2026-12-02T00:00:00Z","coordinates":[30,40]}]},{"id":"E3","title":"None","geometry":[]}]})");
    CHECK(hz.size() == 2 && hz[0].id == "E2" && hz[1].id == "E1" && hz[1].kind == "volcanoes" && hz[1].lat == 20 && hz[1].lon == 10); CHECK(feeds::parseHazards("x").empty());
    auto au = feeds::parseAurora(R"({"coordinates":[[200,65,50],[10,65,2],[11,65,50],[10,0,50],[10,-70,80],[1]]})"); CHECK(au.size() == 2 && au[0].lon == -160 && au[0].p == 50 && au[1].lat == -70); CHECK(feeds::parseAurora("").empty());
    // MJPEG: 分割して届いても1枚ずつ取り出し、たまっていれば最新だけを使う
    std::string mb = "--b\r\n\r\n\xFF\xD8\xFF" "AA", jp; CHECK(media::jpegCut(mb, jp) == 0 && mb.size() == 5); mb += "BB\xFF\xD9--b\xFF\xD8\xFF" "CC\xFF\xD9\xFF"; CHECK(media::jpegCut(mb, jp) == 2 && jp == "\xFF\xD8\xFF" "CC\xFF\xD9"); mb = "garbage"; CHECK(media::jpegCut(mb, jp) == 0 && mb.size() == 2);
    CHECK(feeds::resolveStream("https://a/b.m3u8") == "https://a/b.m3u8" && feeds::resolveStream("cars:broken").empty()); Cam cm; cm.stream = "https://x/a.mp4"; CHECK(cm.clip()); cm.stream = "mjpeg+https://x"; CHECK(!cm.clip());
    // 路線の照合: 経路上・極回りの大回り・空港付近の待機は正しい便、別の大陸や逆方向は別の便
    auto rt = [](float a, float b, float c, float d) { Route o; o.known = true; o.from.lat = a; o.from.lon = b; o.to.lat = c; o.to.lon = d; return o; };
    CHECK(nearly(feeds::groundKm(35.5523, 139.7798, 33.5859, 130.4507), 882, 10)); CHECK(feeds::groundKm(10, 20, 10, 20) < 0.01); CHECK(nearly(feeds::groundKm(0, 179, 0, -179), 222.4, 1));
    Route sfb = rt(28.7776f, -81.2375f, 39.8719f, -75.2411f), fuk = rt(35.5523f, 139.7798f, 33.5859f, 130.4507f), hel = rt(35.7647f, 140.3864f, 60.3172f, 24.9633f), sfo = rt(35.5523f, 139.7798f, 37.6188f, -122.375f);
    CHECK(!feeds::routeFits(sfb, 35.2641, 139.4927)); CHECK(feeds::routeFits(sfb, 34, -79)); CHECK(feeds::routeFits(fuk, 35.5974, 138.726)); CHECK(feeds::routeFits(fuk, 34.9, 140.9)); CHECK(!feeds::routeFits(fuk, 43, 141.3));
    CHECK(feeds::routeFits(hel, 66, -169)); CHECK(feeds::routeFits(hel, 89, 0)); CHECK(!feeds::routeFits(hel, -33.9, 151.2)); CHECK(feeds::routeFits(sfo, 48, 180)); CHECK(feeds::routeFits(sfo, 48, -179.9)); CHECK(!feeds::routeFits(sfo, 51.5, -0.1));
    CHECK(feeds::routeFits(fuk, fuk.from.lat, fuk.from.lon) && feeds::routeFits(fuk, fuk.to.lat, fuk.to.lon)); CHECK(!feeds::routeFits(Route{}, 0, 0));
    // 太陽系: 概算式を JPL の値 (2027-01-01 06:00 力学時) と比べる。補間、軌道の線、自転軸の向きも確かめる
    { using namespace solar; double t = parseTime("2027-01-01T06:00:00Z") - 69.184; Ephem none; Vec3d p, q, ax, ay, ap; static const double ref[][3] = { { 1.109684605e7, -6.729750072e7, -6.517596677e6 }, { -8.445000439e7, 6.625102995e7, 5.783218768e6 }, { -2.605023250e7, 1.447808103e8, -8.530844e3 }, { -1.536341850e8, 1.924332068e8, 7.799703727e6 }, { -5.972882856e8, 5.294306075e8, 1.116429613e7 }, { 1.364378243e9, 3.392858874e8, -6.021971825e7 }, { 1.287100038e9, 2.605258461e9, -7.012775209e6 }, { 4.461065899e9, 2.499495439e8, -1.079521309e8 }, { 3.023510086e9, -4.378942667e9, -4.059075467e8 } };
      for (int i = 0; i < 9; i++) { bodyAt(none, i + 1, t, p, q); Vec3d r{ ref[i][0], ref[i][1], ref[i][2] }; double d = len(p - r) / len(r); CHECK(d < 0.006); }
      Vec3d e, m, v; bodyAt(none, Earth, t, e, v); CHECK(nearly(len(v), 30.3, 0.3)); bodyAt(none, Moon, t, m, v); Vec3d g = m - e, mr{ -3.475400547e5, -1.799831598e5, -3.241199611e4 }; CHECK(len(g - mr) / len(mr) < 0.01);
      Vec3d s1 = toGlobe(e * -1, t); double sl, so; subSolar(t, sl, so); CHECK(nearly(asin(s1.y / len(s1)) / kDeg, sl, 0.05) && nearly(std::remainder(atan2(-s1.z, s1.x) / kDeg - so, 360.0), 0, 0.05));      // 太陽の真下の地点
      for (int i = 0; i < BodyCount; i++) { axes(i, t, ax, ay, ap); CHECK(nearly(len(ax), 1, 1e-9) && nearly(dot(ax, ay), 0, 1e-9) && len(cross(ax, ay) - ap) < 1e-9); }
      axes(Moon, t, ax, ay, ap); Vec3d to = mr * (-1 / len(mr)); CHECK(fabs(atan2(dot(to, ay), dot(to, ax)) / kDeg) < 9 && fabs(asin(dot(to, ap)) / kDeg) < 8);      // 月はいつも同じ面を地球に向ける
      axes(Earth, t, ax, ay, ap); Vec3d sd = e * (-1 / len(e)); CHECK(nearly(std::remainder(atan2(dot(sd, ay), dot(sd, ax)) / kDeg - so, 360.0), 0, 0.6) && nearly(asin(dot(sd, ap)) / kDeg, sl, 0.3));
      auto path = orbitPath({ 1e5, 2e4, 3e3 }, { -0.3, 1.9, 0.1 }, gm(399), 90); CHECK(path.size() == 91 && len(path[0] - Vec3d{ 1e5, 2e4, 3e3 }) < 1e-3 && len(path[90] - path[0]) < 1e-3); CHECK(orbitPath({ 1e5, 0, 0 }, { 0, 9, 0 }, gm(399), 90).empty());
      solar::Track k; CHECK(parseHorizons("x\n$$SOE\n2461406.5, A.D. 2027, 0, 10, 0, 1, 2, 0,\n2461406.75, A.D. 2027, 21600, 43210, 0, 1, 2, 0,\n$$EOE\n", k) && k.v.size() == 2 && nearly(k.step, 21600, 0.01)); CHECK(k.at(k.t0 + 10800, p, v) && nearly(p.x, 10800, 0.01) && nearly(p.y, 21610, 0.01) && nearly(v.y, 2, 1e-6)); CHECK(!k.at(k.t0 - 1, p, v) && !k.at(k.t0 + 21700, p, v));
      for (const char* bad : { "", "No ephemeris", "$$SOE\n$$EOE", "$$SOE\n1, a, b\n$$EOE", "$$EOE $$SOE" }) CHECK(!parseHorizons(bad, k)); CHECK(!posOf(none, -31, t, p, v) && !posOf(none, 12345, t, p, v) && posOf(none, 301, t, p, v)); CHECK(horizonsUrl(-31, 10, "1d", 30, 1798783200).find("%272027-01-01%2005:00%27") != std::string::npos); }
    // 電卓
    { double v = 0; CHECK(calc::eval(L"(1200+350)*1.1", v) && nearly(v, 1705, 1e-9)); CHECK(calc::eval(L"1+2*3-4/2", v) && v == 5); CHECK(calc::eval(L"2^10", v) && v == 1024); CHECK(calc::eval(L"sqrt(2)", v) && nearly(v, 1.41421356237, 1e-10)); CHECK(calc::eval(L"sin(30)", v) && nearly(v, 0.5, 1e-9)); CHECK(calc::eval(L"-3+5", v) && v == 2); CHECK(calc::eval(L"1,000*2", v) && v == 2000);
      for (const wchar_t* bad : { L"", L"1+", L"(1", L"1/0", L"abc", L"2 2 )" }) CHECK(!calc::eval(bad, v)); CHECK(!calc::eval(std::wstring(5000, L'('), v)); }
    // 面積: 赤道の1度四方は約 12,300 km²。向きや日付変更線に影響されない
    CHECK(nearly(tilemath::areaKm2({ { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } }), 12364, 80)); CHECK(nearly(tilemath::areaKm2({ { 1, 0 }, { 1, 1 }, { 0, 1 }, { 0, 0 } }), 12364, 80)); CHECK(nearly(tilemath::areaKm2({ { 0, 179.5 }, { 0, -179.5 }, { 1, -179.5 }, { 1, 179.5 } }), 12364, 80)); CHECK(tilemath::areaKm2({ { 0, 0 }, { 1, 1 } }) == 0);
    // 小惑星と彗星
    { auto a = feeds::parseApproaches(R"~({"fields":["des","jd","dist","dist_min","v_rel","h","diameter","fullname"],"data":[["B","2461408.5","0.02","0.01","6","26",null,"  (B)"],["A","2461407.715572464","0.00410943","0.0041","7.33","28.394",null,"   (2026 YM3)"],["C","2461409.5","0.03","0.02","5","20","0.5","99 C"]]})~"); CHECK(a.size() == 3 && a[0].name == L"2026 YM3" && nearly(a[0].km, 614762, 50) && nearly(a[0].meters, 7.4, 0.5) && !a[0].measured && nearly(a[0].t, parseTime("2027-01-02T05:10:25Z"), 120)); CHECK(a[2].measured && a[2].meters == 500);
      solar::SmallBody b; std::string el = R"({"object":{"spkid":"20000433","fullname":"433 Eros"},"orbit":{"elements":[{"name":"e","value":"0.223"},{"name":"q","value":"1.13"},{"name":"i","value":"10.8"},{"name":"om","value":"304"},{"name":"w","value":"179"},{"name":"tp","value":"2461088.813"}]}})"; CHECK(feeds::parseSmallBody(el, b) && b.id == 20000433 && b.name == L"433 Eros" && b.e == 0.223); CHECK(!feeds::parseSmallBody(R"({"orbit":{"elements":[{"name":"e","value":"0.2"}]}})", b));
      auto c = feeds::parseComets(R"({"fields":["spkid","full_name","e","q","i","om","w","tp","M1","K1"],"data":[["1000012"," 24P/X","0.7079","1.185","11.5","78.29","58.48","2461049.05","14.6","8."],["0","bad","0","0","0","0","0","0",null,null]]})"); CHECK(c.size() == 1 && c[0].comet && c[0].name == L"24P/X" && c[0].slope == 8); CHECK(feeds::parseComets(R"({"fields":["e"],"data":[["1"]]})").empty());
      for (double e : { 0.0, 0.2, 0.97, 0.99999, 1.0, 1.00001, 1.3, 3.0 }) { using namespace solar; solar::SmallBody s; s.e = e; s.q = 0.8; s.i = 40; s.om = 100; s.w = 60; s.tp = 1.8e9; Vec3d p, v, p2, v2, p0; s.at(s.tp, p, v); CHECK(nearly(solar::len(p) / solar::kAu, 0.8, 1e-4) && std::fabs(solar::dot(p, v)) < 1e-3 * solar::len(p) * solar::len(v)); double t = s.tp + 70 * 86400; s.at(t, p, v); s.at(t + 50, p2, v2); s.at(t - 50, p0, v2); CHECK(solar::len((p2 - p0) * 0.01 - v) < 0.02); CHECK(solar::len(p) / solar::kAu > 0.79 && std::isfinite(solar::len(p))); } }
    // 流星群と日の出: 東京の2027年1月1日は日の出 6:51、日の入り 16:38 ごろ
    { double t = parseTime("2027-01-01T03:00:00Z"), a = 0, b = 0; CHECK(solar::sunTimes(35.68, 139.77, t, a, b) && nearly(a, parseTime("2026-12-31T21:51:00Z"), 240) && nearly(b, parseTime("2027-01-01T07:38:00Z"), 240)); CHECK(!solar::sunTimes(80, 0, t, a, b));
      int gem = 0; for (auto& m : solar::kMeteors) { auto n = solar::meteorNight(m, 35.68, 139.77, t); CHECK(n.peak > t - 86400 * 2 && n.peak < t + 86400 * 367 && n.alt <= 90 && n.moon >= 0 && n.moon <= 1.0001f); if (std::wstring(m.name) == L"ふたご座流星群") { gem++; CHECK(n.alt > 80 && !n.active); } if (std::wstring(m.name) == L"しぶんぎ座流星群") { gem++; CHECK(n.active && n.peak - t < 5 * 86400); } } CHECK(gem == 2); }
    // 火山灰、船舶、列車
    { std::string one = R"({"firId":"WAAF","firName":"X","validTimeFrom":1000,"validTimeTo":5000,"seriesId":"01","hazard":"VA","qualifier":"ERUPTION MT IBU","top":7000,"dir":"SW","spd":"5","coords":[{"lon":127,"lat":1},{"lon":128,"lat":1},{"lon":128,"lat":2}]})", two = one; two.replace(two.find("\"01\""), 4, "\"02\""); auto a = feeds::parseAsh("[" + one + "," + two + "]", 2000); CHECK(a.size() == 1 && a[0].name == L"Ibu" && a[0].topFt == 7000 && a[0].speedKt == 5 && a[0].ring.size() == 3); CHECK(feeds::parseAsh("[" + one + "]", 6000).empty());
      auto s = feeds::parseNorway(R"({"features":[{"geometry":{"coordinates":[[14.5,68.2],[14.6,68.3]]},"properties":{"mmsi":257101940,"cog":360,"speed":102.3,"ship_name":"AAGE ","ship_type":30,"date_time_utc":"2027-01-01T06:34:37"}},{"geometry":{"coordinates":[]},"properties":{"mmsi":1}}]})", parseTime("2027-01-01T06:40:00Z")); CHECK(s.size() == 1 && nearly(s[0].lat, 68.3, 1e-4) && s[0].sog == 0 && s[0].cog == 0 && s[0].name == L"AAGE");
      auto tag = [](int f, const std::string& b) { return std::string(1, (char)(f << 3 | 2)) + (char)b.size() + b; }; auto flt = [](int f, float v) { std::string b(1, (char)(f << 3 | 5)); b.append((const char*)&v, 4); return b; }; std::string g = tag(2, tag(1, "T1") + tag(4, tag(1, tag(5, "900:Red")) + tag(2, flt(1, 42.5f) + flt(2, -71.25f) + flt(5, 10.f)))); auto t = feeds::parseGtfsRt(g, {}); CHECK(t.size() == 1 && t[0].id == "T1" && t[0].name == L"Red" && t[0].lat == 42.5f && nearly(t[0].speed, 36, 0.01)); CHECK(feeds::parseGtfsRt(g, { "800" }).empty()); for (size_t i = 0; i < g.size(); i++) feeds::parseGtfsRt(g.substr(0, i), {});      // 途中で切れても落ちない
      Storm st; for (const char* bad : { "", "{}", "[1", "{\"features\":[]}", "{\"data\":[[]],\"fields\":[\"des\"]}" }) { solar::SmallBody b; CHECK(feeds::parseApproaches(bad).empty() && feeds::parseComets(bad).empty() && feeds::parseAsh(bad, 0).empty() && feeds::parseNorway(bad, 0).empty() && !feeds::parseSmallBody(bad, b) && !feeds::parseStorm(bad, st)); } }
    // 軍事施設: 2つの公開データを重複なくまとめ、廃止済みを除き、国を割り当てる
    { World w; Country c; c.iso2 = "JP"; c.rings.push_back({ { { 130.f, 30.f }, { 145.f, 30.f }, { 145.f, 45.f }, { 130.f, 45.f } }, 130, 30, 145, 45 }); w.list.push_back(c);
      std::string osm = R"~({"elements":[{"type":"way","id":11,"center":{"lat":35.29,"lon":139.67},"tags":{"military":"naval_base","name":"横須賀海軍施設","name:en":"Yokosuka","operator":"United States Navy","wikidata":"Q1"}},{"type":"node","id":12,"lat":35.291,"lon":139.671,"tags":{"military":"naval_base","name":"横須賀海軍施設"}},{"type":"node","id":13,"lat":50,"lon":10,"tags":{"military":"airfield","name":"Alt","disused":"yes"}},{"type":"node","id":14,"lat":51,"lon":10,"tags":{"military":"airfield","name":"Old (closed)"}},{"type":"relation","id":15,"center":{"lat":52,"lon":10},"tags":{"military":"base"}},{"type":"node","id":16,"lat":53,"lon":10,"tags":{"military":"bunker","name":"B"}},{"type":"node","id":17,"tags":{"military":"base","name":"no place"}},{"type":"node","id":18,"lat":33,"lon":-114,"tags":{"military":"airfield","name":"Field #2 (historical)"}},{"type":"node","id":19,"lat":40,"lon":-70,"tags":{"military":"naval_base","name":"USCGC Dorado"}}]})~";
      auto row = [](const char* id, const char* pt, const char* ts, const char* cc, const char* en, const char* op = "") { return std::string(R"({"i":{"value":"http://www.wikidata.org/entity/)") + id + R"("},"pt":{"value":")" + pt + R"("},"ts":{"value":")" + ts + R"("},"c":{"value":")" + cc + R"("},"e":{"value":")" + en + R"("},"o":{"value":")" + op + R"("}})"; };
      std::string wd = R"({"results":{"bindings":[)" + row("Q1", "Point(139.6 35.2)", "Q1324633", "JP", "Yokosuka Base") + "," + row("Q2", "Point(37.6 55.7)", "Q695850", "RU", "Kubinka", "SU") + "," + row("Q3", "Point(-1 52)", "Q7373622 Q695850", "GB", "RAF Old") + "," + row("Q4", "Point(10.001 52.001)", "Q245016", "DE", "Kaserne") + "," + row("Q5", "bad", "Q245016", "DE", "X") + "," + row("Q6", "Point(40 60)", "Q131263 Q6981985", "RU", "Mix") + "]}}";
      auto v = feeds::parseBases(osm, wd, w); auto at = [&](const std::string& id) -> const Base* { for (auto& b : v) if (b.id == id) return &b; return nullptr; }; CHECK(v.size() == 4);
      CHECK(at("w11") && at("w11")->iso == "JP" && at("w11")->op == "US" && at("w11")->kind == 2 && at("w11")->osm && at("w11")->nameEn == L"Yokosuka"); CHECK(at("Q2") && at("Q2")->iso == "RU" && at("Q2")->op == "RU" && at("Q2")->kind == 1 && !at("Q2")->osm && nearly(at("Q2")->lat, 55.7, 1e-4)); CHECK(at("r15") && at("r15")->name == L"Kaserne" && at("r15")->wiki == "Q4" && at("r15")->iso == "DE"); CHECK(at("Q6") && at("Q6")->kind == 2 && !at("Q3") && !at("n12") && v[0].osm);
      // 手元の一覧: 登録済みなら情報だけ足し、なければ加える
      std::string li = "# 見出し\nUS|2|横須賀|Yokosuka|35.30|139.68|A|P||\nRU|5|クビンカ指令所|Kubinka|55.7|37.6|B|U||Q2\nRU|5|中枢|Centre|55.701|37.601|C|U||\nUS|8|跡地|Old bunker|40|-80|A|P|x|\nRU|1|壊れた行|x|1\nRU|1|範囲外|Bad|95|10|A|P||\nUS|7|照合済み|Seen|41|-90|-|P||\nUS|7|未照合|Unseen|42|-95|-|U||\n"; auto v2 = feeds::parseBases(osm, wd, w, li); auto at2 = [&](const std::string& id) -> const Base* { for (auto& b : v2) if (b.id == id) return &b; return nullptr; };
      CHECK(at2("s:Seen") && at2("s:Seen")->sure() && at2("s:Unseen") && !at2("s:Unseen")->sure()); CHECK(v2.size() == 8 && at2("w11")->listed && at2("w11")->alias == L"横須賀" && at2("w11")->op == "US" && at2("Q2")->alias == L"クビンカ指令所" && at2("Q2")->kind == 1 && at2("Q2")->conf == 'B'); CHECK(at2("s:Centre") && !at2("s:Centre")->checked && !at2("s:Centre")->sure() && at2("s:Centre")->op == "RU" && at2("s:Old bunker") && at2("s:Old bunker")->closed && !at2("s:Old bunker")->sure() && v2[0].listed);
      { std::string real; CHECK(readFile(L"src\\sites.txt", real)); auto a = feeds::parseBases("", "", w, real); size_t rows = 0; for (size_t i = 0; i < real.size(); i++) rows += real[i] == '\n'; CHECK(a.size() > 250 && a.size() <= rows - 1); std::set<std::string> ids; bool ok = true; for (auto& b : a) ok &= ids.insert(b.id).second && !b.nameEn.empty() && (b.conf == 'A' || b.conf == 'B' || b.conf == 'C' || b.conf == '-'); CHECK(ok); }
      CHECK(feeds::parseBases("", wd, w).size() == 4 && feeds::parseBases(osm, "", w).size() == 2); for (const char* bad : { "", "{}", "[1", "{\"elements\":[{}]}", "{\"results\":{\"bindings\":[{}]}}" }) CHECK(feeds::parseBases(bad, bad, w).empty()); }
    // 衛星の立体モデル: 形が壊れていないこと、名前から正しい形を選ぶこと
    for (int i = 0; i < SatModelCount; i++) { auto m = buildSatModel(i); bool good = m.size() > 300 && m.size() % 3 == 0; float far_ = 0; for (auto& v : m) { float n = std::sqrt(v.n[0] * v.n[0] + v.n[1] * v.n[1] + v.n[2] * v.n[2]), d = std::sqrt(v.p[0] * v.p[0] + v.p[1] * v.p[1] + v.p[2] * v.p[2]); good &= std::fabs(n - 1) < 0.01f && std::isfinite(d); far_ = std::max(far_, d); } CHECK(good && far_ > 0.6f && far_ < 1.35f); }
    CHECK(satModelFor(L"ISS (ZARYA)", 1) == ModelIss && satModelFor(L"CSS (TIANHE)", 1) == ModelTiangong && satModelFor(L"HST", 7) == ModelHubble && satModelFor(L"STARLINK-1008", 2) == ModelStarlink && satModelFor(L"GPS BIIR-2", 3) == ModelNav && satModelFor(L"SOYUZ-MS 29", 1) == ModelCapsule && satModelFor(L"X", 7) == ModelGeneric && probeModelFor(-170) == ModelWebb && probeModelFor(-31) == ModelDeepDish);
    printf("%d/%d passed\n", total - fails, total);
    return fails != 0;
}
