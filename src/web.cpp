#include "web.h"
#include "common.h"
#include <functional>
#include <objidl.h>
#include <shlwapi.h>
#include <wrl/client.h>
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "advapi32.lib")
using Microsoft::WRL::ComPtr;

// WebView2 の公開インターフェースのうち、使うものだけを宣言する。並び順は公式の定義と同じ。使わない関数は skip で場所だけ取る
#define CALL virtual HRESULT STDMETHODCALLTYPE
#define SKIP(n) CALL skip##n() = 0;
namespace {
using Token = long long;
struct ICore;
struct DECLSPEC_UUID("e562e4f0-d7fa-43ac-8d71-c05150499f00") ISet : IUnknown { SKIP(1) SKIP(2) SKIP(3) SKIP(4) SKIP(5) SKIP(6) SKIP(7) CALL put_StatusBar(BOOL) = 0; SKIP(9) CALL put_DevTools(BOOL) = 0; SKIP(11) SKIP(12) SKIP(13) CALL put_HostObjects(BOOL) = 0; };
struct DECLSPEC_UUID("34acb11c-fc37-4418-9132-f9c21d1eafb9") INewArgs : IUnknown { CALL get_Uri(LPWSTR*) = 0; SKIP(2) SKIP(3) CALL put_Handled(BOOL) = 0; };
struct DECLSPEC_UUID("76eceacb-0462-4d94-ac83-423a6793775e") ICore : IUnknown {
    CALL get_Settings(ISet**) = 0; CALL get_Source(LPWSTR*) = 0; CALL Navigate(LPCWSTR) = 0; SKIP(4)
    SKIP(5) SKIP(6) SKIP(7) SKIP(8) SKIP(9) SKIP(10) SKIP(11) SKIP(12) SKIP(13) SKIP(14) SKIP(15) SKIP(16) SKIP(17) SKIP(18) SKIP(19) SKIP(20) SKIP(21) SKIP(22) SKIP(23) SKIP(24)
    SKIP(25) SKIP(26) SKIP(27) CALL CapturePreview(int fmt, IStream*, IUnknown* done) = 0; CALL Reload() = 0;
    SKIP(30) SKIP(31) SKIP(32) SKIP(33) SKIP(34) SKIP(35) CALL get_CanGoBack(BOOL*) = 0; SKIP(37) CALL GoBack() = 0; SKIP(39) SKIP(40) SKIP(41)
    CALL add_NewWindowRequested(IUnknown*, Token*) = 0; SKIP(43) SKIP(44) SKIP(45) CALL get_DocumentTitle(LPWSTR*) = 0;
};
struct DECLSPEC_UUID("4d00c0d1-9434-4eb6-8078-8697a560334f") ICtl : IUnknown {
    SKIP(1) CALL put_IsVisible(BOOL) = 0; SKIP(3) CALL put_Bounds(RECT) = 0; SKIP(5) SKIP(6) SKIP(7) SKIP(8) SKIP(9) SKIP(10) SKIP(11) SKIP(12) SKIP(13) SKIP(14) SKIP(15) SKIP(16) SKIP(17) SKIP(18) SKIP(19) SKIP(20)
    CALL Moved() = 0; CALL Close() = 0; CALL get_Core(ICore**) = 0;
};
struct Color { BYTE a, r, g, b; };
struct DECLSPEC_UUID("c979903e-d4ca-4228-92eb-47ee3fa96eab") ICtl2 : ICtl { SKIP(24) CALL put_Background(Color) = 0; };
struct DECLSPEC_UUID("b96d755e-0319-4e92-a296-23436f46a1fc") IEnv : IUnknown { CALL CreateController(HWND, IUnknown*) = 0; };

// 完了通知と発生通知の受け口。引数が2つの Invoke だけを持つ
template <class A, class B> struct Call : IUnknown {
    LONG n = 1; IID id; std::function<HRESULT(A, B)> f;
    Call(const wchar_t* iid, std::function<HRESULT(A, B)> g) : f(std::move(g)) { IIDFromString(iid, &id); }
    STDMETHODIMP QueryInterface(REFIID i, void** o) override { if (i == IID_IUnknown || i == id) { *o = this; AddRef(); return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&n); }
    STDMETHODIMP_(ULONG) Release() override { LONG k = InterlockedDecrement(&n); if (!k) delete this; return k; }
    virtual HRESULT STDMETHODCALLTYPE Invoke(A a, B b) { return f(a, b); }
};
template <class A, class B> ComPtr<IUnknown> handler(const wchar_t* iid, std::function<HRESULT(A, B)> f) { ComPtr<IUnknown> p; p.Attach(new Call<A, B>(iid, std::move(f))); return p; }
}

namespace web {
static State gState = State::None; static ComPtr<IEnv> gEnv; static ComPtr<ICtl> gCtl; static ComPtr<ICore> gCore; static std::wstring gWant; static HWND gParent; static unsigned gTry = 0;
static RECT gRect{}; static bool gShown = false;

static std::wstring runtimeDll() {
    static std::wstring found; static bool done = false; if (done) return found; done = true; const wchar_t* id = L"\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
    struct { HKEY root; const wchar_t* path; } at[] = { { HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\Clients" }, { HKEY_CURRENT_USER, L"Software\\Microsoft\\EdgeUpdate\\Clients" } };
    for (auto& a : at) { wchar_t v[64] = {}, d[MAX_PATH] = {}; DWORD nv = sizeof v, nd = sizeof d; std::wstring k = a.path; k += id; if (RegGetValueW(a.root, k.c_str(), L"pv", RRF_RT_REG_SZ, nullptr, v, &nv) || RegGetValueW(a.root, k.c_str(), L"location", RRF_RT_REG_SZ, nullptr, d, &nd)) continue;
        std::wstring f = std::wstring(d) + L"\\" + v + L"\\EBWebView\\x64\\EmbeddedBrowserWebView.dll"; if (GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES) { found = f; break; } }
    return found;
}
bool available() { return !runtimeDll().empty() && gState != State::Failed; }
State state() { return gState; }
static bool allowed(const std::wstring& u) { return u.rfind(L"https://", 0) == 0 || u.rfind(L"http://", 0) == 0; }
static HRESULT fail() { gState = State::Failed; gCore.Reset(); gCtl.Reset(); return S_OK; }

static HRESULT ready(ICtl* c) {
    gCtl = c; if (FAILED(c->get_Core(&gCore)) || !gCore) return fail();
    ComPtr<ISet> s; if (SUCCEEDED(gCore->get_Settings(&s)) && s) { s->put_StatusBar(FALSE); s->put_DevTools(FALSE); s->put_HostObjects(FALSE); }
    ComPtr<ICtl2> c2; if (SUCCEEDED(gCtl.As(&c2))) c2->put_Background({ 255, 255, 255, 255 });      // 背景色を決めていないページは白が前提
    Token t; gCore->add_NewWindowRequested(handler<ICore*, INewArgs*>(L"{d4c185fe-c81c-4989-97af-2d3fa7ab5651}", [](ICore*, INewArgs* a) -> HRESULT {      // 別の窓は開かず、同じ場所で開く
        LPWSTR u = nullptr; a->put_Handled(TRUE); if (SUCCEEDED(a->get_Uri(&u)) && u) { if (allowed(u) && gCore) gCore->Navigate(u); CoTaskMemFree(u); } return S_OK; }).Get(), &t);
    gCtl->put_Bounds(gRect); gCtl->put_IsVisible(gShown); gCore->Navigate(gWant.c_str()); gState = State::Ready; return S_OK;
}
static HRESULT makeController() {
    unsigned me = gTry; return gEnv->CreateController(gParent, handler<HRESULT, ICtl*>(L"{6c4819f3-c9b7-4260-8127-c9f5bde7f68c}", [me](HRESULT hr, ICtl* c) -> HRESULT {
        if (me != gTry) { if (c) c->Close(); return S_OK; }      // 準備中に閉じられた
        return FAILED(hr) || !c ? fail() : ready(c); }).Get());
}
void open(HWND parent, const std::wstring& folder, const std::string& u) {
    gWant = W(u); if (!allowed(gWant)) return; gParent = parent; if (gCore) { gCore->Navigate(gWant.c_str()); return; } if (gState == State::Starting) return;
    std::wstring dll = runtimeDll(); if (dll.empty()) { gState = State::Failed; return; } gState = State::Starting; gTry++; if (gEnv) { if (FAILED(makeController())) fail(); return; }
    using Create = HRESULT(STDAPICALLTYPE*)(bool, int, PCWSTR, IUnknown*, IUnknown*); HMODULE m = LoadLibraryExW(dll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH); auto f = m ? (Create)GetProcAddress(m, "CreateWebViewEnvironmentWithOptionsInternal") : nullptr; if (!f) { fail(); return; }
    HRESULT hr = f(true, 0, folder.c_str(), nullptr, handler<HRESULT, IEnv*>(L"{4e8a3389-c9d8-4bd2-b6b5-124fee6cc14d}", [](HRESULT r, IEnv* e) -> HRESULT {
        if (FAILED(r) || !e) return fail(); gEnv = e; if (gState != State::Starting) return S_OK; if (FAILED(makeController())) fail(); return S_OK; }).Get());
    if (FAILED(hr)) fail();
}
void place(const RECT* r) {
    bool show = r != nullptr; if (r && memcmp(r, &gRect, sizeof gRect)) { gRect = *r; if (gCtl) gCtl->put_Bounds(gRect); }
    if (show != gShown) { gShown = show; if (gCtl) gCtl->put_IsVisible(show); if (!show && gParent && IsChild(gParent, GetFocus())) SetFocus(gParent); }
}
void close() { gTry++; if (gCtl) gCtl->Close(); gCore.Reset(); gCtl.Reset(); if (gState != State::Failed) gState = State::None; gShown = false; if (gParent) SetFocus(gParent); }
static std::wstring take(HRESULT hr, LPWSTR s) { std::wstring o = SUCCEEDED(hr) && s ? s : L""; if (s) CoTaskMemFree(s); return o; }
std::wstring title() { if (!gCore) return {}; LPWSTR s = nullptr; HRESULT h = gCore->get_DocumentTitle(&s); return take(h, s); }
std::string url() { if (!gCore) return U8(gWant); LPWSTR s = nullptr; HRESULT h = gCore->get_Source(&s); std::wstring u = take(h, s); return U8(allowed(u) ? u : gWant); }
bool canBack() { BOOL b = FALSE; return gCore && SUCCEEDED(gCore->get_CanGoBack(&b)) && b; }
void back() { if (gCore) gCore->GoBack(); }
void reload() { if (gCore) gCore->Reload(); }
void capture(const std::wstring& png) {
    ComPtr<IStream> s; if (!gCore || FAILED(SHCreateStreamOnFileEx(png.c_str(), STGM_CREATE | STGM_WRITE, FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &s))) return;
    ComPtr<IUnknown> h; h.Attach(new Call<HRESULT, void*>(L"{697e05e9-3d8f-45fa-96f4-8ffe1ededaf5}", [s](HRESULT, void*) -> HRESULT { s->Commit(0); return S_OK; })); gCore->CapturePreview(0, s.Get(), h.Get());
}
}
