// Maakt de HD-textures, 3D-modellen en geluiden uit de disc van de speler.
//
// studio/setup.bcr is het recept: welk bestand, welk stukje, welk palet, welke
// uitsnede. Daar zit niets van het spel in. studio/upscale.net is een klein eigen
// netwerk (geoefend op verzonnen plaatjes) dat 4x vergroot.
// Los van het menu: alleen gewone C++ en stb_image_write.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#define MAKER_X64 1
#endif
#ifndef INCLUDE_STB_IMAGE_WRITE_H
extern "C" {
typedef void maker_write_func(void *context, void *data, int size);
int stbi_write_png_to_func(maker_write_func *func, void *context, int w, int h, int comp, const void *data, int stride);
int stbi_write_jpg_to_func(maker_write_func *func, void *context, int x, int y, int comp, const void *data, int quality);
}
#endif
namespace maker {
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
using Floats = std::vector<float>;

inline fs::path path_of(const std::string &utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }
inline FILE *open_file(const fs::path &p, bool write) {
#ifdef _WIN32
    return _wfopen(p.c_str(), write ? L"wb" : L"rb");
#else
    return std::fopen(p.c_str(), write ? "wb" : "rb");
#endif
}
inline bool slurp(const fs::path &p, Bytes &d) {
    FILE *f = open_file(p, false);
    if (!f) return false;
    std::error_code ec; const auto n = fs::file_size(p, ec);
    d.resize(ec ? 0 : (size_t)n);
    const bool ok = !ec && std::fread(d.data(), 1, d.size(), f) == d.size();
    std::fclose(f);
    return ok;
}
inline bool spit(const fs::path &p, const Bytes &d) {                       // eerst .tmp: nooit een half bestand
    fs::path t = p; t += ".tmp";
    FILE *f = open_file(t, true);
    if (!f) return false;
    bool ok = std::fwrite(d.data(), 1, d.size(), f) == d.size();
    ok = std::fclose(f) == 0 && ok;
    std::error_code ec;
    if (ok) { fs::rename(t, p, ec); ok = !ec; }
    if (!ok) fs::remove(t, ec);
    return ok;
}
inline void sink(void *c, void *d, int n) { Bytes &b = *(Bytes *)c; b.insert(b.end(), (uint8_t *)d, (uint8_t *)d + n); }
inline uint16_t g16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
inline uint32_t g32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// Wat de setup maakt. Ophogen zodra de uitkomst anders wordt: dan bouwt iedereen opnieuw.
constexpr int kBuild = 1;
inline int built(const std::string &studio) {                               // 0 = (nog) niet klaar
    Bytes d; if (!slurp(path_of(studio) / "setup.ok", d)) return 0;
    return std::atoi(std::string(d.begin(), d.end()).c_str());
}

// ---- De disc ------------------------------------------------------------------
// CHD leest de lezer van de engine; wie maker.h los gebruikt, heeft dan geen CHD.
struct ChdReader { void *(*open)(const char *); int (*sector)(void *, uint32_t, uint8_t *, int); void (*close)(void *); };
inline ChdReader chd_reader{};
struct Disc {
    FILE *f = nullptr; void *chd = nullptr; int sector = 2352, head = 24;
    struct Item { uint32_t lba, size; };
    std::map<std::string, Item> items;
    std::mutex m;
    ~Disc() { if (f) std::fclose(f); if (chd) chd_reader.close(chd); }
    bool seek(uint64_t at) {
#ifdef _WIN32
        return _fseeki64(f, (long long)at, SEEK_SET) == 0;
#else
        return fseeko(f, (off_t)at, SEEK_SET) == 0;
#endif
    }
    bool read(uint32_t lba, uint32_t size, Bytes &o) {
        std::lock_guard<std::mutex> l(m);
        if (size > 64u << 20) return false;
        o.assign((size + 2047u) / 2048u * 2048u, 0);
        Bytes raw((size_t)sector * 64);
        const uint32_t n = (size + 2047u) / 2048u;
        if (chd) {
            for (uint32_t i = 0; i < n; ++i) if (!chd_reader.sector(chd, lba + i, &o[(size_t)i * 2048], 2048)) return false;
            o.resize(size);
            return true;
        }
        for (uint32_t i = 0; i < n; i += 64) {
            const uint32_t k = std::min(64u, n - i);
            if (!seek((uint64_t)(lba + i) * (uint64_t)sector) || std::fread(raw.data(), (size_t)sector, k, f) != k) return false;
            for (uint32_t q = 0; q < k; ++q) std::memcpy(&o[(size_t)(i + q) * 2048], &raw[(size_t)q * (size_t)sector + (size_t)head], 2048);
        }
        o.resize(size);
        return true;
    }
    void walk(uint32_t lba, uint32_t size, const std::string &dir, int deep) {
        Bytes b;
        if (deep > 6 || !read(lba, size, b)) return;
        for (size_t o = 0; o + 33 < b.size();) {
            const size_t L = b[o];
            if (!L) { o = (o / 2048 + 1) * 2048; continue; }
            if (o + L > b.size() || 33u + b[o + 32] > L) return;
            const uint8_t *e = &b[o]; o += L;
            std::string nm((const char *)e + 33, e[32]);
            if (nm.size() == 1 && (unsigned char)nm[0] < 2) continue;
            nm = nm.substr(0, nm.find(';'));
            if (e[25] & 2) walk(g32(e + 2), g32(e + 10), dir + nm + "/", deep + 1);
            else items[dir + nm] = {g32(e + 2), g32(e + 10)};
        }
    }
    bool open(std::string name, std::string &why) {
        fs::path p = path_of(name);
        std::string ext = p.extension().string();
        for (char &c : ext) c = (char)std::tolower((unsigned char)c);
        if (ext == ".cue") {
            Bytes c;
            if (!slurp(p, c) || c.size() > 1u << 20) { why = "The .cue file cannot be opened."; return false; }
            const std::string t(c.begin(), c.end());
            const size_t a = t.find('"'), b = a == std::string::npos ? a : t.find('"', a + 1);
            if (b == std::string::npos) { why = "The .cue file names no .bin file."; return false; }
            p = p.parent_path() / path_of(t.substr(a + 1, b - a - 1));
        }
        if (ext == ".chd" && chd_reader.open) {
            chd = chd_reader.open(name.c_str());
            Bytes v;
            if (!chd || !read(16, 2048, v) || std::memcmp(&v[1], "CD001", 5)) { why = "This .chd file cannot be read as a PlayStation disc."; return false; }
            walk(g32(&v[158]), g32(&v[166]), "", 0);
            return true;
        }
        f = open_file(p, false);
        if (!f) { why = "The disc file cannot be opened."; return false; }
        for (const auto &[s, h] : {std::pair{2352, 24}, {2352, 16}, {2048, 0}, {2336, 8}}) {
            uint8_t b[6] = {};
            if (seek(16ull * (uint64_t)s + (uint64_t)h) && std::fread(b, 1, 6, f) == 6 && !std::memcmp(b + 1, "CD001", 5)) {
                sector = s; head = h;
                Bytes v;
                if (!read(16, 2048, v)) break;
                walk(g32(&v[158]), g32(&v[166]), "", 0);
                return true;
            }
        }
        why = "This is not a PlayStation disc image. Pick the .cue, .bin or .chd file.";
        return false;
    }
};

// ---- Beeldbewerking -------------------------------------------------------------
struct Img { int w = 0, h = 0, c = 0; Floats d; Img() = default; Img(int W, int H, int C) : w(W), h(H), c(C), d((size_t)W * (size_t)H * (size_t)C) {}
    float *at(int x, int y) { return &d[((size_t)y * (size_t)w + (size_t)x) * (size_t)c]; }
    const float *at(int x, int y) const { return &d[((size_t)y * (size_t)w + (size_t)x) * (size_t)c]; } };
inline int mirror(int i, int n) { if (n == 1) return 0; while (i < 0 || i >= n) i = i < 0 ? -i : 2 * n - 2 - i; return i; }
// Verkleinen/vergroten in twee stappen met een lijst gewichten per uitkomst.
struct Taps { std::vector<int> at; std::vector<float> w; int n = 0; };
enum How { AREA, LINEAR, CUBIC };
inline Taps taps(int in, int out, How how) {
    Taps t; const double s = (double)in / out;
    t.n = how == AREA ? (int)std::ceil(s) + 1 : how == LINEAR ? 2 : 4;
    t.at.assign((size_t)out * (size_t)t.n, 0); t.w.assign((size_t)out * (size_t)t.n, 0);
    for (int o = 0; o < out; ++o) for (int k = 0; k < t.n; ++k) {
        const size_t q = (size_t)o * (size_t)t.n + (size_t)k;
        if (how == AREA) {
            const double a = o * s, b = a + s; const int i = (int)std::floor(a) + k;
            t.at[q] = std::clamp(i, 0, in - 1); t.w[q] = (float)(std::max(0.0, std::min(b, i + 1.0) - std::max(a, (double)i)) / s);
        } else {
            const double f = (o + 0.5) * s - 0.5; const int i = (int)std::floor(f); const double u = f - i;
            if (how == LINEAR) { t.at[q] = std::clamp(i + k, 0, in - 1); t.w[q] = (float)(k ? u : 1 - u); }
            else { const double x = std::fabs(u - (k - 1)), A = -0.75; t.at[q] = std::clamp(i + k - 1, 0, in - 1);
                   t.w[q] = (float)(x <= 1 ? ((A + 2) * x - (A + 3)) * x * x + 1 : x < 2 ? (((x - 5) * x + 8) * x - 4) * A : 0); }
        }
    }
    return t;
}
inline Img resize(const Img &s, int W, int H, How how) {
    const Taps tx = taps(s.w, W, how), ty = taps(s.h, H, how);
    Img a(W, s.h, s.c), o(W, H, s.c); const int c = s.c;
    for (int y = 0; y < s.h; ++y) for (int x = 0; x < W; ++x) { float *q = a.at(x, y);
        for (int k = 0; k < tx.n; ++k) { const float w = tx.w[(size_t)(x * tx.n + k)]; if (w == 0) continue; const float *p = s.at(tx.at[(size_t)(x * tx.n + k)], y); for (int i = 0; i < c; ++i) q[i] += p[i] * w; } }
    for (int y = 0; y < H; ++y) for (int k = 0; k < ty.n; ++k) { const float w = ty.w[(size_t)(y * ty.n + k)]; if (w == 0) continue;
        const float *p = a.at(0, ty.at[(size_t)(y * ty.n + k)]); float *q = o.at(0, y); for (int i = 0; i < W * c; ++i) q[i] += p[i] * w; }
    return o;
}
inline Img blur(const Img &s, float sigma) {
    const int n = ((int)std::lround(sigma * 8 + 1)) | 1, r = n / 2, c = s.c; Floats k((size_t)n); float sum = 0;
    for (int i = 0; i < n; ++i) sum += k[(size_t)i] = std::exp(-(float)((i - r) * (i - r)) / (2 * sigma * sigma));
    for (float &v : k) v /= sum;
    Img a(s.w, s.h, c), o(s.w, s.h, c);
    for (int y = 0; y < s.h; ++y) { const float *p = s.at(0, y); float *q = a.at(0, y);
        for (int i = 0; i < n; ++i) { const float w = k[(size_t)i];
            for (int x = 0; x < s.w; ++x) { if (x + i - r < 0 || x + i - r >= s.w) { const int m = mirror(x + i - r, s.w); for (int j = 0; j < c; ++j) q[x * c + j] += p[m * c + j] * w; } }
            const int a0 = std::max(0, r - i), a1 = std::min(s.w, s.w + r - i);
            for (int x = a0 * c; x < a1 * c; ++x) q[x] += p[x + (i - r) * c] * w; } }
    for (int y = 0; y < s.h; ++y) for (int i = 0; i < n; ++i) { const float *p = a.at(0, mirror(y + i - r, s.h)); float *q = o.at(0, y); const float w = k[(size_t)i]; for (int x = 0; x < s.w * c; ++x) q[x] += p[x] * w; }
    return o;
}
// Dichtstbijzijnde plek waar seed waar is (exacte afstand).
inline std::vector<int> nearest(const std::vector<uint8_t> &seed, int w, int h) {
    std::vector<int> col((size_t)w * (size_t)h, -1), out((size_t)w * (size_t)h, -1);
    for (int x = 0; x < w; ++x) {
        int last = -1;
        for (int y = 0; y < h; ++y) { if (seed[(size_t)(y * w + x)]) last = y; col[(size_t)(y * w + x)] = last; }
        last = -1;
        for (int y = h - 1; y >= 0; --y) { if (seed[(size_t)(y * w + x)]) last = y; int &c = col[(size_t)(y * w + x)]; if (last >= 0 && (c < 0 || last - y < y - c)) c = last; }
    }
    std::vector<int> v((size_t)w); std::vector<double> z((size_t)w + 1);
    for (int y = 0; y < h; ++y) {
        int k = -1;
        auto g = [&](int x) { const double d = y - col[(size_t)(y * w + x)]; return d * d; };
        for (int x = 0; x < w; ++x) {
            if (col[(size_t)(y * w + x)] < 0) continue;
            double s = -1e18;
            while (k >= 0) { const int p = v[(size_t)k]; s = (g(x) + (double)x * x - g(p) - (double)p * p) / (2.0 * (x - p)); if (s <= z[(size_t)k]) --k; else break; }
            if (k < 0) s = -1e18;
            v[(size_t)++k] = x; z[(size_t)k] = s;
        }
        if (k < 0) continue;
        for (int x = 0, i = 0; x < w; ++x) { while (i < k && z[(size_t)i + 1] < x) ++i; const int p = v[(size_t)i]; out[(size_t)(y * w + x)] = col[(size_t)(y * w + p)] * w + p; }
    }
    return out;
}
inline float clip(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline uint8_t to8(float v) { return (uint8_t)(clip(v) * 255.0f + 0.5f); }

// ---- Het netwerk ------------------------------------------------------------------
// 5x5 (8 -> 48), zes keer 3x3 (48 -> 48, per twee met een omweg), 3x3 (48 -> 64 = 4x4 RGBA).
struct Net {
    struct Layer { int ci, co, k; Floats w, b; };
    std::vector<Layer> L; bool fast = false;
    bool load(const Bytes &d) {
        L.clear(); size_t at = 0;
        for (int i = 0; i < 8; ++i) {
            Layer l{i ? 48 : 8, i == 7 ? 64 : 48, i ? 3 : 5, {}, {}};
            l.w.resize((size_t)(l.k * l.k * l.ci * l.co)); l.b.resize((size_t)l.co);
            const size_t nw = l.w.size() * 4, nb = l.b.size() * 4;
            if (at + nw + nb > d.size()) return false;
            std::memcpy(l.w.data(), &d[at], nw); std::memcpy(l.b.data(), &d[at + nw], nb); at += nw + nb;
            L.push_back(std::move(l));
        }
        return at == d.size();
    }
#ifdef MAKER_X64
    template <int V, int P> __attribute__((target("avx2,fma"))) static void block(const Layer &l, const float *x, size_t row, float *y, int v0) {
        __m256 s[P][V];
        for (int v = 0; v < V; ++v) { const __m256 b = _mm256_loadu_ps(&l.b[(size_t)(v0 + v * 8)]); for (int p = 0; p < P; ++p) s[p][v] = b; }
        const float *w = l.w.data() + v0;
        for (int a = 0; a < l.k; ++a) { const float *q = x + (size_t)a * row;
            for (int c = 0; c < l.k * l.ci; ++c, w += l.co) {
                __m256 k[V]; for (int v = 0; v < V; ++v) k[v] = _mm256_loadu_ps(w + v * 8);
                for (int p = 0; p < P; ++p) { const __m256 z = _mm256_broadcast_ss(q + c + p * l.ci); for (int v = 0; v < V; ++v) s[p][v] = _mm256_fmadd_ps(z, k[v], s[p][v]); } } }
        for (int p = 0; p < P; ++p) for (int v = 0; v < V; ++v) _mm256_storeu_ps(y + p * l.co + v0 + v * 8, s[p][v]);
    }
    static void conv_fast(const Layer &l, const float *x, int W, int H, float *y) {
        const size_t row = (size_t)(W + l.k - 1) * (size_t)l.ci;
        for (int i = 0; i < H; ++i) for (int v = 0; v < l.co;) {
            const bool two = l.co - v == 16 || l.co - v == 64 - 48; int j = 0;
            const float *xi = x + (size_t)i * row; float *yi = y + (size_t)i * (size_t)W * (size_t)l.co;
            if (two) { for (; j + 4 <= W; j += 4) block<2, 4>(l, xi + j * l.ci, row, yi + j * l.co, v); for (; j < W; ++j) block<2, 1>(l, xi + j * l.ci, row, yi + j * l.co, v); v += 16; }
            else { for (; j + 4 <= W; j += 4) block<3, 4>(l, xi + j * l.ci, row, yi + j * l.co, v); for (; j < W; ++j) block<3, 1>(l, xi + j * l.ci, row, yi + j * l.co, v); v += 24; }
        }
    }
#endif
    static void conv_plain(const Layer &l, const float *x, int W, int H, float *y) {
        const size_t row = (size_t)(W + l.k - 1) * (size_t)l.ci;
        for (int i = 0; i < H; ++i) for (int j = 0; j < W; ++j) {
            float *o = y + ((size_t)i * (size_t)W + (size_t)j) * (size_t)l.co; const float *w = l.w.data();
            for (int v = 0; v < l.co; ++v) o[v] = l.b[(size_t)v];
            for (int a = 0; a < l.k; ++a) { const float *q = x + (size_t)(i + a) * row + (size_t)(j * l.ci);
                for (int c = 0; c < l.k * l.ci; ++c, w += l.co) { const float z = q[c]; for (int v = 0; v < l.co; ++v) o[v] += z * w[v]; } }
        }
    }
    void conv(const Layer &l, const Floats &in, int W, int H, Floats &out, Floats &tmp) const {
        const int p = l.k / 2, c = l.ci; tmp.resize((size_t)(W + 2 * p) * (size_t)(H + 2 * p) * (size_t)c); out.resize((size_t)W * (size_t)H * (size_t)l.co);
        for (int y = -p; y < H + p; ++y) for (int x = -p; x < W + p; ++x)
            std::memcpy(&tmp[((size_t)(y + p) * (size_t)(W + 2 * p) + (size_t)(x + p)) * (size_t)c], &in[((size_t)std::clamp(y, 0, H - 1) * (size_t)W + (size_t)std::clamp(x, 0, W - 1)) * (size_t)c], (size_t)c * 4);
#ifdef MAKER_X64
        if (fast) { conv_fast(l, tmp.data(), W, H, out.data()); return; }
#endif
        conv_plain(l, tmp.data(), W, H, out.data());
    }
    Img tile(const Img &s) const {                                          // s: 0..1
        const int W = s.w, H = s.h; const size_t N = (size_t)W * (size_t)H;
        Floats in(N * 8), h, y, t, tmp;
        for (size_t i = 0; i < N; ++i) { for (int k = 0; k < 3; ++k) in[i * 8 + (size_t)k] = s.d[i * 4 + (size_t)k] - (s.d[i * 4 + 3] > 0 ? 0.5f : 0); in[i * 8 + 3] = s.d[i * 4 + 3]; }
        auto act = [](Floats &v) { for (float &q : v) q = q > 0 ? q : 0.05f * q; };
        conv(L[0], in, W, H, h, tmp); act(h);
        for (size_t l = 1; l <= 6; l += 2) { conv(L[l], h, W, H, t, tmp); act(t); conv(L[l + 1], t, W, H, y, tmp); for (size_t i = 0; i < h.size(); ++i) h[i] += y[i]; }
        conv(L[7], h, W, H, y, tmp);
        Img o(W * 4, H * 4, 4);
        for (int i = 0; i < H; ++i) for (int j = 0; j < W; ++j) for (int a = 0; a < 4; ++a) for (int c = 0; c < 4; ++c) { float *q = o.at(j * 4 + c, i * 4 + a);
            for (int k = 0; k < 4; ++k) q[k] = s.at(j, i)[k] + y[((size_t)i * (size_t)W + (size_t)j) * 64 + (size_t)((a * 4 + c) * 4 + k)]; }
        return o;
    }
    // In vakken van 128, met 9 pixels rand: verder kijkt het netwerk niet. need = welke
    // pixels ertoe doen (leeg = alles); de andere vakken worden gewoon vergroot.
    Img up(const Img &s, const std::vector<uint8_t> &need = {}) const {
        const int T = 128, P = 9; Img o(s.w * 4, s.h * 4, 4);
        for (int y = 0; y < s.h; y += T) for (int x = 0; x < s.w; x += T) {
            const int w = std::min(T, s.w - x), h = std::min(T, s.h - y);
            if (!need.empty()) {
                bool any = false;
                for (int i = std::max(0, y - 4); !any && i < std::min(s.h, y + h + 4); ++i) for (int j = std::max(0, x - 4); !any && j < std::min(s.w, x + w + 4); ++j) any = need[(size_t)(i * s.w + j)] != 0;
                if (!any) { for (int i = 0; i < h * 4; ++i) for (int j = 0; j < w * 4; ++j) std::memcpy(o.at(x * 4 + j, y * 4 + i), s.at(x + j / 4, y + i / 4), 16); continue; }
            }
            Img a(w + 2 * P, h + 2 * P, 4);
            for (int i = 0; i < a.h; ++i) for (int j = 0; j < a.w; ++j) std::memcpy(a.at(j, i), s.at(std::clamp(x + j - P, 0, s.w - 1), std::clamp(y + i - P, 0, s.h - 1)), 16);
            const Img b = tile(a);
            for (int i = 0; i < h * 4; ++i) std::memcpy(o.at(x * 4, y * 4 + i), b.at(P * 4, P * 4 + i), (size_t)w * 64);
        }
        return o;
    }
};

// ---- Recept ------------------------------------------------------------------------
struct Reader {
    const Bytes &d; size_t at = 0; bool bad = false;
    const uint8_t *take(size_t n) { static const uint8_t zero[8] = {}; if (at + n > d.size()) { bad = true; return zero; } const uint8_t *p = &d[at]; at += n; return p; }
    int u8() { return *take(1); }
    int u16() { return g16(take(2)); }
    uint32_t u32() { return g32(take(4)); }
    std::string str() { const size_t n = (size_t)u8(); if (at + n > d.size()) { bad = true; return {}; } std::string s((const char *)&d[at], n); at += n; return s; }
    Bytes rle(size_t want) {
        const size_t n = u32(), end = at + n; Bytes o;
        if (end > d.size()) { bad = true; return Bytes(want); }
        o.reserve(want);
        while (at < end) { const uint8_t v = d[at++]; size_t k = 0; int sh = 0; while (at < end) { const uint8_t b = d[at++]; k |= (size_t)(b & 127) << sh; sh += 7; if (!(b & 128)) break; } if (o.size() + k > want) { bad = true; break; } o.insert(o.end(), k, v); }
        if (o.size() != want) { bad = true; o.resize(want); }
        return o;
    }
};
struct SceneDef { int car; std::vector<int> files; };
struct Scene { std::vector<uint16_t> vr; Bytes map; };
struct Overlay { int x0, y0, x1, y1, kind, ty, H; Bytes cov; };
struct Crop { int x0, y0, x1, y1; std::string name; };
struct Seg { int src; uint32_t at; int n; };
struct Job { int scene, page, cat, semi, scale, map = -1, mapk = 0, flags, group; std::vector<Seg> pal; Bytes mask, plate[2]; std::vector<int> texts; std::string label; std::vector<Crop> crops; int first = 0; };
struct Use { int crop, x0, y0, x1, y1; };
struct Group { int page, clut; std::vector<Use> use; };
struct Tile { int x0, y0, x1, y1, group, x, y; };
struct Section { uint32_t at; int cut[3], mode[3]; };
struct Model { int scene, file, w, h, s, mid[3]; std::string name; std::vector<Section> sec; std::vector<Group> groups; std::vector<Tile> tiles; std::vector<int> tix; };
struct ModelFile { std::string name; bool wily; std::vector<Model> parts; };
enum { C_TRACK, C_OBJECT, C_SKY, C_HUD, C_EFFECT, C_LETTERS, C_CAR, C_FACE, C_MENU, C_GARAGE };

using Decode = std::function<bool(const Bytes &, int &, int &, Bytes &)>;       // PNG/JPG -> RGBA

struct Maker {
    // Invoer
    std::string disc, recipe, net, pack, studio;                           // pack = .../SLES-00766, studio = map met .bcs
    Decode decode; bool avx2 = false; int threads = 0;
    // Voortgang, vanaf elke thread te lezen
    std::atomic<uint64_t> done{0}, total{1}; std::atomic<bool> stop{false}; std::atomic<int> stage{0}, made{0}, count{0};
    std::string error; bool wrong_disc = false;                            // fout ligt aan het gekozen bestand

    Bytes rec; Disc cd; Net nn;
    std::vector<std::string> files, groups; std::vector<SceneDef> scenes; std::vector<Overlay> texts; Bytes font, fontrep; std::vector<Job> jobs; std::vector<ModelFile> models; int ncrops = 0; uint32_t check = 0;
    std::map<std::string, std::shared_ptr<Bytes>> loaded; std::mutex lock; std::vector<uint16_t> table; std::vector<std::string> crop_file;
    std::map<int, std::shared_ptr<Scene>> live;
    fs::path hd_dir() const { return path_of(pack) / "replacements" / "claude"; }

    bool fail(const std::string &s) { std::lock_guard<std::mutex> l(lock); if (error.empty()) error = s; stop = true; return false; }
    std::shared_ptr<Bytes> file(const std::string &n) {
        std::lock_guard<std::mutex> l(lock);
        auto &p = loaded[n];
        if (!p) { p = std::make_shared<Bytes>(); const auto i = cd.items.find(n); if (i == cd.items.end() || !cd.read(i->second.lba, i->second.size, *p)) { if (error.empty()) error = "The disc misses a file or is damaged: " + n; stop = true; p->assign(16, 0xFF); } }
        return p;
    }
    struct Chunk { int type; size_t at, n; };
    static std::vector<Chunk> chunks(const Bytes &b) {
        std::vector<Chunk> o; size_t at = 0;
        while (at + 4 <= b.size()) { const size_t n = b[at + 1] | (size_t)b[at + 2] << 8 | (size_t)b[at + 3] << 16; if (b[at] == 0xFF || at + 4 + n > b.size()) break; o.push_back({b[at], at + 4, n}); at += 4 + n; }
        return o;
    }
    static void put(Scene &s, int x, int y, int w, int h, const uint8_t *d, int stride) {
        for (int i = 0; i < h && y + i < 512; ++i) for (int j = 0; j < w && x + j < 1024; ++j) s.vr[(size_t)((y + i) * 1024 + x + j)] = g16(d + (i * stride + j) * 2);
    }
    std::shared_ptr<Scene> scene(int id) {
        { std::lock_guard<std::mutex> l(lock); const auto i = live.find(id); if (i != live.end()) return i->second; }
        auto s = std::make_shared<Scene>(); s->vr.assign(1024 * 512, 0);
        const SceneDef &d = scenes[(size_t)id];
        std::vector<std::string> fl; for (int f : d.files) fl.push_back(files[(size_t)f]);
        if (d.car >= 0) fl = {"CHAR/INIT.MAG", "CHAR/LOADING.MAG"};
        for (const auto &n : fl) { const auto b = file(n);
            for (const Chunk &c : chunks(*b)) { const uint8_t *p = b->data() + c.at;
                if (c.type == 0 && c.n >= 8) { const int w = g16(p + 4), h = g16(p + 6); if (8 + (size_t)w * (size_t)h * 2 <= c.n) put(*s, g16(p), g16(p + 2), w, h, p + 8, w); }
                else if ((c.type == 1 || c.type == 7) && c.n >= 320 * 32) put(*s, 0, c.type == 1 ? 496 : 480, 320, 16, p, 320);
                else if (c.type == 4 && c.n >= 480) s->map.assign(p, p + 480); } }
        if (d.car >= 0) { const auto b = file("CHAR/PL_PIX.MAG"); const auto c = chunks(*b);
            if ((size_t)d.car < c.size() && c[(size_t)d.car].n >= 8 + 256 * 128) { const uint8_t *p = b->data() + c[(size_t)d.car].at + 8; put(*s, 320, 0, 64, 256, p, 64); } }
        std::lock_guard<std::mutex> l(lock); live[id] = s; return s;
    }
    static void rgba(uint16_t v, uint8_t *o) { for (int k = 0; k < 3; ++k) o[k] = (uint8_t)(((v >> (5 * k) & 31) * 255 + 15) / 31); o[3] = v == 0 ? 0 : v & 0x8000 ? 128 : 255; }
    static Bytes page(const Scene &s, int tp) {                            // 256x256 nummers
        Bytes o(65536); const int px = (tp & 15) * 64, py = (tp >> 4 & 1) * 256;
        for (int y = 0; y < 256; ++y) for (int x = 0; x < 256; ++x) { const int wx = px + (tp & 0x80 ? x / 2 : x / 4); if (wx >= 1024) continue; const int v = s.vr[(size_t)((py + y) * 1024 + wx)]; o[(size_t)(y * 256 + x)] = (uint8_t)(tp & 0x80 ? v >> (8 * (x & 1)) & 255 : v >> (4 * (x & 3)) & 15); }
        return o;
    }
    std::vector<uint16_t> palette(const Job &j, const Scene &s) {
        std::vector<uint16_t> p;
        for (const Seg &q : j.pal) for (int i = 0; i < q.n; ++i) { const size_t a = (size_t)q.at + (size_t)i; p.push_back(q.src == 0 ? (a < s.vr.size() ? s.vr[a] : 0) : q.src == 1 ? (a < table.size() ? table[a] : 0) : (uint16_t)q.at); }
        p.resize(256); return p;
    }
    bool parse() {
        Reader r{rec}; const uint8_t *m = r.take(4);
        if (std::memcmp(m, "BCR1", 4)) return fail("studio/setup.bcr is missing or damaged.");
        check = r.u32();
        for (int n = r.u16(); n-- && !r.bad;) files.push_back(r.str());
        for (int n = r.u16(); n-- && !r.bad;) { SceneDef s; s.car = (int8_t)r.u8(); for (int k = r.u8(); k--;) s.files.push_back(r.u16()); scenes.push_back(s); }
        for (int n = r.u16(); n-- && !r.bad;) { Overlay o; o.x0 = r.u16(); o.y0 = r.u16(); o.x1 = r.u16(); o.y1 = r.u16(); o.kind = r.u8(); o.ty = r.u16(); o.H = r.u16(); o.cov = r.rle((size_t)(o.x1 - o.x0) * (size_t)(o.y1 - o.y0) * 16); texts.push_back(std::move(o)); }
        font = r.rle(1536 * 1536); fontrep = r.rle(65536);
        for (int n = r.u8(); n-- && !r.bad;) groups.push_back(r.str());
        const int nj = r.u16(); ncrops = r.u16(); int k = 0;
        for (int i = 0; i < nj && !r.bad; ++i) {
            Job j; j.scene = r.u16(); j.page = r.u8(); j.cat = r.u8(); j.semi = r.u8(); j.scale = r.u8();
            for (int n = r.u8(); n--;) { Seg s; s.src = r.u8(); s.at = r.u32(); s.n = r.u16(); j.pal.push_back(s); }
            j.mask = r.rle(65536); const int mp = r.u16(); if (mp != 0xFFFF) { j.map = mp; j.mapk = r.u8(); }
            j.flags = r.u8(); for (int n = r.u8(); n--;) j.texts.push_back(r.u16());
            if (j.flags & 4) for (auto &p : j.plate) p = r.rle(104 * 124);
            j.group = r.u8(); j.label = r.str(); j.first = k;
            for (int n = r.u8(); n--; ++k) { Crop c; c.x0 = r.u16(); c.y0 = r.u16(); c.x1 = r.u16(); c.y1 = r.u16(); c.name = "texupload-" + r.str(); j.crops.push_back(c); }
            jobs.push_back(std::move(j));
        }
        for (int n = r.u16(); n-- && !r.bad;) { ModelFile f; f.name = r.str(); const int np = r.u8(); f.wily = r.u8() != 0;
            for (int p = 0; p < np && !r.bad; ++p) { r.u32(); Model o; o.scene = r.u16(); o.name = r.str(); o.file = r.u16(); o.w = r.u16(); o.h = r.u16(); o.s = r.u8(); for (int &q : o.mid) q = (int)r.u32();
                for (int q = r.u16(); q--;) { Section s; s.at = r.u32(); for (int a = 0; a < 3; ++a) { s.cut[a] = (int)r.u32(); s.mode[a] = r.u8(); } o.sec.push_back(s); }
                for (int q = r.u16(); q-- && !r.bad;) { Group g; g.page = r.u8(); g.clut = r.u16(); for (int u = r.u16(); u--;) { Use e; e.crop = r.u16(); e.x0 = r.u16(); e.y0 = r.u16(); e.x1 = r.u16(); e.y1 = r.u16(); g.use.push_back(e); } o.groups.push_back(g); }
                for (int q = r.u16(); q-- && !r.bad;) { Tile t; t.x0 = r.u16(); t.y0 = r.u16(); t.x1 = r.u16(); t.y1 = r.u16(); t.group = r.u16(); t.x = r.u16(); t.y = r.u16(); o.tiles.push_back(t); }
                for (uint32_t q = r.u32(); q-- && !r.bad;) o.tix.push_back(r.u16());
                f.parts.push_back(std::move(o)); }
            models.push_back(std::move(f)); }
        return !r.bad || fail("studio/setup.bcr is damaged.");
    }

    // ---- Textures: zelfde stappen als het oorspronkelijke pakket --------------------
    static Img solid(const Bytes &I, const std::vector<uint16_t> &P) {
        Img o(256, 256, 4);
        for (size_t i = 0; i < 65536; ++i) { uint8_t c[4]; rgba(P[I[i]], c); if (c[3]) { for (size_t k = 0; k < 3; ++k) o.d[i * 4 + k] = c[k] / 255.0f; o.d[i * 4 + 3] = 1; } }
        return o;
    }
    static Img cut(const Img &s, int x0, int y0, int x1, int y1) { Img o(x1 - x0, y1 - y0, s.c); for (int y = 0; y < o.h; ++y) std::memcpy(o.at(0, y), s.at(x0, y0 + y), (size_t)(o.w * s.c) * 4); return o; }
    static Img post(const Img &hr, const Img &lr, int cat) {
        Img c(hr.w, hr.h, 3); const size_t N = (size_t)hr.w * (size_t)hr.h;
        for (size_t i = 0; i < N; ++i) for (size_t k = 0; k < 3; ++k) c.d[i * 3 + k] = clip(hr.d[i * 4 + k]);
        Img d = resize(c, lr.w, lr.h, AREA);
        for (size_t i = 0; i < (size_t)lr.w * (size_t)lr.h; ++i) for (size_t k = 0; k < 3; ++k) d.d[i * 3 + k] = lr.d[i * 4 + 3] > 0 ? lr.d[i * 4 + k] - d.d[i * 3 + k] : 0;
        const Img u = resize(blur(d, 1.2f), hr.w, hr.h, LINEAR);
        for (size_t i = 0; i < N * 3; ++i) c.d[i] = clip(c.d[i] + u.d[i] * 0.9f);
        if (cat == C_TRACK || cat == C_SKY || cat == C_OBJECT || cat == C_MENU || cat == C_GARAGE || cat == C_CAR) {
            const Img b = blur(c, 1.1f); Img s(c.w, c.h, 3);
            for (int y = 0; y < c.h; ++y) { const float *r[3] = {c.at(0, std::max(0, y - 1)), c.at(0, y), c.at(0, std::min(c.h - 1, y + 1))}; const float *q = b.at(0, y); float *o = s.at(0, y);
                for (int x = 0; x < c.w; ++x) for (int k = 0; k < 3; ++k) { float lo = 9, hi = -9;
                    for (int i = 0; i < 3; ++i) for (int j = std::max(0, x - 1); j <= std::min(c.w - 1, x + 1); ++j) { const float v = r[i][j * 3 + k]; lo = std::min(lo, v); hi = std::max(hi, v); }
                    const float v = r[1][x * 3 + k]; o[x * 3 + k] = clip(std::min(std::max(v + 0.45f * (v - q[x * 3 + k]), lo - 0.02f), hi + 0.02f)); } }
            c = std::move(s);
        }
        Img o(hr.w, hr.h, 4);
        for (size_t i = 0; i < N; ++i) { for (size_t k = 0; k < 3; ++k) o.d[i * 4 + k] = c.d[i * 3 + k]; o.d[i * 4 + 3] = hr.d[i * 4 + 3]; }
        return o;
    }
    static void paste(Img &o, const Img &s, int x, int y) { for (int i = 0; i < s.h; ++i) std::memcpy(o.at(x, y + i), s.at(0, i), (size_t)(s.w * s.c) * 4); }
    Img full(const Job &j, const Bytes &I, const std::vector<uint16_t> &P) {
        Img pg = solid(I, P), out(1024, 1024, 4); int x0 = 256, y0 = 256, x1 = 0, y1 = 0; bool all = true;
        for (int y = 0; y < 256; ++y) for (int x = 0; x < 256; ++x) if (j.mask[(size_t)(y * 256 + x)]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); } else all = false;
        if (x1 < x0) return out;
        x0 = std::max(0, x0 - 12); y0 = std::max(0, y0 - 12); x1 = std::min(256, x1 + 13); y1 = std::min(256, y1 + 13);
        if (j.map >= 0) {
            Img q = cut(pg, x0, y0, x1, y1); paste(out, post(nn.up(q), q, j.cat), x0 * 4, y0 * 4);
            const auto s = scene(j.map); if (s->map.size() < 480) return out;
            const Bytes J = page(*s, 0x1E); Img w(672, 256, 4); int a = 20, b = -1;
            for (int r = 0; r < 8; ++r) for (int c = 0; c < 20; ++c) { const uint8_t *m = &s->map[(size_t)(r * 20 + c) * 3]; const bool me = m[2] == j.mapk; if (me) { a = std::min(a, c); b = std::max(b, c); }
                const uint32_t cl = 0x7BC0u + m[2]; const uint16_t *pl = &s->vr[(size_t)((cl >> 6 & 511) * 1024 + (cl & 63) * 16)];
                for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) { uint8_t p[4]; rgba(me ? P[J[(size_t)(((m[1] + y) & 255) * 256 + ((m[0] + x) & 255))]] : pl[J[(size_t)(((m[1] + y) & 255) * 256 + ((m[0] + x) & 255))]], p); float *o = w.at(c * 32 + x + 16, r * 32 + y); if (p[3]) { for (int k = 0; k < 3; ++k) o[k] = p[k] / 255.0f; o[3] = 1; } } }
            for (int y = 0; y < 256; ++y) { std::memcpy(w.at(0, y), w.at(640, y), 256); std::memcpy(w.at(656, y), w.at(16, y), 256); }   // rondom
            if (b < 0) return out;
            q = cut(w, a * 32, 0, b * 32 + 64, 256); const Img h = post(nn.up(q), q, j.cat); std::set<int> did;
            for (int r = 0; r < 8; ++r) for (int c = 0; c < 20; ++c) { const uint8_t *m = &s->map[(size_t)(r * 20 + c) * 3]; if (m[2] != j.mapk || m[0] > 224 || m[1] > 224 || !did.insert(m[1] << 8 | m[0]).second) continue; const int hx = (c * 32 - a * 32 + 16) * 4; paste(out, cut(h, hx, r * 128, hx + 128, r * 128 + 128), m[0] * 4, m[1] * 4); }
            return out;
        }
        Img plain;
        if (!all) {
            std::vector<uint8_t> rest((size_t)(x1 - x0) * (size_t)(y1 - y0));
            for (const Crop &c : j.crops) for (int y = std::max(y0, c.y0); y < std::min(y1, c.y1); ++y) for (int x = std::max(x0, c.x0); x < std::min(x1, c.x1); ++x) rest[(size_t)((y - y0) * (x1 - x0) + x - x0)] = !j.mask[(size_t)(y * 256 + x)];
            const Img q = cut(pg, x0, y0, x1, y1); plain = post(nn.up(q, rest), q, j.cat);
            const auto n = nearest(j.mask, 256, 256); const Img o = pg; for (size_t i = 0; i < 65536; ++i) std::memcpy(&pg.d[i * 4], &o.d[(size_t)n[i] * 4], 16);
        }
        const Img q = cut(pg, x0, y0, x1, y1); std::vector<uint8_t> want;
        if (!all) { want.resize((size_t)q.w * (size_t)q.h); for (int y = 0; y < q.h; ++y) std::memcpy(&want[(size_t)(y * q.w)], &j.mask[(size_t)((y0 + y) * 256 + x0)], (size_t)q.w); }
        Img h = post(nn.up(q, want), q, j.cat);
        if (!all) for (int y = 0; y < h.h; ++y) for (int x = 0; x < h.w; ++x) if (!j.mask[(size_t)((y0 + y / 4) * 256 + x0 + x / 4)]) std::memcpy(h.at(x, y), plain.at(x, y), 16);
        paste(out, h, x0 * 4, y0 * 4); return out;
    }
    static Img checker(const float *c1, const float *c2) {                 // 32x32 tegel, eigen ontwerp
        Img o(128, 128, 3);
        for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) { const float X = x / 4.0f, Y = y / 4.0f; const bool k = ((int)(X / 16) + (int)(Y / 16)) % 2 == 0; const float fx = std::fmod(X, 16.0f) / 16, fy = std::fmod(Y, 16.0f) / 16;
            const float sh = 1 + 0.13f * (0.5f - fy) + 0.05f * (0.5f - fx), d = std::min(std::min(fx, fy), std::min(1 - fx, 1 - fy)) * 16, lit = (((fy < fx && fy < 1 - fx) || (fx < fy && fx < 1 - fy)) ? 1.0f : -1.0f) * clip(1 - d / 0.9f), rib = std::sin((X + Y) * 3.14159265f) * 0.022f * clip(d / 2);
            for (int i = 0; i < 3; ++i) o.at(x, y)[i] = clip((k ? c1 : c2)[i] * (sh + rib) + 0.16f * lit); }
        return o;
    }
    float tile_a[3] = {}, tile_b[3] = {}; bool tile_ok = false;
    void find_tile() {
        for (const Job &j : jobs) if (j.flags & 2) { const auto s = scene(j.scene); const Bytes I = page(*s, j.page); const auto P = palette(j, *s); uint8_t a[4], b[4]; rgba(P[I[32]], a); rgba(P[I[48]], b); for (int k = 0; k < 3; ++k) { tile_a[k] = a[k] / 255.0f; tile_b[k] = b[k] / 255.0f; } tile_ok = true; return; }
    }
    void text(Img &hr, const Bytes &I, const std::vector<uint16_t> &P, const Overlay &v) const {
        float p[16][3]; for (int i = 0; i < 16; ++i) { uint8_t c[4]; rgba(P[(size_t)i], c); for (int k = 0; k < 3; ++k) p[i][k] = c[k] / 255.0f; }
        const int W = (v.x1 - v.x0) * 4, H = (v.y1 - v.y0) * 4, px = v.kind ? 1 : 3; float top[3], bot[3], edge[3];
        for (int k = 0; k < 3; ++k) { if (!v.kind) { top[k] = std::min(p[1][k] * 1.04f + 0.10f, 1.0f); bot[k] = p[1][k] * 0.97f; edge[k] = p[5][k] * 0.55f; } else { top[k] = std::min(p[13][k] * 0.8f + 0.2f, 1.0f); bot[k] = p[13][k] * 0.45f + p[14][k] * 0.55f; edge[k] = p[15][k] * 0.75f; } }
        Img cov(W, H, 1), e(W, H, 1); for (size_t i = 0; i < v.cov.size(); ++i) cov.d[i] = v.cov[i] / 255.0f;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { float m = 0; for (int b = -px; b <= px; ++b) { const int r = px == 1 ? (b ? 0 : 1) : (b == -3 || b == 3) ? 0 : (b == 0) ? 3 : (b == -2 || b == 2) ? 2 : 3; if (y + b < 0 || y + b >= H) continue; for (int a = -r; a <= r; ++a) if (x + a >= 0 && x + a < W) m = std::max(m, *cov.at(x + a, y + b)); } *e.at(x, y) = m; }
        e = blur(e, 0.6f);
        auto ink = [&](int x, int y) { const int i = I[(size_t)((v.y0 + y) * 256 + v.x0 + x)]; return v.kind ? i >= 13 && i <= 15 : i >= 1 && i <= 7; };
        Bytes old((size_t)(W * H));
        for (int y = 0; y < v.y1 - v.y0; ++y) for (int x = 0; x < v.x1 - v.x0; ++x) if (ink(x, y)) for (int a = std::max(0, y * 4 - 4); a < std::min(H, y * 4 + 8); ++a) for (int b = std::max(0, x * 4 - 4); b < std::min(W, x * 4 + 8); ++b) old[(size_t)(a * W + b)] = 1;
        for (int y = 0; y < H; ++y) { const float g = clip((float)(y - v.ty * 4) / (float)std::max(1, v.H)); for (int x = 0; x < W; ++x) { float *o = hr.at(v.x0 * 4 + x, v.y0 * 4 + y), bg[4]; std::memcpy(bg, o, 16); if (old[(size_t)(y * W + x)]) bg[0] = bg[1] = bg[2] = bg[3] = 0;
            const float q = clip(*e.at(x, y)), c = *cov.at(x, y); for (int k = 0; k < 3; ++k) { const float b = bg[3] > 0.5f ? bg[k] : edge[k], s = edge[k] * q + b * (1 - q); o[k] = (top[k] * (1 - g) + bot[k] * g) * c + s * (1 - c); } o[3] = std::max(bg[3], *e.at(x, y)); } }
    }
    void special(const Job &j, const Bytes &I, const std::vector<uint16_t> &P, Img &hr) {
        for (int t : j.texts) text(hr, I, P, texts[(size_t)t]);
        if (j.flags & 2) { float a[3], b[3]; uint8_t c[4]; rgba(P[I[32]], c); for (int k = 0; k < 3; ++k) a[k] = c[k] / 255.0f; rgba(P[I[48]], c); for (int k = 0; k < 3; ++k) b[k] = c[k] / 255.0f; const Img t = checker(a, b); for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) { std::memcpy(hr.at(128 + x, y), t.at(x, y), 12); hr.at(128 + x, y)[3] = 1; } }
        if ((j.flags & 4) && tile_ok) { const int R[2][4] = {{0, 128, 160, 8}, {24, 0, 56, 8}}; const Img T = checker(tile_a, tile_b);
            for (int n = 0; n < 2; ++n) { const Bytes &m = j.plate[n]; Img s(104, 124, 1); bool any = false;
                for (int y = 0; y < 124; ++y) for (int x = 0; x < 104; ++x) { const bool k = m[(size_t)(y * 104 + x)] && (!y || m[(size_t)((y - 1) * 104 + x)]) && (!x || m[(size_t)(y * 104 + x - 1)]) && (!x || !y || m[(size_t)((y - 1) * 104 + x - 1)]); *s.at(x, y) = k; any |= k; }
                if (!any) continue;
                const Img h = blur(resize(s, 416, 496, LINEAR), 1.5f);
                for (int y = 0; y < 496; ++y) for (int x = 0; x < 416; ++x) { const int X = (x + R[n][2] * 4) % 128, Y = (y + (R[n][3] + 24) * 4) % 128; const float *fl = (X / 64 + Y / 64) % 2 == 0 ? tile_a : tile_b; const float k = clip(*h.at(x, y) * 1.3f - 0.3f); float *o = hr.at(R[n][0] * 4 + x, R[n][1] * 4 + y); for (int i = 0; i < 3; ++i) o[i] = clip(o[i] + (T.at(X, Y)[i] - fl[i]) * k); } } }
    }
    Bytes finish(const Img &src, const Job &j, const Bytes &I, const std::vector<uint16_t> &P, const Crop &r, int from, int s, float gain, int &W, int &H) const {
        const int w = r.x1 - r.x0, h = r.y1 - r.y0; W = w * s; H = h * s; Img t = cut(src, r.x0 * from, r.y0 * from, r.x1 * from, r.y1 * from);
        if (s != from) t = resize(t, W, H, AREA);
        bool any = false, every = true; std::vector<uint8_t> al((size_t)(w * h)); Img semi(w, h, 1), near_(w, h, 1);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const uint16_t v = P[I[(size_t)((r.y0 + y) * 256 + r.x0 + x)]]; if (v) any = true; else every = false; *near_.at(x, y) = v != 0; *semi.at(x, y) = v && (v & 0x8000); }
        const size_t N = (size_t)W * (size_t)H; const bool letters = j.flags & 1;
        if (!letters) { if (every) for (size_t i = 0; i < N; ++i) t.d[i * 4 + 3] = 1; else if (!any) for (size_t i = 0; i < N; ++i) t.d[i * 4 + 3] = 0; }
        Bytes o(N * 4);
        if (j.semi && !letters) { const Img a = blur(semi, 0.8f), b = blur(near_, 0.8f); Img q(w, h, 1); for (size_t i = 0; i < q.d.size(); ++i) q.d[i] = a.d[i] / (b.d[i] + 1e-4f); q = resize(q, W, H, LINEAR);
            for (size_t i = 0; i < N; ++i) if (t.d[i * 4 + 3] >= 0.5f) { for (size_t k = 0; k < 3; ++k) o[i * 4 + k] = std::max<uint8_t>(1, to8(t.d[i * 4 + k])); o[i * 4 + 3] = q.d[i] > 0.5f ? 200 : 255; }
            return o; }
        std::vector<uint8_t> seed(N); bool full_ = true, some = false; for (size_t i = 0; i < N; ++i) { seed[i] = t.d[i * 4 + 3] >= 0.5f; full_ &= seed[i] != 0; some |= seed[i] != 0; }
        std::vector<int> n; if (!full_ && some) n = nearest(seed, W, H);
        for (size_t i = 0; i < N; ++i) { const size_t q = n.empty() ? i : (size_t)n[i]; for (size_t k = 0; k < 3; ++k) o[i * 4 + k] = to8(t.d[q * 4 + k]); o[i * 4 + 3] = full_ && !letters ? 255 : to8((t.d[i * 4 + 3] - 0.5f) * gain + 0.5f); }
        return o;
    }
    static Bytes pack_image(const Bytes &d, int w, int h, bool lossless, const char *&ext) {
        bool opaque = !lossless; for (size_t i = 3; opaque && i < d.size(); i += 4) opaque = d[i] == 255;
        Bytes o;
        if (opaque) { Bytes t((size_t)w * (size_t)h * 3); for (size_t i = 0; i < (size_t)w * (size_t)h; ++i) std::memcpy(&t[i * 3], &d[i * 4], 3); stbi_write_jpg_to_func(sink, &o, w, h, 3, t.data(), 93); ext = ".jpg"; }
        else { stbi_write_png_to_func(sink, &o, w, h, 4, d.data(), w * 4); ext = ".png"; }
        return o;
    }
    static uint64_t cost(const Job &j) { uint64_t n = 0; for (uint8_t v : j.mask) n += v; return n * (n == 65536 ? 1 : 2) + 4096; }
    bool work(Job &j) {
        bool have = true; const fs::path dir = hd_dir(); std::error_code ec;
        for (size_t i = 0; i < j.crops.size(); ++i) { std::string &f = crop_file[(size_t)j.first + i]; f.clear(); for (const char *e : {".jpg", ".png", ".webp"}) if (fs::exists(dir / (j.crops[i].name + e), ec)) { f = j.crops[i].name + e; break; } have &= !f.empty(); }
        if (have) { made += (int)j.crops.size(); return true; }                 // verder waar we gebleven waren
        const auto s = scene(j.scene); const Bytes I = page(*s, j.page); const auto P = palette(j, *s);
        Img h = full(j, I, P); special(j, I, P, h); int from = 4, sc = j.scale; float gain = 1.6f;
        if (j.flags & 1) { h = resize(h, 1536, 1536, CUBIC); from = sc = 6; gain = 1.4f; Img c(1536, 1536, 1); for (size_t i = 0; i < font.size(); ++i) c.d[i] = font[i] / 255.0f; const Img b = blur(c, 6 * 0.22f); float p5[3], p7[3]; uint8_t q[4]; rgba(P[5], q); for (int k = 0; k < 3; ++k) p5[k] = q[k] / 255.0f; rgba(P[7], q); for (int k = 0; k < 3; ++k) p7[k] = q[k] / 255.0f;
            for (int y = 0; y < 1536; ++y) for (int x = 0; x < 1536; ++x) if (fontrep[(size_t)(y / 6 * 256 + x / 6)]) { const float t = clip((*b.at(x, y) - 0.55f) / 0.4f); float *o = h.at(x, y); for (int k = 0; k < 3; ++k) o[k] = p5[k] * (1 - t) + p7[k] * t; o[3] = *c.at(x, y); } }
        for (size_t i = 0; i < j.crops.size() && !stop; ++i) { int w, hh; const Bytes o = finish(h, j, I, P, j.crops[i], from, sc, gain, w, hh); const char *e = ""; const Bytes f = pack_image(o, w, hh, j.semi != 0, e);
            if (f.empty() || !spit(dir / (j.crops[i].name + e), f)) return fail("Cannot write the textures. Is the drive full?"); crop_file[(size_t)j.first + i] = j.crops[i].name + e; ++made; }
        return true;
    }
    template <class F> void spread(size_t n, F f) {
        std::atomic<size_t> next{0}; std::vector<std::thread> t; const int k = std::max(1, threads);
        for (int i = 0; i < k; ++i) t.emplace_back([&] { for (size_t q; !stop && (q = next++) < n;) { try { f(q); } catch (const std::exception &) { fail("Not enough memory. Close other programs and try again."); } } });
        for (auto &q : t) q.join();
    }
    // ---- Lijst met de originele textures voor de texture viewer ----------------------
    bool originals() {
        struct E { int g, track; std::string label, name; int w, h; Bytes png; }; std::vector<E> all((size_t)ncrops);
        spread(jobs.size(), [&](size_t q) { const Job &j = jobs[q]; const auto s = scene(j.scene); const Bytes I = page(*s, j.page); const auto P = palette(j, *s);
            for (size_t i = 0; i < j.crops.size(); ++i) { const Crop &c = j.crops[i]; E &e = all[(size_t)j.first + i]; e.g = j.group; e.label = j.label; e.track = j.label.rfind("Track ", 0) == 0 ? std::atoi(j.label.c_str() + 6) : 0; e.name = c.name; e.w = c.x1 - c.x0; e.h = c.y1 - c.y0; Bytes d((size_t)(e.w * e.h) * 4); for (int y = 0; y < e.h; ++y) for (int x = 0; x < e.w; ++x) rgba(P[I[(size_t)((c.y0 + y) * 256 + c.x0 + x)]], &d[(size_t)(y * e.w + x) * 4]); stbi_write_png_to_func(sink, &e.png, e.w, e.h, 4, d.data(), e.w * 4); }
            done += 600; });
        if (stop) return false;
        std::sort(all.begin(), all.end(), [](const E &a, const E &b) { return std::tie(a.g, a.track, a.label, a.name) < std::tie(b.g, b.track, b.label, b.name); });
        Bytes o = {'B', 'C', 'T', '1'}; auto p32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back((uint8_t)(v >> (8 * i))); }; auto p16 = [&](int v) { o.push_back((uint8_t)v); o.push_back((uint8_t)(v >> 8)); }; auto ps = [&](const std::string &s) { o.insert(o.end(), s.begin(), s.end()); };
        p32((uint32_t)groups.size()); p32((uint32_t)all.size()); for (const auto &g : groups) { o.push_back((uint8_t)g.size()); ps(g); }
        for (const E &e : all) { o.push_back((uint8_t)e.g); o.push_back((uint8_t)e.label.size()); o.push_back((uint8_t)e.name.size()); p16(e.w); p16(e.h); p32((uint32_t)e.png.size()); ps(e.label); ps(e.name); }
        for (const E &e : all) o.insert(o.end(), e.png.begin(), e.png.end());
        return spit(path_of(studio) / "textures.bct", o) || fail("Cannot write in the studio folder.");
    }
    // ---- 3D-modellen -----------------------------------------------------------------
    bool bake(const Model &m, bool wily_head, Bytes &out) {
        const auto s = scene(m.scene); const auto b = file(files[(size_t)m.file]); const int S = m.s, W = m.w * S, H = m.h * S;
        std::vector<std::shared_ptr<Img>> cv(m.groups.size());
        for (size_t g = 0; g < m.groups.size(); ++g) { const Group &G = m.groups[g]; const Bytes I = page(*s, G.page); std::vector<uint16_t> P(256); for (int i = 0; i < (G.page & 0x80 ? 256 : 16); ++i) { const size_t a = (size_t)((G.clut >> 6 & 511) * 1024 + (G.clut & 63) * 16 + i); if (a < s->vr.size()) P[(size_t)i] = s->vr[a]; }
            Img n(256, 256, 4); bool op = true; for (size_t i = 0; i < 65536; ++i) { const uint16_t v = P[I[i]]; for (int k = 0; k < 3; ++k) { const int c = v >> (5 * k) & 31; n.d[i * 4 + (size_t)k] = (float)(c << 3 | c >> 2); } n.d[i * 4 + 3] = v ? 255.0f : 0.0f; op &= v != 0; }
            auto c = std::make_shared<Img>(256 * S, 256 * S, 4); if (op) *c = resize(n, 256 * S, 256 * S, CUBIC); else for (int y = 0; y < c->h; ++y) for (int x = 0; x < c->w; ++x) std::memcpy(c->at(x, y), n.at(x / S, y / S), 16);
            for (const Use &u : G.use) { Bytes d, e; int w, h; if (!slurp(hd_dir() / crop_file[(size_t)u.crop], d) || !decode(d, w, h, e)) return fail("A texture cannot be read back."); Img t(w, h, 4); for (size_t i = 0; i < e.size(); ++i) t.d[i] = e[i]; const int tw = (u.x1 - u.x0) * S, th = (u.y1 - u.y0) * S; if (w != tw || h != th) t = resize(t, tw, th, w > tw ? AREA : LINEAR); paste(*c, t, u.x0 * S, u.y0 * S); }
            cv[g] = c; if (stop) return false; }
        Bytes A((size_t)W * (size_t)H * 4); const int P2 = 2 * S;
        for (const Tile &t : m.tiles) { const Img &c = *cv[(size_t)t.group]; const int w = (t.x1 - t.x0) * S, h = (t.y1 - t.y0) * S; for (int y = -P2; y < h + P2; ++y) for (int x = -P2; x < w + P2; ++x) { const int X = t.x * S + x + P2, Y = t.y * S + y + P2; if (X >= W || Y >= H) continue; const float *q = c.at(t.x0 * S + std::clamp(x, 0, w - 1), t.y0 * S + std::clamp(y, 0, h - 1)); for (size_t k = 0; k < 4; ++k) A[(size_t)(Y * W + X) * 4 + k] = (uint8_t)std::clamp(q[k] + 0.5f, 0.0f, 255.0f); } }
        cv.clear();
        struct Vtx { int16_t p[3]; uint16_t t[2]; }; std::vector<Vtx> V; std::vector<uint32_t> cnt; size_t pi = 0; (void)wily_head;
        for (const Section &q : m.sec) { size_t o = q.at; uint32_t n0 = 0;
            for (int k = 3; k <= 4; ++k) { if (o + 4 > b->size()) return fail("Unexpected model data on the disc."); const uint32_t n = g32(&(*b)[o]); o += 4; if (n > 5000 || o + (size_t)n * (size_t)(8 * k + 4) > b->size() || pi + n > m.tix.size()) return fail("Unexpected model data on the disc.");
                for (uint32_t i = 0; i < n; ++i, o += (size_t)(8 * k + 4)) { const uint8_t *d = &(*b)[o]; const Tile &t = m.tiles[(size_t)m.tix[pi++]]; int mu = 255, mv = 255; for (int c = 0; c < k; ++c) { mu = std::min<int>(mu, d[c * 8 + 6]); mv = std::min<int>(mv, d[c * 8 + 7]); } Vtx e[4];
                    for (int c = 0; c < k; ++c) { for (int a = 0; a < 3; ++a) { int v = (int16_t)g16(d + c * 8 + a * 2); if (q.mode[a] == 2 && v > q.cut[a]) v -= 65536; else if (q.mode[a] == 1 && v <= q.cut[a]) v += 65536; e[c].p[a] = (int16_t)(v - m.mid[a]); }
                        const int u = d[c * 8 + 6], v = d[c * 8 + 7]; e[c].t[0] = (uint16_t)std::clamp((long)std::lround((u + t.x + 2 - t.x0 + (u == mu ? 0.08f : -0.08f)) / (float)m.w * 65535), 0l, 65535l); e[c].t[1] = (uint16_t)std::clamp((long)std::lround((v + t.y + 2 - t.y0 + (v == mv ? 0.08f : -0.08f)) / (float)m.h * 65535), 0l, 65535l); }
                    for (int c : {0, 1, 2}) V.push_back(e[c]); n0 += 3; if (k == 4) { for (int c : {1, 3, 2}) V.push_back(e[c]); n0 += 3; } } }
            cnt.push_back(n0); }
        const char *ext; const Bytes im = pack_image(A, W, H, false, ext);
        auto p32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back((uint8_t)(v >> (8 * i))); };
        std::string nm = m.name.substr(0, 15); nm.resize(16); out.insert(out.end(), nm.begin(), nm.end()); p32((uint32_t)W); p32((uint32_t)H); p32((uint32_t)im.size()); p32((uint32_t)V.size()); p32((uint32_t)cnt.size()); p32(0); for (uint32_t c : cnt) p32(c);
        out.insert(out.end(), (const uint8_t *)V.data(), (const uint8_t *)V.data() + V.size() * 10); out.insert(out.end(), im.begin(), im.end());
        return true;
    }
    static constexpr uint64_t kModelCost = 60000;
    bool studio_models() {
        spread(models.size(), [&](size_t i) { const ModelFile &f = models[i]; Bytes o = {'B', 'C', 'S', '1'}; auto p32 = [&](uint32_t v) { for (int k = 0; k < 4; ++k) o.push_back((uint8_t)(v >> (8 * k))); }; p32((uint32_t)f.parts.size());
            for (const Model &m : f.parts) { Bytes p; if (!bake(m, f.wily, p)) return; p32((uint32_t)p.size()); o.insert(o.end(), p.begin(), p.end()); while (o.size() & 3) o.push_back(0); }
            if (!spit(path_of(studio) / f.name, o)) fail("Cannot write in the studio folder."); done += kModelCost; });
        return !stop;
    }
    // ---- Geluiden --------------------------------------------------------------------
    bool sounds() {
        struct Layer { int smp; uint32_t rate; int l, r, a1, a2; }; struct Snd { int cat; std::string label; std::vector<Layer> v; };
        std::vector<Snd> all; std::vector<Bytes> smp; std::map<Bytes, int> known; std::set<std::pair<bool, std::vector<std::pair<int, int>>>> seen;
        auto add = [&](int cat, const std::string &label, const std::string &fn) { const auto B = file(fn); const auto c = chunks(*B);
            for (size_t i = 0; i + 1 < c.size(); ++i) { const uint8_t *d = B->data() + c[i].at; const size_t dn = c[i].n; if (dn < 2080 || std::memcmp(d, "pBAV", 4)) continue;
                const int ps = g16(d + 18), vs = g16(d + 22); const size_t so = 2080 + 512 * (size_t)ps; if (so + 512 > dn || vs > 255) continue; const uint8_t *body = B->data() + c[i + 1].at; const size_t bn = c[i + 1].n;
                std::vector<size_t> off{0}; for (int k = 1; k <= vs; ++k) off.push_back(off.back() + (size_t)g16(d + so + (size_t)k * 2) * 8);
                std::map<std::pair<int, int>, std::vector<Layer>> G; size_t k = 0;
                for (int p = 0; p < 128; ++p) { const int nt = d[32 + 16 * p]; if (!nt) continue;
                    for (int t = 0; t < std::min(nt, 16); ++t) { const size_t o = 2080 + 512 * k + 32 * (size_t)t; if (o + 32 > dn) break; const uint8_t *q = d + o; const int vol = q[2], pan = q[3], cen = q[4], sh = q[5], mn = q[6], mx = q[7], vag = (int16_t)g16(q + 22); if (vag < 1 || vag > vs) continue; const size_t a = off[(size_t)vag - 1], z = std::min(off[(size_t)vag], bn); if (a >= z || off[(size_t)vag] - a <= 64 || z - a < 64) continue;
                        bool any = false; for (size_t y = a + 16; y < z && !any; ++y) any = body[y] != 0; if (!any) continue;
                        Bytes w(body + a, body + z); auto it = known.find(w); if (it == known.end()) { it = known.emplace(w, (int)smp.size()).first; smp.push_back(w); }
                        const int note = mn == mx ? mn : mn <= 60 && 60 <= mx ? 60 : mn; const double rate = 44100.0 * std::pow(2.0, (note - cen + sh / 128.0) / 12.0); double L = vol * (std::min(127 - pan, 64) / 64.0), R = vol * (std::min(pan, 64) / 64.0); if (!vol) L = R = 100;
                        G[{p, cat == 4 ? t : mn}].push_back({it->second, (uint32_t)std::min(rate, 170000.0), (int)std::min(L, 127.0), (int)std::min(R, 127.0), g16(q + 16), g16(q + 18)}); }
                    ++k; }
                for (auto &[key, v] : G) { std::vector<std::pair<int, int>> sig; for (const Layer &l : v) sig.push_back({l.smp, (int)(l.rate / 50)}); std::sort(sig.begin(), sig.end()); if (!seen.insert({cat == 2, sig}).second) continue; if (v.size() > 8) v.resize(8); all.push_back({cat, label, v}); } } };
        auto each = [&](const std::string &pre, const std::function<bool(const std::string &)> &f, int cat, const std::string &label) { for (const auto &it : cd.items) if (it.first.rfind(pre, 0) == 0 && f(it.first)) add(cat, label, it.first); };
        auto yes = [](const std::string &) { return true; };
        add(0, "Effect", "SOUND/OTHER/COMMON.MAG"); add(0, "Jingle", "SOUND/OTHER/CONGRAT.MAG"); each("SOUND/LIVE", yes, 1, "Line"); add(1, "Line", "SOUND/OTHER/BLACK.MAG");
        static const char *const who[][2] = {{"ROCK", "Mega Man"}, {"ROLL", "Roll"}, {"BLUES", "Proto Man"}, {"FORTE", "Bass"}, {"GUTS", "Guts Man"}, {"QUICK", "Quick Man"}, {"ICE", "Ice Man"}, {"SHADOW", "Shadow Man"}, {"NAPARM", "Napalm Man"}, {"SPRING", "Spring Man"}, {"WILY", "Dr. Wily"}, {"DUO", "Duo"}};
        for (const auto &w : who) each("SOUND/VOICE", [&](const std::string &n) { return n.substr(n.rfind('/') + 1).rfind(w[0], 0) == 0; }, 2, w[1]);
        each("SOUND/DEMO", yes, 3, "Scene"); add(3, "Scene", "SOUND/OTHER/DEMO.MAG"); for (int i = 0; i < 3; ++i) add(4, "Instrument", "SOUND/OTHER/PRE_SND" + std::to_string(i) + ".MAG");
        if (stop) return false;
        Bytes o = {'B', 'C', 'N', '1'}; auto p = [&](uint32_t v, int n) { for (int i = 0; i < n; ++i) o.push_back((uint8_t)(v >> (8 * i))); }; auto ps = [&](const std::string &s) { o.insert(o.end(), s.begin(), s.end()); };
        const std::string cats[] = {"Race and menu", "Commentator", "Voices", "Story scenes", "Instruments"}; p(5, 4); p((uint32_t)all.size(), 4); p((uint32_t)smp.size(), 4); for (const auto &c : cats) { p((uint32_t)c.size(), 1); ps(c); }
        std::map<std::string, int> num; for (const Snd &s : all) { const std::string n = s.label + " " + std::to_string(++num[std::to_string(s.cat) + s.label]); p((uint32_t)s.cat, 1); p((uint32_t)s.v.size(), 1); p((uint32_t)n.size(), 1); ps(n); for (const Layer &l : s.v) { p((uint32_t)l.smp, 2); p(l.rate, 4); p((uint32_t)l.l, 1); p((uint32_t)l.r, 1); p((uint32_t)l.a1, 2); p((uint32_t)l.a2, 2); } }
        for (const Bytes &b : smp) p((uint32_t)b.size(), 4); for (const Bytes &b : smp) o.insert(o.end(), b.begin(), b.end());
        return spit(path_of(studio) / "sounds.bcn", o) || fail("Cannot write in the studio folder.");
    }
    // Alles na elkaar. Opnieuw starten gaat verder met wat er al is.
    bool open_disc() {
        if (!slurp(path_of(recipe), rec)) return fail("studio/setup.bcr is missing. Download the game again.");
        if (!parse()) return false;
        wrong_disc = true;
        std::string why; if (!cd.open(disc, why)) return fail(why);
        for (const char *n : {"ROCKBC.EXE", "CHAR/INIT.MAG"}) if (!cd.items.count(n)) return fail("This is a different game or region. You need the European disc, SLES-00766.");
        const auto a = file("ROCKBC.EXE"), b = file("CHAR/INIT.MAG"); uint32_t h = 2166136261u; for (const auto &q : {a, b}) for (uint8_t v : *q) h = (h ^ v) * 16777619u;
        if (h != check) return fail("This is a different version of the disc. You need the European disc, SLES-00766.");
        table.resize(5304); for (size_t i = 0; i < table.size(); ++i) table[i] = g16(&(*a)[602824 + i * 2]);
        wrong_disc = stop;
        return !stop;
    }
    bool run() {
        stage = 0; if (!open_disc()) return false;
        Bytes w; if (!slurp(path_of(net), w) || !nn.load(w)) return fail("studio/upscale.net is missing. Download the game again.");
        nn.fast = avx2; if (threads <= 0) threads = std::max(1, (int)std::thread::hardware_concurrency() - 1);
        std::error_code ec;
        if (const int old = built(studio); old && old != kBuild) fs::remove_all(hd_dir(), ec);   // andere versie: niets hergebruiken
        fs::remove(path_of(studio) / "setup.ok", ec);                        // pas weer geldig als alles af is
        fs::create_directories(hd_dir(), ec); fs::create_directories(path_of(studio), ec);
        crop_file.assign((size_t)ncrops, {}); count = ncrops; uint64_t t = jobs.size() * 600 + models.size() * kModelCost; for (const Job &j : jobs) t += cost(j); total = t; done = 0; find_tile();
        stage = 1; if (!sounds() || stop) return false;
        if (!originals()) return false;
        stage = 2; std::vector<size_t> ord(jobs.size()); for (size_t i = 0; i < ord.size(); ++i) ord[i] = i;
        std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return jobs[a].scene < jobs[b].scene; });
        spread(ord.size(), [&](size_t i) { if (work(jobs[ord[i]])) done += cost(jobs[ord[i]]); }); if (stop) return false;
        stage = 3; if (!studio_models()) return false;
        const std::string y = "# HD textures for Battle & Chase\nMaxVRAMWriteCoalesceHeight: 1\nReplacementScaleLinearFilter: true\n";
        if (!spit(path_of(pack) / "config.yaml", Bytes(y.begin(), y.end()))) return fail("Cannot write the texture settings.");
        const std::string ok = std::to_string(kBuild) + "\n"; if (!spit(path_of(studio) / "setup.ok", Bytes(ok.begin(), ok.end()))) return fail("Cannot write in the studio folder.");
        stage = 4; return true;
    }
};
}  // namespace maker
