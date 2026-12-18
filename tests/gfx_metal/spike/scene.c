/* The Metal spikes' scene (.engines/metal-research/spikes/common/scene.c,
 * 2026-12-18), rewritten for tests/gfx_metal with every number named (CLove's
 * readability checks) and without the spikes' stress frame. It draws the same
 * pictures, byte for byte, as the copy it replaced. Its GL reference picture
 * is reference_gl.png (Mesa llvmpipe, 480x320, frame 4).
 *
 * The spike scene. It issues draws the way CLove does: an image is a unit
 * quad (TRIANGLE_STRIP of 4) re-uploaded per draw with size/model uniforms;
 * text is one indexed triangle batch per string whose glyphs are rasterized
 * into a shared atlas the first time they are seen, i.e. in the middle of a
 * frame, after earlier draws of the same frame already sampled the atlas. */
#include "scene.h"
#include "clove_shader.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "third/stb_truetype.h"
/* The font is CLove's own embedded Vera (the same 65,932 bytes as the
 * spike's vera_ttf.h). */
#include "../../../src/graphics/vera_ttf.c"
#define vera_ttf defaultFontData

/* Sizes: the canvas, the glyph atlas, text, the scene's textures. */
enum { CANVAS_W = 200, CANVAS_H = 150, ATLAS = 256, MAX_TEXT = 64, GLYPHS = 128 };
enum { SPRITE = 32, CHECKER = 64, CHECKER_CELL = 8, DYN = 16, LIGHT_LEN = 1024 };
static const float FONT_PX = 18.0f;

/* Vertices and indices of a quad, bytes and channels of an RGBA8 pixel. */
enum { QUAD_VERTS = 4, QUAD_INDICES = 6, RGBA = 4, CH_R = 0, CH_G = 1, CH_B = 2, CH_A = 3 };
enum { BYTE_MAX_VALUE = 255, SHIFT_R = 24, SHIFT_G = 16, SHIFT_B = 8 };

/* A column-major 4x4 matrix's elements, as CLove's mat4x4. */
enum { M_SIZE = 16, M_XX = 0, M_XY = 1, M_YX = 4, M_YY = 5, M_ZZ = 10, M_WW = 15 };
enum { M_TX = 12, M_TY = 13, M_TZ = 14 };
/* The texture_rect mat2's scale column. */
enum { RECT_SX = 2, RECT_SY = 3 };

/* The 2D projection's depth range, and the scene's clock. */
static const float Z_NEAR = 0.1f;
static const float Z_FAR = 100.0f;
static const float FPS = 60.0f;
static const float HALF = 0.5f;

static struct {
    gfx_texture *sprite, *checker, *dyn, *atlas, *canvas;
    gfx_shader *mix, *wave, *flash, *light;
    stbtt_fontinfo font;
    float scale;
    struct {
        int x, y, w, h, xoff, yoff;
        float adv;
        int ok;
    } glyph[GLYPHS];
    int pen_x, pen_y, row_h;
} S;

/* ---- matrices: column-major, m[col*4+row], as CLove's mat4x4 ---- */

static void m_identity(float *m) {
    memset(m, 0, M_SIZE * sizeof(float));
    m[M_XX] = m[M_YY] = m[M_ZZ] = m[M_WW] = 1.0f;
}

/* CMath m4x4_newOrtho */
static void m_ortho(float *m, float l, float r, float b, float t, float n, float f) {
    m_identity(m);
    m[M_XX] = 2.0f / (r - l);
    m[M_YY] = 2.0f / (t - b);
    m[M_ZZ] = -2.0f / (n - f);
    m[M_TX] = -(r + l) / (r - l);
    m[M_TY] = -(t + b) / (t - b);
    m[M_TZ] = (n + f) / (n - f);
}

/* translate(x,y) * rotate(a) * scale(sx,sy) */
static void m_transform(float *m, float x, float y, float a, float sx, float sy) {
    float c = cosf(a), s = sinf(a);
    m_identity(m);
    m[M_XX] = c * sx;
    m[M_XY] = s * sx;
    m[M_YX] = -s * sy;
    m[M_YY] = c * sy;
    m[M_TX] = x;
    m[M_TY] = y;
}

/* Where and how an image is drawn: love.graphics.draw(image, x, y, a, sx,
 * sy) with setColor(r, g, b, al). */
typedef struct {
    float x, y, a, sx, sy, r, g, b, al;
} place;

static const place PLAIN = {0, 0, 0, 1, 1, 1, 1, 1, 1};

static gfx_builtins U(int canvas, const place *p, float w, float h) {
    gfx_builtins u;
    if (canvas) {
        m_ortho(u.projection, 0, CANVAS_W, 0, CANVAS_H, Z_NEAR, Z_FAR); /* canvas.c: Y flipped */
    } else {
        m_ortho(u.projection, 0, GFX_W, GFX_H, 0, Z_NEAR, Z_FAR);
    }
    m_identity(u.view);
    m_transform(u.model, p->x, p->y, p->a, p->sx, p->sy);
    u.texture_rect[0] = 0;
    u.texture_rect[1] = 0;
    u.texture_rect[RECT_SX] = 1;
    u.texture_rect[RECT_SY] = 1;
    u.size[0] = w;
    u.size[1] = h;
    u.color[CH_R] = p->r;
    u.color[CH_G] = p->g;
    u.color[CH_B] = p->b;
    u.color[CH_A] = p->al;
    return u;
}

static int g_canvas; /* 1 while drawing into the canvas */

/* The quad (x0, y0)-(x1, y1) with uv (u0, v0)-(u1, v1) and one colour, in
 * strip order. */
static void quad_at(gfx_vertex *q, const float xy[QUAD_VERTS], const float uv[QUAD_VERTS],
                    const float rgba[RGBA]) {
    enum { X0, Y0, X1, Y1 };
    for (int i = 0; i < QUAD_VERTS; i++) {
        q[i] = (gfx_vertex){(i & 1) ? xy[X1] : xy[X0],
                            (i & 2) ? xy[Y1] : xy[Y0],
                            (i & 1) ? uv[X1] : uv[X0],
                            (i & 2) ? uv[Y1] : uv[Y0],
                            rgba[CH_R],
                            rgba[CH_G],
                            rgba[CH_B],
                            rgba[CH_A]};
    }
}

/* The two triangles of quad n, as a strip's vertices 0 1 2 3 make them. */
static void quad_indices(uint32_t *idx, int n) {
    static const uint32_t order[QUAD_INDICES] = {0, 1, 2, 2, 1, 3};
    for (int i = 0; i < QUAD_INDICES; i++) {
        idx[n * QUAD_INDICES + i] = (uint32_t)n * QUAD_VERTS + order[i];
    }
}

/* love.graphics.draw(image, ...) */
static void draw_image(gfx_texture *t, int tw, int th, const place *p) {
    static const gfx_vertex quad[QUAD_VERTS] = {{0, 0, 0, 0, 1, 1, 1, 1},
                                                {1, 0, 1, 0, 1, 1, 1, 1},
                                                {0, 1, 0, 1, 1, 1, 1, 1},
                                                {1, 1, 1, 1, 1, 1, 1, 1}};
    static const uint32_t idx[QUAD_VERTS] = {0, 1, 2, 3};
    gfx_builtins u = U(g_canvas, p, (float)tw, (float)th);
    gfx_draw(GFX_TRIANGLE_STRIP, quad, QUAD_VERTS, idx, QUAD_VERTS, t, &u);
}

/* love.graphics.rectangle("fill", ...): plain-colour shader */
static void draw_rect(const float xywh[RGBA], const float rgba[RGBA]) {
    enum { X, Y, W, H };
    const float xy[QUAD_VERTS] = {xywh[X], xywh[Y], xywh[X] + xywh[W], xywh[Y] + xywh[H]};
    const float uv[QUAD_VERTS] = {0, 0, 0, 0};
    gfx_vertex v[QUAD_VERTS];
    uint32_t idx[QUAD_INDICES];
    quad_at(v, xy, uv, rgba);
    quad_indices(idx, 0);
    gfx_builtins u = U(g_canvas, &PLAIN, 1, 1);
    gfx_draw(GFX_TRIANGLES, v, QUAD_VERTS, idx, QUAD_INDICES, NULL, &u);
}

/* ---- glyph atlas, filled on demand (CLove font.c GlyphMap) ---- */

/* The glyph's coverage as white RGBA8 with alpha, into the atlas at the pen. */
static void glyph_store(const unsigned char *bm, int w, int h) {
    uint8_t *rgba = calloc((size_t)(w * h * RGBA) + RGBA, 1);
    for (int i = 0; rgba && i < w * h; i++) {
        rgba[i * RGBA + CH_R] = rgba[i * RGBA + CH_G] = rgba[i * RGBA + CH_B] = BYTE_MAX_VALUE;
        rgba[i * RGBA + CH_A] = bm[i];
    }
    if (rgba && w > 0 && h > 0) {
        gfx_texture_write(S.atlas, S.pen_x, S.pen_y, w, h, rgba); /* mid-frame */
    }
    free(rgba);
}

static void glyph_load(int ch) {
    int w, h, xo, yo, adv, lsb;
    unsigned char *bm = stbtt_GetCodepointBitmap(&S.font, S.scale, S.scale, ch, &w, &h, &xo, &yo);
    stbtt_GetCodepointHMetrics(&S.font, ch, &adv, &lsb);
    if (S.pen_x + w + 1 > ATLAS) {
        S.pen_x = 1;
        S.pen_y += S.row_h + 1;
        S.row_h = 0;
    }
    glyph_store(bm, w, h);
    stbtt_FreeBitmap(bm, NULL);
    S.glyph[ch].x = S.pen_x;
    S.glyph[ch].y = S.pen_y;
    S.glyph[ch].w = w;
    S.glyph[ch].h = h;
    S.glyph[ch].xoff = xo;
    S.glyph[ch].yoff = yo;
    S.glyph[ch].adv = adv * S.scale;
    S.glyph[ch].ok = 1;
    S.pen_x += w + 1;
    if (h > S.row_h) {
        S.row_h = h;
    }
}

/* Glyph ch's quad at the pen, into quad n of v. */
static void glyph_quad(gfx_vertex *v, int n, int ch, float pen) {
    static const float white[RGBA] = {1, 1, 1, 1};
    float x0 = pen + S.glyph[ch].xoff, y0 = FONT_PX + S.glyph[ch].yoff;
    float x1 = x0 + S.glyph[ch].w, y1 = y0 + S.glyph[ch].h;
    float u0 = S.glyph[ch].x / (float)ATLAS, v0 = S.glyph[ch].y / (float)ATLAS;
    float u1 = (S.glyph[ch].x + S.glyph[ch].w) / (float)ATLAS;
    float v1 = (S.glyph[ch].y + S.glyph[ch].h) / (float)ATLAS;
    const float xy[QUAD_VERTS] = {x0, y0, x1, y1};
    const float uv[QUAD_VERTS] = {u0, v0, u1, v1};
    quad_at(&v[n * QUAD_VERTS], xy, uv, white);
}

/* love.graphics.print: one batch per string (CLove draws one per glyph page) */
static void draw_text(const char *s, float x, float y, const float rgba[RGBA]) {
    gfx_vertex v[MAX_TEXT * QUAD_VERTS];
    uint32_t idx[MAX_TEXT * QUAD_INDICES];
    int n = 0;
    float pen = 0;
    for (; *s && n < MAX_TEXT; s++) {
        int ch = (unsigned char)*s & (GLYPHS - 1);
        if (!S.glyph[ch].ok) {
            glyph_load(ch);
        }
        glyph_quad(v, n, ch, pen);
        quad_indices(idx, n);
        pen += S.glyph[ch].adv;
        n++;
    }
    const place at = {x, y, 0, 1, 1, rgba[CH_R], rgba[CH_G], rgba[CH_B], rgba[CH_A]};
    gfx_builtins u = U(g_canvas, &at, 1, 1);
    gfx_draw(GFX_TRIANGLES, v, n * QUAD_VERTS, idx, n * QUAD_INDICES, S.atlas, &u);
}

/* ---- textures ---- */

/* The sprite: a soft-edged disc, red across, green down, blue 220. */
static const float SPRITE_EDGE = 0.8f;
static const float SPRITE_FADE = 0.2f;
enum { SPRITE_BLUE = 220 };

static uint8_t *make_sprite(int n) {
    uint8_t *p = malloc((size_t)(n * n * RGBA));
    for (int y = 0; p && y < n; y++) {
        for (int x = 0; x < n; x++) {
            float dx = (x + HALF) / n - HALF, dy = (y + HALF) / n - HALF;
            float d = sqrtf(dx * dx + dy * dy) * 2.0f;
            float a = d < SPRITE_EDGE ? 1.0f : (d < 1.0f ? (1.0f - d) / SPRITE_FADE : 0.0f);
            uint8_t *q = p + (y * n + x) * RGBA;
            q[CH_R] = (uint8_t)(BYTE_MAX_VALUE * (HALF + dx));
            q[CH_G] = (uint8_t)(BYTE_MAX_VALUE * (HALF + dy));
            q[CH_B] = SPRITE_BLUE;
            q[CH_A] = (uint8_t)(BYTE_MAX_VALUE * a);
        }
    }
    return p;
}

/* An n x n checker of cell-sized squares, colours 0xRRGGBBAA. */
static uint8_t *make_checker(int n, int cell, uint32_t c0, uint32_t c1) {
    uint8_t *p = malloc((size_t)(n * n * RGBA));
    for (int y = 0; p && y < n; y++) {
        for (int x = 0; x < n; x++) {
            uint32_t c = ((x / cell + y / cell) & 1) ? c1 : c0;
            uint8_t *q = p + (y * n + x) * RGBA;
            q[CH_R] = c >> SHIFT_R;
            q[CH_G] = (c >> SHIFT_G) & BYTE_MAX_VALUE;
            q[CH_B] = (c >> SHIFT_B) & BYTE_MAX_VALUE;
            q[CH_A] = c & BYTE_MAX_VALUE;
        }
    }
    return p;
}

static gfx_shader *shader(const char *body, char *err, size_t errlen) {
    gfx_shader *s = gfx_shader_new(body, err, errlen);
    if (!s) {
        fprintf(stderr, "shader failed: %s\n", err);
    }
    return s;
}

static const uint32_t CHECKER_LIGHT = 0xF2F2F2FF;
static const uint32_t CHECKER_DARK = 0x3060C0FF;

static void make_textures(void) {
    uint8_t *sp = make_sprite(SPRITE);
    S.sprite = sp ? gfx_texture_new(SPRITE, SPRITE, sp, 1) : NULL;
    free(sp);
    uint8_t *ck = make_checker(CHECKER, CHECKER_CELL, CHECKER_LIGHT, CHECKER_DARK);
    S.checker = ck ? gfx_texture_new(CHECKER, CHECKER, ck, 0) : NULL;
    free(ck);
    S.dyn = gfx_texture_new(DYN, DYN, NULL, 0);
    uint8_t *zero = calloc(ATLAS * ATLAS, RGBA);
    S.atlas = zero ? gfx_texture_new(ATLAS, ATLAS, zero, 1) : NULL;
    free(zero);
    S.canvas = gfx_canvas_new(CANVAS_W, CANVAS_H);
}

int scene_init(char *err, size_t errlen) {
    memset(&S, 0, sizeof S);
    stbtt_InitFont(&S.font, vera_ttf, 0);
    S.scale = stbtt_ScaleForPixelHeight(&S.font, FONT_PX);
    S.pen_x = S.pen_y = 1;
    make_textures();
    char light[LIGHT_LEN];
    snprintf(light, sizeof light, user_effect_light_fmt, "2.500"); /* built at run time */
    S.mix = shader(user_effect_mix, err, errlen);
    S.wave = shader(user_effect_wave, err, errlen);
    S.flash = shader(user_effect_flash, err, errlen);
    S.light = shader(light, err, errlen);
    if (!S.sprite || !S.checker || !S.dyn || !S.atlas || !S.canvas) {
        snprintf(err, errlen, "texture or canvas creation failed");
        return -1;
    }
    return (S.mix && S.wave && S.flash && S.light) ? 0 : -1;
}

void scene_shutdown(void) {
    gfx_shader_free(S.mix);
    gfx_shader_free(S.wave);
    gfx_shader_free(S.flash);
    gfx_shader_free(S.light);
    gfx_texture_free(S.sprite);
    gfx_texture_free(S.checker);
    gfx_texture_free(S.dyn);
    gfx_texture_free(S.atlas);
    gfx_texture_free(S.canvas);
}

/* ---- the frame's parts ---- */

/* The hit-flash batch: one draw, 4 sprites, red = r + 2n (n = 0..255). */
enum { FLASH_SPRITES = 4, FLASH_X = 250, FLASH_Y = 170, FLASH_SIZE = 32 };
static const float FLASH_STEP = 40.0f;
static const float FLASH_RGB[3] = {0.8f, 0.7f, 0.5f};

static void draw_flash_batch(void) {
    static const int flash[FLASH_SPRITES] = {0, 85, 170, 255};
    static const float uv[QUAD_VERTS] = {0, 0, 1, 1};
    gfx_vertex v[FLASH_SPRITES * QUAD_VERTS];
    uint32_t idx[FLASH_SPRITES * QUAD_INDICES];
    for (int i = 0; i < FLASH_SPRITES; i++) {
        float x = FLASH_X + i * FLASH_STEP, y = FLASH_Y;
        const float rgba[RGBA] = {FLASH_RGB[CH_R] + 2.0f * flash[i], FLASH_RGB[CH_G],
                                  FLASH_RGB[CH_B], 1};
        const float xy[QUAD_VERTS] = {x, y, x + FLASH_SIZE, y + FLASH_SIZE};
        quad_at(&v[i * QUAD_VERTS], xy, uv, rgba);
        quad_indices(idx, i);
    }
    gfx_builtins u = U(0, &PLAIN, 1, 1);
    gfx_draw(GFX_TRIANGLES, v, FLASH_SPRITES * QUAD_VERTS, idx, FLASH_SPRITES * QUAD_INDICES,
             S.sprite, &u);
}

/* A row of points along the bottom and a zigzag line strip. */
enum { POINTS = 64, LINE_VERTS = 16 };
static const gfx_vertex POINT = {10.5f, 314.5f, 0, 0, 1, 1, 0.3f, 1};
static const gfx_vertex LINE = {250.5f, 306.5f, 0, 0, 0.3f, 1, 0.5f, 1};
static const float POINT_STEP = 3.0f;
static const float LINE_STEP = 14.0f;
static const float LINE_UP_Y = 296.5f;

static void draw_points_and_lines(void) {
    gfx_vertex p[POINTS], l[LINE_VERTS];
    for (int i = 0; i < POINTS; i++) {
        p[i] = POINT;
        p[i].x = POINT.x + i * POINT_STEP;
    }
    for (int i = 0; i < LINE_VERTS; i++) {
        l[i] = LINE;
        l[i].x = LINE.x + i * LINE_STEP;
        l[i].y = (i & 1) ? LINE_UP_Y : LINE.y;
    }
    gfx_builtins u = U(0, &PLAIN, 1, 1);
    gfx_draw(GFX_POINTS, p, POINTS, NULL, 0, NULL, &u);
    gfx_draw(GFX_LINE_STRIP, l, LINE_VERTS, NULL, 0, NULL, &u);
}

/* The canvas: five bobbing sprites, a label and a scissored red band. */
enum { CANVAS_SPRITES = 5, CANVAS_SPRITE_X = 20, CANVAS_SPRITE_Y = 30, CANVAS_BOB = 10 };
static const float CANVAS_CLEAR[RGBA] = {0.10f, 0.10f, 0.20f, 1.0f};
static const float CANVAS_SPRITE_STEP = 35.0f;
static const float CANVAS_SPRITE_G = 0.6f;
static const float CANVAS_SPRITE_G_STEP = 0.1f;
static const float CANVAS_SPRITE_B = 0.4f;
static const float CANVAS_TEXT_RGBA[RGBA] = {1, 1, 0.6f, 1};
static const float CANVAS_TEXT_XY[2] = {10, 100};
static const int CANVAS_SCISSOR[RGBA] = {10, 10, 90, 40}; /* canvas pixels, top-left origin */
static const float CANVAS_BAND[RGBA] = {0, 0, CANVAS_W, 60};
static const float CANVAS_BAND_RGBA[RGBA] = {0.9f, 0.2f, 0.2f, 0.8f};

static void draw_canvas_contents(float t) {
    g_canvas = 1;
    gfx_set_canvas(S.canvas);
    gfx_clear(CANVAS_CLEAR[CH_R], CANVAS_CLEAR[CH_G], CANVAS_CLEAR[CH_B], CANVAS_CLEAR[CH_A]);
    gfx_set_blend(GFX_BLEND_ALPHA);
    gfx_set_shader(NULL);
    for (int i = 0; i < CANVAS_SPRITES; i++) {
        const place p = {CANVAS_SPRITE_X + i * CANVAS_SPRITE_STEP,
                         CANVAS_SPRITE_Y + CANVAS_BOB * sinf(t + i),
                         0,
                         1,
                         1,
                         1,
                         CANVAS_SPRITE_G + CANVAS_SPRITE_G_STEP * i,
                         CANVAS_SPRITE_B,
                         1};
        draw_image(S.sprite, SPRITE, SPRITE, &p);
    }
    draw_text("CANVAS", CANVAS_TEXT_XY[0], CANVAS_TEXT_XY[1], CANVAS_TEXT_RGBA);
    gfx_set_scissor(CANVAS_SCISSOR);
    draw_rect(CANVAS_BAND, CANVAS_BAND_RGBA);
    gfx_set_scissor(NULL);
    g_canvas = 0;
    gfx_set_canvas(NULL);
}

/* One texture rewritten whole twice in a frame, drawn after each write. */
enum { DYN_CELL_A = 2, DYN_CELL_B = 4 };
static const uint32_t DYN_A[2] = {0xE03030FF, 0xFFFFFFFF};
static const uint32_t DYN_B[2] = {0x2040E0FF, 0xF0D020FF};
static const place DYN_AT_A = {250, 60, 0, 3, 3, 1, 1, 1, 1};
static const place DYN_AT_B = {310, 60, 0, 3, 3, 1, 1, 1, 1};

static void draw_dyn_rewrite(void) {
    uint8_t *a = make_checker(DYN, DYN_CELL_A, DYN_A[0], DYN_A[1]);
    uint8_t *b = make_checker(DYN, DYN_CELL_B, DYN_B[0], DYN_B[1]);
    if (a && b) {
        gfx_texture_write(S.dyn, 0, 0, DYN, DYN, a);
        draw_image(S.dyn, DYN, DYN, &DYN_AT_A);
        gfx_texture_write(S.dyn, 0, 0, DYN, DYN, b); /* same texture, same frame */
        draw_image(S.dyn, DYN, DYN, &DYN_AT_B);
    }
    free(a);
    free(b);
}

/* The four user shaders: two textures mixed, a wave, the hit flash, a light. */
static const place MIX_AT = {20, 160, 0, 1, 1, 1, 1, 1, 1};
static const place WAVE_AT = {400, 110, 0, 1, 1, 1, 1, 1, 1};
static const place LIGHT_AT = {410, 200, 0, 2, 2, 1, 0.8f, 0.5f, 1};

static void draw_user_shaders(float t) {
    float half = HALF;
    gfx_set_shader(S.mix);
    gfx_shader_send(S.mix, "amount", &half, 1);
    gfx_shader_send_texture(S.mix, "other", S.checker);
    draw_image(S.canvas, CANVAS_W, CANVAS_H, &MIX_AT);
    gfx_set_shader(S.flash);
    draw_flash_batch();
    gfx_set_shader(S.wave);
    gfx_shader_send(S.wave, "time", &t, 1);
    draw_image(S.checker, CHECKER, CHECKER, &WAVE_AT);
    gfx_set_shader(S.light);
    gfx_set_blend(GFX_BLEND_ADDITIVE);
    draw_image(S.sprite, SPRITE, SPRITE, &LIGHT_AT);
    gfx_set_shader(NULL);
}

/* Additive sprites, a multiplied checker, premultiplied and replaced rects. */
enum { ADD_SPRITES = 3 };
static const place ADD_AT = {250, 225, 0, 1.5f, 1.5f, 0.9f, 0.4f, 0.2f, 1};
static const float ADD_STEP = 14.0f;
static const place MULTIPLY_AT = {330, 225, 0, 0.75f, 0.75f, 1, 1, 1, 1};
static const float PREMULTIPLIED_RECT[RGBA] = {390, 225, 30, 30};
static const float PREMULTIPLIED_RGBA[RGBA] = {0.2f, 0.4f, 0.1f, 0.5f};
static const float REPLACE_RECT[RGBA] = {440, 0, 40, 20};
static const float REPLACE_RGBA[RGBA] = {1, 0.5f, 0, 0.5f};

static void draw_blend_modes(void) {
    gfx_set_blend(GFX_BLEND_ADDITIVE);
    for (int i = 0; i < ADD_SPRITES; i++) {
        place p = ADD_AT;
        p.x = ADD_AT.x + i * ADD_STEP;
        draw_image(S.sprite, SPRITE, SPRITE, &p);
    }
    gfx_set_blend(GFX_BLEND_MULTIPLY);
    draw_image(S.checker, CHECKER, CHECKER, &MULTIPLY_AT);
    gfx_set_blend(GFX_BLEND_PREMULTIPLIED);
    draw_rect(PREMULTIPLIED_RECT, PREMULTIPLIED_RGBA);
    gfx_set_blend(GFX_BLEND_REPLACE);
    draw_rect(REPLACE_RECT, REPLACE_RGBA);
    gfx_set_blend(GFX_BLEND_ALPHA);
}

/* 120 rotating, tinted sprites in rows of 15. */
enum { FIELD_SPRITES = 120, FIELD_COLS = 15, FIELD_X = 12, FIELD_Y = 10 };
enum { FIELD_R_MOD = 3, FIELD_G_MOD = 5, FIELD_A_MOD = 7 };
static const float FIELD_STEP_X = 15.0f;
static const float FIELD_STEP_Y = 17.0f;
static const float FIELD_TURN = 0.2f;
static const float FIELD_R_STEP = 0.25f;
static const float FIELD_G_STEP = 0.12f;
static const float FIELD_A0 = 0.35f;
static const float FIELD_A_STEP = 0.1f;

static void draw_sprite_field(float t) {
    for (int i = 0; i < FIELD_SPRITES; i++) {
        float x = FIELD_X + (i % FIELD_COLS) * FIELD_STEP_X;
        float y = FIELD_Y + (i / FIELD_COLS) * FIELD_STEP_Y;
        const place p = {x,
                         y,
                         i * FIELD_TURN + t,
                         HALF,
                         HALF,
                         HALF + (i % FIELD_R_MOD) * FIELD_R_STEP,
                         HALF + (i % FIELD_G_MOD) * FIELD_G_STEP,
                         1.0f,
                         FIELD_A0 + (i % FIELD_A_MOD) * FIELD_A_STEP};
        draw_image(S.sprite, SPRITE, SPRITE, &p);
    }
}

/* Text (new digits grow the atlas mid-frame) and a scissored sprite + label. */
enum { LABEL_LEN = 32 };
static const float SCREEN_CLEAR[RGBA] = {0.18f, 0.22f, 0.28f, 1.0f};
static const float TITLE_XY[2] = {250, 8};
static const float FRAME_XY[2] = {250, 30};
static const float FRAME_RGBA[RGBA] = {0.6f, 1, 0.6f, 1};
static const int SCREEN_SCISSOR[RGBA] = {380, 60, 90, 40}; /* screen pixels, top-left origin */
static const place SCISSORED_AT = {360, 40, 0, 4, 4, 1, 1, 1, 1};
static const float SCISSOR_TEXT_XY[2] = {385, 70};

static void draw_labels(int frame) {
    static const float white[RGBA] = {1, 1, 1, 1};
    static const float black[RGBA] = {0, 0, 0, 1};
    char buf[LABEL_LEN];
    draw_text("Hello, Metal!", TITLE_XY[0], TITLE_XY[1], white);
    snprintf(buf, sizeof buf, "frame %d", frame); /* new digits: atlas grows mid-frame */
    draw_text(buf, FRAME_XY[0], FRAME_XY[1], FRAME_RGBA);
    draw_dyn_rewrite();
    gfx_set_scissor(SCREEN_SCISSOR);
    draw_image(S.sprite, SPRITE, SPRITE, &SCISSORED_AT);
    draw_text("SCISSOR", SCISSOR_TEXT_XY[0], SCISSOR_TEXT_XY[1], black);
    gfx_set_scissor(NULL);
}

void scene_frame(int frame) {
    float t = frame / FPS;
    gfx_begin_frame();
    draw_canvas_contents(t);
    gfx_clear(SCREEN_CLEAR[CH_R], SCREEN_CLEAR[CH_G], SCREEN_CLEAR[CH_B], SCREEN_CLEAR[CH_A]);
    gfx_set_blend(GFX_BLEND_ALPHA);
    draw_sprite_field(t);
    draw_labels(frame);
    draw_user_shaders(t);
    draw_blend_modes();
    draw_points_and_lines();
    gfx_end_frame();
}
