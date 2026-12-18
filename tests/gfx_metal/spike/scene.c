/* Copied from the Metal spikes (.engines/metal-research/spikes/common/scene.c,
 * 2026-12-18) for tests/gfx_metal; only the includes below were changed, so
 * a diff against the spike stays readable. Its GL reference picture is
 * reference_gl.png (Mesa llvmpipe, 480x320).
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
/* tests/gfx_metal: stb_image_write's implementation is in gfx_metal_test.c,
 * and the font is CLove's own embedded Vera (the same 65,932 bytes as the
 * spike's vera_ttf.h). */
#include "../../../src/include/stb_image_write.h"
#include "../../../src/graphics/vera_ttf.c"
#define vera_ttf defaultFontData

#define CANVAS_W 200
#define CANVAS_H 150
#define ATLAS 256
#define FONT_PX 18.0f
#define MAX_TEXT 64

static struct {
    gfx_texture *sprite, *checker, *dyn, *atlas, *canvas;
    gfx_shader *mix, *wave, *flash, *light;
    stbtt_fontinfo font;
    float scale;
    struct { int x, y, w, h, xoff, yoff; float adv; int ok; } glyph[128];
    int pen_x, pen_y, row_h;
    int draws;
} S;

/* ---- matrices: column-major, m[col*4+row], as CLove's mat4x4 ---- */

static void m_identity(float *m) {
    memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

/* CMath m4x4_newOrtho */
static void m_ortho(float *m, float l, float r, float b, float t, float n, float f) {
    m_identity(m);
    m[0] = 2.0f / (r - l);
    m[5] = 2.0f / (t - b);
    m[10] = -2.0f / (n - f);
    m[12] = -(r + l) / (r - l);
    m[13] = -(t + b) / (t - b);
    m[14] = (n + f) / (n - f);
}

/* translate(x,y) * rotate(a) * scale(sx,sy) * translate(-ox,-oy) */
static void m_transform(float *m, float x, float y, float a, float sx, float sy, float ox, float oy) {
    float c = cosf(a), s = sinf(a);
    m_identity(m);
    m[0] = c * sx;
    m[1] = s * sx;
    m[4] = -s * sy;
    m[5] = c * sy;
    m[12] = x - (m[0] * ox + m[4] * oy);
    m[13] = y - (m[1] * ox + m[5] * oy);
}

static gfx_builtins U(int canvas, float x, float y, float a, float sx, float sy, float w, float h,
                      float r, float g, float b, float al) {
    gfx_builtins u;
    if (canvas)
        m_ortho(u.projection, 0, CANVAS_W, 0, CANVAS_H, 0.1f, 100.0f); /* canvas.c: Y flipped */
    else
        m_ortho(u.projection, 0, GFX_W, GFX_H, 0, 0.1f, 100.0f);
    m_identity(u.view);
    m_transform(u.model, x, y, a, sx, sy, 0, 0);
    u.texture_rect[0] = 0;
    u.texture_rect[1] = 0;
    u.texture_rect[2] = 1;
    u.texture_rect[3] = 1;
    u.size[0] = w;
    u.size[1] = h;
    u.color[0] = r;
    u.color[1] = g;
    u.color[2] = b;
    u.color[3] = al;
    return u;
}

static int g_canvas; /* 1 while drawing into the canvas */

/* love.graphics.draw(image, x, y, r, sx, sy) with setColor(r,g,b,a) */
static void draw_image(gfx_texture *t, int tw, int th, float x, float y, float a, float sx, float sy,
                       float r, float g, float b, float al) {
    static const gfx_vertex quad[4] = {
        {0, 0, 0, 0, 1, 1, 1, 1}, {1, 0, 1, 0, 1, 1, 1, 1}, {0, 1, 0, 1, 1, 1, 1, 1}, {1, 1, 1, 1, 1, 1, 1, 1}};
    static const uint32_t idx[4] = {0, 1, 2, 3};
    gfx_builtins u = U(g_canvas, x, y, a, sx, sy, (float) tw, (float) th, r, g, b, al);
    gfx_draw(GFX_TRIANGLE_STRIP, quad, 4, idx, 4, t, &u);
    S.draws++;
}

/* love.graphics.rectangle("fill", ...): plain-colour shader */
static void draw_rect(float x, float y, float w, float h, float r, float g, float b, float al) {
    gfx_vertex v[4] = {{x, y, 0, 0, r, g, b, al}, {x + w, y, 0, 0, r, g, b, al},
                       {x, y + h, 0, 0, r, g, b, al}, {x + w, y + h, 0, 0, r, g, b, al}};
    static const uint32_t idx[6] = {0, 1, 2, 2, 1, 3};
    gfx_builtins u = U(g_canvas, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1);
    gfx_draw(GFX_TRIANGLES, v, 4, idx, 6, NULL, &u);
    S.draws++;
}

/* ---- glyph atlas, filled on demand (CLove font.c GlyphMap) ---- */

static void glyph_load(int ch) {
    int w, h, xo, yo, adv, lsb;
    unsigned char *bm = stbtt_GetCodepointBitmap(&S.font, S.scale, S.scale, ch, &w, &h, &xo, &yo);
    stbtt_GetCodepointHMetrics(&S.font, ch, &adv, &lsb);
    if (S.pen_x + w + 1 > ATLAS) {
        S.pen_x = 1;
        S.pen_y += S.row_h + 1;
        S.row_h = 0;
    }
    uint8_t *rgba = calloc((size_t) (w * h * 4) + 4, 1);
    for (int i = 0; i < w * h; i++) {
        rgba[i * 4 + 0] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = bm[i];
    }
    if (w > 0 && h > 0) gfx_texture_write(S.atlas, S.pen_x, S.pen_y, w, h, rgba); /* mid-frame */
    free(rgba);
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
    if (h > S.row_h) S.row_h = h;
}

/* love.graphics.print: one batch per string (CLove draws one per glyph page) */
static void draw_text(const char *s, float x, float y, float r, float g, float b, float al) {
    gfx_vertex v[MAX_TEXT * 4];
    uint32_t idx[MAX_TEXT * 6];
    int n = 0;
    float pen = 0;
    for (; *s && n < MAX_TEXT; s++) {
        int ch = (unsigned char) *s & 127;
        if (!S.glyph[ch].ok) glyph_load(ch);
        float x0 = pen + S.glyph[ch].xoff, y0 = FONT_PX + S.glyph[ch].yoff;
        float x1 = x0 + S.glyph[ch].w, y1 = y0 + S.glyph[ch].h;
        float u0 = S.glyph[ch].x / (float) ATLAS, v0 = S.glyph[ch].y / (float) ATLAS;
        float u1 = (S.glyph[ch].x + S.glyph[ch].w) / (float) ATLAS;
        float v1 = (S.glyph[ch].y + S.glyph[ch].h) / (float) ATLAS;
        gfx_vertex q[4] = {{x0, y0, u0, v0, 1, 1, 1, 1}, {x1, y0, u1, v0, 1, 1, 1, 1},
                           {x0, y1, u0, v1, 1, 1, 1, 1}, {x1, y1, u1, v1, 1, 1, 1, 1}};
        memcpy(&v[n * 4], q, sizeof q);
        uint32_t b0 = (uint32_t) n * 4;
        uint32_t q6[6] = {b0, b0 + 1, b0 + 2, b0 + 2, b0 + 1, b0 + 3};
        memcpy(&idx[n * 6], q6, sizeof q6);
        pen += S.glyph[ch].adv;
        n++;
    }
    gfx_builtins u = U(g_canvas, x, y, 0, 1, 1, 1, 1, r, g, b, al);
    gfx_draw(GFX_TRIANGLES, v, n * 4, idx, n * 6, S.atlas, &u);
    S.draws++;
}

/* ---- textures ---- */

static uint8_t *make_sprite(int n) {
    uint8_t *p = malloc((size_t) (n * n * 4));
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float dx = (x + 0.5f) / n - 0.5f, dy = (y + 0.5f) / n - 0.5f;
            float d = sqrtf(dx * dx + dy * dy) * 2.0f;
            float a = d < 0.8f ? 1.0f : (d < 1.0f ? (1.0f - d) / 0.2f : 0.0f);
            uint8_t *q = p + (y * n + x) * 4;
            q[0] = (uint8_t) (255 * (0.5f + dx));
            q[1] = (uint8_t) (255 * (0.5f + dy));
            q[2] = 220;
            q[3] = (uint8_t) (255 * a);
        }
    return p;
}

static uint8_t *make_checker(int n, int cell, uint32_t c0, uint32_t c1) {
    uint8_t *p = malloc((size_t) (n * n * 4));
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            uint32_t c = ((x / cell + y / cell) & 1) ? c1 : c0;
            uint8_t *q = p + (y * n + x) * 4;
            q[0] = c >> 24;
            q[1] = (c >> 16) & 255;
            q[2] = (c >> 8) & 255;
            q[3] = c & 255;
        }
    return p;
}

static gfx_shader *shader(const char *body, char *err, size_t errlen) {
    gfx_shader *s = gfx_shader_new(body, err, errlen);
    if (!s) fprintf(stderr, "shader failed: %s\n", err);
    return s;
}

int scene_init(char *err, size_t errlen) {
    memset(&S, 0, sizeof S);
    stbtt_InitFont(&S.font, vera_ttf, 0);
    S.scale = stbtt_ScaleForPixelHeight(&S.font, FONT_PX);
    S.pen_x = S.pen_y = 1;
    uint8_t *sp = make_sprite(32);
    S.sprite = gfx_texture_new(32, 32, sp, 1);
    free(sp);
    uint8_t *ck = make_checker(64, 8, 0xF2F2F2FF, 0x3060C0FF);
    S.checker = gfx_texture_new(64, 64, ck, 0);
    free(ck);
    S.dyn = gfx_texture_new(16, 16, NULL, 0);
    uint8_t *zero = calloc(ATLAS * ATLAS, 4);
    S.atlas = gfx_texture_new(ATLAS, ATLAS, zero, 1);
    free(zero);
    S.canvas = gfx_canvas_new(CANVAS_W, CANVAS_H);
    char light[1024];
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

int scene_draws_last_frame(void) { return S.draws; }

/* the hit-flash batch: one draw, 4 sprites, red = r + 2n (n = 0..255) */
static void draw_flash_batch(void) {
    gfx_vertex v[16];
    uint32_t idx[24];
    static const int flash[4] = {0, 85, 170, 255};
    for (int i = 0; i < 4; i++) {
        float x = 250 + i * 40.0f, y = 170, r = 0.8f + 2.0f * flash[i], g = 0.7f, b = 0.5f;
        gfx_vertex q[4] = {{x, y, 0, 0, r, g, b, 1}, {x + 32, y, 1, 0, r, g, b, 1},
                           {x, y + 32, 0, 1, r, g, b, 1}, {x + 32, y + 32, 1, 1, r, g, b, 1}};
        memcpy(&v[i * 4], q, sizeof q);
        uint32_t b0 = (uint32_t) i * 4;
        uint32_t q6[6] = {b0, b0 + 1, b0 + 2, b0 + 2, b0 + 1, b0 + 3};
        memcpy(&idx[i * 6], q6, sizeof q6);
    }
    gfx_builtins u = U(0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1);
    gfx_draw(GFX_TRIANGLES, v, 16, idx, 24, S.sprite, &u);
    S.draws++;
}

static void draw_points_and_lines(void) {
    gfx_vertex p[64], l[16];
    for (int i = 0; i < 64; i++) p[i] = (gfx_vertex){10.5f + i * 3.0f, 314.5f, 0, 0, 1, 1, 0.3f, 1};
    for (int i = 0; i < 16; i++) l[i] = (gfx_vertex){250.5f + i * 14.0f, (i & 1) ? 296.5f : 306.5f, 0, 0, 0.3f, 1, 0.5f, 1};
    gfx_builtins u = U(0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1);
    gfx_draw(GFX_POINTS, p, 64, NULL, 0, NULL, &u);
    gfx_draw(GFX_LINE_STRIP, l, 16, NULL, 0, NULL, &u);
    S.draws += 2;
}

static void draw_canvas_contents(float t) {
    g_canvas = 1;
    gfx_set_canvas(S.canvas);
    gfx_clear(0.10f, 0.10f, 0.20f, 1.0f);
    gfx_set_blend(GFX_BLEND_ALPHA);
    gfx_set_shader(NULL);
    for (int i = 0; i < 5; i++)
        draw_image(S.sprite, 32, 32, 20 + i * 35.0f, 30 + 10 * sinf(t + i), 0, 1, 1, 1, 0.6f + 0.1f * i, 0.4f, 1);
    draw_text("CANVAS", 10, 100, 1, 1, 0.6f, 1);
    int sc[4] = {10, 10, 90, 40}; /* canvas pixels, top-left origin */
    gfx_set_scissor(sc);
    draw_rect(0, 0, CANVAS_W, 60, 0.9f, 0.2f, 0.2f, 0.8f);
    gfx_set_scissor(NULL);
    g_canvas = 0;
    gfx_set_canvas(NULL);
}

static void draw_dyn_rewrite(void) {
    uint8_t *a = make_checker(16, 2, 0xE03030FF, 0xFFFFFFFF);
    uint8_t *b = make_checker(16, 4, 0x2040E0FF, 0xF0D020FF);
    gfx_texture_write(S.dyn, 0, 0, 16, 16, a);
    draw_image(S.dyn, 16, 16, 250, 60, 0, 3, 3, 1, 1, 1, 1);
    gfx_texture_write(S.dyn, 0, 0, 16, 16, b); /* same texture, same frame */
    draw_image(S.dyn, 16, 16, 310, 60, 0, 3, 3, 1, 1, 1, 1);
    free(a);
    free(b);
}

static void draw_user_shaders(float t) {
    float half = 0.5f;
    gfx_set_shader(S.mix);
    gfx_shader_send(S.mix, "amount", &half, 1);
    gfx_shader_send_texture(S.mix, "other", S.checker);
    draw_image(S.canvas, CANVAS_W, CANVAS_H, 20, 160, 0, 1, 1, 1, 1, 1, 1);
    gfx_set_shader(S.flash);
    draw_flash_batch();
    gfx_set_shader(S.wave);
    gfx_shader_send(S.wave, "time", &t, 1);
    draw_image(S.checker, 64, 64, 400, 110, 0, 1, 1, 1, 1, 1, 1);
    gfx_set_shader(S.light);
    gfx_set_blend(GFX_BLEND_ADDITIVE);
    draw_image(S.sprite, 32, 32, 410, 200, 0, 2, 2, 1, 0.8f, 0.5f, 1);
    gfx_set_shader(NULL);
}

static void draw_blend_modes(void) {
    gfx_set_blend(GFX_BLEND_ADDITIVE);
    for (int i = 0; i < 3; i++) draw_image(S.sprite, 32, 32, 250 + i * 14.0f, 225, 0, 1.5f, 1.5f, 0.9f, 0.4f, 0.2f, 1);
    gfx_set_blend(GFX_BLEND_MULTIPLY);
    draw_image(S.checker, 64, 64, 330, 225, 0, 0.75f, 0.75f, 1, 1, 1, 1);
    gfx_set_blend(GFX_BLEND_PREMULTIPLIED);
    draw_rect(390, 225, 30, 30, 0.2f, 0.4f, 0.1f, 0.5f);
    gfx_set_blend(GFX_BLEND_REPLACE);
    draw_rect(440, 0, 40, 20, 1, 0.5f, 0, 0.5f);
    gfx_set_blend(GFX_BLEND_ALPHA);
}

void scene_frame(int frame) {
    float t = frame / 60.0f;
    char buf[32];
    S.draws = 0;
    gfx_begin_frame();
    draw_canvas_contents(t);
    gfx_clear(0.18f, 0.22f, 0.28f, 1.0f);
    gfx_set_blend(GFX_BLEND_ALPHA);
    for (int i = 0; i < 120; i++) {
        float x = 12 + (i % 15) * 15.0f, y = 10 + (i / 15) * 17.0f;
        draw_image(S.sprite, 32, 32, x, y, i * 0.2f + t, 0.5f, 0.5f, 0.5f + (i % 3) * 0.25f,
                   0.5f + (i % 5) * 0.12f, 1.0f, 0.35f + (i % 7) * 0.1f);
    }
    draw_text("Hello, Metal!", 250, 8, 1, 1, 1, 1);
    snprintf(buf, sizeof buf, "frame %d", frame); /* new digits: atlas grows mid-frame */
    draw_text(buf, 250, 30, 0.6f, 1, 0.6f, 1);
    draw_dyn_rewrite();
    int sc[4] = {380, 60, 90, 40}; /* screen pixels, top-left origin */
    gfx_set_scissor(sc);
    draw_image(S.sprite, 32, 32, 360, 40, 0, 4, 4, 1, 1, 1, 1);
    draw_text("SCISSOR", 385, 70, 0, 0, 0, 1);
    gfx_set_scissor(NULL);
    draw_user_shaders(t);
    draw_blend_modes();
    draw_points_and_lines();
    gfx_end_frame();
}

void scene_stress_frame(int frame, int sprites) {
    float t = frame / 60.0f;
    S.draws = 0;
    gfx_begin_frame();
    gfx_clear(0.1f, 0.1f, 0.1f, 1);
    gfx_set_blend(GFX_BLEND_ALPHA);
    for (int i = 0; i < sprites; i++)
        draw_image(S.sprite, 32, 32, (float) ((i * 37) % GFX_W), (float) ((i * 53) % GFX_H), t + i, 0.5f, 0.5f, 1, 1, 1, 0.8f);
    draw_text("stress", 10, 10, 1, 1, 1, 1);
    gfx_end_frame();
}

int scene_png_write(const char *path, const uint8_t *rgba, int w, int h) {
    return stbi_write_png(path, w, h, 4, rgba, w * 4) ? 0 : -1;
}
