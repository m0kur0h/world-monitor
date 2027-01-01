// 音楽: 検索、再生、お気に入り、履歴、アプリ内のウェブ画面。main.cpp から読み込む
static std::vector<Track> gQueue, gMFav, gMHist; static size_t gQi = 0; static std::wstring gMusicQ; static Track gNow; static bool gShuffle = false, gMRead = false; static int gRepeat = 0, gMusicSub = 0; static double gSleepAt = 0;      // gRepeat: 0 なし 1 全曲 2 この曲だけ
static std::wstring trackTitle(const Track& x) { return x.title + (x.artist.empty() ? L"" : L" / " + x.artist); }
static bool sameTrack(const Track& a, const Track& b) { return a.kind == b.kind && a.title == b.title && a.artist == b.artist; }
static bool musicOn() { return media::state() != media::State::Idle && !gNow.title.empty() && media::title() == trackTitle(gNow); }

// 保存は1行に1曲: F/H 種類 題名 演奏者 アルバム 画像 音源 ID ページ 秒
static void loadMusic() {
    if (gMRead) return; gMRead = true; std::string b; if (gShot || !readFile(dataDir() + L"\\music.txt", b)) return; std::istringstream s(b);
    for (std::string l; std::getline(s, l);) { std::vector<std::string> f; std::istringstream c(l); for (std::string x; std::getline(c, x, '\t');) f.push_back(x); if (f.size() < 10) continue; int k = atoi(f[1].c_str()); if (k < 0 || k > 3) continue; (f[0] == "F" ? gMFav : gMHist).push_back({ (TrackKind)k, W(f[2]), W(f[3]), W(f[4]), f[5], f[6], f[7], f[8], atoi(f[9].c_str()) }); }
}
static void saveMusic() {
    if (gShot) return; auto clean = [](std::string s) { for (char& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; }; std::string o;
    for (int k = 0; k < 2; k++) for (auto& x : k ? gMHist : gMFav) o += std::string(k ? "H\t" : "F\t") + std::to_string((int)x.kind) + "\t" + clean(U8(x.title)) + "\t" + clean(U8(x.artist)) + "\t" + clean(U8(x.album)) + "\t" + clean(x.art) + "\t" + clean(x.url) + "\t" + clean(x.id) + "\t" + clean(x.page) + "\t" + std::to_string(x.sec) + "\n";
    writeFile(dataDir() + L"\\music.txt", o);
}
static bool isMusicFav(const Track& t) { for (auto& x : gMFav) if (sameTrack(x, t)) return true; return false; }
static void toggleMusicFav(const Track& t) { Track c = t; loadMusic(); auto i = std::find_if(gMFav.begin(), gMFav.end(), [&](auto& x) { return sameTrack(x, c); }); if (i != gMFav.end()) gMFav.erase(i); else gMFav.insert(gMFav.begin(), c); saveMusic(); }

static void playTrack(const Track& t) {      // 配信URLが必要なものは裏で調べてから再生する
    Track x = t; gNow = x; loadMusic(); gMHist.erase(std::remove_if(gMHist.begin(), gMHist.end(), [&](auto& h) { return sameTrack(h, x); }), gMHist.end()); gMHist.insert(gMHist.begin(), x); if (gMHist.size() > 200) gMHist.resize(200); saveMusic();
    std::wstring n = trackTitle(x); static std::atomic<int> job{ 0 }; int me = ++job; if (!x.url.empty()) { media::play(x.url, n); return; }
    media::wait(n); std::string iso = gIso, id = x.id; bool ar = x.kind == TrackKind::Archive; HWND wnd = gWnd;
    post([=] { std::string u = ar ? feeds::archiveAudio(id) : feeds::songPreview(iso, id); if (me == job) PostMessageW(wnd, WM_APP + 1, 0, (LPARAM) new std::pair<std::string, std::wstring>(u, n)); });
}
static void playAt(size_t i) { if (gQueue.empty()) return; gQi = i % gQueue.size(); playTrack(gQueue[gQi]); }
static void musicStep(int d, bool ended = false) {
    size_t n = gQueue.size(); if (!n) return; if (ended && gRepeat == 2) { playAt(gQi); return; }
    if (gShuffle && n > 1) { size_t k; do k = (size_t)(rand() * 32768u + rand()) % n; while (k == gQi); playAt(k); return; }
    if (ended && gRepeat == 0 && gQi + 1 >= n) return; playAt(d > 0 ? gQi + 1 : gQi + n - 1);
}
static void autoNext() {
    if (media::takeEnded()) { if (!gNow.title.empty()) musicStep(1, true); } static double bad = 0; static int skips = 0;
    if (musicOn() && media::state() == media::State::Error && gNow.kind != TrackKind::Radio && gQueue.size() > 1 && skips < 4) { if (!bad) bad = nowSec(); if (nowSec() - bad > 2.5) { bad = 0; skips++; musicStep(1); } } else { bad = 0; if (media::state() == media::State::Playing) skips = 0; }      // 聴けない曲は飛ばす
    if (gSleepAt && nowSec() > gSleepAt) { gSleepAt = 0; media::stop(); web::close(); gWebOn = false; }
}

static const wchar_t* kSvc[] = { L"YouTube Music", L"Spotify", L"Apple Music" };
static std::string serviceUrl(int s, const std::wstring& words) {
    std::string q = urlEncode(U8(words)); if (q.empty()) return s == 1 ? "https://open.spotify.com/" : s == 2 ? "https://music.apple.com/" : "https://music.youtube.com/";
    return s == 1 ? "https://open.spotify.com/search/" + q : s == 2 ? "https://music.apple.com/search?term=" + q : "https://music.youtube.com/search?q=" + q;
}
static void openFullSong(const Track& x) { Track t = x; if (musicOn()) media::stop(); openUrl(gSvc == 2 && !t.page.empty() ? t.page : serviceUrl(gSvc, t.title + L" " + t.artist)); }
static std::wstring clockOf(double s) { int k = (int)std::max(0.0, s); return k >= 3600 ? fmt(L"%d:%02d:%02d", k / 3600, k / 60 % 60, k % 60) : fmt(L"%d:%02d", k / 60, k % 60); }

static void trackRows(Rect r, Scroll& sc, const std::vector<Track>& v, bool rank) {
    int play = -1, full = -1, fav = -1; bool stop = false;
    list(r, sc, v.size(), 52, [&](size_t i, Rect w) {
        auto& x = v[i]; bool on = musicOn() && sameTrack(x, gNow), pv = x.kind == TrackKind::Preview, over = hot(w); Rect star{ w.r() - 30, w.y + 25, 24, 22 }, b{ w.r() - 92, w.y + 26, 58, 20 }; bool hs = hot(star), hb = pv && hot(b), cl = rowBg(w, on); float x0 = w.x + 6;
        if (rank) { text({ w.x, w.y, 24, w.h }, fmt(L"%d", (int)i + 1), Title, i < 3 ? Amber : Dim, Right); x0 += 26; }
        Rect art{ x0, w.y + 6, 40, 40 }; fill(art, Raise); if (x.art.empty() || image(art, x.art, 0, true) != ImageState::Ready) text(art, x.kind == TrackKind::Radio ? L"\uE789" : L"\uE8D6", Icon, Dim, Center); if (on || over) { fill(art, 0, 0.5f); text(art, on ? L"\uE769" : L"\uE768", Icon, White, Center); } x0 += 50;
        float bw = badge(w.r() - 6, w.y + 5, pv ? std::wstring(TR(L"試聴 30秒")) : x.kind == TrackKind::Radio ? std::wstring(TR(L"ラジオ")) : x.sec ? fmt(TR(L"全曲 %d:%02d"), x.sec / 60, x.sec % 60) : std::wstring(TR(L"全曲")), pv ? Dim : x.kind == TrackKind::Radio ? Amber : Green);
        text({ x0, w.y + 6, w.r() - bw - 14 - x0, 20 }, x.title, Small, on ? Accent : White); text({ x0, w.y + 26, w.r() - (pv ? 98 : 36) - x0, 18 }, x.artist + (x.album.empty() ? L"" : L" · " + x.album), Tiny, Dim);
        if (pv) button(b, TR(L"全曲"), false, Green); bool f = isMusicFav(x); if (f || over) text(star, f ? L"\uE735" : L"\uE734", Icon, f ? Amber : hs ? White : Dim, Center);
        if (cl) { if (hs) fav = (int)i; else if (hb) full = (int)i; else if (on) stop = true; else play = (int)i; } });
    if (stop) media::stop(); else if (play >= 0) { std::vector<Track> q = v; gQueue = std::move(q); playAt(play); } else if (full >= 0) openFullSong(v[full]); else if (fav >= 0) toggleMusicFav(v[fav]);      // 一覧そのものが書き換わることがあるので、描き終えてから動かす
}

static void tabMusic(Rect r) {
    static int kind = 0, genre = 0; static std::wstring typed, last; static double at = 0; static Scroll sc[5]; bool busy = false; loadMusic(); bool go = textbox("muq", r.cutTop(32), gMusicQ, TR(L"曲名・アーティスト・ラジオ局を検索")); r.cutTop(8);
    if (gMusicQ != typed) { typed = gMusicQ; at = nowSec(); } if (typed != last && (go || nowSec() - at > 0.7)) { last = typed; sc[0] = {}; }
    if (web::available() || !gInApp) {      // 市販の曲は、公式サービスの画面で最後まで聴く
        Rect n = r.cutBottom(56); line(n.x, n.y + 2, n.r(), n.y + 2, Line); text({ n.x, n.y + 7, n.w, 16 }, gMusicQ.empty() ? TR(L"市販の曲を全曲聴く (公式サービス)") : TR(L"この言葉を公式サービスで検索して全曲聴く"), Tiny, Dim); float w = (n.w - 12) / 3; for (int i = 0; i < 3; i++) if (button({ n.x + i * (w + 6), n.y + 26, w, 28 }, kSvc[i], false, i == 0 ? Red : i == 1 ? Green : Violet)) { if (musicOn()) media::stop(); openUrl(serviceUrl(i, gMusicQ)); } r.cutBottom(6); }
    if (!gMusicQ.empty()) {
        static const wchar_t* kn[] = { L"すべて", L"全曲", L"試聴", L"ラジオ" }; if (chips(r, kn, 4, 4, kind)) sc[0] = {};
        auto s = last.empty() ? nullptr : feeds::searchMusic(U8(last), gIso, busy); if (!s) { message(r, last.empty() || busy, TR(L"見つかりませんでした")); return; } static std::vector<Track> v; static const void* src = nullptr; static int k0 = -1;
        if (src != s.get() || k0 != kind) { src = s.get(); k0 = kind; v.clear(); for (auto& x : *s) if (!kind || (kind == 1 && (x.kind == TrackKind::Full || x.kind == TrackKind::Archive)) || (kind == 2 && x.kind == TrackKind::Preview) || (kind == 3 && x.kind == TrackKind::Radio)) v.push_back(x); }
        section(r, TR(L"検索結果"), fmt(TR(L"%d件"), (int)v.size())); if (v.empty()) message(r, false, TR(L"見つかりませんでした")); trackRows(r, sc[0], v, false); return;
    }
    static const wchar_t* sn[] = { L"人気", L"国別", L"ラジオ", L"お気に入り", L"履歴" }; chips(r, sn, 5, 5, gMusicSub); static std::vector<Track> v; static const void* src = nullptr;
    if (gMusicSub == 0) {
        static const wchar_t* gn[] = { L"全ジャンル", L"ポップ", L"エレクトロ", L"ヒップホップ", L"ロック", L"ハウス", L"ローファイ", L"ジャズ" }; static const char* gk[] = { "", "Pop", "Electronic", "Hip-Hop/Rap", "Rock", "House", "Lo-Fi", "Jazz" }; if (chips(r, gn, 8, 4, genre)) sc[1] = {};
        auto s = feeds::trending(gk[genre], busy); section(r, TR(L"最後まで聴ける人気曲"), s ? fmt(TR(L"%d件"), (int)s->size()) : L""); if (!s || s->empty()) { message(r, busy, TR(L"取得できませんでした")); return; } trackRows(r, sc[1], *s, true);
    } else if (gMusicSub >= 3) {
        auto& m = gMusicSub == 3 ? gMFav : gMHist; section(r, gMusicSub == 3 ? TR(L"お気に入りの曲") : TR(L"最近聴いた曲"), fmt(TR(L"%d件"), (int)m.size())); if (m.empty()) { message(r, false, gMusicSub == 3 ? TR(L"曲の ☆ を押すと、ここに並びます") : TR(L"再生した曲が、ここに並びます")); return; } std::vector<Track> c = m; trackRows(r, sc[gMusicSub], c, false);
    } else {
        countryList(r.cutTop(r.h * 0.30f), TMusic, [](const Country& c) { return c.nameEn; }); r.cutTop(8); auto* c = country(); if (!c) return;
        if (gMusicSub == 1) { auto s = feeds::songs(c->iso2, busy); section(r, cname(c) + TR(L"の人気曲"), L"Apple Music"); if (!s || s->empty()) { message(r, busy, TR(L"この国のApple Musicチャートは提供されていません")); return; } if (src != s.get()) { src = s.get(); v.clear(); for (auto& x : *s) v.push_back({ TrackKind::Preview, x.title, x.artist, x.genre, x.art, {}, x.id, x.url, 0 }); } trackRows(r, gScroll[TMusic][1], v, true); }
        else { auto s = feeds::radios(c->iso2, busy); section(r, cname(c) + TR(L"のラジオ局"), s ? fmt(TR(L"%d局"), (int)s->size()) : L""); if (!s || s->empty()) { message(r, busy, TR(L"登録されているラジオ局がありません")); return; } if (src != s.get()) { src = s.get(); v.clear(); for (auto& x : *s) v.push_back({ TrackKind::Radio, x.name, x.codec, x.tags, {}, x.url, {}, {}, 0 }); } trackRows(r, gScroll[TMusic][2], v, false); }
    }
}

// 右側の再生パネル
constexpr float kPlayerH = 212;
static void drawPlayer(Rect r) {
    panel(r, TR(L"再生中"), gQueue.size() > 1 ? fmt(L"%d / %d", (int)gQi + 1, (int)gQueue.size()) : std::wstring()); r.cutTop(34); r.x += 12; r.w -= 24; auto st = media::state(); bool live = gNow.kind == TrackKind::Radio, playing = st == media::State::Playing && !media::paused();
    Rect a = r.cutTop(64), art = a.cutLeft(64); a.cutLeft(12); fill(art, Raise); if (gNow.art.empty() || image(art, gNow.art, 0, true) != ImageState::Ready) text(art, live ? L"\uE789" : L"\uE8D6", IconBig, Dim, Center); text({ a.x, a.y, a.w - 28, 22 }, gNow.title, Title, White); text({ a.x, a.y + 22, a.w, 18 }, gNow.artist, Small, Dim);
    bool fv = isMusicFav(gNow); if (iconButton({ a.r() - 24, a.y - 1, 24, 24 }, fv ? L"\uE735" : L"\uE734", fv ? Amber : Dim)) toggleMusicFav(gNow);
    if (st == media::State::Error) text({ a.x, a.y + 42, a.w, 18 }, media::error(), Tiny, Red); else if (st == media::State::Loading) text({ a.x, a.y + 42, a.w, 18 }, TR(L"接続中") + std::wstring((size_t)(ui::time() * 3) % 4, L'.'), Tiny, Accent); else if (playing) for (int i = 0; i < 28; i++) { float h = 2 + 12 * fabsf(sinf(ui::time() * (2 + i % 5) + i * 1.7f)); rect({ a.x + i * 5.f, a.y + 59 - h, 3, h }, Accent, 0.75f); } else text({ a.x, a.y + 42, a.w, 18 }, TR(L"一時停止中"), Tiny, Dim);
    r.cutTop(8); Rect b = r.cutTop(20); double du = media::duration(), po = media::position(); static float seek = 0; static bool drag = false;
    if (live || du <= 0) { circle(b.x + 6, b.y + 10, 3.5f, Red); text({ b.x + 16, b.y, 100, 20 }, live ? L"LIVE" : L"", Tiny, White); text(b, clockOf(po), Tiny, Dim, Right); }
    else { if (!drag) seek = (float)(po / du); text({ b.x, b.y, 38, 20 }, clockOf(seek * du), Tiny, Dim); text(b, clockOf(du), Tiny, Dim, Right); if (slider({ b.x + 42, b.y, b.w - 84, 20 }, seek, 0, 1)) drag = true; if (drag && !in.down) { drag = false; media::seek(seek * du); } }
    r.cutTop(6); Rect c = r.cutTop(34); float m = c.x + c.w / 2, y = c.y + 5; if (iconButton({ m - 84, y, 24, 24 }, L"\uE8B1", gShuffle ? Accent : Dim)) gShuffle = !gShuffle; if (iconButton({ m - 50, y, 24, 24 }, L"\uE892", White)) { if (po > 4 && !live) media::seek(0); else musicStep(-1); }
    Rect p{ m - 17, c.y, 34, 34 }; circle(m, c.y + 17, hot(p) ? 18.f : 17.f, Accent); text(p, playing || st == media::State::Loading ? L"\uE769" : L"\uE768", Icon, White, Center); if (clicked(p)) { if (st == media::State::Error) playTrack(gNow); else media::pause(!media::paused()); }
    if (iconButton({ m + 26, y, 24, 24 }, L"\uE893", White)) musicStep(1); if (iconButton({ m + 60, y, 24, 24 }, gRepeat == 2 ? L"\uE8ED" : L"\uE8EE", gRepeat ? Accent : Dim)) gRepeat = (gRepeat + 1) % 3; if (iconButton({ c.x, y, 24, 24 }, L"\uE71A", Dim)) { media::stop(); return; }
    static float vol; vol = media::volume(); if (c.w > 330) text({ c.r() - 78, c.y, 18, 34 }, L"\uE767", Icon, Dim, Center); if (slider({ c.r() - 54, c.y + 7, 50, 20 }, vol, 0, 1)) media::setVolume(vol);
    r.cutTop(8); Rect d = r.cutTop(26); int left = gSleepAt ? std::max(1, (int)ceil((gSleepAt - nowSec()) / 60)) : 0; bool pv = gNow.kind == TrackKind::Preview; Rect t = pv ? d.cutRight(d.w / 2 - 3) : d; if (button(t, left ? fmt(TR(L"あと%d分で停止"), left) : std::wstring(TR(L"スリープタイマー")), left > 0, Violet)) gSleepAt = !left ? nowSec() + 900 : left <= 15 ? nowSec() + 1800 : left <= 30 ? nowSec() + 3600 : 0;
    if (pv) { d.w -= 6; if (button(d, TR(L"全曲を聴く"), true, Green)) openFullSong(gNow); }
}

// 中央のウェブ画面。隠しても音は続く
static void drawWeb() {
    Rect p = gView.in(8); panel(p, L"", L""); Rect h = p.cutTop(42); h.x += 8; h.w -= 16; h.y += 7; h.h = 28; if (iconButton({ h.x, h.y + 2, 26, 24 }, L"\uE72B", web::canBack() ? White : 0x3F3F46)) web::back(); if (iconButton({ h.x + 30, h.y + 2, 26, 24 }, L"\uE72C", White)) web::reload(); bool close = button({ h.r() - 62, h.y, 62, 28 }, TR(L"終了"), false, Red), hide = button({ h.r() - 130, h.y, 62, 28 }, TR(L"隠す")); if (button({ h.r() - 262, h.y, 126, 28 }, TR(L"ブラウザーで開く"))) openExternal(web::url());
    static std::wstring title; static std::string host; static double at = 0; if (nowSec() - at > 0.5) { at = nowSec(); title = web::title(); std::string u = web::url(); size_t a = u.find("://"); a = a == std::string::npos ? 0 : a + 3; host = u.substr(a, u.find('/', a) - a); } float w = h.w - 334; text({ h.x + 64, h.y - 3, w, 19 }, title.empty() ? W(host) : title, Small, White); text({ h.x + 64, h.y + 14, w, 16 }, W(host), Tiny, Dim);
    Rect b{ p.x + 6, p.y, p.w - 12, p.h - 6 }; if (web::state() == web::State::Starting) message(b, true, L""); else if (web::state() == web::State::Failed) { text(b, TR(L"アプリ内の画面を準備できませんでした。ブラウザーで開いてください。"), Small, Amber, Center); }
    if (close) { web::close(); gWebOn = false; } else if (hide) gWebOn = false;
}
static void placeWeb() {
    if (!gWebOn || palOpen() || gTvBigNow()) { web::place(nullptr); return; } Rect p = gView.in(8); float k = gDpi / 96; RECT r{ (LONG)((p.x + 6) * k), (LONG)((p.y + 42) * k), (LONG)((p.r() - 6) * k), (LONG)((p.b() - 6) * k) }; web::place(&r);
}
