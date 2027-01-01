// 太陽系の天体と探査機の位置。座標は太陽を原点とする黄道座標(J2000) [km]、+Z = 黄道の北
// 位置は NASA JPL Horizons の値を補間する。届かないとき、惑星と月は概算式で求める
#pragma once
#include "common.h"
#include "orbit.h"
#include <array>

namespace solar {
constexpr double kAu = 149597870.7, kLight = 299792.458;
enum { Sun, Mercury, Venus, Earth, Mars, Jupiter, Saturn, Uranus, Neptune, Pluto, Moon, BodyCount };
struct Body { int id; const wchar_t* name; double radius; uint32_t color; double ra, dec, w, rate; };      // id = Horizons の番号、ra 以降 = 自転軸と自転角[度]
extern const Body kBody[BodyCount];
struct Probe { int id, center; const wchar_t* name; const char* step; int days; };      // center: 位置の基準にする天体の番号
extern const std::vector<Probe> kProbes;

struct MoonDef { int id, center; const wchar_t* name; double radius; uint32_t color; const char* step; int days; };     // 惑星の衛星
extern const std::vector<MoonDef> kMoons;
// 小惑星と彗星。太陽を回る二体問題として軌道要素から求める
struct SmallBody {
    int id = 0; std::wstring name; bool comet = false; double e = 0, q = 1, i = 0, om = 0, w = 0, tp = 0;      // q[AU] 角度[度] tp=近日点通過[Unix秒]
    double mag = 99, slope = 10, diameter = 0;                  // 絶対等級(彗星は全光度 M1 と K1)、直径[km]
    void at(double t, Vec3d& p, Vec3d& v) const;
    std::vector<Vec3d> path(int n, double maxAu) const;         // 太陽中心
    double brightness(double sunKm, double earthKm) const;      // 見かけの等級(彗星)
};
struct Meteor { const wchar_t* name; int m0, d0, mp, dp, m1, d1, zhr; double ra, dec; int speed; };     // 活動開始、極大、終了の月日と、放射点
extern const std::vector<Meteor> kMeteors;
struct MeteorNight { double peak = 0, best = 0; float alt = -90, moon = 0; bool active = false; };     // 次の極大、放射点が最も高い夜の時刻と高度、月の輝面比
MeteorNight meteorNight(const Meteor& m, double lat, double lon, double now);
bool sunTimes(double lat, double lon, double t, double& rise, double& set);     // t を含む日の日の出と日の入り。白夜や極夜なら false

struct Track {      // 等間隔の位置と速度。間は3次のエルミート補間
    double t0 = 0, step = 0; std::vector<std::array<double, 6>> v;
    bool at(double t, Vec3d& p, Vec3d& vel) const;
};
using Ephem = std::map<int, std::shared_ptr<const Track>>;

bool parseHorizons(const std::string& text, Track& out);
std::string horizonsUrl(int id, int center, const char* step, int days, double now);
int bodyIndex(int id);                                          // なければ -1
const Probe* findProbe(int id);
void bodyAt(const Ephem& e, int body, double t, Vec3d& p, Vec3d& v);
bool posOf(const Ephem& e, int id, double t, Vec3d& p, Vec3d& v);       // 天体と探査機。探査機のデータがなければ false
double gm(int id);                                              // 重力定数×質量 [km3/s2]
Vec3d toGlobe(const Vec3d& geo, double t);                      // 地球中心の黄道座標[km] → 地球儀の座標(半径=1)
void axes(int body, double t, Vec3d& x, Vec3d& y, Vec3d& pole); // 天体に固定した軸(x=経度0度)。黄道座標
std::vector<Vec3d> orbitPath(const Vec3d& r, const Vec3d& v, double mu, int n);      // 今の位置を通る楕円。閉じた軌道でなければ空

inline Vec3d operator+(const Vec3d& a, const Vec3d& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline Vec3d operator-(const Vec3d& a, const Vec3d& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline Vec3d operator*(const Vec3d& a, double k) { return { a.x * k, a.y * k, a.z * k }; }
inline double dot(const Vec3d& a, const Vec3d& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double len(const Vec3d& a) { return std::sqrt(dot(a, a)); }
inline Vec3d cross(const Vec3d& a, const Vec3d& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
}
