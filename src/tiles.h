// 拡大用の地形タイル。Webメルカトルの四分木から、画面上の大きさに見合う細かさのタイルだけを選んで描く。
// 画像: EOX Sentinel-2 cloudless(全世界10m。つながらなければ VersaTiles) と各国の公的機関の航空写真 / 標高: Terrarium と国土地理院
#pragma once
#include "feeds.h"
#include <DirectXMath.h>
#include <d3d11_1.h>
#include <wrl/client.h>
#include <array>
#include <condition_variable>
#include <deque>
#include <unordered_set>

struct TileVertex { DirectX::XMFLOAT3 pos, up; DirectX::XMFLOAT2 uv, guv; float skirt; };
struct TileView {                       // 地球中心を原点とする視点(半径=1)
    double eye[3]; DirectX::XMFLOAT3 right, up, fwd; float tx, ty, pxScale;
    double lat, lon; float alt, heightK; bool images; float detail = 1; size_t maxDraw = 400;      // detail: 細かさの倍率
};
struct TileDraw {
    ID3D11Buffer* vb; ID3D11ShaderResourceView *base, *img, *dem;
    DirectX::XMFLOAT4 uvBase, uvDem; DirectX::XMFLOAT3 org; float skirt, fade, demTexel;
};

namespace tilemath {                    // 単体テスト対象
void tileOf(double lat, double lon, int z, int& x, int& y);
void bounds(int z, int x, int y, double& lat0, double& lon0, double& lat1, double& lon1);   // 南西, 北東
double terrarium(uint32_t bgra);        // [m]
double gsiDem(uint32_t bgra, bool& valid);
bool blank(const std::vector<uint32_t>& px);    // 提供範囲外を示す無地の画像か
feeds::Texture enlarge(const feeds::Texture& parent, int depth, int x, int y);    // 親画像の一部を256x256へなめらかに拡大する
double areaKm2(const std::vector<std::pair<double, double>>& p);    // (緯度, 経度) を結んだ範囲の面積
}
struct Era { const wchar_t* name; const char* url; int z0, z1; const wchar_t* credit; bool japan; };
extern const std::vector<Era> kEras;    // 昔の写真
struct AreaSave { int done = 0, total = 0, failed = 0; bool busy = false; };
namespace tilenet {                     // 地図画像の通信
float rate();                           // 実測の受信速度[byte/s]。未計測は0
bool slow();
extern std::atomic<bool> saving;        // 通信節約モード
void saveArea(double lat, double lon, float alt);      // 表示中の範囲を裏で保存し、通信なしでも見られるようにする
void cancelArea(); AreaSave area();
std::vector<float> elevations(const std::vector<std::pair<double, double>>& p, double km);      // 各地点の標高[m]。通信するので裏で呼ぶ。失敗したら空
std::vector<std::array<int, 3>> areaTiles(double lat, double lon, float alt, int maxZ, size_t cap);    // z, x, y(粗い順)
}

class Tiles {
public:
    bool init(ID3D11Device* d, int workers = 12);
    void setEra(int e) { if (e != era_) { era_ = e; imgs_.clear(); } }      // 1以上: kEras[e - 1] の昔の写真だけを使う
    void update(const TileView& v, std::vector<TileDraw>& out);     // 毎フレーム、UIスレッドから
    ID3D11Buffer* indexBuffer() const { return ib_.Get(); }
    UINT indexCount() const { return indexCount_; }
    bool height(double lat, double lon, float& m) const;            // 読み込み済みで最も細かい標高
    int maxZoomAt(double lat, double lon);                          // その地点で使える画像の最大ズーム
    size_t pending() const { return wants_; }
    size_t drawn() const { return drawn_; }
    int finest() const { return finest_; }
    const std::wstring& credit() const { return credit_; }
private:
    template <class T> using P = Microsoft::WRL::ComPtr<T>;
    enum State : uint8_t { None, Ready, Failed };
    struct Img { P<ID3D11ShaderResourceView> srv; State st = None; bool permanent = false; double t = 0; uint32_t used = 0; int prov = -1; bool synth = false; };
    struct Dem { P<ID3D11ShaderResourceView> srv; std::vector<float> h; State st = None; bool permanent = false; double t = 0; uint32_t used = 0; };
    struct Mesh { P<ID3D11Buffer> vb; double c[3], lat0, lon0, lat1, lon1, rad; uint32_t used = 0; uint32_t provs = 0; bool provsKnown = false; };
    struct Want { uint64_t key; bool dem; double prio; int era; };
    struct Done { uint64_t key; bool dem, ok, permanent; int prov; P<ID3D11ShaderResourceView> srv; std::vector<float> h; bool synth = false; int era = 0; };
    int era_ = 0; P<ID3D11Device> dev_; P<ID3D11Buffer> ib_; UINT indexCount_ = 0;
    std::unordered_map<uint64_t, Img> imgs_; std::unordered_map<uint64_t, Dem> dems_; std::unordered_map<uint64_t, Mesh> meshes_;
    std::mutex m_; std::condition_variable cv_; std::vector<Want> queue_; std::unordered_set<uint64_t> busy_; std::deque<Done> done_;
    std::vector<Want> next_; uint32_t frame_ = 1; size_t wants_ = 0, drawn_ = 0; int active_ = 0; int finest_ = 0; std::wstring credit_; uint32_t usedProv_ = 0;
    std::shared_ptr<const World> world_; std::shared_ptr<const std::shared_ptr<std::vector<float>>> rough_; bool roughHeight(double lat, double lon, float& m) const;
    void worker(); void drain(); void evict();
    bool loadImage(uint64_t key, Done& d); bool loadDem(uint64_t key, Done& d);
    Mesh& mesh(int z, int x, int y); void build(Mesh& m, int z, int x, int y);
    void visit(const TileView& v, int z, int x, int y, std::vector<TileDraw>& out);
    void emit(const TileView& v, Mesh& m, int z, int x, int y, double dist, std::vector<TileDraw>& out);
    void want(uint64_t key, bool dem, double prio);
};
