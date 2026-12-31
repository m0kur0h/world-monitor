// 共通ユーティリティ: 文字列変換・時刻・スレッドプール・スナップショット共有
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;
constexpr double kEarthKm = 6371.0;

std::wstring W(const std::string& utf8);
std::string U8(const std::wstring& w);
std::wstring lower(std::wstring s);
std::string trim(const std::string& s);
std::string urlEncode(const std::string& s);
std::wstring fmt(const wchar_t* f, ...);
std::wstring rawFmt(const wchar_t* f, ...);     // 翻訳しない。表示時に i18n::trNote で訳す文言に使う
std::wstring commas(double v);              // 1234567 -> 1,234,567

double nowSec();                            // Unix時刻(秒)
double parseTime(const std::string& s);     // RFC822 / ISO8601 -> Unix時刻。失敗時0
std::wstring clockText(double t, bool local, bool withDate = false);
std::wstring agoText(double t);

std::wstring dataDir();                     // 実行ファイル横の data フォルダ
bool readFile(const std::wstring& path, std::string& out);
bool writeFile(const std::wstring& path, const std::string& data);
double fileAge(const std::wstring& path);   // 秒。存在しなければ 1e18

void post(std::function<void()> job);       // スレッドプールへ投入

// 書き込みはワーカー、読み取りはUIスレッド。UIは不変スナップショットだけを見る。
template <class T> class Snap {
    mutable std::mutex m_;
    std::shared_ptr<const T> p_ = std::make_shared<const T>();
public:
    std::shared_ptr<const T> get() const { std::lock_guard<std::mutex> l(m_); return p_; }
    void set(T v) {
        auto n = std::make_shared<const T>(std::move(v));
        std::lock_guard<std::mutex> l(m_);
        p_ = std::move(n);
    }
};

// キー別の遅延ロード。UIから毎フレーム呼んでよい(期限切れの時だけ裏で再取得する)。
template <class T> class Lazy {
    struct Entry { std::shared_ptr<const T> v; double t = 0; bool busy = false, fail = false; };
    std::mutex m_;
    std::map<std::string, Entry> e_;
public:
    struct Result { std::shared_ptr<const T> v; bool busy = false, fail = false; };
    Result get(const std::string& key, double maxAge, std::function<bool(T&)> load) {
        std::lock_guard<std::mutex> l(m_);
        Entry& e = e_[key];
        double wait = e.fail ? 45.0 : maxAge;
        if (!e.busy && nowSec() - e.t > wait) {
            e.busy = true;
            post([this, key, load] {
                auto v = std::make_shared<T>();
                bool ok = false;
                try { ok = load(*v); } catch (...) {}
                std::lock_guard<std::mutex> g(m_);
                Entry& x = e_[key];
                x.busy = false; x.fail = !ok; x.t = nowSec();
                if (ok) x.v = v;
            });
        }
        return { e.v, e.busy, e.fail };
    }
};
