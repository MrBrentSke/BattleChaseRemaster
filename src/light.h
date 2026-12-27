// LICHT: instellingen van de PBR-belichting en de bloom. Ingevoegd in debug_menu.cpp.
// Het spel (gl_pbr.inc) en de STUDIO (studio.h) gebruiken allebei deze waarden.
#pragma once
namespace light {

int pbr = 0, bloom = 0, mood = 0;   // standaard uit: de echte kleuren van het spel
// Effecten met de diepte van het beeld (shaders/aaa_diepte.pfx): aan/uit en sterkte.
int ssao = 1, fog = 1, blur = 1;
int ssao_amt = 100, fog_amt = 100, fog_far = 100, blur_amt = 100;
int sun = 100, ambient = 100, glow = 100, emissive = 100, rim = 100, relief = 100, gloss = 30, mirror = 100, grade = 50;

struct Mood { float dir[3], sun[3], sky[3], hor[3], gnd[3], emi; };
// Richting = naar de zon toe, in de wereld van het spel (y wijst naar beneden).
const Mood kMood[] = {
    {{-.46f, -.74f, -.50f}, {1.00f, .94f, .84f}, {.52f, .70f, 1.0f}, {.82f, .90f, 1.0f}, {.34f, .30f, .25f}, 1.0f},   // dag
    {{-.82f, -.30f, .48f},  {1.45f, .74f, .34f}, {.40f, .42f, .74f}, {1.15f, .58f, .34f}, {.26f, .18f, .17f}, 1.4f},  // zonsondergang
    {{.40f, -.80f, -.44f},  {.20f, .29f, .56f},  {.10f, .14f, .32f}, {.16f, .20f, .42f}, {.04f, .05f, .10f}, 2.2f},   // nacht
    {{-.30f, -.66f, -.68f}, {.80f, .42f, 1.15f}, {.30f, .16f, .62f}, {1.1f, .28f, .86f}, {.10f, .34f, .50f}, 2.2f},   // neon
};
const char *const kMoods[] = {"Day", "Sunset", "Night", "Neon"};

// r: de drie rijen van de kijkmatrix (wereld naar beeld).
GlPbr params(const float r[9]) {
    const Mood &m = kMood[std::clamp(mood, 0, 3)];
    GlPbr p{};
    p.on = pbr ? 1.0f : 0.0f;
    p.emissive = 3.2f * emissive * 0.01f * m.emi; p.rim = 0.6f * rim * 0.01f; p.relief = 1.0f * relief * 0.01f;
    p.gloss = gloss * 0.01f; p.sun = 1.15f * sun * 0.01f; p.ambient = 0.66f * ambient * 0.01f; p.reflect = 0.75f * mirror * 0.01f;
    const float n = 1.0f / std::sqrt(m.dir[0] * m.dir[0] + m.dir[1] * m.dir[1] + m.dir[2] * m.dir[2]);
    for (int i = 0; i < 3; ++i) {
        p.light[i] = (r[i * 3] * m.dir[0] + r[i * 3 + 1] * m.dir[1] + r[i * 3 + 2] * m.dir[2]) * n;
        p.up[i] = -r[i * 3 + 1];
        p.sun_color[i] = m.sun[i]; p.sky[i] = m.sky[i]; p.horizon[i] = m.hor[i]; p.ground[i] = m.gnd[i];
    }
    return p;
}
float bloom_strength() { return bloom ? 0.9f * glow * 0.01f : 0.0f; }
float grade_strength() { return grade * 0.01f; }
std::string chain_path() { return exe_path("shaders/aaa.pfx"); }

// De kijkrichting van de hoofdcamera, elk beeld gelezen vlak na het tekenen.
float view[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
void read_view() {
    for (int i = 0; i < 9; ++i) view[i] = (float)(int16_t)rh(0x1F800050u + (uint32_t)i * 2u) / 4096.0f;
    for (int i = 0; i < 3; ++i) {                  // geen geldige draaiing: houd hem recht
        const float l = view[i * 3] * view[i * 3] + view[i * 3 + 1] * view[i * 3 + 1] + view[i * 3 + 2] * view[i * 3 + 2];
        if (l < 0.8f || l > 1.2f) { const float one[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; std::copy(one, one + 9, view); return; }
    }
}
// Plek van de auto's en hun motor vanuit de hoofdcamera: voor het warmtebeeld.
struct Spot { float car[4] = {}, eng[4] = {}; };
Spot spots[3];
void read_cars() {
    uint32_t cars[3] = {kCarPlayer, kCarPlayer + kCarSize, 0};
    for (uint32_t i = 0; i < 6 && !cars[2]; ++i) if (rb(kCarRival + i * kCarSize) & 1u) cars[2] = kCarRival + i * kCarSize;
    float r[9], t[3];
    for (uint32_t i = 0; i < 9; ++i) r[i] = (float)(int16_t)rh(0x1F800050u + i * 2u) / 4096.0f;
    for (uint32_t i = 0; i < 3; ++i) t[i] = (float)(int32_t)rw(0x1F800064u + i * 4u);
    for (int k = 0; k < 3; ++k) {
        Spot s;
        if (cars[k] && (rb(cars[k]) & 1u)) {
            float p[3], e[3];
            for (uint32_t i = 0; i < 3; ++i) {
                p[i] = (float)(int16_t)rh(cars[k] + 0x1Au + i * 4u);
                const float up = (float)(int16_t)rh(cars[k] + 0x42u + i * 6u) / 4096.0f, fwd = (float)(int16_t)rh(cars[k] + 0x44u + i * 6u) / 4096.0f;
                e[i] = p[i] - up * 15.0f - fwd * 80.0f;                    // de motor zit achteraan
            }
            for (int i = 0; i < 3; ++i) {
                s.car[i] = r[i * 3] * p[0] + r[i * 3 + 1] * p[1] + r[i * 3 + 2] * p[2] + t[i];
                s.eng[i] = r[i * 3] * e[0] + r[i * 3 + 1] * e[1] + r[i * 3 + 2] * e[2] + t[i];
            }
            s.car[3] = fun::applies(k == 0) ? (float)fun::car_size * 0.01f : 1.0f;
            s.eng[3] = std::clamp(r[7], -1.0f, 1.0f);
            if (s.car[2] < 1.0f) s.car[3] = 0;                             // achter de camera
        }
        spots[k] = s;
    }
}
void send() { const GlPbr p = params(view); gl_renderer_set_pbr(&p); }

// De nabewerking laden of weghalen (alleen bij een verandering), de sterkte elk beeld.
std::string loaded;
void chain() {
    const bool extra = filter || wire;
    const bool deep = extra || (ssao && g_perf < 1) || (blur && g_perf < 2) || (fog && g_perf < 3), want = pbr || bloom || deep;
    std::string path = deep ? exe_path("shaders/aaa_diepte.pfx") : want ? chain_path() : "";
    if (extra) { const std::string f = exe_path("shaders/aaa_kleur.pfx"); if (SDL_GetPathInfo(f.c_str(), nullptr)) path = f; }
    if (deep && !SDL_GetPathInfo(path.c_str(), nullptr)) path = chain_path();
    if (want && !SDL_GetPathInfo(path.c_str(), nullptr)) path.clear();
    if (path != loaded) { gl_renderer_set_post_shader(path.c_str()); loaded = path; logline("nabewerking: %s", path.empty() ? "uit" : path.c_str()); }
    psx_host_set_post_uniform("u_bloom", bloom_strength(), 0, 0, 0);
    psx_host_set_post_uniform("u_grade", pbr ? grade_strength() : 0.0f, 0, 0, 0);
}
// Contactschaduw, mist en snelheid. Alleen in de race: daar klopt de diepte.
float speed_blur = 0.0f;
void effects(bool race, int speed, bool flying) {
    const int mw = race ? (int16_t)rh(0x8013A3ACu) : 0, mh = race ? (int16_t)rh(0x8013A3AEu) : 0;   // grootte van het hoofdbeeld
    const bool one = mw >= 319 && mh >= 150 && mh <= 240;                                            // gedeeld scherm: geen vervaging
    float want = 0.0f;
    if (race && blur && g_perf < 2 && one && !flying)                            // gewoon rijden is 115 tot 150, een boost gaat daar overheen
        want = (0.40f * std::clamp((speed - 70) / 80.0f, 0.0f, 1.0f) + 0.60f * std::clamp((speed - 140) / 80.0f, 0.0f, 1.0f)) * blur_amt * 0.01f;
    speed_blur += (want - speed_blur) * (want > speed_blur ? 0.10f : 0.06f);
    if (speed_blur < 0.004f && want == 0.0f) speed_blur = 0.0f;
    const float far_ = fog_far * 0.01f;
    psx_host_set_post_uniform("u_ao", race && ssao && g_perf < 1 && wire != 1 ? ssao_amt * 0.01f : 0.0f, 0, 0, 0);
    psx_host_set_post_uniform("u_fog", race && fog && g_perf < 3 && wire != 1 ? std::min(0.85f * fog_amt * 0.01f, 1.0f) : 0.0f, 2500.0f * far_, 14000.0f * far_, 0);
    psx_host_set_post_uniform("u_blur", speed_blur, 0.5f, 1.0f - 0.43f * (one ? mh : 160) / 240.0f, 0);
    gl_renderer_set_wireframe(wire);
    if (filter || wire) {
        psx_host_set_post_uniform("u_fx", (float)filter, filter_amt * 0.01f, (float)wire, race ? 1.0f : 0.0f);
        static const char *const kCarName[] = {"u_car0", "u_car1", "u_car2"}, *const kEngName[] = {"u_eng0", "u_eng1", "u_eng2"};
        for (int i = 0; i < 3; ++i) {
            const Spot s = race ? spots[i] : Spot{};
            psx_host_set_post_uniform(kCarName[i], s.car[0], s.car[1], s.car[2], s.car[3]);
            psx_host_set_post_uniform(kEngName[i], s.eng[0], s.eng[1], s.eng[2], s.eng[3]);
        }
    }
    psx_host_set_post_uniform("u_view", 0.0f, 1.0f - (one ? mh : 240) / 240.0f, 1.0f, 1.0f);
}
void frame() { send(); chain(); }

}  // namespace light
