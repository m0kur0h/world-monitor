// 単体テスト。引数なし: オフライン検証 / --iss <unix時刻> <csv>: 指定時刻のISS位置を出力
#include "../src/feeds.h"
#include "../src/i18n.h"
#include "../src/json.h"
#include "../src/media.h"
#include "../src/net.h"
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
    printf("%d/%d passed\n", total - fails, total);
    return fails != 0;
}
