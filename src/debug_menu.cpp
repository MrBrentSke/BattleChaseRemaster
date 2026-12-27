// debug_menu.cpp -- debugmenu voor Mega Man: Battle & Chase (SLES-00766, PAL).
//
// M, F1 of de toets onder Esc (controller: Select + R3) opent het menu. Op veel
// laptops stuurt F1 alleen met Fn erbij echt F1, daarom ook gewone toetsen. Het bestand registreert
// zich als menu-provider van psxrecomp (psx_menu_host.h) en geeft F10 gewoon
// door aan het standaard spelmenu van recomp-ui.
//
// De cheats draaien in een VBlank-plugin. Die hoort bij het mod-pakket
// mods/preloaded/packages/battlechase.debug-menu.
//
// Waar de adressen vandaan komen:
//  - "Max Speed", "SE-Bar", "Infinite time", "Start on lap 4", "Have All Parts",
//    "Unlock All" en Dr. Wily / Duo: GameShark-codes van DiamondCutter en
//    davintheraven (gamehacking.org, SLES-00766).
//  - Tegenstanders, plaats, aantal ronden en posities: uit de code van het spel
//    gehaald (auto's: 332 bytes per stuk; racestatus: 32 bytes per stuk).

#include "psx_menu_host.h"
#include "mod_plugins.h"
#include "host_osd.h"
#include "recomp_ui_psx_menu.h"

#include "imgui.h"
#include "imgui_impl_opengl3.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "third_party/stb_image_write.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "internal_resolution.h"
#include "gpu_hd_textures.h"
#include "cpu_state.h"
#include "pgxp.h"
#include "psx_cycles.h"
#include "psx_idle_skip.h"
#include "psx_native_idle_wait.h"
#include "render_thread.h"
#include "texture_image_decode.h"
#include "gl_pbr.h"
#include "pbr_glsl.h"
#include "postfx_chain.h"

extern "C" void psx_ws_set_native_wide(int on);   // main.cpp: breedbeeld opnieuw instellen
extern "C" void gr_set_texture_filter(int mode);  // gpu_render.h: 0 gewoon, 3 xBR
extern "C" int  gr_texture_filter(void);

// Turbo-schakelaar van de runtime (main.cpp).
extern "C" int  replay_host_fast_forward(void);
extern "C" void gl_renderer_set_post_shader(const char *path);
extern "C" int  gl_renderer_set_line_aa(int on);  // onze gladde randen (gpu_gl_renderer.c); -1 = videokaart weigert
extern "C" int  gl_renderer_line_aa(void);
extern "C" void psx_host_set_post_uniform(const char *name, float x, float y, float z, float w);
extern "C" void replay_host_set_fast_forward(int enabled);
extern "C" void gte_geometry_correction_set(int enabled);   // rechte, stabiele hoeken (gte.cpp)
extern "C" void gpu_texture_correction_set(int enabled);    // textures zonder kromtrekken (gpu.c)

// Laptops met twee videokaarten geven een spel standaard de trage. Met deze twee namen in het
// programma kiezen de stuurprogramma's van NVIDIA en AMD vanzelf de snelle.
#ifdef _WIN32
extern "C" {
__declspec(dllexport) extern const unsigned long NvOptimusEnablement;
__declspec(dllexport) extern const int AmdPowerXpressRequestHighPerformance;
__declspec(dllexport) const unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) const int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

static FILE *open_utf8(const char *path, const char *mode) {       // ook mappen met accenten in de naam
#ifdef _WIN32
    const std::string m(mode);
    return _wfopen(std::filesystem::u8path(path).c_str(), std::wstring(m.begin(), m.end()).c_str());
#else
    return std::fopen(path, mode);
#endif
}
#include "maker.h"
extern "C" { void *iso_open(const char *); int iso_read_sector(void *, uint32_t, uint8_t *, int); void iso_close(void *); }   // engine: iso_reader_c.cpp
namespace {

// ---------------------------------------------------------------------------
// Geheugenindeling van SLES-00766
// ---------------------------------------------------------------------------
constexpr uint32_t kCarPlayer   = 0x80135234u;  // speler 1 (speler 2 volgt)
constexpr uint32_t kCarRival    = 0x800CEF18u;  // maximaal 6 tegenstanders
constexpr uint32_t kCarSize     = 0x14Cu;
constexpr uint32_t kCarPos      = 0x18u;        // X, Y, Z (16.16)
constexpr uint32_t kCarRot      = 0x38u;        // 8 bytes draaiing
constexpr uint32_t kCarSpeed    = 0x8Cu;        // 16.16, hoge helft = teller
constexpr uint32_t kCarSe       = 0xF6u;        // SE-balk, vol = 0x7800

constexpr uint32_t kRace        = 0x80163B7Cu;  // speler 1+2, daarna rivalen
constexpr uint32_t kRaceSize    = 0x20u;
constexpr uint32_t kRacePlace   = 4u;           // 0 = eerste
constexpr uint32_t kRaceLap     = 6u;           // 0 = eerste ronde

constexpr uint32_t kNumPlayers  = 0x1F80000Eu;
constexpr uint32_t kNumRivals   = 0x1F80000Fu;
constexpr uint32_t kTotalLaps   = 0x1F8000C1u;

constexpr uint32_t kRaceTime    = 0x800D030Eu;
constexpr uint32_t kPad1        = 0x8013F770u;
constexpr uint16_t kPadCross    = 0x4000u;
constexpr uint32_t kParts       = 0x80131AF8u;  // 12 x 1 byte, 0x0F = compleet
constexpr uint32_t kUnlocks     = 0x801619C4u;
constexpr uint32_t kCharSelect  = 0x8013F914u;

constexpr int kSeFull = 0x7800;

inline uint8_t  rb(uint32_t a) { return psx_mod_read_byte(a); }
inline uint16_t rh(uint32_t a) { return psx_mod_read_half(a); }
inline uint32_t rw(uint32_t a) { return psx_mod_read_word(a); }
inline void wb(uint32_t a, uint8_t v)  { psx_mod_write_byte(a, v); }
inline void wh(uint32_t a, uint16_t v) { psx_mod_write_half(a, v); }
inline void ww(uint32_t a, uint32_t v) { psx_mod_write_word(a, v); }

inline uint32_t rival_car(int i)  { return kCarRival + (uint32_t)i * kCarSize; }
inline uint32_t rival_race(int i) { return kRace + (uint32_t)(i + 2) * kRaceSize; }

// ---------------------------------------------------------------------------
// Instellingen (alles staat uit bij het starten)
// ---------------------------------------------------------------------------
int g_boost = 0, g_boost_top = 260, g_se_full = 0, g_freeze_time = 0;
int g_rival_limit = 0, g_rival_top = 0, g_rival_no_se = 0, g_car2_rival = 1;
int g_parts = 0;
int g_pause = 1, g_turbo = 0, g_slow = 100, g_slot = 1;
int g_hud = 0;
int g_aa = 1;                    // gladde randen (anti-aliasing)
int g_look = 0, g_look_ask = 0;  // gekozen beeld: 0 nog niet, 1 remaster, 2 PlayStation; elke start vragen
int g_look_ir = 0;               // resolutie van de remaster (0 = automatisch, -1 = onbekend)
int g_full = 0, g_wide = 0, g_scale_ir = 4, g_xbr = 1, g_auto_shots = 0;
int g_hd = 1, g_menu_wide = 1, g_hz60 = 0;      // bewaard in debug_menu.ini
int g_auto_res = 0, g_auto_perf = 1;            // beeld lichter maken voordat het geluid hapert

// ---------------------------------------------------------------------------
// Toestand
// ---------------------------------------------------------------------------
std::timed_mutex g_mu;                // events (hoofdthread) en tekenen
const PsxMenuHost *g_host = nullptr;
const PsxMenuProvider *g_f10 = nullptr;  // standaard spelmenu
bool g_f10_on = false;
bool g_open = false;
bool g_step = false;
int  g_page = 0, g_row = 0, g_scroll = 0;
unsigned g_pad_held = 0;
std::string g_status;
uint64_t g_status_until = 0;
int  g_char_frames = 0, g_char_id = 0;
bool g_mod_running = false;
uint64_t g_last_vblank_ns = 0;

struct Live {
    bool race = false;
    int rivals = 0, laps = 0, lap = 0, place = 0, speed = 0, se = 0;
    int x = 0, y = 0, z = 0;
    struct { int place, lap, speed; } r[7] = {};
} g_live;

struct SavedPos { bool ok = false; uint32_t pos[3] = {}; uint32_t rot[2] = {}; } g_pos;

// Klein logboek naast het spel (debug_menu.log), handig als iets niet werkt.
FILE *g_log = nullptr;
int   g_log_lines = 0;
uint64_t g_log_next = 0;
bool  g_hint_shown = false;
void log_open() {
    if (g_log || !g_host || !g_host->assets_dir) return;
    static bool again = false;      // per keer starten een nieuw logboek
    g_log = open_utf8((std::string(g_host->assets_dir) + "/../debug_menu.log").c_str(), again ? "a" : "w");
    again = true;
    g_log_lines = 0;
}
void logline(const char *fmt, ...) {
    if (!g_log || g_log_lines >= 4000) return;
    ++g_log_lines;
    std::fprintf(g_log, "%9.2f  ", (double)SDL_GetTicks() / 1000.0);
    va_list ap; va_start(ap, fmt); std::vfprintf(g_log, fmt, ap); va_end(ap);
    std::fputc('\n', g_log);
    std::fflush(g_log);
}

void say(const char *text) {
    logline("melding: %s", text);
    g_status = text;
    g_status_until = SDL_GetTicks() + 3500;
}

bool in_race() {
    const int players = rb(kNumPlayers), rivals = rb(kNumRivals), laps = rb(kTotalLaps);
    return players >= 1 && players <= 2 && rivals <= 6 && laps >= 1 && laps <= 20 &&
           (rb(kCarPlayer) & 1u) && (rb(kCarPlayer) & 0x38u);   // in de menu's is dit 0x01
}

// Alle tegenstanders: auto 2 (in een gewone race ook computergestuurd) en de rest.
struct Racer { uint32_t car, race; };
int rivals_now(Racer out[7]) {
    int n = 0;
    if (g_car2_rival && rb(kNumPlayers) == 2 && (rb(kCarPlayer + kCarSize) & 1u))
        out[n++] = {kCarPlayer + kCarSize, kRace + kRaceSize};
    const int ai = std::min<int>(rb(kNumRivals), 6);
    for (int i = 0; i < ai; ++i) out[n++] = {rival_car(i), rival_race(i)};
    return n;
}

void read_live() {
    Live l;
    l.race = in_race();
    if (l.race) {
        Racer rv[7];
        l.rivals = rivals_now(rv);
        l.laps   = rb(kTotalLaps);
        l.lap    = (int8_t)rb(kRace + kRaceLap);
        l.place  = rb(kRace + kRacePlace) + 1;
        l.speed  = (int16_t)rh(kCarPlayer + kCarSpeed + 2);
        l.se     = (int16_t)rh(kCarPlayer + kCarSe);
        l.x = (int32_t)rw(kCarPlayer + kCarPos) >> 16;
        l.y = (int32_t)rw(kCarPlayer + kCarPos + 4) >> 16;
        l.z = (int32_t)rw(kCarPlayer + kCarPos + 8) >> 16;
        for (int i = 0; i < l.rivals; ++i) {
            l.r[i].place = rb(rv[i].race + kRacePlace) + 1;
            l.r[i].lap   = (int8_t)rb(rv[i].race + kRaceLap);
            l.r[i].speed = (int16_t)rh(rv[i].car + kCarSpeed + 2);
        }
    }
    g_live = l;
}

// ---------------------------------------------------------------------------
// Geheugenzoeker
// ---------------------------------------------------------------------------
constexpr uint32_t kRamSize = 0x200000u;
std::vector<uint8_t>  g_snap;        // RAM bij de vorige zoekstap
std::vector<uint32_t> g_hits;        // offsets
bool g_searching = false;
int  g_search_wide = 1;              // 0 = 8 bit, 1 = 16 bit
int  g_search_value = 0;
struct Frozen { uint32_t off; int wide; int value; };
std::vector<Frozen> g_frozen;

std::vector<uint8_t> read_ram() {
    std::vector<uint8_t> m(kRamSize);
    for (uint32_t o = 0; o < kRamSize; o += 4) {
        const uint32_t v = rw(0x80000000u + o);
        std::memcpy(&m[o], &v, 4);
    }
    return m;
}
int mem_at(const std::vector<uint8_t> &m, uint32_t o) {
    return g_search_wide ? m[o] | (m[o + 1] << 8) : m[o];
}
int ram_value(uint32_t off, int wide) {
    return wide ? rh(0x80000000u + off) : rb(0x80000000u + off);
}
void ram_store(uint32_t off, int wide, int v) {
    if (wide) wh(0x80000000u + off, (uint16_t)v);
    else      wb(0x80000000u + off, (uint8_t)v);
}
void search_new() {
    g_snap = read_ram();
    g_hits.clear();
    g_searching = true;
    say("New search. Now pick a filter.");
}
enum Filter { F_EQUAL, F_CHANGED, F_SAME, F_UP, F_DOWN };
void search_filter(Filter f) {
    if (!g_searching) { g_snap = read_ram(); g_hits.clear(); g_searching = true;
        if (f != F_EQUAL) { say("Start recorded. Play a bit, then filter again."); return; } }
    const std::vector<uint8_t> now = read_ram();
    const int limit = g_search_wide ? 0xFFFF : 0xFF;
    const int want = g_search_value & limit;
    auto keep = [&](uint32_t o) {
        const int a = mem_at(g_snap, o), b = mem_at(now, o);
        switch (f) {
        case F_EQUAL:   return b == want;
        case F_CHANGED: return a != b;
        case F_SAME:    return a == b;
        case F_UP:      return b > a;
        default:        return b < a;
        }
    };
    if (g_hits.empty()) {
        // De eerste 64 KB is van de BIOS; daar zoeken we niet.
        for (uint32_t o = 0x10000u; o < kRamSize; o += g_search_wide ? 2u : 1u)
            if (keep(o)) g_hits.push_back(o);
    } else {
        g_hits.erase(std::remove_if(g_hits.begin(), g_hits.end(),
                     [&](uint32_t o) { return !keep(o); }), g_hits.end());
        if (g_hits.empty()) g_searching = false;
    }
    g_snap = now;
    char t[96];
    if (g_hits.empty()) { std::snprintf(t, sizeof t, "Nothing found. Start over."); g_searching = false; }
    else std::snprintf(t, sizeof t, "%u addresses left", (unsigned)g_hits.size());
    say(t);
}
int frozen_index(uint32_t off) {
    for (size_t i = 0; i < g_frozen.size(); ++i) if (g_frozen[i].off == off) return (int)i;
    return -1;
}

// ---------------------------------------------------------------------------
// Acties
// ---------------------------------------------------------------------------
void sync_image_rows();
enum Screen { S_NONE, S_COOL, S_TEX, S_SFX, S_CREDITS, S_SETUP, S_LOOK };
bool setup_needed();
int g_setup_later = 0;                           // "Play without HD textures" gekozen
namespace extras { namespace look { void open(bool boot); } void close_all(); void enter(int s); extern int screen; namespace sfx { void act_random(); } }
namespace studio { void leave(); }
namespace freecam { void stop(); extern int freeze; extern bool on; }
namespace seams { extern int on; }
namespace smooth { void note_sky(uint32_t cluts, bool plain); }
bool smooth_on();
namespace smooth { extern int on, speed; extern const char *const kSpeeds[]; }
namespace far_view { extern int range; extern const char *const kRanges[]; }
namespace light {
extern int pbr, bloom, mood, sun, ambient, glow, emissive, rim, relief, gloss, mirror, grade;
extern int ssao, fog, blur, ssao_amt, fog_amt, fog_far, blur_amt;
extern const char *const kMoods[];
void read_view();
void effects(bool race, int speed, bool flying);
void frame();
}
void set_open(bool open) {
    if (g_open == open) return;
    if (!open) { studio::leave(); extras::close_all(); }
    else freecam::stop();                   // menu open = einde van de vlucht
    g_open = open;
    logline(open ? "menu open" : "menu dicht");
    g_step = false;
    if (g_host && g_host->set_paused) g_host->set_paused(open && g_pause ? 1 : 0);
    if (open) { read_live(); sync_image_rows(); g_status.clear(); }
}
bool need_race() {
    if (in_race()) return true;
    say("This only works during a race.");
    return false;
}
void act_next_lap() {
    if (!need_race()) return;
    const int lap = (int8_t)rb(kRace + kRaceLap), laps = rb(kTotalLaps);
    if (lap >= laps - 1) { say("You are already on the last lap."); return; }
    wb(kRace + kRaceLap, (uint8_t)(lap + 1));
    say("One lap further!");
}
void act_last_lap() {
    if (!need_race()) return;
    wb(kRace + kRaceLap, (uint8_t)(rb(kTotalLaps) - 1));
    say("Last lap!");
}
void act_win() {
    if (!need_race()) return;
    wb(kRace + kRaceLap, rb(kTotalLaps));
    set_open(false);
}
void act_save_pos() {
    if (!need_race()) return;
    for (int i = 0; i < 3; ++i) g_pos.pos[i] = rw(kCarPlayer + kCarPos + 4u * i);
    for (int i = 0; i < 2; ++i) g_pos.rot[i] = rw(kCarPlayer + kCarRot + 4u * i);
    g_pos.ok = true;
    say("Position saved.");
}
void act_load_pos() {
    if (!need_race()) return;
    if (!g_pos.ok) { say("Save a position first."); return; }
    for (int i = 0; i < 3; ++i) ww(kCarPlayer + kCarPos + 4u * i, g_pos.pos[i]);
    for (int i = 0; i < 2; ++i) ww(kCarPlayer + kCarRot + 4u * i, g_pos.rot[i]);
    ww(kCarPlayer + kCarSpeed, 0);
    say("Back at your saved spot.");
}
void act_unlock() {
    wb(kUnlocks, 0xFF);
    say("All characters and tracks unlocked.");
}
void act_char(int id, const char *text) {
    g_char_id = id;
    g_char_frames = 50;   // ongeveer 1 seconde, terwijl het keuzescherm draait
    set_open(false);
    host_osd_push(text, 2500);
}
void act_wily() { act_char(0x0E, "Dr. Wily selected"); }
void act_duo()  { act_char(0x0F, "Duo selected"); }
void act_step() {
    if (!g_host || !g_host->set_paused) return;
    g_pause = 1;
    g_step = true;
    g_host->set_paused(0);
}
void act_state(bool save) {
    if (!g_host || !g_host->state_save || !g_host->state_load || !g_host->state_available ||
        !g_host->state_available()) { say("Savestates are not available right now."); return; }
    const int ok = save ? g_host->state_save(g_slot) : g_host->state_load(g_slot);
    if (!ok) { say(save ? "Saving failed." : "This slot is empty."); return; }
    set_open(false);      // de runtime voert het uit zodra het spel verder loopt
}
void act_state_save() { act_state(true); }
void act_state_load() { act_state(false); }
void fun_reset();
namespace direct { extern int on; void power_on(); }
void act_all_off() {
    g_boost = g_se_full = g_freeze_time = g_rival_limit = g_rival_no_se = g_parts = 0;
    g_turbo = 0; g_slow = 100;
    fun_reset();
    g_frozen.clear();
    replay_host_set_fast_forward(0);
    say("All cheats are off.");
}
void shot_request(const char *why);
void act_shot() { shot_request("menu"); set_open(false); }
void on_full() {
    if (!g_host || !g_host->video_get || !g_host->video_apply) return;
    PsxHostVideoSettings v{};
    g_host->video_get(&v);
    v.fullscreen = g_full;                  // 1 = randloos over het hele scherm
    g_host->video_apply(&v);
}
void on_ir() {
    if (!g_host || !g_host->video_get || !g_host->video_apply) return;
    PsxHostVideoSettings v{};
    g_host->video_get(&v);
    v.internal_resolution = g_auto_res ? PSX_IR_AUTO : PSX_IR_SCALE(g_scale_ir);
    g_host->video_apply(&v);
}
void on_ir_fixed() { g_auto_res = 0; on_ir(); }
void on_wide_screen() {
    psx_mod_set_fixed_display_aspect(g_wide ? 16 : 4, g_wide ? 9 : 3);
    psx_ws_set_native_wide(1);              // projectie en rand opnieuw berekenen
}
void on_hd();
void prefs_save();
void smooth_retry();
void on_pref() { prefs_save(); smooth_retry(); }
void on_xbr() { gr_set_texture_filter(g_xbr ? 3 : 0); }
void sync_image_rows() {                    // toon de echte stand als het menu opengaat
    if (g_host && g_host->video_get) {
        PsxHostVideoSettings v{};
        g_host->video_get(&v);
        g_full = v.fullscreen != 0;
        if (v.internal_resolution <= PSX_IR_SCALE(1) && v.internal_resolution >= PSX_IR_SCALE(8))
            g_scale_ir = PSX_IR_SCALE_BASE - v.internal_resolution;
        g_auto_res = psx_ir_is_auto(v.internal_resolution) ? 1 : 0;
    }
    g_xbr = gr_texture_filter() == 3;
}
void on_turbo()  { replay_host_set_fast_forward(g_turbo); if (g_turbo) g_slow = 100; }
void on_slow()   { if (g_slow < 100 && g_turbo) { g_turbo = 0; replay_host_set_fast_forward(0); } }
void on_pause()  { if (g_host && g_host->set_paused) g_host->set_paused(g_open && (g_pause || extras::screen) ? 1 : 0); }
void on_wide()   { g_searching = false; g_hits.clear(); g_search_value &= g_search_wide ? 0xFFFF : 0xFF; }
void act_eq()      { search_filter(F_EQUAL); }
void act_changed() { search_filter(F_CHANGED); }
void act_same()    { search_filter(F_SAME); }
void act_up()      { search_filter(F_UP); }
void act_down()    { search_filter(F_DOWN); }

// ---------------------------------------------------------------------------
// Menu-inhoud
// ---------------------------------------------------------------------------
enum Kind { TOGGLE, VALUE, ACTION, HIT };
struct Row {
    const char *label;
    const char *help;
    Kind kind;
    int *val;
    int lo, hi, step;
    const char *fmt;
    void (*act)();
    uint32_t off;
    const char *const *names = nullptr;     // VALUE met woorden in plaats van getallen
};
int g_noclip = 0;
uint64_t g_frames = 0, g_wide_stamp = 0, g_race_stamp = 0;
#include "fun.h"
enum Page { PG_RACE, PG_FUN, PG_RIVALS, PG_GARAGE, PG_STUDIO, PG_SOUND, PG_LIGHT, PG_IMAGE, PG_GAME, PG_SEARCH };
constexpr int kPageCount = 10;
const char *const kPages[] = {"RACE", "FUN", "RIVALS", "GARAGE", "STUDIO", "SOUND", "LIGHT", "IMAGE", "GAME", "SEARCH"};
constexpr int kVisible = 10;

Row T(const char *l, const char *h, int *v, void (*f)() = nullptr) { return {l, h, TOGGLE, v, 0, 1, 1, "", f, 0}; }
Row V(const char *l, const char *h, int *v, int lo, int hi, int st, const char *fmt, void (*f)() = nullptr) { return {l, h, VALUE, v, lo, hi, st, fmt, f, 0}; }
Row A(const char *l, const char *h, void (*f)()) { return {l, h, ACTION, nullptr, 0, 0, 0, "", f, 0}; }

Row C(const char *l, const char *h, int *v, const char *const *names, int n, void (*f)() = nullptr) { return {l, h, VALUE, v, 0, n - 1, 1, "", f, 0, names}; }

void act_studio_cars(); void act_studio_parts(); void act_studio_decor(); void act_studio_track(); void act_studio_fly(); void act_freecam(); void act_light_reset();
void act_textures() { extras::enter(S_TEX); }
void act_sounds()   { extras::enter(S_SFX); }
void act_credits()  { extras::enter(S_CREDITS); }
void act_cool()     { extras::enter(S_COOL); }
void act_setup()    { extras::enter(S_SETUP); }
void act_look()     { extras::look::open(false); }
void act_surprise() { extras::enter(S_SFX); extras::sfx::act_random(); }
void on_perf();
void on_noclip(); void act_fun_off();
std::vector<Row> rows() {
    switch (g_page) {
    case PG_RACE: return {
        T("Turbo engine", "Hold the gas (X) to accelerate like crazy.", &g_boost),
        V("Top speed", "Normal driving is about 115 to 150. Above 340 corners get tricky.", &g_boost_top, 160, 600, 20, "%d"),
        T("SE bar always full", "Use your special attack as often as you like.", &g_se_full),
        T("Freeze race time", "The clock stays close to zero. Careful: this also creates fake records.", &g_freeze_time),
        A("Skip a lap", "Adds one lap to your count.", act_next_lap),
        A("Go to the last lap", "One more lap and you are there.", act_last_lap),
        A("WIN THE RACE NOW", "Closes the menu and makes you the winner.", act_win),
        A("Save position", "Remembers where your car is now.", act_save_pos),
        A("Back to position", "Puts your car back. Use this on the same track.", act_load_pos),
    };
    case PG_FUN: return {
        T("No-clip (fly your car)", "Fly right through everything. Key N does the same while you drive.", &g_noclip, on_noclip),
        C("Color filter", "Night vision, thermal and more. Key V picks the next one while you drive.", &light::filter, light::kFilters, light::kFilterCount),
        V("Filter strength", "100% = the full effect.", &light::filter_amt, 25, 100, 25, "%d%%"),
        C("Wireframe", "See the 3D lines of the game. Key B switches it while you drive.", &light::wire, light::kWires, 3),
        T("Big Head Mode", "Gigantic heads on every driver.", &fun::big_head),
        V("Head size", "How gigantic?", &fun::head_size, 150, 500, 50, "%d%%"),
        T("Big Tire Mode", "Monster truck wheels. The cars sit higher too.", &fun::big_tire),
        V("Tire size", "How gigantic?", &fun::tire_size, 125, 350, 25, "%d%%"),
        T("Dance Mode", "The rivals bounce from big to small and back again.", &fun::dance),
        V("Dance speed", "Higher = a faster beat.", &fun::dance_speed, 25, 300, 25, "%d%%"),
        T("You dance too", "Your own car joins the party.", &fun::dance_me),
        V("Car size", "Tiny toy cars or giants. Only looks: the driving stays the same.", &fun::car_size, 25, 300, 25, "%d%%"),
        C("For who?", "Who gets the big heads, big tires and car size?", &fun::who, fun::kWho, 3),
        A("All fun off", "Back to normal cars.", act_fun_off),
    };
    case PG_RIVALS: return {
        T("Slow down rivals", "Limits the speed of all opponents.", &g_rival_limit),
        V("Their top speed", "0 = they barely move. Normal is about 115 to 150.", &g_rival_top, 0, 150, 10, "%d"),
        T("No special attacks", "Keeps the SE bar of the rivals empty.", &g_rival_no_se),
        T("Car 2 is a rival too", "Turn this off when you race with two players.", &g_car2_rival),
    };
    case PG_GARAGE: return {
        A("Unlock everything", "All characters and tracks. Kept if you save afterwards.", act_unlock),
        T("All car parts", "Every part of every character. Turn on before you open the garage.", &g_parts),
        A("Play as Dr. Wily", "Use this on the character select screen.", act_wily),
        A("Play as Duo", "Use this on the character select screen.", act_duo),
    };
    case PG_STUDIO: return {
        A("View cars", "All cars in 3D. Swap parts and build your own mix.", act_studio_cars),
        A("Single parts", "Every body, head, engine, wing and set of wheels on its own.", act_studio_parts),
        A("Scenery and objects", "The garage and the 3D screens of the menu.", act_studio_decor),
        A("Tracks as scale models", "A whole track at once, as a scale model.", act_studio_track),
        A("Fly over a track", "Free camera: fly through a track yourself.", act_studio_fly),
        A("Texture viewer", "Every texture of the game. Dump them as PNG, edit them and load your own.", act_textures),
        A("Freecam in the race", "Let go of the normal camera and fly around during a race. Esc stops.", act_freecam),
        T("Freecam: freeze the race", "Off = the race keeps going while you fly around.", &freecam::freeze),
        A("Credits", "Who made all this?", act_credits),
    };
    case PG_SOUND: return {
        A("Sound Effects", "Play every sound of the game: effects, voices, the commentator and more.", act_sounds),
        A("Random sound", "Opens the player with a surprise.", act_surprise),
        A("Cool Stuff", "The same screen as in the main menu of the game.", act_cool),
    };
    case PG_LIGHT: return {
        T("PBR lighting", "Real sun, gloss and reflections on cars and track. Key L also toggles it while driving.", &light::pbr, on_pref),
        C("Mood", "Color and angle of the sun and the sky.", &light::mood, light::kMoods, 4, on_pref),
        T("Bloom (glow)", "Makes lamps, flames and bright highlights glow.", &light::bloom, on_pref),
        T("SSAO (contact shadows)", "Soft shadows under the karts and along the guard rails.", &light::ssao, on_perf),
        T("Distance fog", "Far parts blend into the color of the sky.", &light::fog, on_perf),
        T("Speed blur", "The edges blur when you go fast or hit a boost.", &light::blur, on_perf),
        V("Contact shadow strength", "How dark the shadow in corners gets.", &light::ssao_amt, 25, 150, 25, "%d%%", on_pref),
        V("Fog strength", "How thick the fog is at the horizon.", &light::fog_amt, 25, 125, 25, "%d%%", on_pref),
        V("Fog distance", "Lower = the fog starts closer.", &light::fog_far, 40, 200, 20, "%d%%", on_pref),
        V("Blur strength", "How far the edges smear.", &light::blur_amt, 25, 200, 25, "%d%%", on_pref),
        V("Glow strength", "How far the light spreads.", &light::glow, 0, 300, 25, "%d%%", on_pref),
        V("Lamps and flames", "How bright glowing parts are (emissive).", &light::emissive, 0, 400, 25, "%d%%", on_pref),
        V("Sun", "Strength of the sunlight.", &light::sun, 0, 200, 10, "%d%%", on_pref),
        V("Shadow side", "Light from the sky all around.", &light::ambient, 20, 200, 10, "%d%%", on_pref),
        V("Rim light", "Edge of light along the cars.", &light::rim, 0, 300, 25, "%d%%", on_pref),
        V("Relief", "Depth in the textures (normal maps).", &light::relief, 0, 300, 25, "%d%%", on_pref),
        V("Gloss", "0% = matte, 100% = wet and mirror-like.", &light::gloss, 0, 100, 10, "%d%%", on_pref),
        V("Reflections", "Reflection of sky and ground.", &light::mirror, 0, 300, 25, "%d%%", on_pref),
        V("Film colors", "Deeper colors and darker corners.", &light::grade, 0, 100, 10, "%d%%", on_pref),
        A("Back to defaults", "All values on this tab as they were.", act_light_reset),
    };
    case PG_IMAGE: return {
        T("Fullscreen", "Hides the Windows bar. Alt + Enter does the same. Saved.", &g_full, on_full),
        T("HD textures", "Sharp new textures. Switching takes effect at the next loading screen.", &g_hd, on_hd),
        T("Widescreen 16:9", "Shows more of the track left and right in races.", &g_wide, on_wide_screen),
        T("Menus in 16:9 too", "Extends the menu backgrounds to the edges.", &g_menu_wide, on_pref),
        T("60 Hz mode (20% faster)", "American speed: everything runs 20% faster than the European original.", &g_hz60, on_pref),
        T("Automatic resolution", "Lowers the resolution for a moment when the graphics card cannot keep up.", &g_auto_res, on_ir),
        V("Internal resolution", "Higher = sharper. Picking one here turns off the automatic mode. Saved.", &g_scale_ir, 1, 8, 1, "%dx", on_ir_fixed),
        T("Protect the sound", "Turns off heavy effects by itself when the game gets too slow for clean sound.", &g_auto_perf, on_perf),
        T("Sharp edges (xBR)", "Draws text and textures clean instead of blocky.", &g_xbr, on_xbr),
        A("Take a photo (key P)", "Saves the game picture in the folder fotos, next to the game.", act_shot),
        T("Automatic test photos", "For testing only: takes four photos in your first race, with a short hitch each.", &g_auto_shots),
        A("HD setup...", "Makes the HD textures, models and sounds from your disc.", act_setup),
        T("Close gaps in the track", "Fills the thin white lines that flicker between parts of the road.", &seams::on, on_pref),
        T("Smooth motion (50 frames)", "Shows twice as many real pictures in a race. The race itself runs at the same speed.", &smooth::on, on_pref),
        C("View distance", "How far you see the track and its objects. Original = things pop up close by.", &far_view::range, far_view::kRanges, 3, on_pref),
        C("Game speed", "Original = as fast as a real PlayStation. Fast = 1.5 times faster, like v0.1 and v0.2.", &smooth::speed, smooth::kSpeeds, 2, on_pref),
        T("Anti-aliasing", "Draws smooth edges instead of stair steps on the track, the cars and the scenery.", &g_aa, on_pref),
        A("Choose your look...", "Remaster or PlayStation: pick one with two pictures.", act_look),
    };
    case PG_GAME: return {
        T("Pause while menu is open", "Off = the game keeps running behind the menu.", &g_pause, on_pause),
        A("One frame forward", "Plays exactly 1 frame and pauses again.", act_step),
        V("Slow motion", "Game speed. Below 100% the sound stutters.", &g_slow, 25, 100, 25, "%d%%", on_slow),
        T("Turbo (fast forward)", "Fast-forwards the game. Holding Tab works too.", &g_turbo, on_turbo),
        V("Savestate slot", "Which slot the rows below use.", &g_slot, 0, 9, 1, "%d"),
        A("Save to slot", "Saves the game exactly as it is now.", act_state_save),
        A("Load from slot", "Goes back to the saved moment.", act_state_load),
        T("Live info on screen", "Shows speed, lap, place and position while you play.", &g_hud),
        A("All cheats off", "Puts everything back to normal.", act_all_off),
        T("Straight to the main menu", "Skips the opening when you start the game.", &direct::on, on_pref),
    };
    default: break;
    }
    std::vector<Row> r = {
        T("16-bit numbers", "Off = 8 bits (0 to 255). On = 16 bits (0 to 65535).", &g_search_wide, on_wide),
        V("Value", "Type a number with the number keys, or use left/right.", &g_search_value, 0, 65535, 1, "%d"),
        A("New search", "Starts over and records all memory.", search_new),
        A("Filter: equal to value", "Keeps only addresses with exactly this value.", act_eq),
        A("Filter: changed", "Different from the previous step.", act_changed),
        A("Filter: unchanged", "The same as in the previous step.", act_same),
        A("Filter: went up", "Higher than in the previous step.", act_up),
        A("Filter: went down", "Lower than in the previous step.", act_down),
    };
    for (const Frozen &f : g_frozen)
        r.push_back({"", "Frozen. Left/right changes the value, Enter releases it.", HIT, nullptr, 0, 0, 0, "", nullptr, f.off});
    int n = 0;
    for (uint32_t o : g_hits) {
        if (frozen_index(o) >= 0) continue;
        if (n++ >= 40) break;
        r.push_back({"", "Enter freezes this value. Left/right changes it.", HIT, nullptr, 0, 0, 0, "", nullptr, o});
    }
    return r;
}

void adjust(const Row &r, int dir) {
    if (r.kind == TOGGLE) { *r.val = dir > 0; if (r.act) r.act(); }
    else if (r.kind == VALUE) {
        int hi = r.hi;
        if (r.val == &g_search_value && !g_search_wide) hi = 255;
        if (r.names) *r.val = (*r.val + dir + hi + 1) % (hi + 1);       // woorden lopen rond
        else *r.val = std::clamp(*r.val + dir * r.step, r.lo, hi);
        if (r.act) r.act();
    } else if (r.kind == HIT) {
        const int fi = frozen_index(r.off);
        const int wide = fi >= 0 ? g_frozen[fi].wide : g_search_wide;
        const int v = std::clamp(ram_value(r.off, wide) + dir, 0, wide ? 0xFFFF : 0xFF);
        ram_store(r.off, wide, v);
        if (fi >= 0) g_frozen[fi].value = v;
    }
}
void accept(const Row &r) {
    if (r.kind != HIT) logline("kies: %s%s", r.label, r.kind == TOGGLE ? (*r.val ? " -> uit" : " -> aan") : "");
    if (r.kind == TOGGLE) { *r.val = !*r.val; if (r.act) r.act(); }
    else if (r.kind == ACTION && r.act) r.act();
    else if (r.kind == HIT) {
        const int fi = frozen_index(r.off);
        if (fi >= 0) { g_frozen.erase(g_frozen.begin() + fi); say("Released."); }
        else if (g_frozen.size() >= 16) say("16 values at most.");
        else { g_frozen.push_back({r.off, g_search_wide, ram_value(r.off, g_search_wide)}); say("Frozen!"); }
    }
}

enum Nav { N_UP, N_DOWN, N_LEFT, N_RIGHT, N_OK, N_BACK, N_PREV, N_NEXT };
void navigate(Nav n) {
    const std::vector<Row> r = rows();
    const int count = (int)r.size();
    g_row = std::clamp(g_row, 0, count - 1);
    switch (n) {
    case N_UP:    g_row = (g_row + count - 1) % count; break;
    case N_DOWN:  g_row = (g_row + 1) % count; break;
    case N_LEFT:  adjust(r[g_row], -1); break;
    case N_RIGHT: adjust(r[g_row], +1); break;
    case N_OK:    accept(r[g_row]); break;
    case N_BACK:  set_open(false); break;
    case N_PREV:  g_page = (g_page + kPageCount - 1) % kPageCount; g_row = g_scroll = 0; break;
    case N_NEXT:  g_page = (g_page + 1) % kPageCount; g_row = g_scroll = 0; break;
    }
    const int now = (int)rows().size();     // een actie kan de lijst korter maken
    g_row = std::clamp(g_row, 0, now - 1);
    if (g_row < g_scroll) g_scroll = g_row;
    if (g_row >= g_scroll + kVisible) g_scroll = g_row - kVisible + 1;
    g_scroll = std::clamp(g_scroll, 0, std::max(0, now - kVisible));
    if (g_open && n != N_BACK) read_live();
}

// ---------------------------------------------------------------------------
// Breedbeeld
//
// De engine kan het spel zelf breder tekenen ("native-wide"). Het spel gooit
// alleen alles weg wat buiten 0..320 valt, met grenzen die in het scratchpad
// staan, en tekent de lucht precies 320 breed. Beide maken we hier breder,
// vlak voor de lucht van elke race-camera getekend wordt (0x8004A0DC).
// ---------------------------------------------------------------------------
constexpr uint32_t kSkyFunc   = 0x8004A0DCu;
constexpr uint32_t kSkyRaceRa = 0x80049F3Cu;   // aangeroepen vanuit de race
constexpr uint32_t kClipLeft  = 0x1F80003Cu, kClipRight = 0x1F80003Eu, kClipBottom = 0x1F800042u;
constexpr uint32_t kSkyPool   = 0x1F800034u;
constexpr uint32_t kSkyMap    = 0x8013724Cu;   // 20 tegels per rij, 3 bytes per tegel
constexpr int      kSkySlots  = 4, kSkyTiles = 60;

unsigned g_sky_calls = 0, g_sky_extra = 0;
uint32_t g_sky_mem = 0;
int      g_sky_slot = 0;

int wide_scene() { return g_wide && g_wide_stamp && g_frames - g_wide_stamp <= 8; }

void sky_tile(uint32_t ot, uint32_t prim, uint8_t code, int x, int y, int col, int row, uint32_t cluts) {
    uint8_t u, v;
    uint16_t clut;
    if (row < 0)         { u = 0;    v = 0; clut = rh(cluts); }
    else if (row >= 141) { u = 0x20; v = 0; clut = rh(cluts + 2); }
    else {
        const uint32_t t = kSkyMap + (uint32_t)(row + col) * 3u;
        u = rb(t); v = rb(t + 1); clut = (uint16_t)(rb(t + 2) + 31680);
    }
    const uint32_t shade = rb(0x1F8000C3u);
    ww(prim + 4,  (uint32_t)code << 24 | shade << 16 | shade << 8 | shade);
    ww(prim + 8,  (uint32_t)(uint16_t)y << 16 | (uint16_t)x);
    ww(prim + 12, (uint32_t)clut << 16 | (uint32_t)v << 8 | u);
    ww(prim + 16, 0x00200020u);
    const uint32_t head = rw(ot);
    ww(prim, 0x04000000u | (head & 0xFFFFFFu));
    ww(ot, (head & 0xFF000000u) | (prim & 0xFFFFFFu));
}

// Menu's, laadschermen en titel gebruiken dezelfde tegelfunctie, maar dan recht
// van voren: 20 x 8 tegels van 32 x 32. Daar leggen we links en rechts tegels
// naast. Herhaalt het patroon zich, dan loopt het door; bij de twee schermen
// met een kleurverloop rekken we de buitenste kolom uit. Onbekende plaatjes
// (een aardbol bijvoorbeeld) blijven gewoon 4:3.
constexpr uint32_t kSkyMenuRa = 0x8004A0CCu;
constexpr uint32_t kMapVersus = 0xFDC26345u, kMapGrandPrix = 0xEF75BDA5u;
unsigned g_menu_tiles = 0;
uint32_t g_menu_map = 0;
int      g_menu_period = 0;                 // >0 herhaling, 0 onbekend, -1 -2 kleurverloop

void menu_classify() {
    uint8_t m[480];
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < 480; ++i) {
        m[i] = rb(kSkyMap + i);
        if ((i / 3) % 20 != 10) h = (h ^ m[i]) * 16777619u;    // kolom 10 passen we zelf aan
    }
    if (h == g_menu_map) return;
    g_menu_map = h;
    g_menu_period = h == kMapVersus ? -1 : h == kMapGrandPrix ? -2 : 0;
    for (int p = 1; p <= 5 && !g_menu_period; ++p) {
        bool same = true;
        for (int r = 0; r < 8 && same; ++r)
            for (int c = 0; c + p < 10 && same; ++c)
                same = !std::memcmp(m + (r * 20 + c) * 3, m + (r * 20 + c + p) * 3, 3);
        if (same) g_menu_period = p;
    }
    logline("menu-achtergrond %08X herhaling=%d", h, g_menu_period);
}
int menu_hook(const uint32_t *gpr) {
    g_menu_tiles = 0;
    if (!g_wide || !g_menu_wide || !g_sky_mem || rb(0x1F800218u) == 0) return 0;
    const int sx = rh(0x1F800214u), sy = rh(0x1F800216u);
    const int col0 = (int)rw(0x1F80020Cu), row0 = (int)rw(0x1F800210u);
    if (sx > 31 || sy > 31 || col0 < 0 || col0 > 40) return 0;
    menu_classify();
    if (!g_menu_period) return 0;
    g_wide_stamp = g_frames;
    const int m = psx_mod_widescreen_view_x_margin();
    if (m <= 0 || m > 400) return 0;
    const bool still = col0 == 0 && sx == 0;
    if (g_menu_period < 0 && still)          // kolom 10 ligt nu in beeld: zelfde kleur als 9
        for (uint32_t r = 0; r < 8; ++r)
            for (uint32_t k = 0; k < 3; ++k) {
                const uint8_t v = rb(kSkyMap + (r * 20u + (g_menu_period == -1 ? 9u : 8u)) * 3u + k);
                if (rb(kSkyMap + (r * 20u + 10u) * 3u + k) != v) wb(kSkyMap + (r * 20u + 10u) * 3u + k, v);
            }
    const uint32_t ot = gpr[4], cluts = gpr[7];
    uint32_t prim = g_sky_mem + (uint32_t)g_sky_slot * kSkyTiles * 20u;
    g_sky_slot = (g_sky_slot + 1) % kSkySlots;
    int used = 0;
    for (int r = 0; r < 10; ++r) {
        const int y = r * 32 - sy;
        if (y >= 240) break;
        for (int c = -((m + 31) / 32); c * 32 - sx < 320 + m; ++c) {
            if (c >= 0 && c <= 10) continue;
            const int x = c * 32 - sx;
            if (x + 32 <= -m || used >= kSkyTiles) continue;
            int col = ((col0 + c) % 20 + 20) % 20;
            if (still && g_menu_period > 0)       col = (c % g_menu_period + g_menu_period) % g_menu_period;
            else if (still && g_menu_period == -1) col = c < 0 ? 0 : 9;
            else if (still)                        col = c < 0 ? 1 : 8;
            sky_tile(ot, prim, 0x64, x, y, col, row0 + r * 20, cluts);
            prim += 20; ++used;
        }
    }
    g_menu_tiles = (unsigned)used;
    return 0;
}

// Geeft altijd 0 terug: daarna draait de gewone functie van het spel.
int sky_hook(CPUState *cpu) {
    const uint32_t *gpr = reinterpret_cast<const uint32_t *>(cpu);   // CPUState begint met $0..$31
    if (gpr[31] == kSkyMenuRa) return menu_hook(gpr);
    if (gpr[31] != kSkyRaceRa) return 0;
    smooth::note_sky(gpr[7], rb(0x1F800218u) != 0 || rb(0x80160FE8u) == 0x0B);
    ++g_sky_calls;
    // Het spel gebruikt 319 als breedte (zie fix_view_sizes), de spiegel is 200.
    const int right = (int16_t)rh(kClipRight);
    if (!g_wide || (int16_t)rh(kClipLeft) != 0 || right < 319 || right > 320) return 0;
    g_wide_stamp = g_race_stamp = g_frames;
    const int m = psx_mod_widescreen_view_x_margin();
    if (m <= 0 || m > 400) return 0;
    const int bottom = (int16_t)rh(kClipBottom);
    const int spare = smooth_on() ? 48 : 24;              // in een bocht schuift er in een tussenbeeld iets van opzij in beeld
    wh(kClipLeft,  (uint16_t)(-(m + spare)));
    wh(kClipRight, (uint16_t)(320 + m + spare));
    if (!g_sky_mem) return 0;

    const uint32_t ot = gpr[4], cluts = gpr[7];
    const int sx = rh(0x1F800214u), sy = rh(0x1F800216u);
    const int col0 = (int)rw(0x1F80020Cu), row0 = (int)rw(0x1F800210u);
    if (sx > 31 || sy > 31 || col0 < 0 || col0 > 40) return 0;
    const bool plain = rb(0x1F800218u) != 0 || rb(0x80160FE8u) == 0x0B;
    uint8_t code = rb(rw(kSkyPool) + 7);
    if ((code & 0xFCu) != 0x64u) code = 0x64;
    uint32_t prim = g_sky_mem + (uint32_t)g_sky_slot * kSkyTiles * 20u;
    g_sky_slot = (g_sky_slot + 1) % kSkySlots;
    int used = 0;
    for (int r = 0; r < 9; ++r) {
        const int y = r * 32 - sy;
        if (y >= bottom) break;
        const int row = (plain ? 0 : 0x3C) + row0 + r * 20;
        for (int c = -((m + 31) / 32); c * 32 - sx < 320 + m; ++c) {
            if (c >= 0 && c <= 10) continue;                 // die tekent het spel zelf
            const int x = c * 32 - sx;
            if (x + 32 <= -m || used >= kSkyTiles) continue;
            sky_tile(ot, prim, code, x, y, ((col0 + c) % 20 + 20) % 20, row, cluts);
            prim += 20; ++used;
        }
    }
    g_sky_extra = (unsigned)used;
    return 0;
}

// Het spel tekent 319 kolommen. Op 4:3 valt die lege laatste kolom niet op,
// in breedbeeld wordt het een zwarte streep. De tabel met schermindelingen
// staat op 0x8009D920: 7 indelingen van 3 vlakken (x, y, breedte, hoogte).
void fix_view_sizes() {
    if (rw(kSkyFunc) != 0x3C021F80u || rw(0x8009D920u) != 0) return;   // ander programmadeel geladen
    for (uint32_t i = 0; i < 21; ++i) {
        const uint32_t r = 0x8009D920u + i * 8u;
        if (rh(r) == 0 && rh(r + 4) == 319 && rh(r + 6) <= 240) wh(r + 4, 320);
    }
}

// Tellers links, ronde/tijd/kaart rechts: naar de randen van het brede beeld.
// Draait net voor het spel de complete lijst naar de grafische chip stuurt.
constexpr uint32_t kDrawFunc = 0x800150F0u;
unsigned g_hud_tags = 0;
namespace seams { int on = 1; }                            // vlakken die op een PlayStation-scherm plat lijken toch tekenen
#include "far.h"
#include "smooth.h"
extern "C" uint8_t *memory_get_ram_ptr(void);

// Laat het spel een functie doen zonder dat er speltijd verstrijkt.
uint32_t free_call(CPUState *cpu, uint32_t fn, uint32_t a0) {
    const uint32_t *g = reinterpret_cast<const uint32_t *>(cpu);
    return psx_mod_call_guest_uncharged(cpu, fn, g[31], a0, g[5], g[6], g[7], 0, nullptr);
}
// De gewone functie van het spel, vanuit onze eigen haak op die functie.
bool g_inner = false;
void original(CPUState *cpu, uint32_t fn) {
    g_inner = true;
    const uint32_t v0 = free_call(cpu, fn, reinterpret_cast<const uint32_t *>(cpu)[4]);
    g_inner = false;
    reinterpret_cast<uint32_t *>(cpu)[2] = v0;
}
bool inner() { const bool b = g_inner; g_inner = false; return b; }   // eenmalig: dit is onze eigen oproep

int track_mark();
int track_hook(CPUState *cpu) {
    if (inner()) return 0;
    track_mark();
    if (far_view::track(reinterpret_cast<const uint32_t *>(cpu)[4], [cpu](uint32_t fn, uint32_t a) { free_call(cpu, fn, a); })) return 1;
    original(cpu, far_view::kTrackDraw);
    return 1;
}
int see_hook(CPUState *cpu) {
    if (inner()) return 0;
    original(cpu, far_view::kObjSee);
    far_view::see_objects();
    return 1;
}
int pose_hook(CPUState *cpu) {
    if (inner()) return 0;
    original(cpu, far_view::kObjPose);
    far_view::draw_objects([cpu](uint32_t fn, uint32_t a) { free_call(cpu, fn, a); });
    return 1;
}
// Zwaar tekenwerk: gratis, zodat elk beeld op tijd klaar is.
template <uint32_t Fn> int free_hook(CPUState *cpu) {
    if (inner()) return 0;
    track_mark();
    original(cpu, Fn);
    return 1;
}
bool smooth_allowed();
template <uint32_t Fn> int race_hook(CPUState *) { smooth::race_start(Fn, smooth_allowed()); return 0; }
int loop_hook(CPUState *)  { smooth::loop_head(); return 0; }
int view_hook(CPUState *cpu) {
    if (inner()) return 0;
    smooth::view_ready(cpu, reinterpret_cast<const uint32_t *>(cpu)[4]);
    original(cpu, smooth::kView);
    return 1;
}
int skip_hook(CPUState *)  { return smooth::skip() ? 1 : 0; }
bool smooth_on() { return smooth::trials() > 0; }
int tasks_hook(CPUState *) { return smooth::tasks_skip() ? 1 : 0; }
int puff_hook(CPUState *cpu) { smooth::mark(smooth::PUFF, reinterpret_cast<const uint32_t *>(cpu)[4]); return 0; }
int thing_hook(CPUState *cpu) {                           // na de aanpassingen van Cool Stuff: dit is de echte stand
    const int r = fun::draw_hook(cpu);
    smooth::mark(smooth::THING, reinterpret_cast<const uint32_t *>(cpu)[4]);
    return r;
}
int track_mark() { smooth::mark(smooth::STILL, 0); return 0; }
int vsync_hook(CPUState *cpu) {
    uint32_t *g = reinterpret_cast<uint32_t *>(cpu);
    if (g[31] == smooth::kPaceRa && g[4] == 3u) g[4] = smooth::pace();
    return 0;
}
int vwait_hook(CPUState *cpu) {
    if (smooth::patient > 0) { --smooth::patient; reinterpret_cast<uint32_t *>(cpu)[5] = 64u; }
    return 0;
}
// De verre lijst hangt net na de lucht, voor het eerste vlak.
void link_far_view() {
    uint32_t a = (0x80103B4Cu + (rh(0x80131B34u) & 1u) * 0x2C3B0u + 28u) & 0xFFFFFFu, last = 0;
    for (int n = 0; n < 60000 && a != 0xFFFFFFu && !(a & 3u); ++n) {
        const uint32_t p = 0x80000000u | a, tag = rw(p);
        if (tag >> 24) {
            const uint32_t op = rb(p + 7);
            if (op >= 0x20u && op < 0x40u) { if (last) far_view::link(0x80000000u | last); return; }
        }
        last = a;
        a = tag & 0xFFFFFFu;
    }
}
// De bewaker: leest de tekenlijsten na voor ze naar de tekenchip gaan. Het spel zelf maakt nooit
// pakketjes langer dan 9 woorden en zet nooit een kopieer- of vulopdracht in deze lijsten. Vinden
// we dat toch, of loopt de lijst rond, dan is er iets mis met onze extra's: beeld overslaan en uit.
unsigned g_guard_hits = 0;
uint32_t g_guard_recent[3] = {};
bool list_sane(uint32_t head) {
    uint32_t a = head;
    for (int n = 0; n < 60000; ++n) {
        if (a & 3u) return false;
        const uint32_t p = 0x80000000u | a, tag = rw(p), words = tag >> 24;
        if (words) {
            const uint32_t op = rw(p + 4) >> 24;
            if (words > 16u || op == 0x02u || (op >= 0x80u && op < 0xE1u)) return false;
        }
        a = tag & 0xFFFFFFu;
        if (a == 0xFFFFFFu) return true;
    }
    return false;                                         // rondje
}
void guard_lists() {
    if (!in_race() && !far_view::last_cells && !smooth::images) return;
    static uint32_t last_race = 0;
    if (in_race()) last_race = g_frames;
    if (g_frames - last_race > 500u) return;              // alleen in en net na een race
    const uint32_t base = 0x80103B4Cu + (rh(0x80131B34u) & 1u) * 0x2C3B0u;
    for (uint32_t off : {28u, 60u}) {
        if (list_sane((base + off) & 0xFFFFFFu)) continue;
        ww(base + off, 0x00FFFFFFu);
        ++g_guard_hits;
        // Een keer kan net na het laden van een save state. Vaker: onze extra's uit tot het spel herstart.
        uint32_t (&recent)[3] = g_guard_recent;
        recent[0] = recent[1]; recent[1] = recent[2]; recent[2] = g_frames ? g_frames : 1u;
        const bool often = recent[0] && g_frames - recent[0] < 500u;
        logline("BEWAKER: kapotte tekenlijst (%u), beeld overgeslagen%s", off, often ? "; ver zicht en vloeiend uit" : "");
        if (often) { far_view::range = 0; far_view::forget(); smooth::on = 0; recent[0] = recent[1] = recent[2] = 0; }
    }
}
int hud_hook(CPUState *) {
    const uint64_t t0 = SDL_GetTicksNS();
    link_far_view();
    if (far_view::mem) psx_mod_set_host_gpu_draw_range(0, far_view::mem, far_view::kSlot * 2u);   // kost het spel geen rekentijd
    if (const uint8_t *ram = memory_get_ram_ptr()) smooth::show(ram);
    guard_lists();
    smooth::cost_lists += ((float)(SDL_GetTicksNS() - t0) * 1e-6f - smooth::cost_lists) * 0.05f;
    if (!wide_scene() || !g_race_stamp || g_frames - g_race_stamp > 8) return 0;
    const int mw = rh(0x8013A3ACu), mh = rh(0x8013A3AEu);               // hoofdcamera
    if (mw < 319 || mw > 320 || mh != 160) return 0;                    // alleen de gewone race
    uint32_t a = rw(0x80103B4Cu + (rh(0x80131B34u) & 1u) * 0x2C3B0u + 60u) & 0xFFFFFFu;
    // Eerst alles verzamelen, dan pas schuiven.
    struct Piece { uint32_t p; int x0, y0, x1, y1, edge; bool hud; };
    static Piece pc[300];
    int np = 0;
    for (int n = 0; n < 300 && a != 0xFFFFFFu && (a < 0x200000u || a >= 0xC00000u) && !(a & 3u); ++n) {
        const uint32_t p = 0x80000000u | a, tag = rw(p);
        a = tag & 0xFFFFFFu;
        if (!(tag >> 24)) continue;
        const uint32_t op = rb(p + 7);
        int x0, x1, y0, y1;
        bool hud = false;
        if ((op & 0xE0u) == 0x20u) {                                    // vlak (3 of 4 hoeken)
            const int nv = (op & 8u) ? 4 : 3, step = 1 + ((op & 0x10u) ? 1 : 0) + ((op & 4u) ? 1 : 0);
            if ((tag >> 24) < (uint32_t)(nv * step)) continue;
            x0 = x1 = (int16_t)rh(p + 8); y0 = y1 = (int16_t)rh(p + 10);
            for (int v = 1; v < nv; ++v) {
                const uint32_t q = p + 8 + (uint32_t)(v * step) * 4u;
                const int x = (int16_t)rh(q), y = (int16_t)rh(q + 2);
                x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
            hud = (op & 0xFCu) == 0x2Cu;                                // vlak met plaatje
        } else if ((op & 0xE0u) == 0x60u) {                             // rechthoek
            x0 = (int16_t)rh(p + 8); y0 = (int16_t)rh(p + 10);
            const uint32_t sz = op & 0x18u, wh_at = p + ((op & 4u) ? 16u : 12u);
            const int w = sz == 0 ? rh(wh_at) : sz == 8 ? 1 : sz == 16 ? 8 : 16;
            const int h = sz == 0 ? rh(wh_at + 2) : w;
            x1 = x0 + w; y1 = y0 + h;
            hud = (op & 0xFCu) == 0x64u;                                // cijfers van de tijd
        } else continue;
        if (np >= 300) break;
        int edge = 0;
        if (hud) {
            if ((x1 <= 118 && y1 <= 64) || (x1 <= 48 && y0 >= 124 && y1 <= 160)) edge = -1;
            else if (x0 >= 226 && (y1 <= 56 || y0 >= 136))                        edge = 1;
        }
        pc[np++] = {p, x0, y0, x1, y1, edge, hud};
    }
    // Het portret linksboven hoort bij de race-HUD. Op het eindscherm is het weg:
    // dan staan daar de tijden, en die horen samen in het midden te blijven.
    bool hud = false;
    for (int i = 0; i < np; ++i)
        hud |= pc[i].hud && pc[i].x0 <= 8 && pc[i].x1 >= 32 && pc[i].x1 <= 48 && pc[i].y0 <= 24 && pc[i].y1 >= 48 && pc[i].y1 <= 64;
    for (int i = 0; i < np; ++i)
        if (!hud && pc[i].y1 <= 136) pc[i].edge = 0;
    unsigned tags = 0;
    for (int i = 0; i < np; ++i) {
        if (!pc[i].hud) continue;
        psx_mod_anchor_hud_primitive(pc[i].p, pc[i].edge);
        ++tags;
    }
    g_hud_tags = tags;
    return 0;
}

// ---------------------------------------------------------------------------
// Instellingen, HD-texturen en 60 beelden
// ---------------------------------------------------------------------------
std::string exe_path(const char *tail) {
    const char *b = SDL_GetBasePath();
    return std::string(b ? b : "") + tail;
}
struct LightPref { const char *key; int *val, lo, hi, def; };
const LightPref kLightPrefs[] = {
    {"pbr", &light::pbr, 0, 1, 0}, {"sfeer", &light::mood, 0, 3, 0}, {"bloom", &light::bloom, 0, 1, 0}, {"gloed", &light::glow, 0, 300, 100},
    {"lampen", &light::emissive, 0, 400, 100}, {"zon", &light::sun, 0, 200, 100}, {"schaduwkant", &light::ambient, 20, 200, 100},
    {"rand", &light::rim, 0, 300, 100}, {"relief", &light::relief, 0, 300, 100}, {"glans", &light::gloss, 0, 100, 30},
    {"spiegel", &light::mirror, 0, 300, 100}, {"film", &light::grade, 0, 100, 50},
    {"ssao", &light::ssao, 0, 1, 1}, {"mist", &light::fog, 0, 1, 1}, {"vervaging", &light::blur, 0, 1, 1},
    {"ssao_sterkte", &light::ssao_amt, 25, 150, 100}, {"mist_sterkte", &light::fog_amt, 25, 125, 100},
    {"mist_afstand", &light::fog_far, 40, 200, 100}, {"vervaging_sterkte", &light::blur_amt, 25, 200, 100},
};
void act_light_reset() {
    for (const LightPref &p : kLightPrefs) *p.val = p.def;
    prefs_save();
    say("Light settings are back to default.");
}
void prefs_load() {
    if (FILE *f = open_utf8(exe_path("debug_menu.ini").c_str(), "r")) {
        char k[32]; int v;
        while (std::fscanf(f, " %31[a-z0-9_] = %d", k, &v) == 2) {
            if (!std::strcmp(k, "hd"))         g_hd = v != 0;
            if (!std::strcmp(k, "menu_breed")) g_menu_wide = v != 0;
            if (!std::strcmp(k, "hz60"))       g_hz60 = v != 0;
            if (!std::strcmp(k, "kieren"))     seams::on = v != 0;
            if (!std::strcmp(k, "randen"))     g_aa = v != 0;
            if (!std::strcmp(k, "direct"))     direct::on = v != 0;
            if (!std::strcmp(k, "stijl"))      g_look = std::clamp(v, 0, 2);
            if (!std::strcmp(k, "stijl_vraag")) g_look_ask = v != 0;
            if (!std::strcmp(k, "stijl_scherpte")) g_look_ir = std::clamp(v, -1, 8);
            if (!std::strcmp(k, "vloeiend"))   smooth::on = v != 0;
            if (!std::strcmp(k, "snelheid"))     smooth::speed = std::clamp(v, 0, 1);
            if (!std::strcmp(k, "zicht"))      far_view::range = std::clamp(v, 0, 2);
            if (!std::strcmp(k, "hd_later"))   g_setup_later = v != 0;
            if (!std::strcmp(k, "geluid_eerst")) g_auto_perf = v != 0;
            for (const LightPref &p : kLightPrefs) if (!std::strcmp(k, p.key)) *p.val = std::clamp(v, p.lo, p.hi);
        }
        std::fclose(f);
    }
}
void prefs_save() {
    if (FILE *f = open_utf8(exe_path("debug_menu.ini").c_str(), "w")) {
        std::fprintf(f, "hd = %d\nmenu_breed = %d\nhz60 = %d\ngeluid_eerst = %d\nhd_later = %d\nkieren = %d\nvloeiend = %d\nsnelheid = %d\nzicht = %d\nranden = %d\ndirect = %d\nstijl = %d\nstijl_vraag = %d\nstijl_scherpte = %d\n", g_hd, g_menu_wide, g_hz60, g_auto_perf, g_setup_later, seams::on, smooth::on, smooth::speed, far_view::range, g_aa, direct::on, g_look, g_look_ask, g_look_ir);
        for (const LightPref &p : kLightPrefs) std::fprintf(f, "%s = %d\n", p.key, *p.val);
        std::fclose(f);
    }
}
// Gladde randen aan of uit. De motor aanspreken wacht op de tekenthread, dus
// alleen bij een verandering, en een keer later kijken of de videokaart meedoet.
std::atomic<int> g_gpu_known{0};                          // de naam van de videokaart, voor het logboek
char g_gpu_name[160] = "";
void gpu_name() {
    if (g_gpu_known) return;
    const auto get = (const unsigned char *(*)(unsigned))SDL_GL_GetProcAddress("glGetString");
    const unsigned char *who = get ? get(0x1F01u) : nullptr;
    std::snprintf(g_gpu_name, sizeof g_gpu_name, "%s", who ? (const char *)who : "onbekend");
    g_gpu_known = 1;
}
void aa_frame() {
    static int last = -1, wait = 0;
    const int want = g_aa && !smooth::aa_off;             // op een trage pc gaat het tempo voor
    if (want != last) { last = want; gl_renderer_set_line_aa(want); wait = want ? 300 : 0; }
    if (wait && !--wait) { const int r = gl_renderer_line_aa(); logline("gladde randen: %s", r == 1 ? "aan" : r < 0 ? "GEWEIGERD door de videokaart" : "uit"); }
}
char g_hd_error[256] = "";
void on_perf();
void hd_apply() {
    g_hd_error[0] = 0;
    const std::string root = exe_path("mods/texture-packs/SLES-00766");
    std::error_code ec;
    if (g_hd && std::filesystem::is_directory(std::filesystem::u8path(root + "/replacements"), ec))
        gpu_hd_textures_configure(root.c_str(), 1, 0, g_hd_error, sizeof g_hd_error);
    else
        gpu_hd_textures_configure("", 0, 0, g_hd_error, sizeof g_hd_error);
}
// REMASTER OF PLAYSTATION: alle beeldknoppen in een keer goed zetten. Het spel
// zelf (snelheid, vloeiend rijden, zicht) blijft zoals het stond.
void look_live() {                          // wat de motor niet zelf bewaart
    const bool ps1 = g_look == 2;
    g_wide = !ps1; g_xbr = !ps1;
    on_wide_screen(); on_xbr();
    gte_geometry_correction_set(!ps1); gpu_texture_correction_set(!ps1);
}
void set_look(int k) {
    const bool ps1 = k == 2, was = g_look == 2;
    sync_image_rows();
    if (ps1 && !was) g_look_ir = g_auto_res ? 0 : g_scale_ir;        // onthouden voor de weg terug
    g_look = k;
    light::pbr = light::bloom = light::ssao = light::fog = light::blur = !ps1;
    if (ps1) light::filter = light::wire = 0;
    g_hd = g_aa = !ps1;
    look_live();
    hd_apply();
    if (ps1) { g_auto_res = 0; g_scale_ir = 1; on_ir(); }
    else if (was) { g_auto_res = g_look_ir == 0; g_scale_ir = g_look_ir > 0 ? g_look_ir : 4; on_ir(); }
    on_perf();                              // bewaart ook
    smooth_retry();
    logline("beeld gekozen: %s", ps1 ? "PlayStation" : "remaster");
}
void on_hd() {
    prefs_save();
    hd_apply();
    say(g_hd ? "HD textures on. You will see them after the next loading screen." : "HD textures off.");
}

// De Europese versie draait op 50 Hz. Zet je de videostand op NTSC, dan volgt de
// engine vanzelf met 59,94 Hz; het geluid houdt zijn toonhoogte. PutDispEnv zet
// het beeld op PAL 24 lijnen lager, dat halen we er dan af.
constexpr uint32_t kVideoMode  = 0x800B98B0u;   // libetc: 0 = NTSC, 1 = PAL
constexpr uint32_t kDispCache  = 0x800B2F0Cu;   // vorige isinter/isrgb24
constexpr uint32_t kPutDispEnv = 0x80089314u;
int disp_hook(CPUState *cpu) {
    const uint32_t env = reinterpret_cast<const uint32_t *>(cpu)[4];
    if ((env >> 24) != 0x80u || rw(kVideoMode) > 1u) return 0;
    const uint32_t mode = g_hz60 ? 0u : 1u;
    if (rw(kVideoMode) != mode) {
        ww(kVideoMode, mode);
        ww(kDispCache, 0xFFFFFFFFu);             // laat het spel alles opnieuw instellen
        logline("videostand: %s", g_hz60 ? "60 Hz" : "50 Hz");
    }
    const uint16_t y = rh(env + 10u);
    if (g_hz60 && y == 24)                     wh(env + 10u, 0);
    if (!g_hz60 && y == 0 && rh(env + 4u))     wh(env + 10u, 24);
    return 0;
}

bool g_look_due = false;                    // het gekozen beeld nog toepassen na het opstarten
void wide_activate() {
    prefs_load();
    hd_apply();
    g_wide = g_look != 2;
    g_look_due = true;
    g_wide_stamp = 0;
    g_sky_mem = psx_mod_alloc_gpu_dma_memory(kSkySlots * kSkyTiles * 20u, 16u);
    far_view::mem = psx_mod_gpu_seam_arena(far_view::kSlot * 2u + smooth::kSlot * 2u);
    smooth::mem = far_view::mem ? far_view::mem + far_view::kSlot * 2u : 0;
    smooth::building = false; smooth::fresh_start();
    direct::power_on();
    psx_mod_set_fixed_display_aspect(g_wide ? 16 : 4, g_wide ? 9 : 3);
    psx_mod_set_world_scene_predicate(wide_scene);   // alleen schermen die we echt vullen
}

// ---------------------------------------------------------------------------
// Foto's van het spelbeeld (met geheugenkopie, om fouten te kunnen zoeken)
// ---------------------------------------------------------------------------
bool g_shot_ram = false, g_shot_draw = false;
unsigned g_hd_tick = 0;
int  g_shot_first = 1, g_shot_count = 0, g_race_frames = 0, g_auto_taken = 0;

std::string shot_path(const char *ext) {
    if (!g_host || !g_host->assets_dir) return {};
    const std::string dir = std::string(g_host->assets_dir) + "/../fotos";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    char name[48];
    std::snprintf(name, sizeof name, "/foto_%02d.%s", g_shot_first + std::max(g_shot_count - 1, 0), ext);
    return dir + name;
}
void shot_request(const char *why) {
    if (g_shot_ram || g_shot_draw || g_shot_count >= 40) return;
    ++g_shot_count;
    g_shot_ram = true;
    logline("foto %d (%s)", g_shot_count, why);
}
void shot_dump_ram() {
    g_shot_ram = false;
    g_shot_draw = true;
    if (FILE *f = open_utf8(shot_path("ram").c_str(), "wb")) {
        const std::vector<uint8_t> m = read_ram();
        std::fwrite(m.data(), 1, m.size(), f);
        uint8_t sp[1024];
        for (uint32_t i = 0; i < sizeof sp; ++i) sp[i] = rb(0x1F800000u + i);
        std::fwrite(sp, 1, sizeof sp, f);
        std::fclose(f);
    }
}
bool g_shot_toast = false;            // melding laten zien vanuit het spel zelf
void shot_grab(int w, int h) {
    g_shot_draw = false;
    using GetInt = void (*)(unsigned, int *);
    using Bind = void (*)(unsigned, unsigned);
    using Store = void (*)(unsigned, int);
    using Read = void (*)(int, int, int, int, unsigned, unsigned, void *);
    const auto get   = (GetInt)SDL_GL_GetProcAddress("glGetIntegerv");
    const auto bind  = (Bind)SDL_GL_GetProcAddress("glBindFramebuffer");
    const auto bbuf  = (Bind)SDL_GL_GetProcAddress("glBindBuffer");
    const auto store = (Store)SDL_GL_GetProcAddress("glPixelStorei");
    const auto read  = (Read)SDL_GL_GetProcAddress("glReadPixels");
    if (!get || !bind || !bbuf || !store || !read || w < 16 || h < 16 || w > 8192 || h > 8192) return;
    int rfb = 0, dfb = 0, pbo = 0, align = 4, rowlen = 0;
    get(0x8CAA, &rfb); get(0x8CA6, &dfb); get(0x88ED, &pbo); get(0x0D05, &align); get(0x0D02, &rowlen);
    std::vector<uint8_t> px((size_t)w * h * 3);
    bind(0x8CA8, (unsigned)dfb);
    bbuf(0x88EB, 0);
    store(0x0D05, 1); store(0x0D02, 0);
    read(0, 0, w, h, 0x1907, 0x1401, px.data());
    store(0x0D05, align); store(0x0D02, rowlen);
    bbuf(0x88EB, (unsigned)pbo);
    bind(0x8CA8, (unsigned)rfb);
    stbi_flip_vertically_on_write(1);
    const int ok = stbi_write_jpg(shot_path("jpg").c_str(), w, h, 3, px.data(), 90);
    stbi_flip_vertically_on_write(0);
    logline("foto %d opgeslagen=%d (%dx%d)", g_shot_count, ok, w, h);
}

// ---------------------------------------------------------------------------
// Wachten op het scherm
//
// VSync van PsyQ telt in een lus een teller op de stapel af tot het volgende beeld komt. Dat zijn
// tienduizenden rondjes per beeld, en op een laptop was dat 10 van de 20 ms. De motor kan zo'n lus
// overslaan tot vlak voor de volgende gebeurtenis (docs/config_schema.md, idle_skip_store_counters).
// Nagekeken: v_wait op 0x80090948 is dezelfde als het voorbeeld daar. De lus stopt alleen als de
// beeldteller (0x800B98FC, opgehoogd door de VBlank-interrupt) ver genoeg is, of als de teller op
// is; dat laatste loopt altijd echt. Niets anders leest die teller. De klok van het spel verandert niet.
// ---------------------------------------------------------------------------
extern "C" int g_psx_mod_skip_native;                     // gpu_gl_renderer.c: geen onzichtbare tweede tekening
void light_work(bool race) {
    if (g_idle_skip_enabled <= 0 || g_idle_skip_ext <= 0) {
        static const uint32_t waits[] = {0x80090970u, 0x800909BCu};
        g_idle_skip_enabled = g_idle_skip_ext = 1;
        psx_idle_skip_set_store_counter_sites(waits, 2);
        psx_idle_skip_set_audited_only(1);
    }
    g_psx_mod_skip_native = race ? 1 : 0;                 // in een race gebruikt het spel zijn eigen beeld nergens als textuur
}
// Hoe druk de pc het heeft, over de laatste seconde (in ms per seconde).
const char *busy_line() {
    static char out[200];
    static uint64_t slept = 0, waits = 0, takes = 0, wait_ns = 0, take_ns = 0, busy = 0, skips = 0;
    RtStats st{};
    rt_get_stats(&st);
    const uint64_t freq = std::max<uint64_t>(SDL_GetPerformanceFrequency(), 1);
    std::snprintf(out, sizeof out, "vrij=%.0f teken=%.0f rij=%.0f/%u overname=%.0f/%u wacht=%u laat=%.0f over=%u",
                  (double)(g_psx_mod_pace_slept - slept) * 1e3 / (double)freq, (double)(st.render_busy_ns - busy) * 1e-6,
                  (double)(st.backpressure_ns - wait_ns) * 1e-6, (unsigned)(st.backpressure_waits - waits),
                  (double)(st.acquire_ns - take_ns) * 1e-6, (unsigned)(st.acquires - takes),
                  (unsigned)(g_idle_skip_count - skips), smooth::late_top, smooth::dropped);
    slept = g_psx_mod_pace_slept; busy = st.render_busy_ns; wait_ns = st.backpressure_ns; waits = st.backpressure_waits;
    take_ns = st.acquire_ns; takes = st.acquires; skips = g_idle_skip_count; smooth::late_top = 0;
    return out;
}

// ---------------------------------------------------------------------------
// VBlank: hier worden de cheats toegepast
// ---------------------------------------------------------------------------
// Het geluid loopt op de klok van het spel: haalt de laptop de 50 stappen per
// seconde niet, dan kraakt het. Eerst verlaagt de engine zelf de resolutie; is
// dat niet genoeg, dan gaan hier een voor een de zwaarste effecten uit.
int g_perf = 0, g_perf_bad = 0, g_perf_n = 0;
uint64_t g_perf_t0 = 0, g_perf_last = 0;
void on_perf() { g_perf = g_perf_bad = 0; g_perf_t0 = 0; prefs_save(); }
void perf_tick(bool race) {
    const uint64_t now = SDL_GetTicksNS();
    const bool gap = now - g_perf_last > 500000000ull;
    g_perf_last = now;
    if (!race || !g_auto_perf || g_turbo || g_slow < 100 || gap || !g_perf_t0 || g_race_frames < 300) { g_perf_t0 = now; g_perf_n = 0; g_perf_bad = 0; return; }
    if (++g_perf_n < 100) return;
    const double rate = g_perf_n * 1e9 / (double)(now - g_perf_t0), goal = g_hz60 ? 59.94 : 49.75;
    g_perf_t0 = now; g_perf_n = 0;
    g_perf_bad = rate < goal * 0.965 ? g_perf_bad + 1 : 0;
    if (g_perf_bad < 2) return;
    g_perf_bad = 0;
    for (; g_perf < 3;) {
        const int l = ++g_perf;
        if (!(l == 1 ? light::ssao : l == 2 ? light::blur : light::fog)) continue;
        logline("te traag (%.1f van %.1f): stap %d", rate, goal, l);
        host_osd_push(l == 1 ? "Contact shadows off to keep the sound clean" : l == 2 ? "Speed blur off to keep the sound clean" : "Fog off to keep the sound clean", 3000);
        return;
    }
}

// ---------------------------------------------------------------------------
// COOL STUFF in het hoofdmenu van het spel
//
// Het titelscherm houdt de gekozen regel bij op 0x800C8638 (0 tot 3) en zet de
// vlag op regel x 16. Wij laten hem ook op regel 4 komen, maken het vak hoger en
// openen daar ons eigen scherm. De tekst zelf tekenen we over het spel heen.
// ---------------------------------------------------------------------------
constexpr uint32_t kTitleStep = 0x80023AA0u, kTitleTick = 0x80024510u;
constexpr uint32_t kTitleState = 0x8013F911u, kTitleRow = 0x800C8638u, kTitleBox = 0x800C8654u;
uint64_t g_title_stamp = 0, g_title_shown = 0;
int      g_title_row = -1;
bool     g_cool_wanted = false;
#include "direct.h"
int title_hook(CPUState *) {
    direct::at_title();
    g_title_stamp = g_frames; g_title_row = -1;
    if (rb(kTitleState) != 2 || rb(kTitleBox) != 1) return 0;          // 2 = kiezen
    g_title_row = rb(kTitleRow);
    if (g_title_row == 4) for (uint32_t pad : {0x8013F774u, 0x8013F77Au}) {
        const uint16_t v = rh(pad);                                    // net ingedrukt: X of Start
        if (v & 0x4008u) { g_cool_wanted = true; wh(pad, (uint16_t)(v & ~0x4008u)); }
    }
    return 0;
}
int title_tick_hook(CPUState *) {
    if (g_title_row < 0 || rb(kTitleState) != 2 || rb(kTitleBox) != 1) { g_title_row = -1; return 0; }
    const int now = rb(kTitleRow);
    if ((g_title_row == 3 && now == 0) || (g_title_row == 0 && now == 3)) wb(kTitleRow, 4);
    g_title_row = -1; g_title_shown = g_frames;
    return 0;
}
bool title_label() { return g_title_shown && g_frames - g_title_shown <= 3; }
void title_layout() {
    if (rw(kTitleStep) != 0x27BDFFE0u || rw(kTitleStep + 4) != 0xAFB00010u || rw(0x800A69D0u) != 0x00780040u) return;
    if (rh(0x800A69D6u) == 80)  wh(0x800A69D6u, 96);                   // vak: 5 regels hoog
    for (uint32_t a : {0x800A69BAu, 0x800A69BEu}) if (rh(a) == 211) wh(a, 225);     // copyright iets lager
    if (g_title_stamp && g_frames - g_title_stamp <= 4)
        for (uint32_t a : {0x800C8682u, 0x800C8692u}) if (rh(a) == 208) wh(a, 222);
}

void freecam_vblank();
void vblank() {
    if (!psx_mod_game_started()) return;
    std::unique_lock<std::timed_mutex> lk(g_mu);
    g_mod_running = true;
    ++g_frames;
    const bool race = in_race();
    g_race_frames = race && rb(kRace + kRaceLap) < rb(kTotalLaps) ? g_race_frames + 1 : 0;
    if (g_auto_shots && g_auto_taken < 4 &&
        (g_race_frames == 100 || g_race_frames == 600 || g_race_frames == 1200 || g_race_frames == 2000)) {
        ++g_auto_taken;
        shot_request("automatisch");
    }
    if (g_shot_ram) shot_dump_ram();
    if (g_sky_mem) fix_view_sizes();
    freecam_vblank();
    title_layout();
    perf_tick(race);
    direct::vblank(race);
    if (g_look_due) { g_look_due = false; if (g_look == 2) look_live(); }
    if (g_frames == 90 && !g_open) {
        if (!g_look || g_look_ask) { set_open(true); extras::look::open(true); }
        else if (g_look != 2 && !g_setup_later && setup_needed()) { set_open(true); extras::enter(S_SETUP); }
    }
    if (g_cool_wanted) { g_cool_wanted = false; if (!g_open) { set_open(true); extras::enter(S_COOL); } }

    if (race) {
        if (g_boost && (rh(kPad1) & kPadCross)) {
            const int s = (int16_t)rh(kCarPlayer + kCarSpeed + 2);
            if (s >= 0 && s < g_boost_top)
                ww(kCarPlayer + kCarSpeed, (uint32_t)std::min(s + 8, g_boost_top) << 16);
        }
        if (g_se_full)     wh(kCarPlayer + kCarSe, (uint16_t)kSeFull);
        if (g_freeze_time) wh(kRaceTime, 0);
        Racer rv[7];
        const int n = rivals_now(rv);
        for (int i = 0; i < n; ++i) {
            const uint32_t car = rv[i].car;
            if (g_rival_limit && (int32_t)rw(car + kCarSpeed) > (g_rival_top << 16))
                ww(car + kCarSpeed, (uint32_t)g_rival_top << 16);
            if (g_rival_no_se) wh(car + kCarSe, 0);
        }
    }
    if (g_parts)
        for (uint32_t i = 0; i < 12; ++i) wb(kParts + i, 0x0F);
    if (g_char_frames > 0) { --g_char_frames; wb(kCharSelect, (uint8_t)g_char_id); }
    for (const Frozen &f : g_frozen) ram_store(f.off, f.wide, f.value);

    read_live();
    if (g_shot_toast) { g_shot_toast = false; host_osd_push("Photo saved", 1500); }
    bool hd_log = false;
    if (g_live.race && !g_hint_shown) {
        g_hint_shown = true;
        host_osd_push("Press M for the debug menu", 5000);
    }
    if (SDL_GetTicks() >= g_log_next) {          // 1 regel per seconde
        g_log_next = SDL_GetTicks() + 1000;
        logline("race=%d spelers=%d rivalen=%d rondes=%d auto=%02X | ronde=%d plaats=%d snelheid=%d se=%04X "
             "pos=%d,%d,%d pad=%04X | auto2=%d rivaal1=%d | turbo=%d se_vol=%d rem=%d | breed=%d marge=%d lucht=%u+%u hud=%u | beelden=%u tussen=%u ver=%d/%d | schaal=%d%s ms=%.0f spel=%.1f lezen=%.1f maken=%.1f rest=%.1f bewaker=%u | %s",
             g_live.race, rb(kNumPlayers), rb(kNumRivals), rb(kTotalLaps), rb(kCarPlayer),
             (int8_t)rb(kRace + kRaceLap), rb(kRace + kRacePlace), (int16_t)rh(kCarPlayer + kCarSpeed + 2),
             rh(kCarPlayer + kCarSe), (int32_t)rw(kCarPlayer + kCarPos) >> 16,
             (int32_t)rw(kCarPlayer + kCarPos + 4) >> 16, (int32_t)rw(kCarPlayer + kCarPos + 8) >> 16,
             rh(kPad1), (int16_t)rh(kCarPlayer + kCarSize + kCarSpeed + 2),
             (int16_t)rh(kCarRival + kCarSpeed + 2), g_boost, g_se_full, g_rival_limit,
             wide_scene(), psx_mod_widescreen_view_x_margin(), g_sky_calls, g_sky_extra, g_hud_tags, smooth::images, smooth::made, far_view::last_cells, far_view::last_objs,
             smooth::render_scale(), smooth::aa_off ? "-" : "", smooth::cycle_ms, smooth::cost_game, smooth::cost_shot, smooth::cost_make, smooth::cost_lists, g_guard_hits, busy_line());
        hd_log = ++g_hd_tick == 10 || g_hd_tick % 60 == 0;
    }
    g_turbo = replay_host_fast_forward() ? 1 : 0;   // F9 schakelt hem ook

    if (g_step) {
        g_step = false;
        if (g_open && g_host && g_host->set_paused) g_host->set_paused(1);
    }
    const int slow = g_slow;
    if (!race) light::read_view();                // in de race doet de camera dat zelf
    light::effects(race, race ? (int16_t)rh(kCarPlayer + kCarSpeed + 2) : 0, freecam::on);
    lk.unlock();          // niet wachten met het slot in de hand
    light::frame();
    aa_frame();
    if (g_gpu_known == 1) { g_gpu_known = 2; logline("videokaart: %s", g_gpu_name); }
    // De motor houdt van elke hoek het exacte punt bij. Dat hebben de tussenbeelden nodig, ook in PS1-stijl.
    if (smooth::on) { pgxp_set_enabled(1); pgxp_set_projection_tracking(1); }
    pgxp_set_culling(seams::on);
    light_work(race);
    // Deze cijfers opvragen wacht op de tekenthread: zelden, en zonder slot.
    if (hd_log) {
        GpuHdTextureDiag d{};
        gpu_hd_textures_get_diag(&d);
        logline("hd=%d aan=%d plaatjes=%zu | vlakken=%llu passend=%llu klaar=%llu getekend=%llu | gemaakt=%llu gl=%llu -%llu gelezen=%llu | menu=%d+%u %s%s",
             g_hd, d.active, d.replacement_count, (unsigned long long)d.draw_queries, (unsigned long long)d.matched_draws,
             (unsigned long long)d.ready_draws, (unsigned long long)d.applied_draws, (unsigned long long)d.composition_builds,
             (unsigned long long)d.gl_uploads, (unsigned long long)d.gl_evictions, (unsigned long long)d.decoded_images,
             g_menu_period, g_menu_tiles, g_hd_error, d.diagnostic ? d.diagnostic : "");
    }
    // Slow motion: wacht tot het volgende (langere) beeldmoment.
    const uint64_t now = SDL_GetTicksNS();
    if (slow < 100 && g_last_vblank_ns) {
        const uint64_t due = g_last_vblank_ns + 20000000ull * 100u / (unsigned)slow;
        if (now < due && due - now < 200000000ull) SDL_DelayNS(due - now);
    }
    g_last_vblank_ns = SDL_GetTicksNS();
}

#include "light.h"
#include "studio.h"

// ---------------------------------------------------------------------------
// STUDIO: regels, toetsen en paneel
// ---------------------------------------------------------------------------
bool     g_studio_shot = false;
uint64_t g_studio_ns = 0;

namespace studio {
void let_go() { for (bool &b : held) b = false; for (float &a : axis) a = 0; }
void leave() { active = false; let_go(); }
void enter(int k, int f) {
    kind = k; fly = f; row = 1; active = true; panel = true; reset_view = true; let_go();
    g_studio_ns = 0;
    if (g_host && g_host->set_paused) g_host->set_paused(1);      // het spel staat stil zolang je kijkt
    logline("studio open: %d", k);
}
void on_kind()  { reset_view = true; row = 0; }
void on_view()  { reset_view = true; }
void on_whole() { for (int &c : car) c = whole; }
const char *const kLamps[] = {"Original", "Lamp", "PBR + bloom"};
const char *const kSpin[] = {"Off", "Slow", "Normal", "Fast", "Very fast"};
const char *const kWire[] = {"Off", "On top", "Lines only"};
const char *const kTracks[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15"};

void act_export();
std::vector<Row> list() {
    std::vector<Row> r = {C("Type", "What do you want to see?", &kind, kKinds, 4, on_kind)};
    if (kind == K_CARS) {
        r.push_back(C("Whole car", "Sets all parts at once.", &whole, kCars, 13, on_whole));
        for (int k = 0; k < 5; ++k) r.push_back(C(kParts[k], "Take this part from another car.", &car[k], kCars, 13));
        r.push_back(V("Exploded view", "Pulls the parts away from each other.", &explode, 0, 100, 10, "%d%%"));
    } else if (kind == K_PARTS) {
        r.push_back(C("Part", "Which part?", &part, kParts, 5));
        r.push_back(C("From", "From which car?", &car[part], kCars, 13));
    } else if (kind == K_DECOR) {
        r.push_back(V("Number", "Walk through all objects.", &decor, 0, std::max(decor_count(), 1) - 1, 1, "%d"));
    } else {
        r.push_back(C("Track", "Which track?", &track, kTracks, 15, on_view));
        r.push_back(T("Free flight", "Fly through the track yourself.", &fly, on_view));
    }
    if (kind != K_TRACK || !fly) r.push_back(C("Spin", "Makes the model turn by itself.", &spin, kSpin, 5));
    if (kind != K_TRACK) {
        r.push_back(T("Turntable", "The disc under the model.", &disc));
    }
    r.push_back(C("Lighting", "PBR uses the LIGHT tab. Original = the exact colors of the game.", &lamp, kLamps, 3));
    if (lamp == 2) r.push_back(C("Mood", "The same mood as in the race.", &light::mood, light::kMoods, 4, on_pref));
    r.push_back(C("Wireframe", "Shows how the model is built.", &wire, kWire, 3));
    r.push_back(C("Background", "Pick a background.", &back, kBacks, 5));
    r.push_back(A("Export as OBJ", "Saves what you see now, with its textures.", act_export));
    return r;
}
void go(Nav n) {
    const int count = (int)list().size();
    row = std::clamp(row, 0, count - 1);
    switch (n) {
    case N_UP:    row = (row + count - 1) % count; break;
    case N_DOWN:  row = (row + 1) % count; break;
    case N_LEFT:  adjust(list()[row], -1); break;
    case N_RIGHT: adjust(list()[row], +1); break;
    case N_OK:  { const Row r = list()[row]; if (r.kind == TOGGLE || r.kind == ACTION) accept(r); else adjust(r, +1); break; }
    case N_PREV: case N_NEXT: adjust(list()[1], n == N_NEXT ? 1 : -1); break;    // vorig / volgend model
    case N_BACK:  leave(); on_pause(); break;                                      // terug naar het menu
    }
    row = std::clamp(row, 0, (int)list().size() - 1);
}
// Vaste plekken op het toetsenbord, dus gelijk op QWERTY (WASD) en AZERTY (ZQSD).
int held_key(SDL_Scancode s) {
    const bool f = kind == K_TRACK && fly;
    switch (s) {
    case SDL_SCANCODE_A: return H_LEFT;  case SDL_SCANCODE_D: return H_RIGHT;
    case SDL_SCANCODE_W: return H_UP;    case SDL_SCANCODE_S: return H_DOWN;
    case SDL_SCANCODE_E: return f ? H_RISE : H_IN;  case SDL_SCANCODE_Q: return f ? H_FALL : H_OUT;
    case SDL_SCANCODE_SPACE: return H_RISE; case SDL_SCANCODE_C: return H_FALL;
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return H_FAST;
    default: return -1;
    }
}
int event(const SDL_Event &e) {
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN: {
        const bool once = !e.key.repeat;
        const int hk = held_key(e.key.scancode);
        if (hk >= 0) { held[hk] = true; return 1; }
        if (e.key.scancode == SDL_SCANCODE_H) { if (once) panel = !panel; return 1; }
        if (e.key.scancode == SDL_SCANCODE_R) { if (once) reset_view = true; return 1; }
        if (e.key.scancode == SDL_SCANCODE_P) { if (once && g_shot_count < 40) { ++g_shot_count; g_studio_shot = true; } return 1; }
        switch (e.key.key) {
        case SDLK_UP:    go(N_UP); break;
        case SDLK_DOWN:  go(N_DOWN); break;
        case SDLK_LEFT:  go(N_LEFT); break;
        case SDLK_RIGHT: go(N_RIGHT); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: if (once) go(N_OK); break;
        case SDLK_PAGEUP:   go(N_PREV); break;
        case SDLK_PAGEDOWN: go(N_NEXT); break;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: if (once) go(N_BACK); break;
        default: break;
        }
        return 1;
    }
    case SDL_EVENT_KEY_UP: {
        const int hk = held_key(e.key.scancode);
        if (hk >= 0) held[hk] = false;
        if (e.key.scancode == SDL_SCANCODE_E || e.key.scancode == SDL_SCANCODE_Q)      // kan tussendoor van betekenis wisselen
            held[H_IN] = held[H_OUT] = held[H_RISE] = held[H_FALL] = false;
        return 1;
    }
    case SDL_EVENT_MOUSE_MOTION: mouse(e.motion.xrel, e.motion.yrel, e.motion.state); return 1;
    case SDL_EVENT_MOUSE_WHEEL:  wheel(e.wheel.y); return 1;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (e.gaxis.axis < 6) axis[e.gaxis.axis] = (float)e.gaxis.value / 32767.0f;
        return 1;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        switch (e.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP:    go(N_UP); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:  go(N_DOWN); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:  go(N_LEFT); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: go(N_RIGHT); break;
        case SDL_GAMEPAD_BUTTON_SOUTH:      go(N_OK); break;
        case SDL_GAMEPAD_BUTTON_EAST:       go(N_BACK); break;
        case SDL_GAMEPAD_BUTTON_NORTH:      panel = !panel; break;
        case SDL_GAMEPAD_BUTTON_WEST:       reset_view = true; break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:  go(N_PREV); break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: go(N_NEXT); break;
        default: break;
        }
        return 1;
    case SDL_EVENT_WINDOW_FOCUS_LOST: let_go(); return 0;
    case SDL_EVENT_GAMEPAD_BUTTON_UP: case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: return 1;
    default: return 0;
    }
}
}  // namespace studio
#include "freecam.h"
bool smooth_allowed() { return rb(freecam::kPauseFlag) == 0 && !freecam::on && !fun::fly && in_race(); }
void smooth_retry() { smooth::fresh_start(); }
std::string key_name(SDL_Scancode c);
void freecam_vblank() { freecam::vblank(); fun::vblank(); g_noclip = fun::fly && !fun::landing; }
void on_noclip() {
    if (fun::fly && !fun::landing) { fun::land(); set_open(false); host_osd_push("No-clip off", 1800); return; }
    g_noclip = 0;
    if (!need_race()) return;
    set_open(false);
    if (!fun::start()) { host_osd_push("No-clip works as soon as you can drive", 3000); return; }
    host_osd_push("No-clip: gas = forward, Up / Down = climb / dive, L1 or R1 = turbo, N = land", 7000);
}
void fun_reset() { fun::off(); light::filter = light::wire = 0; light::filter_amt = 100; if (fun::fly) fun::land(); }
void act_fun_off() { fun_reset(); say("Back to normal cars."); }
void act_freecam() {
    if (!need_race()) return;
    set_open(false);
    if (!freecam::start()) { host_osd_push("Unpause the game first", 3000); return; }
    char t[160];
    std::snprintf(t, sizeof t, "Freecam: %s%s%s%s to fly, mouse to look, Esc to stop", key_name(SDL_SCANCODE_W).c_str(), key_name(SDL_SCANCODE_A).c_str(),
                  key_name(SDL_SCANCODE_S).c_str(), key_name(SDL_SCANCODE_D).c_str());
    host_osd_push(t, 7000);
}
void act_studio_cars()  { studio::enter(studio::K_CARS, 0); }
void act_studio_parts() { studio::enter(studio::K_PARTS, 0); }
void act_studio_decor() { studio::enter(studio::K_DECOR, 0); }
void act_studio_track() { studio::enter(studio::K_TRACK, 0); }
void act_studio_fly()   { studio::enter(studio::K_TRACK, 1); }

// ---------------------------------------------------------------------------
// Tekenen
// ---------------------------------------------------------------------------
ImGuiContext *g_ctx = nullptr;
bool   g_gl_ready = false;
float  g_scale = 0.0f;
ImFont *g_bold = nullptr, *g_regular = nullptr;

constexpr ImU32 C_BG     = IM_COL32(8, 16, 38, 232);
constexpr ImU32 C_HEAD   = IM_COL32(0, 92, 200, 255);
constexpr ImU32 C_CYAN   = IM_COL32(70, 214, 255, 255);
constexpr ImU32 C_TEXT   = IM_COL32(235, 244, 255, 255);
constexpr ImU32 C_DIM    = IM_COL32(146, 168, 204, 255);
constexpr ImU32 C_SEL    = IM_COL32(0, 120, 235, 150);
constexpr ImU32 C_ON     = IM_COL32(60, 220, 120, 255);
constexpr ImU32 C_OFF    = IM_COL32(62, 76, 110, 255);
constexpr ImU32 C_YELLOW = IM_COL32(255, 208, 64, 255);
constexpr ImU32 C_RED    = IM_COL32(255, 96, 84, 255);

void free_gl() {
    if (!g_ctx) return;
    ImGuiContext *prev = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(g_ctx);
    if (g_gl_ready) ImGui_ImplOpenGL3_Shutdown();
    ImGui::DestroyContext(g_ctx);
    ImGui::SetCurrentContext(prev == g_ctx ? nullptr : prev);
    g_ctx = nullptr; g_gl_ready = false; g_bold = g_regular = nullptr; g_scale = 0.0f;
}

ImFont *load_font(const char *file, float px) {
    ImFontAtlas *fonts = ImGui::GetIO().Fonts;
    if (g_host && g_host->assets_dir) {
        const std::string path = std::string(g_host->assets_dir) + "/fonts/" + file;
        if (SDL_GetPathInfo(path.c_str(), nullptr))
            if (ImFont *f = fonts->AddFontFromFileTTF(path.c_str(), px)) return f;
    }
    ImFontConfig c; c.SizePixels = px;
    return fonts->AddFontDefault(&c);
}

struct Pen {
    ImDrawList *d; float s;
    float width(ImFont *f, float px, const char *t) const { return f->CalcTextSizeA(px * s, FLT_MAX, 0, t).x; }
    void text(ImFont *f, float px, float x, float y, ImU32 c, const char *t) const { d->AddText(f, px * s, ImVec2(x, y), c, t); }
    void right(ImFont *f, float px, float x, float y, ImU32 c, const char *t) const { text(f, px, x - width(f, px, t), y, c, t); }
    void box(float x0, float y0, float x1, float y1, ImU32 c, float r = 0) const { d->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), c, r * s); }
};

void draw_hud(const Pen &p, float w) {
    const float s = p.s, x1 = w - 12 * s, x0 = x1 - 210 * s, y0 = 12 * s;
    char t[96];
    if (!g_live.race) return;
    p.box(x0, y0, x1, y0 + 96 * s, IM_COL32(8, 16, 38, 190), 8);
    std::snprintf(t, sizeof t, "%d", g_live.speed);
    p.text(g_bold, 30, x0 + 12 * s, y0 + 5 * s, C_CYAN, t);
    const int lap = std::clamp(g_live.lap + 1, 1, g_live.laps);
    std::snprintf(t, sizeof t, "Lap %d/%d", lap, g_live.laps);
    p.right(g_bold, 15, x1 - 12 * s, y0 + 9 * s, C_TEXT, t);
    std::snprintf(t, sizeof t, "Place %d", g_live.place);
    p.right(g_bold, 15, x1 - 12 * s, y0 + 27 * s, C_YELLOW, t);
    const float bx0 = x0 + 12 * s, bx1 = x1 - 12 * s, by = y0 + 50 * s;
    p.box(bx0, by, bx1, by + 8 * s, C_OFF, 4);
    const float frac = std::clamp((float)g_live.se / (float)kSeFull, 0.0f, 1.0f);
    if (frac > 0.02f) p.box(bx0, by, bx0 + (bx1 - bx0) * frac, by + 8 * s, C_YELLOW, 4);
    std::snprintf(t, sizeof t, "X %d   Y %d   Z %d", g_live.x, g_live.y, g_live.z);
    p.text(g_regular, 14, x0 + 12 * s, y0 + 68 * s, C_DIM, t);
}

void draw_row(const Pen &p, const Row &r, bool sel, float x0, float x1, float y, float h) {
    const float s = p.s, ty = y + (h - 19 * s) * 0.5f;
    char t[96];
    if (sel) {
        p.box(x0, y, x1, y + h - 2 * s, C_SEL, 5);
        p.box(x0, y, x0 + 4 * s, y + h - 2 * s, C_CYAN, 2);
    }
    const ImU32 lc = sel ? C_TEXT : IM_COL32(205, 220, 242, 255);
    if (r.kind == HIT) {
        const int fi = frozen_index(r.off);
        const int wide = fi >= 0 ? g_frozen[fi].wide : g_search_wide;
        std::snprintf(t, sizeof t, "0x%08X", 0x80000000u + r.off);
        p.text(g_regular, 18, x0 + 16 * s, ty, fi >= 0 ? C_YELLOW : lc, t);
        std::snprintf(t, sizeof t, fi >= 0 ? "FROZEN  %d" : "%d", ram_value(r.off, wide));
        p.right(g_bold, 18, x1 - 14 * s, ty, fi >= 0 ? C_YELLOW : C_CYAN, t);
        return;
    }
    p.text(g_bold, 18, x0 + 16 * s, ty, lc, r.label);
    if (r.kind == TOGGLE) {
        const float tw = 40 * s, th = 20 * s, tx = x1 - 14 * s - tw, yy = y + (h - 2 * s - th) * 0.5f;
        p.d->AddRectFilled(ImVec2(tx, yy), ImVec2(tx + tw, yy + th), *r.val ? C_ON : C_OFF, th * 0.5f);
        p.d->AddCircleFilled(ImVec2(*r.val ? tx + tw - th * 0.5f : tx + th * 0.5f, yy + th * 0.5f), th * 0.38f, C_TEXT);
    } else if (r.kind == VALUE) {
        if (r.names) std::snprintf(t, sizeof t, "%s", r.names[*r.val]);
        else if (r.fmt[0] == '#') std::snprintf(t, sizeof t, "%d", *r.val + 1);   // lijst: telt vanaf 1
        else std::snprintf(t, sizeof t, r.fmt, *r.val);
        char u[112];
        std::snprintf(u, sizeof u, sel ? "<  %s  >" : "%s", t);
        p.right(g_bold, 18, x1 - 14 * s, ty, C_CYAN, u);
    } else if (sel) {
        p.right(g_bold, 14, x1 - 14 * s, ty + 3 * s, C_CYAN, "ENTER");
    }
}

void draw_menu(const Pen &p, float w, float h) {
    const float s = p.s, pw = 560 * s, ph = 452 * s;
    const float x0 = (w - pw) * 0.5f, y0 = (h - ph) * 0.5f, x1 = x0 + pw, y1 = y0 + ph;
    p.box(0, 0, w, h, IM_COL32(0, 4, 16, 110));
    p.box(x0, y0, x1, y1, C_BG, 10);
    p.d->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), C_HEAD, 10 * s, 0, 2 * s);

    // Kop
    p.d->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y0 + 44 * s), C_HEAD, 10 * s, ImDrawFlags_RoundCornersTop);
    p.text(g_bold, 24, x0 + 16 * s, y0 + 8 * s, C_TEXT, "DEBUG MENU");
    p.text(g_regular, 14, x0 + 16 * s + p.width(g_bold, 24, "DEBUG MENU") + 10 * s, y0 + 16 * s, C_YELLOW, "by Mr. Brent");
    char t[128];
    if (g_live.race) std::snprintf(t, sizeof t, "Speed %d   Lap %d/%d   Place %d", g_live.speed,
                                   std::clamp(g_live.lap + 1, 1, g_live.laps), g_live.laps, g_live.place);
    else             std::snprintf(t, sizeof t, "No race running");
    p.right(g_regular, 15, x1 - 16 * s, y0 + 14 * s, C_TEXT, t);

    // Tabbladen
    const float ty = y0 + 50 * s, tw = (pw - 24 * s) / kPageCount;
    for (int i = 0; i < kPageCount; ++i) {
        const float tx = x0 + 12 * s + tw * i;
        const bool on = i == g_page;
        const float lw = p.width(g_bold, 14, kPages[i]);
        p.text(g_bold, 14, tx + (tw - lw) * 0.5f, ty + 5 * s, on ? C_CYAN : C_DIM, kPages[i]);
        if (on) p.box(tx + 8 * s, ty + 26 * s, tx + tw - 8 * s, ty + 29 * s, C_CYAN, 1);
    }

    // Regels
    const std::vector<Row> r = rows();
    const float ry = y0 + 88 * s, rh_ = 29 * s;
    g_row = std::clamp(g_row, 0, (int)r.size() - 1);
    for (int i = 0; i < kVisible && g_scroll + i < (int)r.size(); ++i)
        draw_row(p, r[g_scroll + i], g_scroll + i == g_row, x0 + 12 * s, x1 - 12 * s, ry + rh_ * i, rh_);
    if ((int)r.size() > kVisible) {
        const float full = rh_ * kVisible, bar = full * kVisible / r.size();
        const float by = ry + (full - bar) * g_scroll / (float)(r.size() - kVisible);
        p.box(x1 - 8 * s, ry, x1 - 5 * s, ry + full, C_OFF, 1);
        p.box(x1 - 8 * s, by, x1 - 5 * s, by + bar, C_CYAN, 1);
    }

    // Stand van de rivalen
    if (g_page == PG_RIVALS) {
        float yy = ry + rh_ * 4 + 8 * s;
        if (!g_live.race) p.text(g_regular, 15, x0 + 28 * s, yy, C_DIM, "Start a race to see the rivals.");
        for (int i = 0; g_live.race && i < g_live.rivals; ++i, yy += 22 * s) {
            std::snprintf(t, sizeof t, "Rival %d", i + 1);
            p.text(g_regular, 16, x0 + 28 * s, yy, C_DIM, t);
            std::snprintf(t, sizeof t, "place %d", g_live.r[i].place);
            p.text(g_regular, 16, x0 + 150 * s, yy, C_TEXT, t);
            std::snprintf(t, sizeof t, "lap %d", std::max(1, g_live.r[i].lap + 1));
            p.text(g_regular, 16, x0 + 260 * s, yy, C_TEXT, t);
            std::snprintf(t, sizeof t, "speed %d", g_live.r[i].speed);
            p.right(g_regular, 16, x1 - 28 * s, yy, C_CYAN, t);
        }
    }
    if (g_page == PG_SEARCH) {
        if (g_hits.empty()) std::snprintf(t, sizeof t, g_searching ? "Memory recorded" : "No search yet");
        else std::snprintf(t, sizeof t, "%u addresses found", (unsigned)g_hits.size());
        p.right(g_regular, 13, x1 - 16 * s, y1 - 74 * s, C_DIM, t);
    }

    // Voet
    p.box(x0 + 12 * s, y1 - 58 * s, x1 - 12 * s, y1 - 57 * s, C_OFF);
    const bool msg = !g_status.empty() && SDL_GetTicks() < g_status_until;
    const char *line = msg ? g_status.c_str() : r[g_row].help;
    ImU32 lc = msg ? C_YELLOW : C_TEXT;
    if (!g_mod_running) { line = "The cheats are off: turn on 'Debug menu' under Mods in the launcher."; lc = C_RED; }
    float px = 14.5f;
    while (px > 10.0f && p.width(g_regular, px, line) > pw - 32 * s) px -= 0.5f;
    p.text(g_regular, px, x0 + 16 * s, y1 - 51 * s, lc, line);
    p.text(g_regular, 13, x0 + 16 * s, y1 - 24 * s, C_DIM,
           "Arrows: select and change    Enter: ok    Q / W: tab    M or Esc: close");
}

std::string key_name(SDL_Scancode c) {          // de letter die op zijn toetsenbord staat
    const char *n = SDL_GetKeyName(SDL_GetKeyFromScancode(c, SDL_KMOD_NONE, false));
    return n && *n ? n : "?";
}
#include "extras.h"
bool setup_needed() { return extras::setup::needed(); }
namespace studio { void act_export() { extras::export_model(); } }
void draw_studio(const Pen &big, float w, float h) {
    const uint64_t now = SDL_GetTicksNS();
    const float dt = g_studio_ns ? (float)((double)(now - g_studio_ns) * 1e-9) : 0.0f;
    g_studio_ns = now;
    const Pen p{big.d, big.s * 0.72f};
    const float s = p.s, pw = 300 * s;
    const bool show = studio::panel && !g_studio_shot;
    studio::shift = show ? pw / w : 0.0f;
    studio::animate(dt);
    const unsigned tex = studio::render((int)w, (int)h);
    p.box(0, 0, w, h, IM_COL32(10, 14, 24, 255));
    if (tex) p.d->AddImage((ImTextureID)(intptr_t)tex, ImVec2(0, 0), ImVec2(w, h), ImVec2(0, 1), ImVec2(1, 0));
    if (!studio::problem.empty()) p.text(g_bold, 20, w * 0.5f, h * 0.5f, C_RED, studio::problem.c_str());
    if (!show) return;

    const std::vector<Row> r = studio::list();
    const float rh_ = 29 * s, x0 = 14 * s, y0 = 14 * s, x1 = x0 + pw, y1 = y0 + 54 * s + rh_ * r.size() + 40 * s;
    p.box(x0, y0, x1, y1, IM_COL32(8, 16, 38, 205), 10);
    p.d->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y0 + 42 * s), C_HEAD, 10 * s, ImDrawFlags_RoundCornersTop);
    p.text(g_bold, 22, x0 + 14 * s, y0 + 8 * s, C_TEXT, "STUDIO");
    char t[200];
    std::snprintf(t, sizeof t, "%d triangles", studio::triangles());
    p.right(g_regular, 14, x1 - 12 * s, y0 + 14 * s, C_TEXT, t);
    studio::row = std::clamp(studio::row, 0, (int)r.size() - 1);
    for (int i = 0; i < (int)r.size(); ++i) draw_row(p, r[i], i == studio::row, x0 + 6 * s, x1 - 6 * s, y0 + 48 * s + rh_ * i, rh_);
    p.text(g_regular, 14, x0 + 14 * s, y1 - 32 * s, C_TEXT, r[studio::row].help);

    const bool f = studio::kind == studio::K_TRACK && studio::fly;
    std::snprintf(t, sizeof t, f ? "%s%s%s%s: fly    %s / %s: down / up    Shift: faster    Hold mouse: look around"
                                 : "Drag or %s%s%s%s: turn    Wheel or %s / %s: zoom    Right drag: move",
                  key_name(SDL_SCANCODE_W).c_str(), key_name(SDL_SCANCODE_A).c_str(), key_name(SDL_SCANCODE_S).c_str(), key_name(SDL_SCANCODE_D).c_str(),
                  key_name(SDL_SCANCODE_Q).c_str(), key_name(SDL_SCANCODE_E).c_str());
    extras::status(p, x0 + 14 * s, h - 82 * s);
    const char *u = "Page Up / Down: previous / next    H: hide panel    P: photo    R: reset    Esc: back";
    const float bw = std::max(p.width(g_regular, 14, t), p.width(g_regular, 14, u)) + 28 * s;
    p.box(x0, h - 58 * s, x0 + bw, h - 12 * s, IM_COL32(8, 16, 38, 170), 8);
    p.text(g_regular, 14, x0 + 14 * s, h - 54 * s, C_TEXT, t);
    p.text(g_regular, 14, x0 + 14 * s, h - 34 * s, C_DIM, u);
}

void draw(int w, int h) {
    // Tekenen gebeurt op de tekenthread. Nooit blijven wachten: de spelthread
    // kan het slot vasthouden terwijl hij zelf op de tekenthread wacht.
    std::unique_lock<std::timed_mutex> lk(g_mu, std::chrono::milliseconds(10));
    if (!lk.owns_lock()) return;
    gpu_name();
    if (w > 0 && h > 0 && g_shot_draw && !g_open) {
        shot_grab(w, h);
        g_shot_toast = true;
    }
    const bool title = !g_open && title_label(), splash = extras::splash_on() && !g_open;
    if (w <= 0 || h <= 0 || (!g_open && !g_hud && !title && !splash)) return;
    const float scale = std::clamp(std::min((float)w / 640.0f, (float)h / 480.0f), 0.6f, 6.0f);
    if (g_ctx && scale != g_scale) free_gl();       // ander venster: letters opnieuw maken
    ImGuiContext *prev = ImGui::GetCurrentContext();
    if (!g_ctx) {
        g_ctx = ImGui::CreateContext();
        ImGui::SetCurrentContext(g_ctx);
        ImGui::GetIO().IniFilename = nullptr;
        g_scale = scale;
        g_bold    = load_font("LatoLatin-Bold.ttf", 24.0f * scale);
        g_regular = load_font("LatoLatin-Regular.ttf", 18.0f * scale);
    }
    ImGui::SetCurrentContext(g_ctx);
    if (!g_gl_ready) g_gl_ready = ImGui_ImplOpenGL3_Init(nullptr);
    if (!g_gl_ready) { ImGui::SetCurrentContext(prev); return; }
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = ImVec2((float)w, (float)h);
    io.DisplayFramebufferScale = ImVec2(1, 1);
    io.DeltaTime = 1.0f / 50.0f;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
    const Pen p{ImGui::GetForegroundDrawList(), scale};
    if (g_open && studio::active) draw_studio(p, (float)w, (float)h);
    else if (g_open && extras::screen) extras::draw(p, (float)w, (float)h);
    else if (g_open) draw_menu(p, (float)w, (float)h);
    else if (title) extras::draw_title(p, (float)w, (float)h);
    else if (g_hud) draw_hud(p, (float)w);
    if (splash) extras::draw_splash(p, (float)w, (float)h);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (g_studio_shot) { g_studio_shot = false; shot_grab(w, h); g_shot_toast = true; }
    ImGui::SetCurrentContext(prev);
}

// ---------------------------------------------------------------------------
// Toetsen en controller
// ---------------------------------------------------------------------------
bool f10_open() { return g_f10_on && g_f10->is_open(g_f10->ctx) != 0; }

bool type_scancode(SDL_Scancode sc) {   // fysieke cijferrij: werkt ook op AZERTY zonder Shift
    const std::vector<Row> r = rows();
    if (g_row < 0 || g_row >= (int)r.size() || r[g_row].val != &g_search_value) return false;
    if (sc == SDL_SCANCODE_BACKSPACE) { g_search_value /= 10; return true; }
    int d = -1;
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) d = sc - SDL_SCANCODE_1 + 1;
    else if (sc == SDL_SCANCODE_0) d = 0;
    else if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9) d = sc - SDL_SCANCODE_KP_1 + 1;
    else if (sc == SDL_SCANCODE_KP_0) d = 0;
    if (d < 0) return false;
    const int v = g_search_value * 10 + d;
    if (v <= (g_search_wide ? 0xFFFF : 0xFF)) g_search_value = v;
    return true;
}

bool is_menu_key(const SDL_KeyboardEvent &k) {
    if (k.key == SDLK_F1 || k.scancode == SDL_SCANCODE_F1 || k.scancode == SDL_SCANCODE_GRAVE) return true;
    return k.key == SDLK_M && !(k.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI));
}

int event(const void *ev) {
    const SDL_Event &e = *static_cast<const SDL_Event *>(ev);
    if (!g_open && f10_open()) return g_f10->event(g_f10->ctx, ev);
    std::unique_lock<std::timed_mutex> lk(g_mu);
    extras::tex::poll(); extras::setup::poll();

    if (e.type == SDL_EVENT_KEY_DOWN) {
        const SDL_Keycode k = e.key.key;
        if (!e.key.repeat && ((k >= SDLK_F1 && k <= SDLK_F12) || is_menu_key(e.key) || k > 0x40000000u))
            logline("toets: key=0x%X scancode=%d", (unsigned)k, (int)e.key.scancode);
        if (is_menu_key(e.key)) { if (!e.key.repeat) set_open(!g_open); return 1; }
        if (g_open && studio::active) return studio::event(e);
        if (g_open && extras::screen) return extras::event(e);
        if (!g_open && k == SDLK_P && !e.key.repeat) { shot_request("toets P"); return 1; }
        if (!g_open && k == SDLK_V && !e.key.repeat) {
            const int n = light::kFilterCount;
            light::filter = (light::filter + (e.key.mod & SDL_KMOD_SHIFT ? n - 1 : 1)) % n;
            host_osd_push((std::string("Filter: ") + light::kFilters[light::filter]).c_str(), 1500);
            return 1;
        }
        if (!g_open && k == SDLK_B && !e.key.repeat) {
            light::wire = (light::wire + 1) % 3;
            host_osd_push((std::string("Wireframe: ") + light::kWires[light::wire]).c_str(), 1500);
            return 1;
        }
        if (!g_open && k == SDLK_N && !e.key.repeat && in_race()) { on_noclip(); return 1; }
        if (!g_open && k == SDLK_L && !e.key.repeat) {
            light::pbr = !light::pbr; prefs_save();
            host_osd_push(light::pbr ? "PBR on" : "PBR off", 1200);
            return 1;
        }
        if (!g_open && freecam::on && freecam::event(e)) return 1;
        if (g_open) {
            if (type_scancode(e.key.scancode)) return 1;
            const bool once = !e.key.repeat;
            switch (k) {
            case SDLK_UP:    navigate(N_UP); break;
            case SDLK_DOWN:  navigate(N_DOWN); break;
            case SDLK_LEFT:  navigate(N_LEFT); break;
            case SDLK_RIGHT: navigate(N_RIGHT); break;
            case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: case SDLK_X: if (once) navigate(N_OK); break;
            case SDLK_ESCAPE: case SDLK_BACKSPACE: if (once) navigate(N_BACK); break;
            case SDLK_Q: case SDLK_PAGEUP:   if (once) navigate(N_PREV); break;
            case SDLK_W: case SDLK_PAGEDOWN: if (once) navigate(N_NEXT); break;
            default: break;
            }
            return 1;
        }
    } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        const unsigned bit = 1u << e.gbutton.button;
        const bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        const unsigned combo = (1u << SDL_GAMEPAD_BUTTON_BACK) | (1u << SDL_GAMEPAD_BUTTON_RIGHT_STICK);
        const unsigned before = g_pad_held;
        g_pad_held = down ? (g_pad_held | bit) : (g_pad_held & ~bit);
        if (down && (g_pad_held & combo) == combo && (before & combo) != combo) { set_open(!g_open); return 1; }
        if (g_open && studio::active) return studio::event(e);
        if (g_open && extras::screen) return extras::event(e);
        if (!g_open && freecam::on && freecam::event(e)) return 1;
        if (g_open) {
            if (down) switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP:    navigate(N_UP); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN:  navigate(N_DOWN); break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT:  navigate(N_LEFT); break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: navigate(N_RIGHT); break;
            case SDL_GAMEPAD_BUTTON_SOUTH:      navigate(N_OK); break;
            case SDL_GAMEPAD_BUTTON_EAST:       navigate(N_BACK); break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:  navigate(N_PREV); break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: navigate(N_NEXT); break;
            default: break;
            }
            return 1;
        }
    } else if (g_open && studio::active) {
        return studio::event(e);
    } else if (g_open && extras::screen) {
        return extras::event(e);
    } else if (!g_open && freecam::on) {
        if (freecam::event(e)) return 1;
    } else if (g_open) {
        switch (e.type) {
        case SDL_EVENT_KEY_UP: case SDL_EVENT_TEXT_INPUT: case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: case SDL_EVENT_MOUSE_WHEEL:
            return 1;
        default: return 0;
        }
    }
    lk.unlock();
    return g_f10_on ? g_f10->event(g_f10->ctx, ev) : 0;
}

// ---------------------------------------------------------------------------
// Koppeling met de runtime
// ---------------------------------------------------------------------------
int p_attach(void *, void *win, void *gl, const PsxMenuHost *host) {
    if (!host || host->abi_version != PSX_MENU_ABI_VERSION) return 0;
    freecam::window = static_cast<SDL_Window *>(win);
    g_host = host;
    g_open = false;
    for (g_shot_first = 1; g_shot_first < 1000; ++g_shot_first) {     // nooit over oudere foto's heen
        g_shot_count = 0;
        if (!SDL_GetPathInfo(shot_path("jpg").c_str(), nullptr) && !SDL_GetPathInfo(shot_path("ram").c_str(), nullptr)) break;
    }
    g_f10 = recomp_ui_psx_menu_provider();
    g_f10_on = g_f10 && g_f10->attach && g_f10->attach(g_f10->ctx, win, gl, host) != 0;
    log_open();
    g_hint_shown = false;
    logline("menu gekoppeld, F10-menu %s", g_f10_on ? "aan" : "uit");
    host_osd_push("M = debug menu", 8000);
    return 1;
}
int  p_event(void *, const void *ev) { return ev ? event(ev) : 0; }
int  p_is_open(void *) { return g_open || f10_open() ? 1 : 0; }
void p_set_open(void *, int open) {
    if (!open) { std::lock_guard<std::timed_mutex> lk(g_mu); set_open(false); }
    if (g_f10_on) g_f10->set_open(g_f10->ctx, open);
}
void p_draw(void *, int w, int h) {
    if (g_f10_on) g_f10->draw(g_f10->ctx, w, h);
    draw(w, h);
}
void p_detach(void *) {
    if (g_f10_on) g_f10->detach(g_f10->ctx);
    std::lock_guard<std::timed_mutex> lk(g_mu);
    g_f10_on = false;
    studio::leave();
    studio::free_gl();
    extras::close_all(); extras::worker.end(); extras::setup::end(); extras::sfx::close(); extras::free_gl();
    freecam::on = false; freecam::window = nullptr;
    fun::restore(); fun::end(); fun_reset();
    gl_renderer_set_wireframe(0);
    free_gl();
    g_open = false; g_mod_running = false; g_pad_held = 0; g_last_vblank_ns = 0;
    g_pos.ok = false; g_frozen.clear(); g_hits.clear(); g_searching = false;
    logline("menu losgekoppeld");
    if (g_log) { std::fclose(g_log); g_log = nullptr; }
    g_host = nullptr;
}

const PsxMenuProvider kProvider = {
    PSX_MENU_ABI_VERSION, "battlechase-debug", nullptr,
    p_attach, p_event, p_is_open, p_set_open, p_draw, p_detach,
};

}  // namespace

PSX_MOD_CONSTRUCTOR(battlechase_register_debug_menu) {
    static const uint32_t title_words[] = {0x27BDFFE0u, 0xAFB00010u, 0x00808021u, 0xAFB10014u};
    (void)psx_mod_register_function_override("battlechase.debug-menu:titel", kTitleStep, title_hook, title_words, 4, FO_CREDIT_SELF);
    static const uint32_t tick_words[] = {0x34050001u, 0x00002021u, 0x00001821u, 0x3C018014u};
    (void)psx_mod_register_function_override("battlechase.debug-menu:titel-tel", kTitleTick, title_tick_hook, tick_words, 4, FO_CREDIT_SELF);
    static const uint32_t part_words[] = {0x27BDFFD0u, 0xAFB00020u, 0x00808021u, 0x3C058016u};
    (void)psx_mod_register_function_override("battlechase.debug-menu:onderdeel", fun::kDrawObject, thing_hook, part_words, 4, FO_CREDIT_SELF);
    static const uint32_t car_words[] = {0x27BDFFE8u, 0xAFBF0010u, 0x3C011F80u, 0xAC240020u};
    (void)psx_mod_register_function_override("battlechase.debug-menu:vliegen", fun::kCarTick, fun::car_hook, car_words, 4, FO_CREDIT_SELF);
    (void)psx_menu_set_provider(&kProvider);
    (void)psx_mod_register_vblank_plugin("battlechase.debug-menu", vblank);
    (void)psx_mod_register_activation_plugin("battlechase.widescreen", wide_activate);
    // De eerste woorden van de functie: zo raken we nooit andere code die later
    // op dit adres geladen wordt.
    static const uint32_t sky_words[] = {0x3C021F80u, 0x80420218u, 0x27BDFFD0u, 0xAFB00018u};
    (void)psx_mod_register_function_override("battlechase.widescreen:lucht", kSkyFunc, sky_hook,
                                             sky_words, 4, FO_CREDIT_SELF);
    static const uint32_t draw_words[] = {0x3C028013u, 0x94421B34u, 0x27BDFFE8u, 0xAFB00010u};
    (void)psx_mod_register_function_override("battlechase.widescreen:tellers", kDrawFunc, hud_hook,
                                             draw_words, 4, FO_CREDIT_SELF);
    struct Hook { const char *id; uint32_t at; PSXModFunctionOverrideFn fn; uint32_t words[4]; };
    static const Hook hooks[] = {
        {"opstart",   direct::kBoot, direct::boot_hook, {0x27BDFFE8u, 0xAFB00010u, 0x00808021u, 0xAFBF0014u}},
        {"titellaad", direct::kLoad, direct::load_hook, {0x27BDFFE8u, 0xAFB00010u, 0x3C108014u, 0x2610F910u}},
        {"baan",      far_view::kTrackDraw, track_hook, {0x27BDFFE8u, 0xAFBF0014u, 0x0C00A711u, 0xAFB00010u}},
        {"zien",      far_view::kObjSee,    see_hook,   {0x27BDFFE8u, 0x3C041F80u, 0x34840050u, 0xAFBF0014u}},
        {"stand",     far_view::kObjPose,   pose_hook,  {0x3C028016u, 0x8C423C80u, 0x27BDFFE0u, 0xAFB10014u}},
        {"dingen",    0x8004A450u, free_hook<0x8004A450u>, {0x27BDFFE0u, 0xAFBF0018u, 0xAFB10014u, 0x0C012E2Cu}},
        {"rook",      smooth::kPuffDraw, puff_hook, {0x27BDFFE0u, 0xAFB00010u, 0x00808021u, 0x3C038019u}},
        {"effecten",  0x8004C3C8u, free_hook<0x8004C3C8u>, {0x27BDFFE0u, 0x3C051F80u, 0x34A50050u, 0xAFBF001Cu}},
        {"luchtwerk", smooth::kView, view_hook, {0x27BDFFE0u, 0x00A03821u, 0x3C06800Du, 0x24C69D20u}},
        {"rondje",    smooth::kLoopHead,  loop_hook,  {0x27BDFFE8u, 0xAFBF0010u, 0x0C0222D9u, 0x00002021u}},
        {"taken",     smooth::kTasks,     tasks_hook, {0x27BDFFE8u, 0x3C028016u, 0x24423A4Cu, 0xAFB00010u}},
        {"race1",     smooth::kRaces[0], race_hook<0x8002A9D8u>, {0x3C028016u, 0x80420FF8u, 0x27BDFFD8u, 0xAFBF0020u}},
        {"race2",     smooth::kRaces[1], race_hook<0x8002ACCCu>, {0x3C028016u, 0x80420FF8u, 0x27BDFFD0u, 0xAFB3001Cu}},
        {"race3",     smooth::kRaces[2], race_hook<0x8002B034u>, {0x3C028016u, 0x80420FEFu, 0x27BDFFE0u, 0xAFBF0018u}},
        {"tekstbeeld", 0x80022DB0u, skip_hook, {0x3C058013u, 0x94A51B34u, 0x27BDFFD8u, 0xAFBF0024u}},
        {"laadbeeld", 0x80018324u, skip_hook, {0x27BDFFE8u, 0xAFB00010u, 0x3C10800Cu, 0x2610B514u}},
        {"knoppen",   0x80019ACCu, skip_hook, {0x27BDFFC8u, 0xAFB3001Cu, 0x00009821u, 0xAFBE0030u}},
        {"muziek",    0x800785F0u, skip_hook, {0x27BDFFE8u, 0xAFB00010u, 0x3C10800Du, 0x261077C7u}},
        {"tekst1",    smooth::kTextFade,  skip_hook, {0x3C01800Du, 0xAC240304u, 0x03E00008u, 0x00000000u}},
        {"tekst2",    smooth::kTextDraw,  skip_hook, {0x00806821u, 0x3C0A00FFu, 0x354AFFFFu, 0x3C07800Du}},
        {"tekst3",    smooth::kTextClear, skip_hook, {0x3C04800Du, 0x948481B0u, 0x3C02800Du, 0x944281B2u}},
        {"tempo",     smooth::kVSync,     vsync_hook, {0x3C02800Cu, 0x8C429904u, 0x3C03800Cu, 0x8C639908u}},
        {"wachten",   smooth::kVWait,     vwait_hook, {0x27BDFFE0u, 0x00052BC0u, 0xAFA50010u, 0x3C02800Cu}},
    };
    for (const Hook &h : hooks) {
        char id[64];
        std::snprintf(id, sizeof id, "battlechase.widescreen:%s", h.id);
        (void)psx_mod_register_function_override(id, h.at, h.fn, h.words, 4, FO_CREDIT_SELF);
    }
    static const uint32_t disp_words[] = {0x27BDFFD8u, 0xAFB00010u, 0x00808021u, 0x3C02800Bu};
    (void)psx_mod_register_function_override("battlechase.widescreen:videostand", kPutDispEnv, disp_hook,
                                             disp_words, 4, FO_CREDIT_SELF);
    static const uint32_t cam_words[] = {0x27BDFFE8u, 0xAFBF0010u, 0x3C011F80u, 0xAC240084u};
    (void)psx_mod_register_function_override("battlechase.widescreen:freecam", freecam::kCamFunc, freecam::cam_hook,
                                             cam_words, 4, FO_CREDIT_SELF);
    static const uint32_t after_words[] = {0x27BDFFE0u, 0x3C061F80u, 0x34C60050u, 0xAFBF001Cu};
    (void)psx_mod_register_function_override("battlechase.widescreen:freecam-terug", freecam::kAfterDraw, freecam::after_hook,
                                             after_words, 4, FO_CREDIT_SELF);
    static const uint32_t pause_words[] = {0x3C03800Du, 0x80638784u, 0x27BDFFD8u, 0xAFBF0024u};
    (void)psx_mod_register_function_override("battlechase.widescreen:freecam-pauze", freecam::kPauseFunc, freecam::pause_hook,
                                             pause_words, 4, FO_CREDIT_SELF);
}

// Aangeroepen helemaal vooraan in main(). Geeft -1 terug als het spel gewoon moet starten.
//   --prepare --game=<disc>   maakt de HD-bestanden zonder venster (RecompLauncher)
extern "C" int bc_startup(int argc, char **argv) {
    const char *mode = std::getenv("RECOMPLAUNCHER_MODE");
    if (mode && !std::strcmp(mode, "bigpicture") && !std::getenv("PSX_GAME_MODE")) {   // op de tv: meteen volledig scherm
#ifdef _WIN32
        _putenv_s("PSX_GAME_MODE", "1");
#else
        setenv("PSX_GAME_MODE", "1", 1);
#endif
    }
    bool prepare = false; const char *disc = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--prepare")) prepare = true;
        else if (!std::strncmp(argv[i], "--game=", 7)) disc = argv[i] + 7;
        else if (!std::strcmp(argv[i], "--game") && i + 1 < argc) disc = argv[++i];
    }
    return prepare ? extras::setup::prepare(disc) : -1;
}
