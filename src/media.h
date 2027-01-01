// Media Foundation による動画(HLS/MP4)・ラジオ再生
#pragma once
#include "common.h"
#include <d3d11_1.h>

namespace media {
bool init(ID3D11Device* dev);
void play(const std::string& url, const std::wstring& title);
void stop();
void setVolume(float v);            // 0..1
float volume();
// 毎フレーム呼ぶ。映像があればテクスチャと縦横比を返す
ID3D11Texture2D* frame(float& aspect);
enum class State { Idle, Loading, Playing, Error };
State state();
std::wstring title();
std::wstring error();
bool hasVideo();
// 監視カメラ用: 音なしで何本でも同時に再生する。表示している間だけ毎フレーム呼ぶ。切れたら自動でつなぎ直す
struct LiveView { ID3D11Texture2D* tex = nullptr; float aspect = 1.6f; bool failed = false; double lastFrame = 0; int frames = 0; };
LiveView live(const std::string& key, const std::string& stream);
void liveTick();                    // 毎フレーム。使われなくなった映像を閉じる
struct LiveStats { int open = 0, playing = 0; }; LiveStats liveStats();
size_t jpegCut(std::string& buf, std::string& jpeg);        // MJPEGの受信途中のデータから、完結した最新の1枚を取り出す(単体テスト対象)
void wait(const std::wstring& title);       // 音源を調べている間の表示
void pause(bool on); bool paused(); double position(), duration(); void seek(double sec);      // duration は長さが決まっていない配信なら 0
bool takeEnded();                   // 最後まで再生し終えた直後に一度だけ true
}
