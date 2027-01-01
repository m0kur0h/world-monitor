// feeds.cpp と feeds_more.cpp が共有する取得処理
#pragma once
#include "feeds.h"
#include "json.h"
#include "net.h"

namespace feeds {
// f を every 秒ごとに裏で動かし、結果を通信リンクの一覧に出す
void loop(const wchar_t* name, double everySec, std::function<bool(std::wstring&)> f, bool lang = false);
bool getJson(const std::string& url, Json& j, int* status = nullptr, const std::string& hdr = "");
// 受信できなければ、前回受信して保存した内容を返す(old = true)
bool keptGet(const std::string& url, const std::string& file, std::string& out, bool& old, int* status = nullptr);
bool keptJson(const std::string& url, const std::string& file, Json& j, bool& old, int* status = nullptr);
bool cachedJson(const std::string& url, const std::string& file, double age, Json& j);
std::wstring netNote(int status);
inline constexpr const wchar_t* kOld = L"受信できません (保存済みを表示)";
void startMore();
}
