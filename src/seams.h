// KIEREN: dunne kiertjes in de baan dichtmaken. Ingevoegd in debug_menu.cpp.
//
// Het spel legt grote en kleine vlakken tegen elkaar. Waar een hoek van het ene
// vlak halverwege de rand van het andere ligt, sluiten ze na afronding niet
// precies aan: je ziet een wit streepje lucht. Dat zit in het originele spel.
//
// Oplossing: onder zulke naden (alleen waar aan beide kanten echt iets getekend
// is) leggen we een strookje van 2 beeldpunten met de kleuren van het vlak zelf.
// Het komt net na de lucht in de tekenlijst, dus al het andere gaat eroverheen
// en je ziet het alleen in een kier.
#pragma once
extern "C" uint32_t psx_mod_gpu_seam_arena(uint32_t size);
namespace seams {

int on = 1;
uint32_t mem = 0;
unsigned made = 0, skipped = 0;
constexpr int kMax = 6000, kPolys = 9000, kLeft = 128, kW = 640, kH = 256;
constexpr uint32_t kSlot = (uint32_t)kMax * 40u;

struct Poly { int n, x[4], y[4], cx, cy; uint32_t uv[4], col, clut, page; bool tex, raw; };   // cx, cy: middelpunt x n
struct Corner { int x, y, poly, next; };
Poly pl[kPolys];
Corner co[kPolys * 4];
int np = 0, nc = 0, grid[128 * 64];
uint8_t cover[kH][kW];
uint32_t out[kMax * 10];
int no = 0;
uint32_t first_gap = 0;                                    // laatste knoop voor het eerste vlak

int cell(int x, int y) { return ((y >> 3) & 63) * 128 + ((x >> 3) & 127); }

bool covered(int x, int y) { x += kLeft; return x >= 0 && x < kW && y >= 0 && y < kH && cover[y][x]; }

void fill_tri(const Poly &p, int a, int b, int c, int oy) {
    const int X[3] = {p.x[a], p.x[b], p.x[c]}, Y[3] = {p.y[a] - oy, p.y[b] - oy, p.y[c] - oy};
    const int y0 = std::max(0, std::min({Y[0], Y[1], Y[2]})), y1 = std::min(kH, std::max({Y[0], Y[1], Y[2]}));
    for (int y = y0; y < y1; ++y) {
        const float fy = (float)y + 0.5f;
        float lo = 1e9f, hi = -1e9f;
        for (int k = 0; k < 3; ++k) {
            const int j = (k + 1) % 3;
            const float ya = (float)Y[k], yb = (float)Y[j];
            if ((ya <= fy) == (yb <= fy)) continue;
            const float x = (float)X[k] + (fy - ya) * (float)(X[j] - X[k]) / (yb - ya);
            lo = std::min(lo, x); hi = std::max(hi, x);
        }
        const int l = std::max(0, (int)std::ceil(lo - 0.5f) + kLeft), r = std::min(kW, (int)std::ceil(hi - 0.5f) + kLeft);
        if (r > l) std::memset(&cover[y][l], 1, (size_t)(r - l));
    }
}

uint32_t mix_uv(uint32_t a, uint32_t b, int t, int n) {
    const int u = (int)(a & 255) + ((int)(b & 255) - (int)(a & 255)) * t / n;
    const int v = (int)(a >> 8 & 255) + ((int)(b >> 8 & 255) - (int)(a >> 8 & 255)) * t / n;
    return (uint32_t)v << 8 | (uint32_t)u;
}

// Eén strookje langs a-b, van stap t0 tot t1 (van de n), oy = verschuiving.
void strip(const Poly &p, int a, int b, int t0, int t1, int n, bool flat) {
    if (no >= kMax) { ++skipped; return; }
    auto at = [&](int t, int d) {
        const int x = p.x[a] + (p.x[b] - p.x[a]) * t / n + (flat ? 0 : d), y = p.y[a] + (p.y[b] - p.y[a]) * t / n + (flat ? d : 0);
        return (uint32_t)(uint16_t)y << 16 | (uint32_t)(uint16_t)x;
    };
    uint32_t *w = &out[no * 10];
    if (p.tex) {
        const uint32_t ua = mix_uv(p.uv[a], p.uv[b], t0, n), ub = mix_uv(p.uv[a], p.uv[b], t1, n);
        w[0] = 9u << 24;
        w[1] = (p.raw ? 0x2Du : 0x2Cu) << 24 | p.col;
        w[2] = at(t0, -1); w[3] = p.clut << 16 | ua;
        w[4] = at(t1, -1); w[5] = p.page << 16 | ub;
        w[6] = at(t0, 1);  w[7] = ua;
        w[8] = at(t1, 1);  w[9] = ub;
    } else {
        w[0] = 5u << 24;
        w[1] = 0x28u << 24 | p.col;
        w[2] = at(t0, -1); w[3] = at(t1, -1); w[4] = at(t0, 1); w[5] = at(t1, 1);
    }
    ++no;
}

// Zoek de naden van een beeld (hoofdcamera of spiegel).
void find(int oy) {
    std::memset(cover, 0, sizeof cover);
    std::fill(std::begin(grid), std::end(grid), -1);
    nc = 0;
    for (int i = 0; i < np; ++i) {
        const Poly &p = pl[i];
        fill_tri(p, 0, 1, 2, oy);
        if (p.n == 4) fill_tri(p, 1, 2, 3, oy);
        for (int k = 0; k < p.n; ++k) {
            const int c = cell(p.x[k], p.y[k]);
            co[nc] = {p.x[k], p.y[k], i, grid[c]};
            grid[c] = nc++;
        }
    }
    static const int ring3[] = {0, 1, 2}, ring4[] = {0, 1, 3, 2};
    for (int i = 0; i < np; ++i) {
        const Poly &p = pl[i];
        const int *ring = p.n == 4 ? ring4 : ring3;
        for (int k = 0; k < p.n; ++k) {
            const int a = ring[k], b = ring[(k + 1) % p.n];
            const int ax = p.x[a], ay = p.y[a], dx = p.x[b] - ax, dy = p.y[b] - ay, n = std::max(std::abs(dx), std::abs(dy));
            if (n < 2 || n > 400) continue;
            const int x0 = std::min(ax, p.x[b]), x1 = std::max(ax, p.x[b]), y0 = std::min(ay, p.y[b]), y1 = std::max(ay, p.y[b]);
            if (x1 < -kLeft || x0 > kW - kLeft || y1 < oy || y0 > oy + kH) continue;
            const int64_t l2 = (int64_t)dx * dx + (int64_t)dy * dy;
            const int64_t side = (int64_t)(p.cx - ax * p.n) * dy - (int64_t)(p.cy - ay * p.n) * dx;
            bool hit = false;
            for (int gy = (y0 - 2) >> 3; gy <= (y1 + 2) >> 3 && !hit; ++gy)
                for (int gx = (x0 - 2) >> 3; gx <= (x1 + 2) >> 3 && !hit; ++gx)
                    for (int c = grid[(gy & 63) * 128 + (gx & 127)]; c >= 0; c = co[c].next) {
                        const int qx = co[c].x - ax, qy = co[c].y - ay;
                        if (co[c].poly == i) continue;
                        const int64_t t = (int64_t)qx * dx + (int64_t)qy * dy;
                        if (t <= 0 || t >= l2) continue;
                        const int64_t d = (int64_t)qx * dy - (int64_t)qy * dx;
                        if (d * d * 2 > l2 * 5) continue;                       // verder dan ~1,6 beeldpunt
                        const Poly &o = pl[co[c].poly];
                        const int64_t s2 = (int64_t)(o.cx - ax * o.n) * dy - (int64_t)(o.cy - ay * o.n) * dx;
                        if ((side < 0) == (s2 < 0)) continue;                   // ligt aan dezelfde kant
                        hit = true;
                        break;
                    }
            if (!hit) continue;
            const bool flat = std::abs(dx) >= std::abs(dy);
            int from = -1;
            for (int t = 0; t <= n; ++t) {
                bool ok = false;
                if (t < n) {
                    const int x = ax + dx * t / n, y = ay + dy * t / n - oy;
                    ok = flat ? covered(x, y - 3) && covered(x, y + 2) : covered(x - 3, y) && covered(x + 2, y);
                }
                if (ok && from < 0) from = t;
                if (!ok && from >= 0) { strip(p, a, b, from, t, n, flat); from = -1; }
            }
        }
    }
}

bool mine(uint32_t a) { return mem && a >= (mem & 0xFFFFFFu) && a < (mem & 0xFFFFFFu) + kSlot * 2u; }

// Hang de strookjes tussen de lucht (prev) en het eerste vlak van dit beeld.
void link(uint32_t prev, int first, uint32_t slot) {
    if (no <= first) return;
    const uint32_t tag = rw(prev), base = (mem & 0xFFFFFFu) + slot;
    for (int i = first; i < no; ++i)
        out[i * 10] |= i + 1 < no ? base + (uint32_t)(i + 1) * 40u : tag & 0xFFFFFFu;
    if (psx_mod_write_gpu_draw_memory(mem + slot + (uint32_t)first * 40u, &out[first * 10], (uint32_t)(no - first) * 40u))
        ww(prev, (tag & 0xFF000000u) | (base + (uint32_t)first * 40u));
}

void frame() {
    made = 0;
    if (!on || !mem || !in_race()) return;
    const uint32_t buf = rh(0x80131B34u) & 1u, slot = buf * kSlot;
    psx_mod_set_host_gpu_draw_range(0, mem, kSlot * 2u);        // kost het spel geen rekentijd
    uint32_t a = (0x80103B4Cu + buf * 0x2C3B0u + 28u) & 0xFFFFFFu, last = 0, prev = 0;
    np = no = 0;
    int oy = 0, ox = 0, top = 0;
    auto flush = [&] {
        if (np && prev) { const int first = no; find(top - oy); link(0x80000000u | prev, first, slot); }
        np = 0; prev = 0;
    };
    for (int n = 0; n < 60000 && a != 0xFFFFFFu && !(a & 3u); ++n) {
        if (mine(a)) return;                                    // deze lijst is al gedaan
        const uint32_t p = 0x80000000u | a, tag = rw(p), words = tag >> 24;
        const uint32_t here = a;
        a = tag & 0xFFFFFFu;
        if (words) {
            const uint32_t w0 = rw(p + 4), op = w0 >> 24;
            if (op >= 0xE1u) {
                for (uint32_t i = 0; i < words; ++i) {
                    const uint32_t w = rw(p + 4 + i * 4), c = w >> 24;
                    if (c == 0xE3u) { flush(); top = (int)(w >> 10 & 1023u); }
                    else if (c == 0xE5u) {
                        flush();
                        ox = (int)(w & 0x7FFu); oy = (int)(w >> 11 & 0x7FFu);
                        if (ox > 1023) ox -= 2048;
                        if (oy > 1023) oy -= 2048;
                    } else if (c < 0xE1u || c > 0xE6u) break;
                }
            } else if ((op & 0xE0u) == 0x20u && !(op & 2u) && np < kPolys) {
                Poly q{};
                q.n = (op & 8u) ? 4 : 3;
                q.tex = (op & 4u) != 0; q.raw = (op & 1u) != 0;
                const uint32_t step = 1u + (q.tex ? 1u : 0u) + ((op & 0x10u) ? 1u : 0u);
                if (words >= (uint32_t)q.n * step + ((op & 0x10u) ? 0u : 1u)) {
                    q.col = w0 & 0xFFFFFFu;
                    int lx = 9999, hx = -9999, ly = 9999, hy = -9999;
                    for (int v = 0; v < q.n; ++v) {
                        const uint32_t at = p + 8 + (uint32_t)v * step * 4u, xy = rw(at);
                        q.x[v] = (int16_t)(xy & 0xFFFFu); q.y[v] = (int16_t)(xy >> 16);
                        q.cx += q.x[v]; q.cy += q.y[v];
                        lx = std::min(lx, q.x[v]); hx = std::max(hx, q.x[v]); ly = std::min(ly, q.y[v]); hy = std::max(hy, q.y[v]);
                        if (q.tex) {
                            const uint32_t t = rw(at + 4);
                            q.uv[v] = t & 0xFFFFu;
                            if (v == 0) q.clut = t >> 16;
                            if (v == 1) q.page = t >> 16;
                        }
                    }
                    if (hx - lx < 1024 && hy - ly < 512) {      // groter tekent de PlayStation niet
                        if (!np) prev = last;
                        pl[np++] = q;
                    }
                }
            }
        }
        last = here;
    }
    flush();
    made = (unsigned)no;
}

}  // namespace seams
