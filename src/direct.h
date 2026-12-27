// DIRECT NAAR HET HOOFDMENU. Ingevoegd in debug_menu.cpp.
//
// Bij het opstarten laat het spel eerst een scherm zien, leest de geheugenkaart,
// speelt dan de opening (een race) en wacht op het titelscherm op Start. Wij
// slaan alleen het kijken over, niet het laden:
//   1. De opening. Het spel kent zelf al de weg zonder: na een demo laadt het het
//      titelscherm met kShow = 0 en kPlain = 1. Die twee zetten we klaar.
//   2. "Druk op Start". Zodra het titelscherm er staat, doen we alsof dat net
//      gebeurd is. Het spel zet dan zelf het keuzemenu neer.
//   3. Het wachten: vanaf het aanzetten (logo van Sony, het filmpje, laden) tot het
//      titelscherm er is, spoelt de motor door.
// Wie alles heeft uitgespeeld krijgt van het spel een langere opening (vlag 0x80
// bij de voortgang). Die vlag zetten we een paar tellen opzij en meteen weer terug.
#pragma once
namespace direct {

int on = 1;
constexpr uint32_t kBoot = 0x8002D2A0u, kLoad = 0x800236C8u;     // opstarttaak stap 0, titelscherm laden
constexpr uint32_t kObj = 0x8013F910u;                           // stap, onderdeel, teller
constexpr uint32_t kFade = 0x800C8314u, kShow = 0x800C864Cu, kPlain = 0x800C8648u, kMusic = 0x800C8698u;
constexpr uint32_t kProgress = 0x801619C4u;
bool busy = false, held = false, fast = false, early = false;   // early: het spel is nog niet aan zijn opstarttaak toe
uint64_t began = 0, began_ms = 0, power_at = 0;

void normal_speed() { if (fast) { fast = false; replay_host_set_fast_forward(0); } }
void give_back() { if (held) { held = false; wb(kProgress, (uint8_t)(rb(kProgress) | 0x80u)); } }
void stop(const char *why) {
    if (!busy) return;
    busy = false; give_back(); normal_speed();
    logline("direct naar het menu: %s na %.1f s", why, (double)(SDL_GetTicks() - began_ms) * 1e-3);
}
void power_on() { early = on != 0; busy = held = fast = false; began = 0; power_at = g_frames; }
int boot_hook(CPUState *) {
    early = false;
    if (rb(kObj) != 0) { if (!busy) normal_speed(); return 0; }
    if (!busy) {
        if (!on || rb(kObj + 1) != 0) { normal_speed(); return 0; }
        busy = true; held = false; began = g_frames; began_ms = SDL_GetTicks();
        if (!replay_host_fast_forward()) { fast = true; replay_host_set_fast_forward(1); }
    }
    if (rb(kObj + 1) == 0x14 && rb(kObj + 2) == 2 && (rb(kProgress) & 0x80u)) { held = true; wb(kProgress, (uint8_t)(rb(kProgress) & 0x7Fu)); }
    return 0;
}
int load_hook(CPUState *) {
    give_back();
    if (busy && rb(kObj) == 0 && rb(kShow) == 1 && rw(kMusic) == 0x17u) { wb(kShow, 0); ww(kPlain, 1); }
    return 0;
}
// Aan het begin van elke stap van het titelscherm.
void at_title() {
    if (early) { early = false; normal_speed(); }
    if (!busy) return;
    normal_speed();                                              // de muziek begint: weer gewoon
    if (rb(kObj + 1) != 1 || rb(kFade) != 0) return;
    wb(0x800C8638u, 0); wb(kObj + 1, 2);                         // eerste regel, keuzemenu open
    stop("klaar");
}
void vblank(bool race) {
    if (early && !busy) {
        if (race || g_frames - power_at > 2400u) { early = false; normal_speed(); }   // een save geladen, of het duurt te lang
        else if (!fast && g_frames - power_at > 2u && !replay_host_fast_forward()) { fast = true; replay_host_set_fast_forward(1); }
    }
    if (busy && (race || g_frames - began > 9000u)) stop("opgegeven");
}

}  // namespace direct
