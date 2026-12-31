// 多言語対応。原文(日本語)をキーに訳文を引く。
// 優先順: 同梱の訳 -> 自動翻訳(data\lang に保存) -> 英語
#pragma once
#include "common.h"

namespace i18n {
struct Lang { std::string code; std::wstring native; bool builtin = false; };     // code は "ja" "zh_Hans" など
const std::vector<Lang>& languages();           // Windows内蔵のICUが知る全言語
void set(const std::string& code, bool autoTranslate);
const std::string& code();                       // どのスレッドからも呼べる
std::string bcp47();                            // "zh-Hans"
std::string region();                           // その言語の代表的な国。"JP" など
std::wstring displayName(const std::string& code);      // 現在の言語での言語名
std::wstring countryName(const std::string& iso2);      // 現在の言語での国名。不明なら空

const wchar_t* tr(const wchar_t* s);            // 戻り値はアプリ終了まで有効
const std::wstring& tr(const std::wstring& s);

std::wstring trNote(const std::wstring& s);      // rawFmt で作った原文を、書式の型から逆引きして訳す (UIスレッド用)

struct Progress { int have = 0, total = 0; bool busy = false; std::wstring note; };     // have = 英語の代用ではない訳の数
Progress progress();

std::string specs(const std::wstring& f);       // 書式指定子の並び。訳文が壊れていないかの検査に使う
std::vector<std::wstring> readLines(const std::string& code);   // 同梱ファイル(テスト用に公開)
}
#define TR(s) i18n::tr(s)
