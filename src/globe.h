// Direct3D 11 による3D地球。座標系: 地球半径=1, +Y=北極, 経度0度=+X
#pragma once
#include "satmodel.h"
#include "solar.h"
#include "tiles.h"
#include <DirectXMath.h>
#include <d3d11_1.h>
#include <wrl/client.h>

struct GlobePoint { DirectX::XMFLOAT3 pos; float size; DirectX::XMFLOAT3 dir; uint32_t rgba; float shape; };  // rgba = 0xAARRGGBB
struct GlobeLine { DirectX::XMFLOAT3 pos; uint32_t rgba; };
// 月・惑星・太陽。位置と軸は地球儀の座標、または太陽系モードの「視点を原点とする黄道座標[km]」
struct SpaceBody { int tex = 0; Vec3d c; double r = 1; Vec3d ax, ay, ap, sun; uint32_t color = 0; int kind = 0; double ringIn = 0, ringOut = 0; };      // tex: solar の番号、kind: 1=太陽 2=地球
// 立体モデル。c=位置(点と同じ座標) x,y,z=機体の軸 sun=太陽の向き lit=日なたの割合
struct ModelDraw { int id = 0; Vec3d c; double scale = 1; DirectX::XMFLOAT3 x, y, z, sun; float lit = 1, shine = 0.3f; };
enum GlobeShape { ShapeDot = 0, ShapePlane = 1, ShapeRing = 2, ShapeSquare = 3, ShapeCross = 4, ShapeShip = 5, ShapeTriangle = 6 };

DirectX::XMFLOAT3 globePos(double latDeg, double lonDeg, double r = 1);

class Globe {
public:
    // 操作対象の視点。lat/lon=画面中央の地点, alt=地表からの距離(地球半径単位)
    double lat = 25, lon = 138;             // 数百mまで寄るため倍精度
    float alt = 2.6f, tilt = 0, heading = 0;
    static constexpr float kMinAlt = 4e-5f; // 約250m
    static constexpr float kMaxAlt = 1000;   // 月(約60)とラグランジュ点(約235)の外側まで
    std::vector<SpaceBody> bodies;          // このフレームで描く天体
    std::vector<ModelDraw> models;          // このフレームで描く人工衛星と探査機
    float exaggeration = 12;                // 遠景での標高の強調倍率(近づくと実際の比率になる)
    int mode = 0;                           // 0 地図 / 1 衛星(雲) / 2 ホログラム
    bool showBorders = true, showGrid = true, terrain = true, showRain = false, showCables = false;
    double targetRadius = 0;                // 0以外: 注視点の高さ(航空機の追尾視点用)

    bool init(ID3D11Device* d, ID3D11DeviceContext* c);
    void syncTextures();                    // 取得済みデータをGPUへ
    void render(ID3D11Texture2D* target, RECT view, const std::vector<GlobePoint>& pts, const std::vector<GlobeLine>& lines);
    void updateCamera(RECT view);
    void updateSpaceCamera(RECT view, const Vec3d& dir, double clear);      // 太陽系モード: 視点を原点とし、dir の向きを見る。clear = 最も近い面までの距離[km]
    double pxScale() const { return (view_.bottom - view_.top) / (2 * ty_); }      // 距離1にある長さ1の物の大きさ[px]
    // 画面px座標へ投影。地球の裏側なら false
    bool project(const DirectX::XMFLOAT3& p, float& x, float& y) const;
    bool pick(float px, float py, double& lat, double& lon) const;
    double groundRadius(double lat, double lon) const;  // 標高込みの地表半径
    float groundMeters(double lat, double lon) const;
    double seaRadius() const;
    double heightScale() const;             // 現在の高さでの標高の倍率
    double altitudeScale() const { return terrain ? heightScale() : 1; }
    float minAlt();                         // この地点の画像の細かさに見合う最低高度
    double eyeKm() const { return clear_ * kEarthKm; }      // 視点の対地高度
    const Tiles& tiles() const { return tiles_; }
    int era = 0; float split = 0.5f;        // 1以上: 画面の左側(split まで)に昔の写真を表示
    const Tiles& oldTiles() const { return old_; }
    Vec3d eye() const { return { eye_[0], eye_[1], eye_[2] }; }
    size_t pending() const { return tiles_.pending() + (era ? old_.pending() : 0); }
    bool ready() const { return hasDay_; }
    float detail = 1;                       // 地図画像の細かさの倍率
    int captureW = 0, captureH = 0;         // 0以外: この大きさの保存に足りる細かさの画像を先に読み込む
    bool capture(const std::vector<GlobePoint>& pts, const std::vector<GlobeLine>& lines, Microsoft::WRL::ComPtr<ID3D11Texture2D>& out);      // 呼んだ後は updateCamera で画面の視点に戻す
private:
    template <class T> using P = Microsoft::WRL::ComPtr<T>;
    bool space_ = false; Vec3d spaceDir_; double spaceClear_ = 1; P<ID3D11VertexShader> vsBody_, vsRing_; P<ID3D11PixelShader> psBody_, psRing_; P<ID3D11Buffer> bb_; P<ID3D11ShaderResourceView> bodyTex_[feeds::kBodyTex]; std::shared_ptr<const std::shared_ptr<feeds::Texture>> sBody_[feeds::kBodyTex];
    void drawBodies(); void drawModels();
    P<ID3D11VertexShader> vsSat_; P<ID3D11PixelShader> psSat_; P<ID3D11InputLayout> ilSat_; P<ID3D11Buffer> satCb_, satVb_[SatModelCount]; UINT satN_[SatModelCount] = {};
    P<ID3D11Device> dev_; P<ID3D11DeviceContext> ctx_;
    P<ID3D11VertexShader> vsSky_, vsEarth_, vsPoint_, vsLine_, vsBorder_, vsTile_;
    P<ID3D11PixelShader> psSky_, psEarth_, psPoint_, psLine_, psTile_;
    P<ID3D11InputLayout> ilEarth_, ilPoint_, ilLine_, ilTile_;
    P<ID3D11Buffer> cb_, tb_, mesh_, index_, points_, lines_, borders_, cables_;
    P<ID3D11BlendState> blend_; P<ID3D11DepthStencilState> depthOn_, depthRead_, depthOff_; P<ID3D11RasterizerState> rs_;
    P<ID3D11SamplerState> samp_, sampC_;
    P<ID3D11ShaderResourceView> day_, night_, live_, height_, patch_, rain_;
    P<ID3D11Texture2D> color_, depth_; P<ID3D11RenderTargetView> rtv_; P<ID3D11DepthStencilView> dsv_;
    UINT indexCount_ = 0, borderCount_ = 0, cableCount_ = 0, w_ = 0, h_ = 0, samples_ = 4;
    bool hasDay_ = false; float patchBox_[4] = {}, patchAlpha_ = 0;
    std::shared_ptr<const std::shared_ptr<feeds::Texture>> sDay_, sNight_, sLive_, sRain_;
    std::shared_ptr<const std::vector<Cable>> sCables_;
    std::shared_ptr<const std::shared_ptr<std::vector<float>>> sHeight_;
    std::shared_ptr<const std::shared_ptr<feeds::Patch>> sPatch_;
    std::shared_ptr<const World> sWorld_;
    std::shared_ptr<std::vector<float>> cpuHeight_;
    DirectX::XMFLOAT4X4 vp_{}; RECT view_{}; double eye_[3]{}, rt_[3]{}, up_[3]{}, fw_[3]{}, eyeLen_ = 3, tx_ = 1, ty_ = 1, ground_ = 0, clear_ = 1;
    Tiles tiles_, old_; bool oldReady_ = false; std::vector<TileDraw> draws_, oldDraws_; P<ID3D11RasterizerState> rsCut_;
    float reqLat_ = 0, reqLon_ = 0, reqSpan_ = 0; int reqMode_ = -1; double reqT_ = 0;
    P<ID3D11ShaderResourceView> upload(const feeds::Texture& t);
    double surfaceGap() const;
    void patchLogic();
    void syncCables();
};
