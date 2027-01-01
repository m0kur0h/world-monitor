#include "ui.h"
#include "feeds.h"
#include "i18n.h"
#include "net.h"
#include <dwrite_1.h>
#include <wrl/client.h>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
using Microsoft::WRL::ComPtr;

namespace ui {
Input in; uint32_t Accent = Blue;
static ComPtr<ID2D1Factory1> gFac; static ComPtr<ID2D1Device> gDev; static ComPtr<ID2D1DeviceContext> gDc; static ComPtr<ID2D1SolidColorBrush> gBr;
static ComPtr<IDWriteFactory> gDw; static ComPtr<IDWriteTextFormat> gFmt[FontCount]; static ComPtr<ID2D1BitmapBrush> gScan;
static double gT0 = nowSec(); static std::string gFocus; static bool gFocusSeen = false; static const void* gDrag = nullptr;
static std::vector<Rect> gBlock, gBlockPrev, gClips;

struct Img { ComPtr<ID2D1Bitmap> bmp; std::shared_ptr<feeds::Texture> ready; double t = 0, used = 0; bool busy = false, fail = false; };
static std::mutex gImgM; static std::unordered_map<std::string, Img> gImg;

ID2D1DeviceContext* dc() { return gDc.Get(); }
float time() { return (float)(nowSec() - gT0); }
static float gStep = 1;
float step() { return gStep; }

// 文字の配置は毎回作ると重いので、同じものは使い回す
struct Laid { ComPtr<IDWriteTextLayout> l; std::wstring s; unsigned used = 0; }; static std::unordered_map<uint64_t, Laid> gLaid; static std::unordered_map<uint64_t, std::pair<std::wstring, float>> gWidth; static unsigned gFrameNo = 0;
static uint64_t hashOf(const std::wstring& s, std::initializer_list<int> more) { uint64_t h = 1469598103934665603ull; for (wchar_t c : s) h = (h ^ c) * 1099511628211ull; for (int k : more) h = (h ^ (uint32_t)k) * 1099511628211ull; return h; }
bool setLocale(const std::string& loc) {
    gLaid.clear(); gWidth.clear();
    ComPtr<IDWriteFontCollection> fc; gDw->GetSystemFontCollection(&fc); auto pick = [&](std::initializer_list<const wchar_t*> n) { for (auto* f : n) { UINT32 i; BOOL ok = FALSE; if (fc && SUCCEEDED(fc->FindFamilyName(f, &i, &ok)) && ok) return f; } return *n.begin(); };
    const wchar_t *t = pick({ L"Segoe UI Variable Text", L"Segoe UI" }), *d = pick({ L"Segoe UI Variable Display", L"Segoe UI" }), *ic = pick({ L"Segoe Fluent Icons", L"Segoe MDL2 Assets" });
    const auto N = DWRITE_FONT_WEIGHT_NORMAL, S = DWRITE_FONT_WEIGHT_SEMI_BOLD; struct { const wchar_t* n; float s; DWRITE_FONT_WEIGHT w; } f[FontCount] = { { t, 11, N }, { t, 12.5f, N }, { t, 14, S }, { t, 12.5f, N }, { d, 20, S }, { t, 13, S }, { d, 19, S }, { d, 30, S }, { ic, 15, N }, { ic, 20, N } };
    std::wstring l = W(loc); for (int i = 0; i < FontCount; i++) { ComPtr<IDWriteTextFormat> x; if (FAILED(gDw->CreateTextFormat(f[i].n, nullptr, f[i].w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, f[i].s, l.c_str(), &x))) return false;
        ComPtr<IDWriteInlineObject> dots; DWRITE_TRIMMING tm{ DWRITE_TRIMMING_GRANULARITY_CHARACTER }; gDw->CreateEllipsisTrimmingSign(x.Get(), &dots); x->SetTrimming(&tm, dots.Get()); gFmt[i] = x; }
    return true;
}
bool init(ID3D11Device* dev) {
    D2D1_FACTORY_OPTIONS o{}; ComPtr<IDXGIDevice> dx;
    // 動画デコーダが別スレッドから同じD3Dデバイスを使うためマルチスレッド版にする
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory1), &o, (void**)gFac.GetAddressOf())) || FAILED(dev->QueryInterface(IID_PPV_ARGS(&dx)))) return false;
    if (FAILED(gFac->CreateDevice(dx.Get(), &gDev)) || FAILED(gDev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &gDc))) return false;
    gDc->CreateSolidColorBrush(D2D1::ColorF(0), &gBr); gDc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)gDw.GetAddressOf()))) return false;
    if (!setLocale("ja")) return false;
    uint32_t px[4] = { 0x2E000000, 0x2E000000, 0, 0 }; ComPtr<ID2D1Bitmap> b;     // 1px幅の走査線
    gDc->CreateBitmap({ 1, 4 }, px, 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &b);
    if (b) gDc->CreateBitmapBrush(b.Get(), D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP), &gScan);
    return true;
}
void begin(ID3D11Texture2D* t, float dpi) {
    ComPtr<IDXGISurface> s; ComPtr<ID2D1Bitmap1> b; t->QueryInterface(IID_PPV_ARGS(&s));
    gDc->CreateBitmapFromDxgiSurface(s.Get(), D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), dpi, dpi), &b);
    gDc->SetTarget(b.Get()); gDc->SetDpi(dpi, dpi); gDc->BeginDraw(); static double last = nowSec(); double n = nowSec(); gStep = (float)std::clamp((n - last) * 60, 0.05, 6.0); last = n; gBlock.clear(); gFocusSeen = false;
    if (!in.down && !in.released) gDrag = nullptr;
}
void end() {
    gDc->EndDraw(); gDc->SetTarget(nullptr);
    if (!gFocusSeen || in.esc) gFocus.clear();
    gBlockPrev = gBlock; if (++gFrameNo % 120 == 0) for (auto i = gLaid.begin(); i != gLaid.end();) i = gFrameNo - i->second.used > 90 ? gLaid.erase(i) : std::next(i);
    static double sweep = 0;
    if (nowSec() - sweep > 5) { sweep = nowSec(); std::lock_guard<std::mutex> l(gImgM);
        for (auto i = gImg.begin(); i != gImg.end();) i = !i->second.busy && nowSec() - i->second.used > 90 ? gImg.erase(i) : std::next(i); }
    in.pressed = in.released = in.back = in.enter = in.esc = in.paste = false; in.wheel = 0; in.nav = 0; in.chars.clear();
}

static ID2D1Brush* br(uint32_t c, float a) { gBr->SetColor(D2D1::ColorF(c, a)); return gBr.Get(); }
static D2D1_RECT_F rc(Rect r) { return { r.x, r.y, r.r(), r.b() }; }
static float corner(Rect r) { float m = std::min(r.w, r.h); return m >= 18 ? 6.f : m >= 8 ? 3.f : m >= 4 ? 1.f : 0.f; }
void rect(Rect r, uint32_t c, float a) { gDc->FillRectangle(rc(r), br(c, a)); }
void round(Rect r, float k, uint32_t c, float a) { gDc->FillRoundedRectangle(D2D1::RoundedRect(rc(r), k, k), br(c, a)); }
void fill(Rect r, uint32_t c, float a) { float k = corner(r); if (k) round(r, k, c, a); else rect(r, c, a); }
void stroke(Rect r, uint32_t c, float a, float w) { float k = corner(r); gDc->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.x + .5f, r.y + .5f, r.r() - .5f, r.b() - .5f), k, k), br(c, a), w); }
void line(float a, float b, float c, float d, uint32_t col, float al, float w) { gDc->DrawLine({ a, b }, { c, d }, br(col, al), w); }
void circle(float x, float y, float r, uint32_t c, float a) { gDc->FillEllipse(D2D1::Ellipse({ x, y }, r, r), br(c, a)); }
void polyline(const std::vector<D2D1_POINT_2F>& p, uint32_t c, float w, float to) {
    if (p.size() < 2) return;
    auto build = [&](bool closed) { ComPtr<ID2D1PathGeometry> g; ComPtr<ID2D1GeometrySink> s; gFac->CreatePathGeometry(&g); g->Open(&s);
        s->BeginFigure(closed ? D2D1::Point2F(p[0].x, to) : p[0], closed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW); s->AddLines(p.data(), (UINT32)p.size());
        if (closed) s->AddLine({ p.back().x, to }); s->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN); s->Close(); return g; };
    if (to >= 0) {       // AreaChart: 下へ向かって透明になる塗り
        float top = to; for (auto& q : p) top = std::min(top, q.y); D2D1_GRADIENT_STOP s[2] = { { 0, D2D1::ColorF(c, 0.4f) }, { 1, D2D1::ColorF(c, 0) } }; ComPtr<ID2D1GradientStopCollection> g; ComPtr<ID2D1LinearGradientBrush> b; gDc->CreateGradientStopCollection(s, 2, &g);
        if (g) gDc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({ 0, top }, { 0, to }), g.Get(), &b); if (b) gDc->FillGeometry(build(true).Get(), b.Get());
    }
    gDc->DrawGeometry(build(false).Get(), br(c, 1), w);
}
void text(Rect r, const std::wstring& raw, Font f, uint32_t c, Align a, bool wrap, float alpha) {
    const std::wstring& s = i18n::tr(raw); if (s.empty() || r.w <= 0 || r.h <= 0) return;
    uint64_t key = hashOf(s, { f, a, wrap, (int)(r.w * 8), (int)(r.h * 8) }); Laid& q = gLaid[key]; q.used = gFrameNo;
    if (q.l && q.s == s) { gDc->DrawTextLayout({ r.x, r.y }, q.l.Get(), br(c, alpha), D2D1_DRAW_TEXT_OPTIONS_CLIP | D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT); return; }
    auto* t = gFmt[f].Get();
    t->SetTextAlignment(a == Left ? DWRITE_TEXT_ALIGNMENT_LEADING : a == Center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_TRAILING);
    t->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP); t->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    q.s = s; q.l.Reset(); if (SUCCEEDED(gDw->CreateTextLayout(s.c_str(), (UINT32)s.size(), t, r.w, r.h, &q.l))) gDc->DrawTextLayout({ r.x, r.y }, q.l.Get(), br(c, alpha), D2D1_DRAW_TEXT_OPTIONS_CLIP | D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
}
float textWidth(const std::wstring& raw, Font f) {
    const std::wstring& s = i18n::tr(raw); if (gWidth.size() > 6000) gWidth.clear(); auto& q = gWidth[hashOf(s, { f })]; if (q.first == s && !s.empty()) return q.second;
    ComPtr<IDWriteTextLayout> l; DWRITE_TEXT_METRICS m{}; gFmt[f]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    if (FAILED(gDw->CreateTextLayout(s.c_str(), (UINT32)s.size(), gFmt[f].Get(), 4000, 100, &l))) return 0;
    l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING); l->GetMetrics(&m); q = { s, m.widthIncludingTrailingWhitespace }; return q.second;
}
void clip(Rect r) { gDc->PushAxisAlignedClip(rc(r), D2D1_ANTIALIAS_MODE_ALIASED); if (!gClips.empty()) { Rect c = gClips.back(); float x = std::max(r.x, c.x), y = std::max(r.y, c.y); r = { x, y, std::min(r.r(), c.r()) - x, std::min(r.b(), c.b()) - y }; } gClips.push_back(r); }
void unclip() { gDc->PopAxisAlignedClip(); gClips.pop_back(); }

void block(Rect r) { gBlock.push_back(r); }
bool blocked(float x, float y) { for (auto& r : gBlockPrev) if (r.has(x, y)) return true; return false; }
void focus(const char* id) { gFocus = id; gFocusSeen = true; }
bool typing() { return !gFocus.empty(); }
bool hot(Rect r) { return !gDrag && r.has(in.mx, in.my) && (gClips.empty() || gClips.back().has(in.mx, in.my)); }
bool clicked(Rect r) { return in.pressed && hot(r); }

void panel(Rect r, const std::wstring& title, const std::wstring& note) {
    block(r); round(r, 10, Card, 0.94f); gDc->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.x + .5f, r.y + .5f, r.r() - .5f, r.b() - .5f), 10, 10), br(Line, 1), 1);
    if (title.empty()) return; float n = note.empty() ? 0 : textWidth(note, Small);
    text({ r.x + 13, r.y + 4, r.w - 30 - n, 26 }, title, Body, White); if (n) text({ r.x + 12, r.y + 4, r.w - 25, 26 }, note, Small, Dim, Right);
}
bool button(Rect r, const std::wstring& s, bool active, uint32_t c) {
    bool h = hot(r); if (active && c == Accent) { fill(r, c, h ? 1.f : 0.88f); } else { fill(r, active ? c : h ? Line : Raise, active ? 0.18f : 0.9f); stroke(r, active ? c : h ? 0x3F3F46 : Line, active ? 0.6f : 1); }
    bool tight = textWidth(s, Small) > r.w - 10; float p = tight ? 2.f : 5.f; text({ r.x + p, r.y, r.w - 2 * p, r.h }, s, tight ? Tiny : Small, active ? White : h ? White : c == Accent || c == Dim ? Text : c, Center); return clicked(r);
}
bool iconButton(Rect r, const wchar_t* g, uint32_t c) { bool h = hot(r); if (h) fill(r, Line, 1); float x = r.x + r.w / 2, y = r.y + r.h / 2; if (*g == 0xE8BB) { line(x - 4.5f, y - 4.5f, x + 4.5f, y + 4.5f, h ? White : c); line(x - 4.5f, y + 4.5f, x + 4.5f, y - 4.5f, h ? White : c); } else text(r, g, Icon, h ? White : c, Center); return clicked(r); }
bool toggle(Rect r, bool& v) {
    static std::unordered_map<const void*, float> pos; float& k = pos.try_emplace(&v, v ? 1.f : 0.f).first->second; k += ((v ? 1.f : 0.f) - k) * (1 - powf(0.75f, gStep));
    Rect t{ r.r() - 36, r.y + r.h / 2 - 10, 36, 20 }; round(t, 10, 0x3F3F46, 1); round(t, 10, Accent, k); circle(t.x + 10 + 16 * k, t.y + 10, 7.5f, White); if (clicked(r)) { v = !v; return true; } return false;
}
float badge(float right, float y, const std::wstring& s, uint32_t c) { float w = textWidth(s, Tiny) + 14; Rect r{ right - w, y, w, 18 }; round(r, 5, c, 0.13f); gDc->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.x + .5f, r.y + .5f, r.r() - .5f, r.b() - .5f), 5, 5), br(c, 0.4f), 1); text(r, s, Tiny, c, Center); return w; }
static std::wstring clipboard() {
    std::wstring s; if (!OpenClipboard(nullptr)) return s;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* p = (const wchar_t*)GlobalLock(h)) { s = p; GlobalUnlock(h); }
    CloseClipboard(); return s;
}
bool textbox(const char* id, Rect r, std::wstring& v, const std::wstring& hint, bool secret) {
    if (in.pressed) { if (hot(r)) gFocus = id; else if (gFocus == id) gFocus.clear(); }
    bool f = gFocus == id, done = false; if (f) gFocusSeen = true;
    if (f) {
        std::wstring add = in.chars; if (in.paste) add += clipboard();
        for (wchar_t c : add) if (c >= 32 && c != 127 && v.size() < 600) v += c;
        if (in.back && !v.empty()) { v.pop_back(); if (!v.empty() && v.back() >= 0xD800 && v.back() < 0xDC00) v.pop_back(); }
        done = in.enter;
    }
    fill(r, Bg, 0.9f); stroke(r, f ? Accent : hot(r) ? 0x3F3F46 : Line, 1, f ? 1.6f : 1);
    Rect t{ r.x + 8, r.y, r.w - 16, r.h }; std::wstring s = secret ? std::wstring(std::min<size_t>(v.size(), 40), L'•') : v;
    if (s.empty() && !f) text(t, hint, Small, Dim);
    else {
        float w = textWidth(s, Small), dx = std::max(0.f, w - t.w + 4); clip(t); text({ t.x - dx, t.y, w + 20, t.h }, s, Small, White);
        if (f && fmodf(time(), 1) < 0.55f) fill({ t.x - dx + w + 1, t.y + 5, 1.5f, t.h - 10 }, Accent);
        unclip();
    }
    return done;
}
bool slider(Rect r, float& v, float lo, float hi) {
    bool h = hot(r); if (in.pressed && h) gDrag = &v;
    float y = r.y + r.h / 2, k = (v - lo) / (hi - lo); bool ch = false;
    if (gDrag == &v && in.down) { float n = lo + std::clamp((in.mx - r.x) / r.w, 0.f, 1.f) * (hi - lo); ch = n != v; v = n; }
    round({ r.x, y - 2, r.w, 4 }, 2, 0x3F3F46); round({ r.x, y - 2, r.w * k, 4 }, 2, Accent); circle(r.x + r.w * k, y, h || gDrag == &v ? 7.f : 6.f, White);
    return ch;
}
void list(Rect r, Scroll& s, size_t n, float rowH, const std::function<void(size_t, Rect)>& row) {
    float total = n * rowH, mx = std::max(0.f, total - r.h);
    if (hot(r)) s.target -= in.wheel * rowH * 3;
    Rect bar{ r.r() - 9, r.y, 9, r.h }; float th = std::max(24.f, r.h * r.h / std::max(total, 1.f));
    if (mx > 0) { if (in.pressed && hot(bar)) gDrag = &s; if (gDrag == &s && in.down) s.target = s.pos = std::clamp((in.my - r.y - th / 2) / (r.h - th), 0.f, 1.f) * mx; }
    s.target = std::clamp(s.target, 0.f, mx); s.pos += (s.target - s.pos) * (1 - powf(0.65f, gStep)); if (fabsf(s.pos - s.target) < 0.5f) s.pos = s.target;
    clip(r); float w = r.w - (mx > 0 ? 10 : 0);
    for (size_t i = (size_t)(std::max(0.f, s.pos) / rowH); i < n; i++) { float y = r.y + i * rowH - s.pos; if (y > r.b()) break; row(i, { r.x, y, w, rowH }); }
    if (mx > 0) { round({ r.r() - 5, r.y + s.pos / mx * (r.h - th), 4, th }, 2, gDrag == &s ? 0x71717A : 0x3F3F46); }
    unclip();
}

static void drawBitmap(Rect r, ID2D1Bitmap* b, float aspect, bool cover, Zoom z) {
    float k = r.w / r.h; Rect d = r;
    if ((aspect > k) != cover) { d.h = r.w / aspect; d.y = r.y + (r.h - d.h) / 2; } else { d.w = r.h * aspect; d.x = r.x + (r.w - d.w) / 2; }
    if (z.k > 1.001f) { d.w *= z.k; d.h *= z.k; d.x = r.x + r.w / 2 - d.w * z.cx; d.y = r.y + r.h / 2 - d.h * z.cy; }
    clip(r); gDc->DrawBitmap(b, rc(d), 1, z.k > 1.001f ? D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC : D2D1_INTERPOLATION_MODE_LINEAR); unclip();
}
ImageState image(Rect r, const std::string& url, double refresh, bool cover, Zoom z) {
    if (url.rfind("http", 0) != 0) return ImageState::Failed;
    std::lock_guard<std::mutex> l(gImgM); Img& m = gImg[url]; double now = nowSec(); m.used = now;
    if (!m.busy && (m.t == 0 || (refresh > 0 && now - m.t > refresh) || (m.fail && now - m.t > 30))) {
        m.busy = true;
        post([url, refresh] {
            std::string u = url; if (refresh > 0) u += (u.find('?') == std::string::npos ? "?" : "&") + std::string("t=") + std::to_string((long long)nowSec());
            HttpResult h = httpGet(u, "", 15000); auto t = std::make_shared<feeds::Texture>(); bool ok = h.ok() && feeds::decodeImage(h.body, *t, 1280);
            std::lock_guard<std::mutex> g(gImgM); Img& x = gImg[url]; x.busy = false; x.t = nowSec(); x.fail = !ok; if (ok) x.ready = t;
        });
    }
    if (m.ready) {
        m.bmp.Reset(); gDc->CreateBitmap({ (UINT32)m.ready->w, (UINT32)m.ready->h }, m.ready->px.data(), m.ready->w * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &m.bmp);
        m.ready.reset();
    }
    if (m.bmp) { auto s = m.bmp->GetPixelSize(); drawBitmap(r, m.bmp.Get(), (float)s.width / s.height, cover, z); return ImageState::Ready; }
    return m.fail ? ImageState::Failed : ImageState::Loading;
}
void surface(Rect r, ID3D11Texture2D* t, float aspect, bool cover, Zoom z) {
    ComPtr<IDXGISurface> s; ComPtr<ID2D1Bitmap1> b; if (FAILED(t->QueryInterface(IID_PPV_ARGS(&s)))) return;
    if (SUCCEEDED(gDc->CreateBitmapFromDxgiSurface(s.Get(), D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &b))) drawBitmap(r, b.Get(), aspect, cover, z);
}
void caption(ID3D11Texture2D* t, float dpi, const std::wstring& s) {
    ComPtr<IDXGISurface> f; ComPtr<ID2D1Bitmap1> b; if (s.empty() || FAILED(t->QueryInterface(IID_PPV_ARGS(&f))) || FAILED(gDc->CreateBitmapFromDxgiSurface(f.Get(), D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), dpi, dpi), &b))) return;
    gDc->SetTarget(b.Get()); gDc->SetDpi(dpi, dpi); gDc->BeginDraw(); auto z = b->GetSize(); float w = std::min(textWidth(s, Small) + 20, z.width - 16); Rect r{ z.width - w - 8, z.height - 30, w, 22 }; fill(r, Bg, 0.6f); text({ r.x + 10, r.y, r.w - 12, r.h }, s, Small, White); gDc->EndDraw(); gDc->SetTarget(nullptr);
}
void logo(Rect r, float alpha) {
    static ComPtr<ID2D1Bitmap1> b; static bool tried = false;
    if (!tried) { tried = true; HRSRC h = FindResourceW(nullptr, L"APPLOGO", RT_RCDATA); HGLOBAL g = h ? LoadResource(nullptr, h) : nullptr; feeds::Texture t; if (g && feeds::decodeImage(std::string((const char*)LockResource(g), SizeofResource(nullptr, h)), t)) { for (auto& p : t.px) { uint32_t a = p >> 24; p = a << 24 | ((p >> 16 & 255) * a / 255) << 16 | ((p >> 8 & 255) * a / 255) << 8 | (p & 255) * a / 255; } gDc->CreateBitmap({ (UINT32)t.w, (UINT32)t.h }, t.px.data(), t.w * 4, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &b); } }
    if (b) gDc->DrawBitmap(b.Get(), rc(r), alpha, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC); else round(r, 8, Accent, alpha);
}
void scanlines(Rect r) { if (gScan) gDc->FillRectangle(rc(r), gScan.Get()); }
}
