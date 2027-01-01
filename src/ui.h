// Direct2D/DirectWrite による即時モードUI。座標はDIP。
#pragma once
#include "common.h"
#include <d2d1_1.h>
#include <d3d11_1.h>

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float r() const { return x + w; }
    float b() const { return y + h; }
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    Rect in(float d) const { return { x + d, y + d, w - 2 * d, h - 2 * d }; }
    Rect top(float n) const { return { x, y, w, n }; }
    Rect cutTop(float n) { Rect t{ x, y, w, n }; y += n; h -= n; return t; }
    Rect cutBottom(float n) { h -= n; return { x, y + h, w, n }; }
    Rect cutLeft(float n) { Rect t{ x, y, n, h }; x += n; w -= n; return t; }
    Rect cutRight(float n) { w -= n; return { x + w, y, n, h }; }
};

namespace ui {
// 配色: Tremor (Apache-2.0) のダークテーマを黒基調にしたもの
extern uint32_t Accent;                 // 設定で変更できる
constexpr uint32_t Dim = 0x8B8B95, Text = 0xE4E4E7, Bg = 0x000000, Card = 0x09090B, Raise = 0x18181B, Line = 0x27272A, Green = 0x10B981, Red = 0xF43F5E, Amber = 0xF59E0B, Blue = 0x3B82F6, Violet = 0x8B5CF6, White = 0xFAFAFA, Cyan = 0x22D3EE;
enum Font { Tiny, Small, Body, Mono, MonoBig, Title, Head, Huge, Icon, IconBig, FontCount };
enum Align { Left, Center, Right };

struct Input { float mx = -1, my = -1, wheel = 0; bool down = false, pressed = false, released = false, rdown = false; std::wstring chars; int nav = 0; bool back = false, enter = false, esc = false, paste = false; };
extern Input in;

bool init(ID3D11Device* dev);
bool setLocale(const std::string& bcp47);       // 言語に合う字形を選ぶ
void begin(ID3D11Texture2D* target, float dpi);
void end();
ID2D1DeviceContext* dc();
float time();
float step();       // 前フレームからの経過を60fps換算した値(1.0 = 1/60秒)

void fill(Rect r, uint32_t c, float a = 1);     // 大きさに応じて角を丸める
void rect(Rect r, uint32_t c, float a = 1);     // 角を丸めない
void round(Rect r, float radius, uint32_t c, float a = 1);
void stroke(Rect r, uint32_t c, float a = 1, float w = 1);
void line(float x0, float y0, float x1, float y1, uint32_t c, float a = 1, float w = 1);
void circle(float x, float y, float r, uint32_t c, float a = 1);
void polyline(const std::vector<D2D1_POINT_2F>& p, uint32_t c, float w = 1.3f, float fillTo = -1);
void text(Rect r, const std::wstring& s, Font f, uint32_t c, Align a = Left, bool wrap = false, float alpha = 1);
float textWidth(const std::wstring& s, Font f);
void clip(Rect r); void unclip();

void panel(Rect r, const std::wstring& title, const std::wstring& note = L"");      // Card
bool button(Rect r, const std::wstring& label, bool active = false, uint32_t c = Accent);
bool iconButton(Rect r, const wchar_t* glyph, uint32_t c = Dim);
bool toggle(Rect r, bool& v);           // Switch
float badge(float right, float y, const std::wstring& s, uint32_t c);      // 右端を指定して描き、幅を返す
bool hot(Rect r);                       // マウスが乗っていて操作可能
bool clicked(Rect r);
bool textbox(const char* id, Rect r, std::wstring& v, const std::wstring& hint, bool secret = false);   // Enterで true
bool slider(Rect r, float& v, float lo, float hi);
void focus(const char* id);             // 入力欄を選択状態にする
bool typing();                          // テキスト入力中か
void block(Rect r);                     // 地球の操作を遮る領域として登録
bool blocked(float x, float y);         // 前フレームのUIに覆われているか

struct Scroll { float pos = 0, target = 0; };
// 可視行だけ描く。row(i, 矩形)
void list(Rect r, Scroll& s, size_t count, float rowH, const std::function<void(size_t, Rect)>& row);

enum class ImageState { Loading, Ready, Failed };
// 非同期で取得して描画。refresh>0 なら秒ごとに再取得
struct Zoom { float k = 1, cx = 0.5f, cy = 0.5f; };       // 倍率と、中央に置く位置(0..1)
ImageState image(Rect r, const std::string& url, double refresh = 0, bool cover = false, Zoom z = {});
void surface(Rect r, ID3D11Texture2D* t, float aspect, bool cover = false, Zoom z = {});     // 動画フレーム
void scanlines(Rect r);
void logo(Rect r, float alpha = 1);     // アプリのアイコン
void caption(ID3D11Texture2D* target, float dpi, const std::wstring& s);      // 保存用画像の右下に出典を入れる(begin/end の外で呼ぶ)
}
