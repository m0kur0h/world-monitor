#include "net.h"
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")

namespace {
constexpr size_t kMaxBody = 96u << 20;

struct Handle {
    HINTERNET h = nullptr;
    Handle(HINTERNET x = nullptr) : h(x) {}
    ~Handle() { if (h) WinHttpCloseHandle(h); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    operator HINTERNET() const { return h; }
};

HINTERNET session() {
    static HINTERNET s = [] {
        HINTERNET h = WinHttpOpen(L"WorldMonitor/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
        DWORD dec = WINHTTP_DECOMPRESSION_FLAG_ALL, h2 = WINHTTP_PROTOCOL_FLAG_HTTP2;
        WinHttpSetOption(h, WINHTTP_OPTION_DECOMPRESSION, &dec, sizeof dec);
        WinHttpSetOption(h, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &h2, sizeof h2);
        return h;
    }();
    return s;
}

bool crack(std::string url, std::wstring& host, std::wstring& path, INTERNET_PORT& port, bool& tls) {
    if (url.rfind("wss://", 0) == 0) url = "https://" + url.substr(6);
    std::wstring w = W(url);
    URL_COMPONENTS c{ sizeof c };
    c.dwHostNameLength = c.dwUrlPathLength = c.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(w.c_str(), 0, 0, &c)) return false;
    host.assign(c.lpszHostName, c.dwHostNameLength);
    path.assign(c.lpszUrlPath, c.dwUrlPathLength);
    if (c.dwExtraInfoLength) path.append(c.lpszExtraInfo, c.dwExtraInfoLength);
    size_t frag = path.find(L'#');
    if (frag != std::wstring::npos) path.resize(frag);
    if (path.empty()) path = L"/";
    port = c.nPort; tls = c.nScheme == INTERNET_SCHEME_HTTPS;
    return true;
}
}

static bool offline() { static const bool off = GetEnvironmentVariableW(L"WM_OFFLINE", nullptr, 0) > 0; return off; }      // 動作確認用: 通信が切れた状態
static HttpResult request(const std::string& url, const std::string& extra, int timeoutMs, bool compressed) {
    HttpResult r; if (offline()) { r.error = ERROR_WINHTTP_CANNOT_CONNECT; return r; }
    std::wstring host, path; INTERNET_PORT port; bool tls;
    if (!crack(url, host, path, port, tls)) return r;
    Handle con(WinHttpConnect(session(), host.c_str(), port, 0));
    if (!con) return r;
    Handle req(WinHttpOpenRequest(con, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, tls ? WINHTTP_FLAG_SECURE : 0));
    if (!req) return r;
    WinHttpSetTimeouts(req, 10000, 10000, timeoutMs, timeoutMs);
    if (!compressed) { DWORD off = 0; WinHttpSetOption(req, WINHTTP_OPTION_DECOMPRESSION, &off, sizeof off); }
    // 認証ヘッダを付けた要求は、別ホストへ転送されてトークンが漏れないようリダイレクトを追わない
    if (!extra.empty()) {
        DWORD p = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &p, sizeof p);
    }
    std::wstring h = W("Accept: */*\r\n" + extra);
    if (!WinHttpSendRequest(req, h.c_str(), (DWORD)-1, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(req, nullptr)) { r.error = GetLastError(); return r; }
    DWORD code = 0, sz = sizeof code;
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &sz, nullptr);
    for (;;) {
        DWORD avail = 0, got = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) { r.error = GetLastError(); return r; }      // 途中切断は失敗扱い(status=0)
        if (!avail) break;
        size_t at = r.body.size();
        if (at + avail > kMaxBody) { r.body.clear(); return r; }
        r.body.resize(at + avail);
        if (!WinHttpReadData(req, r.body.data() + at, avail, &got)) { r.error = GetLastError(); return r; }
        r.body.resize(at + got);
        if (!got) break;
    }
    r.status = (int)code;
    return r;
}

HttpResult httpGet(const std::string& url, const std::string& extra, int timeoutMs) {
    HttpResult r = request(url, extra, timeoutMs, true);
    // 一部サーバー(Open-Meteo等)の圧縮応答はWinHTTPの自動展開が E_ABORT で失敗するため、非圧縮で取り直す
    if (!r.status && r.error == (DWORD)E_ABORT) r = request(url, extra, timeoutMs, false);
    return r;
}

int httpStream(const std::string& url, const std::function<bool(const char*, size_t)>& onData) {
    std::wstring host, path; INTERNET_PORT port; bool tls; if (offline() || !crack(url, host, path, port, tls)) return 0;
    Handle con(WinHttpConnect(session(), host.c_str(), port, 0)); if (!con) return 0;
    Handle req(WinHttpOpenRequest(con, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, tls ? WINHTTP_FLAG_SECURE : 0)); if (!req) return 0;
    WinHttpSetTimeouts(req, 10000, 10000, 15000, 15000); DWORD off = 0; WinHttpSetOption(req, WINHTTP_OPTION_DECOMPRESSION, &off, sizeof off);
    if (!WinHttpSendRequest(req, L"Accept: */*", (DWORD)-1, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(req, nullptr)) return 0;
    DWORD code = 0, sz = sizeof code; WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &sz, nullptr); if (code < 200 || code > 299) return (int)code;
    std::vector<char> b(65536); for (;;) { DWORD avail = 0, got = 0; if (!WinHttpQueryDataAvailable(req, &avail) || !avail || !WinHttpReadData(req, b.data(), std::min<DWORD>(avail, (DWORD)b.size()), &got) || !got || !onData(b.data(), got)) return (int)code; }
}

bool cachedGet(const std::string& url, const std::string& file, double maxAge, std::string& out) {
    static std::wstring dir = [] { std::wstring d = dataDir() + L"\\cache"; CreateDirectoryW(d.c_str(), nullptr); return d; }();
    std::wstring path = dir + L"\\" + W(file);
    if (fileAge(path) < maxAge && readFile(path, out) && !out.empty()) return true;
    HttpResult r = httpGet(url, "", 60000);
    if (r.ok() && !r.body.empty()) { out = std::move(r.body); writeFile(path, out); return true; }
    return readFile(path, out) && !out.empty();
}

bool webSocketRun(const std::string& url, const std::function<void(const std::string&)>& onText) {
    std::wstring host, path; INTERNET_PORT port; bool tls;
    if (offline() || !crack(url, host, path, port, tls)) return false;
    // WebSocketへの昇格はHTTP/1.1が必要なので専用セッションを使う
    Handle ses(WinHttpOpen(L"WorldMonitor/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
    Handle con(WinHttpConnect(ses, host.c_str(), port, 0));
    Handle req(con ? WinHttpOpenRequest(con, L"GET", path.c_str(), nullptr, nullptr, nullptr, tls ? WINHTTP_FLAG_SECURE : 0) : nullptr);
    if (!req) return false;
    WinHttpSetTimeouts(req, 10000, 10000, 15000, 30000);
    if (!WinHttpSetOption(req, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0)) return false;
    if (!WinHttpSendRequest(req, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(req, nullptr)) return false;
    Handle ws(WinHttpWebSocketCompleteUpgrade(req, 0));
    if (!ws) return false;
    std::string msg; std::vector<char> buf(65536); bool any = false;
    for (;;) {
        DWORD n = 0; WINHTTP_WEB_SOCKET_BUFFER_TYPE t;
        if (WinHttpWebSocketReceive(ws, buf.data(), (DWORD)buf.size(), &n, &t) != NO_ERROR || t == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) return any;
        if (msg.size() + n > kMaxBody) return any;
        msg.append(buf.data(), n);
        if (t == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) { any = true; onText(msg); msg.clear(); }
        else if (t == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) msg.clear();
    }
}

std::string xmlText(const std::string& in) {
    std::string s = trim(in);
    if (s.rfind("<![CDATA[", 0) == 0) { size_t e = s.find("]]>"); return s.substr(9, e == std::string::npos ? std::string::npos : e - 9); }
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '&') { o += s[i]; continue; }
        size_t e = s.find(';', i);
        if (e == std::string::npos || e - i > 10) { o += '&'; continue; }
        std::string k = s.substr(i + 1, e - i - 1);
        if (k == "amp") o += '&'; else if (k == "lt") o += '<'; else if (k == "gt") o += '>';
        else if (k == "quot") o += '"'; else if (k == "apos") o += '\''; else if (k == "nbsp") o += ' ';
        else if (k.size() > 1 && k[0] == '#') {
            unsigned long u = (k[1] == 'x' || k[1] == 'X') ? strtoul(k.c_str() + 2, nullptr, 16) : strtoul(k.c_str() + 1, nullptr, 10);
            if (u > 0 && u < 0x10000) o += U8(std::wstring(1, (wchar_t)u));
            else if (u < 0x110000) { u -= 0x10000; o += U8(std::wstring{ (wchar_t)(0xD800 + (u >> 10)), (wchar_t)(0xDC00 + (u & 0x3FF)) }); }
        } else { o += '&'; continue; }
        i = e;
    }
    return o;
}
static size_t openTag(const std::string& d, const std::string& tag, size_t from, size_t& bodyAt) {
    for (size_t p = from; (p = d.find("<" + tag, p)) != std::string::npos; p++) {
        char c = p + tag.size() + 1 < d.size() ? d[p + tag.size() + 1] : 0;
        if (c != '>' && c != ' ' && c != '\n' && c != '\t' && c != '\r') continue;
        size_t g = d.find('>', p);
        if (g == std::string::npos) return g;
        if (d[g - 1] == '/') continue;
        bodyAt = g + 1;
        return p;
    }
    return std::string::npos;
}
std::string xmlTag(const std::string& b, const char* tag) {
    size_t at; if (openTag(b, tag, 0, at) == std::string::npos) return {};
    size_t e = b.find(std::string("</") + tag + ">", at);
    return e == std::string::npos ? std::string() : xmlText(b.substr(at, e - at));
}
void xmlEach(const std::string& d, const char* tag, const std::function<void(const std::string&)>& f) {
    std::string close = std::string("</") + tag + ">";
    size_t p = 0, at;
    while (openTag(d, tag, p, at) != std::string::npos) {
        size_t e = d.find(close, at);
        if (e == std::string::npos) return;
        f(d.substr(at, e - at));
        p = e + close.size();
    }
}
