// KIES JE BEELD: remaster of het beeld van de PlayStation, met twee foto's.
// Ingevoegd in extras.h. Komt bij de eerste start vanzelf, daarna via het menu.
#pragma once
namespace look {

int  sel = 0;                                    // 0 remaster, 1 PlayStation, 2 "elke keer vragen"
int  last = 0;                                   // laatst gekozen foto, voor omhoog vanaf de regel
bool first = false;                              // geopend bij het opstarten
Tex  pic[2]; bool tried = false;
struct Box { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool in(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; } } box[3];   // 0..1 van het venster

void open(bool boot) { first = boot; sel = last = g_look == 2 ? 1 : 0; for (Box &b : box) b = {}; enter(S_LOOK); }
void done() {
    if (first) splash_from = 0;                  // de naam van de maker komt hierna nog
    first = false;
    if (g_look != 2 && !g_setup_later && setup::needed()) { enter(S_SETUP); return; }
    set_open(false);
}
void choose() {
    if (sel == 2) { g_look_ask = !g_look_ask; prefs_save(); return; }
    set_look(sel == 1 ? 2 : 1);
    done();
}
void go(Nav n) {
    if (n == N_LEFT || n == N_PREV) sel = last = 0;
    else if (n == N_RIGHT || n == N_NEXT) sel = last = 1;
    else if (n == N_DOWN) { if (sel != 2) last = sel; sel = 2; }
    else if (n == N_UP) sel = last;
    else if (n == N_OK) choose();
    else if (n == N_BACK) { const bool f = first; if (f) done(); else leave(); }
}
int at(float x, float y) { for (int i = 0; i < 3; ++i) if (box[i].in(x, y)) return i; return -1; }
int mouse(const SDL_Event &e, bool early) {
    int w = 0, h = 0;
    if (!freecam::window || !SDL_GetWindowSize(freecam::window, &w, &h) || w < 1 || h < 1) return 1;
    const bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    const int i = click ? at(e.button.x / (float)w, e.button.y / (float)h) : at(e.motion.x / (float)w, e.motion.y / (float)h);
    if (i < 0) return 1;
    sel = i; if (i < 2) last = i;
    if (click && e.button.button == SDL_BUTTON_LEFT && !early) choose();
    return 1;
}
void draw(const Pen &p, float w, float h, float t) {
    const float s = p.s;
    if (!tried) {
        tried = true; std::string err;
        static const char *const file[] = {"studio/look_remaster.jpg", "studio/look_ps1.jpg"};
        for (int i = 0; i < 2; ++i) { DecodedTextureImage im; if (load_image(exe_path(file[i]), im, err)) pic[i] = upload(im, false); }
    }
    static const char *const name[] = {"REMASTER", "PLAYSTATION"};
    static const char *const info[2][3] = {
        {"Real light, bloom and shadows", "HD textures and smooth edges", "Widescreen 16:9"},
        {"Just like in 1997", "Original pixels and colors", "4:3, like on an old TV"}};
    p.d->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, h), IM_COL32(4, 14, 44, 255), IM_COL32(4, 14, 44, 255), IM_COL32(0, 74, 170, 255), IM_COL32(0, 74, 170, 255));
    const float q = 40 * s, off = std::fmod(t * 14 * s, q * 2);
    for (float y = -q * 2 + off; y < h; y += q) for (float x = -q * 2 + off + ((int)std::lround((y - off) / q) & 1 ? q : 0); x < w; x += q * 2) p.box(x, y, x + q, y + q, IM_COL32(255, 255, 255, 9));
    const char *head = "CHOOSE YOUR LOOK";
    p.text(g_bold, 40, (w - p.width(g_bold, 40, head)) * .5f, 26 * s, C_YELLOW, head);

    // Twee kaarten, zo groot als er plek is.
    const float gap = 20 * s, cw = std::min(372 * s, (w - 40 * s - gap) * .5f), ph = cw * 9 / 16, ch = ph + 104 * s;
    const float x0 = (w - cw * 2 - gap) * .5f, y0 = 84 * s + std::max(0.0f, (h - 84 * s - 92 * s - ch) * .5f);
    for (int i = 0; i < 2; ++i) {
        const bool lit = sel == i, now = g_look == i + 1;
        const float x = x0 + i * (cw + gap), y = y0 - (lit ? 5 * s : 0), m = 6 * s;
        p.box(x, y, x + cw, y + ch, lit ? IM_COL32(0, 112, 226, 245) : IM_COL32(8, 18, 46, 235), 12);
        p.box(x + m, y + m, x + cw - m, y + ph, IM_COL32(0, 0, 0, 255), 8);
        const float iw = cw - 2 * m, ih = ph - m;
        if (pic[i].id) {                                             // passend in het vak, met zwarte randen als het smaller is
            const float k = std::min(iw / pic[i].w, ih / pic[i].h), pw = pic[i].w * k, pt = pic[i].h * k, px = x + m + (iw - pw) * .5f, py = y + m + (ih - pt) * .5f;
            p.d->AddImage((ImTextureID)(intptr_t)pic[i].id, ImVec2(px, py), ImVec2(px + pw, py + pt), ImVec2(0, 0), ImVec2(1, 1), lit ? IM_COL32(255, 255, 255, 255) : IM_COL32(200, 200, 212, 255));
        } else p.text(g_bold, 30, x + (cw - p.width(g_bold, 30, i ? "PS1" : "HD")) * .5f, y + ph * .42f, C_CYAN, i ? "PS1" : "HD");
        p.d->AddRect(ImVec2(x, y), ImVec2(x + cw, y + ch), lit ? C_YELLOW : C_HEAD, 12 * s, 0, (lit ? 4 : 2) * s);
        const float tx = x + 14 * s;
        p.text(g_bold, 24, tx, y + ph + 7 * s, lit ? C_YELLOW : C_TEXT, name[i]);
        if (now) p.right(g_bold, 14, x + cw - 14 * s, y + ph + 14 * s, C_CYAN, "NOW");
        for (int k = 0; k < 3; ++k) p.text(g_regular, 15, tx, y + ph + (38 + 19 * k) * s, lit ? C_TEXT : C_DIM, info[i][k]);
        box[i] = {x / w, y / h, (x + cw) / w, (y + ch) / h};
    }
    // Regel eronder
    const char *ask = "Ask me every time I start"; const float rw_ = 300 * s, rx = (w - rw_) * .5f, ry = y0 + ch + 12 * s; const bool lit = sel == 2;
    p.box(rx, ry, rx + rw_, ry + 28 * s, lit ? IM_COL32(0, 112, 226, 245) : IM_COL32(8, 18, 46, 200), 8);
    if (lit) p.d->AddRect(ImVec2(rx, ry), ImVec2(rx + rw_, ry + 28 * s), C_YELLOW, 8 * s, 0, 2.5f * s);
    p.text(g_bold, 15, rx + 12 * s, ry + 5.5f * s, lit ? C_TEXT : C_DIM, ask);
    const float tw = 34 * s, th = 17 * s, sx = rx + rw_ - 12 * s - tw, sy = ry + 5.5f * s;
    p.d->AddRectFilled(ImVec2(sx, sy), ImVec2(sx + tw, sy + th), g_look_ask ? C_ON : C_OFF, th * .5f);
    p.d->AddCircleFilled(ImVec2(g_look_ask ? sx + tw - th * .5f : sx + th * .5f, sy + th * .5f), th * .38f, C_TEXT);
    box[2] = {rx / w, ry / h, (rx + rw_) / w, (ry + 28 * s) / h};
    const char *u = "Left / Right: look    Enter or X: play    Change it later: key M, tab IMAGE";
    p.text(g_regular, 14, (w - p.width(g_regular, 14, u)) * .5f, h - 27 * s, C_TEXT, u);
}
void free_gl() { for (Tex &x : pic) drop(x); tried = false; }

}  // namespace look
