// 電卓。四則、べき乗、かっこ、%、関数と定数に対応する
#pragma once
#include <cmath>
#include <string>

namespace calc {
struct Parser {
    const wchar_t* p; bool bad = false; int depth = 0;
    void ws() { while (*p == L' ' || *p == L'\u3000' || *p == L',') p++; }
    bool eat(const wchar_t* set) { ws(); for (; *set; set++) if (*p == *set) { p++; return true; } return false; }
    double fail() { bad = true; return 0; }
    double sum() { double v = product(); for (;;) { if (eat(L"+＋")) v += product(); else if (eat(L"-−－")) v -= product(); else return v; } }
    double product() { double v = unary(); for (;;) { if (eat(L"*×＊")) v *= unary(); else if (eat(L"/÷／")) { double d = unary(); if (d == 0) return fail(); v /= d; } else { ws(); if (!bad && (*p == L'(' || *p == L'（' || iswalpha(*p))) v *= unary(); else return v; } } }
    double unary() { if (++depth > 200) return fail(); double v = eat(L"-−－") ? -unary() : eat(L"+＋") ? unary() : power(); depth--; return v; }
    double power() { double v = postfix(); if (eat(L"^")) { v = std::pow(v, unary()); } return v; }
    double postfix() { double v = atom(); for (;;) { if (eat(L"%％")) v /= 100; else if (eat(L"!")) { if (v < 0 || v > 170 || v != std::floor(v)) return fail(); double f = 1; for (int i = 2; i <= (int)v; i++) f *= i; v = f; } else return v; } }
    double atom() {
        ws(); if (bad) return 0; if (eat(L"(（")) { double v = sum(); if (!eat(L")）")) return fail(); return v; }
        if (iswdigit(*p) || *p == L'.') { double v = 0, k = 1; bool any = false; while (iswdigit(*p) || *p == L',') { if (*p != L',') { v = v * 10 + (*p - L'0'); any = true; } p++; } if (*p == L'.') { p++; while (iswdigit(*p)) { v += (*p++ - L'0') * (k /= 10); any = true; } } if (!any) return fail();
            if ((*p == L'e' || *p == L'E') && (iswdigit(p[1]) || ((p[1] == L'-' || p[1] == L'+') && iswdigit(p[2])))) { wchar_t* e; double x = wcstod(p + 1, &e); p = e; v *= std::pow(10, x); } return v; }
        if (*p == L'√') { p++; double v = unary(); return v < 0 ? fail() : std::sqrt(v); } if (*p == L'π') { p++; return 3.14159265358979323846; }
        std::wstring n; while (iswalpha(*p) && *p < 128) n += (wchar_t)towlower(*p++); if (n == L"pi") return 3.14159265358979323846; if (n == L"e") return 2.71828182845904523536; if (n.empty() || !eat(L"(（")) return fail(); double v = sum(); if (!eat(L")）")) return fail(); constexpr double D = 3.14159265358979323846 / 180;
        if (n == L"sqrt") return v < 0 ? fail() : std::sqrt(v); if (n == L"sin") return std::sin(v * D); if (n == L"cos") return std::cos(v * D); if (n == L"tan") return std::tan(v * D); if (n == L"asin") return std::asin(v) / D; if (n == L"acos") return std::acos(v) / D; if (n == L"atan") return std::atan(v) / D;
        if (n == L"log") return v <= 0 ? fail() : std::log10(v); if (n == L"ln") return v <= 0 ? fail() : std::log(v); if (n == L"exp") return std::exp(v); if (n == L"abs") return std::fabs(v); if (n == L"round") return std::round(v); if (n == L"floor") return std::floor(v); if (n == L"ceil") return std::ceil(v); return fail();
    }
};
inline bool eval(const std::wstring& s, double& out) { Parser q{ s.c_str() }; q.ws(); if (!*q.p) return false; out = q.sum(); q.ws(); return !q.bad && !*q.p && std::isfinite(out); }
}
