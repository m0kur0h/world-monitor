#include "common.h"
#include "i18n.h"
#include <condition_variable>
#include <cstdarg>
#include <deque>
#include <thread>

std::wstring W(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
std::string U8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring lower(std::wstring s) {
    if (!s.empty()) CharLowerBuffW(s.data(), (DWORD)s.size());
    return s;
}
std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
std::string urlEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}
std::wstring fmt(const wchar_t* f, ...) {
    wchar_t b[1024];
    va_list a; va_start(a, f);
    _vsnwprintf_s(b, _TRUNCATE, i18n::tr(f), a);
    va_end(a);
    return b;
}
std::wstring rawFmt(const wchar_t* f, ...) {
    wchar_t b[1024];
    va_list a; va_start(a, f);
    _vsnwprintf_s(b, _TRUNCATE, f, a);
    va_end(a);
    return b;
}
std::wstring commas(double v) {
    std::wstring s = fmt(L"%.0f", std::fabs(v));
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, L",");
    return v < 0 ? L"-" + s : s;
}

double nowSec() {
    FILETIME f; GetSystemTimePreciseAsFileTime(&f);
    ULARGE_INTEGER u; u.LowPart = f.dwLowDateTime; u.HighPart = f.dwHighDateTime;
    return (double)(u.QuadPart - 116444736000000000ULL) / 1e7;
}
static double civil(int y, int m, int d, int H, int M, double S) {
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (era * 146097.0 + (double)doe - 719468.0) * 86400.0 + H * 3600.0 + M * 60.0 + S;
}
static double zone(const std::string& z) {  // "+0900" "+09:00" "GMT" "Z"
    size_t p = z.find_first_of("+-");
    if (p == std::string::npos) return 0;
    std::string d;
    for (size_t i = p + 1; i < z.size() && d.size() < 4; i++) if (isdigit((unsigned char)z[i])) d += z[i];
    if (d.size() < 4) return 0;
    double v = ((d[0] - '0') * 10 + d[1] - '0') * 3600.0 + ((d[2] - '0') * 10 + d[3] - '0') * 60.0;
    return z[p] == '-' ? -v : v;
}
double parseTime(const std::string& s) {
    int y, m, d, H = 0, M = 0; double S = 0;
    if (sscanf_s(s.c_str(), "%4d-%2d-%2dT%2d:%2d:%lf", &y, &m, &d, &H, &M, &S) >= 5)
        return civil(y, m, d, H, M, S) - (s.size() > 19 ? zone(s.substr(19)) : 0);
    size_t c = s.find(',');
    const char* p = s.c_str() + (c == std::string::npos ? 0 : c + 1);
    char mon[8] = {}; int sec = 0;
    if (sscanf_s(p, " %d %3s %d %d:%d:%d", &d, mon, (unsigned)sizeof mon, &y, &H, &M, &sec) >= 5) {
        static const char* names = "JanFebMarAprMayJunJulAugSepOctNovDec";
        const char* q = strstr(names, mon);
        if (!q) return 0;
        size_t col = s.rfind(':');
        return civil(y, (int)(q - names) / 3 + 1, d, H, M, sec) - (col == std::string::npos ? 0 : zone(s.substr(col)));
    }
    return 0;
}
std::wstring clockText(double t, bool local, bool withDate) {
    ULARGE_INTEGER u; u.QuadPart = (ULONGLONG)(t * 1e7) + 116444736000000000ULL;
    FILETIME f{ u.LowPart, u.HighPart }; SYSTEMTIME s, l;
    FileTimeToSystemTime(&f, &s);
    if (local) { SystemTimeToTzSpecificLocalTime(nullptr, &s, &l); s = l; }
    return withDate ? fmt(L"%04d-%02d-%02d %02d:%02d:%02d", s.wYear, s.wMonth, s.wDay, s.wHour, s.wMinute, s.wSecond)
                    : fmt(L"%02d:%02d:%02d", s.wHour, s.wMinute, s.wSecond);
}
std::wstring agoText(double t) {
    if (t <= 0) return L"--";
    double d = nowSec() - t;
    if (d < 0) d = 0;
    if (d < 60) return fmt(L"%d秒前", (int)d);
    if (d < 3600) return fmt(L"%d分前", (int)(d / 60));
    if (d < 86400) return fmt(L"%d時間前", (int)(d / 3600));
    return fmt(L"%d日前", (int)(d / 86400));
}

std::wstring dataDir() {
    static std::wstring dir = [] {
        wchar_t p[MAX_PATH * 4]; GetModuleFileNameW(nullptr, p, (DWORD)std::size(p));
        std::wstring s = p; s = s.substr(0, s.find_last_of(L'\\')) + L"\\data";
        CreateDirectoryW(s.c_str(), nullptr);
        return s;
    }();
    return dir;
}
bool readFile(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER n; GetFileSizeEx(h, &n);
    out.resize((size_t)n.QuadPart);
    DWORD r = 0; BOOL ok = out.empty() || ReadFile(h, out.data(), (DWORD)out.size(), &r, nullptr);
    CloseHandle(h);
    return ok && r == out.size();
}
bool writeFile(const std::wstring& path, const std::string& data) {
    // 一時ファイル経由で置き換え、途中終了で壊れたキャッシュを残さない
    std::wstring tmp = path + fmt(L".%lu.tmp", GetCurrentThreadId());
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; BOOL ok = WriteFile(h, data.data(), (DWORD)data.size(), &w, nullptr);
    CloseHandle(h);
    if (!ok || w != data.size()) { DeleteFileW(tmp.c_str()); return false; }
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}
double fileAge(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) return 1e18;
    ULARGE_INTEGER u; u.LowPart = a.ftLastWriteTime.dwLowDateTime; u.HighPart = a.ftLastWriteTime.dwHighDateTime;
    return nowSec() - (double)(u.QuadPart - 116444736000000000ULL) / 1e7;
}

void post(std::function<void()> job) {
    struct Pool { std::mutex m; std::condition_variable cv; std::deque<std::function<void()>> q; };
    static Pool* p = [] {
        auto* n = new Pool;     // 終了時は_exitするため解放しない
        for (int i = 0; i < 10; i++) std::thread([n] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            for (;;) {
                std::function<void()> j;
                { std::unique_lock<std::mutex> l(n->m); n->cv.wait(l, [&] { return !n->q.empty(); }); j = std::move(n->q.front()); n->q.pop_front(); }
                try { j(); } catch (...) {}
            }
        }).detach();
        return n;
    }();
    { std::lock_guard<std::mutex> l(p->m); p->q.push_back(std::move(job)); }
    p->cv.notify_one();
}
