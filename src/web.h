// アプリの中にウェブページを表示する(Windows に入っている Microsoft Edge WebView2 を使う。なければ使わない)
// すべて画面のスレッドから呼ぶ
#pragma once
#include <string>
#include <windows.h>

namespace web {
bool available();                                                       // WebView2 が入っているか
void open(HWND parent, const std::wstring& dataFolder, const std::string& url);
void place(const RECT* r);                                              // 表示する位置(ピクセル)。nullptr なら隠す。隠しても再生は続く
void close();
enum class State { None, Starting, Ready, Failed };
State state();
std::wstring title();
std::string url();
bool canBack(); void back(); void reload();
void capture(const std::wstring& png);                                  // 動作確認用: 表示内容を画像に保存する
}
