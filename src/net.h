// WinHTTPによるHTTP/WebSocket、XML(RSS)の簡易抽出
#pragma once
#include "common.h"

struct HttpResult {
    int status = 0;             // 0 = 接続失敗
    unsigned long error = 0;    // status=0 のときの Win32 エラー
    std::string body;
    bool ok() const { return status >= 200 && status < 300; }
};
HttpResult httpGet(const std::string& url, const std::string& extraHeaders = "", int timeoutMs = 25000);

// 終わらない応答(MJPEGなど)を届いた分ずつ渡す。onData が false を返すか切断されるまで戻らない。戻り値: HTTP状態コード
int httpStream(const std::string& url, const std::function<bool(const char*, size_t)>& onData);

// data/cache に保存。期限内ならそれを使い、通信失敗時は古いキャッシュで代替する。
bool cachedGet(const std::string& url, const std::string& file, double maxAgeSec, std::string& out);

// 切断されるまでブロックする。戻り値: 一度でも受信できたか
bool webSocketRun(const std::string& url, const std::function<void(const std::string&)>& onText);

std::string xmlText(const std::string& s);                       // CDATA/実体参照を展開
std::string xmlTag(const std::string& block, const char* tag);   // 最初の <tag>中身</tag>
void xmlEach(const std::string& doc, const char* tag, const std::function<void(const std::string&)>& f);
