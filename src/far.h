// VER ZICHT: de hele baan zien, zonder stukken die plots verschijnen. Ingevoegd in debug_menu.cpp.
//
// Het spel verdeelt de wereld in 15 x 15 vakken en tekent er hooguit zeven. Verder dan
// 24572 wordt niets getekend, voorwerpen zelfs maar tot 16376, en vanaf 10240 vallen
// wegvlakken weg die op een PlayStation-scherm plat lijken: in HD zijn dat gaten.
//
// Verre vakken laten we het spel zelf tekenen, maar met een camera die alles vier keer
// verkleint. Op het scherm komt dat op dezelfde plek uit, en geen van die grenzen
// wordt nog gehaald. Ze komen in een eigen dieptelijst, achter al het gewone werk.
#pragma once
extern "C" uint32_t psx_mod_gpu_seam_arena(uint32_t size);
extern "C" void psx_mod_gpu_far_range(unsigned index, uint32_t start, uint32_t end, float scale);
namespace smooth { void still(); }                        // wat nu getekend wordt staat stil in de wereld
namespace far_view {

constexpr uint32_t kTrackDraw = 0x80029BE0u, kCellDraw = 0x8004AFA8u, kCellPick = 0x80029C44u;
constexpr uint32_t kObjSee = 0x8004B8B0u, kObjPose = 0x8004A6E0u, kObjDraw = 0x8004AA2Cu;
constexpr uint32_t kCells = 0x800CEC90u, kCellCount = 0x801636C0u, kObjs = 0x800CECC0u, kObjCount = 0x80163C80u;
constexpr uint32_t kMap = 0x80161DDCu, kMainCam = 0x80131A54u;
constexpr uint32_t kTriBase = 0x8013F76Cu, kQuadBase = 0x8013F77Cu;
constexpr uint32_t kOt = 0x1F800014u, kTri = 0x1F800028u, kQuad = 0x1F80002Cu, kMat = 0x1F800050u;
constexpr uint32_t kOtLen = 768u, kSlot = 0x140000u, kTriRoom = 0x40000u, kScale = 4u, kQuadMax = (kSlot - 3072u - kTriRoom) / 40u;
constexpr float    kNear = 9000.0f;                       // vakken die hier helemaal voorbij liggen zijn "ver"

int range = 2;                                            // 0 origineel, 1 ver, 2 alles
const char *const kRanges[] = {"Original", "Far", "Whole track"};
uint32_t mem = 0;                                         // 2 x kSlot
bool     main_view = false, busy = false;
uint32_t slot = 0, tri = 0, quad = 0;
int      cells_far = 0, objs_far = 0, cells_near = 0, last_cells = 0, last_objs = 0;
struct Keep { uint32_t obj; uint8_t flag; };
Keep     far_obj[96];
int      n_far_obj = 0;
bool     cell_far[128], cell_near[128];
float    view[3][4];                                      // camera: draaiing en plek

void read_camera() {
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) view[i][j] = (float)(int16_t)rh(kMat + (uint32_t)(i * 3 + j) * 2u) / 4096.0f;
        view[i][3] = (float)(int32_t)rw(kMat + 20u + (uint32_t)i * 4u);
    }
}
void to_view(float x, float y, float z, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = view[i][0] * x + view[i][1] * y + view[i][2] * z + view[i][3];
}

struct Saved { uint32_t mat[8], ot, tri, quad, tb, qb; };
Saved save() {
    Saved s{};
    for (uint32_t i = 0; i < 8; ++i) s.mat[i] = rw(kMat + i * 4u);
    s.ot = rw(kOt); s.tri = rw(kTri); s.quad = rw(kQuad); s.tb = rw(kTriBase); s.qb = rw(kQuadBase);
    return s;
}
void restore(const Saved &s) {
    for (uint32_t i = 0; i < 8; ++i) ww(kMat + i * 4u, s.mat[i]);
    ww(kOt, s.ot); ww(kTri, s.tri); ww(kQuad, s.quad); ww(kTriBase, s.tb); ww(kQuadBase, s.qb);
}
void shrink() {
    for (uint32_t i = 0; i < 9; ++i) wh(kMat + i * 2u, (uint16_t)(int16_t)((int16_t)rh(kMat + i * 2u) / (int)kScale));
    for (uint32_t i = 0; i < 3; ++i) ww(kMat + 20u + i * 4u, (uint32_t)((int32_t)rw(kMat + 20u + i * 4u) / (int32_t)kScale));
}
// Het spel kijkt of zijn tekenruimte vol is. Elke keer een vers stuk van de onze.
bool room() {
    const uint32_t base = mem + slot;
    if (tri + 50000u > base + kOtLen * 4u + kTriRoom || quad + 100000u > base + kSlot) return false;
    // Zonder de 80 vooraan: het spel zet dit adres zo in de lijst, en de bovenste acht bits
    // zijn daar de lengte. Met 80 leest de tekenchip 128 woorden rommel als opdrachten.
    ww(kTri, tri & 0xFFFFFFu); ww(kQuad, quad & 0xFFFFFFu); ww(kTriBase, tri & 0xFFFFFFu); ww(kQuadBase, quad & 0xFFFFFFu);
    smooth::still();
    return true;
}
uint32_t dirty_tri[2] = {kTriRoom / 32u, kTriRoom / 32u}, dirty_quad[2] = {kQuadMax, kQuadMax};
void used() {
    tri = rw(kTri) | 0x80000000u; quad = rw(kQuad) | 0x80000000u;
    const uint32_t t0 = mem + slot + kOtLen * 4u;
    dirty_tri[slot != 0] = (tri - t0) / 32u; dirty_quad[slot != 0] = (quad - t0 - kTriRoom) / 40u;
}

void begin_frame() {
    slot = (rh(0x80131B34u) & 1u) ? 0u : kSlot;            // het beeld dat nu wordt opgebouwd
    const uint32_t base = mem + slot;
    for (uint32_t i = 0; i < kOtLen; ++i) ww(base + i * 4u, i ? ((base + (i - 1u) * 4u) & 0xFFFFFFu) : 0xFFFFFFu);
    tri = base + kOtLen * 4u; quad = tri + kTriRoom;
    // Het spel vult de kleurcode van een pakketje niet zelf in: die staat al klaar.
    uint32_t &nt = dirty_tri[slot != 0], &nq = dirty_quad[slot != 0];
    for (uint32_t i = 0; i < nt; ++i) ww(tri + i * 32u + 4u, 0x24808080u);
    for (uint32_t i = 0; i < nq; ++i) ww(quad + i * 40u + 4u, 0x2C808080u);
    nt = nq = 0;
    cells_far = objs_far = cells_near = n_far_obj = 0;
}

// In plaats van 0x80029BE0: de baan van het hoofdbeeld.
template <class Call> bool track(uint32_t cam, Call call) {
    main_view = false;
    if (!range || !mem || busy || cam != kMainCam || rh(0x8013A3ACu) < 319u || rh(0x8013A3AEu) != 160u) return false;
    busy = true;
    call(kCellPick, cam);
    read_camera();
    begin_frame();
    std::fill(std::begin(cell_far), std::end(cell_far), false);
    std::fill(std::begin(cell_near), std::end(cell_near), false);
    const int n0 = rb(kCellCount);
    bool chosen[128] = {};
    for (int i = 0; i < n0; ++i) chosen[rb(kCells + (uint32_t)i) & 127u] = true;
    const float y = (float)((int32_t)rw(kCarPlayer + kCarPos + 4u) >> 16);
    const float half = (float)psx_mod_widescreen_view_x_margin() + 175.0f;
    struct C { uint8_t id; float z; };
    C fars[128], nears[128];
    int nf = 0, nn = 0;

    for (int cx = 0; cx < 15; ++cx) for (int cz = 0; cz < 15; ++cz) {
        const uint8_t m = rb(kMap + (uint32_t)(cx * 15 + cz));
        if (!(m & 0x80u)) continue;
        const uint8_t id = m & 0x7Fu;
        float lo = 1e9f, hi = -1e9f, left = 1e9f, right = -1e9f;   // schuine zijkanten van het beeld
        for (int k = 0; k < 8; ++k) {
            // vlakken steken soms wat buiten hun vak
            const float x = (float)(cx * 4096 - 32768) + ((k & 1) ? 5120.0f : -1024.0f), z = (float)(cz * 4096 - 32768) + ((k & 2) ? 5120.0f : -1024.0f);
            float v[3];
            to_view(x, y + ((k & 4) ? 3000.0f : -5000.0f), z, v);
            lo = std::min(lo, v[2]); hi = std::max(hi, v[2]);
            const float s = half / 300.0f;
            left = std::min(left, v[0] - s * v[2]);  right = std::max(right, v[0] + s * v[2]);
        }
        const bool seen = hi > 0 && left < 0 && right > 0;
        if (lo > kNear) {
            if (seen && (range == 2 || lo < 20000.0f)) { cell_far[id] = true; fars[nf++] = {id, lo}; }
        } else if (chosen[id] || seen) { cell_near[id] = true; nears[nn++] = {id, lo}; }
    }
    std::sort(nears, nears + nn, [](const C &a, const C &b) { return a.z < b.z; });
    if (nn > 40) nn = 40;
    for (int i = 0; i < nn; ++i) wb(kCells + (uint32_t)i, nears[i].id);      // hiermee kiest het spel ook zijn voorwerpen
    wb(kCellCount, (uint8_t)nn);
    const Saved s = save();
    for (int i = 0; i < nn && room(); ++i) { call(kCellDraw, nears[i].id); used(); }
    restore(s);
    // Wat vanaf hier in onze ruimte komt is vier keer verkleind: mist en licht krijgen de echte diepte.
    const unsigned b = slot ? 2u : 0u;
    psx_mod_gpu_far_range(b, tri, mem + slot + kOtLen * 4u + kTriRoom, (float)kScale);
    psx_mod_gpu_far_range(b + 1u, quad, mem + slot + kSlot, (float)kScale);
    ww(kOt, mem + slot);
    shrink();
    for (int i = 0; i < nf && room(); ++i) { call(kCellDraw, fars[i].id); used(); ++cells_far; }
    restore(s);
    cells_near = nn;
    main_view = true; busy = false;
    return true;
}

// Na 0x8004B8B0: ook voorwerpen in verre vakken krijgen een stand.
void see_objects() {
    n_far_obj = 0;
    if (!main_view) return;
    const uint32_t n = std::min<uint32_t>(rw(kObjCount), 200u);
    for (uint32_t i = 0; i < n && n_far_obj < 96; ++i) {
        const uint32_t o = rw(kObjs + i * 4u);
        const uint8_t f = rb(o + 6u);
        if (f & 0x80u) continue;
        const int x = (int16_t)rh(o + 26u), y = (int16_t)rh(o + 30u), z = (int16_t)rh(o + 34u);
        const int cx = (x + 32768) >> 12, cz = (z + 32768) >> 12;
        if (cx > 14 || cz > 14) continue;
        const uint8_t m = rb(kMap + (uint32_t)(cx * 15 + cz));
        if (!(m & 0x80u) || !(cell_far[m & 0x7Fu] || cell_near[m & 0x7Fu])) continue;
        float v[3];
        to_view((float)x, (float)y, (float)z, v);
        if (v[2] < 256.0f) continue;
        far_obj[n_far_obj++] = {o, f};
        wb(o + 6u, f | 0xC0u);
    }
}
// Na 0x8004A6E0: teken ze, en zet alles terug zoals het spel het had.
template <class Call> void draw_objects(Call call) {
    if (!main_view) return;
    main_view = false;
    if (n_far_obj) {
        busy = true;
        const Saved s = save();
        ww(kOt, mem + slot);
        shrink();
        for (uint32_t kind = 1; kind <= 4; kind <<= 1)
            for (int i = 0; i < n_far_obj && room(); ++i)
                if (far_obj[i].flag & kind) { call(kObjDraw, far_obj[i].obj); used(); ++objs_far; }
        restore(s);
        for (int i = 0; i < n_far_obj; ++i) wb(far_obj[i].obj + 6u, far_obj[i].flag);
        busy = false;
    }
}
void forget() { cells_far = objs_far = n_far_obj = 0; main_view = false; }
// Net voor het versturen: hang de verre lijst direct na de lucht.
void link(uint32_t prev) {
    if (!(cells_far || objs_far)) return;
    last_cells = cells_far; last_objs = objs_far;
    const uint32_t tag = rw(prev), base = mem + slot;
    ww(base, (rw(base) & 0xFF000000u) | (tag & 0xFFFFFFu));
    ww(prev, (tag & 0xFF000000u) | ((base + (kOtLen - 1u) * 4u) & 0xFFFFFFu));
    cells_far = objs_far = 0;
}

}  // namespace far_view
