#include "media.h"
#include "feeds.h"
#include "net.h"
#include <thread>
#include <mfapi.h>
#include <mfmediaengine.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfuuid.lib")
using namespace Microsoft::WRL;

namespace media {
static std::atomic<int> gState{ 0 }; static std::atomic<int> gErr{ 0 }; static std::atomic<unsigned> gSerial{ 0 }; static std::atomic<bool> gEnded{ false };
static ComPtr<ID3D11Device> gDev; static ComPtr<IMFMediaEngineClassFactory> gFac; static ComPtr<IMFDXGIDeviceManager> gMgr;
static ComPtr<IMFMediaEngine> gEng; static ComPtr<ID3D11Texture2D> gTex; static bool gFrame = false; static float gVol = 0.5f; static std::wstring gTitle;

struct Notify : RuntimeClass<RuntimeClassFlags<ClassicCom>, IMFMediaEngineNotify> {
    unsigned serial = 0;
    STDMETHODIMP EventNotify(DWORD e, DWORD_PTR p1, DWORD) override {
        if (serial != gSerial) return S_OK;     // 切替前の再生からの遅延通知は無視
        if (e == MF_MEDIA_ENGINE_EVENT_PLAYING) gState = 2;
        else if (e == MF_MEDIA_ENGINE_EVENT_WAITING && gState == 2) gState = 1;
        else if (e == MF_MEDIA_ENGINE_EVENT_ERROR) { gErr = (int)p1; gState = 3; }
        else if (e == MF_MEDIA_ENGINE_EVENT_ENDED) { gState = 0; gEnded = true; }
        return S_OK;
    }
};

bool init(ID3D11Device* d) {
    gDev = d; UINT tok = 0;
    if (FAILED(MFStartup(MF_VERSION)) || FAILED(MFCreateDXGIDeviceManager(&tok, &gMgr)) || FAILED(gMgr->ResetDevice(d, tok))) return false;
    return SUCCEEDED(CoCreateInstance(CLSID_MFMediaEngineClassFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&gFac)));
}
void stop() {
    ++gSerial; gState = 0; gEnded = false; gFrame = false; gTitle.clear();
    if (gEng) { ComPtr<IMFMediaEngine> e; e.Swap(gEng); post([e] { e->Shutdown(); }); }     // 通信待ちで画面を止めない
}
void play(const std::string& url, const std::wstring& t) {
    stop(); gTitle = t;
    if (!gFac || (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0)) { gState = 3; gErr = 4; return; }
    ComPtr<IMFAttributes> a; auto n = Make<Notify>(); n->serial = gSerial; gTitle = t;
    MFCreateAttributes(&a, 3); a->SetUnknown(MF_MEDIA_ENGINE_CALLBACK, n.Get()); a->SetUnknown(MF_MEDIA_ENGINE_DXGI_MANAGER, gMgr.Get()); a->SetUINT32(MF_MEDIA_ENGINE_VIDEO_OUTPUT_FORMAT, DXGI_FORMAT_B8G8R8A8_UNORM);
    if (FAILED(gFac->CreateInstance(0, a.Get(), &gEng))) { gState = 3; gErr = 4; return; }
    gState = 1; gEng->SetVolume(gVol); gEng->SetAutoPlay(TRUE);
    BSTR b = SysAllocString(W(url).c_str()); gEng->SetSource(b); SysFreeString(b); gEng->Play();
}
void wait(const std::wstring& t) { stop(); gTitle = t; gState = 1; }
void pause(bool on) { if (!gEng) return; if (on) gEng->Pause(); else gEng->Play(); }
bool paused() { return gEng && gEng->IsPaused(); }
double position() { return gEng ? gEng->GetCurrentTime() : 0; }
double duration() { double d = gEng ? gEng->GetDuration() : 0; return std::isfinite(d) && d > 0 ? d : 0; }
void seek(double s) { if (gEng) gEng->SetCurrentTime(std::max(0.0, s)); }
void setVolume(float v) { gVol = std::clamp(v, 0.f, 1.f); if (gEng) gEng->SetVolume(gVol); }
float volume() { return gVol; }
bool hasVideo() { return gFrame; }
bool takeEnded() { return gEnded.exchange(false); }
State state() { return (State)gState.load(); }
std::wstring title() { return gTitle; }
std::wstring error() {
    switch (gErr) { case 2: return L"配信サーバーに接続できません"; case 3: return L"デコードできない形式です"; case 4: return L"配信停止中・地域制限、または非対応形式です"; default: return L"再生できません"; }
}
ID3D11Texture2D* frame(float& aspect) {
    LONGLONG pts; if (!gEng) return nullptr;
    if (gEng->HasVideo() && gEng->OnVideoStreamTick(&pts) == S_OK) {
        DWORD w = 0, h = 0; gEng->GetNativeVideoSize(&w, &h);
        if (w && h) {
            D3D11_TEXTURE2D_DESC d{}; if (gTex) gTex->GetDesc(&d);
            if (d.Width != w || d.Height != h) { gTex.Reset(); d = { w, h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE }; gDev->CreateTexture2D(&d, nullptr, &gTex); }
            RECT r{ 0, 0, (LONG)w, (LONG)h }; MFARGB bg{ 0, 0, 0, 255 };
            if (gTex && SUCCEEDED(gEng->TransferVideoFrame(gTex.Get(), nullptr, &r, &bg))) gFrame = true;
        }
    }
    if (!gFrame || !gTex) return nullptr;
    D3D11_TEXTURE2D_DESC d; gTex->GetDesc(&d); aspect = (float)d.Width / d.Height; return gTex.Get();
}

// ---------------------------------------------------------------- 監視カメラの同時再生
struct Shared { std::atomic<int> st{ 0 }; std::atomic<bool> quit{ false }; std::mutex m; std::string url; std::shared_ptr<feeds::Texture> pic; };      // st: 0 URL確認中 1 URL確定 2 終了・失敗
struct LiveNotify : RuntimeClass<RuntimeClassFlags<ClassicCom>, IMFMediaEngineNotify> {
    std::shared_ptr<Shared> s;
    STDMETHODIMP EventNotify(DWORD e, DWORD_PTR, DWORD) override { if (e == MF_MEDIA_ENGINE_EVENT_ERROR || e == MF_MEDIA_ENGINE_EVENT_ENDED) s->st = 2; return S_OK; }
};
struct Live {
    std::shared_ptr<Shared> s; ComPtr<IMFMediaEngine> eng; ComPtr<ID3D11Texture2D> tex; double used = 0, began = 0, last = 0, retry = 0; int fails = 0, frames = 0; bool mjpeg = false;
    void close() { if (s) s->quit = true; s.reset(); if (eng) { ComPtr<IMFMediaEngine> e; e.Swap(eng); post([e] { e->Shutdown(); }); } }
    void fail(double now) { close(); fails++; retry = now + std::min(60, 4 << std::min(fails, 4)); }
};
static std::map<std::string, Live> gLive;
size_t jpegCut(std::string& b, std::string& out) {
    size_t n = 0; for (;;) {
        size_t a = b.find("\xFF\xD8\xFF"); if (a == std::string::npos) { if (b.size() > 2) b.erase(0, b.size() - 2); return n; }
        size_t e = b.find("\xFF\xD9", a + 3); if (e == std::string::npos) { b.erase(0, a); if (b.size() > (8u << 20)) b.clear(); return n; }
        out = b.substr(a, e + 2 - a); b.erase(0, e + 2); n++;
    }
}
static void mjpegThread(std::shared_ptr<Shared> s, std::string url) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); std::string buf, jpg; int bad = 0;
    httpStream(url, [&](const char* p, size_t n) {
        if (s->quit) return false; buf.append(p, n); if (!jpegCut(buf, jpg)) return true;
        auto t = std::make_shared<feeds::Texture>(); if (!feeds::decodeImage(jpg, *t)) return ++bad < 20;
        std::lock_guard<std::mutex> l(s->m); s->pic = t; return true; });
    s->st = 2; CoUninitialize();
}
static bool ensure(ComPtr<ID3D11Texture2D>& t, UINT w, UINT h) {
    D3D11_TEXTURE2D_DESC d{}; if (t) t->GetDesc(&d); if (d.Width == w && d.Height == h) return true; t.Reset();
    d = { w, h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE }; return SUCCEEDED(gDev->CreateTexture2D(&d, nullptr, &t));
}
LiveView live(const std::string& key, const std::string& stream) {
    double now = nowSec(); Live& v = gLive[key]; v.used = now;
    if (!v.s) {
        if (now >= v.retry) { v.s = std::make_shared<Shared>(); v.began = v.last = now; auto s = v.s; post([s, stream] { std::string u = feeds::resolveStream(stream); { std::lock_guard<std::mutex> l(s->m); s->url = u; } s->st = u.empty() ? 2 : 1; }); }
    } else if (v.s->st == 2) v.fail(now);
    else if (v.s->st == 1 && !v.eng && !v.mjpeg) {
        std::string u; { std::lock_guard<std::mutex> l(v.s->m); u = v.s->url; }
        if (u.rfind("mjpeg+", 0) == 0) { v.mjpeg = true; std::thread(mjpegThread, v.s, u.substr(6)).detach(); }
        else {
            ComPtr<IMFAttributes> a; auto n = Make<LiveNotify>(); n->s = v.s; MFCreateAttributes(&a, 3); a->SetUnknown(MF_MEDIA_ENGINE_CALLBACK, n.Get()); a->SetUnknown(MF_MEDIA_ENGINE_DXGI_MANAGER, gMgr.Get()); a->SetUINT32(MF_MEDIA_ENGINE_VIDEO_OUTPUT_FORMAT, DXGI_FORMAT_B8G8R8A8_UNORM);
            if (!gFac || FAILED(gFac->CreateInstance(0, a.Get(), &v.eng))) v.fail(now);
            else { v.eng->SetMuted(TRUE); v.eng->SetAutoPlay(TRUE); v.eng->SetLoop(u.size() > 4 && u.compare(u.size() - 4, 4, ".mp4") == 0); BSTR b = SysAllocString(W(u).c_str()); v.eng->SetSource(b); SysFreeString(b); v.eng->Play(); }
        }
    }
    bool fresh = false;
    if (v.mjpeg && v.s) { std::shared_ptr<feeds::Texture> p; { std::lock_guard<std::mutex> l(v.s->m); p.swap(v.s->pic); } if (p && ensure(v.tex, (UINT)p->w, (UINT)p->h)) { ComPtr<ID3D11DeviceContext> c; gDev->GetImmediateContext(&c); c->UpdateSubresource(v.tex.Get(), 0, nullptr, p->px.data(), (UINT)p->w * 4, 0); fresh = true; } }
    LONGLONG pts; if (v.eng && v.eng->HasVideo() && v.eng->OnVideoStreamTick(&pts) == S_OK) {
        DWORD w = 0, h = 0; v.eng->GetNativeVideoSize(&w, &h); RECT r{ 0, 0, (LONG)w, (LONG)h }; MFARGB bg{ 0, 0, 0, 255 }; if (w && h && ensure(v.tex, w, h) && SUCCEEDED(v.eng->TransferVideoFrame(v.tex.Get(), nullptr, &r, &bg))) fresh = true; }
    if (fresh) { v.frames++; v.last = now; v.fails = 0; } else if (v.s && now - v.last > 25) v.fail(now);      // 止まった配信はつなぎ直す
    if (!v.s) v.mjpeg = false;
    LiveView o; o.lastFrame = v.last; o.frames = v.frames; o.failed = v.fails > 0 && !v.frames;
    if (v.frames && v.tex) { o.tex = v.tex.Get(); D3D11_TEXTURE2D_DESC d; v.tex->GetDesc(&d); o.aspect = (float)d.Width / d.Height; } return o;
}
void liveTick() { double now = nowSec(); for (auto i = gLive.begin(); i != gLive.end();) if (now - i->second.used > (i->second.s ? 1.5 : 120)) { i->second.close(); i = gLive.erase(i); } else ++i; }
LiveStats liveStats() { LiveStats r; double now = nowSec(); for (auto& x : gLive) { r.open++; r.playing += x.second.frames > 0 && now - x.second.last < 12; } return r; }
}
