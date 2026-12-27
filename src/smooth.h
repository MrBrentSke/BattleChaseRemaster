// VLOEIEND: 50 echte beelden, zonder dat de race sneller gaat. Ingevoegd in debug_menu.cpp.
//
// Het spel zelf blijft op zijn eigen tempo een beeld maken. Van elk beeld lezen we de complete
// tekenlijst uit, met van elke hoek de diepte. Daarna weten we van elke camera en elk voorwerp
// waar het in dit beeld staat en waar in het volgende, en dus ook waar het onderweg is. De
// tussenbeelden zijn dezelfde vlakken, opnieuw geprojecteerd op 1/3 en 2/3 van de weg.
//
// Het spel hoeft daarvoor niets extra te rekenen en in zijn geheugen verandert er niets.
// (v0.3.0-proef liet het spel per tussenbeeld de hele race opnieuw doen: 15 ms per keer.)
//
// Tempo: het spel vraagt 3 schermbeurten per beeld (VSync(3)). De wachtlus gaf het hier na 2 op,
// dus alles liep anderhalve keer te snel. Nu kiezen we het zelf.
#pragma once
extern "C" void psx_dynres_summary(int *enabled, int *level, int *floor_s, int *ceiling);
extern "C" uint64_t g_psx_mod_pace_next, g_psx_mod_pace_period, g_psx_mod_pace_slept;   // frame_pacing.c: wanneer het volgende beeld hoort te komen
extern "C" float psx_gpu_far_scale(uint32_t address);
extern "C" const uint8_t *psx_mod_gpu_dma_read_view(uint32_t address, uint32_t bytes);
#ifndef GTE_CTRL
#define GTE_CTRL(cpu, i) ((cpu)->gte_ctrl[i])
#endif
namespace smooth {

constexpr uint32_t kLoopHead = 0x800149E8u, kTasks = 0x80014010u;
constexpr uint32_t kVSync = 0x80090800u, kVWait = 0x80090948u, kPaceRa = 0x80014A10u;
constexpr uint32_t kRaces[] = {0x8002A9D8u, 0x8002ACCCu, 0x8002B034u};
constexpr uint32_t kTextFade = 0x8001ED8Cu, kTextDraw = 0x8001EFB8u, kTextClear = 0x8001F174u;
constexpr uint32_t kCounter = 0x1F800000u;
constexpr uint32_t kView = 0x80049D58u, kViewMat = 0x1F800050u, kCams = 0x80131A54u, kPuffDraw = 0x8004B0C4u;
constexpr double kWork = 5.0, kSlack = 10.0;              // ms: een tussenbeeld maken, en zoveel mag het te laat zijn
constexpr uint32_t kLists = 0x80103B4Cu, kBufSize = 0x2C3B0u, kWorld = 28u, kHud = 60u;

int  on = 1, speed = 1;                                   // speed: 0 = zoals v0.1 en v0.2 (1,5 keer te snel), 1 = echte PlayStation
const char *const kSpeeds[] = {"Fast (as before)", "Original PlayStation"};
uint32_t race_fn = 0;                                     // de race-functie die in het laatste gewone rondje liep
int  step = 0, steps = 1;                                 // rondje binnen het beeld; 0 = gewoon rondje
bool fresh = false;                                       // het spel heeft net een nieuw beeld gebouwd
unsigned images = 0, made = 0, dropped = 0;              // dropped: tussenbeelden die te laat zouden komen
float cost_shot = 0, cost_make = 0, cost_game = 0, cost_lists = 0, cycle_ms = 0;   // gemeten, voor het logboek

uint32_t mem = 0;                                         // 2 x kSlot tekengeheugen
constexpr uint32_t kNear = 0x70000u, kFar = 0x40000u, kSlot = kNear + kFar;

// ---------------------------------------------------------------- rekenen
struct Aff { double m[3][3], t[3]; };                     // x' = m x + t
Aff ident() { return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {0, 0, 0}}; }
Aff mul(const Aff &a, const Aff &b) {                     // eerst b, dan a
    Aff r{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
        r.t[i] = a.m[i][0] * b.t[0] + a.m[i][1] * b.t[1] + a.m[i][2] * b.t[2] + a.t[i];
    }
    return r;
}
bool inverse(const Aff &a, Aff &r) {
    const auto &m = a.m;
    const double c[3][3] = {{m[1][1] * m[2][2] - m[1][2] * m[2][1], m[0][2] * m[2][1] - m[0][1] * m[2][2], m[0][1] * m[1][2] - m[0][2] * m[1][1]},
                            {m[1][2] * m[2][0] - m[1][0] * m[2][2], m[0][0] * m[2][2] - m[0][2] * m[2][0], m[0][2] * m[1][0] - m[0][0] * m[1][2]},
                            {m[1][0] * m[2][1] - m[1][1] * m[2][0], m[0][1] * m[2][0] - m[0][0] * m[2][1], m[0][0] * m[1][1] - m[0][1] * m[1][0]}};
    const double det = m[0][0] * c[0][0] + m[0][1] * c[1][0] + m[0][2] * c[2][0];
    if (std::fabs(det) < 1e-6) return false;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i][j] = c[i][j] / det;
    for (int i = 0; i < 3; ++i) r.t[i] = -(r.m[i][0] * a.t[0] + r.m[i][1] * a.t[1] + r.m[i][2] * a.t[2]);
    return true;
}
// Een stand op t van de weg, langs de kortste draaiing. Meer dan most (cosinus): houd de eerste stand aan.
void turn(const double a[3][3], const double b[3][3], double t, double most, double out[3][3]) {
    double la[3], lb[3], q[3][3], axis[3], d = -1.0;      // rijen op lengte 1; q = b * a^-1 is de draaiing ertussen
    bool hold = false;
    for (int i = 0; i < 3; ++i) {
        la[i] = std::sqrt(a[i][0] * a[i][0] + a[i][1] * a[i][1] + a[i][2] * a[i][2]);
        lb[i] = std::sqrt(b[i][0] * b[i][0] + b[i][1] * b[i][1] + b[i][2] * b[i][2]);
        hold |= la[i] < 0.01 || lb[i] < 0.01;
    }
    if (!hold) {
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
            q[i][j] = 0;
            for (int k = 0; k < 3; ++k) q[i][j] += b[i][k] * a[j][k] / (lb[i] * la[j]);
        }
        d = std::clamp((q[0][0] + q[1][1] + q[2][2] - 1.0) / 2.0, -1.0, 1.0);
        hold = d < most;
    }
    if (hold) { std::memcpy(out, a, sizeof(double) * 9); return; }
    axis[0] = q[2][1] - q[1][2]; axis[1] = q[0][2] - q[2][0]; axis[2] = q[1][0] - q[0][1];
    const double len = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    double r[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    if (len > 1e-7) {
        const double w = std::acos(d) * t, c = std::cos(w), s = std::sin(w), x = axis[0] / len, y = axis[1] / len, z = axis[2] / len, u = 1.0 - c;
        const double k[3][3] = {{c + x * x * u, x * y * u - z * s, x * z * u + y * s}, {y * x * u + z * s, c + y * y * u, y * z * u - x * s}, {z * x * u - y * s, z * y * u + x * s, c + z * z * u}};
        std::memcpy(r, k, sizeof r);
    }
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
        out[i][j] = 0;
        for (int k = 0; k < 3; ++k) out[i][j] += r[i][k] * a[k][j] / la[k];
        out[i][j] *= la[i] + (lb[i] - la[i]) * t;
    }
}

// ---------------------------------------------------------------- wat we van een beeld onthouden
struct View { bool ok; uint8_t kind; Aff to; double ofx, ofy, h; };   // wereld -> camera, en de lens
struct Sky  { bool ok, plain; int x, y; uint32_t cluts; uint32_t code; };
enum Kind : uint8_t { STILL, THING, PUFF };
struct Tag  { Kind kind; uint8_t view, model; uint32_t id; Aff at; };  // waar het voorwerp staat
struct Mark { uint32_t at; int tag; };
struct Prim { uint32_t word, vert; int tag; uint8_t n, nv, pitch, sort, half; bool far_; };   // sort: 0 letterlijk, 1 ruimtelijk, 2 beeldvak, 3 lucht. half: welke driehoeken de chip tekent
struct Shot {
    bool ok = false;
    uint32_t buf = 0, fn = 0;
    View view[2]{};
    Sky  sky[2]{};
    std::vector<Tag>  tags;
    std::vector<Mark> marks;
    std::vector<uint32_t> words;
    std::vector<Prim> prims;                              // eerst de wereld, dan de tellers
    size_t hud = 0;                                       // eerste van de tellers
    std::vector<PGXPWordShadow> shade;                    // per hoek: het exacte punt zoals de motor het kent
    std::vector<std::array<double, 3>> eye;               // per hoek: plek vanuit de camera
    void begin() { ok = false; tags.clear(); marks.clear(); words.clear(); prims.clear(); shade.clear(); eye.clear(); hud = 0; view[0] = view[1] = View{}; sky[0] = sky[1] = Sky{}; }
};
Shot shots[2];
int  now_i = 0;                                           // shots[now_i] wordt gebouwd of is het nieuwste
Shot &now() { return shots[now_i]; }
Shot &old() { return shots[now_i ^ 1]; }
int  view_i = 0;
bool building = false;                                    // het spel is met een beeld bezig

const uint8_t *g_ram = nullptr;
const uint8_t *look(uint32_t a, uint32_t bytes) {
    a &= 0xFFFFFFu;
    if (a < 0x800000u) return (a & 0x1FFFFFu) + bytes <= 0x200000u ? g_ram + (a & 0x1FFFFFu) : nullptr;
    return psx_mod_gpu_dma_read_view(0x80000000u | a, bytes);
}
uint32_t word_at(const uint8_t *p, uint32_t i) { uint32_t v; std::memcpy(&v, p + i * 4u, 4); return v; }

// Vanaf hier hoort alles wat het spel tekent bij dit ding.
void mark(Kind kind, uint32_t id) {
    if (!building || now().tags.size() > 4000) return;
    Tag t{};
    t.kind = kind; t.view = (uint8_t)view_i; t.id = id; t.at = ident();
    if (kind == THING) {
        t.model = rb(id + 4u);
        for (uint32_t i = 0; i < 3; ++i) {
            for (uint32_t j = 0; j < 3; ++j) t.at.m[i][j] = (double)(int16_t)rh(id + 64u + (i * 3u + j) * 2u) / 4096.0;
            t.at.t[i] = (double)(int32_t)rw(id + 84u + i * 4u);
        }
    } else if (kind == PUFF) {
        t.model = rb(id);
        for (uint32_t i = 0; i < 3; ++i) t.at.t[i] = (double)(int16_t)rh(id + 2u + i * 2u);
    }
    now().tags.push_back(t);
    const int k = (int)now().tags.size() - 1;
    now().marks.push_back({rw(0x1F800028u) & 0xFFFFFFu, k});
    now().marks.push_back({rw(0x1F80002Cu) & 0xFFFFFFu, k});
}
void still() { mark(STILL, 0); }
// 0x80049D58: het spel heeft zijn camera klaar en begint aan een beeldvak.
template <class Cpu> void view_ready(const Cpu *cpu, uint32_t cam) {
    if (!building || (cam != kCams && cam != kCams + 64u)) return;
    view_i = cam != kCams;
    View &v = now().view[view_i];
    v.ok = true; v.kind = rb(cam);
    for (uint32_t i = 0; i < 3; ++i) {
        for (uint32_t j = 0; j < 3; ++j) v.to.m[i][j] = (double)(int16_t)rh(kViewMat + (i * 3u + j) * 2u) / 4096.0;
        v.to.t[i] = (double)(int32_t)rw(kViewMat + 20u + i * 4u);
    }
    v.ofx = (double)(int32_t)GTE_CTRL(cpu, 24) / 65536.0; v.ofy = (double)(int32_t)GTE_CTRL(cpu, 25) / 65536.0;
    v.h = (double)(uint16_t)GTE_CTRL(cpu, 26);
    if (v.h < 1.0) v.ok = false;
}
void note_sky(uint32_t cluts, bool plain) {
    if (!building) return;
    Sky &s = now().sky[view_i];
    const int col = (int)rw(0x1F80020Cu), row = (int)rw(0x1F800210u), sx = rh(0x1F800214u), sy = rh(0x1F800216u);
    s.ok = col >= 0 && col <= 40 && sx <= 31 && sy <= 31 && row % 20 == 0;
    s.plain = plain; s.cluts = cluts;
    s.x = col * 32 + sx; s.y = row / 20 * 32 + sy;
    s.code = 0;
}

int prim_words(uint32_t op, uint32_t have) {
    if (op >= 0x20u && op < 0x40u) { const uint32_t v = (op & 8u) ? 4u : 3u; return (int)(1u + v + ((op & 16u) ? v - 1u : 0u) + ((op & 4u) ? v : 0u)); }
    return (int)have;
}
bool read_list(Shot &s, uint32_t head) {
    int sect = -1;                                        // beeldvak
    bool solid = false;                                   // al een vlak gezien in dit beeldvak
    uint32_t a = head & 0xFFFFFFu;
    for (int n = 0; a != 0xFFFFFFu; ++n) {
        if (n > 60000 || (a & 3u)) return false;
        const uint8_t *p = look(a, 4u);
        if (!p) return false;
        const uint32_t tag = word_at(p, 0), have = tag >> 24, here = a;
        a = tag & 0xFFFFFFu;
        if (!have) continue;
        if (have > 16u || !(p = look(here, 4u + have * 4u))) return false;
        const uint32_t w0 = word_at(p, 1), op = w0 >> 24;
        Prim q{};
        q.word = (uint32_t)s.words.size(); q.vert = (uint32_t)s.shade.size(); q.n = (uint8_t)have; q.tag = -1;
        for (uint32_t i = 0; i < have; ++i) s.words.push_back(word_at(p, 1u + i));
        if (op >= 0xE1u && op <= 0xE6u) {
            q.sort = 2;
            bool area = false;
            for (uint32_t i = 0; i < have; ++i) area |= word_at(p, 1u + i) >> 24 == 0xE3u;
            if (area) { ++sect; solid = false; }
        } else if (op >= 0x20u && op < 0x40u && (int)have >= prim_words(op, have)) {
            solid = true;
            q.nv = (op & 8u) ? 4 : 3; q.pitch = (uint8_t)(1u + ((op & 4u) ? 1u : 0u) + ((op & 16u) ? 1u : 0u));
            const float k = psx_gpu_far_scale(here);
            q.far_ = k != 1.0f;
            // Bij welk ding hoort het? De laatste markering op of voor dit adres.
            auto it = std::upper_bound(s.marks.begin(), s.marks.end(), here, [](uint32_t v, const Mark &m) { return v < m.at; });
            const int tg = it == s.marks.begin() ? -1 : (it - 1)->tag;
            const View *vw = tg >= 0 ? &s.view[s.tags[(size_t)tg].view] : nullptr;
            int good = 0;
            for (uint32_t v = 0; v < q.nv; ++v) {
                const uint32_t at = 1u + v * q.pitch, xy = word_at(p, 1u + at);
                PGXPWordShadow sh{};
                std::array<double, 3> e{};
                if (pgxp_capture_word_shadow(0x80000000u | (here + 4u + at * 4u), xy, &sh) && sh.valid && vw && vw->ok) {
                    // Waar de chip hem echt neerzet: het exacte punt, of het afgeronde als dat er niet bij past (buiten bereik).
                    const double h = vw->h;
                    const int ix = (int16_t)(xy & 0xFFFFu), iy = (int16_t)(xy >> 16);
                    if ((sh.flags & (PGXP_F_VXY | PGXP_F_VZ)) == (PGXP_F_VXY | PGXP_F_VZ) && sh.z) {
                        const double z = (sh.flags & PGXP_F_UNCLAMPED) ? sh.projection.z : (double)sh.z;
                        const double x = sh.x16 >> 16 == ix ? sh.x16 / 65536.0 : ix, y = sh.y16 >> 16 == iy ? sh.y16 / 65536.0 : iy;
                        e = {(x - vw->ofx) * z / h, (y - vw->ofy) * z / h, z};
                        ++good;
                    } else if (sh.flags & PGXP_F_PROJECTION) {   // achter de camera
                        e = {(sh.projection.x - vw->ofx * sh.projection.z) / h, (sh.projection.y - vw->ofy * sh.projection.z) / h, sh.projection.z};
                        ++good;
                    }
                    for (double &c : e) c *= k;
                }
                s.shade.push_back(sh); s.eye.push_back(e);
            }
            if (good == q.nv && tg >= 0) { q.sort = 1; q.tag = tg; }
            // De chip slaat een driehoek over die breder dan 1023 of hoger dan 511 is. Dan wij ook, anders knippert hij.
            auto fits = [&](uint32_t i, uint32_t j) {
                const uint32_t f = word_at(p, 2u + i * q.pitch), g = word_at(p, 2u + j * q.pitch);
                return std::abs((int16_t)(f & 0xFFFFu) - (int16_t)(g & 0xFFFFu)) <= 1023 && std::abs((int16_t)(f >> 16) - (int16_t)(g >> 16)) <= 511;
            };
            q.half = (uint8_t)((fits(0, 1) && fits(1, 2) && fits(0, 2)) | (q.nv == 4 && fits(1, 2) && fits(2, 3) && fits(1, 3)) << 1);
        } else if (/* het spel geeft een luchttegel lengte 9: hij tekent de volgende er dubbel bij */ op >= 0x64u && op < 0x68u && (have == 4u || have == 9u) && !solid && sect >= 0 && sect < 2 && word_at(p, 4) == 0x00200020u && s.sky[sect].ok) {
            q.sort = 3; q.tag = sect;
            s.sky[sect].code = w0;
        }
        s.prims.push_back(q);
    }
    return true;
}
bool take(const uint8_t *ram) {
    Shot &s = now();
    g_ram = ram;
    s.buf = rh(0x80131B34u) & 1u;
    // Bij gelijke adressen geldt de laatste: het vorige ding heeft dan niets getekend.
    std::stable_sort(s.marks.begin(), s.marks.end(), [](const Mark &a, const Mark &b) { return a.at < b.at; });
    const uint32_t base = kLists + s.buf * kBufSize;
    s.ok = false;
    if (!read_list(s, rw(base + kWorld))) return false;
    s.hud = s.prims.size();
    if (!read_list(s, rw(base + kHud))) return false;
    s.ok = s.hud > 0;
    return s.ok;
}

// ---------------------------------------------------------------- een beeld maken uit die gegevens
std::vector<uint32_t> out_near, out_far;
struct Dot { uint32_t at; PGXPWordShadow sh; };
std::vector<Dot> dots;
struct Pen {                                              // schrijft pakketjes achter elkaar in ons tekengeheugen
    uint32_t near_at, far_at, *link = nullptr, first = 0xFFFFFFu;
    bool full = false;
    uint32_t link_near = 0;
    // Plaats voor n woorden; geeft waar ze komen en op welk adres.
    uint32_t *open(uint32_t n, bool far_, uint32_t &at) {
        std::vector<uint32_t> &o = far_ ? out_far : out_near;
        if ((o.size() + n + 1u) * 4u > (far_ ? kFar : kNear)) { full = true; return nullptr; }
        at = (far_ ? far_at : near_at) + (uint32_t)o.size() * 4u;
        if (link) *link |= at & 0xFFFFFFu; else first = at & 0xFFFFFFu;
        const size_t i = o.size();
        o.resize(i + n + 1u);
        o[i] = n << 24;
        link = &o[i];
        return &o[i + 1u];
    }
    void close() { if (link) *link |= 0xFFFFFFu; }
};
uint32_t generation = 0;
PGXPWordShadow point(uint32_t at, uint32_t xy, double x, double y, double z) {
    PGXPWordShadow s{};
    s.address = at & 0x1FFFFFFFu; s.value = xy; s.source_generation = generation; s.valid = 1;
    s.x16 = (int32_t)std::floor(x * 65536.0); s.y16 = (int32_t)std::floor(y * 65536.0);
    s.flags = PGXP_F_VXY | PGXP_F_VZ;
    if (z > 65535.0) { s.flags |= PGXP_F_UNCLAMPED; s.projection.z = (float)z; }
    s.z = (uint16_t)std::clamp(z, 1.0, 65535.0);
    return s;
}
uint32_t pack_xy(double x, double y) { return (uint32_t)(uint16_t)(int16_t)std::floor(y) << 16 | (uint16_t)(int16_t)std::floor(x); }

struct Corner { double p[3], u, v, c[3]; };
constexpr double kZMin = 24.0, kL = -340.0, kR = 660.0, kT = -170.0, kB = 330.0;   // ruim buiten beeld, binnen het bereik van de chip
int cut(const Corner *in, int n, Corner *out, double a, double b, double c, double d) {   // houd a x + b y + c z >= d
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const Corner &s = in[i], &e = in[(i + 1) % n];
        const double ds = a * s.p[0] + b * s.p[1] + c * s.p[2] - d, de = a * e.p[0] + b * e.p[1] + c * e.p[2] - d;
        if (ds >= 0) out[m++] = s;
        if ((ds >= 0) != (de >= 0)) {
            const double t = ds / (ds - de);
            Corner k;
            for (int j = 0; j < 3; ++j) { k.p[j] = s.p[j] + (e.p[j] - s.p[j]) * t; k.c[j] = s.c[j] + (e.c[j] - s.c[j]) * t; }
            k.u = s.u + (e.u - s.u) * t; k.v = s.v + (e.v - s.v) * t;
            out[m++] = k;
        }
    }
    return m;
}
// Een vlak dat door de camera heen steekt of ver buiten beeld valt: netjes afsnijden.
void clipped(Pen &pen, const Shot &s, const Prim &q, const View &v, const std::array<double, 3> *e) {
    const uint32_t *w = &s.words[q.word], op = w[0] >> 24;
    const bool tex = op & 4u, shaded = op & 16u;
    Corner c[4];
    uint32_t clut = 0, page = 0;
    for (uint32_t i = 0; i < q.nv; ++i) {
        const uint32_t xy = 1u + i * q.pitch, col = shaded && i ? w[xy - 1u] : w[0], uv = tex ? w[xy + 1u] : 0u;
        for (int j = 0; j < 3; ++j) { c[i].p[j] = e[i][(size_t)j]; c[i].c[j] = (double)(col >> (8 * j) & 255u); }
        c[i].u = uv & 255u; c[i].v = uv >> 8 & 255u;
        if (tex && i == 0) clut = uv >> 16;
        if (tex && i == 1) page = uv >> 16;
    }
    for (int t = 0; t + 2 < q.nv; ++t) {
        if (!(q.half >> t & 1)) continue;
        Corner a[12] = {c[t], c[t + 1], c[t + 2]}, b[12];
        int n = cut(a, 3, b, 0, 0, 1, kZMin);
        n = cut(b, n, a, v.h, 0, v.ofx - kL, 0); n = cut(a, n, b, -v.h, 0, kR - v.ofx, 0);
        n = cut(b, n, a, 0, v.h, v.ofy - kT, 0); n = cut(a, n, b, 0, -v.h, kB - v.ofy, 0);
        for (int i = 1; i + 1 < n; ++i) {
            const Corner *k[3] = {&b[0], &b[i], &b[i + 1]};
            uint32_t at, *o = pen.open(3u * q.pitch + (shaded ? 0u : 1u), q.far_, at);
            if (!o) return;
            for (uint32_t j = 0; j < 3; ++j) {
                const Corner &p = *k[j];
                const uint32_t xy = 1u + j * q.pitch;
                const double x = v.ofx + v.h * p.p[0] / p.p[2], y = v.ofy + v.h * p.p[1] / p.p[2];
                uint32_t col = 0;
                for (int d = 0; d < 3; ++d) col |= (uint32_t)std::clamp((int)std::lround(p.c[d]), 0, 255) << (8 * d);
                if (j == 0) o[0] = (op & ~8u) << 24 | (shaded ? col : w[0] & 0xFFFFFFu);
                else if (shaded) o[xy - 1u] = col;
                o[xy] = pack_xy(x, y);
                if (tex) o[xy + 1u] = (uint32_t)std::clamp((int)std::lround(p.v), 0, 255) << 8 | (uint32_t)std::clamp((int)std::lround(p.u), 0, 255) | (j == 0 ? clut << 16 : j == 1 ? page << 16 : 0u);
                dots.push_back({at + 4u + xy * 4u, point(at + 4u + xy * 4u, o[xy], x, y, q.far_ ? p.p[2] / 4.0 : p.p[2])});
            }
        }
    }
}

// Waar staat elk ding op t van de weg? Per markering: van camera-toen naar camera-nu.
std::vector<Aff> ways;
bool same_scene(const View &a, const View &b) {
    if (!a.ok || !b.ok || a.kind != b.kind) return false;
    double ahead = 0, far_ = 0;
    Aff ia, ib;
    if (!inverse(a.to, ia) || !inverse(b.to, ib)) return false;
    for (int j = 0; j < 3; ++j) { ahead += a.to.m[2][j] * b.to.m[2][j]; far_ += (ia.t[j] - ib.t[j]) * (ia.t[j] - ib.t[j]); }
    return ahead > 0.7 && far_ < 2000.0 * 2000.0;         // anders is het een andere camera
}
void find_ways(const Shot &a, const Shot &b, double t) {
    Aff eye[2], back[2];
    bool ok[2];
    for (int v = 0; v < 2; ++v) {
        eye[v] = back[v] = ident();
        ok[v] = same_scene(a.view[v], b.view[v]) && inverse(a.view[v].to, back[v]);
        if (!ok[v]) continue;
        Aff ia = back[v], ib;
        inverse(b.view[v].to, ib);
        turn(a.view[v].to.m, b.view[v].to.m, t, 0.3, eye[v].m);
        double p[3];
        for (int i = 0; i < 3; ++i) p[i] = ia.t[i] + (ib.t[i] - ia.t[i]) * t;
        for (int i = 0; i < 3; ++i) eye[v].t[i] = -(eye[v].m[i][0] * p[0] + eye[v].m[i][1] * p[1] + eye[v].m[i][2] * p[2]);
    }
    struct Car { double p[3]; Aff e; };
    static std::vector<Car> cars;
    cars.clear();
    ways.assign(a.tags.size(), ident());
    size_t hint = 0;
    for (size_t i = 0; i < a.tags.size(); ++i) {
        const Tag &g = a.tags[i];
        if (!ok[g.view]) continue;                        // camera sprong: dit beeld blijft even staan
        Aff e = ident();
        if (g.kind != STILL) {
            const Tag *m = nullptr;                       // hetzelfde ding in het volgende beeld
            for (size_t k = 0; k < b.tags.size() && !m; ++k) {
                const Tag &q = b.tags[(hint + k) % b.tags.size()];
                if (q.kind == g.kind && q.id == g.id && q.model == g.model) { m = &q; hint = (hint + k + 1u) % b.tags.size(); }
            }
            double d2 = 0;
            if (m) for (int j = 0; j < 3; ++j) d2 += (m->at.t[j] - g.at.t[j]) * (m->at.t[j] - g.at.t[j]);
            const double most = g.kind == THING ? 1500.0 : 700.0;
            Aff inv;
            if (m && d2 < most * most && (g.kind == PUFF || inverse(g.at, inv))) {
                if (g.kind == PUFF) for (int j = 0; j < 3; ++j) e.t[j] = (m->at.t[j] - g.at.t[j]) * t;
                else {
                    Aff mid;
                    turn(g.at.m, m->at.m, t, -0.5, mid.m);
                    for (int j = 0; j < 3; ++j) mid.t[j] = g.at.t[j] + (m->at.t[j] - g.at.t[j]) * t;
                    e = mul(mid, inv);
                    if (d2 > 25.0) cars.push_back({{g.at.t[0], g.at.t[1], g.at.t[2]}, e});
                }
            } else if (g.kind == PUFF) {                  // rook die verdwijnt of verschuift: beweeg mee met wat er vlak naast rijdt
                double best = 900.0 * 900.0;
                for (const Car &c : cars) {
                    const double x = c.p[0] - g.at.t[0], y = c.p[1] - g.at.t[1], z = c.p[2] - g.at.t[2], q = x * x + y * y + z * z;
                    if (q < best) { best = q; e = c.e; }
                }
            }
        }
        ways[i] = mul(eye[g.view], g.kind == STILL ? back[g.view] : mul(e, back[g.view]));
    }
}

void sky_tiles(Pen &pen, const Sky &a, const Sky *b, double t, int left, int right, int bottom) {
    int x = a.x, y = a.y;
    if (b && b->ok && b->plain == a.plain) {
        const int dx = ((b->x - a.x) % 640 + 960) % 640 - 320, dy = b->y - a.y;
        if (std::abs(dx) < 200 && std::abs(dy) < 120) { x += (int)std::lround(dx * t); y += (int)std::lround(dy * t); }
    }
    for (int r = (y >= 0 ? y / 32 : (y - 31) / 32); r * 32 - y < bottom; ++r)
        for (int c = (x + left >= 0 ? (x + left) / 32 : (x + left - 31) / 32); c * 32 - x < right; ++c) {
            const int row = (a.plain ? 0 : 0x3C) + r * 20, col = (c % 20 + 20) % 20;
            uint32_t u, clut;
            if (row < 0)         { u = 0u;    clut = rh(a.cluts); }
            else if (row >= 141) { u = 0x20u; clut = rh(a.cluts + 2u); }
            else {
                const uint32_t m = kSkyMap + (uint32_t)(row + col) * 3u;
                u = rb(m) | (uint32_t)rb(m + 1u) << 8; clut = (uint32_t)(rb(m + 2u) + 31680) & 0xFFFFu;
            }
            uint32_t at, *o = pen.open(4u, false, at);
            if (!o) return;
            o[0] = a.code; o[1] = (uint32_t)(uint16_t)(r * 32 - y) << 16 | (uint16_t)(c * 32 - x); o[2] = clut << 16 | u; o[3] = 0x00200020u;
        }
}

// Maak beeld a, op t van de weg naar beeld b (t = 0: precies beeld a), en zet het klaar in plaats van de lijst van het spel.
bool make(const Shot &a, const Shot *b, double t) {
    if (!mem || !a.ok) return false;
    const uint32_t buf = rh(0x80131B34u) & 1u, base = kLists + buf * kBufSize, at0 = mem + buf * kSlot;
    const int shift = ((int)buf - (int)a.buf) * 240;      // de twee beelden liggen onder elkaar in het videogeheugen
    out_near.clear(); out_far.clear(); dots.clear();
    out_near.reserve(kNear / 4u); out_far.reserve(kFar / 4u);   // Pen houdt verwijzingen vast
    PGXPWordShadow probe{};
    if (pgxp_capture_word_shadow(at0, 0, &probe)) generation = probe.source_generation;
    if (b) find_ways(a, *b, t);
    Pen pen;
    pen.near_at = at0; pen.far_at = at0 + kNear;
    uint32_t heads[2] = {0xFFFFFFu, 0xFFFFFFu};
    int right = 320, bottom = 240, drawn = -1, x0 = 0, y0 = 0;
    const int margin = std::clamp((int)psx_mod_widescreen_view_x_margin(), 0, 400);
    for (size_t i = 0; i <= a.prims.size(); ++i) {
        if (i == a.hud || i == a.prims.size()) {          // einde van een lijst
            pen.close();
            if (i == a.hud) heads[0] = pen.first; else heads[1] = pen.first;
            pen.link = nullptr; pen.first = 0xFFFFFFu;
            if (i == a.prims.size()) break;
        }
        const Prim &q = a.prims[i];
        const uint32_t *w = &a.words[q.word];
        if (q.sort == 3 && b) {
            if (drawn != q.tag) { const int wide = q.tag == 0 && right >= 319 ? margin : 0; sky_tiles(pen, a.sky[q.tag], &b->sky[q.tag], same_scene(a.view[q.tag], b->view[q.tag]) ? t : 0.0, -wide, right + wide, bottom); }
            drawn = q.tag;
            continue;
        }
        if (q.sort == 1 && b) {
            const View &v = a.view[a.tags[(size_t)q.tag].view];
            std::array<double, 3> e[4];
            double x[4], y[4];
            bool whole = q.half == (q.nv == 4 ? 3 : 1);
            for (uint32_t k = 0; k < q.nv; ++k) {
                e[k] = a.eye[q.vert + k];
                const Aff &m = ways[(size_t)q.tag];
                const std::array<double, 3> p = e[k];
                for (size_t j = 0; j < 3; ++j) e[k][j] = m.m[j][0] * p[0] + m.m[j][1] * p[1] + m.m[j][2] * p[2] + m.t[j];
                if (e[k][2] < kZMin) { whole = false; continue; }
                x[k] = v.ofx + v.h * e[k][0] / e[k][2]; y[k] = v.ofy + v.h * e[k][1] / e[k][2];
                whole &= x[k] > kL - 100.0 && x[k] < kR + 100.0 && y[k] > kT && y[k] < kB;
            }
            if (whole) {                                  // de chip tekent niets breder dan 1023 of hoger dan 511
                double lo = x[0], hi = x[0];
                for (uint32_t k = 1; k < q.nv; ++k) { lo = std::min(lo, x[k]); hi = std::max(hi, x[k]); }
                whole = hi - lo < 1000.0;
            }
            if (!whole) { clipped(pen, a, q, v, e); continue; }
            uint32_t at, *o = pen.open(q.n, q.far_, at);
            if (!o) continue;
            std::memcpy(o, w, q.n * 4u);
            for (uint32_t k = 0; k < q.nv; ++k) {
                const uint32_t xy = 1u + k * q.pitch;
                o[xy] = pack_xy(x[k], y[k]);
                dots.push_back({at + 4u + xy * 4u, point(at + 4u + xy * 4u, o[xy], x[k], y[k], q.far_ ? e[k][2] / 4.0 : e[k][2])});
            }
            continue;
        }
        uint32_t at, *o = pen.open(q.n, q.sort == 1 && q.far_, at);
        if (!o) continue;
        std::memcpy(o, w, q.n * 4u);
        if (q.sort == 2) for (uint32_t k = 0; k < q.n; ++k) {
            const uint32_t c = o[k] >> 24;
            if (c == 0xE3u) drawn = -1;                   // nieuw beeldvak
            if (c == 0xE3u || c == 0xE4u) {
                const int y = (int)(o[k] >> 10 & 1023u);
                if (c == 0xE3u) { x0 = (int)(o[k] & 1023u); y0 = y; } else { right = (int)(o[k] & 1023u) - x0 + 1; bottom = y - y0 + 1; }
                o[k] = (o[k] & ~(1023u << 10)) | (uint32_t)((y + shift) & 1023) << 10;
            } else if (c == 0xE5u) o[k] = (o[k] & ~(2047u << 11)) | (uint32_t)(((int)(o[k] >> 11 & 2047u) + shift) & 2047) << 11;
        }
        for (uint32_t k = 0; k < q.nv; ++k) dots.push_back({at + 4u + (1u + k * q.pitch) * 4u, a.shade[q.vert + k]});
    }
    if (pen.full) return false;
    if (!out_near.empty() && !psx_mod_write_gpu_draw_memory(at0, out_near.data(), (uint32_t)out_near.size() * 4u)) return false;
    if (!out_far.empty() && !psx_mod_write_gpu_draw_memory(at0 + kNear, out_far.data(), (uint32_t)out_far.size() * 4u)) return false;
    psx_mod_set_host_gpu_draw_range(1, mem, kSlot * 2u);
    psx_mod_gpu_far_range(4u + buf, at0 + kNear, at0 + kSlot, 4.0f);
    for (size_t i = 0; i < dots.size(); i += 4u) {
        uint32_t to[4];
        PGXPNativeWord nw[4]{};
        const uint32_t n = (uint32_t)std::min<size_t>(4u, dots.size() - i);
        for (uint32_t k = 0; k < n; ++k) {
            Dot &d = dots[i + k];
            to[k] = d.at; nw[k].word = d.sh;
            nw[k].word.address = d.at & 0x1FFFFFFFu; nw[k].word.source_generation = generation;
            if (!d.sh.valid) nw[k].word.value = d.sh.value;
        }
        pgxp_native_publish_words(to, nw, n);
    }
    ww(base + kWorld, heads[0]); ww(base + kHud, heads[1]);
    return true;
}

// ---------------------------------------------------------------- de volgorde van de rondjes
void race_start(uint32_t fn, bool ok) { if (building && ok) race_fn = fn; }
bool between() { return step != 0; }
bool skip() { return between(); }                         // knoppen, tekst, muziek: alleen bij een gewoon rondje

// Zoveel tussenbeelden horen er per gewoon beeld bij.
int trials() { return on ? (speed ? 2 : 1) : 0; }
bool too_late(int k);
void count_beats();

uint64_t last_ns = 0;
void keep_up(uint64_t t);
void forget() { shots[0].ok = shots[1].ok = false; step = 0; steps = 1; fresh = false; race_fn = 0; }

uint64_t game_ns = 0;
int lost = 0;                                             // overgeslagen in dit stuk van de race
void loop_head() {                                        // het hoofdprogramma begint aan een nieuw rondje
    if (step) ww(kCounter, rw(kCounter) - 1u);            // het rondje hiervoor telde niet mee
    count_beats();
    if (building) {                                       // alles wat het spel tekende staat nu in zijn lijst
        building = false; fresh = true;
        cost_game += ((float)(SDL_GetTicksNS() - game_ns) * 1e-6f - cost_game) * 0.1f;
    }
    if (fresh) {                                          // net een nieuw beeld gebouwd: gaan we er tussenbeelden voor tonen?
        steps = race_fn && on && old().ok && old().fn == race_fn ? trials() + 1 : 1;
        step = steps > 1 ? 1 : 0;
    } else step = step && step + 1 < steps ? step + 1 : 0;
    // Een tussenbeeld dat te laat zou komen slaan we over. De race zelf blijft zo altijd op tijd.
    while (step && too_late(step)) { ++dropped; ++lost; step = step + 1 < steps ? step + 1 : 0; }
}
// In plaats van de taken van het spel. true = dit rondje rekent het spel niets.
bool tasks_skip() {
    if (step) return true;
    now_i ^= 1;                                           // het nieuwste beeld wordt het vorige
    now().begin();
    race_fn = 0; view_i = 0;
    building = true; game_ns = SDL_GetTicksNS();
    return false;
}
// Net voor het spel zijn lijsten naar de grafische chip stuurt.
void show(const uint8_t *ram) {
    const bool own = fresh && !step;                      // de lijst van het spel zelf staat nog klaar
    if (fresh) {
        fresh = false;
        now().fn = race_fn;
        const uint64_t t0 = SDL_GetTicksNS();
        if (race_fn && mem && on) take(ram); else now().ok = false;
        if (race_fn && on) keep_up(t0); else last_ns = 0;
        cost_shot += ((float)(SDL_GetTicksNS() - t0) * 1e-6f - cost_shot) * 0.1f;
    }
    ++images;
    if (steps < 2 || own) return;
    const uint64_t t0 = SDL_GetTicksNS();
    const bool ok = step ? make(old(), now().ok ? &now() : nullptr, now().ok ? (double)step / (double)steps : 0.0) : make(now(), nullptr, 0.0);
    made += ok && step;
    cost_make += ((float)(SDL_GetTicksNS() - t0) * 1e-6f - cost_make) * 0.1f;
}

// De resolutie regelt de motor zelf (hij meet de videokaart). Vallen er dan nog te veel tussenbeelden
// weg, dan gaat de randenfilter uit tot de volgende race.
bool aa_off = false;
int cycles = 0;
int render_scale() {
    int dyn = 0, scale = 0, lowest = 0, highest = 0;
    psx_dynres_summary(&dyn, &scale, &lowest, &highest);
    return scale;
}
void keep_up(uint64_t now_ns) {
    const uint64_t was = last_ns;
    last_ns = now_ns;
    if (!was || now_ns <= was) return;
    const float ms = (float)(now_ns - was) * 1e-6f;
    if (ms > 400.0f) { cycles = lost = 0; return; }       // even weg geweest
    cycle_ms = cycle_ms > 0 ? cycle_ms + (ms - cycle_ms) * 0.1f : ms;
    if (++cycles < 60) return;                            // een stuk van ruim 3 seconden
    int dyn = 0, scale = 0, lowest = 0, highest = 0;
    psx_dynres_summary(&dyn, &scale, &lowest, &highest);
    if (!aa_off && lost * 3 > cycles * trials() && (!dyn || scale <= lowest)) {
        aa_off = true;
        logline("randenfilter uit (%d van %d tussenbeelden overgeslagen)", lost, cycles * trials());
    }
    cycles = lost = 0;
}
void fresh_start() { last_ns = 0; cycles = lost = 0; aa_off = false; forget(); }

// ---------------------------------------------------------------- het tempo
// Elk beeld heeft een eigen plek op de klok van het spel: tussenbeeld k van n hoort k/n van de weg
// tussen twee gewone beelden te staan. Laten we er een weg, dan blijft het vorige zoveel langer staan.
constexpr uint32_t kBeat = 0x800B98FCu, kBase = 0x800B9910u;
uint32_t due = 0;                                         // schermbeurt waarop het vorige beeld verscheen
uint32_t gap = 3;                                         // zoveel later is het laatst getekende aan de beurt
uint32_t cycle_at = 0, last_at = 0;                       // plek van het gewone beeld en van het laatst getekende
int patient = 0;
uint32_t whole() { return speed ? 3u : 2u; }
uint32_t place(int k) { return cycle_at + (k ? (uint32_t)k * whole() / (uint32_t)steps : whole()); }
void count_beats() {                                      // step is nog het rondje dat net getekend is
    const uint32_t at = place(step);
    gap = race_fn && on ? std::clamp(at - last_at, 1u, whole()) : whole();
    last_at = at;
    if (!step) cycle_at = at;
}
uint32_t flip_at(uint32_t t) {                            // hier komt het laatst getekende beeld
    const uint32_t at = due + gap;
    return (int32_t)(at - t) > 4 || (int32_t)(at - t) < -4 ? t + gap : at;
}
// Net voor VSync(3) van het hoofdprogramma: we rekenen zelf uit op welke schermbeurt het volgende
// beeld hoort, en laten de functie van het spel daarop wachten (basis + 2 = die beurt).
uint32_t pace() {
    due = flip_at(rw(kBeat));
    ww(kBase, due - 2u);
    patient = 2;                                          // de twee wachtlussen mogen niet opgeven
    return 2u;
}
// Zou tussenbeeld k pas klaar zijn als zijn beurt al ruim voorbij is? Een beetje te laat mag: het
// rekenwerk van het spel valt altijd in de eerste beurt, en de twee beurten daarna halen dat weer in.
float late_ms = 0, late_top = 0;                          // hoeveel we nu achterlopen, voor het logboek
bool too_late(int k) {
    const uint64_t beat = g_psx_mod_pace_period, freq = SDL_GetPerformanceFrequency();
    if (!beat || !g_psx_mod_pace_next || !freq) return false;
    const uint32_t t = rw(kBeat), at = flip_at(t) + (place(k) - last_at);
    const int64_t turn_at = (int64_t)g_psx_mod_pace_next + (int64_t)(int32_t)(at - t - 1u) * (int64_t)beat;
    const double ms = (double)((int64_t)SDL_GetPerformanceCounter() - turn_at) * 1000.0 / (double)freq;
    late_ms = (float)ms;
    late_top = std::max(late_top, late_ms);
    return ms + kWork > kSlack;
}

}  // namespace smooth
