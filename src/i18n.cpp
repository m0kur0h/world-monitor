#include "i18n.h"
#include "json.h"
#include "net.h"
#include <icu.h>
#include <set>
#include <sstream>
#include <thread>
#pragma comment(lib, "icu.lib")

namespace i18n {
struct Hash { using is_transparent = void; size_t operator()(std::wstring_view v) const { return std::hash<std::wstring_view>()(v); } };
using Table = std::unordered_map<std::wstring, std::wstring, Hash, std::equal_to<>>;
static std::atomic<const Table*> gCur{ nullptr };       // 差し替え後も古い表は解放しない(訳文のポインターを配っているため)
static std::mutex gM; static const std::string kJa = "ja"; static std::atomic<const std::string*> gCode{ &kJa };       // 他スレッドが参照中でも安全なように差し替えだけ行う
static Progress gProg; static std::atomic<int> gGen{ 0 };

static std::string readRaw(const std::string& code) {
    std::wstring n = L"LANG_" + W(code);
    if (HRSRC r = FindResourceW(nullptr, n.c_str(), RT_RCDATA)) if (HGLOBAL g = LoadResource(nullptr, r)) return std::string((const char*)LockResource(g), SizeofResource(nullptr, r));
    std::string b; readFile(L"lang\\" + W(code) + L".txt", b); return b;
}
std::vector<std::wstring> readLines(const std::string& code) {
    std::vector<std::wstring> v; std::string b = readRaw(code); if (b.rfind("\xEF\xBB\xBF", 0) == 0) b.erase(0, 3);
    std::istringstream s(b); for (std::string l; std::getline(s, l);) { if (!l.empty() && l.back() == '\r') l.pop_back(); v.push_back(W(l)); }
    return v;
}
std::string specs(const std::wstring& f) {
    std::string o;
    for (size_t i = 0; i < f.size(); i++) if (f[i] == L'%') { o += '%'; for (i++; i < f.size(); i++) { o += (char)f[i]; if (wcschr(L"diufFeEgGxXsScC%", f[i])) break; if (!wcschr(L"0123456789.+- #lhz", f[i])) { o += '!'; break; } } o += ' '; }
    return o;
}
static std::wstring fit(const std::wstring& key, std::wstring v) {      // 原文の前後の空白を訳文にも付ける
    size_t a = v.find_first_not_of(L" \t"), b = v.find_last_not_of(L" \t"); if (a == std::wstring::npos) return {}; v = v.substr(a, b - a + 1);
    if (specs(v) != specs(key)) return {};
    size_t x = key.find_first_not_of(L' '), y = key.find_last_not_of(L' '); return key.substr(0, x) + v + key.substr(y + 1);
}

const std::vector<Lang>& languages() {
    static const std::vector<Lang> v = [] {
        std::vector<Lang> o; std::set<std::string> seen;
        for (int i = 0, n = uloc_countAvailable(); i < n; i++) {
            const char* l = uloc_getAvailable(i); char c[32]; UErrorCode e = U_ZERO_ERROR; uloc_getCountry(l, c, 32, &e); if (*c || strchr(l, '@') || !seen.insert(l).second) continue;
            e = U_ZERO_ERROR; UChar t[128]; int k = uloc_getDisplayName(l, l, t, 128, &e); if (U_FAILURE(e) || k <= 0) continue;
            Lang x; x.code = l; x.native.assign((const wchar_t*)t, (size_t)k); x.builtin = x.code == "ja" || FindResourceW(nullptr, (L"LANG_" + W(x.code)).c_str(), RT_RCDATA); o.push_back(x);
        }
        std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.builtin != b.builtin ? a.builtin : a.code < b.code; });
        return o;
    }();
    return v;
}
const std::string& code() { return *gCode.load(); }
std::string bcp47() { std::string c = code(); for (char& x : c) if (x == '_') x = '-'; return c; }
std::string region() { char b[64], c[16]; UErrorCode e = U_ZERO_ERROR; uloc_addLikelySubtags(code().c_str(), b, 64, &e); if (U_FAILURE(e)) return "US"; e = U_ZERO_ERROR; uloc_getCountry(b, c, 16, &e); return U_SUCCESS(e) && strlen(c) == 2 ? c : "US"; }
std::wstring displayName(const std::string& l) { UChar t[128]; UErrorCode e = U_ZERO_ERROR; int k = uloc_getDisplayName(l.c_str(), code().c_str(), t, 128, &e); return U_FAILURE(e) || k <= 0 ? W(l) : std::wstring((const wchar_t*)t, (size_t)k); }
std::wstring countryName(const std::string& iso) {
    if (iso.size() != 2 || iso[0] == '~') return {}; UChar t[128]; UErrorCode e = U_ZERO_ERROR; int k = uloc_getDisplayCountry(("und_" + iso).c_str(), code().c_str(), t, 128, &e);
    if (U_FAILURE(e) || k <= 0) return {}; std::wstring s((const wchar_t*)t, (size_t)k); return s == W(iso) ? std::wstring() : s;
}

static bool japanese(std::wstring_view s) { for (wchar_t c : s) if ((c >= 0x3040 && c <= 0x30FF) || (c >= 0x4E00 && c <= 0x9FFF)) return true; return false; }
const wchar_t* tr(const wchar_t* s) { auto* t = gCur.load(); if (!t || !s || !japanese(s)) return s; auto i = t->find(std::wstring_view(s)); return i == t->end() ? s : i->second.c_str(); }
const std::wstring& tr(const std::wstring& s) { auto* t = gCur.load(); if (!t || !japanese(s)) return s; auto i = t->find(std::wstring_view(s)); return i == t->end() ? s : i->second; }

static std::vector<std::wstring> split(const std::wstring& f, std::vector<wchar_t>& kind) {      // 書式を「固定部分, 指定子, 固定部分 ...」に分ける
    std::vector<std::wstring> v(1); for (size_t i = 0; i < f.size(); i++) { if (f[i] != L'%') { v.back() += f[i]; continue; } if (i + 1 < f.size() && f[i + 1] == L'%') { v.back() += L'%'; i++; continue; } i = f.find_first_of(L"diufscxX", i); if (i == std::wstring::npos) break; kind.push_back(f[i]); v.emplace_back(); }
    return v;
}
static bool match(const std::wstring& s, const std::vector<std::wstring>& lit, const std::vector<wchar_t>& kind, std::vector<std::wstring>& cap) {
    if (s.compare(0, lit[0].size(), lit[0])) return false; size_t p = lit[0].size();
    for (size_t k = 0; k < kind.size(); k++) { auto& n = lit[k + 1]; size_t e = k + 1 == kind.size() ? (s.size() >= p + n.size() && s.compare(s.size() - n.size(), n.size(), n) == 0 ? s.size() - n.size() : std::wstring::npos) : n.empty() ? std::wstring::npos : s.find(n, p); if (e == std::wstring::npos) return false;
        std::wstring c = s.substr(p, e - p); if (kind[k] != L's' && (c.empty() || c.find_first_not_of(L"0123456789.+- ") != std::wstring::npos)) return false; cap.push_back(c); p = e + n.size(); }
    return p == s.size();
}
std::wstring trNote(const std::wstring& s) {
    auto* t = gCur.load(); if (!t || !japanese(s)) return s; static const Table* memoFor = nullptr; static std::unordered_map<std::wstring, std::wstring> memo; if (memoFor != t || memo.size() > 2000) { memo.clear(); memoFor = t; }
    if (auto i = memo.find(s); i != memo.end()) return i->second; std::wstring out = tr(s); size_t best = 0;
    if (out == s) for (auto& x : *t) { if (x.first.find(L'%') == std::wstring::npos) continue; std::vector<wchar_t> k, k2; std::vector<std::wstring> cap; auto l = split(x.first, k); size_t n = 0; for (auto& q : l) n += q.size(); if (k.empty() || n <= best || !match(s, l, k, cap)) continue;
        auto m = split(x.second, k2); if (k2.size() != k.size()) continue; std::wstring o = m[0]; for (size_t i = 0; i < cap.size(); i++) o += trNote(cap[i]) + m[i + 1]; out = o; best = n; }
    memo[s] = out; return out;
}
Progress progress() { std::lock_guard<std::mutex> l(gM); return gProg; }

// ------------------------------------------------ 自動翻訳 (MyMemory)。送るのは画面の固定文言だけ
static std::wstring mtPath(const std::string& c) { CreateDirectoryW((dataDir() + L"\\lang").c_str(), nullptr); return dataDir() + L"\\lang\\" + W(c) + L".txt"; }
static std::string mtCode(const std::string& c) {
    static const std::map<std::string, std::string> k = { { "zh_Hans", "zh-CN" }, { "zh", "zh-CN" }, { "zh_Hant", "zh-TW" }, { "nb", "no" }, { "fil", "tl" }, { "sr_Cyrl", "sr" }, { "sr_Latn", "sr-Latn" } };
    auto i = k.find(c); return i != k.end() ? i->second : c.substr(0, c.find('_'));
}
static std::map<std::wstring, std::wstring> readMt(const std::string& c) {
    std::map<std::wstring, std::wstring> m; std::string b; if (!readFile(mtPath(c), b)) return m; std::istringstream s(b);
    for (std::string l; std::getline(s, l);) { size_t p = l.find('\t'); if (p != std::string::npos) m[W(l.substr(0, p))] = W(l.substr(p + 1)); }
    return m;
}
// 機械翻訳にはまれに無関係な言語の文字が混ざる。その言語の文字とラテン文字以外を含む訳は使わない
static bool scriptOk(const std::string& c, const std::wstring& s) {
    UScriptCode k[16]; UErrorCode e = U_ZERO_ERROR; int n = uscript_getCode(c.c_str(), k, 16, &e); if (U_FAILURE(e) || n <= 0) return true;
    for (size_t i = 0; i < s.size();) { UChar32 ch; U16_NEXT(s.c_str(), i, s.size(), ch); e = U_ZERO_ERROR; UScriptCode x = uscript_getScript(ch, &e); if (U_FAILURE(e) || x == USCRIPT_COMMON || x == USCRIPT_INHERITED || x == USCRIPT_LATIN) continue; bool ok = false; for (int j = 0; j < n; j++) ok |= k[j] == x || ((k[j] == USCRIPT_SIMPLIFIED_HAN || k[j] == USCRIPT_TRADITIONAL_HAN) && x == USCRIPT_HAN); if (!ok) return false; }
    return true;
}
static int build(const std::string& c, const std::vector<std::wstring>& ja, const std::vector<std::wstring>& en, const std::vector<std::wstring>& own, const std::map<std::wstring, std::wstring>& mt) {
    auto* t = new Table; int have = 0;
    for (size_t i = 0; i < ja.size(); i++) {
        std::wstring v; if (i < own.size()) v = fit(ja[i], own[i]); if (v.empty() && i < en.size()) { auto m = mt.find(en[i]); if (m != mt.end() && scriptOk(c, m->second)) v = fit(ja[i], m->second); }
        have += !v.empty(); if (v.empty() && i < en.size()) v = fit(ja[i], en[i]); if (!v.empty()) (*t)[ja[i]] = v;
    }
    gCur = c == "ja" ? nullptr : t; if (c == "ja") delete t; return have;
}
void set(const std::string& c, bool autoTranslate) {
    int gen = ++gGen; gCode = new std::string(c); auto ja = readLines("ja"); while (!ja.empty() && ja.back().empty()) ja.pop_back();
    auto en = readLines("en"), own = c == "ja" ? ja : readLines(c); auto mt = readMt(c); int have = build(c, ja, en, own, mt), total = (int)ja.size();
    { std::lock_guard<std::mutex> l(gM); gProg = { have, total, false, {} }; }
    if (c == "ja" || c == "en" || have >= total || !autoTranslate) return;
    { std::lock_guard<std::mutex> l(gM); gProg.busy = true; }
    std::thread([=]() mutable {
        std::wstring note; std::set<std::wstring> tried; double hold = 0;
        while (gen == gGen) {
            std::vector<std::wstring> q; size_t len = 0;
            for (size_t i = 0; i < ja.size() && i < en.size(); i++) { if (i < own.size() && !fit(ja[i], own[i]).empty()) continue; if (mt.count(en[i]) || tried.count(en[i]) || en[i].empty()) continue; size_t n = U8(en[i]).size() + 1; if (len + n > 420) break; len += n; q.push_back(en[i]); tried.insert(en[i]); }
            if (q.empty()) break; std::wstring s; for (auto& x : q) s += (s.empty() ? L"" : L"\n") + x;
            auto r = httpGet("https://api.mymemory.translated.net/get?langpair=en|" + mtCode(c) + "&q=" + urlEncode(U8(s)), "", 20000); Json j; if (gen != gGen) return;
            bool ok = r.ok() && Json::parse(r.body, j) && j["responseStatus"].num() == 200;
            if (!ok) { if (r.status == 429 || j["quotaFinished"].truthy()) note = L"本日の自動翻訳の上限に達しました。明日続きを翻訳します"; else note = L"この言語は自動翻訳に対応していないため、英語で補います"; break; }
            std::vector<std::wstring> o; std::wstringstream ss(W(xmlText(j["responseData"]["translatedText"].s))); for (std::wstring l; std::getline(ss, l, L'\n');) o.push_back(l);
            if (o.size() == q.size()) { for (size_t i = 0; i < q.size(); i++) if (specs(o[i]) == specs(q[i]) && o[i].find(L'\t') == std::wstring::npos) mt[q[i]] = o[i]; }
            else if (q.size() == 1 && !o.empty()) mt[q[0]] = o[0];
            std::string out; for (auto& x : mt) out += U8(x.first) + "\t" + U8(x.second) + "\n"; writeFile(mtPath(c), out);
            int h = build(c, ja, en, own, mt); { std::lock_guard<std::mutex> l(gM); if (gen == gGen) gProg = { h, total, true, {} }; }
            if (j["quotaFinished"].truthy()) { note = L"本日の自動翻訳の上限に達しました。明日続きを翻訳します"; break; } Sleep(400);
        }
        std::lock_guard<std::mutex> l(gM); if (gen == gGen) { gProg.busy = false; gProg.note = note; }
    }).detach();
}
}
