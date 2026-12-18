/* Spike interface: the slice of CLove's graphics that every candidate library
 * must carry. It mirrors the backend.h shape of metal-rec.md (opaque handles,
 * CLove's 32-byte vertex, per-draw CLove uniforms, run-time user shaders), so
 * a spike's code maps onto CLove's real backend interface later.
 *
 * Conventions (shared code does the GL-specific conversions, as in CLove):
 *  - Matrices are column-major float[16], exactly what CLove computes for GL:
 *    screen projection = ortho(0,w,h,0,0.1,100); canvas projection =
 *    ortho(0,w,0,h,0.1,100) (Y flipped, GL convention). A backend whose clip
 *    space differs (Metal: z 0..1, row 0 at NDC y=+1) fixes that up itself.
 *  - Scissor rectangles are in pixels of the current target, origin at the
 *    TOP-left of the picture as the player sees it (canvas or screen).
 *  - Readback returns RGBA8 rows from the top down.
 *  - Vertex colours are float and may exceed 1.0 (Idolbreakers' hit flash).
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define GFX_W 480
#define GFX_H 320

typedef struct {
    float x, y;       /* position */
    float u, v;       /* texture coordinate */
    float r, g, b, a; /* colour, float, may be > 1 */
} gfx_vertex;         /* == CLove graphics_Vertex, 32 bytes */

typedef struct gfx_texture gfx_texture;
typedef struct gfx_shader gfx_shader;

typedef enum {
    GFX_BLEND_ALPHA,
    GFX_BLEND_ADDITIVE,
    GFX_BLEND_MULTIPLY,
    GFX_BLEND_REPLACE,
    GFX_BLEND_PREMULTIPLIED
} gfx_blend;

typedef enum { GFX_TRIANGLES, GFX_TRIANGLE_STRIP, GFX_LINE_STRIP, GFX_POINTS } gfx_prim;

/* Floats in a 4x4 matrix and in a vec4. */
enum { GFX_MAT4 = 16, GFX_VEC4 = 4 };

/* CLove's per-draw built-in uniforms (shader.c graphics_Shader_activate). */
typedef struct {
    float projection[GFX_MAT4];
    float view[GFX_MAT4];
    float model[GFX_MAT4];
    float texture_rect[GFX_VEC4]; /* mat2: column 0 offset (x,y), column 1 scale */
    float size[2];
    float color[GFX_VEC4];
} gfx_builtins;

/* ---- implemented by each backend ---- */

/* platform_view: NULL renders offscreen (macOS tests, no window). On iOS it
 * is the UIView/CAMetalLayer/SDL_Window the app hands over (backend-defined).
 * width/height: the picture in points == pixels for the spike. */
int gfx_init(void *platform_view, int width, int height);
void gfx_shutdown(void);
const char *gfx_name(void);

/* RGBA8 straight alpha. rgba may be NULL (contents undefined). */
gfx_texture *gfx_texture_new(int w, int h, const uint8_t *rgba, int linear);
/* May be called at ANY time, including between draws of the same frame,
 * and on a texture that earlier draws of this frame already sampled: those
 * earlier draws must still see the old contents (GL semantics). */
void gfx_texture_write(gfx_texture *t, int x, int y, int w, int h, const uint8_t *rgba);
void gfx_texture_free(gfx_texture *t);
/* A canvas: a colour render target that can also be drawn as a texture. */
gfx_texture *gfx_canvas_new(int w, int h);

/* effect_body: a CLove/LOVE fragment body defining
 *   vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen_coords)
 * in CLove's GLSL 3.30 dialect (extern, Image, Texel). The backend wraps it in
 * CLove's header/footer (common/clove_shader.h) and translates at run time. */
gfx_shader *gfx_shader_new(const char *effect_body, char *err, size_t errlen);
/* Persistent values, as GL program uniforms are. nfloats: 1..16. */
int gfx_shader_send(gfx_shader *s, const char *name, const float *v, int nfloats);
int gfx_shader_send_texture(gfx_shader *s, const char *name, gfx_texture *t);
void gfx_shader_free(gfx_shader *s);

void gfx_begin_frame(void);
void gfx_set_canvas(gfx_texture *canvas); /* NULL = the screen */
void gfx_clear(float r, float g, float b, float a);
void gfx_set_scissor(const int *rect); /* x,y,w,h top-left origin, or NULL */
void gfx_set_blend(gfx_blend mode);
void gfx_set_shader(gfx_shader *s); /* NULL = CLove's default shader */
/* tex == NULL draws with CLove's plain-colour shader (shapes), ignoring the
 * user shader, as CLove's geometry.c does. Vertex data is fresh on every call
 * (CLove re-uploads per draw). idx may be NULL (non-indexed). */
void gfx_draw(gfx_prim prim, const gfx_vertex *v, int nv, const uint32_t *idx, int ni,
              gfx_texture *tex, const gfx_builtins *u);
void gfx_end_frame(void);
/* After gfx_end_frame: copy the last finished screen picture, RGBA8 top-down,
 * GFX_W*GFX_H*4 bytes. Returns 0 on success. */
int gfx_read_screen(uint8_t *rgba_topdown);
