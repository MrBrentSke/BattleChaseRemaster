// COOL STUFF: texture viewer, sound effects, export (OBJ/PNG/WAV) en credits.
// Ingevoegd in debug_menu.cpp. De gegevens staan naast het spel in "studio":
// textures.bct (de originele texturen) en sounds.bcn (alle geluiden, nog in het
// ADPCM-formaat van de schijf).
#pragma once

namespace extras {

int  screen = S_NONE, back_to = S_NONE;          // welk scherm, en waar Esc heen gaat
int  row = 0, cool = 0;
uint64_t opened = 0;                             // even geen knoppen aannemen na het openen
float cred = 0;                                  // aftiteling
uint64_t last_ns = 0;

// --- Werk op de achtergrond ----------------------------------------------------
struct Worker {
    std::thread t; std::atomic<int> done{0}, total{0}; std::atomic<bool> busy{false}, stop{false};
    std::mutex m; std::string text;
    void say_(const std::string &s) { std::lock_guard<std::mutex> l(m); text = s; }
    std::string told() { std::lock_guard<std::mutex> l(m); return text; }
    template <class F> bool run(F f) {
        if (busy) return false;
        if (t.joinable()) t.join();
        stop = false; done = 0; total = 0; busy = true; say_("");
        t = std::thread([this, f] { f(*this); busy = false; });
        return true;
    }
    void end() { stop = true; if (t.joinable()) t.join(); }
    ~Worker() { end(); }
} worker;
std::string worker_seen;

std::string export_dir(const char *sub) {
    const std::string d = exe_path("export/") + sub;
    std::error_code ec; std::filesystem::create_directories(std::filesystem::u8path(d), ec);
    return d + "/";
}
bool read_file(const std::string &path, std::vector<uint8_t> &d) {
    d.clear();
    FILE *f = open_utf8(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END); const long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    if (n > 0 && n <= 64 << 20) { d.resize((size_t)n); if (std::fread(d.data(), 1, d.size(), f) != d.size()) d.clear(); }
    std::fclose(f);
    return !d.empty();
}
bool load_image(const std::string &path, DecodedTextureImage &im, std::string &err) {
    std::vector<uint8_t> d;
    if (!read_file(path, d)) { err = "cannot read the file"; return false; }
    return texture_image_decode(d.data(), d.size(), TEXTURE_IMAGE_DEFAULT_DECODED_BUDGET, im, err);
}
bool save_png(const std::string &path, const DecodedTextureImage &im) {
    maker::Bytes b;
    return stbi_write_png_to_func(maker::sink, &b, (int)im.width, (int)im.height, 4, im.rgba.data(), (int)im.width * 4) && maker::spit(maker::path_of(path), b);
}
std::string safe(std::string s) {
    for (char &c : s) if (!std::isalnum((unsigned char)c) && c != '-') c = '_';
    return s;
}
void open_folder() {
    std::string p = export_dir("");
    while (p.size() > 1 && p.back() == '/') p.pop_back();
    for (char &c : p) if (c == '\\') c = '/';
    if (!SDL_OpenURL(("file:///" + p).c_str())) say("The folder is named 'export', next to the game.");
    else say("Opened the export folder.");
}

// --- Plaatjes op de videokaart ---------------------------------------------------
struct Tex { unsigned id = 0; int w = 0, h = 0; };
Tex upload(const DecodedTextureImage &im, bool sharp) {
    using namespace studio;
    Tex t;
    if (!gl_load() || !im.width) return t;
    I was = 0, align = 4, len = 0, pbo = 0;
    glGetIntegerv(0x8069, &was); glGetIntegerv(0x0CF5, &align); glGetIntegerv(0x0CF2, &len); glGetIntegerv(0x88EF, &pbo);
    glBindBuffer(0x88EC, 0); glPixelStorei(0x0CF5, 4); glPixelStorei(0x0CF2, 0);
    glGenTextures(1, &t.id); glBindTexture(0x0DE1, t.id);
    glTexImage2D(0x0DE1, 0, 0x8058, (I)im.width, (I)im.height, 0, 0x1908, 0x1401, im.rgba.data());
    if (!sharp) glGenerateMipmap(0x0DE1);
    glTexParameteri(0x0DE1, 0x2801, sharp ? 0x2600 : 0x2703); glTexParameteri(0x0DE1, 0x2800, sharp ? 0x2600 : 0x2601);
    glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
    glBindTexture(0x0DE1, (U)was); glPixelStorei(0x0CF5, align); glPixelStorei(0x0CF2, len); glBindBuffer(0x88EC, (U)pbo);
    t.w = (int)im.width; t.h = (int)im.height;
    return t;
}
void drop(Tex &t) { if (t.id && studio::glDeleteTextures) studio::glDeleteTextures(1, &t.id); t = {}; }
// Logo van de maker (studio/maker_logo.png). Ontbreekt het, dan blijft de tekst over.
Tex maker_logo; bool maker_tried = false;
bool draw_logo(const Pen &p, float x, float y, float size, float a = 1) {
    if (!maker_tried) { maker_tried = true; DecodedTextureImage im; std::string err; if (load_image(exe_path("studio/maker_logo.png"), im, err)) maker_logo = upload(im, false); }
    if (!maker_logo.id) return false;
    p.d->AddImage((ImTextureID)(intptr_t)maker_logo.id, ImVec2(x, y), ImVec2(x + size, y + size), ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, (int)(a * 255.0f + .5f)));
    return true;
}

// ---------------------------------------------------------------------------
// Texture viewer
// ---------------------------------------------------------------------------
namespace tex {
struct Item { uint8_t group; uint16_t w, h; uint32_t off, len; std::string label, name; };
std::vector<Item> all; std::vector<std::string> groups; std::vector<int> shown;   // shown: nummers in deze groep
std::vector<const char *> names;
int group = 0, at = 0, view = 2, back = 0, checked = 0;
float zoom = 1, px = 0, py = 0;
bool tried = false, apply = false;                // apply: het spel moet de map opnieuw lezen
std::string problem, info;
Tex orig, hd; int big = -1;
std::unordered_map<int, Tex> thumbs; std::vector<int> order;
std::mutex pick_mu; std::string picked; bool has_pick = false;
const char *const kView[] = {"HD", "Original", "Side by side"};
const char *const kBack[] = {"Checkerboard", "Dark", "White", "Pink"};

std::string data_path() { return exe_path("studio/textures.bct"); }
std::string pack(const char *sub) { return exe_path("mods/texture-packs/SLES-00766/") + sub; }
// Eigen plaatjes staan apart; het plaatje uit het pakket gaat zolang opzij.
std::string custom_file(const Item &i) { return pack("replacements/custom/") + i.name + ".png"; }
bool exists(const std::string &p) { return SDL_GetPathInfo(p.c_str(), nullptr); }
std::string any_kind(const std::string &p) {       // gemaakt op deze pc: jpg of png; oudere pakketten: webp
    for (const char *e : {".jpg", ".png", ".webp"}) if (exists(p + e)) return p + e;
    return p + ".jpg";
}
std::string pack_file(const Item &i)   { return any_kind(pack("replacements/claude/") + i.name); }
std::string aside_file(const Item &i)  { return any_kind(pack("originals/") + i.name); }
std::string hd_file(const Item &i) { return exists(custom_file(i)) ? custom_file(i) : exists(pack_file(i)) ? pack_file(i) : aside_file(i); }

void pick_group() {
    shown.clear();
    for (int i = 0; i < (int)all.size(); ++i) if (all[(size_t)i].group == group) shown.push_back(i);
    at = 0; big = -1; zoom = 1; px = py = 0;
}
bool load() {
    if (tried) return !all.empty();
    tried = true; problem = "File studio/textures.bct is missing or damaged.";
    FILE *f = open_utf8(data_path().c_str(), "rb");
    if (!f) return false;
    auto u = [&](int n) { uint32_t v = 0; for (int i = 0; i < n; ++i) { const int c = std::fgetc(f); v |= (uint32_t)(c < 0 ? 0 : c) << (8 * i); } return v; };
    auto str = [&](uint32_t n) { std::string s(n, ' '); if (n && std::fread(&s[0], 1, n, f) != n) s.clear(); return s; };
    if (u(4) == 0x31544342u) {
        const uint32_t ng = u(4), n = u(4);
        if (ng && ng <= 32 && n <= 20000) {
            for (uint32_t i = 0; i < ng; ++i) groups.push_back(str(u(1)));
            uint32_t off = 0;
            for (uint32_t i = 0; i < n && !std::feof(f); ++i) {
                Item t; t.group = (uint8_t)u(1); const uint32_t a = u(1), b = u(1);
                t.w = (uint16_t)u(2); t.h = (uint16_t)u(2); t.len = u(4); t.off = off; off += t.len;
                t.label = str(a); t.name = str(b);
                if (t.group < ng && !t.name.empty()) all.push_back(t);
            }
            const uint32_t base = (uint32_t)std::ftell(f);
            for (Item &t : all) t.off += base;
        }
    }
    std::fclose(f);
    for (const std::string &g : groups) names.push_back(g.c_str());
    if (!all.empty()) { problem.clear(); pick_group(); }
    return !all.empty();
}
bool original(const Item &i, DecodedTextureImage &im) {
    std::vector<uint8_t> d(i.len); std::string err;
    FILE *f = open_utf8(data_path().c_str(), "rb");
    if (!f) return false;
    const bool ok = !std::fseek(f, (long)i.off, SEEK_SET) && std::fread(d.data(), 1, d.size(), f) == d.size();
    std::fclose(f);
    return ok && texture_image_decode(d.data(), d.size(), TEXTURE_IMAGE_DEFAULT_DECODED_BUDGET, im, err);
}
const Item *now() { return shown.empty() ? nullptr : &all[(size_t)shown[(size_t)std::clamp(at, 0, (int)shown.size() - 1)]]; }

bool dump_one(const Item &i) {
    DecodedTextureImage a, b; std::string err;
    const std::string dir = export_dir(("textures/" + safe(groups[i.group])).c_str()), old = export_dir("textures/originals");
    bool ok = load_image(hd_file(i), a, err) && save_png(dir + i.name + ".png", a);
    return original(i, b) && save_png(old + i.name + ".png", b) && ok;
}
void act_dump() {
    const Item *i = now();
    if (!i) return;
    const Item c = *i;
    if (!worker.run([c](Worker &w) { w.say_(dump_one(c) ? "Saved to export/textures/" + safe(groups[c.group]) : "Saving failed."); })) say("Still busy with the previous job.");
}
void act_dump_all() {
    if (!worker.run([](Worker &w) {
        w.total = (int)all.size(); int good = 0;
        for (const Item &i : all) { if (w.stop) return; good += dump_one(i); ++w.done; }
        char t[96]; std::snprintf(t, sizeof t, "Saved %d of %d textures to export/textures", good, (int)all.size()); w.say_(t);
    })) say("Still busy with the previous job.");
}
void refresh() { big = -1; apply = true; for (auto &t : thumbs) drop(t.second); thumbs.clear(); order.clear(); }

// Een plaatje erin zetten: altijd als PNG, en de doorzichtige stukken blijven
// doorzichtig als een tekenprogramma die heeft weggegooid.
bool put(const Item &i, const std::string &from) {
    DecodedTextureImage im, ref; std::string err;
    if (!load_image(from, im, err)) { say(("Cannot load that picture: " + err).c_str()); return false; }
    bool opaque = true;
    for (size_t k = 3; k < im.rgba.size() && opaque; k += 4) opaque = im.rgba[k] == 255;
    if (opaque && (load_image(aside_file(i), ref, err) || load_image(pack_file(i), ref, err)))
        for (uint32_t y = 0; y < im.height; ++y) for (uint32_t x = 0; x < im.width; ++x)
            im.rgba[((size_t)y * im.width + x) * 4 + 3] = ref.rgba[((size_t)(y * ref.height / im.height) * ref.width + x * ref.width / im.width) * 4 + 3];
    namespace fs = std::filesystem; std::error_code ec;
    fs::create_directories(fs::u8path(pack("replacements/custom")), ec); fs::create_directories(fs::u8path(pack("originals")), ec);
    if (!save_png(custom_file(i), im)) { say("Cannot write to the texture folder."); return false; }
    if (const std::string p = pack_file(i); exists(p)) {
        fs::rename(fs::u8path(p), fs::u8path(pack("originals/") + i.name + p.substr(p.rfind('.'))), ec);
        if (ec) { fs::remove(fs::u8path(custom_file(i)), ec); say("Cannot move the old texture aside."); return false; }
    }
    refresh();
    logline("textuur vervangen: %s (%ux%u)", i.name.c_str(), im.width, im.height);
    const float a = (float)im.width / im.height, b = (float)i.w / i.h;
    say(a > b * 1.02f || a < b * 0.98f ? "Loaded, but the shape differs, so it will look stretched." : "Loaded! In the game from the next loading screen.");
    return true;
}
void act_dumped() {
    const Item *i = now();
    if (!i) return;
    const std::string p = export_dir(("textures/" + safe(groups[i->group])).c_str()) + i->name + ".png";
    if (!exists(p)) { say("Dump this texture first, then edit it."); return; }
    put(*i, p);
}
void SDLCALL on_pick(void *, const char *const *files, int) {        // kan op een andere thread komen
    if (!files || !files[0]) return;
    std::lock_guard<std::mutex> l(pick_mu); picked = files[0]; has_pick = true;
}
void act_load() {
    static const SDL_DialogFileFilter kinds[] = {{"Pictures", "png;jpg;jpeg;webp"}};
    if (now()) SDL_ShowOpenFileDialog(on_pick, nullptr, freecam::window, kinds, 1, nullptr, false);
}
void act_restore() {
    const Item *i = now();
    if (!i) return;
    if (!exists(custom_file(*i))) { say("This texture has no replacement of yours."); return; }
    namespace fs = std::filesystem; std::error_code ec;
    if (const std::string p = aside_file(*i); exists(p)) fs::rename(fs::u8path(p), fs::u8path(pack("replacements/claude/") + i->name + p.substr(p.rfind('.'))), ec);
    if (!ec) fs::remove(fs::u8path(custom_file(*i)), ec);
    refresh(); say(ec ? "Restoring failed." : "The HD texture is back.");
}
// Vanuit de toetsen: hier mag de engine opnieuw ingesteld worden.
void poll() {
    std::string p;
    { std::lock_guard<std::mutex> l(pick_mu); if (has_pick) { p = picked; has_pick = false; } }
    if (!p.empty()) if (const Item *i = now()) { const Item c = *i; put(c, p); }
    if (apply && screen != S_TEX) { apply = false; hd_apply(); }
}
void on_view() { zoom = 1; px = py = 0; }
void on_at()   { on_view(); }
std::vector<Row> list() {
    if (all.empty()) return {A("Open export folder", "Where exported files go.", open_folder)};
    return {
        C("Category", "Which kind of textures?", &group, names.data(), (int)names.size(), pick_group),
        V("Texture", "Page Up / Page Down also walk through the list.", &at, 0, std::max((int)shown.size() - 1, 0), 1, "#%d", on_at),
        C("View", "The HD version, the original, or both.", &view, kView, 3),
        C("Background", "Shows which parts are see-through.", &back, kBack, 4),
        A("Dump this texture", "Saves the HD and the original version as PNG.", act_dump),
        A("Dump all textures", "Saves every texture as PNG. Takes a few minutes.", act_dump_all),
        A("Load replacement...", "Pick a picture. You can also drop a file here.", act_load),
        A("Load edited dump", "Uses the dumped PNG after you edited it.", act_dumped),
        A("Restore HD texture", "Removes your replacement.", act_restore),
        A("Open export folder", "Where the dumped files are.", open_folder),
    };
}
void free_gl() { drop(orig); drop(hd); for (auto &t : thumbs) drop(t.second); thumbs.clear(); order.clear(); big = -1; }

void board(const Pen &p, float x0, float y0, float x1, float y1) {
    static const ImU32 c[4] = {IM_COL32(58, 64, 78, 255), IM_COL32(12, 14, 20, 255), IM_COL32(245, 245, 248, 255), IM_COL32(255, 60, 200, 255)};
    p.box(x0, y0, x1, y1, c[back]);
    if (back) return;
    const float q = 12 * p.s;
    for (int j = 0; y0 + j * q < y1; ++j) for (int i = j & 1; x0 + i * q < x1; i += 2)
        p.box(x0 + i * q, y0 + j * q, std::min(x0 + (i + 1) * q, x1), std::min(y0 + (j + 1) * q, y1), IM_COL32(80, 88, 106, 255));
}
void draw(const Pen &p, float x0, float y0, float x1, float y1) {
    const float s = p.s;
    if (!load()) { p.text(g_bold, 18, x0, y0, C_RED, problem.c_str()); return; }
    const int idx = shown.empty() ? -1 : shown[(size_t)std::clamp(at, 0, (int)shown.size() - 1)];
    if (idx < 0) return;
    const Item &it = all[(size_t)idx];
    if (big != idx) {
        big = idx; drop(orig); drop(hd);
        DecodedTextureImage im; std::string err;
        if (original(it, im)) orig = upload(im, true);
        im = {}; if (load_image(hd_file(it), im, err)) hd = upload(im, false);
        char t[200]; std::snprintf(t, sizeof t, "%s - %s    %dx%d -> %dx%d%s", groups[it.group].c_str(), it.label.c_str(), it.w, it.h, hd.w, hd.h,
                                   exists(custom_file(it)) ? "    YOUR REPLACEMENT" : "");
        info = t;
    }
    p.text(g_bold, 17, x0, y0, C_TEXT, info.c_str());
    p.text(g_regular, 12, x0, y0 + 22 * s, C_DIM, it.name.c_str());
    // Grote plaatjes
    const float top = y0 + 44 * s, low = y1 - 84 * s;
    const int n = view == 2 ? 2 : 1;
    for (int k = 0; k < n; ++k) {
        const Tex &t = (view == 1 || (view == 2 && k == 0)) ? orig : hd;
        const float a0 = x0 + (x1 - x0) * k / n + (k ? 6 * s : 0), a1 = x0 + (x1 - x0) * (k + 1) / n - (k + 1 < n ? 6 * s : 0);
        board(p, a0, top, a1, low);
        if (t.id) {
            const float f = std::min((a1 - a0) / it.w, (low - top) / it.h) * 0.96f * zoom, w = it.w * f, h = it.h * f;
            const float cx = (a0 + a1) * .5f + px * (a1 - a0), cy = (top + low) * .5f + py * (low - top);
            p.d->PushClipRect(ImVec2(a0, top), ImVec2(a1, low), true);
            p.d->AddImage((ImTextureID)(intptr_t)t.id, ImVec2(cx - w * .5f, cy - h * .5f), ImVec2(cx + w * .5f, cy + h * .5f));
            p.d->PopClipRect();
        }
        if (n == 2) { const char *l = k ? "HD" : "ORIGINAL"; p.box(a0, low - 22 * s, a0 + p.width(g_bold, 13, l) + 16 * s, low, IM_COL32(8, 16, 38, 210)); p.text(g_bold, 13, a0 + 8 * s, low - 19 * s, C_CYAN, l); }
    }
    // Strook met buren
    const float th = 66 * s, step = th + 6 * s; const int fit = std::max(1, (int)((x1 - x0) / step));
    int first = std::clamp(at - fit / 2, 0, std::max(0, (int)shown.size() - fit)), made = 0;
    for (int i = 0; i < fit && first + i < (int)shown.size(); ++i) {
        const int id = shown[(size_t)(first + i)]; const Item &q = all[(size_t)id];
        const float bx = x0 + i * step, by = y1 - th;
        p.box(bx, by, bx + th, by + th, IM_COL32(40, 46, 60, 255), 4);
        auto f = thumbs.find(id);
        if (f == thumbs.end() && made < 6) {
            DecodedTextureImage im; ++made;
            if (order.size() > 160) { drop(thumbs[order.front()]); thumbs.erase(order.front()); order.erase(order.begin()); }
            f = thumbs.emplace(id, original(q, im) ? upload(im, true) : Tex{}).first; order.push_back(id);
        }
        if (f != thumbs.end() && f->second.id) {
            const float k = std::min(th / q.w, th / q.h) * 0.92f;
            p.d->AddImage((ImTextureID)(intptr_t)f->second.id, ImVec2(bx + (th - q.w * k) * .5f, by + (th - q.h * k) * .5f), ImVec2(bx + (th + q.w * k) * .5f, by + (th + q.h * k) * .5f));
        }
        if (first + i == at) p.d->AddRect(ImVec2(bx, by), ImVec2(bx + th, by + th), C_CYAN, 4 * s, 0, 3 * s);
    }
}
}  // namespace tex

// ---------------------------------------------------------------------------
// Sound effects
// ---------------------------------------------------------------------------
namespace sfx {
struct Layer { int sample, rate, l, r, a1, a2; };
struct Sound { int cat; std::string name; std::vector<Layer> layer; };
std::vector<Sound> all; std::vector<std::vector<uint8_t>> data; std::vector<std::string> cats; std::vector<const char *> names;
std::vector<int> shown;
int cat = 0, at = 0, volume = 80, speed = 100, loop = 0, autoplay = 1;
bool tried = false; std::string problem;
std::vector<int16_t> pcm; int pcm_of = -1;        // stereo, 44100 Hz
SDL_AudioStream *out = nullptr; uint64_t started = 0; float playing_s = 0;
constexpr int kRate = 44100;

void pick_cat() { shown.clear(); for (int i = 0; i < (int)all.size(); ++i) if (all[(size_t)i].cat == cat) shown.push_back(i); at = 0; }
bool load() {
    if (tried) return !all.empty();
    tried = true; problem = "File studio/sounds.bcn is missing or damaged.";
    std::vector<uint8_t> d;
    if (!read_file(exe_path("studio/sounds.bcn"), d) || d.size() < 16 || std::memcmp(d.data(), "BCN1", 4)) return false;
    size_t o = 4; bool ok = true;
    auto u = [&](size_t n) { uint32_t v = 0; if (o + n > d.size()) { ok = false; return 0u; } std::memcpy(&v, &d[o], n); o += n; return v; };
    auto str = [&](size_t n) { std::string s; if (o + n > d.size()) ok = false; else { s.assign((const char *)&d[o], n); o += n; } return s; };
    const uint32_t nc = u(4), ns = u(4), np = u(4);
    if (nc > 64 || ns > 20000 || np > 20000) return false;
    for (uint32_t i = 0; i < nc && ok; ++i) cats.push_back(str(u(1)));
    for (uint32_t i = 0; i < ns && ok; ++i) {
        Sound s; s.cat = (int)u(1); const uint32_t k = u(1), l = u(1); s.name = str(l);
        for (uint32_t j = 0; j < k && ok; ++j) {
            Layer q; q.sample = (int)u(2); q.rate = (int)u(4); q.l = (int)u(1); q.r = (int)u(1); q.a1 = (int)u(2); q.a2 = (int)u(2);
            if (q.sample < (int)np && q.rate > 0) s.layer.push_back(q);
        }
        all.push_back(std::move(s));
    }
    std::vector<uint32_t> len;
    for (uint32_t i = 0; i < np && ok; ++i) len.push_back(u(4));
    for (uint32_t n : len) { if (!ok || n > d.size() - o) { ok = false; break; } data.emplace_back(d.begin() + (long)o, d.begin() + (long)(o + n)); o += n; }
    if (!ok) { all.clear(); cats.clear(); data.clear(); return false; }
    for (const std::string &c : cats) names.push_back(c.c_str());
    problem.clear(); pick_cat();
    return !all.empty();
}
// PlayStation-ADPCM: blokken van 16 bytes, 28 samples. Geeft het begin van de lus, of -1.
int decode(const std::vector<uint8_t> &b, std::vector<float> &o) {
    static const int f0[5] = {0, 60, 115, 98, 122}, f1[5] = {0, 0, -52, -55, -60};
    int h1 = 0, h2 = 0, start = -1; bool repeat = false;
    for (size_t p = 0; p + 16 <= b.size(); p += 16) {
        const int sh = std::min(b[p] & 15, 12), f = std::min(b[p] >> 4, 4), flag = b[p + 1];
        if (flag & 4) start = (int)o.size();
        for (int i = 0; i < 28; ++i) {
            const int n = (b[p + 2 + (size_t)i / 2] >> (i & 1 ? 4 : 0)) & 15;
            const int v = std::clamp(((int16_t)(n << 12) >> sh) + ((h1 * f0[f] + h2 * f1[f] + 32) >> 6), -32768, 32767);
            h2 = h1; h1 = v; o.push_back((float)v);
        }
        if (flag & 1) { repeat = (flag & 2) != 0; break; }
    }
    return repeat && start >= 0 ? start : -1;
}
// De volumecurve van de geluidschip (ADSR).
struct Env {
    int phase = 0, level = 0, wait = 0, a1, a2;
    Env(int x, int y) : a1(x), a2(y) {}
    void tick(int shift, int step, bool expo, bool down) {
        if (wait > 0) { --wait; return; }
        int cyc = 1 << std::max(0, shift - 11), st = (down ? -8 + step : 7 - step) * (1 << std::max(0, 11 - shift));
        if (expo && !down && level > 0x6000) cyc *= 4;
        if (expo && down) st = st * level / 0x8000;
        wait = cyc - 1; level = std::clamp(level + st, 0, 0x7FFF);
    }
    float next() {
        if (phase == 0) { tick(a1 >> 10 & 31, a1 >> 8 & 3, a1 & 0x8000, false); if (level >= 0x7FFF) { phase = 1; wait = 0; } }
        else if (phase == 1) { tick(a1 >> 4 & 15, 0, true, true); if (level <= ((a1 & 15) + 1) * 0x800) { phase = 2; wait = 0; } }
        else if (phase == 2) tick(a2 >> 8 & 31, a2 >> 6 & 3, a2 & 0x8000, a2 & 0x4000);
        return level / 32767.0f;
    }
};
std::vector<int16_t> render(const Sound &s, int pitch) {
    std::vector<float> mix; constexpr int kLoop = kRate * 5 / 2;          // een lus spelen we 2,5 seconde
    for (const Layer &q : s.layer) {
        std::vector<float> w; const int lp = decode(data[(size_t)q.sample], w);
        if (w.size() < 2) continue;
        const double step = (double)q.rate * pitch / 100.0 / kRate;
        const int n = lp >= 0 ? kLoop : (int)std::min((double)(w.size() - 1) / step, kRate * 20.0);
        if (mix.size() < (size_t)n * 2) mix.resize((size_t)n * 2);
        Env e(q.a1, q.a2); double pos = 0; const double end = (double)w.size() - 1;
        for (int i = 0; i < n; ++i) {
            if (pos >= end) { if (lp < 0 || end - lp < 1) break; pos = lp + std::fmod(pos - lp, end - lp); }
            const size_t k = (size_t)pos; const float f = (float)(pos - k);
            float v = (w[k] + (w[k + 1] - w[k]) * f) * e.next();
            if (lp >= 0 && i > n - 8820) v *= (float)(n - i) / 8820.0f;
            mix[(size_t)i * 2] += v * q.l / 127.0f; mix[(size_t)i * 2 + 1] += v * q.r / 127.0f; pos += step;
        }
    }
    float top = 1; for (float v : mix) top = std::max(top, std::fabs(v));
    const float g = std::min(32000.0f / top, 2.5f);                        // zachte geluiden iets harder, nooit vervormd
    std::vector<int16_t> r(mix.size()); for (size_t i = 0; i < mix.size(); ++i) r[i] = (int16_t)(mix[i] * g);
    return r;
}
void stop() { if (out) SDL_ClearAudioStream(out); started = 0; }
void close() { if (out) SDL_DestroyAudioStream(out); out = nullptr; started = 0; pcm_of = -1; }
const Sound *now() { return shown.empty() ? nullptr : &all[(size_t)shown[(size_t)std::clamp(at, 0, (int)shown.size() - 1)]]; }
void ready() {
    const int id = shown.empty() ? -1 : shown[(size_t)std::clamp(at, 0, (int)shown.size() - 1)];
    if (id == pcm_of) return;
    pcm_of = id; pcm = id < 0 ? std::vector<int16_t>{} : render(all[(size_t)id], speed);
}
void feed() { if (out && !pcm.empty()) SDL_PutAudioStreamData(out, pcm.data(), (int)(pcm.size() * 2)); }
void play() {
    ready();
    if (pcm.empty()) return;
    if (!out) {
        const SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, kRate};
        out = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (!out) { say("Cannot open the sound device."); return; }
        SDL_ResumeAudioStreamDevice(out);
    }
    SDL_ClearAudioStream(out); SDL_SetAudioStreamGain(out, volume * 0.01f);
    feed(); started = SDL_GetTicksNS(); playing_s = (float)pcm.size() / 2 / kRate;
}
void keep_looping() {
    if (loop && started && out && !pcm.empty() && SDL_GetAudioStreamQueued(out) < (int)pcm.size()) feed();
}
bool wav(const std::string &path, const std::vector<int16_t> &d) {
    FILE *f = open_utf8(path.c_str(), "wb");
    if (!f) return false;
    const uint32_t n = (uint32_t)d.size() * 2, r = kRate;
    const uint32_t h[11] = {0x46464952u, 36 + n, 0x45564157u, 0x20746D66u, 16, 0x00020001u, r, r * 4, 0x00100004u, 0x61746164u, n};
    const bool ok = std::fwrite(h, 1, 44, f) == 44 && std::fwrite(d.data(), 1, n, f) == n;
    std::fclose(f); return ok;
}
bool save(const Sound &s) { return wav(export_dir(("sounds/" + safe(cats[(size_t)s.cat])).c_str()) + safe(s.name) + ".wav", render(s, 100)); }
void act_save() { if (const Sound *s = now()) say(save(*s) ? ("Saved to export/sounds/" + safe(cats[(size_t)s->cat])).c_str() : "Saving failed."); }
void act_save_all() {
    if (!worker.run([](Worker &w) {
        w.total = (int)all.size(); int good = 0;
        for (const Sound &s : all) { if (w.stop) return; good += save(s); ++w.done; }
        char t[96]; std::snprintf(t, sizeof t, "Saved %d sounds to export/sounds", good); w.say_(t);
    })) say("Still busy with the previous job.");
}
void act_random() {
    if (!load()) return;
    const uint64_t r = SDL_GetTicksNS() / 1009;
    cat = all[(size_t)(r % all.size())].cat; pick_cat(); at = (int)(r / 7 % shown.size()); play();
}
void on_at()    { if (autoplay) play(); }
void on_speed() { pcm_of = -1; if (autoplay) play(); }
void on_vol()   { if (out) SDL_SetAudioStreamGain(out, volume * 0.01f); }
void on_loop()  { if (!loop) stop(); else play(); }
std::vector<Row> list() {
    if (all.empty()) return {A("Open export folder", "Where exported files go.", open_folder)};
    return {
        V("Sound", "Enter plays it again. Page Up / Down also works.", &at, 0, std::max((int)shown.size() - 1, 0), 1, "#%d", on_at),
        C("Category", "Effects, voices, the commentator and more.", &cat, names.data(), (int)names.size(), pick_cat),
        V("Volume", "Only for this player.", &volume, 0, 100, 10, "%d%%", on_vol),
        V("Speed", "Slower is lower, faster is higher.", &speed, 25, 300, 25, "%d%%", on_speed),
        T("Repeat", "Keeps playing the sound.", &loop, on_loop),
        T("Play while browsing", "Plays every sound you walk past.", &autoplay),
        A("Random sound", "Surprise!", act_random),
        A("Save as WAV", "Saves this sound.", act_save),
        A("Save all as WAV", "Saves every sound of the game.", act_save_all),
        A("Open export folder", "Where the saved sounds are.", open_folder),
    };
}
void draw(const Pen &p, float x0, float y0, float x1, float y1) {
    const float s = p.s;
    if (!load()) { p.text(g_bold, 18, x0, y0, C_RED, problem.c_str()); return; }
    ready(); keep_looping();
    const Sound *q = now();
    if (!q) return;
    char t[128];
    p.text(g_bold, 30, x0, y0, C_TEXT, q->name.c_str());
    std::snprintf(t, sizeof t, "%s    %.2f seconds    %d of %d", cats[(size_t)q->cat].c_str(), (double)pcm.size() / 2 / kRate, at + 1, (int)shown.size());
    p.text(g_regular, 15, x0, y0 + 38 * s, C_DIM, t);
    // Golfvorm
    const float wy0 = y0 + 66 * s, wy1 = wy0 + 150 * s, mid = (wy0 + wy1) * .5f;
    p.box(x0, wy0, x1, wy1, IM_COL32(8, 16, 38, 255), 8);
    p.box(x0, mid, x1, mid + 1, C_OFF);
    const size_t n = pcm.size() / 2;
    float head = -1;
    if (started && playing_s > 0) {
        const float el = (float)((double)(SDL_GetTicksNS() - started) * 1e-9);
        if (loop) head = std::fmod(el, playing_s) / playing_s; else if (el < playing_s) head = el / playing_s;
    }
    const int bars = 160; const float bw = (x1 - x0 - 16 * s) / bars;
    for (int i = 0; i < bars && n; ++i) {
        int top = 0; const size_t a = n * (size_t)i / bars, b = std::max(a + 1, n * (size_t)(i + 1) / bars);
        for (size_t k = a; k < b && k < n; k += 3) top = std::max(top, std::max(std::abs((int)pcm[k * 2]), std::abs((int)pcm[k * 2 + 1])));
        const float h = std::max(1.5f * s, top / 32768.0f * (wy1 - wy0) * .46f), bx = x0 + 8 * s + i * bw;
        p.box(bx, mid - h, bx + bw * .7f, mid + h, head >= 0 && (float)i / bars <= head ? C_YELLOW : C_CYAN, 1);
    }
    // Lijst eronder
    const float rh_ = 24 * s; const int fit = std::max(1, (int)((y1 - wy1 - 12 * s) / rh_)), first = std::clamp(at - fit / 2, 0, std::max(0, (int)shown.size() - fit));
    for (int i = 0; i < fit && first + i < (int)shown.size(); ++i) {
        const float yy = wy1 + 12 * s + i * rh_; const bool on = first + i == at;
        if (on) p.box(x0, yy, x1, yy + rh_ - 2 * s, C_SEL, 5);
        p.text(on ? g_bold : g_regular, 15, x0 + 12 * s, yy + 2 * s, on ? C_TEXT : C_DIM, all[(size_t)shown[(size_t)(first + i)]].name.c_str());
        if (on && head >= 0) p.right(g_bold, 13, x1 - 12 * s, yy + 3 * s, C_YELLOW, "PLAYING");
    }
}
}  // namespace sfx

// ---------------------------------------------------------------------------
// Model naar OBJ
// ---------------------------------------------------------------------------
struct ObjPart { std::vector<uint8_t> raw; std::vector<std::array<float, 5>> sub; std::string file; int index; };   // sub: eerste, aantal, x, y, z
bool write_obj(const std::string &dir, const std::string &name, const std::vector<ObjPart> &parts) {
    FILE *o = open_utf8((dir + name + ".obj").c_str(), "wb"), *m = open_utf8((dir + name + ".mtl").c_str(), "wb");
    bool ok = o && m; int base = 1;
    if (ok) std::fprintf(o, "# Battle & Chase Remaster by Mr. Brent\nmtllib %s.mtl\n", name.c_str());
    for (size_t k = 0; ok && k < parts.size(); ++k) {
        const ObjPart &q = parts[k];
        const std::string mat = name + "_" + std::to_string(k + 1);
        std::vector<uint8_t> d; DecodedTextureImage im; std::string err;
        ok = read_file(exe_path(("studio/" + q.file).c_str()), d);
        size_t at = 8; uint32_t len = 0;
        for (int i = 0; ok && i <= q.index; ++i) { if (at + 40 > d.size()) { ok = false; break; } std::memcpy(&len, &d[at], 4); if (i < q.index) at += 4 + ((len + 3) & ~3u); }
        if (!ok) break;
        uint32_t h[3]; std::memcpy(h, &d[at + 28], 12);                       // plaatje, hoekpunten, delen
        const size_t io = at + 44 + (size_t)h[2] * 4 + (size_t)h[1] * 10;
        ok = io + h[0] <= d.size() && texture_image_decode(&d[io], h[0], TEXTURE_IMAGE_DEFAULT_DECODED_BUDGET, im, err) && save_png(dir + mat + ".png", im);
        std::fprintf(m, "newmtl %s\nKa 1 1 1\nKd 1 1 1\nKs 0 0 0\nillum 1\nmap_Kd %s.png\nmap_d %s.png\n\n", mat.c_str(), mat.c_str(), mat.c_str());
        const std::vector<float> tbn = studio::make_tbn(q.raw.data(), (int)(q.raw.size() / 10));
        for (size_t s = 0; s < q.sub.size(); ++s) {
            const int first = (int)q.sub[s][0], n = (int)q.sub[s][1];
            std::fprintf(o, "o %s_%d\nusemtl %s\n", mat.c_str(), (int)s + 1, mat.c_str());
            // Het spel heeft y omlaag en z van je af; OBJ heeft y omhoog en z naar je toe.
            for (int i = first; i < first + n; ++i) {
                int16_t v[3]; uint16_t t[2]; std::memcpy(v, &q.raw[(size_t)i * 10], 6); std::memcpy(t, &q.raw[(size_t)i * 10 + 6], 4);
                std::fprintf(o, "v %.4f %.4f %.4f\nvt %.6f %.6f\nvn %.4f %.4f %.4f\n", (v[0] + q.sub[s][2]) * .01, -(v[1] + q.sub[s][3]) * .01, -(v[2] + q.sub[s][4]) * .01,
                             t[0] / 65535.0, 1.0 - t[1] / 65535.0, -tbn[(size_t)i * 7], tbn[(size_t)i * 7 + 1], tbn[(size_t)i * 7 + 2]);
            }
            for (int i = 0; i + 2 < n; i += 3)
                std::fprintf(o, "f %d/%d/%d %d/%d/%d %d/%d/%d\n", base + i, base + i, base + i, base + i + 2, base + i + 2, base + i + 2, base + i + 1, base + i + 1, base + i + 1);
            base += n;
        }
    }
    if (o) { ok = !std::ferror(o) && ok; std::fclose(o); }
    if (m) std::fclose(m);
    return ok;
}
void export_model() {
    using namespace studio;
    std::vector<ObjPart> parts; std::vector<const Part *> seen;
    for (const Piece &q : shown_pieces) {                                    // wat er nu getekend wordt
        size_t k = 0; while (k < seen.size() && seen[k] != q.p) ++k;
        if (k == seen.size()) { seen.push_back(q.p); parts.push_back({q.p->raw, {}, q.p->file, q.p->index}); }
        parts[k].sub.push_back({(float)q.p->first[(size_t)q.sub], (float)q.p->count[(size_t)q.sub], q.x, q.y, q.z});
    }
    if (parts.empty()) { say("Nothing to export yet."); return; }
    char t[64];
    if (studio::kind == K_CARS) {
        bool same = true; for (int c : car) same = same && c == car[0];
        std::snprintf(t, sizeof t, "car_%s%s", kCars[std::clamp(car[0], 0, 12)], same ? "" : "_custom");
    } else if (studio::kind == K_PARTS) std::snprintf(t, sizeof t, "%s_%s", studio::kParts[std::clamp(part, 0, 4)], kCars[std::clamp(car[part], 0, 12)]);
    else if (studio::kind == K_DECOR) std::snprintf(t, sizeof t, "object_%02d", decor);
    else std::snprintf(t, sizeof t, "track_%02d", track + 1);
    const std::string name = safe(t);
    if (!worker.run([parts, name](Worker &w) {
        const bool ok = write_obj(export_dir(("models/" + name).c_str()), name, parts);
        w.say_(ok ? "Saved to export/models/" + name : "Exporting failed.");
    })) say("Still busy with the previous job.");
}

// ---------------------------------------------------------------------------
// HD setup: maakt alles uit de disc van de speler (maker.h). Eenmalig.
// ---------------------------------------------------------------------------
namespace setup {
std::unique_ptr<maker::Maker> job; std::thread thread; std::atomic<int> state{0};   // 0 kiezen, 1 bezig, 2 klaar, 3 mislukt
std::string disc, problem; bool start_after = false, have_pick = false; std::string picked; std::mutex mu;
uint64_t began = 0; int row = 0; bool fresh = false;
float eta = 0;
bool needed() {
    if (const int b = maker::built(exe_path("studio"))) return b != maker::kBuild;
    return tex::exists(exe_path("studio/setup.bcr")) && !(tex::exists(exe_path("studio/textures.bct")) && tex::exists(exe_path("studio/auto_00.bcs")) && tex::exists(exe_path("mods/texture-packs/SLES-00766/replacements/claude")));
}
void find_disc() {                                                        // dezelfde disc als in de launcher
    if (!disc.empty()) return;
    std::vector<uint8_t> d;
    if (!read_file(exe_path("disc.cfg"), d)) return;
    std::string p(d.begin(), d.end());
    while (!p.empty() && (unsigned char)p.back() <= ' ') p.pop_back();
    if (p.empty()) return;
    if (!tex::exists(p)) p = exe_path(p.c_str());
    if (tex::exists(p)) disc = p;
}
void end() { if (job) job->stop = true; if (thread.joinable()) thread.join(); job.reset(); if (state == 1) state = 0; }
void fresh_job() {
    maker::chd_reader = {iso_open, iso_read_sector, iso_close};
    end(); problem.clear(); job = std::make_unique<maker::Maker>();
    job->disc = disc; job->recipe = exe_path("studio/setup.bcr"); job->net = exe_path("studio/upscale.net");
    job->pack = exe_path("mods/texture-packs/SLES-00766"); job->studio = exe_path("studio"); job->avx2 = SDL_HasAVX2();
    job->decode = [](const maker::Bytes &d, int &w, int &h, maker::Bytes &o) {
        DecodedTextureImage im; std::string err;
        if (!texture_image_decode(d.data(), d.size(), TEXTURE_IMAGE_DEFAULT_DECODED_BUDGET, im, err)) return false;
        w = (int)im.width; h = (int)im.height; o.assign(im.rgba.begin(), im.rgba.end()); return true;
    };
}
void start() {
    fresh_job();
    began = SDL_GetTicks(); eta = 0; state = 1; logline("HD setup begint: %s", disc.c_str());
    thread = std::thread([] { bool ok = false; try { ok = job->run(); } catch (const std::exception &) { job->fail("Not enough memory. Close other programs and try again."); } state = ok ? 2 : 3; });
}
void SDLCALL on_pick(void *, const char *const *files, int) {             // kan op een andere thread komen
    if (!files || !files[0]) return;
    std::lock_guard<std::mutex> l(mu); picked = files[0]; have_pick = true;
}
void choose(bool go_on) {
    static const SDL_DialogFileFilter kinds[] = {{"PlayStation disc (.cue, .bin, .chd)", "cue;bin;img;iso;chd"}};
    start_after = go_on; SDL_ShowOpenFileDialog(on_pick, nullptr, freecam::window, kinds, 1, nullptr, false);
}
void poll() {                                                             // thread van de toetsen
    std::string p;
    { std::lock_guard<std::mutex> l(mu); if (have_pick) { p = picked; have_pick = false; } }
    if (!p.empty()) { disc = p; problem.clear(); if (state == 3) state = 0; if (start_after && state == 0) start(); }
    static int seen = 0; const int s = state;
    if (s == seen) return;
    seen = s;
    if (s >= 2 && thread.joinable()) thread.join();
    if (s == 2) { logline("HD setup klaar in %.0f s", (double)(SDL_GetTicks() - began) * 1e-3); tex::tried = sfx::tried = false; fresh = true; g_hd = 1; g_setup_later = 0; prefs_save(); hd_apply(); row = 0; }
    if (s == 3) { std::lock_guard<std::mutex> l(job->lock); problem = job->error; logline("HD setup gestopt: %s", problem.c_str()); if (problem.empty()) state = seen = 0; }
}
int rows() { return state == 1 ? 1 : state == 2 ? 1 : 3; }
void act(int r) {
    if (state == 1) { job->stop = true; return; }                          // stoppen; later gaat hij verder
    if (state == 2) { state = 0; set_open(false); return; }
    if (r == 0) { if (disc.empty()) choose(true); else start(); }
    else if (r == 1) choose(false);
    else { g_setup_later = 1; prefs_save(); set_open(false); host_osd_push("You can do this later: key M, tab IMAGE, HD setup", 6000); }
}
void draw(const Pen &p, float w, float h, float t) {
    const float s = p.s; const int st = state; find_disc();
    if (fresh) { fresh = false; for (auto &m : studio::cache) studio::drop(m); studio::cache.clear(); }   // tekenthread: hier mag dat
    p.d->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, h), IM_COL32(4, 14, 44, 255), IM_COL32(4, 14, 44, 255), IM_COL32(0, 74, 170, 255), IM_COL32(0, 74, 170, 255));
    const float q = 40 * s, off = std::fmod(t * 14 * s, q * 2);
    for (float y = -q * 2 + off; y < h; y += q) for (float x = -q * 2 + off + ((int)std::lround((y - off) / q) & 1 ? q : 0); x < w; x += q * 2) p.box(x, y, x + q, y + q, IM_COL32(255, 255, 255, 9));
    auto mid = [&](ImFont *f, float z, float y, ImU32 c, const char *u) { p.text(f, z, (w - p.width(f, z, u)) * .5f, y * s, c, u); };
    mid(g_bold, 44, 34, C_YELLOW, "HD SETUP");
    const float bw = 440 * s, x0 = (w - bw) * .5f, x1 = x0 + bw; char u[200];
    auto button = [&](float y, float tall, bool on, const char *a, const char *b) {
        p.box(x0, y * s, x1, (y + tall) * s, on ? IM_COL32(0, 112, 226, 240) : IM_COL32(8, 18, 46, 225), 10);
        p.d->AddRect(ImVec2(x0, y * s), ImVec2(x1, (y + tall) * s), on ? C_YELLOW : C_HEAD, 10 * s, 0, (on ? 3.5f : 2) * s);
        p.text(g_bold, 22, x0 + (bw - p.width(g_bold, 22, a)) * .5f, (y + (b ? 8 : (tall - 27) * .5f)) * s, C_TEXT, a);
        if (b) { float z = 14; while (z > 7 && p.width(g_regular, z, b) > bw - 24 * s) z -= .5f; p.text(g_regular, z, x0 + (bw - p.width(g_regular, z, b)) * .5f, (y + 37) * s, on ? C_TEXT : C_DIM, b); }
    };
    if (st == 1) {
        static const char *const what[] = {"Reading your disc...", "Collecting sounds and textures...", "Making HD textures...", "Building the 3D models...", "Almost done..."};
        const float f = std::clamp((float)((double)job->done / (double)std::max<uint64_t>(1, job->total)), 0.0f, 1.0f), sec = (float)(SDL_GetTicks() - began) * 1e-3f;
        mid(g_bold, 22, 122, C_TEXT, what[std::clamp((int)job->stage, 0, 4)]);
        p.box(x0, 166 * s, x1, 200 * s, IM_COL32(8, 18, 46, 235), 17);
        if (f > 0.04f) { p.box(x0 + 4 * s, 170 * s, x0 + 4 * s + (bw - 8 * s) * f, 196 * s, C_CYAN, 13); const float g = x0 + 4 * s + (bw - 8 * s) * f * (.5f + .5f * std::sin(t * 2)); p.box(std::max(x0 + 14 * s, g - 30 * s), 174 * s, std::max(x0 + 14 * s, g - 6 * s), 178 * s, IM_COL32(255, 255, 255, 120), 2); }
        std::snprintf(u, sizeof u, "%d%%", (int)(f * 100)); mid(g_bold, 20, 209, C_YELLOW, u);
        if (f > 0.03f && sec > 8) { const float left = sec / f * (1 - f); eta = eta > 0 ? eta + (left - eta) * .02f : left; const int m = (int)std::ceil(eta / 60); if (m > 1) std::snprintf(u, sizeof u, "%d of %d textures   -   about %d minutes left", (int)job->made, (int)job->count, m); else std::snprintf(u, sizeof u, "%d of %d textures   -   less than a minute left", (int)job->made, (int)job->count); } else std::snprintf(u, sizeof u, "Working out how long this takes...");
        mid(g_regular, 16, 240, C_TEXT, u);
        button(290, 46, true, job->stop ? "Stopping..." : "Stop for now", nullptr);
        mid(g_regular, 15, 350, C_DIM, "You only do this once. If you stop, it continues here next time.");
    } else if (st == 2) {
        mid(g_bold, 34, 140, C_TEXT, "ALL DONE!");
        mid(g_regular, 18, 196, C_TEXT, "HD textures, 3D models and sounds are ready.");
        button(250, 56, true, "Start the game", nullptr);
    } else {
        mid(g_regular, 17, 98, C_TEXT, "Your own disc is turned into HD textures, 3D models and sounds.");
        std::string d = disc; const size_t cut = d.find_last_of("/\\"); if (cut != std::string::npos) d = d.substr(cut + 1);
        button(140, 64, row == 0, "Make HD textures", "Only once. Takes some minutes and about 600 MB of space.");
        button(214, 64, row == 1, "Select disc", disc.empty() ? "European version, SLES-00766 (.cue or .bin)" : ("Disc: " + d).c_str());
        button(288, 46, row == 2, "Play without HD textures", nullptr);
        if (!problem.empty()) { float z = 17; while (z > 8 && p.width(g_bold, z, problem.c_str()) > w - 30 * s) z -= .5f; mid(g_bold, z, 352, IM_COL32(255, 120, 100, 255), problem.c_str()); }
    }
    draw_logo(p, 12 * s, h - 132 * s, 120 * s);
    { const char *a = "Made possible by", *b = "MrBrentSke"; const float wa = p.width(g_regular, 15, a) + 7 * s, wb = p.width(g_bold, 20, b), x = (w - wa - wb) * .5f; p.text(g_regular, 15, x, h - 66 * s, C_TEXT, a); p.text(g_bold, 20, x + wa, h - 70.5f * s, C_YELLOW, b); }
    const char *foot = st == 0 || st == 3 ? "Up / Down: choose    Enter or X: select    Esc or Circle: play" : "Enter or X: select";
    p.text(g_regular, 14, (w - p.width(g_regular, 14, foot)) * .5f, h - 34 * s, C_DIM, foot);
}
// Zelfde werk zonder venster, voor een launcher: voortgang op stdout, 0 als het gelukt is.
int prepare(const char *path) {
    auto line = [](double f, const char *u) { std::printf("progress %.3f %s\n", f, u); std::fflush(stdout); };
    if (!needed()) { line(1, "Already built"); return 0; }
    if (!path || !*path) { std::printf("No disc was given. Use --prepare --game=<your disc.cue>\n"); std::fflush(stdout); return 2; }
    disc = path; fresh_job(); std::atomic<int> result{0};
    std::thread t([&] { bool ok = false; try { ok = job->run(); } catch (const std::exception &) { job->fail("Not enough memory. Close other programs and try again."); } result = ok ? 1 : 2; });
    static const char *const what[] = {"Reading your disc", "Collecting sounds and textures", "Making HD textures", "Building the 3D models", "Almost done"};
    int last = -1; uint64_t told = 0;
    while (!result) {
        SDL_DelayNS(200000000ull);
        const double f = std::clamp((double)job->done / (double)std::max<uint64_t>(1, job->total), 0.0, 0.99);
        const int key = (int)job->stage * 1000 + (int)(f * 200); const uint64_t now = SDL_GetTicks();
        if (key == last && now - told < 20000) continue;
        last = key; told = now; char u[120];
        if (job->stage == 2) std::snprintf(u, sizeof u, "Making HD textures (%d of %d)", (int)job->made, (int)job->count);
        else std::snprintf(u, sizeof u, "%s", what[std::clamp((int)job->stage, 0, 4)]);
        line(f, u);
    }
    t.join();
    if (result == 1) { line(1, "Done"); return 0; }
    std::string why; bool wrong; { std::lock_guard<std::mutex> l(job->lock); why = job->error; wrong = job->wrong_disc; }
    if (why.empty()) why = "The setup stopped.";
    std::printf(wrong ? "wrong-input game %s\n" : "%s\n", why.c_str()); std::fflush(stdout);
    return 1;
}
}  // namespace setup

// ---------------------------------------------------------------------------
// Schermen
// ---------------------------------------------------------------------------
constexpr float kSplash = 7.0f;                    // naam van de maker bij het opstarten
uint64_t splash_from = 0;
void leave();
void enter(int s) {
    back_to = screen == S_COOL || (screen == S_NONE && s == S_COOL) ? S_COOL : S_NONE;
    if (s == S_COOL) back_to = S_NONE;
    screen = s; row = 0; cred = 0; last_ns = 0; opened = SDL_GetTicks(); g_status.clear();
    if (g_host && g_host->set_paused) g_host->set_paused(1);
    logline("scherm %d", s);
    if (s == S_TEX) tex::load();
    if (s == S_SFX) sfx::load();
}
void close_all() { sfx::stop(); screen = back_to = S_NONE; }
void leave() {                                      // Esc: een stap terug
    if (screen == S_COOL) { set_open(false); return; }
    sfx::stop(); row = 0;
    screen = back_to; back_to = S_NONE; opened = SDL_GetTicks();
    if (screen == S_NONE) on_pause();
}
#include "look.h"
std::vector<Row> list() { return screen == S_TEX ? tex::list() : sfx::list(); }
void step(int d) {
    if (screen == S_TEX && !tex::shown.empty()) { const int n = (int)tex::shown.size(); tex::at = (tex::at + d + n) % n; tex::on_at(); }
    if (screen == S_SFX && !sfx::shown.empty()) { const int n = (int)sfx::shown.size(); sfx::at = (sfx::at + d + n) % n; sfx::on_at(); }
}
void go(Nav n) {
    if (screen == S_LOOK) { look::go(n); return; }
    if (screen == S_SETUP) {
        const int k = setup::rows();
        if (n == N_OK) setup::act(setup::row);
        else if (n == N_UP) setup::row = (setup::row + k - 1) % k;
        else if (n == N_DOWN) setup::row = (setup::row + 1) % k;
        else if (n == N_BACK && setup::state != 1) { if (setup::state == 2) setup::state = 0; set_open(false); }
        return;
    }
    if (n == N_BACK) { leave(); return; }
    if (screen == S_COOL) {
        if (n == N_LEFT || n == N_UP || n == N_PREV) cool = (cool + 3) % 4;
        else if (n == N_RIGHT || n == N_DOWN || n == N_NEXT) cool = (cool + 1) % 4;
        else if (n == N_OK) { if (cool == 0) studio::enter(studio::K_CARS, 0); else enter(cool == 1 ? S_TEX : cool == 2 ? S_SFX : S_CREDITS); }
        return;
    }
    if (screen == S_CREDITS) { if (n == N_OK) leave(); else cred += n == N_UP ? -1.5f : n == N_DOWN ? 1.5f : 0; return; }
    const std::vector<Row> r = list(); const int count = (int)r.size();
    row = std::clamp(row, 0, count - 1);
    switch (n) {
    case N_UP:    row = (row + count - 1) % count; break;
    case N_DOWN:  row = (row + 1) % count; break;
    case N_LEFT:  if (r[(size_t)row].kind != ACTION) adjust(r[(size_t)row], -1); break;
    case N_RIGHT: if (r[(size_t)row].kind != ACTION) adjust(r[(size_t)row], +1); break;
    case N_PREV:  step(-1); break;
    case N_NEXT:  step(+1); break;
    case N_OK:    if (r[(size_t)row].kind == VALUE) { if (screen == S_SFX) sfx::play(); else adjust(r[(size_t)row], +1); } else accept(r[(size_t)row]); break;
    default: break;
    }
    row = std::clamp(row, 0, (int)list().size() - 1);
}
int event(const SDL_Event &e) {
    tex::poll(); setup::poll();
    const bool early = SDL_GetTicks() - opened < 250;
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN: {
        const bool once = !e.key.repeat;
        switch (e.key.key) {
        case SDLK_UP: go(N_UP); break;       case SDLK_DOWN: go(N_DOWN); break;
        case SDLK_LEFT: go(N_LEFT); break;   case SDLK_RIGHT: go(N_RIGHT); break;
        case SDLK_PAGEUP: go(N_PREV); break; case SDLK_PAGEDOWN: go(N_NEXT); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_X: if (once && !early) go(N_OK); break;
        case SDLK_SPACE: if (once && !early) { if (screen == S_SFX) sfx::play(); else go(N_OK); } break;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: if (once) go(N_BACK); break;
        default: break;
        }
        return 1;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        switch (e.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: go(N_UP); break;     case SDL_GAMEPAD_BUTTON_DPAD_DOWN: go(N_DOWN); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: go(N_LEFT); break; case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: go(N_RIGHT); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: if (!early) go(N_OK); break;
        case SDL_GAMEPAD_BUTTON_EAST: go(N_BACK); break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: go(N_PREV); break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: go(N_NEXT); break;
        default: break;
        }
        return 1;
    case SDL_EVENT_MOUSE_WHEEL:
        if (screen == S_TEX) tex::zoom = std::clamp(tex::zoom * std::pow(1.15f, e.wheel.y), 0.5f, 24.0f); else if (screen == S_SFX) step(e.wheel.y > 0 ? -1 : 1);
        return 1;
    case SDL_EVENT_MOUSE_MOTION:
        if (screen == S_LOOK) return look::mouse(e, early);
        if (screen == S_TEX && e.motion.state) { tex::px += e.motion.xrel * 0.0012f; tex::py += e.motion.yrel * 0.0018f; }
        return 1;
    case SDL_EVENT_DROP_FILE:
        if (screen == S_SETUP && e.drop.data && setup::state != 1) { setup::disc = e.drop.data; setup::problem.clear(); setup::state = 0; return 1; }
        if (screen == S_TEX && e.drop.data) if (const tex::Item *i = tex::now()) { const tex::Item c = *i; tex::put(c, e.drop.data); }
        return 1;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        return screen == S_LOOK ? look::mouse(e, early) : 1;
    case SDL_EVENT_KEY_UP: case SDL_EVENT_TEXT_INPUT: case SDL_EVENT_GAMEPAD_BUTTON_UP: case SDL_EVENT_GAMEPAD_AXIS_MOTION:
     case SDL_EVENT_MOUSE_BUTTON_UP: return 1;
    default: return 0;
    }
}

// Eigen tekeningetjes voor de vier tegels.
void icon(const Pen &p, int k, float cx, float cy, float r, ImU32 c, float t) {
    const float w = std::max(2.0f, r * 0.06f);
    if (k == 0) {                                                     // draaiende kubus
        ImVec2 v[8];
        for (int i = 0; i < 8; ++i) {
            const float x = i & 1 ? .58f : -.58f, y = i & 2 ? .58f : -.58f, z = i & 4 ? .58f : -.58f, a = t * .8f;
            const float X = x * std::cos(a) + z * std::sin(a), Z = -x * std::sin(a) + z * std::cos(a);
            v[i] = ImVec2(cx + X * r, cy + (y * .92f + Z * .38f) * r);
        }
        for (int i = 0; i < 8; ++i) for (int b = 1; b < 8; b <<= 1) if (!(i & b)) p.d->AddLine(v[i], v[i | b], c, w);
    } else if (k == 1) {                                              // schilderijtje
        p.d->AddRect(ImVec2(cx - r * .85f, cy - r * .68f), ImVec2(cx + r * .85f, cy + r * .68f), c, r * .1f, 0, w);
        p.d->AddCircleFilled(ImVec2(cx + r * .4f, cy - r * .3f), r * .14f, C_YELLOW);
        p.d->AddTriangleFilled(ImVec2(cx - r * .7f, cy + r * .52f), ImVec2(cx - r * .18f, cy - r * .25f), ImVec2(cx + r * .3f, cy + r * .52f), c);
        p.d->AddTriangleFilled(ImVec2(cx + r * .05f, cy + r * .52f), ImVec2(cx + r * .38f, cy + r * .05f), ImVec2(cx + r * .72f, cy + r * .52f), C_DIM);
    } else if (k == 2) {                                              // luidspreker
        p.d->AddRectFilled(ImVec2(cx - r * .8f, cy - r * .25f), ImVec2(cx - r * .45f, cy + r * .25f), c);
        p.d->AddTriangleFilled(ImVec2(cx - r * .62f, cy), ImVec2(cx - r * .05f, cy - r * .62f), ImVec2(cx - r * .05f, cy + r * .62f), c);
        for (int i = 0; i < 3; ++i) {
            const float q = r * (.28f + .22f * i);
            p.d->PathArcTo(ImVec2(cx + r * .02f, cy), q, -.8f, .8f, 20);
            p.d->PathStroke(std::fmod(t * 1.6f, 3.0f) > (float)i ? C_YELLOW : C_DIM, 0, w);
        }
    } else {                                                          // ster
        ImVec2 v[10];
        for (int i = 0; i < 10; ++i) { const float q = (i & 1 ? .36f : .85f) * r, a = -1.5708f + i * .62832f; v[i] = ImVec2(cx + std::cos(a) * q, cy + std::sin(a) * q); }
        for (int i = 0; i < 10; ++i) p.d->AddTriangleFilled(ImVec2(cx, cy), v[i], v[(i + 1) % 10], k == 3 ? C_YELLOW : c);
    }
}
void draw_cool(const Pen &p, float w, float h, float t) {
    const float s = p.s;
    static const char *const name[] = {"MODEL VIEWER", "TEXTURE VIEWER", "SOUND EFFECTS", "CREDITS"};
    static const char *const help[] = {"All cars, parts and tracks in 3D. Export them as OBJ.", "Every texture of the game. Dump, edit and load your own.",
                                       "Play every sound, voice and commentator line.", "Who made all this?"};
    p.d->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, h), IM_COL32(4, 14, 44, 255), IM_COL32(4, 14, 44, 255), IM_COL32(0, 74, 170, 255), IM_COL32(0, 74, 170, 255));
    const float q = 40 * s, off = std::fmod(t * 14 * s, q * 2);       // schuivend dambord
    for (float y = -q * 2 + off; y < h; y += q) for (float x = -q * 2 + off + ((int)std::lround((y - off) / q) & 1 ? q : 0); x < w; x += q * 2) p.box(x, y, x + q, y + q, IM_COL32(255, 255, 255, 9));
    p.text(g_bold, 46, (w - p.width(g_bold, 46, "COOL STUFF")) * .5f, 44 * s, C_YELLOW, "COOL STUFF");
    const float cw = 138 * s, gap = 12 * s, x0 = (w - cw * 4 - gap * 3) * .5f, y0 = 138 * s, ch = 190 * s;
    for (int i = 0; i < 4; ++i) {
        const bool on = i == cool; const float x = x0 + i * (cw + gap), up = on ? 8 * s : 0;
        p.box(x, y0 - up, x + cw, y0 + ch - up, on ? IM_COL32(0, 112, 226, 240) : IM_COL32(8, 18, 46, 225), 12);
        p.d->AddRect(ImVec2(x, y0 - up), ImVec2(x + cw, y0 + ch - up), on ? C_YELLOW : C_HEAD, 12 * s, 0, (on ? 4 : 2) * s);
        icon(p, i, x + cw * .5f, y0 + 78 * s - up, 46 * s, on ? C_TEXT : C_CYAN, on ? t : 0.6f);
        p.text(g_bold, 15, x + (cw - p.width(g_bold, 15, name[i])) * .5f, y0 + 150 * s - up, C_TEXT, name[i]);
    }
    p.text(g_regular, 19, (w - p.width(g_regular, 19, help[cool])) * .5f, y0 + ch + 28 * s, C_TEXT, help[cool]);
    const char *u = "Left / Right: choose    Enter or X: open    Esc or Circle: back to the game";
    p.text(g_regular, 14, (w - p.width(g_regular, 14, u)) * .5f, h - 40 * s, C_DIM, u);
}
void draw_credits(const Pen &p, float w, float h, float t) {
    const float s = p.s;
    struct L { float size; ImU32 c; const char *t; };
    static const L k[] = {
        {34, C_YELLOW, "BATTLE & CHASE"}, {22, C_CYAN, "REMASTER"}, {26, 0, ""},
        {15, C_DIM, "CREATED BY"}, {54, C_TEXT, "MR. BRENT"}, {30, 0, ""},
        {15, C_DIM, "PROJECT LEAD AND IDEAS"}, {24, C_TEXT, "Mr. Brent"}, {14, 0, ""},
        {15, C_DIM, "GRAPHICS DIRECTION"}, {24, C_TEXT, "Mr. Brent"}, {14, 0, ""},
        {15, C_DIM, "GAME TESTING"}, {24, C_TEXT, "Mr. Brent"}, {14, 0, ""},
        {15, C_DIM, "DEBUG MENU, STUDIO AND COOL STUFF"}, {24, C_TEXT, "Mr. Brent"}, {14, 0, ""},
        {15, C_DIM, "PROGRAMMING HELP"}, {24, C_TEXT, "Claude"}, {30, 0, ""},
        {15, C_DIM, "BUILT WITH"}, {20, C_TEXT, "PSXRecomp"}, {20, C_TEXT, "SDL and Dear ImGui"}, {14, 0, ""},
        {15, C_DIM, "CHEAT CODE RESEARCH"}, {20, C_TEXT, "DiamondCutter and davintheraven"}, {30, 0, ""},
        {15, C_DIM, "ORIGINAL GAME"}, {20, C_TEXT, "Capcom, 1997"}, {40, 0, ""},
        {22, C_YELLOW, "THANK YOU FOR PLAYING!"},
    };
    p.d->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, h), IM_COL32(2, 4, 14, 255), IM_COL32(2, 4, 14, 255), IM_COL32(0, 34, 92, 255), IM_COL32(0, 34, 92, 255));
    for (int i = 0; i < 90; ++i) {                                    // sterren die voorbij razen
        const float sp = 0.03f + 0.11f * (float)((i * 37) % 10) / 10, x = 1.0f - std::fmod((float)((i * 7919) % 1000) / 1000 + t * sp, 1.0f), y = (float)((i * 104729) % 997) / 997;
        if (y > .93f && x < .3f) continue;
        p.box(x * w, y * h, x * w + (4 + sp * 160) * s, y * h + 1.4f * s, IM_COL32(150, 200, 255, (int)((40 + sp * 900) * (std::fabs(x - .5f) < .24f ? .22f : 1.0f))));
    }
    float all = 0; for (const L &l : k) all += l.size * 1.28f * s;
    const float span = all + h * .75f;
    float y = h * .30f - std::fmod(std::max(cred, 0.0f) * 34 * s, span);
    for (int round = 0; round < 2; ++round, y += span - all) for (const L &l : k) {
        if (l.c && y > -80 * s && y < h) { const float a = std::clamp(std::min(y, h - y - l.size * s) / (50 * s) + .2f, 0.0f, 1.0f);
            p.text(g_bold, l.size, (w - p.width(g_bold, l.size, l.t)) * .5f, y, (l.c & 0x00FFFFFFu) | (ImU32)(a * 255) << 24, l.t); }
        y += l.size * 1.28f * s;
    }
    p.text(g_regular, 13, 16 * s, h - 28 * s, C_DIM, "Up / Down: scroll    Esc: back");
}
void status(const Pen &p, float x0, float y) {                         // melding of voortgang
    char t[96]; const std::string done = worker.told();
    if (!done.empty() && !worker.busy && done != worker_seen) { say(done.c_str()); worker_seen = done; }
    if (worker.busy) {
        worker_seen.clear();
        const int n = worker.total, d = worker.done;
        if (n > 1) std::snprintf(t, sizeof t, "Working... %d of %d", d, n); else std::snprintf(t, sizeof t, "Working...");
        p.text(g_bold, 15, x0, y, C_YELLOW, t);
    } else if (!g_status.empty() && SDL_GetTicks() < g_status_until) p.text(g_bold, 15, x0, y, C_YELLOW, g_status.c_str());
}
void draw(const Pen &big, float w, float h) {
    const uint64_t n = SDL_GetTicksNS(); const float dt = last_ns ? std::min((float)((double)(n - last_ns) * 1e-9), .1f) : 0; last_ns = n; cred += dt;
    const float t = (float)std::fmod((double)n * 1e-9, 3600.0);
    if (screen == S_COOL) { draw_cool(big, w, h, t); return; }
    if (screen == S_CREDITS) { draw_credits(big, w, h, t); return; }
    if (screen == S_SETUP) { setup::draw(big, w, h, t); return; }
    if (screen == S_LOOK) { look::draw(big, w, h, t); return; }
    const Pen p{big.d, big.s * 0.80f}; const float s = p.s;
    p.d->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, h), IM_COL32(10, 14, 28, 255), IM_COL32(10, 14, 28, 255), IM_COL32(8, 34, 78, 255), IM_COL32(8, 34, 78, 255));
    const std::vector<Row> r = list(); row = std::clamp(row, 0, (int)r.size() - 1);
    const float pw = 310 * s, rh_ = 29 * s, x0 = 14 * s, y0 = 14 * s, x1 = x0 + pw, y1 = y0 + 54 * s + rh_ * r.size() + 60 * s;
    p.box(x0, y0, x1, y1, IM_COL32(8, 16, 38, 215), 10);
    p.d->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y0 + 42 * s), C_HEAD, 10 * s, ImDrawFlags_RoundCornersTop);
    p.text(g_bold, 22, x0 + 14 * s, y0 + 8 * s, C_TEXT, screen == S_TEX ? "TEXTURE VIEWER" : "SOUND EFFECTS");
    for (int i = 0; i < (int)r.size(); ++i) draw_row(p, r[(size_t)i], i == row, x0 + 6 * s, x1 - 6 * s, y0 + 48 * s + rh_ * i, rh_);
    p.text(g_regular, 13.5f, x0 + 14 * s, y1 - 54 * s, C_TEXT, r[(size_t)row].help);
    status(p, x0 + 14 * s, y1 - 30 * s);
    if (screen == S_TEX) tex::draw(p, x1 + 16 * s, y0 + 4 * s, w - 16 * s, h - 46 * s);
    else                 sfx::draw(p, x1 + 16 * s, y0 + 4 * s, w - 16 * s, h - 46 * s);
    p.text(g_regular, 14, x1 + 16 * s, h - 30 * s, C_DIM, screen == S_TEX ? "Page Up / Down: previous / next    Wheel: zoom    Drag: move    Esc: back"
                                                                         : "Space: play    Page Up / Down: previous / next    Esc: back");
}

// De knop in het hoofdmenu van het spel: zelfde letters als de andere regels.
Tex label; bool label_tried = false;
void draw_title(const Pen &p, float w, float h) {
    const float k = std::min(h / 240.0f, w / 320.0f), ox = (w - 320 * k) * .5f, oy = (h - 240 * k) * .5f;
    if (!label_tried) { label_tried = true; DecodedTextureImage im; std::string err; if (load_image(exe_path("studio/cool_stuff.png"), im, err)) label = upload(im, false); }
    const float x = ox + (90.625f - 1.25f) * k, y = oy + (194.75f - 1.25f) * k;
    if (label.id) p.d->AddImage((ImTextureID)(intptr_t)label.id, ImVec2(x, y), ImVec2(x + label.w / 8.0f * k, y + label.h / 8.0f * k));
    else p.d->AddText(g_bold, 14 * k, ImVec2(x, y), C_YELLOW, "COOL STUFF");
}
// Bij het opstarten: een paar tellen onderaan, rustig in en uit.
bool splash_on() {
    const uint64_t now = SDL_GetTicks();
    if (!splash_from) splash_from = now;
    // Staat het hoofdmenu er al? Dan rustig weg, anders bedekt hij de keuzes.
    const uint64_t tail = (uint64_t)((kSplash - 0.9f) * 1000.0f);
    if (title_label() && now - splash_from < tail) splash_from = now > tail ? now - tail : 1;
    return (float)(now - splash_from) * 1e-3f < kSplash;
}
void draw_splash(const Pen &p, float w, float h) {
    const float t = (float)(SDL_GetTicks() - splash_from) * 1e-3f, a = std::clamp(std::min((t - 0.6f) / 0.7f, (kSplash - t) / 0.9f), 0.0f, 1.0f), s = p.s;
    if (a <= 0) return;
    auto fade = [&](ImU32 c) { return (c & 0x00FFFFFFu) | (ImU32)((float)(c >> 24) * a) << 24; };
    const char *l = "MADE POSSIBLE BY", *n = "MrBrentSke";
    const float wl = p.width(g_regular, 16, l), wn = p.width(g_bold, 40, n), bw = std::max(wl, wn) + 60 * s, x = (w - bw) * .5f, y = h - 118 * s;
    const float L = 290 * s;
    if (draw_logo(p, (w - L) * .5f, h - L - 12 * s, L, a)) {
        const float ty = h - L - 46 * s, tw = wl + 32 * s;
        p.box((w - tw) * .5f, ty, (w + tw) * .5f, ty + 30 * s, fade(IM_COL32(8, 8, 10, 225)), 15);
        p.text(g_regular, 16, (w - wl) * .5f, ty + 5 * s, fade(C_YELLOW), l);
        return;
    }
    p.box(x, y, x + bw, y + 88 * s, fade(IM_COL32(4, 14, 44, 225)), 12);
    p.d->AddRect(ImVec2(x, y), ImVec2(x + bw, y + 88 * s), fade(C_HEAD), 12 * s, 0, 2 * s);
    p.text(g_regular, 16, (w - wl) * .5f, y + 10 * s, fade(C_TEXT), l);
    p.text(g_bold, 40, (w - wn) * .5f, y + 30 * s, fade(C_YELLOW), n);
}
void free_gl() { tex::free_gl(); look::free_gl(); drop(label); label_tried = false; drop(maker_logo); maker_tried = false; }
}  // namespace extras
