/* gl_pbr.inc -- physically based lighting for PGXP-proven 3D triangles
 * (gl_pbr.h). Included by gpu_gl_renderer.c after the textured batch.
 *
 * PS1 polygons carry no normals. For every 3D triangle the view-space corners
 * are rebuilt from the precise screen position and depth, which gives the face
 * normal and, with the texture coordinates, the tangent. When the batch is
 * drawn, corners that meet at the same point share a smooth normal unless the
 * faces make a sharp edge. The shader builds the TBN matrix from the two.
 *
 * Vertex layout behind the 27 older floats (TEXV):
 *   27,28 normal (octahedral)   29,30 eye ray x/z, y/z
 *   31,32 tangent (octahedral)  33 handedness   34 code: 1 lit, +2 kart */
#define PBR_AT 27
typedef struct { float x, y, z, n[3]; int next; } PbrCorner;
static PbrCorner s_pbr_c[TEXBATCH_MAXV];
static int       s_pbr_head[4096];
static int       s_pbr_any = 0;          /* the open batch holds lit triangles */
static int       s_pbr_on = 0;           /* read while appending */
static GlPbr     s_pbr_in;               /* written by the setter */
static SDL_SpinLock s_pbr_lock = 0;
static uint32_t  s_pbr_seq = 0, s_pbr_seen = 0;
static float     s_pbr_cx = 160.0f, s_pbr_cy = 120.0f, s_pbr_ih = 1.0f / 256.0f;
static GLint     s_uPb[8] = {-1,-1,-1,-1,-1,-1,-1,-1};
static GLuint    s_mat_none = 0;         /* plain material for slots without maps */
static uint64_t  s_pbr_tris = 0, s_pbr_mats = 0;
static int       s_pbr_files = 0;

static void pgxp_render_wanted_update(void);
void gl_renderer_set_pbr(const GlPbr *p) {
    const int was = __atomic_load_n(&s_pbr_on, __ATOMIC_RELAXED);
    const int on = p && p->on > 0.0f;
    SDL_LockSpinlock(&s_pbr_lock);
    if (p) s_pbr_in = *p; else s_pbr_in.on = 0.0f;
    s_pbr_seq++;
    SDL_UnlockSpinlock(&s_pbr_lock);
    if (on == was) return;
    __atomic_store_n(&s_pbr_on, on, __ATOMIC_RELEASE);
    pgxp_render_wanted_update();
    gte_postfx_projection_enable(on || postfx_active());
}
int gl_renderer_pbr_stats(uint64_t *tris, uint64_t *mats, int *files) {
    if (tris) *tris = s_pbr_tris;
    if (mats) *mats = s_pbr_mats;
    if (files) *files = s_pbr_files;
    return s_pbr_on;
}
static int   s_wire_mode = 0;             /* any thread */
static int   s_wire_seen = -1, s_wire_scale = -1;
static GLint s_uWire[2] = {-1, -1};
static void pbr_lookup_uniforms(void) {
    static const char *const n[8] = {"u_pb0","u_pb1","u_pbL","u_pbU","u_pbSun","u_pbSky","u_pbHor","u_pbGnd"};
    for (int i = 0; i < 8; i++) s_uPb[i] = p_glGetUniformLocation(s_tex_prog, n[i]);
    s_pbr_seen = s_pbr_seq - 1u;
    s_uWire[0] = s_uWire[1] = -1; s_wire_seen = -1;
}
/* The textured program is bound. Uniforms stay with it between batches. */
static void pbr_apply_uniforms(void) {
    if (s_pbr_seen == s_pbr_seq) return;
    GlPbr p;
    SDL_LockSpinlock(&s_pbr_lock);
    p = s_pbr_in; s_pbr_seen = s_pbr_seq;
    SDL_UnlockSpinlock(&s_pbr_lock);
    p_glUniform4f(s_uPb[0], p.on, p.emissive, p.rim, p.relief);
    p_glUniform4f(s_uPb[1], p.gloss, p.sun, p.ambient, p.reflect);
    const float *v[6] = {p.light, p.up, p.sun_color, p.sky, p.horizon, p.ground};
    for (int i = 0; i < 6; i++) p_glUniform3f(s_uPb[2 + i], v[i][0], v[i][1], v[i][2]);
}
/* ---- Wireframe: one mode for both programs (WIRE_GLSL). ---- */
void gl_renderer_set_wireframe(int mode) { __atomic_store_n(&s_wire_mode, mode, __ATOMIC_RELAXED); }
/* Render thread. Leaves the program that was bound. */
static void wire_apply_uniforms(void) {
    const int mode = __atomic_load_n(&s_wire_mode, __ATOMIC_RELAXED);
    if (mode == s_wire_seen && s_hr_scale == s_wire_scale) return;
    s_wire_seen = mode; s_wire_scale = s_hr_scale;
    GLint was = 0;
    glGetIntegerv(0x8B8D /* GL_CURRENT_PROGRAM */, &was);
    const GLuint pg[2] = {s_tex_prog, s_geo_prog};
    const float px = s_hr_scale > 4 ? (float)s_hr_scale * 0.36f : 1.4f;
    for (int i = 0; i < 2; i++) {
        if (!pg[i]) continue;
        if (s_uWire[i] < 0) s_uWire[i] = p_glGetUniformLocation(pg[i], "u_wire");
        p_glUseProgram(pg[i]); p_glUniform4f(s_uWire[i], (float)mode, px, 0.0f, 0.0f);
    }
    p_glUseProgram((GLuint)was);
}
static void pbr_oct(const float n[3], float *o) {
    const float s = fabsf(n[0]) + fabsf(n[1]) + fabsf(n[2]);
    float x = s > 0 ? n[0] / s : 0.0f, y = s > 0 ? n[1] / s : 0.0f;
    if (n[2] < 0.0f) {
        const float ox = x;
        x = (1.0f - fabsf(y)) * (ox >= 0.0f ? 1.0f : -1.0f);
        y = (1.0f - fabsf(ox)) * (y >= 0.0f ? 1.0f : -1.0f);
    }
    o[0] = x; o[1] = y;
}
static int pbr_norm(float v[3]) {
    const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!(l > 1e-12f) || !isfinite(l)) return 0;
    v[0] /= l; v[1] /= l; v[2] /= l;
    return 1;
}
/* Once per batch: the projection centre and distance in VRAM coordinates. */
static void pbr_projection(void) {
    GtePostfxProjection p = {256, 160 * 65536, 120 * 65536};
    (void)gte_postfx_projection_read(&p);
    s_pbr_ih = 1.0f / (float)(p.h > 0 ? p.h : 256);
    s_pbr_cx = (float)p.ofx / 65536.0f + (float)s_off_x;
    s_pbr_cy = (float)p.ofy / 65536.0f + (float)s_off_y;
}
/* t0: the triangle's three new vertices at batch index `first`; z: view depth. */
static void pbr_triangle(float *t0, int first, const float z[3], int kart) {
    float P[3][3], ray[3][2], e1[3], e2[3], n[3], t[3];
    for (int i = 0; i < 3; i++) t0[i * TEXV + PBR_AT + 7] = 0.0f;
    if (!(z[0] > 0.5f && z[1] > 0.5f && z[2] > 0.5f)) return;
    if (!s_pbr_any) pbr_projection();
    for (int i = 0; i < 3; i++) {
        ray[i][0] = (t0[i * TEXV] - s_pbr_cx) * s_pbr_ih;
        ray[i][1] = (t0[i * TEXV + 1] - s_pbr_cy) * s_pbr_ih;
        P[i][0] = ray[i][0] * z[i]; P[i][1] = ray[i][1] * z[i]; P[i][2] = z[i];
    }
    for (int k = 0; k < 3; k++) { e1[k] = P[1][k] - P[0][k]; e2[k] = P[2][k] - P[0][k]; }
    n[0] = e1[1] * e2[2] - e1[2] * e2[1];
    n[1] = e1[2] * e2[0] - e1[0] * e2[2];
    n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    float face[3] = {n[0], n[1], n[2]};                       /* length = area */
    if (!pbr_norm(n)) return;
    if (n[0] * P[0][0] + n[1] * P[0][1] + n[2] * P[0][2] > 0.0f)
        for (int k = 0; k < 3; k++) { n[k] = -n[k]; face[k] = -face[k]; }
    const float du1 = t0[TEXV + 2] - t0[2], dv1 = t0[TEXV + 3] - t0[3];
    const float du2 = t0[2 * TEXV + 2] - t0[2], dv2 = t0[2 * TEXV + 3] - t0[3];
    const float det = du1 * dv2 - du2 * dv1, r = det < 0.0f ? -1.0f : 1.0f;
    float b[3], sign = 1.0f;
    for (int k = 0; k < 3; k++) { t[k] = (e1[k] * dv2 - e2[k] * dv1) * r; b[k] = (e2[k] * du1 - e1[k] * du2) * r; }
    if (fabsf(det) < 1e-6f || !pbr_norm(t)) { t[0] = 1.0f; t[1] = t[2] = 0.0f; sign = 0.0f; }
    else if ((n[1] * t[2] - n[2] * t[1]) * b[0] + (n[2] * t[0] - n[0] * t[2]) * b[1] +
             (n[0] * t[1] - n[1] * t[0]) * b[2] < 0.0f) sign = -1.0f;
    for (int i = 0; i < 3; i++) {
        float *a = t0 + i * TEXV + PBR_AT;
        PbrCorner *c = &s_pbr_c[first + i];
        pbr_oct(n, a); a[2] = ray[i][0]; a[3] = ray[i][1];
        pbr_oct(t, a + 4); a[6] = sign; a[7] = kart ? 3.0f : 1.0f;
        c->x = t0[i * TEXV]; c->y = t0[i * TEXV + 1]; c->z = z[i];
        c->n[0] = face[0]; c->n[1] = face[1]; c->n[2] = face[2];
    }
    s_pbr_any = 1; s_pbr_tris++;
}
static unsigned pbr_hash(const PbrCorner *c) {
    union { float f; uint32_t u; } a = {c->x}, b = {c->y}, d = {c->z};
    uint32_t h = a.u * 0x9E3779B1u ^ b.u * 0x85EBCA77u ^ d.u * 0xC2B2AE3Du;
    return (h ^ (h >> 15)) & 4095u;
}
/* Shared corners of the finished batch get one smooth normal. The same model
 * vertex goes through the GTE the same way, so equal corners are bit-equal. */
static void pbr_finish_batch(float *v, int nverts) {
    if (!s_pbr_any) return;
    s_pbr_any = 0;
    memset(s_pbr_head, 0xff, sizeof s_pbr_head);
    for (int i = 0; i < nverts; i++) {
        if (v[i * TEXV + PBR_AT + 7] < 0.5f) continue;
        const unsigned h = pbr_hash(&s_pbr_c[i]);
        s_pbr_c[i].next = s_pbr_head[h]; s_pbr_head[h] = i;
    }
    for (int i = 0; i < nverts; i++) {
        if (v[i * TEXV + PBR_AT + 7] < 0.5f) continue;
        const PbrCorner *c = &s_pbr_c[i];
        const float li = c->n[0] * c->n[0] + c->n[1] * c->n[1] + c->n[2] * c->n[2];
        float s[3] = {0.0f, 0.0f, 0.0f};
        for (int j = s_pbr_head[pbr_hash(c)]; j >= 0; j = s_pbr_c[j].next) {
            const PbrCorner *o = &s_pbr_c[j];
            if (o->x != c->x || o->y != c->y || o->z != c->z) continue;
            const float d = c->n[0] * o->n[0] + c->n[1] * o->n[1] + c->n[2] * o->n[2];
            const float lo = o->n[0] * o->n[0] + o->n[1] * o->n[1] + o->n[2] * o->n[2];
            if (d <= 0.0f || d * d < 0.45f * li * lo) continue;      /* sharper than about 48 degrees */
            s[0] += o->n[0]; s[1] += o->n[1]; s[2] += o->n[2];
        }
        if (pbr_norm(s)) pbr_oct(s, &v[i * TEXV + PBR_AT]);
    }
}
static GLuint pbr_material_texture(const uint8_t *nrm, const uint8_t *emi, int w, int h) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(PSXGL_TEXTURE_2D_ARRAY, t);
    glPixelStorei(PSXGL_UNPACK_ROW_LENGTH, 0);
    p_glTexImage3D(PSXGL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, w, h, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    p_glTexSubImage3D(PSXGL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, w, h, 1, GL_RGBA, GL_UNSIGNED_BYTE, nrm);
    p_glTexSubImage3D(PSXGL_TEXTURE_2D_ARRAY, 0, 0, 0, 1, w, h, 1, GL_RGBA, GL_UNSIGNED_BYTE, emi);
    glTexParameteri(PSXGL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(PSXGL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(PSXGL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(PSXGL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (p_glGenerateMipmap) p_glGenerateMipmap(PSXGL_TEXTURE_2D_ARRAY);
    return t;
}
static GLuint pbr_plain_material(void) {
    if (!s_mat_none) {
        const uint8_t n[4] = {128, 128, 166, 0}, e[4] = {0, 0, 0, 255};
        s_mat_none = pbr_material_texture(n, e, 1, 1);
    }
    return s_mat_none;
}
/* Maps for one replacement; rgba NULL reads the picture back from its texture. */
static GLuint pbr_build_material(GLuint tex, const GpuHdTextureImage *im, int kart) {
    const int w = (int)im->width, h = (int)im->height, mw = w > 1 ? w / 2 : 1, mh = h > 1 ? h / 2 : 1;
    const size_t mb = (size_t)mw * (size_t)mh * 4u;
    uint8_t *own = NULL, *out = (uint8_t *)malloc(mb * 2u);
    GLuint t = 0;
    if (!im->rgba && out) {
        own = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
        if (own) {
            glBindTexture(GL_TEXTURE_2D, tex);
            glPixelStorei(GL_PACK_ALIGNMENT, 4);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, own);
        }
    }
    const uint8_t *src = im->rgba ? im->rgba : own;
    if (src && out) {
        s_pbr_files += hd_material_build(im->path, src, (uint32_t)w, (uint32_t)h,
                                         im->rgba ? im->stride : (uint32_t)w * 4u, kart, out, out + mb);
        t = pbr_material_texture(out, out + mb, mw, mh);
        s_pbr_mats++;
    }
    free(own); free(out);
    return t;
}
