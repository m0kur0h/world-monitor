#include "orbit.h"
#include <cmath>

namespace {
constexpr double PI = 3.14159265358979323846, TAU = 2 * PI, D = PI / 180;
constexpr double RE = 6378.135, MU = 398600.8, J2 = 0.001082616, J3 = -0.00000253881, J4 = -0.00000165597, J3OJ2 = J3 / J2;
const double XKE = 60.0 / std::sqrt(RE * RE * RE / MU);
double wrap(double a) { a = std::fmod(a, TAU); return a < 0 ? a + TAU : a; }
}

bool Sgp4::init(double epochUnix, double rev, double ecc, double inc, double raan, double argp, double ma, double bstar) {
    if (!(rev > 0.01) || !(ecc >= 0 && ecc < 1)) return false;
    epoch_ = epochUnix; e_ = ecc; i_ = inc * D; node_ = raan * D; argp_ = argp * D; m_ = ma * D; bstar_ = bstar;
    double no = rev * TAU / 1440.0;
    double eccsq = e_ * e_, omeosq = 1 - eccsq, rteosq = std::sqrt(omeosq), cosio = std::cos(i_), cosio2 = cosio * cosio, sinio = std::sin(i_);
    double ak = std::pow(XKE / no, 2.0 / 3), d1 = 0.75 * J2 * (3 * cosio2 - 1) / (rteosq * omeosq);
    double del = d1 / (ak * ak), adel = ak * (1 - del * del - del * (1.0 / 3 + 134 * del * del / 81));
    del = d1 / (adel * adel);
    no_ = no / (1 + del);
    double ao = std::pow(XKE / no_, 2.0 / 3), po = ao * omeosq, con42 = 1 - 5 * cosio2;
    con41_ = -con42 - cosio2 - cosio2;
    double posq = po * po, rp = ao * (1 - e_);
    deep_ = TAU / no_ >= 225;
    simple_ = deep_ || rp < 220 / RE + 1;

    double sfour = 78 / RE + 1, qz = std::pow((120 - 78) / RE, 4), perige = (rp - 1) * RE;
    if (perige < 156) {
        sfour = perige < 98 ? 20 : perige - 78;
        qz = std::pow((120 - sfour) / RE, 4);
        sfour = sfour / RE + 1;
    }
    double pinvsq = 1 / posq, tsi = 1 / (ao - sfour);
    eta_ = ao * e_ * tsi;
    double etasq = eta_ * eta_, eeta = e_ * eta_, psisq = std::fabs(1 - etasq), coef = qz * std::pow(tsi, 4), coef1 = coef / std::pow(psisq, 3.5);
    double cc2 = coef1 * no_ * (ao * (1 + 1.5 * etasq + eeta * (4 + etasq)) + 0.375 * J2 * tsi / psisq * con41_ * (8 + 3 * etasq * (8 + etasq)));
    cc1_ = bstar_ * cc2;
    double cc3 = e_ > 1e-4 ? -2 * coef * tsi * J3OJ2 * no_ * sinio / e_ : 0;
    x1mth2_ = 1 - cosio2;
    cc4_ = 2 * no_ * coef1 * ao * omeosq * (eta_ * (2 + 0.5 * etasq) + e_ * (0.5 + 2 * etasq) - J2 * tsi / (ao * psisq) *
        (-3 * con41_ * (1 - 2 * eeta + etasq * (1.5 - 0.5 * eeta)) + 0.75 * x1mth2_ * (2 * etasq - eeta * (1 + etasq)) * std::cos(2 * argp_)));
    cc5_ = 2 * coef1 * ao * omeosq * (1 + 2.75 * (etasq + eeta) + eeta * etasq);
    double cosio4 = cosio2 * cosio2, t1 = 1.5 * J2 * pinvsq * no_, t2 = 0.5 * t1 * J2 * pinvsq, t3 = -0.46875 * J4 * pinvsq * pinvsq * no_;
    mdot_ = no_ + 0.5 * t1 * rteosq * con41_ + 0.0625 * t2 * rteosq * (13 - 78 * cosio2 + 137 * cosio4);
    argpdot_ = -0.5 * t1 * con42 + 0.0625 * t2 * (7 - 114 * cosio2 + 395 * cosio4) + t3 * (3 - 36 * cosio2 + 49 * cosio4);
    double xhdot1 = -t1 * cosio;
    nodedot_ = xhdot1 + (0.5 * t2 * (4 - 19 * cosio2) + 2 * t3 * (3 - 7 * cosio2)) * cosio;
    omgcof_ = bstar_ * cc3 * std::cos(argp_);
    xmcof_ = e_ > 1e-4 ? -2.0 / 3 * coef * bstar_ / eeta : 0;
    nodecf_ = 3.5 * omeosq * xhdot1 * cc1_;
    t2cof_ = 1.5 * cc1_;
    double den = std::fabs(cosio + 1) > 1.5e-12 ? 1 + cosio : 1.5e-12;
    xlcof_ = -0.25 * J3OJ2 * sinio * (3 + 5 * cosio) / den;
    aycof_ = -0.5 * J3OJ2 * sinio;
    delmo_ = std::pow(1 + eta_ * std::cos(m_), 3);
    sinmao_ = std::sin(m_);
    x7thm1_ = 7 * cosio2 - 1;
    if (!simple_) {
        double c2 = cc1_ * cc1_;
        d2_ = 4 * ao * tsi * c2;
        double t = d2_ * tsi * cc1_ / 3;
        d3_ = (17 * ao + sfour) * t;
        d4_ = 0.5 * t * ao * tsi * (221 * ao + 31 * sfour) * cc1_;
        t3cof_ = d2_ + 2 * c2;
        t4cof_ = 0.25 * (3 * d3_ + cc1_ * (12 * d2_ + 10 * c2));
        t5cof_ = 0.2 * (3 * d4_ + 12 * cc1_ * d3_ + 6 * d2_ * d2_ + 15 * c2 * (2 * d2_ + c2));
    }
    return true;
}

bool Sgp4::at(double unixTime, Vec3d& r, Vec3d& v) const {
    double t = (unixTime - epoch_) / 60;
    double xmdf = m_ + mdot_ * t, argpm = argp_ + argpdot_ * t, mm = xmdf, t2 = t * t, nodem = node_ + nodedot_ * t + nodecf_ * t2;
    double tempa = 1 - cc1_ * t, tempe = bstar_ * cc4_ * t, templ = t2cof_ * t2;
    if (!simple_) {
        double dm = 1 + eta_ * std::cos(xmdf), temp = omgcof_ * t + xmcof_ * (dm * dm * dm - delmo_), t3 = t2 * t, t4 = t3 * t;
        mm = xmdf + temp; argpm -= temp;
        tempa -= d2_ * t2 + d3_ * t3 + d4_ * t4;
        tempe += bstar_ * cc5_ * (std::sin(mm) - sinmao_);
        templ += t3cof_ * t3 + t4 * (t4cof_ + t * t5cof_);
    }
    double am = std::pow(XKE / no_, 2.0 / 3) * tempa * tempa, em = e_ - tempe;
    if (em >= 1 || em < -0.001 || am < 0.95) return false;
    double nm = XKE / std::pow(am, 1.5);
    if (em < 1e-6) em = 1e-6;
    mm += no_ * templ;
    double xlm = mm + argpm + nodem;
    nodem = wrap(nodem); argpm = wrap(argpm); xlm = wrap(xlm); mm = wrap(xlm - argpm - nodem);

    double sinip = std::sin(i_), cosip = std::cos(i_);
    double axnl = em * std::cos(argpm), tmp = 1 / (am * (1 - em * em)), aynl = em * std::sin(argpm) + tmp * aycof_;
    double u = wrap(mm + argpm + tmp * xlcof_ * axnl), eo = u, se = 0, ce = 1;
    for (int k = 0; k < 10; k++) {
        se = std::sin(eo); ce = std::cos(eo);
        double d = (u - aynl * ce + axnl * se - eo) / (1 - ce * axnl - se * aynl);
        if (std::fabs(d) >= 0.95) d = d > 0 ? 0.95 : -0.95;
        eo += d;
        if (std::fabs(d) < 1e-12) break;
    }
    double ecose = axnl * ce + aynl * se, esine = axnl * se - aynl * ce, el2 = axnl * axnl + aynl * aynl, pl = am * (1 - el2);
    if (pl < 0) return false;
    double rl = am * (1 - ecose), rdotl = std::sqrt(am) * esine / rl, rvdotl = std::sqrt(pl) / rl, betal = std::sqrt(1 - el2), q = esine / (1 + betal);
    double sinu = am / rl * (se - aynl - axnl * q), cosu = am / rl * (ce - axnl + aynl * q), su = std::atan2(sinu, cosu);
    double sin2u = 2 * cosu * sinu, cos2u = 1 - 2 * sinu * sinu, p1 = 0.5 * J2 / pl, p2 = p1 / pl;
    double mrt = rl * (1 - 1.5 * p2 * betal * con41_) + 0.5 * p1 * x1mth2_ * cos2u;
    su -= 0.25 * p2 * x7thm1_ * sin2u;
    double xnode = nodem + 1.5 * p2 * cosip * sin2u, xinc = i_ + 1.5 * p2 * cosip * sinip * cos2u;
    double mvt = rdotl - nm * p1 * x1mth2_ * sin2u / XKE, rvdot = rvdotl + nm * p1 * (x1mth2_ * cos2u + 1.5 * con41_) / XKE;
    double ss = std::sin(su), cs = std::cos(su), sn = std::sin(xnode), cn = std::cos(xnode), si = std::sin(xinc), ci = std::cos(xinc);
    double xmx = -sn * ci, xmy = cn * ci;
    double ux = xmx * ss + cn * cs, uy = xmy * ss + sn * cs, uz = si * ss;
    double vx = xmx * cs - cn * ss, vy = xmy * cs - sn * ss, vz = si * cs, kv = RE * XKE / 60;
    r = { mrt * ux * RE, mrt * uy * RE, mrt * uz * RE };
    v = { (mvt * ux + rvdot * vx) * kv, (mvt * uy + rvdot * vy) * kv, (mvt * uz + rvdot * vz) * kv };
    return mrt >= 1;
}

double gmst(double t) {
    double jd = t / 86400.0 + 2440587.5, T = (jd - 2451545.0) / 36525.0;
    double s = 67310.54841 + (876600.0 * 3600 + 8640184.812866) * T + 0.093104 * T * T - 6.2e-6 * T * T * T;
    return wrap(std::fmod(s, 86400.0) / 240.0 * D);
}
void temeToEcef(double t, const Vec3d& r, const Vec3d& v, Vec3d& re, Vec3d& ve) {
    double g = gmst(t), c = std::cos(g), s = std::sin(g);
    constexpr double w = 7.29211514670698e-5;
    re = { c * r.x + s * r.y, -s * r.x + c * r.y, r.z };
    ve = { c * v.x + s * v.y + w * re.y, -s * v.x + c * v.y - w * re.x, v.z };
}
void ecefToGeodetic(const Vec3d& r, double& lat, double& lon, double& alt) {
    constexpr double a = 6378.137, f = 1 / 298.257223563, e2 = f * (2 - f);
    double p = std::hypot(r.x, r.y), la = std::atan2(r.z, p * (1 - e2)), N = a;
    for (int i = 0; i < 6; i++) { double s = std::sin(la); N = a / std::sqrt(1 - e2 * s * s); la = std::atan2(r.z + e2 * N * s, p); }
    double s = std::sin(la), c = std::cos(la);
    alt = p * c + r.z * s - a * std::sqrt(1 - e2 * s * s);
    lat = la / D; lon = std::atan2(r.y, r.x) / D;
}
void subSolar(double t, double& lat, double& lon) {
    double n = t / 86400.0 + 2440587.5 - 2451545.0;
    double L = (280.460 + 0.9856474 * n) * D, g = (357.528 + 0.9856003 * n) * D;
    double lam = L + (1.915 * std::sin(g) + 0.020 * std::sin(2 * g)) * D, eps = (23.439 - 4e-7 * n) * D;
    lat = std::asin(std::sin(eps) * std::sin(lam)) / D;
    double l = wrap(std::atan2(std::cos(eps) * std::sin(lam), std::cos(lam)) - gmst(t)) / D;
    lon = l > 180 ? l - 360 : l;
}
