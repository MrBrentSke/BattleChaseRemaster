/* hd_material.inc -- see hd_material_build in gl_pbr.h. C++, no GL. */
#include "gl_pbr.h"
#include "texture_image_decode.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace hd_material {
/* Reads <stem><suffix>.<png|webp|jpg|jpeg>, resampled to w x h. */
static bool load_map(const std::string &stem, const char *suffix, uint32_t w, uint32_t h, std::vector<uint8_t> &out) {
    static const char *const ext[] = {".png", ".webp", ".jpg", ".jpeg"};
    for (const char *e : ext) {
        std::FILE *f = std::fopen((stem + suffix + e).c_str(), "rb");
        if (!f) continue;
        std::vector<uint8_t> d;
        std::fseek(f, 0, SEEK_END); const long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
        if (n > 0 && n <= (long)TEXTURE_IMAGE_MAX_ENCODED_BYTES) { d.resize((size_t)n); if (std::fread(d.data(), 1, d.size(), f) != d.size()) d.clear(); }
        std::fclose(f);
        DecodedTextureImage im; std::string err;
        if (d.empty() || !texture_image_decode(d.data(), d.size(), TEXTURE_IMAGE_DEFAULT_DECODED_BUDGET, im, err) || !im.width || !im.height) {
            std::fprintf(stdout, "psxrecomp: material map '%s%s%s' unreadable: %s\n", stem.c_str(), suffix, e, err.c_str());
            continue;
        }
        out.resize((size_t)w * h * 4);
        for (uint32_t y = 0; y < h; ++y) {
            const uint32_t y0 = (uint32_t)((uint64_t)y * im.height / h), y1 = std::max(y0 + 1, (uint32_t)((uint64_t)(y + 1) * im.height / h));
            for (uint32_t x = 0; x < w; ++x) {
                const uint32_t x0 = (uint32_t)((uint64_t)x * im.width / w), x1 = std::max(x0 + 1, (uint32_t)((uint64_t)(x + 1) * im.width / w));
                uint32_t s[4] = {}, c = 0;
                for (uint32_t v = y0; v < y1; ++v) for (uint32_t u = x0; u < x1; ++u, ++c)
                    for (int k = 0; k < 4; ++k) s[k] += im.rgba[((size_t)v * im.width + u) * 4 + k];
                for (int k = 0; k < 4; ++k) out[((size_t)y * w + x) * 4 + k] = (uint8_t)(s[k] / c);
            }
        }
        return true;
    }
    return false;
}
/* Box blur, edges clamped, running sums. */
static void blur(const std::vector<float> &a, std::vector<float> &o, int w, int h, int r) {
    std::vector<float> t(a.size()); o.resize(a.size());
    const float k = 1.0f / (float)(2 * r + 1);
    for (int y = 0; y < h; ++y) {
        const float *s = &a[(size_t)y * w]; float sum = 0;
        for (int i = -r; i <= r; ++i) sum += s[std::clamp(i, 0, w - 1)];
        for (int x = 0; x < w; ++x) { t[(size_t)y * w + x] = sum * k; sum += s[std::min(x + r + 1, w - 1)] - s[std::max(x - r, 0)]; }
    }
    for (int x = 0; x < w; ++x) {
        float sum = 0;
        for (int i = -r; i <= r; ++i) sum += t[(size_t)std::clamp(i, 0, h - 1) * w + x];
        for (int y = 0; y < h; ++y) { o[(size_t)y * w + x] = sum * k; sum += t[(size_t)std::min(y + r + 1, h - 1) * w + x] - t[(size_t)std::max(y - r, 0) * w + x]; }
    }
}
static uint8_t u8(float v) { return (uint8_t)std::clamp(v * 255.0f + 0.5f, 0.0f, 255.0f); }
static float ramp(float a, float b, float v) { const float t = std::clamp((v - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
}  // namespace hd_material

extern "C" int hd_material_build(const char *path, const uint8_t *rgba, uint32_t W, uint32_t H, uint32_t stride,
                                 int kart, uint8_t *nrm, uint8_t *emi) {
    using namespace hd_material;
    const int w = (int)std::max(1u, W / 2), h = (int)std::max(1u, H / 2);
    const size_t n = (size_t)w * h;
    try {
        std::vector<float> lum(n), val(n), sat(n), lo, hi, v2, v3;
        std::vector<uint8_t> rgb(n * 3);
        /* Half size, see-through texels left out so their black never counts. */
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            float c[3] = {}, k = 0;
            for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
                const uint8_t *s = rgba + (size_t)std::min<uint32_t>(y * 2 + j, H - 1) * stride + (size_t)std::min<uint32_t>(x * 2 + i, W - 1) * 4;
                if (!s[3]) continue;
                for (int q = 0; q < 3; ++q) c[q] += s[q];
                k += 1;
            }
            const size_t o = (size_t)y * w + x;
            for (int q = 0; q < 3; ++q) { c[q] = k > 0 ? c[q] / (k * 255.0f) : 0.5f; rgb[o * 3 + q] = u8(c[q]); }
            const float mx = std::max({c[0], c[1], c[2]}), mn = std::min({c[0], c[1], c[2]});
            lum[o] = 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; val[o] = mx; sat[o] = mx > 0 ? (mx - mn) / mx : 0;
        }
        const int r1 = std::max(1, std::min(w, h) / 64), r2 = std::max(2, std::min(w, h) / 12);
        blur(lum, lo, w, h, r1); blur(lum, hi, w, h, r2); blur(val, v2, w, h, r2); blur(val, v3, w, h, std::max(3, std::min(w, h) / 5));
        /* How much of the picture would glow: a lamp is small, a wall is not. A
         * larger patch counts only when it is bright to the eye: yellow or green
         * glass does, a highlight on red or blue paint does not. */
        auto lamp = [&](size_t o) { return ramp(0.82f, 0.94f, val[o]) * ramp(0.42f, 0.66f, sat[o]) 
                   * std::max(ramp(0.10f, 0.26f, val[o] - v2[o]), ramp(0.10f, 0.26f, val[o] - v3[o]) * ramp(0.52f, 0.68f, lum[o])); };
        float lit = 0;
        for (size_t o = 0; o < n; ++o) lit += lamp(o);
        const float glow = 1.0f - ramp(0.06f, 0.16f, lit / (float)n);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const size_t o = (size_t)y * w + x;
            auto at = [&](const std::vector<float> &a, int i, int j) { return a[(size_t)std::clamp(y + j, 0, h - 1) * w + std::clamp(x + i, 0, w - 1)]; };
            /* Light parts stand out: fine grain plus the broader shapes. */
            float dx = (at(lum, 1, 0) - at(lum, -1, 0)) * 0.9f + (at(lo, r1, 0) - at(lo, -r1, 0)) * 1.1f;
            float dy = (at(lum, 0, 1) - at(lum, 0, -1)) * 0.9f + (at(lo, 0, r1) - at(lo, 0, -r1)) * 1.1f;
            const float len = std::sqrt(dx * dx + dy * dy), cap = len > 0.7f ? 0.7f / len : 1.0f;
            nrm[o * 4]     = u8(0.5f - dx * cap * 0.5f);
            nrm[o * 4 + 1] = u8(0.5f - dy * cap * 0.5f);
            const float grain = std::clamp(std::fabs(lum[o] - hi[o]) * 2.5f, 0.0f, 1.0f);
            const float grey = 1.0f - ramp(0.08f, 0.30f, sat[o]);
            /* A kart is paint and bare metal, a circuit is ground and stone. */
            const float metal = kart ? grey * ramp(0.34f, 0.5f, lum[o]) * (1.0f - ramp(0.78f, 0.9f, lum[o])) * 0.7f : 0.0f;
            const float rough = kart ? 0.46f - 0.16f * sat[o] - 0.08f * metal + 0.22f * grain + 0.3f * (1.0f - ramp(0.04f, 0.22f, val[o]))
                                     : 0.80f - 0.12f * ramp(0.55f, 0.95f, lum[o]) + 0.12f * grain;
            nrm[o * 4 + 2] = u8(rough); nrm[o * 4 + 3] = u8(metal);
            const float e = lamp(o) * glow;
            for (int q = 0; q < 3; ++q) emi[o * 4 + q] = u8(std::pow(rgb[o * 3 + q] / 255.0f, 2.2f) * e);
            emi[o * 4 + 3] = u8(1.0f - std::clamp((hi[o] - lum[o]) * 0.9f, 0.0f, 0.45f));
        }
        if (!path || !path[0]) return 0;
        std::string stem = path;
        const size_t dot = stem.find_last_of('.'), cut = stem.find_last_of("/\\");
        if (dot != std::string::npos && (cut == std::string::npos || dot > cut)) stem.resize(dot);
        std::vector<uint8_t> m; int files = 0;
        if (load_map(stem, "_normal", w, h, m)) {      /* OpenGL convention: green points up */
            ++files;
            for (size_t o = 0; o < n; ++o) { nrm[o * 4] = m[o * 4]; nrm[o * 4 + 1] = (uint8_t)(255 - m[o * 4 + 1]); }
        }
        if (load_map(stem, "_roughness", w, h, m)) { ++files; for (size_t o = 0; o < n; ++o) nrm[o * 4 + 2] = m[o * 4]; }
        if (load_map(stem, "_metallic", w, h, m))  { ++files; for (size_t o = 0; o < n; ++o) nrm[o * 4 + 3] = m[o * 4]; }
        if (load_map(stem, "_emissive", w, h, m)) {
            ++files;
            for (size_t o = 0; o < n; ++o) for (int q = 0; q < 3; ++q)
                emi[o * 4 + q] = u8(std::pow(m[o * 4 + q] / 255.0f, 2.2f) * (m[o * 4 + 3] / 255.0f));
        }
        return files;
    } catch (...) {
        for (size_t o = 0; o < n; ++o) { const uint8_t a[4] = {128, 128, 166, 0}, b[4] = {0, 0, 0, 255}; std::memcpy(nrm + o * 4, a, 4); std::memcpy(emi + o * 4, b, 4); }
        return 0;
    }
}
