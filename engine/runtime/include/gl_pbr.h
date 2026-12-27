/* gl_pbr.h -- physically based lighting of PGXP-proven 3D triangles in the
 * OpenGL renderer. Off by default; 2D, the HUD and menus are never lit. */
#ifndef PSX_GL_PBR_H
#define PSX_GL_PBR_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct GlPbr {
    float on, emissive, rim, relief;        /* u_pb0 */
    float gloss, sun, ambient, reflect;     /* u_pb1 */
    float light[3], up[3];                  /* view space, unit length */
    float sun_color[3], sky[3], horizon[3], ground[3];   /* linear */
} GlPbr;
/* Any thread, any time (once per frame is normal); the next batch uses it. */
void gl_renderer_set_pbr(const GlPbr *p);
/* 3D triangles as lines: 0 off, 1 lines on a dark body, 2 lines over the picture. */
void gl_renderer_set_wireframe(int mode);
int  gl_renderer_pbr_stats(uint64_t *lit_triangles, uint64_t *materials, int *files);

/* Material maps of one replacement image, at half its size: `nrm` = tangent
 * normal xy, roughness, metallic; `emi` = linear emissive rgb, occlusion.
 * <name>_normal, _metallic, _roughness and _emissive (.png, .webp, .jpg) next
 * to the image win; what is missing is derived from the picture. `path` may be
 * NULL. Both buffers hold w2*h2*4 bytes with w2 = max(1,w/2). Returns the
 * number of map files used. */
int hd_material_build(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h,
                      uint32_t stride, int kart, uint8_t *nrm, uint8_t *emi);
#ifdef __cplusplus
}
#endif
#endif
