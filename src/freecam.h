// FREECAM: vliegt vrij rond in de race zelf. Ingevoegd in debug_menu.cpp.
//
// Het spel bewaart zijn camera op 0x80131A54: richting (+20, +22), plek (+26,
// +28, +30) en afstand (+4). Soort 1 is een gewone stilstaande camera. Vlak
// voor het tekenen zetten we daar onze eigen camera neer, en na het tekenen
// komt de echte weer terug. De race zelf staat stil met de pauzevlag van het spel.
#pragma once
namespace freecam {

constexpr uint32_t kCam = 0x80131A54u, kCamFunc = 0x80028B50u, kAfterDraw = 0x8004CA10u, kPauseFunc = 0x8002B2F8u;
constexpr uint32_t kPauseFlag = 0x80160FEFu;

bool  on = false, saved = false, froze = false, fresh = false;
int   freeze = 1;
float x = 0, y = 0, z = 0, yaw = 0, pitch = 0;
uint32_t keep[16];
uint64_t last_ns = 0, stamp = 0;                  // stamp: laatste beeld waarin we tekenden
bool  held[9] = {};
float axis[6] = {};
SDL_Window *window = nullptr;

const uint32_t *regs(CPUState *cpu) { return reinterpret_cast<const uint32_t *>(cpu); }
bool race_caller(uint32_t ra) { return ra == 0x8002AE5Cu || ra == 0x8002AB18u || ra == 0x8002B138u; }
void restore() {
    if (!saved) return;
    for (uint32_t i = 0; i < 16; ++i) ww(kCam + i * 4u, keep[i]);
    saved = false;
}
void let_go() { for (bool &b : held) b = false; for (float &a : axis) a = 0; }
void stop() {
    if (!on) return;
    on = false;
    let_go();
    if (froze && rb(kPauseFlag) == 1) wb(kPauseFlag, 0);
    froze = false;
    if (window) SDL_SetWindowRelativeMouseMode(window, false);
    logline("freecam uit");
}
bool start() {
    if (!in_race() || rb(kPauseFlag) != 0) return false;
    on = fresh = true; last_ns = 0; stamp = g_frames;
    let_go();
    if (freeze) { wb(kPauseFlag, 1); froze = true; }
    if (window) SDL_SetWindowRelativeMouseMode(window, true);
    logline("freecam aan (stil=%d)", freeze);
    return true;
}
void animate(float dt) {
    dt = std::clamp(dt, 0.0f, 0.1f);
    auto ax = [](float v) { return std::fabs(v) < 0.18f ? 0.0f : v; };
    yaw += ax(axis[2]) * 2.2f * dt;
    pitch = std::clamp(pitch + ax(axis[3]) * 1.6f * dt, -1.35f, 1.35f);
    const float speed = 3200.0f * (held[studio::H_FAST] ? 3.5f : 1.0f) * (1.0f + 2.5f * std::max(axis[5], 0.0f)) * dt;
    const float side = (held[studio::H_RIGHT] ? 1.f : 0.f) - (held[studio::H_LEFT] ? 1.f : 0.f) + ax(axis[0]);
    const float fwd = (held[studio::H_UP] ? 1.f : 0.f) - (held[studio::H_DOWN] ? 1.f : 0.f) - ax(axis[1]);
    const float up = (held[studio::H_RISE] ? 1.f : 0.f) - (held[studio::H_FALL] ? 1.f : 0.f);
    x += (std::sin(yaw) * std::cos(pitch) * fwd + std::cos(yaw) * side) * speed;
    z += (std::cos(yaw) * std::cos(pitch) * fwd - std::sin(yaw) * side) * speed;
    y = std::clamp(y + (std::sin(pitch) * fwd - up) * speed, -16000.0f, 3000.0f);
}
// Het spel rekent met hoeken van 0 tot 4095 en plekken die rondlopen bij 32768.
constexpr float kTurn = 4096.0f / 6.2831853f;
int angle(float a) { return (int)std::lround(a * kTurn); }
int wrap16(float v) { return (int16_t)(uint16_t)(int64_t)std::lround(v); }

int cam_hook(CPUState *cpu) {                     // 0x80028B50, a0 = camera
    restore();
    if (!on && fun::fly && regs(cpu)[4] == kCam && race_caller(regs(cpu)[31])) {   // no-clip: achter de auto aan
        for (uint32_t i = 0; i < 16; ++i) keep[i] = rw(kCam + i * 4u);
        saved = true;
        fun::camera();
        return 0;
    }
    if (!on || regs(cpu)[4] != kCam || !race_caller(regs(cpu)[31])) return 0;
    stamp = g_frames;
    for (uint32_t i = 0; i < 16; ++i) keep[i] = rw(kCam + i * 4u);
    saved = true;
    if (fresh) {                                  // begin precies waar de gewone camera stond
        fresh = false;
        pitch = (float)(int16_t)rh(kCam + 20) / kTurn; yaw = (float)(int16_t)rh(kCam + 22) / kTurn;
        const float d = (float)(int32_t)rw(kCam + 4);
        x = (float)(int16_t)rh(kCam + 26) - d * std::sin(yaw) * std::cos(pitch);
        y = (float)(int16_t)rh(kCam + 28) - d * std::sin(pitch);
        z = (float)(int16_t)rh(kCam + 30) - d * std::cos(yaw) * std::cos(pitch);
    }
    const uint64_t now = SDL_GetTicksNS();
    if (last_ns) animate((float)((double)(now - last_ns) * 1e-9));
    last_ns = now;
    wb(kCam, 1); wb(kCam + 1, 0);
    ww(kCam + 4, 0);
    wh(kCam + 20, (uint16_t)angle(pitch));
    wh(kCam + 22, (uint16_t)(angle(yaw) & 4095));
    wh(kCam + 26, (uint16_t)wrap16(x)); wh(kCam + 28, (uint16_t)wrap16(y)); wh(kCam + 30, (uint16_t)wrap16(z));
    return 0;                                     // het spel rekent zelf verder met onze camera
}
int after_hook(CPUState *) {
    if (rw(0x1F800084u) == kCam) { light::read_view(); if (light::filter || light::wire) light::read_cars(); }   // de spiegel heeft een eigen camera
    restore(); fun::restore();
    return 0;
}
int pause_hook(CPUState *cpu) {                   // 0x8002B2F8: het pauzemenu van het spel
    if (!on || !froze) return 0;
    reinterpret_cast<uint32_t *>(cpu)[2] = 0;     // niets doen, gewoon het beeld tekenen
    return 1;
}
void vblank() { if (on && g_frames - stamp > 100) { restore(); stop(); host_osd_push("Freecam stopped", 2000); } }

int held_key(const SDL_KeyboardEvent &k) {
    switch (k.scancode) {
    case SDL_SCANCODE_A: return studio::H_LEFT;  case SDL_SCANCODE_D: return studio::H_RIGHT;
    case SDL_SCANCODE_W: return studio::H_UP;    case SDL_SCANCODE_S: return studio::H_DOWN;
    case SDL_SCANCODE_E: case SDL_SCANCODE_SPACE: return studio::H_RISE;
    case SDL_SCANCODE_Q: case SDL_SCANCODE_C: return studio::H_FALL;
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return studio::H_FAST;
    default: return -1;
    }
}
// Geeft 1 terug als de toets voor de freecam was.
int event(const SDL_Event &e) {
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN: {
        const int h = held_key(e.key);
        if (h >= 0) { held[h] = true; return 1; }
        if (e.key.key == SDLK_ESCAPE) { if (!e.key.repeat) { stop(); host_osd_push("Freecam off", 1500); } return 1; }
        return 0;
    }
    case SDL_EVENT_KEY_UP: { const int h = held_key(e.key); if (h >= 0) { held[h] = false; return 1; } return 0; }
    case SDL_EVENT_MOUSE_MOTION:
        yaw += e.motion.xrel * 0.003f; pitch = std::clamp(pitch + e.motion.yrel * 0.003f, -1.35f, 1.35f);
        return 1;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (e.gaxis.axis < 6) axis[e.gaxis.axis] = (float)e.gaxis.value / 32767.0f;
        return freeze ? 1 : 0;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP: {
        const bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) held[studio::H_RISE] = down;
        else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) held[studio::H_FALL] = down;
        else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST && down && freeze) { stop(); host_osd_push("Freecam off", 1500); }
        else return 0;
        return 1;
    }
    case SDL_EVENT_WINDOW_FOCUS_LOST: let_go(); return 0;
    default: return 0;
    }
}
}  // namespace freecam
