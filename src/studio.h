// STUDIO: bekijkt de modellen van het spel, los van het spel zelf.
// Wordt ingevoegd in debug_menu.cpp. De modellen staan naast het spel in de map
// "studio" (gemaakt van de eigen schijf, met de HD-texturen erin gebakken).
#pragma once
#include "studio_parts.inc"

namespace studio {

// --- OpenGL, alleen wat we nodig hebben -------------------------------------
typedef unsigned U; typedef int I; typedef ptrdiff_t P;
#define STUDIO_GL(X) \
    X(void, glTexImage3D, U, I, I, I, I, I, I, U, U, const void *) X(void, glTexSubImage3D, U, I, I, I, I, I, I, I, U, U, const void *) \
    X(void, glUniform3f, I, float, float, float) X(void, glUniform1f, I, float) X(void, glUniform2f, I, float, float) X(void, glUniform2i, I, I, I) X(void, glUniform4fv, I, I, const float *) X(void, glVertexAttrib4f, U, float, float, float, float) X(void, glDisableVertexAttribArray, U) \
    X(void, glGenTextures, I, U *) X(void, glDeleteTextures, I, const U *) X(void, glBindTexture, U, U) \
    X(void, glTexImage2D, U, I, I, I, I, I, U, U, const void *) X(void, glTexParameteri, U, U, I) \
    X(void, glTexParameterf, U, U, float) X(void, glPixelStorei, U, I) X(void, glGenerateMipmap, U) X(void, glActiveTexture, U) \
    X(void, glGenBuffers, I, U *) X(void, glDeleteBuffers, I, const U *) X(void, glBindBuffer, U, U) \
    X(void, glBufferData, U, P, const void *, U) X(void, glGenVertexArrays, I, U *) X(void, glDeleteVertexArrays, I, const U *) \
    X(void, glBindVertexArray, U) X(void, glVertexAttribPointer, U, I, U, unsigned char, I, const void *) X(void, glEnableVertexAttribArray, U) \
    X(U, glCreateShader, U) X(void, glShaderSource, U, I, const char *const *, const I *) X(void, glCompileShader, U) \
    X(void, glGetShaderiv, U, U, I *) X(void, glGetShaderInfoLog, U, I, I *, char *) X(void, glDeleteShader, U) \
    X(U, glCreateProgram, void) X(void, glAttachShader, U, U) X(void, glLinkProgram, U) X(void, glGetProgramiv, U, U, I *) \
    X(void, glDeleteProgram, U) X(void, glUseProgram, U) X(I, glGetUniformLocation, U, const char *) \
    X(void, glUniform1i, I, I) X(void, glUniform4f, I, float, float, float, float) X(void, glUniformMatrix4fv, I, I, unsigned char, const float *) \
    X(void, glGenFramebuffers, I, U *) X(void, glDeleteFramebuffers, I, const U *) X(void, glBindFramebuffer, U, U) \
    X(void, glGenRenderbuffers, I, U *) X(void, glDeleteRenderbuffers, I, const U *) X(void, glBindRenderbuffer, U, U) \
    X(void, glRenderbufferStorageMultisample, U, I, U, I, I) X(void, glFramebufferRenderbuffer, U, U, U, U) \
    X(void, glFramebufferTexture2D, U, U, U, U, I) X(U, glCheckFramebufferStatus, U) \
    X(void, glBlitFramebuffer, I, I, I, I, I, I, I, I, U, U) X(void, glDrawArrays, U, I, I) X(void, glViewport, I, I, I, I) \
    X(void, glClearColor, float, float, float, float) X(void, glClear, U) X(void, glEnable, U) X(void, glDisable, U) \
    X(unsigned char, glIsEnabled, U) X(void, glGetIntegerv, U, I *) X(void, glGetFloatv, U, float *) X(void, glGetBooleanv, U, unsigned char *) \
    X(void, glDepthFunc, U) X(void, glDepthMask, unsigned char) X(void, glColorMask, unsigned char, unsigned char, unsigned char, unsigned char) \
    X(void, glPolygonMode, U, U) X(void, glBlendFuncSeparate, U, U, U, U) X(void, glBlendEquation, U) X(void, glBindSampler, U, U)
#define X(r, n, ...) r (*n)(__VA_ARGS__) = nullptr;
STUDIO_GL(X)
#undef X
bool gl_load() {
    bool ok = true;
#define X(r, n, ...) if (!n) { n = reinterpret_cast<r (*)(__VA_ARGS__)>(SDL_GL_GetProcAddress(#n)); ok = ok && n; }
    STUDIO_GL(X)
#undef X
    return ok;
}

// --- Instellingen -------------------------------------------------------------
enum { K_CARS, K_PARTS, K_DECOR, K_TRACK };
int kind = K_CARS;
int car[5] = {0, 0, 0, 0, 0};                    // carrosserie, hoofd, motor, vleugel, wielen
int whole = 0, part = 0, decor = 0, track = 0;
int spin = 2, explode = 0, wire = 0, lamp = 2, back = 0, disc = 1, fly = 0;
bool active = false, panel = true;
int  row = 0;
float yaw = 3.75f, pitch = 0.28f, dist = 1.0f, panx = 0, pany = 0;
float fx = 0, fy = 0, fz = 0, fyaw = 0, fpitch = 0.15f;
float spin_angle = 0, shift = 0;                 // shift: ruimte voor het paneel
bool  reset_view = true;
bool  held[16] = {};                             // zie enum Held
float axis[6] = {};
enum Held { H_LEFT, H_RIGHT, H_UP, H_DOWN, H_IN, H_OUT, H_FAST, H_RISE, H_FALL };

const char *const kKinds[] = {"Cars", "Single parts", "Garage and scenery", "Tracks"};
const char *const kCars[] = {"Mega Man", "Roll", "Proto Man", "Bass", "Guts Man", "Quick Man", "Ice Man",
                             "Shadow Man", "Napalm Man", "Spring Man", "Dr. Wily", "Extra", "Duo"};
const char *const kParts[] = {"Body", "Head", "Engine", "Wing", "Wheels"};
const char *const kBacks[] = {"Blue", "Dark", "White", "Orange", "Green screen"};

// --- Modellen laden -------------------------------------------------------------
struct Part {
    U tex = 0, mat = 0, vbo = 0, nbo = 0, vao = 0;
    std::vector<int> first, count;
    std::vector<std::array<float, 6>> box;       // per deel: min xyz, max xyz
    std::vector<uint8_t> raw; std::string file; int index = 0;   // voor de OBJ-export
};
struct Model { std::string file; std::vector<Part> parts; uint64_t used = 0; bool ok = false; };
std::vector<Model> cache;
uint64_t tick = 0;
std::string problem;

void drop(Model &m) {
    for (Part &p : m.parts) {
        glDeleteTextures(1, &p.tex); glDeleteTextures(1, &p.mat); glDeleteBuffers(1, &p.vbo); glDeleteBuffers(1, &p.nbo); glDeleteVertexArrays(1, &p.vao);
    }
    m.parts.clear();
}
// PS1-modellen hebben geen normalen. Per driehoek rekenen we de normaal en de
// tangent uit; hoekpunten op dezelfde plek delen een vloeiende normaal, behalve
// over een scherpe rand (zelfde regel als in het spel).
std::vector<float> make_tbn(const uint8_t *v, int n) {
    std::vector<float> o((size_t)n * 7), face((size_t)n * 3);
    auto pos = [&](int i, float *p) { int16_t s[3]; std::memcpy(s, v + (size_t)i * 10, 6); for (int k = 0; k < 3; ++k) p[k] = s[k]; };
    std::unordered_multimap<uint64_t, int> at;
    for (int i = 0; i + 2 < n; i += 3) {
        float a[3], b[3], c[3], e1[3], e2[3], t[3], bt[3]; uint16_t uv[3][2];
        pos(i, a); pos(i + 1, b); pos(i + 2, c);
        for (int k = 0; k < 3; ++k) { std::memcpy(uv[k], v + (size_t)(i + k) * 10 + 6, 4); e1[k] = b[k] - a[k]; e2[k] = c[k] - a[k]; }
        const float f[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        const float u1 = (float)uv[1][0] - uv[0][0], v1 = (float)uv[1][1] - uv[0][1], u2 = (float)uv[2][0] - uv[0][0], v2 = (float)uv[2][1] - uv[0][1];
        const float s = u1 * v2 - u2 * v1 < 0 ? -1.0f : 1.0f;
        for (int k = 0; k < 3; ++k) { t[k] = (e1[k] * v2 - e2[k] * v1) * s; bt[k] = (e2[k] * u1 - e1[k] * u2) * s; }
        const float h = (f[1] * t[2] - f[2] * t[1]) * bt[0] + (f[2] * t[0] - f[0] * t[2]) * bt[1] + (f[0] * t[1] - f[1] * t[0]) * bt[2];
        const float tl = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        for (int k = 0; k < 3; ++k) {
            const size_t j = (size_t)(i + k);
            for (int q = 0; q < 3; ++q) { face[j * 3 + q] = f[q]; o[j * 7 + 3 + q] = tl > 0 ? t[q] / tl : 0; }
            o[j * 7 + 6] = tl > 0 ? (h < 0 ? -1.0f : 1.0f) : 0.0f;
            uint64_t key = 0; std::memcpy(&key, v + j * 10, 6); at.emplace(key, (int)j);
        }
    }
    for (int i = 0; i < n; ++i) {
        const float *f = &face[(size_t)i * 3]; float s[3] = {};
        const float lf = f[0] * f[0] + f[1] * f[1] + f[2] * f[2];
        uint64_t key = 0; std::memcpy(&key, v + (size_t)i * 10, 6);
        const auto r = at.equal_range(key);
        for (auto it = r.first; it != r.second; ++it) {
            const float *g = &face[(size_t)it->second * 3];
            const float d = f[0] * g[0] + f[1] * g[1] + f[2] * g[2], lg = g[0] * g[0] + g[1] * g[1] + g[2] * g[2];
            if (d <= 0 || d * d < 0.45f * lf * lg) continue;
            for (int k = 0; k < 3; ++k) s[k] += g[k];
        }
        const float l = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
        for (int k = 0; k < 3; ++k) o[(size_t)i * 7 + k] = l > 0 ? s[k] / l : (k == 1 ? -1.0f : 0.0f);
    }
    return o;
}
U material(const DecodedTextureImage &im, bool kart) {
    const int w = std::max(1, (int)im.width / 2), h = std::max(1, (int)im.height / 2);
    std::vector<uint8_t> a((size_t)w * h * 4), b(a.size());
    hd_material_build(nullptr, im.rgba.data(), im.width, im.height, im.width * 4, kart, a.data(), b.data());
    U t = 0; glGenTextures(1, &t); glBindTexture(0x8C1A, t);
    glTexImage3D(0x8C1A, 0, 0x8058, w, h, 2, 0, 0x1908, 0x1401, nullptr);
    glTexSubImage3D(0x8C1A, 0, 0, 0, 0, w, h, 1, 0x1908, 0x1401, a.data());
    glTexSubImage3D(0x8C1A, 0, 0, 0, 1, w, h, 1, 0x1908, 0x1401, b.data());
    glTexParameteri(0x8C1A, 0x813D, 2); glGenerateMipmap(0x8C1A);
    glTexParameteri(0x8C1A, 0x2801, 0x2703); glTexParameteri(0x8C1A, 0x2800, 0x2601);
    glTexParameteri(0x8C1A, 0x2802, 0x812F); glTexParameteri(0x8C1A, 0x2803, 0x812F);
    glBindTexture(0x8C1A, 0);
    return t;
}
bool load_file(Model &m) {
    FILE *f = open_utf8(exe_path(("studio/" + m.file).c_str()).c_str(), "rb");
    if (!f) { problem = "File studio/" + m.file + " is missing."; return false; }
    std::vector<uint8_t> d;
    std::fseek(f, 0, SEEK_END); const long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    if (n > 8 && n < 64 << 20) { d.resize((size_t)n); if (std::fread(d.data(), 1, d.size(), f) != d.size()) d.clear(); }
    std::fclose(f);
    problem = "File studio/" + m.file + " is damaged.";
    auto u32 = [&](size_t o) { uint32_t v = 0; if (o + 4 <= d.size()) std::memcpy(&v, &d[o], 4); return v; };
    if (d.size() < 8 || std::memcmp(d.data(), "BCS1", 4)) return false;
    size_t o = 8;
    for (uint32_t k = 0, parts = u32(4); k < parts && k < 16; ++k) {
        const size_t len = u32(o), b = o + 4;
        if (len < 40 || len > d.size() - b) return false;
        const uint32_t img = u32(b + 24), verts = u32(b + 28), subs = u32(b + 32);
        const size_t vo = b + 40 + (size_t)subs * 4, io = vo + (size_t)verts * 10;
        if (subs > 256 || verts > 400000 || io + img > b + len) return false;
        Part p;
        p.raw.assign(d.begin() + (long)vo, d.begin() + (long)(vo + (size_t)verts * 10)); p.file = m.file; p.index = (int)k;
        int at = 0;
        for (uint32_t s = 0; s < subs; ++s) {
            const int c = (int)u32(b + 40 + s * 4);
            if (c < 0 || at + c > (int)verts) { m.parts.push_back(std::move(p)); return false; }
            std::array<float, 6> bx{1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f};
            for (int i = at; i < at + c; ++i) {
                int16_t v[3]; std::memcpy(v, &d[vo + (size_t)i * 10], 6);
                for (int a = 0; a < 3; ++a) { bx[a] = std::min(bx[a], (float)v[a]); bx[a + 3] = std::max(bx[a + 3], (float)v[a]); }
            }
            p.first.push_back(at); p.count.push_back(c); p.box.push_back(bx); at += c;
        }
        DecodedTextureImage im; std::string err;
        if (!texture_image_decode(&d[io], img, TEXTURE_IMAGE_DEFAULT_DECODED_BUDGET * 2, im, err)) { problem = "Texture: " + err; return false; }
        glGenVertexArrays(1, &p.vao); glBindVertexArray(p.vao);
        glGenBuffers(1, &p.vbo); glBindBuffer(0x8892, p.vbo);
        // Het bestand telt 10 bytes per hoekpunt. Niet elke videokaart kan dat
        // lezen, dus geven we gewone getallen van 4 bytes door.
        std::vector<float> plain((size_t)verts * 5);
        for (size_t i = 0; i < verts; ++i) {
            int16_t v[3]; uint16_t t[2];
            std::memcpy(v, &d[vo + i * 10], 6); std::memcpy(t, &d[vo + i * 10 + 6], 4);
            for (int k = 0; k < 3; ++k) plain[i * 5 + k] = v[k];
            for (int k = 0; k < 2; ++k) plain[i * 5 + 3 + k] = t[k] / 65535.0f;
        }
        glBufferData(0x8892, (P)(plain.size() * 4), plain.data(), 0x88E4);
        glVertexAttribPointer(0, 3, 0x1406, 0, 20, nullptr); glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 2, 0x1406, 0, 20, reinterpret_cast<const void *>(12)); glEnableVertexAttribArray(1);
        const std::vector<float> tbn = make_tbn(&d[vo], (int)verts);
        glGenBuffers(1, &p.nbo); glBindBuffer(0x8892, p.nbo);
        glBufferData(0x8892, (P)(tbn.size() * 4), tbn.data(), 0x88E4);
        glVertexAttribPointer(2, 3, 0x1406, 0, 28, nullptr); glEnableVertexAttribArray(2);
        glVertexAttribPointer(3, 4, 0x1406, 0, 28, reinterpret_cast<const void *>(12)); glEnableVertexAttribArray(3);
        p.mat = material(im, m.file.rfind("auto_", 0) == 0);
        glGenTextures(1, &p.tex); glBindTexture(0x0DE1, p.tex);
        glTexImage2D(0x0DE1, 0, 0x8058, (I)im.width, (I)im.height, 0, 0x1908, 0x1401, im.rgba.data());
        glTexParameteri(0x0DE1, 0x813D, 2);                       // niet te klein: tegels liggen naast elkaar
        glGenerateMipmap(0x0DE1);
        glTexParameteri(0x0DE1, 0x2801, 0x2703); glTexParameteri(0x0DE1, 0x2800, 0x2601);
        glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
        glTexParameterf(0x0DE1, 0x84FE, 8.0f);
        m.parts.push_back(std::move(p));
        o = b + ((len + 3) & ~(size_t)3);
    }
    problem.clear();
    return true;
}
const Model *model(const std::string &file) {
    for (Model &m : cache) if (m.file == file) { m.used = ++tick; return m.ok ? &m : nullptr; }
    if (file.rfind("baan_", 0) == 0)                             // circuits zijn groot: 1 tegelijk
        for (size_t i = cache.size(); i-- > 0;)
            if (cache[i].file.rfind("baan_", 0) == 0) { drop(cache[i]); cache.erase(cache.begin() + (long)i); }
    if (cache.size() >= 18) {
        size_t old = 0;
        for (size_t i = 1; i < cache.size(); ++i) if (cache[i].used < cache[old].used) old = i;
        drop(cache[old]); cache.erase(cache.begin() + (long)old);
    }
    cache.reserve(20);
    cache.push_back({});
    Model &m = cache.back();
    m.file = file; m.used = ++tick; m.ok = load_file(m);
    if (!m.ok) drop(m);
    logline("studio: %s %s", file.c_str(), m.ok ? "geladen" : problem.c_str());
    return m.ok ? &m : nullptr;
}

// --- Wat er te zien is ------------------------------------------------------------
struct Piece { const Part *p; int sub; float x, y, z; };
std::vector<Piece> shown_pieces;                 // wat het laatst getekend is
std::string name_of(const char *f, int i) { char t[32]; std::snprintf(t, sizeof t, f, i); return t; }

// Duo past niet op de anderen: dan nemen we de plek van zijn eigen onderdelen.
void place(int body, int slot, int id, float out[3]) {
    if (body == 12) id = 12; else if (id == 12) id = 0;
    for (int a = 0; a < 3; ++a) out[a] = 10.0f * kPartPos[body][slot][id][a];
}
std::vector<Piece> pieces() {
    std::vector<Piece> r;
    auto add = [&](const Model *m, size_t pi, int sub, float x, float y, float z) {
        if (m && pi < m->parts.size() && sub < (int)m->parts[pi].count.size()) r.push_back({&m->parts[pi], sub, x, y, z});
    };
    if (kind == K_CARS) {
        const float e = 1.0f + explode * 0.015f;
        for (int k = 0; k < 5; ++k) {
            const Model *m = model(name_of("auto_%02d.bcs", car[k]));
            if (!m) continue;
            const int subs = (size_t)k < m->parts.size() ? (int)m->parts[k].count.size() : 0;
            for (int s = 0; s < subs; ++s) {
                float q[3] = {0, 0, 0};
                if (k == 0) { if (s < 5) for (int a = 0; a < 3; ++a) q[a] = 10.0f * kBodyPos[car[0]][s][a]; }
                else place(car[0], k == 4 ? 3 + std::min(s, 3) : k - 1, car[k], q);
                const float lift = k == 1 ? explode * 6.0f : k == 4 ? -explode * 2.0f : 0.0f;
                add(m, (size_t)k, s, q[0] * e, q[1] * e - lift, q[2] * e);
            }
        }
    } else if (kind == K_PARTS) {
        const Model *m = model(name_of("auto_%02d.bcs", car[part]));
        const int subs = m && (size_t)part < m->parts.size() ? (int)m->parts[part].count.size() : 0;
        for (int s = 0; s < subs; ++s) {
            float q[3] = {0, 0, 0};
            if (part == 0 && s < 5) for (int a = 0; a < 3; ++a) q[a] = 10.0f * kBodyPos[car[0]][s][a];
            if (part == 4) place(car[4], 3 + std::min(s, 3), car[4], q);
            add(m, (size_t)part, s, q[0], q[1], q[2]);
        }
    } else if (kind == K_DECOR) {
        int n = decor;
        const Model *all[3];                         // alle drie laden, dan klopt het aantal
        for (int f = 0; f < 3; ++f) all[f] = model(name_of("decor_%d.bcs", f));
        for (const Model *m : all) {
            const int subs = m && !m->parts.empty() ? (int)m->parts[0].count.size() : 0;
            if (n < subs) { add(m, 0, n, 0, 0, 0); break; }
            n -= subs;
        }
    } else {
        const Model *m = model(name_of("baan_%02d.bcs", track + 1));
        const int subs = m && !m->parts.empty() ? (int)m->parts[0].count.size() : 0;
        for (int s = 0; s < subs; ++s) add(m, 0, s, 0, 0, 0);
    }
    return r;
}

// --- Tekenen -----------------------------------------------------------------------
U prog = 0, fbo = 0, fbo_tex = 0, rb_color = 0, rb_depth = 0, out_tex = 0, flat_vao = 0, flat_vbo = 0;
int fbw = 0, fbh = 0;
I u_mvp = -1, u_view = -1, u_mode = -1, u_a = -1, u_b = -1, u_pb[8];

void glow_drop();
void free_gl() {
    if (!glDeleteTextures) return;
    shown_pieces.clear();
    for (Model &m : cache) drop(m);
    cache.clear();
    glow_drop();
    if (prog) glDeleteProgram(prog);
    if (fbo) glDeleteFramebuffers(1, &fbo);
    if (fbo_tex) glDeleteFramebuffers(1, &fbo_tex);
    if (rb_color) glDeleteRenderbuffers(1, &rb_color);
    if (rb_depth) glDeleteRenderbuffers(1, &rb_depth);
    if (out_tex) glDeleteTextures(1, &out_tex);
    if (flat_vao) glDeleteVertexArrays(1, &flat_vao);
    if (flat_vbo) glDeleteBuffers(1, &flat_vbo);
    prog = fbo = fbo_tex = rb_color = rb_depth = out_tex = flat_vao = flat_vbo = 0;
    fbw = fbh = 0;
}
bool make_program() {
    static const char *vs =
        "#version 330\n"
        "layout(location=0) in vec3 p; layout(location=1) in vec2 t; layout(location=2) in vec3 n; layout(location=3) in vec4 tg;\n"
        "uniform mat4 mvp, view; out vec2 uv; out vec3 ey; out vec3 lp; out vec3 vn; out vec3 vt; flat out float vs;\n"
        "void main(){ uv=t; lp=p; vn=mat3(view)*n; vt=mat3(view)*tg.xyz; vs=tg.w; ey=(view*vec4(p,1.0)).xyz; gl_Position=mvp*vec4(p,1.0); }\n";
    static const char *fs =
        "#version 330\n"
        "in vec2 uv; in vec3 ey; in vec3 lp; in vec3 vn; in vec3 vt; flat in float vs; out vec4 o;\n"
        PBR_GLSL
        "uniform sampler2DArray mat; uniform sampler2D tex; uniform int mode; uniform vec4 a, b;\n"
        "void main(){\n"
        "  if (mode==2) {\n"                                     // achtergrond
        "    float g=clamp(lp.y*0.5+0.5,0.0,1.0); float v=1.0-0.28*dot(lp.xy,lp.xy)*0.5;\n"
        "    o=vec4(mix(a.rgb,b.rgb,g)*(b.a>0.5?1.0:v),1.0); return; }\n"
        "  if (mode==3) {\n"                                     // draaiplateau
        "    float r=length(lp.xz); float w=fwidth(r)*1.2;\n"
        "    float edge=1.0-smoothstep(1.0-w,1.0,r);\n"
        "    float ring=smoothstep(w*1.5,0.0,abs(r-0.94))+0.5*smoothstep(w,0.0,abs(r-0.6));\n"
        "    float an=atan(lp.x,lp.z)*36.0/6.2831853; float tick=smoothstep(0.06,0.02,abs(fract(an)-0.5))*step(0.965,r);\n"
        "    float sh=1.0-0.55*smoothstep(0.75,0.15,r);\n"
        "    o=vec4(a.rgb*sh+vec3(0.35,0.75,1.0)*clamp(ring+tick,0.0,1.0)*0.55,edge*a.a); return; }\n"
        "  if (mode==4) { o=vec4(a.rgb,1.0); return; }\n"        // draadmodel
        "  vec4 c=texture(tex,uv); if (c.a<0.5) discard;\n"
        "  if (mode==1) {\n"
        "    vec3 n=normalize(cross(dFdx(ey),dFdy(ey))); if (dot(n,ey)>0.0) n=-n;\n"
        "    float d=max(dot(n,normalize(vec3(-0.45,-0.8,-0.6))),0.0);\n"
        "    float s=pow(max(dot(reflect(normalize(ey),n),normalize(vec3(-0.45,-0.8,-0.6))),0.0),24.0);\n"
        "    c.rgb=c.rgb*(0.66+0.52*d)+vec3(0.16*s); }\n"
        "  if (mode==5 || mode==6) {\n"                        // de kant die je ziet is de buitenkant
        "    vec3 g=cross(dFdx(ey),dFdy(ey)); if (dot(g,ey)>0.0) g=-g; float f=dot(vn,g)<0.0?-1.0:1.0;\n"
        "    c.rgb=pbr_enc(pbr_shade(c.rgb,texture(mat,vec3(uv,0.0)),texture(mat,vec3(uv,1.0)),vn*f,vt,vs*f,ey,mode==5?1.0:0.0)); }\n"
        "  o=vec4(c.rgb,1.0); }\n";
    const U p = glCreateProgram();
    bool ok = true;
    for (int i = 0; i < 2; ++i) {
        const U s = glCreateShader(i ? 0x8B30u : 0x8B31u);
        const char *src = i ? fs : vs;
        glShaderSource(s, 1, &src, nullptr); glCompileShader(s);
        I good = 0; glGetShaderiv(s, 0x8B81, &good);
        if (!good) { char e[512] = ""; glGetShaderInfoLog(s, 512, nullptr, e); logline("studio-shader: %s", e); ok = false; }
        glAttachShader(p, s); glDeleteShader(s);
    }
    glLinkProgram(p);
    I good = 0; glGetProgramiv(p, 0x8B82, &good);
    if (!ok || !good) { glDeleteProgram(p); problem = "The graphics card rejects the studio."; return false; }
    prog = p;
    u_mvp = glGetUniformLocation(p, "mvp"); u_view = glGetUniformLocation(p, "view"); u_mode = glGetUniformLocation(p, "mode");
    u_a = glGetUniformLocation(p, "a"); u_b = glGetUniformLocation(p, "b");
    static const char *const pn[] = {"u_pb0", "u_pb1", "u_pbL", "u_pbU", "u_pbSun", "u_pbSky", "u_pbHor", "u_pbGnd"};
    for (int i = 0; i < 8; ++i) u_pb[i] = glGetUniformLocation(p, pn[i]);
    I was = 0; glGetIntegerv(0x8B8D, &was);
    glUseProgram(p); glUniform1i(glGetUniformLocation(p, "tex"), 0); glUniform1i(glGetUniformLocation(p, "mat"), 1); glUseProgram((U)was);
    glGenVertexArrays(1, &flat_vao); glBindVertexArray(flat_vao);
    glGenBuffers(1, &flat_vbo); glBindBuffer(0x8892, flat_vbo);
    static const float q[] = {-1,-1,0, 1,-1,0, -1,1,0, 1,1,0,  -1,0,-1, 1,0,-1, -1,0,1, 1,0,1};
    glBufferData(0x8892, sizeof q, q, 0x88E4);
    glVertexAttribPointer(0, 3, 0x1406, 0, 12, nullptr); glEnableVertexAttribArray(0);
    return true;
}
// Dezelfde HDR- en bloom-keten als in het spel (shaders/aaa.pfx).
struct Glow {
    PfxChain c{}; bool tried = false, ok = false;
    U prog[PFX_MAX_PASSES] = {}, tex[PFX_MAX_PASSES] = {}, fb[PFX_MAX_PASSES] = {}, white = 0; int w[PFX_MAX_PASSES] = {}, h[PFX_MAX_PASSES] = {};
    void drop() {
        for (int i = 0; i < PFX_MAX_PASSES; ++i) {
            if (prog[i]) glDeleteProgram(prog[i]);
            if (tex[i]) glDeleteTextures(1, &tex[i]);
            if (fb[i]) glDeleteFramebuffers(1, &fb[i]);
            prog[i] = tex[i] = fb[i] = 0; w[i] = h[i] = 0;
        }
        if (white) glDeleteTextures(1, &white);
        if (tried) pfx_chain_free(&c);
        white = 0; tried = ok = false;
    }
    bool load() {
        if (tried) return ok;
        tried = true; char err[256] = "";
        if (!pfx_chain_load_file(light::chain_path().c_str(), &c, err, sizeof err)) { logline("studio-bloom: %s", err); return false; }
        static const char *types[] = {"float", "vec2", "vec3", "vec4"};
        for (int i = 0; i < c.npasses; ++i) {
            const PfxPass &ps = c.pass[i];
            std::string f = "#version 330\nin vec2 v_uv; out vec4 o; uniform vec2 u_rcp; uniform vec2 u_size; uniform ivec2 u_org; uniform float u_time; uniform vec4 u_proj;\n";
            for (int k = 0; k < ps.ninputs; ++k) f += std::string("uniform sampler2D ") + ps.in[k].sampler + ";\n";
            for (int k = 0; k < ps.nuniforms; ++k) {
                const std::string decl = std::string(types[ps.u[k].count - 1]) + " " + ps.u[k].name + ";";
                if (!std::strstr(ps.shader, decl.c_str())) f += "uniform " + decl + "\n";
            }
            f += ps.shader;
            const char *src[2] = {"#version 330\nlayout(location=0) in vec3 p; out vec2 v_uv; void main(){ v_uv=p.xy*0.5+0.5; gl_Position=vec4(p.xy,0.0,1.0); }\n", f.c_str()};
            const U pr = glCreateProgram();
            for (int k = 0; k < 2; ++k) {
                const U sh = glCreateShader(k ? 0x8B30u : 0x8B31u); glShaderSource(sh, 1, &src[k], nullptr); glCompileShader(sh);
                I good = 0; glGetShaderiv(sh, 0x8B81, &good);
                if (!good) { char e[400] = ""; glGetShaderInfoLog(sh, 400, nullptr, e); logline("studio-bloom %s: %s", ps.name, e); }
                glAttachShader(pr, sh); glDeleteShader(sh);
            }
            glLinkProgram(pr); I good = 0; glGetProgramiv(pr, 0x8B82, &good); prog[i] = pr;
            if (!good) return false;
        }
        const uint8_t px[4] = {255, 255, 255, 255};
        glGenTextures(1, &white); glBindTexture(0x0DE1, white); glTexImage2D(0x0DE1, 0, 0x8058, 1, 1, 0, 0x1908, 0x1401, px);
        glTexParameteri(0x0DE1, 0x2801, 0x2600); glTexParameteri(0x0DE1, 0x2800, 0x2600);
        return ok = true;
    }
    // src -> geeft het bewerkte beeld terug. De vlakke VAO is gebonden.
    U run(U src, int W, int H) {
        if (!load()) return src;
        for (int i = 0; i < c.npasses; ++i) {
            const PfxPass &ps = c.pass[i]; const bool last = i == c.npasses - 1;
            const int tw = last ? W : std::max(1, (int)(W * ps.scale)), th = last ? H : std::max(1, (int)(H * ps.scale));
            glActiveTexture(0x84C0);
            if (w[i] != tw || h[i] != th) {
                if (!tex[i]) glGenTextures(1, &tex[i]);
                glBindTexture(0x0DE1, tex[i]);
                glTexImage2D(0x0DE1, 0, ps.format == PFX_FMT_RGBA16F ? 0x881A : 0x8058, tw, th, 0, 0x1908, 0x1401, nullptr);
                glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2800, 0x2601);
                glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
                if (!fb[i]) glGenFramebuffers(1, &fb[i]);
                glBindFramebuffer(0x8D40, fb[i]); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, tex[i], 0);
                w[i] = tw; h[i] = th;
            }
            glBindFramebuffer(0x8D40, fb[i]); glViewport(0, 0, tw, th); glUseProgram(prog[i]);
            for (int k = 0; k < ps.ninputs; ++k) {
                glActiveTexture(0x84C0u + (U)k);
                const int fr = ps.in[k].from;
                glBindTexture(0x0DE1, fr >= 0 ? tex[fr] : fr == PFX_IN_MASK ? white : src);
                glUniform1i(glGetUniformLocation(prog[i], ps.in[k].sampler), k);
            }
            glUniform2f(glGetUniformLocation(prog[i], "u_rcp"), 1.0f / tw, 1.0f / th);
            glUniform2f(glGetUniformLocation(prog[i], "u_size"), (float)tw, (float)th);
            for (int k = 0; k < ps.nuniforms; ++k) {
                float v = ps.u[k].v[0];
                if (!std::strcmp(ps.u[k].name, "u_bloom")) v = light::bloom_strength();
                if (!std::strcmp(ps.u[k].name, "u_grade")) v = light::grade_strength();
                glUniform1f(glGetUniformLocation(prog[i], ps.u[k].name), v);
            }
            glDrawArrays(0x0005, 0, 4);
        }
        glActiveTexture(0x84C0);
        return tex[c.npasses - 1];
    }
} glow_chain;
void glow_drop() { glow_chain.drop(); }

bool make_target(int w, int h) {
    if (fbo && fbw == w && fbh == h) return true;
    if (fbo) { glDeleteFramebuffers(1, &fbo); glDeleteFramebuffers(1, &fbo_tex); glDeleteRenderbuffers(1, &rb_color);
               glDeleteRenderbuffers(1, &rb_depth); glDeleteTextures(1, &out_tex); fbo = 0; }
    I most = 0; glGetIntegerv(0x8D57, &most);                     // GL_MAX_SAMPLES
    for (int samples = std::min(4, (int)most); samples >= 0; samples -= 4) {
        glGenFramebuffers(1, &fbo); glBindFramebuffer(0x8D40, fbo);
        glGenRenderbuffers(1, &rb_color); glBindRenderbuffer(0x8D41, rb_color);
        glRenderbufferStorageMultisample(0x8D41, samples, 0x8058, w, h);
        glFramebufferRenderbuffer(0x8D40, 0x8CE0, 0x8D41, rb_color);
        glGenRenderbuffers(1, &rb_depth); glBindRenderbuffer(0x8D41, rb_depth);
        glRenderbufferStorageMultisample(0x8D41, samples, 0x81A6, w, h);
        glFramebufferRenderbuffer(0x8D40, 0x8D00, 0x8D41, rb_depth);
        const bool ok = glCheckFramebufferStatus(0x8D40) == 0x8CD5;
        if (ok) break;
        glDeleteFramebuffers(1, &fbo); glDeleteRenderbuffers(1, &rb_color); glDeleteRenderbuffers(1, &rb_depth); fbo = 0;
    }
    if (!fbo) { rb_color = rb_depth = 0; problem = "The graphics card rejects the studio picture."; return false; }
    glGenTextures(1, &out_tex); glBindTexture(0x0DE1, out_tex);
    glTexImage2D(0x0DE1, 0, 0x8058, w, h, 0, 0x1908, 0x1401, nullptr);
    glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2800, 0x2601);
    glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
    glGenFramebuffers(1, &fbo_tex); glBindFramebuffer(0x8D40, fbo_tex);
    glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, out_tex, 0);
    fbw = w; fbh = h;
    return glCheckFramebufferStatus(0x8D40) == 0x8CD5;
}

typedef std::array<float, 16> M4;                                  // kolom voor kolom
M4 mul(const M4 &a, const M4 &b) {
    M4 r{};
    for (int c = 0; c < 4; ++c) for (int y = 0; y < 4; ++y) for (int k = 0; k < 4; ++k) r[c * 4 + y] += a[k * 4 + y] * b[c * 4 + k];
    return r;
}
M4 move(float x, float y, float z) { return {1,0,0,0, 0,1,0,0, 0,0,1,0, x,y,z,1}; }
M4 scale(float x, float y, float z) { return {x,0,0,0, 0,y,0,0, 0,0,z,0, 0,0,0,1}; }
M4 rot_y(float a) { const float c = std::cos(a), s = std::sin(a); return {c,0,-s,0, 0,1,0,0, s,0,c,0, 0,0,0,1}; }
M4 rot_x(float a) { const float c = std::cos(a), s = std::sin(a); return {1,0,0,0, 0,c,s,0, 0,-s,c,0, 0,0,0,1}; }
// Het spel rekent met y naar beneden en z van je af.
M4 project(float fov, float aspect, float n, float f) {
    const float k = 1.0f / std::tan(fov * 0.5f);
    return {k / aspect,0,0,0, 0,-k,0,0, 0,0,(f + n) / (f - n),1, 0,0,-2 * f * n / (f - n),0};
}

// Beweegt camera en model; dt in seconden.
void animate(float dt) {
    dt = std::clamp(dt, 0.0f, 0.1f);
    const float lx = (held[H_RIGHT] ? 1.f : 0.f) - (held[H_LEFT] ? 1.f : 0.f);
    const float ly = (held[H_UP] ? 1.f : 0.f) - (held[H_DOWN] ? 1.f : 0.f);
    const float zoom = (held[H_OUT] ? 1.f : 0.f) - (held[H_IN] ? 1.f : 0.f);
    auto ax = [](float v) { return std::fabs(v) < 0.18f ? 0.0f : v; };
    if (kind == K_TRACK && fly) {
        const float sp = (held[H_FAST] ? 24000.0f : 8000.0f) * dt * (1.0f + 2.0f * std::max(axis[5], 0.0f));
        fyaw += ax(axis[2]) * 2.2f * dt; fpitch = std::clamp(fpitch + ax(axis[3]) * 1.6f * dt, -1.5f, 1.5f);
        const float side = lx + ax(axis[0]), fwd = ly - ax(axis[1]);
        const float up = (held[H_RISE] ? 1.f : 0.f) - (held[H_FALL] ? 1.f : 0.f);
        fx += (std::sin(fyaw) * std::cos(fpitch) * fwd + std::cos(fyaw) * side) * sp;
        fz += (std::cos(fyaw) * std::cos(fpitch) * fwd - std::sin(fyaw) * side) * sp;
        fy += (std::sin(fpitch) * fwd - up) * sp;
    } else {
        yaw += (lx * 1.8f + ax(axis[2]) * 2.6f) * dt;
        pitch = std::clamp(pitch + (ly * 1.2f - ax(axis[3]) * 1.8f) * dt, -1.5f, 1.5f);
        panx += ax(axis[0]) * 0.6f * dt * dist; pany += ax(axis[1]) * 0.6f * dt * dist;
        dist = std::clamp(dist * std::exp((zoom + std::max(axis[4], 0.0f) - std::max(axis[5], 0.0f)) * 1.4f * dt), 0.12f, 4.0f);
        spin_angle = std::fmod(spin_angle + spin * 0.22f * dt, 6.2831853f);
    }
}
void mouse(float dx, float dy, unsigned buttons) {
    if (kind == K_TRACK && fly) {
        if (buttons) { fyaw += dx * 0.004f; fpitch = std::clamp(fpitch + dy * 0.004f, -1.5f, 1.5f); }
    } else if (buttons & 1u) { yaw -= dx * 0.008f; pitch = std::clamp(pitch + dy * 0.008f, -1.5f, 1.5f); }
    else if (buttons) { panx -= dx * 0.0016f * dist; pany -= dy * 0.0016f * dist; }
}
void wheel(float v) { dist = std::clamp(dist * std::pow(0.88f, v), 0.12f, 4.0f); }

U render(int w, int h) {
    if (!gl_load()) { problem = "OpenGL functions are missing."; return 0; }
    // Alles wat we aanraken zetten we daarna terug: de engine gaat hierna verder.
    I rfb, dfb, rbo, pr, va, ab, tx, act, vp[4], align, rowlen, dfun, pm[2] = {0x1B02, 0x1B02}, be, bs[4], smp, unpack;
    float cc[4]; unsigned char cm[4], dm;
    glGetIntegerv(0x8CAA, &rfb); glGetIntegerv(0x8CA6, &dfb); glGetIntegerv(0x8CA7, &rbo); glGetIntegerv(0x8B8D, &pr);
    glGetIntegerv(0x85B5, &va); glGetIntegerv(0x8894, &ab); glGetIntegerv(0x84E0, &act); glGetIntegerv(0x88EF, &unpack);
    glActiveTexture(0x84C0); glGetIntegerv(0x8069, &tx); glGetIntegerv(0x8919, &smp); glGetIntegerv(0x0BA2, vp);
    glGetIntegerv(0x0CF5, &align); glGetIntegerv(0x0CF2, &rowlen); glGetIntegerv(0x0B74, &dfun); glGetIntegerv(0x0B40, pm);
    glGetIntegerv(0x8009, &be); glGetIntegerv(0x80C9, &bs[0]); glGetIntegerv(0x80C8, &bs[1]); glGetIntegerv(0x80CB, &bs[2]); glGetIntegerv(0x80CA, &bs[3]);
    glGetFloatv(0x0C22, cc); glGetBooleanv(0x0C23, cm); glGetBooleanv(0x0B72, &dm);
    static const U caps[] = {0x0B71, 0x0B44, 0x0BE2, 0x0C11, 0x0B90, 0x8DB9, 0x809D, 0x8037, 0x8F9D};
    bool on[9]; for (int i = 0; i < 9; ++i) on[i] = i < 8 && glIsEnabled(caps[i]);
    for (int i = 0; i < 8; ++i) glDisable(caps[i]);
    glBindBuffer(0x88EC, 0); glPixelStorei(0x0CF5, 4); glPixelStorei(0x0CF2, 0); glBindSampler(0, 0);
    glColorMask(1, 1, 1, 1); glDepthMask(1);

    U result = 0;
    if ((prog || make_program()) && make_target(w, h)) {
        const std::vector<Piece> pc = pieces();
        shown_pieces = pc;
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        for (const Piece &q : pc) {
            const auto &b = q.p->box[q.sub]; const float o[3] = {q.x, q.y, q.z};
            for (int a = 0; a < 3 && q.p->count[q.sub]; ++a) { lo[a] = std::min(lo[a], b[a] + o[a]); hi[a] = std::max(hi[a], b[a + 3] + o[a]); }
        }
        if (pc.empty()) for (int a = 0; a < 3; ++a) { lo[a] = -500; hi[a] = 500; }
        const float cx = (lo[0] + hi[0]) * .5f, cy = (lo[1] + hi[1]) * .5f, cz = (lo[2] + hi[2]) * .5f;
        const float flat = std::hypot(hi[0] - lo[0], hi[2] - lo[2]) * .5f;
        const float radius = std::max(std::hypot(flat, (hi[1] - lo[1]) * .5f), 10.0f);
        if (reset_view) {
            reset_view = false; panx = pany = 0; dist = 1.0f; yaw = kind <= K_PARTS ? 3.75f : 0.6f; pitch = kind == K_TRACK ? 0.75f : 0.28f; spin_angle = 0;
            fx = cx; fz = cz - flat * 0.9f; fy = lo[1] - radius * 0.22f; fyaw = 0; fpitch = 0.32f;
        }
        const bool flying = kind == K_TRACK && fly;
        const float aspect = (float)w / (float)h, fov = flying ? 1.05f : 0.62f;
        const float far_ = radius * (flying ? 3.0f : 1.0f), away = radius * 1.0f / std::sin(fov * .5f) * dist * std::max(1.0f, 1.25f / aspect);
        M4 view, pm4;
        if (flying) {
            view = mul(rot_x(fpitch), mul(rot_y(-fyaw), move(-fx, -fy, -fz)));
            pm4 = project(fov, aspect, 60.0f, far_ * 1.5f);
        } else {
            view = mul(move(-panx * radius, -pany * radius, away), mul(rot_x(pitch), mul(rot_y(yaw + spin_angle), move(-cx, -cy, -cz))));
            pm4 = project(fov, aspect, std::max(away - radius * 1.8f, radius * 0.01f), away + radius * 2.2f);
        }
        pm4[8] += flying ? 0.0f : shift;
        static const float bg[5][8] = {{.02f,.05f,.14f,0, .10f,.30f,.62f,0}, {.02f,.02f,.03f,0, .11f,.12f,.15f,0}, {.78f,.80f,.84f,0, .97f,.98f,1,0},
                                       {.30f,.08f,.02f,0, .98f,.60f,.16f,0}, {0,.82f,.16f,0, 0,.82f,.16f,1}};
        const float *g = bg[std::clamp(back, 0, 4)];
        glBindFramebuffer(0x8D40, fbo); glViewport(0, 0, w, h);
        glClearColor(0, 0, 0, 1); glClear(0x4100);
        glUseProgram(prog);
        const M4 one = scale(1, 1, 1);
        glUniformMatrix4fv(u_mvp, 1, 0, one.data()); glUniformMatrix4fv(u_view, 1, 0, one.data());
        glUniform1i(u_mode, 2); glUniform4f(u_a, g[0], g[1], g[2], 1); glUniform4f(u_b, g[4], g[5], g[6], g[7]);
        glDepthMask(0); glBindVertexArray(flat_vao); glDrawArrays(0x0005, 0, 4); glDepthMask(1);
        glEnable(0x0B71); glDepthFunc(0x0203); glPolygonMode(0x0408, 0x1B02);
        auto parts = [&](int mode) {
            glUniform1i(u_mode, mode);
            for (const Piece &q : pc) {
                const M4 v = mul(view, move(q.x, q.y, q.z)), mvp = mul(pm4, v);
                glUniformMatrix4fv(u_mvp, 1, 0, mvp.data()); glUniformMatrix4fv(u_view, 1, 0, v.data());
                glActiveTexture(0x84C1); glBindTexture(0x8C1A, q.p->mat); glActiveTexture(0x84C0);
                glBindTexture(0x0DE1, q.p->tex); glBindVertexArray(q.p->vao);
                glDrawArrays(0x0004, q.p->first[q.sub], q.p->count[q.sub]);
            }
        };
        // De zon staat vast in de studio; bij een circuit hoort hij bij de wereld.
        float rows[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        const M4 turn = kind == K_TRACK ? view : rot_x(pitch);
        for (int y = 0; y < 3; ++y) for (int c = 0; c < 3; ++c) rows[y * 3 + c] = turn[c * 4 + y];
        const GlPbr g4 = light::params(rows);
        glUniform4f(u_pb[0], 1, g4.emissive, g4.rim, g4.relief); glUniform4f(u_pb[1], g4.gloss, g4.sun, g4.ambient, g4.reflect);
        const float *gv[6] = {g4.light, g4.up, g4.sun_color, g4.sky, g4.horizon, g4.ground};
        for (int i = 0; i < 6; ++i) glUniform3f(u_pb[2 + i], gv[i][0], gv[i][1], gv[i][2]);
        const bool pbr = lamp == 2;
        if (wire != 2) parts(pbr ? (kind == K_TRACK ? 6 : 5) : lamp && kind != K_TRACK ? 1 : 0);
        if (wire) {
            glPolygonMode(0x0408, 0x1B01); glEnable(0x2A02 /* POLYGON_OFFSET_LINE */);
            glUniform4f(u_a, back == 2 ? .05f : .45f, back == 2 ? .2f : .9f, back == 2 ? .5f : 1.f, 1);
            parts(4);
            glDisable(0x2A02); glPolygonMode(0x0408, 0x1B02);
        }
        if (disc && kind != K_TRACK && back != 4) {               // als laatste, want half doorzichtig
            const float r = flat * 1.22f, dark = back == 2 ? .60f : back == 3 ? .10f : .05f;
            const M4 v = mul(view, mul(move(cx, hi[1] + radius * 0.004f, cz), scale(r, r, r))), mvp = mul(pm4, v);
            glUniformMatrix4fv(u_mvp, 1, 0, mvp.data()); glUniformMatrix4fv(u_view, 1, 0, v.data());
            glUniform1i(u_mode, 3); glUniform4f(u_a, dark, dark * (back == 2 ? 1.02f : 1.2f), dark * (back == 2 ? 1.06f : 1.7f), .72f);
            glEnable(0x0BE2); glBlendEquation(0x8006); glBlendFuncSeparate(0x0302, 0x0303, 1, 0x0303);
            glBindVertexArray(flat_vao); glDrawArrays(0x0005, 4, 4); glDisable(0x0BE2);
        }
        glBindFramebuffer(0x8CA8, fbo); glBindFramebuffer(0x8CA9, fbo_tex);
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, 0x4000, 0x2600);
        result = out_tex;
        if (pbr) { glDisable(0x0B71); glBindVertexArray(flat_vao); result = glow_chain.run(out_tex, w, h); }
    }
    glBindFramebuffer(0x8CA8, (U)rfb); glBindFramebuffer(0x8CA9, (U)dfb); glBindRenderbuffer(0x8D41, (U)rbo);
    glUseProgram((U)pr); glBindVertexArray((U)va); glBindBuffer(0x8892, (U)ab); glBindBuffer(0x88EC, (U)unpack);
    glActiveTexture(0x84C0); glBindTexture(0x0DE1, (U)tx); glBindSampler(0, (U)smp); glActiveTexture((U)act);
    glViewport(vp[0], vp[1], vp[2], vp[3]); glPixelStorei(0x0CF5, align); glPixelStorei(0x0CF2, rowlen);
    glDepthFunc((U)dfun); glDepthMask(dm); glColorMask(cm[0], cm[1], cm[2], cm[3]); glClearColor(cc[0], cc[1], cc[2], cc[3]);
    glPolygonMode(0x0408, (U)pm[0]); glBlendEquation((U)be); glBlendFuncSeparate((U)bs[0], (U)bs[1], (U)bs[2], (U)bs[3]);
    for (int i = 0; i < 8; ++i) if (on[i]) glEnable(caps[i]); else glDisable(caps[i]);
    return result;
}

int decor_count() {
    int n = 0;
    for (const Model &m : cache) if (m.file.rfind("decor_", 0) == 0 && !m.parts.empty()) n += (int)m.parts[0].count.size();
    return n;
}
int triangles() {
    int n = 0;
    for (const Piece &q : pieces()) n += q.p->count[q.sub] / 3;
    return n;
}

}  // namespace studio
