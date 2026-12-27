// FUN: grote hoofden, grote wielen, dansende auto's en vliegen (no-clip).
// Ingevoegd in debug_menu.cpp, voor freecam.h.
//
// Het spel tekent elke auto in losse onderdelen (0x8012FF3C, 0x6C bytes per stuk).
// Vlak voor het tekenen (0x8004AA2C) rekent het spel de stand van elk onderdeel
// elk beeld opnieuw uit: draaiing op +0x40, plek op +0x54. Daar maken wij het
// groter. De race zelf merkt er niets van: botsen en rijden blijven gelijk.
#pragma once
namespace fun {

constexpr uint32_t kDrawObject = 0x8004AA2Cu, kCarTick = 0x80020A90u;
constexpr uint32_t kPool = 0x8012FF3Cu, kPoolEnd = kPool + 0x1B00u;
constexpr uint32_t kFnBody = 0x80055994u, kFnHead = 0x80055EACu, kFnFront = 0x80056F80u, kFnRear = 0x800572C8u;

int big_head = 0, head_size = 300, big_tire = 0, tire_size = 220, dance = 0, dance_speed = 100, dance_me = 0, car_size = 100, who = 0;
const char *const kWho[] = {"Everyone", "Only you", "Only rivals"};

bool any() { return big_head || big_tire || dance || car_size != 100; }
bool in_pool(uint32_t a) { return a >= kPool && a < kPoolEnd; }
bool is_car(uint32_t a) {
    return a == kCarPlayer || a == kCarPlayer + kCarSize || (a >= kCarRival && a < kCarRival + 6 * kCarSize && (a - kCarRival) % kCarSize == 0);
}
bool applies(bool me) { return who == 0 || (who == 1) == me; }

uint32_t held = 0, keep[8];                       // het onderdeel dat we nu hebben veranderd
void restore() {
    if (held) for (uint32_t i = 0; i < 8; ++i) ww(held + 0x40u + i * 4u, keep[i]);
    held = 0;
}
struct Pose { float m[9], t[3]; };
Pose read(uint32_t o) {
    Pose p;
    for (uint32_t i = 0; i < 9; ++i) p.m[i] = (float)(int16_t)rh(o + 0x40u + i * 2u);
    for (uint32_t i = 0; i < 3; ++i) p.t[i] = (float)(int32_t)rw(o + 0x54u + i * 4u);
    return p;
}
void write(uint32_t o, Pose p) {
    for (uint32_t i = 0; i < 8; ++i) keep[i] = rw(o + 0x40u + i * 4u);
    held = o;
    float top = 1.0f;
    for (float v : p.m) top = std::max(top, std::fabs(v));
    const float k = top > 32000.0f ? 32000.0f / top : 1.0f;                // het spel rekent met 16 bits
    for (uint32_t i = 0; i < 9; ++i) wh(o + 0x40u + i * 2u, (uint16_t)(int16_t)std::lround(p.m[i] * k));
    for (uint32_t i = 0; i < 3; ++i) ww(o + 0x54u + i * 4u, (uint32_t)(int32_t)std::lround(p.t[i]));
}
// Waar een auto in zijn dansje zit. Het telt beelden, dus in pauze staat het stil.
float beat(uint32_t car) {
    const float every = 2.4f * 50.0f * 100.0f / (float)std::max(dance_speed, 1);
    return (float)std::fmod((double)g_frames / every + (double)((car >> 2) % 7) * 0.37, 1.0) * 6.2831853f;
}
int draw_hook(CPUState *cpu) {                    // a0 = wat er getekend wordt
    restore();
    if (!any() || !in_race()) return 0;
    const uint32_t o = reinterpret_cast<const uint32_t *>(cpu)[4];
    uint32_t car = 0, fn = 0;
    if (in_pool(o)) {
        fn = rw(o + 12u); car = rw(o + 16u);
        for (int i = 0; i < 3 && in_pool(car); ++i) car = rw(car + 16u);
    } else car = o;
    if (!is_car(car)) return 0;
    const bool me = car == kCarPlayer, whole = car == o, mine = applies(me), wheel = fn == kFnFront || fn == kFnRear;
    const bool head = mine && big_head && fn == kFnHead, tire = mine && big_tire && !whole, moves = dance && (!me || dance_me);
    const float size = mine ? car_size * 0.01f : 1.0f;
    if (!head && !tire && !moves && size == 1.0f) return 0;
    Pose p = read(o);
    const Pose c = read(car);
    auto shift = [&](float x, float y, float z) {                          // langs de assen van de auto
        for (int r = 0; r < 3; ++r) p.t[r] += (c.m[r * 3] * x + c.m[r * 3 + 1] * y + c.m[r * 3 + 2] * z) / 4096.0f;
    };
    if (head) for (float &v : p.m) v *= head_size * 0.01f;                 // het nulpunt van een hoofd zit in de nek
    if (tire) {
        const float g = tire_size * 0.01f - 1.0f;
        if (wheel) {                                                       // nulpunt = waar het wiel de weg raakt
            for (float &v : p.m) v *= 1.0f + g;
            const float side = (p.t[0] - c.t[0]) * c.m[0] + (p.t[1] - c.t[1]) * c.m[3] + (p.t[2] - c.t[2]) * c.m[6];
            shift((side < 0 ? -1.0f : 1.0f) * g * 20.0f, 0, (fn == kFnFront ? 1.0f : -1.0f) * g * 30.0f);
        } else shift(0, -g * 27.0f, 0);                                    // auto omhoog, zoals een monstertruck
    }
    if (moves || size != 1.0f) {
        float s[3] = {size, size, size}, roll = 0;
        if (moves) {
            const float b = beat(car), z = 1.0f + 0.55f * std::sin(b), squash = 0.16f * std::sin(b * 3.0f);
            s[0] *= z * (1.0f - squash * 0.6f); s[1] *= z * (1.0f + squash); s[2] *= z * (1.0f - squash * 0.6f);
            roll = 0.16f * std::sin(b * 2.0f);
        }
        float C[9], Q[9], A[9] = {}, M[9] = {};
        for (int i = 0; i < 9; ++i) C[i] = c.m[i] / 4096.0f;
        const float cr = std::cos(roll), sr = std::sin(roll), K[9] = {cr * s[0], -sr * s[1], 0, sr * s[0], cr * s[1], 0, 0, 0, s[2]};
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 3; ++k) { Q[r * 3 + k] = 0; for (int j = 0; j < 3; ++j) Q[r * 3 + k] += C[r * 3 + j] * K[j * 3 + k]; }
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) A[r * 3 + k] += Q[r * 3 + j] * C[k * 3 + j];
        float foot[3], d[3];                                               // de plek op de weg onder de auto blijft staan
        for (int r = 0; r < 3; ++r) { foot[r] = c.t[r] + C[r * 3 + 1] * 55.0f; d[r] = p.t[r] - foot[r]; }
        for (int r = 0; r < 3; ++r) {
            p.t[r] = foot[r] + A[r * 3] * d[0] + A[r * 3 + 1] * d[1] + A[r * 3 + 2] * d[2];
            for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) M[r * 3 + k] += A[r * 3 + j] * p.m[j * 3 + k];
        }
        std::copy(M, M + 9, p.m);
    }
    write(o, p);
    return 0;                                     // het spel tekent zelf, met onze maten
}

// ---- No-clip: vliegen met je eigen auto, dwars door alles heen ----
// Zolang je vliegt slaan we het rijden van speler 1 over (0x80020A90) en zetten we
// de auto zelf neer. Bij het landen zoeken we een stuk weg dat vlak genoeg is.
bool  fly = false, landing = false;
float x, y, z, yaw, pitch, roll, speed, rise, turn, cam_yaw, cam_pitch, land_t;
float from[3], to[3], safe[4];
uint64_t last_ns = 0, stamp = 0;

struct Ground { float y; bool road; };
Ground ground(float fx, float fz) {               // zelfde tabel als het spel: 0x80161DDC en 0x801491C8
    const int a = std::clamp((int)std::floor(fx) + 32768, 0, 61439), b = std::clamp((int)std::floor(fz) + 32768, 0, 61439);
    const uint32_t block = rb(0x80161DDCu + (uint32_t)((a >> 12) * 15 + (b >> 12))) & 0x7Fu;
    const uint32_t t = 0x801491C8u + block * 1280u + (uint32_t)(((a >> 8) & 15) * 80 + ((b >> 8) & 15) * 5);
    const float u = (a & 255) / 256.0f, v = (b & 255) / 256.0f;
    const float h[4] = {(float)rb(t), (float)rb(t + 1), (float)rb(t + 2), (float)rb(t + 3)};
    const float lo = std::min({h[0], h[1], h[2], h[3]}), hi = std::max({h[0], h[1], h[2], h[3]});
    const float far_ = h[0] + (h[1] - h[0]) * u, near_ = h[2] + (h[3] - h[2]) * u;
    return {-16.0f * (near_ + (far_ - near_) * v), (rb(t + 4) & 0x7Fu) != 0 && block != 0 && hi - lo <= 4.0f};
}
bool good_spot(float fx, float fz) {
    for (int i = -1; i <= 1; ++i) for (int j = -1; j <= 1; ++j) if (!ground(fx + i * 60.0f, fz + j * 60.0f).road) return false;
    return true;
}
uint16_t turn4096(float a) { return (uint16_t)((int)std::lround(a * (4096.0f / 6.2831853f)) & 4095); }
int16_t tilt4096(float a) { return (int16_t)std::lround(a * (4096.0f / 6.2831853f)); }
void place() {
    const float p[3] = {x, y, z};
    for (uint32_t i = 0; i < 3; ++i) {
        const uint32_t v = (uint32_t)(int32_t)std::lround(p[i] * 65536.0f);
        ww(kCarPlayer + 0x18u + i * 4u, v); ww(kCarPlayer + 0x28u + i * 4u, v);
    }
    const uint16_t t = turn4096(yaw), a = (uint16_t)tilt4096(pitch), r = (uint16_t)tilt4096(roll);
    wh(kCarPlayer + 0x38u, a); wh(kCarPlayer + 0x3Au, t); wh(kCarPlayer + 0x3Cu, r);
    wh(kCarPlayer + 0xA8u, 0); wh(kCarPlayer + 0xAAu, t); wh(kCarPlayer + 0xACu, 0);
    wh(kCarPlayer + 0xECu, t); wh(kCarPlayer + 0xF2u, t);
    ww(kCarPlayer + kCarSpeed, (uint32_t)(std::clamp((int)std::lround(std::fabs(speed) / 27.0f), 0, 320) << 16));
}
bool can_start() {
    return in_race() && rb(0x80160FEFu) == 0 && rb(0x80160FECu) == 0 && rb(kCarPlayer + 1u) == 1 && rb(kCarPlayer + 2u) != 0;
}
bool start() {
    if (!can_start()) return false;
    x = (float)((int32_t)rw(kCarPlayer + 0x18u) / 65536.0); y = (float)((int32_t)rw(kCarPlayer + 0x1Cu) / 65536.0); z = (float)((int32_t)rw(kCarPlayer + 0x20u) / 65536.0);
    yaw = cam_yaw = (float)(rh(kCarPlayer + 0xAAu) & 4095) * (6.2831853f / 4096.0f);
    pitch = roll = rise = turn = 0; cam_pitch = 0.2f;
    speed = (float)(int16_t)rh(kCarPlayer + kCarSpeed + 2u) * 27.0f;
    safe[0] = x; safe[1] = y; safe[2] = z; safe[3] = yaw;                  // hier kan je in elk geval staan
    wb(kCarPlayer + 2u, 1); wb(kCarPlayer + 3u, 0);
    fly = true; landing = false; last_ns = 0; stamp = g_frames;
    rise = -700.0f;                                                       // een klein sprongetje om te beginnen
    logline("no-clip aan");
    return true;
}
void land() {
    if (!fly || landing) return;
    landing = true; land_t = 0; from[0] = x; from[1] = y; from[2] = z;
    if (good_spot(x, z)) { to[0] = x; to[1] = ground(x, z).y - 55.0f; to[2] = z; }
    else { to[0] = safe[0]; to[1] = safe[1]; to[2] = safe[2]; yaw = cam_yaw = safe[3]; host_osd_push("Back to the track", 1800); }
}
void end() {
    if (!fly) return;
    fly = landing = false;
    if (in_race()) { wh(0x80131A54u + 22u, turn4096(yaw)); wb(kCarPlayer + 2u, 1); wb(kCarPlayer + 3u, 0); }
    logline("no-clip uit");
}
void animate(float dt) {
    auto to_ = [&](float &v, float goal, float rate) { v += (goal - v) * (1.0f - std::exp(-rate * dt)); };
    if (landing) {
        land_t = std::min(land_t + dt / 0.7f, 1.0f);
        const float k = land_t * land_t * (3.0f - 2.0f * land_t);
        x = from[0] + (to[0] - from[0]) * k; y = from[1] + (to[1] - from[1]) * k; z = from[2] + (to[2] - from[2]) * k;
        to_(pitch, 0, 8); to_(roll, 0, 8); to_(speed, 0, 3); to_(cam_yaw, yaw, 8); to_(cam_pitch, 0.2f, 6);
        if (land_t >= 1.0f) { pitch = roll = 0; speed = 0; }
        return;
    }
    const uint32_t pad = rh(0x80139E6Cu);                                 // de knoppen zoals het spel ze ziet
    const float lr = (pad & 0x2000u ? 1.0f : 0.0f) - (pad & 0x8000u ? 1.0f : 0.0f), ud = (pad & 0x1000u ? 1.0f : 0.0f) - (pad & 0x4000u ? 1.0f : 0.0f);
    const float gas = (pad & 0x40u ? 1.0f : 0.0f) - (pad & 0x80u ? 0.6f : 0.0f), fast = pad & 0x0Fu ? 2.6f : 1.0f;
    to_(speed, gas * 3600.0f * fast, gas != 0 ? 2.5f : 1.8f);
    to_(turn, lr * 1.5f, 6); to_(rise, -ud * 1900.0f * (fast > 1 ? 1.5f : 1.0f), 4);
    yaw += turn * dt;
    if (yaw > 6.2831853f) { yaw -= 6.2831853f; cam_yaw -= 6.2831853f; } else if (yaw < 0) { yaw += 6.2831853f; cam_yaw += 6.2831853f; }
    to_(pitch, -rise * 0.00022f, 5); to_(roll, turn * 0.32f, 6);
    x = std::clamp(x + std::sin(yaw) * speed * dt, -32000.0f, 28000.0f);
    z = std::clamp(z + std::cos(yaw) * speed * dt, -32000.0f, 28000.0f);
    y = std::clamp(y + rise * dt, -14000.0f, -300.0f);
    to_(cam_yaw, yaw, 4); to_(cam_pitch, 0.2f + rise * 0.00012f, 3);
    if (good_spot(x, z)) { safe[0] = x; safe[1] = ground(x, z).y - 55.0f; safe[2] = z; safe[3] = yaw; }
}
int car_hook(CPUState *cpu) {                     // 0x80020A90, a0 = auto
    if (!fly || reinterpret_cast<const uint32_t *>(cpu)[4] != kCarPlayer) return 0;
    if (rb(0x80160FECu) != 0 || rb(kCarPlayer + 1u) != 1) { end(); return 0; }   // de race is voorbij
    stamp = g_frames;
    const uint64_t now = SDL_GetTicksNS();
    if (last_ns) animate(std::clamp((float)((double)(now - last_ns) * 1e-9), 0.0f, 0.1f));
    last_ns = now;
    place();
    ww(0x1F800020u, kCarPlayer);
    wb(kCarPlayer, (uint8_t)(rb(kCarPlayer) | 0x38u));
    const uint32_t n = rw(0x80163C80u);
    if (rb(0x1F80000Cu) == 0 && n < 120) { ww(0x800CECC0u + n * 4u, kCarPlayer); ww(0x80163C80u, n + 1); }   // meedoen in de tekenlijst (0x8004AF5C)
    if (landing && land_t >= 1.0f) end();
    return 1;
}
void camera() {                                   // achter de auto, ook hoog in de lucht
    const uint32_t k = 0x80131A54u;
    wb(k, 1); wb(k + 1, 0); ww(k + 4, 960);
    wh(k + 20, (uint16_t)tilt4096(cam_pitch)); wh(k + 22, turn4096(cam_yaw));
    wh(k + 26, (uint16_t)(int16_t)std::lround(x)); wh(k + 28, (uint16_t)(int16_t)std::lround(y)); wh(k + 30, (uint16_t)(int16_t)std::lround(z));
}
void vblank() { if (fly && !in_race()) { fly = landing = false; } }
void off() { big_head = big_tire = dance = dance_me = who = 0; head_size = 300; tire_size = 220; dance_speed = car_size = 100; }

}  // namespace fun

namespace light {                                 // gebruikt in light.h
// Kleurfilters en wireframe (shaders/aaa_kleur.pfx); niet bewaard, zoals de rest van FUN.
int filter = 0, filter_amt = 100, wire = 0;
const char *const kFilters[] = {"Off", "Night Vision", "Thermal", "Robot Vision", "Neon Edges", "Comic Book", "Old Movie", "Handheld", "VHS Tape", "Arcade CRT", "Sonar", "Dream"};
constexpr int kFilterCount = 12;
const char *const kWires[] = {"Off", "Neon wireframe", "Lines over the game"};
}  // namespace light
