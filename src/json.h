// 小さなJSONパーサ。存在しないキーは空の値を返すので、呼び出し側は連鎖して書ける。
#pragma once
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

class Json {
public:
    enum Type { Null, Bool, Num, Str, Arr, Obj };
    Type type = Null;
    double n = 0;
    std::string s;
    std::vector<Json> a;
    std::vector<std::pair<std::string, Json>> o;

    static const Json& none() { static const Json j; return j; }
    const Json& operator[](const char* k) const {
        for (auto& p : o) if (p.first == k) return p.second;
        return none();
    }
    const Json& operator[](size_t i) const { return i < a.size() ? a[i] : none(); }
    const Json& operator[](int i) const { return i >= 0 ? (*this)[(size_t)i] : none(); }
    bool isNull() const { return type == Null; }
    bool truthy() const { return type == Bool ? n != 0 : type == Str ? s == "true" : type == Num && n != 0; }
    // 数値は文字列で届くAPIも多いので両対応
    double num(double d = 0) const {
        if (type == Num || type == Bool) return n;
        if (type == Str && !s.empty()) { char* e; double v = strtod(s.c_str(), &e); return e != s.c_str() ? v : d; }
        return d;
    }
    const std::string& str() const { return s; }

    static bool parse(const std::string& t, Json& out) {
        Parser p{ t.data(), t.data() + t.size() };
        if (t.size() >= 3 && (unsigned char)t[0] == 0xEF) p.c += 3;
        p.ws();
        if (!p.value(out, 0)) return false;
        p.ws();
        return p.c == p.e;
    }

private:
    struct Parser {
        const char *c, *e;
        void ws() { while (c < e && (*c == ' ' || *c == '\n' || *c == '\r' || *c == '\t')) c++; }
        bool lit(const char* w) { const char* q = c; while (*w) { if (q >= e || *q != *w) return false; q++; w++; } c = q; return true; }
        static void utf8(unsigned u, std::string& s) {
            if (u < 0x80) s += (char)u;
            else if (u < 0x800) { s += (char)(0xC0 | u >> 6); s += (char)(0x80 | (u & 63)); }
            else if (u < 0x10000) { s += (char)(0xE0 | u >> 12); s += (char)(0x80 | (u >> 6 & 63)); s += (char)(0x80 | (u & 63)); }
            else { s += (char)(0xF0 | u >> 18); s += (char)(0x80 | (u >> 12 & 63)); s += (char)(0x80 | (u >> 6 & 63)); s += (char)(0x80 | (u & 63)); }
        }
        bool hex4(unsigned& u) {
            if (e - c < 4) return false;
            u = 0;
            for (int i = 0; i < 4; i++, c++) {
                char h = *c; u <<= 4;
                if (h >= '0' && h <= '9') u |= h - '0';
                else if (h >= 'a' && h <= 'f') u |= h - 'a' + 10;
                else if (h >= 'A' && h <= 'F') u |= h - 'A' + 10;
                else return false;
            }
            return true;
        }
        bool string(std::string& s) {
            if (c >= e || *c != '"') return false;
            c++;
            for (;;) {
                const char* b = c;
                while (c < e && *c != '"' && *c != '\\') c++;
                s.append(b, c);
                if (c >= e) return false;
                if (*c++ == '"') return true;
                if (c >= e) return false;
                char k = *c++;
                switch (k) {
                case 'n': s += '\n'; break; case 't': s += '\t'; break; case 'r': s += '\r'; break;
                case 'b': s += '\b'; break; case 'f': s += '\f'; break;
                case 'u': {
                    unsigned u, v;
                    if (!hex4(u)) return false;
                    if (u >= 0xD800 && u < 0xDC00) {
                        if (e - c >= 6 && c[0] == '\\' && c[1] == 'u') { c += 2; if (!hex4(v)) return false; u = (v >= 0xDC00 && v < 0xE000) ? 0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00) : 0xFFFD; }
                        else u = 0xFFFD;
                    } else if (u >= 0xDC00 && u < 0xE000) u = 0xFFFD;
                    utf8(u, s); break;
                }
                default: s += k;
                }
            }
        }
        bool value(Json& j, int depth) {
            if (c >= e || depth > 128) return false;
            switch (*c) {
            case '{':
                j.type = Obj; c++; ws();
                if (c < e && *c == '}') { c++; return true; }
                for (;;) {
                    ws(); j.o.emplace_back();
                    if (!string(j.o.back().first)) return false;
                    ws(); if (c >= e || *c++ != ':') return false;
                    ws(); if (!value(j.o.back().second, depth + 1)) return false;
                    ws(); if (c >= e) return false;
                    char k = *c++;
                    if (k == '}') return true;
                    if (k != ',') return false;
                }
            case '[':
                j.type = Arr; c++; ws();
                if (c < e && *c == ']') { c++; return true; }
                for (;;) {
                    ws(); j.a.emplace_back();
                    if (!value(j.a.back(), depth + 1)) return false;
                    ws(); if (c >= e) return false;
                    char k = *c++;
                    if (k == ']') return true;
                    if (k != ',') return false;
                }
            case '"': j.type = Str; return string(j.s);
            case 't': j.type = Bool; j.n = 1; return lit("true");
            case 'f': j.type = Bool; return lit("false");
            case 'n': return lit("null");
            default: {
                const char* b = c;
                while (c < e && ((*c >= '0' && *c <= '9') || *c == '-' || *c == '+' || *c == '.' || *c == 'e' || *c == 'E')) c++;
                if (b == c || c - b > 60) return false;
                char buf[64]; size_t l = (size_t)(c - b); memcpy(buf, b, l); buf[l] = 0;
                char* q; j.n = strtod(buf, &q); j.type = Num;
                return q == buf + l;
            }
            }
        }
    };
};
