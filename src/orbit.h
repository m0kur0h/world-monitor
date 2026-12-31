// SGP4 軌道伝播(WGS72) と座標変換。
// 周期225分以上の深宇宙衛星(GPS/静止衛星など)は月・太陽摂動と共鳴項を省略した近似。
#pragma once
#include <string>

struct Vec3d { double x = 0, y = 0, z = 0; };

class Sgp4 {
public:
    // 角度は度、平均運動は 回/日
    bool init(double epochUnix, double revPerDay, double ecc, double incDeg, double raanDeg, double argpDeg, double maDeg, double bstar);
    // TEME座標 [km], [km/s]。軌道が破綻(再突入など)したら false
    bool at(double unixTime, Vec3d& r, Vec3d& v) const;
    double epoch() const { return epoch_; }
    double periodMin() const { return 2 * 3.14159265358979323846 / no_; }
    bool deep() const { return deep_; }
private:
    double epoch_ = 0, no_ = 0, e_ = 0, i_ = 0, node_ = 0, argp_ = 0, m_ = 0, bstar_ = 0;
    double con41_ = 0, cc1_ = 0, cc4_ = 0, cc5_ = 0, d2_ = 0, d3_ = 0, d4_ = 0, delmo_ = 0, eta_ = 0, argpdot_ = 0, omgcof_ = 0,
        sinmao_ = 0, t2cof_ = 0, t3cof_ = 0, t4cof_ = 0, t5cof_ = 0, x1mth2_ = 0, x7thm1_ = 0, mdot_ = 0, nodedot_ = 0, xlcof_ = 0,
        xmcof_ = 0, nodecf_ = 0, aycof_ = 0;
    bool simple_ = false, deep_ = false;
};

double gmst(double unixTime);                                  // グリニッジ平均恒星時 [rad]
void temeToEcef(double unixTime, const Vec3d& r, const Vec3d& v, Vec3d& re, Vec3d& ve);
void ecefToGeodetic(const Vec3d& r, double& latDeg, double& lonDeg, double& altKm);
void subSolar(double unixTime, double& latDeg, double& lonDeg); // 太陽直下点
