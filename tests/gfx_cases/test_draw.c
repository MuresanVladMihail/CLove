/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* State, pipeline, shader and draw cases (area C: Metal's sections 7-9, GL's
 * sections 8-9). Each case draws through the backend.h table only, reads the
 * pixels back and probes them against values computed on the CPU; the
 * counters, where the backend has them, come from gt_stat(). */
#include "harness.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- shared values and helpers ------------------------------------------------- */

enum { CH_R = 0, CH_G = 1, CH_B = 2, CH_A = 3 };

/* Cells: squares in a row along the top of the screen, one per probe. */
enum { CELL = 40, CELL_STEP = 56, CELL_MARGIN = 8, CELL_PROBE = CELL / 2 };

/* The canvases these cases make. */
enum { CANVAS = 64 };

/* A byte's full value, and a probe's tolerance where the GPU blends or
 * interpolates (rounding of a computed value). */
enum { BYTE_MAX = 255, GT_NEAR = 2 };

static const float BLACK[GT_RGBA] = {0, 0, 0, 0};
static const float RED[GT_RGBA] = {1.0f, 0, 0, 1.0f};
static const float GREEN[GT_RGBA] = {0, 1.0f, 0, 1.0f};
static const float BLUE[GT_RGBA] = {0, 0, 1.0f, 1.0f};
static const float WHITE[GT_RGBA] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float YELLOW[GT_RGBA] = {1.0f, 1.0f, 0, 1.0f};

static int64_t stat(const char *name) { return gt_stat(name); }

static clove_gfx_rect cell(int i) {
    clove_gfx_rect r = {CELL_MARGIN + i * CELL_STEP, CELL_MARGIN, CELL, CELL};
    return r;
}

static bool expect_cell(gfx_test *t, int i, const unsigned char want[GT_RGBA], int tolerance,
                        const char *what) {
    clove_gfx_rect r = cell(i);
    return gt_expect(t, r.x + CELL_PROBE, r.y + CELL_PROBE, want, tolerance, what);
}

static bool expect_float(gfx_test *t, int x, int y, const float rgba[GT_RGBA], const char *what) {
    unsigned char want[GT_RGBA];
    gt_bytes(rgba, want);
    return gt_expect(t, x, y, want, GT_EXACT, what);
}

/* Draws rectangle r with `shader`, the built-ins b and vertex colour rgba,
 * the vertices from stream_alloc (as geometry.c draws a filled rectangle). */
static void quad_draw(gfx_test *t, clove_gfx_shader *shader, const clove_gfx_rect *r,
                      const float rgba[GT_RGBA], const clove_gfx_builtins *b) {
    enum { QUAD = 4 };
    static const float CORNERS[QUAD][2] = {{0, 0}, {1.0f, 0}, {0, 1.0f}, {1.0f, 1.0f}};
    clove_gfx_buffer *buffer = NULL;
    size_t offset = 0;
    clove_gfx_vertex_2d *v = t->gfx->stream_alloc(
        CLOVE_GFX_BUFFER_VERTEX, sizeof(clove_gfx_vertex_2d) * QUAD, &buffer, &offset);
    if (!gt_check(t, v != NULL, "stream_alloc returns memory")) {
        return;
    }
    for (int i = 0; i < QUAD; i++) {
        v[i].pos[0] = (float)r->x + CORNERS[i][0] * (float)r->w;
        v[i].pos[1] = (float)r->y + CORNERS[i][1] * (float)r->h;
        v[i].uv[0] = CORNERS[i][0];
        v[i].uv[1] = CORNERS[i][1];
        memcpy(v[i].color, rgba, sizeof v[i].color);
    }
    clove_gfx_draw draw = {0};
    draw.primitive = CLOVE_GFX_TRIANGLE_STRIP;
    draw.layout = CLOVE_GFX_LAYOUT_2D;
    draw.vertex_buffer = buffer;
    draw.vertex_offset = offset;
    draw.count = QUAD;
    draw.builtins = b;
    t->gfx->shader_use(shader);
    t->gfx->draw(&draw);
}

/* A LOVE_2D shader with this effect() body; its reflection into *r. */
static clove_gfx_shader *love_shader(gfx_test *t, const char *effect, clove_gfx_reflection *r) {
    clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_LOVE_2D, NULL, effect, NULL};
    clove_gfx_shader_result result = {CLOVE_GFX_SHADER_OK, NULL, NULL, NULL};
    clove_gfx_shader *shader = t->gfx->shader_new(&desc, r, &result);
    if (!shader) {
        printf("  shader_new failed (%d): %s\n", (int)result.status, gt_result_log(&result, ""));
    }
    gt_result_free(&result);
    gt_check(t, shader != NULL, "the case's shader compiles");
    return shader;
}

/* A render-target texture and its canvas (with or without depth). */
static clove_gfx_target *canvas_new(gfx_test *t, bool depth, clove_gfx_texture **color) {
    clove_gfx_texture_desc desc = {CANVAS, CANVAS, CLOVE_GFX_FORMAT_RGBA8, false, true, NULL};
    *color = t->gfx->texture_new(&desc);
    clove_gfx_target *canvas = *color ? t->gfx->target_new(*color, depth) : NULL;
    gt_check(t, canvas != NULL, "a 64x64 canvas");
    return canvas;
}

static void canvas_free(gfx_test *t, clove_gfx_target *canvas, clove_gfx_texture *color) {
    t->gfx->target_free(canvas);
    t->gfx->texture_free(color);
}

/* ---- blend_modes --------------------------------------------------------------- */

typedef enum {
    F_ZERO,
    F_ONE,
    F_SRC_ALPHA,
    F_ONE_MINUS_SRC_ALPHA,
    F_DST_COLOR,
    F_ONE_MINUS_SRC_COLOR
} factor;

enum { BLEND_NONE = -1 }; /* no blend() call yet: the initial state */

typedef struct {
    int mode;
    factor src_rgb;
    factor dst_rgb;
    factor src_alpha;
    factor dst_alpha;
    bool reverse; /* REVERSE_SUBTRACT: dst - src */
    const char *name;
} blend_case;

/* Docs 5.9 and 5.14, as the CPU computes them. */
static const blend_case BLENDS[] = {
    {BLEND_NONE, F_SRC_ALPHA, F_ONE_MINUS_SRC_ALPHA, F_SRC_ALPHA, F_ONE_MINUS_SRC_ALPHA, false,
     "initial"},
    {CLOVE_GFX_BLEND_ADDITIVE, F_SRC_ALPHA, F_ONE, F_SRC_ALPHA, F_ONE, false, "additive"},
    {CLOVE_GFX_BLEND_ALPHA, F_SRC_ALPHA, F_ONE_MINUS_SRC_ALPHA, F_ONE, F_ONE_MINUS_SRC_ALPHA, false,
     "alpha"},
    {CLOVE_GFX_BLEND_SUBTRACTIVE, F_SRC_ALPHA, F_ONE, F_SRC_ALPHA, F_ONE, true, "subtractive"},
    {CLOVE_GFX_BLEND_MULTIPLICATIVE, F_DST_COLOR, F_ZERO, F_DST_COLOR, F_ZERO, false,
     "multiplicative"},
    {CLOVE_GFX_BLEND_PREMULTIPLIED, F_ONE, F_ONE_MINUS_SRC_ALPHA, F_ONE, F_ONE_MINUS_SRC_ALPHA,
     false, "premultiplied"},
    {CLOVE_GFX_BLEND_REPLACE, F_ONE, F_ZERO, F_ONE, F_ZERO, false, "replace"},
    {CLOVE_GFX_BLEND_SCREEN, F_ONE, F_ONE_MINUS_SRC_COLOR, F_ONE, F_ONE_MINUS_SRC_COLOR, false,
     "screen"},
};

static const float BLEND_DST[GT_RGBA] = {0.2f, 0.4f, 0.6f, 0.8f};
static const float BLEND_SRC[GT_RGBA] = {0.8f, 0.6f, 0.4f, 0.5f};

static float factor_value(factor f, int ch, const float d[GT_RGBA]) {
    switch (f) {
    case F_ZERO:
        return 0;
    case F_ONE:
        return 1.0f;
    case F_SRC_ALPHA:
        return BLEND_SRC[CH_A];
    case F_ONE_MINUS_SRC_ALPHA:
        return 1.0f - BLEND_SRC[CH_A];
    case F_DST_COLOR:
        return d[ch];
    default:
        return 1.0f - BLEND_SRC[ch];
    }
}

/* What a blend of BLEND_SRC over the stored background gives. */
static void blend_expect(const blend_case *c, unsigned char out[GT_RGBA]) {
    unsigned char stored[GT_RGBA];
    float d[GT_RGBA];
    float v[GT_RGBA];
    gt_bytes(BLEND_DST, stored);
    for (int ch = 0; ch < GT_RGBA; ch++) {
        d[ch] = (float)stored[ch] / (float)BYTE_MAX;
    }
    for (int ch = 0; ch < GT_RGBA; ch++) {
        bool alpha = ch == CH_A;
        float s = BLEND_SRC[ch] * factor_value(alpha ? c->src_alpha : c->src_rgb, ch, d);
        float k = d[ch] * factor_value(alpha ? c->dst_alpha : c->dst_rgb, ch, d);
        v[ch] = c->reverse ? k - s : s + k;
    }
    gt_bytes(v, out);
}

/* The seven blend modes and the initial state, each over a known
 * background, with the factors of docs 5.9 computed on the CPU. */
static bool test_blend_modes(gfx_test *t) {
    int count = (int)(sizeof BLENDS / sizeof BLENDS[0]);
    if (!gt_shaders(t)) {
        return false;
    }
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLEND_DST, 1.0f);
    for (int i = 0; i < count; i++) {
        clove_gfx_rect r = cell(i);
        if (BLENDS[i].mode != BLEND_NONE) {
            t->gfx->blend((clove_gfx_blend)BLENDS[i].mode);
        }
        gt_rect(t, (float)r.x, (float)r.y, (float)r.w, (float)r.h, BLEND_SRC);
    }
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (!gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        return false;
    }
    for (int i = 0; i < count; i++) {
        unsigned char want[GT_RGBA];
        blend_expect(&BLENDS[i], want);
        expect_cell(t, i, want, GT_EXACT, BLENDS[i].name);
    }
    expect_float(t, CELL_MARGIN / 2, t->height / 2, BLEND_DST, "background");
    gt_png(t, NULL);
    return true;
}

/* ---- clear_scissor_mask ---------------------------------------------------------- */

static const clove_gfx_rect BOX = {10, 60, 20, 20};
static const clove_gfx_rect BOX_EDGE = {470, 310, 20, 20}; /* partly outside: clipped */
static const clove_gfx_rect BOX_OUTSIDE = {600, 0, 10, 10};
/* A negative height keeps the box set before it (GL refuses it). */
static const clove_gfx_rect BOX_NEGATIVE = {0, 0, 100, -5};
static const clove_gfx_rect WHITE_RECT = {200, 60, 40, 40};
static const clove_gfx_rect CANVAS_BOX = {4, 4, 8, 8};

/* Probes: inside each box, beside it, and the white rectangle. */
static const int BOX_IN[2] = {15, 65};
static const int BOX_BESIDE[2] = {35, 65};
static const int EDGE_IN[2] = {475, 315};
static const int EDGE_BESIDE[2] = {465, 315};
static const int WHITE_IN[2] = {220, 80};
static const int CANVAS_IN[2] = {6, 6};
static const int CANVAS_OUT[2] = {20, 20};
static const int CANVAS_LOW[2] = {6, 58};

static void clear_scissor_screen(gfx_test *t) {
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, RED, 1.0f);
    gt_rect(t, (float)WHITE_RECT.x, (float)WHITE_RECT.y, (float)WHITE_RECT.w, (float)WHITE_RECT.h,
            WHITE);
    t->gfx->scissor(&BOX);
    t->gfx->scissor(&BOX_NEGATIVE);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, GREEN, 1.0f);
    t->gfx->scissor(&BOX_EDGE);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, GREEN, 1.0f);
    t->gfx->scissor(&BOX_OUTSIDE);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, GREEN, 1.0f);
    t->gfx->scissor(NULL);
    t->gfx->color_mask(false, true, true, true);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLUE, 1.0f);
    t->gfx->color_mask(true, true, true, true);
    gt_check_counter(t, stat("clear_loads") == 1, "screen: one load-action clear");
    gt_check_counter(t, stat("clear_quads") == 2 + 1,
                     "screen: three clear quads (the empty box: none)");
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    gt_check_counter(t, stat("last.breaks") == 0, "screen: no pass break");
}

static void clear_scissor_probe_screen(gfx_test *t) {
    static const unsigned char BOXED[GT_RGBA] = {0, 0, BYTE_MAX, BYTE_MAX};
    static const unsigned char MASKED[GT_RGBA] = {BYTE_MAX, 0, BYTE_MAX, BYTE_MAX};
    gt_expect(t, BOX_IN[0], BOX_IN[1], BOXED, GT_EXACT, "inside the box: green, then masked blue");
    gt_expect(t, BOX_BESIDE[0], BOX_BESIDE[1], MASKED, GT_EXACT, "beside the box: red kept");
    gt_expect(t, EDGE_IN[0], EDGE_IN[1], BOXED, GT_EXACT, "inside the clipped box");
    gt_expect(t, EDGE_BESIDE[0], EDGE_BESIDE[1], MASKED, GT_EXACT, "beside the clipped box");
    gt_expect(t, WHITE_IN[0], WHITE_IN[1], MASKED, GT_EXACT, "the white rect, masked");
}

static void clear_scissor_canvas(gfx_test *t, clove_gfx_target *canvas) {
    t->gfx->begin_frame();
    gt_bind(t, canvas, CANVAS, CANVAS);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH, RED, 1.0f);
    t->gfx->scissor(&CANVAS_BOX);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, GREEN, 1.0f);
    t->gfx->scissor(NULL);
    gt_check_counter(t, stat("clear_loads") == 1, "canvas: the unscissored clear is a load action");
    gt_check_counter(t, stat("clear_quads") == 1,
                     "canvas: a scissored clear before any draw is a quad");
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    gt_check_counter(t, stat("last.breaks") == 0, "canvas: no pass break");
}

/* Clears with a scissor and a colour mask, mid-pass, on the screen and on a
 * canvas: only inside the box, only the masked channels (docs 5.8); a box of
 * negative size leaves the one before it. */
static bool test_clear_scissor_mask(gfx_test *t) {
    clove_gfx_texture *color = NULL;
    if (!gt_shaders(t)) {
        return false;
    }
    clear_scissor_screen(t);
    if (!gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        return false;
    }
    clear_scissor_probe_screen(t);
    gt_png(t, "screen");
    clove_gfx_target *canvas = canvas_new(t, false, &color);
    if (!canvas) {
        return false;
    }
    clear_scissor_canvas(t, canvas);
    if (gt_read(t, canvas, CANVAS, CANVAS)) {
        expect_float(t, CANVAS_IN[0], CANVAS_IN[1], GREEN, "canvas: inside its top-left box");
        expect_float(t, CANVAS_OUT[0], CANVAS_OUT[1], RED, "canvas: outside the box");
        expect_float(t, CANVAS_LOW[0], CANVAS_LOW[1], RED, "canvas: the box is at the top");
        gt_png(t, "canvas");
    }
    canvas_free(t, canvas, color);
    return true;
}

/* ---- depth_clear_mid_pass ---------------------------------------------------------- */

static const clove_gfx_rect NEAR_RECT = {100, 100, 100, 100};
static const clove_gfx_rect FAR_RECT = {150, 100, 100, 100};
static const clove_gfx_rect LATE_RECT = {300, 100, 50, 50};
static const float NEAR_DEPTH = 0.3f;
static const float FAR_DEPTH = 0.6f;
static const int OVERLAP[2] = {175, 150};
static const int FAR_ONLY[2] = {225, 150};
static const int LATE_IN[2] = {325, 125};
static const int CANVAS_MID[2] = {32, 32};

/* A rectangle at window depth `depth` (0 near, 1 far): the projection's z
 * row is replaced so that clip z is 2 * depth - 1 for every vertex. */
static void rect_at_depth(gfx_test *t, const clove_gfx_rect *r, const float rgba[GT_RGBA],
                          float depth) {
    enum { Z_FROM_X = 2, Z_FROM_Y = 6, Z_FROM_Z = 10, Z_FROM_W = 14 };
    clove_gfx_builtins b;
    gt_builtins(t, &b);
    b.projection[Z_FROM_X] = 0;
    b.projection[Z_FROM_Y] = 0;
    b.projection[Z_FROM_Z] = 0;
    b.projection[Z_FROM_W] = 2.0f * depth - 1.0f;
    quad_draw(t, t->plain, r, rgba, &b);
}

static void depth_screen_frame(gfx_test *t) {
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->depth(true, true, CLOVE_GFX_COMPARE_LESS);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH, BLACK, 1.0f);
    rect_at_depth(t, &NEAR_RECT, RED, NEAR_DEPTH);
    rect_at_depth(t, &FAR_RECT, BLUE, FAR_DEPTH);
    t->gfx->clear(CLOVE_GFX_CLEAR_DEPTH, NULL, 1.0f);
    rect_at_depth(t, &FAR_RECT, BLUE, FAR_DEPTH);
    t->gfx->depth(true, false, CLOVE_GFX_COMPARE_LESS);
    t->gfx->clear(CLOVE_GFX_CLEAR_DEPTH, NULL, 0);
    t->gfx->depth(true, true, CLOVE_GFX_COMPARE_LESS);
    rect_at_depth(t, &LATE_RECT, YELLOW, FAR_DEPTH);
    gt_check_counter(t, stat("clear_quads") == 1,
                     "one depth-only quad; the clear with writes off: none");
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    gt_check_counter(t, stat("last.breaks") == 0, "no pass break for the mid-pass depth clear");
    gt_check_counter(t, stat("last.passes") == 1, "one pass");
}

/* A canvas without depth: depth state and depth clears are ignored. */
static void depth_canvas_frame(gfx_test *t, clove_gfx_target *canvas) {
    clove_gfx_rect all = {0, 0, CANVAS, CANVAS};
    t->gfx->begin_frame();
    gt_bind(t, canvas, CANVAS, CANVAS);
    t->gfx->depth(true, true, CLOVE_GFX_COMPARE_LESS);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH, BLACK, 0);
    rect_at_depth(t, &all, GREEN, FAR_DEPTH);
    t->gfx->clear(CLOVE_GFX_CLEAR_DEPTH, NULL, 0);
    gt_check_counter(t, stat("clear_quads") == 0,
                     "canvas: a depth clear without depth does nothing");
    t->gfx->depth(false, false, CLOVE_GFX_COMPARE_LESS);
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
}

/* Clear depths outside 0..1 are clamped as glClearDepth does (NaN: 1): as a
 * load action (else a debug-layer error) and as a quad (else the quad is
 * clipped and its colour lost too). */
static const clove_gfx_rect CLAMP_RECT = {10, 200, 60, 60};
static const clove_gfx_rect CLAMP_BOX = {100, 200, 40, 40};
static const clove_gfx_rect NAN_RECT = {200, 200, 60, 60};
static const float BEYOND_FAR = 1.5f;
static const float FAR_PAST = 2.0f;
static const float VERY_FAR = 0.99f;
static const int CLAMP_IN[2] = {40, 230};
static const int CLAMP_BOX_IN[2] = {120, 220};
static const int NAN_IN[2] = {230, 230};

static void depth_clamp_frame(gfx_test *t) {
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->depth(true, true, CLOVE_GFX_COMPARE_LESS);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH, BLACK, BEYOND_FAR);
    rect_at_depth(t, &CLAMP_RECT, BLUE, VERY_FAR);
    rect_at_depth(t, &CLAMP_BOX, BLUE, NEAR_DEPTH);
    rect_at_depth(t, &NAN_RECT, BLUE, NEAR_DEPTH);
    t->gfx->scissor(&CLAMP_BOX);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH, GREEN, FAR_PAST);
    t->gfx->scissor(NULL);
    rect_at_depth(t, &CLAMP_BOX, RED, VERY_FAR);
    t->gfx->clear(CLOVE_GFX_CLEAR_DEPTH, NULL, NAN);
    rect_at_depth(t, &NAN_RECT, YELLOW, VERY_FAR);
    t->gfx->depth(false, false, CLOVE_GFX_COMPARE_LESS);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        expect_float(t, CLAMP_IN[0], CLAMP_IN[1], BLUE, "a load clear of depth 1.5 is 1");
        expect_float(t, CLAMP_BOX_IN[0], CLAMP_BOX_IN[1], RED, "a quad clear of depth 2 is 1");
        expect_float(t, NAN_IN[0], NAN_IN[1], YELLOW, "a clear of depth NaN is 1");
        gt_png(t, "clamp");
    }
}

/* A depth-only clear mid-pass with depth test on, as the 3D layer does
 * (render.c view_begin and LAYER_TOOL). */
static bool test_depth_clear_mid_pass(gfx_test *t) {
    clove_gfx_texture *color = NULL;
    if (!gt_shaders(t)) {
        return false;
    }
    depth_screen_frame(t);
    if (!gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        return false;
    }
    expect_float(t, NEAR_RECT.x + 1, NEAR_RECT.y + 1, RED, "the near rect");
    expect_float(t, FAR_ONLY[0], FAR_ONLY[1], BLUE, "the far rect where nothing is in front");
    expect_float(t, OVERLAP[0], OVERLAP[1], BLUE, "after the depth clear the far rect shows");
    expect_float(t, LATE_IN[0], LATE_IN[1], YELLOW, "a depth clear with writes off did nothing");
    gt_png(t, "screen");
    depth_clamp_frame(t);
    clove_gfx_target *canvas = canvas_new(t, false, &color);
    if (!canvas) {
        return false;
    }
    depth_canvas_frame(t, canvas);
    if (gt_read(t, canvas, CANVAS, CANVAS)) {
        expect_float(t, CANVAS_MID[0], CANVAS_MID[1], GREEN, "canvas without depth: drawn");
    }
    canvas_free(t, canvas, color);
    return true;
}

/* ---- points_lines ---------------------------------------------------------------- */

enum { POINTS = 3, SEGMENTS = 2, STRIP = 3 };
static const float POINT_XY[POINTS][2] = {{10.5f, 10.5f}, {20.5f, 10.5f}, {30.5f, 12.5f}};
static const float LINE_XY[SEGMENTS][2] = {{10.0f, 20.5f}, {50.0f, 20.5f}};
static const float STRIP_XY[STRIP][2] = {{10.0f, 40.5f}, {50.5f, 40.5f}, {50.5f, 70.0f}};

/* Four points in a STATIC buffer: drawn whole, then past its end. */
enum { BUFFER_POINTS = 4, PAST_FIRST = 2 };
static const float BUFFER_XY[BUFFER_POINTS][2] = {
    {400.5f, 300.5f}, {402.5f, 300.5f}, {404.5f, 300.5f}, {406.5f, 300.5f}};

/* Pixels that must be lit, and pixels next to them that must not. */
static const int LIT[][2] = {{10, 10}, {20, 10}, {30, 12}, {30, 20},   {11, 20},
                             {48, 20}, {30, 40}, {50, 55}, {400, 300}, {406, 300}};
static const int DARK[][2] = {{11, 10}, {9, 10},  {10, 11}, {10, 9},  {30, 11}, {30, 19},
                              {30, 21}, {30, 39}, {30, 41}, {49, 55}, {51, 55}};

static void draw_xy(gfx_test *t, clove_gfx_primitive primitive, const float (*xy)[2], int count) {
    enum { MOST = 4 };
    clove_gfx_vertex_2d v[MOST];
    memset(v, 0, sizeof v);
    for (int i = 0; i < count && i < MOST; i++) {
        v[i].pos[0] = xy[i][0];
        v[i].pos[1] = xy[i][1];
        memcpy(v[i].color, WHITE, sizeof v[i].color);
    }
    gt_vertices(t, primitive, v, count);
}

/* A non-indexed draw must lie inside its vertex buffer: one past the end
 * (first + count, or the offset) is skipped and logged once. */
static void draw_buffer_range(gfx_test *t) {
    clove_gfx_vertex_2d v[BUFFER_POINTS];
    clove_gfx_builtins b;
    memset(v, 0, sizeof v);
    for (int i = 0; i < BUFFER_POINTS; i++) {
        memcpy(v[i].pos, BUFFER_XY[i], sizeof v[i].pos);
        memcpy(v[i].color, WHITE, sizeof v[i].color);
    }
    clove_gfx_buffer *buffer =
        t->gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_USAGE_STATIC, sizeof v, v);
    gt_builtins(t, &b);
    clove_gfx_draw draw = {CLOVE_GFX_POINTS,
                           CLOVE_GFX_LAYOUT_2D,
                           buffer,
                           0,
                           NULL,
                           0,
                           CLOVE_GFX_INDEX_NONE,
                           0,
                           BUFFER_POINTS,
                           NULL,
                           &b,
                           1.0f};
    int64_t before = stat("draws");
    t->gfx->shader_use(t->plain);
    t->gfx->draw(&draw);
    draw.first = PAST_FIRST;
    t->gfx->draw(&draw);
    draw.first = 0;
    draw.vertex_offset = sizeof v;
    t->gfx->draw(&draw);
    gt_check_counter(t, stat("draws") - before == 1,
                     "draws past the end of their buffer are skipped");
    t->gfx->buffer_free(buffer);
}

/* Points and lines: one pixel each, with every vertex function writing the
 * point size (docs 5.5). */
static bool test_points_lines(gfx_test *t) {
    static const unsigned char LIT_BYTES[GT_RGBA] = {BYTE_MAX, BYTE_MAX, BYTE_MAX, BYTE_MAX};
    static const unsigned char DARK_BYTES[GT_RGBA] = {0, 0, 0, BYTE_MAX};
    if (!gt_shaders(t)) {
        return false;
    }
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, (const float[GT_RGBA]){0, 0, 0, 1.0f}, 1.0f);
    draw_xy(t, CLOVE_GFX_POINTS, POINT_XY, POINTS);
    draw_xy(t, CLOVE_GFX_LINES, LINE_XY, SEGMENTS);
    draw_xy(t, CLOVE_GFX_LINE_STRIP, STRIP_XY, STRIP);
    draw_buffer_range(t);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (!gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        return false;
    }
    for (int i = 0; i < (int)(sizeof LIT / sizeof LIT[0]); i++) {
        gt_expect(t, LIT[i][0], LIT[i][1], LIT_BYTES, GT_EXACT, "lit");
    }
    for (int i = 0; i < (int)(sizeof DARK / sizeof DARK[0]); i++) {
        gt_expect(t, DARK[i][0], DARK[i][1], DARK_BYTES, GT_EXACT, "dark");
    }
    gt_png(t, NULL);
    return true;
}

/* ---- vertex_color_hdr ------------------------------------------------------------ */

/* Idolbreakers' hit flash: n in the red channel as r + 2n, decoded so. */
static const char HDR_EFFECT[] =
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "    float n = floor(color.r * 0.5 + 0.25);\n"
    "    return vec4(n / 255.0, 0.0, 0.0, 1.0);\n"
    "}\n";

enum { HDR_CASES = 3 };
static const int HDR_N[HDR_CASES] = {85, 200, 255};
static const float HDR_BASE[HDR_CASES] = {0.8f, 0.5f, 0.2f};

/* Vertex colours are floats and above 1.0 reach the shader (docs 5.4,
 * golden shader_hdr): red up to 0.2 + 2 * 255 = 510.2. */
static bool test_vertex_color_hdr(gfx_test *t) {
    clove_gfx_reflection reflection;
    clove_gfx_builtins b;
    clove_gfx_shader *shader = love_shader(t, HDR_EFFECT, &reflection);
    if (!shader) {
        return false;
    }
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
    gt_builtins(t, &b);
    for (int i = 0; i < HDR_CASES; i++) {
        float rgba[GT_RGBA] = {HDR_BASE[i] + 2.0f * (float)HDR_N[i], 0, 0, 1.0f};
        clove_gfx_rect r = cell(i);
        quad_draw(t, shader, &r, rgba, &b);
    }
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    bool read = gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height);
    for (int i = 0; read && i < HDR_CASES; i++) {
        unsigned char want[GT_RGBA] = {(unsigned char)HDR_N[i], 0, 0, BYTE_MAX};
        expect_cell(t, i, want, GT_EXACT, "the decoded flash value");
    }
    gt_png(t, NULL);
    t->gfx->shader_free(shader);
    return read;
}

/* ---- shader_uniforms ------------------------------------------------------------- */

/* `which` picks what a draw shows, one uniform group per cell. */
static const char UNIFORM_EFFECT[] =
    "extern int which;\n"
    "extern float amount;\n"
    "extern vec2 off;\n"
    "extern int k;\n"
    "extern ivec2 kv;\n"
    "extern mat2 m2;\n"
    "extern mat3 m3;\n"
    "extern float arr[3];\n"
    "extern bool flag;\n"
    "extern Image other;\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "    if (which == 0) return vec4(amount, off.x, off.y, 1.0);\n"
    "    if (which == 1) return vec4(m2[0][0], m2[0][1], m2[1][0], m2[1][1]);\n"
    "    if (which == 2) return vec4(m3[0][2], m3[1][1], m3[2][0], m3[2][2]);\n"
    "    if (which == 3) return vec4(arr[0], arr[1], arr[2], flag ? 1.0 : 0.0);\n"
    "    if (which == 4) return vec4(k == 16777217 ? 1.0 : 0.0, kv.x == -5 ? 1.0 : 0.0,\n"
    "                                kv.y == 300 ? 1.0 : 0.0, 1.0);\n"
    /* Never drawn: it keeps `color` and `tex` in use, so GL lists them too. */
    "    if (which == 7) return Texel(tex, uv) * color;\n"
    "    return Texel(other, vec2(0.5, 0.5));\n"
    "}\n";

enum { SHOW_AMOUNT, SHOW_MAT2, SHOW_MAT3, SHOW_ARRAY, SHOW_INTS, SHOW_TEXTURE, SHOW_AGAIN };

static const float AMOUNT_FIRST = 0.2f;
static const float AMOUNT_SECOND = 0.8f;
static const float OFF[2] = {0.3f, 0.7f};
static const float M2[4] = {0.1f, 0.2f, 0.3f, 0.4f};
static const float M3[9] = {0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f};
static const float ARR[3] = {0.2f, 0.4f, 0.6f};
static const int32_t K[1] = {16777217};
static const int32_t KV[2] = {-5, 300};
static const int32_t FLAG[1] = {1};
static const unsigned char OTHER_TEXEL[GT_RGBA] = {40, 120, 200, 255};

/* What each cell must show. */
static const float SHOWN_M2[GT_RGBA] = {0.1f, 0.2f, 0.3f, 0.4f};
static const float SHOWN_M3[GT_RGBA] = {0.3f, 0.5f, 0.7f, 0.9f};
static const float SHOWN_ARR[GT_RGBA] = {0.2f, 0.4f, 0.6f, 1.0f};

/* Frames drawn after the first without setting any uniform: past the ring
 * slots, so the block's upload must be redone from the CPU copy. */
enum { LATER_FRAMES = 3 };

static int uniform_index(gfx_test *t, const clove_gfx_reflection *r, const char *name) {
    for (int i = 0; i < r->count; i++) {
        if (strcmp(r->uniforms[i].name, name) == 0) {
            return i;
        }
    }
    gt_check(t, false, name);
    return -1;
}

static void send(gfx_test *t, clove_gfx_shader *s, const clove_gfx_reflection *r, const char *name,
                 int count, const void *data) {
    int index = uniform_index(t, r, name);
    if (index >= 0) {
        t->gfx->shader_uniform(s, index, 0, count, data);
    }
}

static void check_entry(gfx_test *t, const clove_gfx_reflection *r, const char *name,
                        clove_gfx_uniform_type type, int elements, bool builtin) {
    char what[GT_RGBA * CELL_STEP];
    int i = uniform_index(t, r, name);
    if (i < 0) {
        return;
    }
    const clove_gfx_uniform *u = &r->uniforms[i];
    bool is_builtin = (u->flags & CLOVE_GFX_UNIFORM_BUILTIN) != 0;
    /* A backend without a user block (GL: user_block_size 0) reports -1 for
     * every offset, as for samplers and built-ins (backend.h). */
    bool no_offset = type == CLOVE_GFX_UNIFORM_SAMPLER_2D || builtin || r->user_block_size == 0;
    bool offset_ok = no_offset ? u->offset == -1 : u->offset >= 0 && u->offset < r->user_block_size;
    snprintf(what, sizeof what, "reflection of %s: type %d (want %d), elements %d, offset %d", name,
             (int)u->type, (int)type, u->elements, u->offset);
    gt_check(t, u->type == type && u->elements == elements && is_builtin == builtin && offset_ok,
             what);
}

static void check_reflection(gfx_test *t, const clove_gfx_reflection *r) {
    for (int i = 1; i < r->count; i++) {
        gt_check(t, strcmp(r->uniforms[i - 1].name, r->uniforms[i].name) < 0,
                 "reflection is sorted by strcmp");
    }
    check_entry(t, r, "amount", CLOVE_GFX_UNIFORM_FLOAT, 1, false);
    check_entry(t, r, "off", CLOVE_GFX_UNIFORM_VEC2, 1, false);
    check_entry(t, r, "k", CLOVE_GFX_UNIFORM_INT, 1, false);
    check_entry(t, r, "kv", CLOVE_GFX_UNIFORM_IVEC2, 1, false);
    check_entry(t, r, "m2", CLOVE_GFX_UNIFORM_MAT2, 1, false);
    check_entry(t, r, "m3", CLOVE_GFX_UNIFORM_MAT3, 1, false);
    check_entry(t, r, "arr", CLOVE_GFX_UNIFORM_FLOAT, (int)(sizeof ARR / sizeof ARR[0]), false);
    check_entry(t, r, "flag", CLOVE_GFX_UNIFORM_BOOL, 1, false);
    check_entry(t, r, "projection", CLOVE_GFX_UNIFORM_MAT4, 1, true);
    check_entry(t, r, "color", CLOVE_GFX_UNIFORM_VEC4, 1, true);
    check_entry(t, r, "tex", CLOVE_GFX_UNIFORM_SAMPLER_2D, 1, true);
    check_entry(t, r, "other", CLOVE_GFX_UNIFORM_SAMPLER_2D, 1, false);
    int other = uniform_index(t, r, "other");
    int tex = uniform_index(t, r, "tex");
    gt_check(t,
             other >= 0 && tex >= 0 && r->uniforms[tex].slot == 0 && r->uniforms[other].slot == 1,
             "slots: tex 0, other 1");
}

static void send_all(gfx_test *t, clove_gfx_shader *s, const clove_gfx_reflection *r) {
    send(t, s, r, "off", 1, OFF);
    send(t, s, r, "m2", 1, M2);
    send(t, s, r, "m3", 1, M3);
    send(t, s, r, "arr", (int)(sizeof ARR / sizeof ARR[0]), ARR);
    send(t, s, r, "k", 1, K);
    send(t, s, r, "kv", 1, KV);
    send(t, s, r, "flag", 1, FLAG);
}

/* Cells SHOW_MAT2 .. SHOW_TEXTURE, then SHOW_AMOUNT and SHOW_AGAIN with two
 * values of `amount` in the same frame. */
static void uniforms_first_frame(gfx_test *t, clove_gfx_shader *s, const clove_gfx_reflection *r) {
    clove_gfx_builtins b;
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    gt_builtins(t, &b);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
    t->gfx->blend(CLOVE_GFX_BLEND_REPLACE); /* the probes read what the shader wrote */
    for (int32_t which = SHOW_MAT2; which <= SHOW_TEXTURE; which++) {
        clove_gfx_rect c = cell(which);
        send(t, s, r, "which", 1, &which);
        quad_draw(t, s, &c, WHITE, &b);
    }
    const int32_t show[2] = {SHOW_AMOUNT, SHOW_AGAIN};
    const float amounts[2] = {AMOUNT_FIRST, AMOUNT_SECOND};
    const int32_t zero = SHOW_AMOUNT;
    for (int i = 0; i < 2; i++) {
        clove_gfx_rect c = cell(show[i]);
        send(t, s, r, "which", 1, &zero);
        send(t, s, r, "amount", 1, &amounts[i]);
        quad_draw(t, s, &c, WHITE, &b);
    }
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
}

static void uniforms_probe_first(gfx_test *t) {
    static const unsigned char INTS[GT_RGBA] = {BYTE_MAX, BYTE_MAX, BYTE_MAX, BYTE_MAX};
    const float first[GT_RGBA] = {AMOUNT_FIRST, OFF[0], OFF[1], 1.0f};
    const float second[GT_RGBA] = {AMOUNT_SECOND, OFF[0], OFF[1], 1.0f};
    unsigned char want[GT_RGBA];
    gt_bytes(first, want);
    expect_cell(t, SHOW_AMOUNT, want, GT_EXACT, "float and vec2, first value of the frame");
    gt_bytes(second, want);
    expect_cell(t, SHOW_AGAIN, want, GT_EXACT, "float, second value of the same frame");
    gt_bytes(SHOWN_M2, want);
    expect_cell(t, SHOW_MAT2, want, GT_EXACT, "mat2 (16-byte columns)");
    gt_bytes(SHOWN_M3, want);
    expect_cell(t, SHOW_MAT3, want, GT_EXACT, "mat3");
    gt_bytes(SHOWN_ARR, want);
    expect_cell(t, SHOW_ARRAY, want, GT_EXACT, "float[3] and bool");
    expect_cell(t, SHOW_INTS, INTS, GT_EXACT, "int 16777217 and ivec2 (-5, 300) exact");
    expect_cell(t, SHOW_TEXTURE, OTHER_TEXEL, GT_EXACT, "shader_texture slot 1");
}

/* Frames without any shader_uniform call: the value set last persists. */
static void uniforms_later_frames(gfx_test *t, clove_gfx_shader *s) {
    clove_gfx_builtins b;
    clove_gfx_rect c = cell(SHOW_AMOUNT);
    gt_builtins(t, &b);
    for (int i = 0; i < LATER_FRAMES; i++) {
        t->gfx->begin_frame();
        t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
        quad_draw(t, s, &c, WHITE, &b);
        t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    }
}

/* GL's count rules and an unset extra slot: a count of 2 on the non-array
 * `amount` writes nothing; four values into float[3] set the first three;
 * slot 1 set to NULL samples the 1x1 white texture (docs 5.14). */
static const float AMOUNT_TWICE[2] = {0.1f, 0.1f};
static const float ARR_LONG[4] = {0.1f, 0.3f, 0.5f, 0.7f};
static const float SHOWN_ARR_LONG[GT_RGBA] = {0.1f, 0.3f, 0.5f, 1.0f};
static const int32_t EDGE_SHOW[] = {SHOW_AMOUNT, SHOW_ARRAY, SHOW_TEXTURE};

static void uniforms_edge_frame(gfx_test *t, clove_gfx_shader *s, const clove_gfx_reflection *r) {
    clove_gfx_builtins b;
    send(t, s, r, "amount", 2, AMOUNT_TWICE);
    send(t, s, r, "arr", (int)(sizeof ARR_LONG / sizeof ARR_LONG[0]), ARR_LONG);
    t->gfx->shader_texture(s, 1, NULL);
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    gt_builtins(t, &b);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
    for (int i = 0; i < (int)(sizeof EDGE_SHOW / sizeof EDGE_SHOW[0]); i++) {
        clove_gfx_rect c = cell(EDGE_SHOW[i]);
        send(t, s, r, "which", 1, &EDGE_SHOW[i]);
        quad_draw(t, s, &c, WHITE, &b);
    }
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
}

static void uniforms_probe_edge(gfx_test *t) {
    static const unsigned char WHITE_TEXEL[GT_RGBA] = {BYTE_MAX, BYTE_MAX, BYTE_MAX, BYTE_MAX};
    const float amount[GT_RGBA] = {AMOUNT_SECOND, OFF[0], OFF[1], 1.0f};
    unsigned char want[GT_RGBA];
    gt_bytes(amount, want);
    expect_cell(t, SHOW_AMOUNT, want, GT_EXACT, "count 2 on a non-array: nothing written");
    gt_bytes(SHOWN_ARR_LONG, want);
    expect_cell(t, SHOW_ARRAY, want, GT_EXACT, "four values into float[3]: the first three");
    expect_cell(t, SHOW_TEXTURE, WHITE_TEXEL, GT_EXACT, "an unset extra slot samples white");
}

/* User uniforms: send, persist across draws and frames, re-upload only when
 * dirty or stale; extra sampler slots by name (docs 5.10). */
static bool test_shader_uniforms(gfx_test *t) {
    clove_gfx_reflection r;
    clove_gfx_texture_desc desc = {1, 1, CLOVE_GFX_FORMAT_RGBA8, false, false, OTHER_TEXEL};
    clove_gfx_shader *s = love_shader(t, UNIFORM_EFFECT, &r);
    clove_gfx_texture *other = t->gfx->texture_new(&desc);
    if (!s || !gt_check(t, other != NULL, "a 1x1 texture")) {
        return false;
    }
    check_reflection(t, &r);
    send_all(t, s, &r);
    t->gfx->shader_texture(s, 1, other);
    uniforms_first_frame(t, s, &r);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        uniforms_probe_first(t);
        gt_png(t, "first");
    }
    uniforms_later_frames(t, s);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        const float last[GT_RGBA] = {AMOUNT_SECOND, OFF[0], OFF[1], 1.0f};
        unsigned char want[GT_RGBA];
        gt_bytes(last, want);
        expect_cell(t, SHOW_AMOUNT, want, GT_EXACT, "the last value, three frames later");
    }
    uniforms_edge_frame(t, s, &r);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        uniforms_probe_edge(t);
        gt_png(t, "edge");
    }
    t->gfx->shader_free(s);
    t->gfx->texture_free(other);
    return true;
}

/* ---- pipeline_cache -------------------------------------------------------------- */

/* Pipelines prebuilt per shader: 8 blend states x screen and canvas. */
enum { PREBUILT = 16 };

/* Every blend state, the initial one first, on the bound target. */
static void every_blend(gfx_test *t) {
    for (int i = 0; i < (int)(sizeof BLENDS / sizeof BLENDS[0]); i++) {
        clove_gfx_rect r = cell(i % 2);
        if (BLENDS[i].mode != BLEND_NONE) {
            t->gfx->blend((clove_gfx_blend)BLENDS[i].mode);
        }
        gt_rect(t, (float)r.x, (float)r.y, (float)r.w, (float)r.h, WHITE);
    }
}

/* Pipelines built from `before` to the end of the last frame. */
static int64_t built_since(int64_t before) { return stat("last.pipelines_built") - before; }

static void cache_prebuilt_frame(gfx_test *t, clove_gfx_target *canvas) {
    int64_t before = stat("pipelines_built");
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
    every_blend(t);
    gt_bind(t, canvas, CANVAS, CANVAS);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
    every_blend(t);
    t->gfx->scissor(&CANVAS_BOX);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, GREEN, 1.0f);
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    gt_check_counter(t, built_since(before) == 0, "a frame of prebuilt states builds no pipeline");
}

/* A colour mask and a canvas with depth: one new state each, built once. */
static void cache_new_states(gfx_test *t, clove_gfx_target *deep) {
    for (int frame = 0; frame < 2; frame++) {
        int64_t before = stat("pipelines_built");
        t->gfx->begin_frame();
        gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
        t->gfx->blend(CLOVE_GFX_BLEND_ALPHA);
        t->gfx->color_mask(true, false, true, true);
        gt_rect(t, CELL_MARGIN, CELL_MARGIN, CELL, CELL, WHITE);
        gt_rect(t, CELL_MARGIN, CELL_MARGIN, CELL, CELL, WHITE);
        t->gfx->color_mask(true, true, true, true);
        gt_bind(t, deep, CANVAS, CANVAS);
        gt_rect(t, 0, 0, CELL, CELL, WHITE);
        gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
        t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
        gt_check_counter(t, built_since(before) == (frame == 0 ? 2 : 0),
                         frame == 0 ? "a mask and a depth canvas: two new states"
                                    : "the same states again: none");
    }
}

/* The pipeline cache: prebuilt states, no build on the first draw. */
static bool test_pipeline_cache(gfx_test *t) {
    clove_gfx_texture *color = NULL;
    clove_gfx_texture *deep_color = NULL;
    int64_t before = stat("pipelines_built");
    if (!gt_shaders(t)) {
        return false;
    }
    gt_check_counter(t, stat("pipelines_built") - before == 2 * PREBUILT,
                     "shader_new prebuilds 16 each");
    clove_gfx_target *canvas = canvas_new(t, false, &color);
    clove_gfx_target *deep = canvas_new(t, true, &deep_color);
    if (!canvas || !deep) {
        return false;
    }
    cache_prebuilt_frame(t, canvas);
    cache_new_states(t, deep);
    canvas_free(t, canvas, color);
    canvas_free(t, deep, deep_color);
    return true;
}

/* ---- fragcoord ------------------------------------------------------------------- */

static const char FRAGCOORD_EFFECT[] =
    "extern float height;\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "    return vec4(gl_FragCoord.y / height, 0.0, 0.0, 1.0);\n"
    "}\n";

/* Draws the effect over all of the bound target (w x h) and reads it. */
static bool fragcoord_fill(gfx_test *t, clove_gfx_shader *s, const clove_gfx_reflection *r,
                           clove_gfx_target *target, int w, int h) {
    clove_gfx_rect all = {0, 0, w, h};
    clove_gfx_builtins b;
    float height = (float)h;
    t->gfx->begin_frame();
    gt_bind(t, target, w, h);
    gt_builtins(t, &b);
    send(t, s, r, "height", 1, &height);
    quad_draw(t, s, &all, WHITE, &b);
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    return gt_read(t, target, w, h);
}

/* Red at row y of an h-row target: what Metal gives (y from the top). */
static int fragcoord_red(gfx_test *t, int y) {
    return t->pixels[(size_t)y * (size_t)t->pixels_w * GT_RGBA + CH_R];
}

static void fragcoord_expect(gfx_test *t, int y, int h, bool from_top, const char *what) {
    const float half = 0.5f;
    float row = from_top ? (float)y : (float)(h - 1 - y);
    float red = (row + half) / (float)h;
    float rgba[GT_RGBA] = {red, 0, 0, 1.0f};
    unsigned char want[GT_RGBA];
    gt_bytes(rgba, want);
    gt_expect(t, 0, y, want, GT_EXACT, what);
}

/* gl_FragCoord is recorded, not emulated: on Metal its y counts from the top
 * of the screen and of a canvas; on GL from the bottom of the screen and the
 * top of a canvas (canvases are drawn flipped). */
static bool test_fragcoord(gfx_test *t) {
    clove_gfx_reflection r;
    clove_gfx_texture *color = NULL;
    clove_gfx_shader *s = love_shader(t, FRAGCOORD_EFFECT, &r);
    clove_gfx_target *canvas = s ? canvas_new(t, false, &color) : NULL;
    if (!canvas) {
        return false;
    }
    if (fragcoord_fill(t, s, &r, CLOVE_GFX_SCREEN, t->width, t->height)) {
        printf("  fragcoord: screen row 0 reads %d, row %d reads %d (GL screen: ~255 and ~0)\n",
               fragcoord_red(t, 0), t->height - 1, fragcoord_red(t, t->height - 1));
        /* Metal counts from the top of the screen, GL from its bottom (spec
         * 5.10: recorded, not emulated). */
        bool top = gt_has(GT_TRAIT_FRAGCOORD_TOP);
        fragcoord_expect(t, 0, t->height, top, "screen row 0");
        fragcoord_expect(t, t->height - 1, t->height, top, "screen bottom row");
        gt_png(t, "screen");
    }
    if (fragcoord_fill(t, s, &r, canvas, CANVAS, CANVAS)) {
        printf("  fragcoord: canvas row 0 reads %d, row %d reads %d (GL canvas: the same)\n",
               fragcoord_red(t, 0), CANVAS - 1, fragcoord_red(t, CANVAS - 1));
        fragcoord_expect(t, 0, CANVAS, true, "canvas row 0: y from the top, on both");
        fragcoord_expect(t, CANVAS - 1, CANVAS, true, "canvas bottom row");
    }
    canvas_free(t, canvas, color);
    t->gfx->shader_free(s);
    return true;
}

/* ---- shader_lifetime ------------------------------------------------------------ */

/* GLSL 3.30 makes both link errors. Metal must refuse them, not hand out a
 * shader whose every draw is then dropped (GT_TRAIT_STRICT_LINK); Mesa's GL
 * links them as master does, which is also right there. */
static const char UNWRITTEN_VARYING[] =
    "in vec3 extra;\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "    return vec4(extra, 1.0);\n"
    "}\n";
static const char MISMATCH_VERTEX[] =
    "#version 330 core\n"
    "layout(location = 0) in vec3 vPos;\n"
    "out vec2 a;\n"
    "void main() { a = vPos.xy; gl_Position = vec4(vPos, 1.0); }\n";
static const char MISMATCH_FRAGMENT[] = "#version 330 core\n"
                                        "in vec3 b;\n"
                                        "out vec4 FragColor;\n"
                                        "void main() { FragColor = vec4(b, 1.0); }\n";

static void expect_link_error(gfx_test *t, const clove_gfx_shader_desc *desc, const char *what) {
    clove_gfx_reflection r = {1, NULL, 1};
    clove_gfx_shader_result result = {CLOVE_GFX_SHADER_OK, NULL, NULL, NULL};
    clove_gfx_shader *s = t->gfx->shader_new(desc, &r, &result);
    printf("  %s: %s\n", what, gt_result_log(&result, "(no log)"));
    /* GL ES runs no GLSL_330 at all: it refuses every such pair as
     * UNSUPPORTED (backend.h), a mismatched one too. */
    bool unsupported =
        desc->kind == CLOVE_GFX_SHADER_GLSL_330 && result.status == CLOVE_GFX_SHADER_UNSUPPORTED;
    bool refused = s == NULL && (result.status == CLOVE_GFX_SHADER_LINK_ERROR || unsupported) &&
                   gt_result_log(&result, NULL);
    gt_check(t, refused || (s != NULL && !gt_has(GT_TRAIT_STRICT_LINK)), what);
    gt_check(t, s != NULL || (r.count == 0 && r.uniforms == NULL),
             "a refused shader has no reflection");
    if (s) {
        t->gfx->shader_free(s);
    }
    gt_result_free(&result);
}

/* Shaders GL would not link are refused at shader_new. A game's shader
 * outlives the backend's shutdown (section 1's ownership rule) and its free
 * after shutdown destroys it once; the harness then frees its own two the
 * same way. */
static bool test_shader_lifetime(gfx_test *t) {
    static const unsigned char LIT_BYTES[GT_RGBA] = {BYTE_MAX, BYTE_MAX, BYTE_MAX, BYTE_MAX};
    clove_gfx_shader_desc loose = {CLOVE_GFX_SHADER_LOVE_2D, NULL, UNWRITTEN_VARYING, NULL};
    clove_gfx_shader_desc mismatch = {CLOVE_GFX_SHADER_GLSL_330, MISMATCH_VERTEX, MISMATCH_FRAGMENT,
                                      NULL};
    clove_gfx_reflection r;
    if (!gt_shaders(t)) {
        return false;
    }
    expect_link_error(t, &loose, "an effect reading a varying no stage writes");
    expect_link_error(t, &mismatch, "a GLSL 3.30 pair whose varyings do not match");
    clove_gfx_shader *kept = love_shader(t, HDR_EFFECT, &r);
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    gt_rect(t, CELL_MARGIN, CELL_MARGIN, CELL, CELL, WHITE);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        expect_cell(t, 0, LIT_BYTES, GT_EXACT, "drawing goes on after refused shaders");
    }
    t->gfx->shutdown();
    gt_check_counter(t, stat("frames") == -1, "the backend is down");
    t->gfx->shader_free(kept);
    return kept != NULL;
}

/* ---- z_range_2d ------------------------------------------------------------------ */

/* The model matrix's z column and z scale (column-major), and the moves. */
enum { MODEL_Z_SCALE = 10, MODEL_Z_MOVE = 14, Z_CASES = 6 };
static const float Z_MOVE[Z_CASES] = {0, 60.0f, -60.0f, 0, 150.0f, -150.0f};
static const float Z_SCALE[Z_CASES] = {1.0f, 1.0f, 1.0f, 2.0f, 1.0f, 1.0f};
/* Every 2D vertex sits at eye z CLOVE_GFX_2D_Z (0.1) and the projection
 * keeps -100..100: the first four are inside, the last two past a plane. */
static const bool Z_DRAWN[Z_CASES] = {true, true, true, true, false, false};

/* 2D moved in z with translate(0, 0, z) and scale(1, 1, 2), through the
 * harness's ortho (near -100, far 100): drawn on every backend while the
 * eye z stays inside, clipped past it (docs 5.3). */
static bool test_z_range_2d(gfx_test *t) {
    static const unsigned char LIT[GT_RGBA] = {BYTE_MAX, BYTE_MAX, BYTE_MAX, BYTE_MAX};
    static const unsigned char DARK[GT_RGBA] = {0, 0, 0, BYTE_MAX};
    if (!gt_shaders(t)) {
        return false;
    }
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, (const float[GT_RGBA]){0, 0, 0, 1.0f}, 1.0f);
    for (int i = 0; i < Z_CASES; i++) {
        clove_gfx_builtins b;
        clove_gfx_rect r = cell(i);
        gt_builtins(t, &b);
        b.model[MODEL_Z_MOVE] = Z_MOVE[i];
        b.model[MODEL_Z_SCALE] = Z_SCALE[i];
        quad_draw(t, t->plain, &r, WHITE, &b);
    }
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (!gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        return false;
    }
    for (int i = 0; i < Z_CASES; i++) {
        char what[CELL_STEP * 2];
        snprintf(what, sizeof what, "translate z %g, scale z %g: %s", (double)Z_MOVE[i],
                 (double)Z_SCALE[i], Z_DRAWN[i] ? "drawn" : "clipped");
        expect_cell(t, i, Z_DRAWN[i] ? LIT : DARK, GT_EXACT, what);
    }
    gt_png(t, NULL);
    return true;
}

/* ---- sampler_types --------------------------------------------------------------- */

/* Types the enum cannot name (backend.h): reflected as OTHER with no slot,
 * so shader_texture() never reaches them; a plain sampler2D after them
 * still gets slot 1. highp: GLSL ES has no default precision for them. */
static const char SAMPLER_TYPES_EFFECT[] =
    "uniform highp samplerCube cube;\n"
    "uniform highp sampler2DShadow shadow;\n"
    "uniform highp sampler2DArray layers;\n"
    "uniform highp sampler3D volume;\n"
    "uniform sampler2D zeta;\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "    float s = texture(shadow, vec3(uv, 0.5));\n"
    "    return texture(cube, vec3(uv, 1.0)) * s * texture(layers, vec3(uv, 0.0)) *\n"
    "           texture(volume, vec3(uv, 0.5)) * texture(zeta, uv) * Texel(tex, uv) * color;\n"
    "}\n";

/* One sampler of a kind each: sampling it with nothing bound gives GL's
 * incomplete texture, black (0, 0, 0, 1). Only `tex` unused, so on GL the
 * sampler is alone on unit 0. The shadow one is drawn but not probed: GL
 * compares against the 2D texture unit 0 holds, which is undefined. */
enum { KINDS = 4, KIND_SHADOW = 3 };
static const char *const KIND_EFFECTS[KINDS] = {
    "uniform highp samplerCube s;\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 sc) {\n"
    "    return texture(s, vec3(uv, 1.0));\n"
    "}\n",
    "uniform highp sampler2DArray s;\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 sc) {\n"
    "    return texture(s, vec3(uv, 0.0));\n"
    "}\n",
    "uniform highp sampler3D s;\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 sc) {\n"
    "    return texture(s, vec3(uv, 0.5));\n"
    "}\n",
    "uniform highp sampler2DShadow s;\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 sc) {\n"
    "    return vec4(texture(s, vec3(uv, 0.5)), 0.0, 0.0, 1.0);\n"
    "}\n",
};

static void expect_other_sampler(gfx_test *t, const clove_gfx_reflection *r, const char *name) {
    char what[CELL_STEP * 2];
    int i = uniform_index(t, r, name);
    if (i >= 0) {
        snprintf(what, sizeof what, "%s: OTHER with slot -1 (type %d, slot %d)", name,
                 (int)r->uniforms[i].type, r->uniforms[i].slot);
        gt_check(t, r->uniforms[i].type == CLOVE_GFX_UNIFORM_OTHER && r->uniforms[i].slot == -1,
                 what);
    }
}

/* Draws each kind's shader in a cell, red underneath, REPLACE. */
static void sampler_kinds_frame(gfx_test *t, clove_gfx_shader *kinds[KINDS]) {
    clove_gfx_builtins b;
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, RED, 1.0f);
    t->gfx->blend(CLOVE_GFX_BLEND_REPLACE);
    gt_builtins(t, &b);
    for (int i = 0; i < KINDS; i++) {
        clove_gfx_rect c = cell(i);
        if (kinds[i]) {
            quad_draw(t, kinds[i], &c, WHITE, &b);
        }
    }
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
}

/* samplerCube, sampler2DShadow, sampler2DArray and sampler3D are OTHER
 * without a slot; drawn, they sample black (Metal: a stand-in of their own
 * type, so the debug layer sees no type error). */
static bool test_sampler_types(gfx_test *t) {
    static const unsigned char INCOMPLETE[GT_RGBA] = {0, 0, 0, BYTE_MAX};
    clove_gfx_reflection r;
    clove_gfx_reflection kr;
    clove_gfx_shader *kinds[KINDS];
    clove_gfx_shader *s = love_shader(t, SAMPLER_TYPES_EFFECT, &r);
    if (!s || !gt_shaders(t)) {
        return false;
    }
    expect_other_sampler(t, &r, "cube");
    expect_other_sampler(t, &r, "shadow");
    expect_other_sampler(t, &r, "layers");
    expect_other_sampler(t, &r, "volume");
    int zeta = uniform_index(t, &r, "zeta");
    gt_check(t,
             zeta >= 0 && r.uniforms[zeta].type == CLOVE_GFX_UNIFORM_SAMPLER_2D &&
                 r.uniforms[zeta].slot == 1,
             "zeta: a sampler2D after them, slot 1");
    t->gfx->shader_free(s);
    for (int i = 0; i < KINDS; i++) {
        kinds[i] = love_shader(t, KIND_EFFECTS[i], &kr);
    }
    sampler_kinds_frame(t, kinds);
    bool read = gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height);
    for (int i = 0; read && i < KINDS; i++) {
        if (i != KIND_SHADOW) {
            expect_cell(t, i, INCOMPLETE, GT_EXACT, "nothing bound: black, alpha 1");
        }
    }
    gt_png(t, NULL);
    for (int i = 0; i < KINDS; i++) {
        t->gfx->shader_free(kinds[i]);
    }
    return read;
}

/* ---- shader_logs ----------------------------------------------------------------- */

static const char LOG_VERTEX_ERROR[] =
    "vec4 position(mat4 transform_projection, vec4 vertex_position) {\n"
    "    return nope;\n"
    "}\n";
static const char LOG_FRAGMENT_ERROR[] =
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "    return oops;\n"
    "}\n";
static const char LOG_ONE_FLOAT[] =
    "extern float k;\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "    return color * k;\n"
    "}\n";
/* 4097 vec4: 65,552 bytes, past the 64 KB a user block may take. */
static const char LOG_BIG_BLOCK[] =
    "extern vec4 big[4097];\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "    return color * big[4096];\n"
    "}\n";

static bool log_empty(const char *log) { return !log || !log[0]; }

static bool log_has(const char *log, const char *needle) {
    return log && strstr(log, needle) != NULL;
}

static clove_gfx_shader *log_shader(gfx_test *t, const char *vertex, const char *fragment,
                                    clove_gfx_reflection *r, clove_gfx_shader_result *result) {
    clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_LOVE_2D, vertex, fragment, NULL};
    *result = (clove_gfx_shader_result){CLOVE_GFX_SHADER_OK, NULL, NULL, NULL};
    return t->gfx->shader_new(&desc, r, result);
}

/* A stage's compile error lands in that stage's log, not in the program log
 * (backend.h: the log of the step that failed says why). */
static void logs_of_errors(gfx_test *t) {
    clove_gfx_reflection r;
    clove_gfx_shader_result result;
    clove_gfx_shader *s = log_shader(t, LOG_VERTEX_ERROR, NULL, &r, &result);
    gt_check(t, !s && result.status == CLOVE_GFX_SHADER_VERTEX_ERROR, "a vertex error: refused");
    gt_check(t,
             log_has(result.vertex_log, "nope") && log_empty(result.fragment_log) &&
                 log_empty(result.program_log),
             "a vertex error: in vertex_log only");
    gt_result_free(&result);
    s = log_shader(t, NULL, LOG_FRAGMENT_ERROR, &r, &result);
    gt_check(t, !s && result.status == CLOVE_GFX_SHADER_FRAGMENT_ERROR,
             "a fragment error: refused");
    gt_check(t,
             log_has(result.fragment_log, "oops") && !log_has(result.vertex_log, "oops") &&
                 log_empty(result.program_log),
             "a fragment error: in fragment_log only");
    gt_result_free(&result);
}

/* Success, twice (a translating backend's second is a cache hit): the logs
 * are the same both times and the program log empty. A backend with a user
 * block rounds it to 16 bytes and refuses one over 64 KB as UNSUPPORTED,
 * the size in the program log. */
static void logs_of_success(gfx_test *t) {
    clove_gfx_reflection r;
    clove_gfx_shader_result first;
    clove_gfx_shader_result again;
    clove_gfx_shader *a = log_shader(t, NULL, LOG_ONE_FLOAT, &r, &first);
    clove_gfx_shader *b = log_shader(t, NULL, LOG_ONE_FLOAT, &r, &again);
    gt_check(t, a && b && first.status == CLOVE_GFX_SHADER_OK, "a good shader, made twice");
    gt_check(t,
             strcmp(first.vertex_log ? first.vertex_log : "",
                    again.vertex_log ? again.vertex_log : "") == 0 &&
                 strcmp(first.fragment_log ? first.fragment_log : "",
                        again.fragment_log ? again.fragment_log : "") == 0,
             "the same stage logs the second time");
    gt_check(t, log_empty(first.program_log) && log_empty(again.program_log),
             "success: the program log is empty");
    gt_check(t, r.user_block_size % (GT_RGBA * GT_RGBA) == 0,
             "the user block size is a multiple of 16");
    bool block = r.user_block_size > 0;
    gt_result_free(&first);
    gt_result_free(&again);
    t->gfx->shader_free(a);
    t->gfx->shader_free(b);
    clove_gfx_shader *big = log_shader(t, NULL, LOG_BIG_BLOCK, &r, &first);
    gt_check(t,
             !block || (!big && first.status == CLOVE_GFX_SHADER_UNSUPPORTED &&
                        log_has(first.program_log, "65552")),
             "a user block over 64 KB: UNSUPPORTED, its size in the program log");
    gt_check(t, big || !log_empty(gt_result_log(&first, NULL)), "a refusal says why");
    gt_result_free(&first);
    t->gfx->shader_free(big);
}

/* The three logs of shader_new (docs 5.10), each where it belongs. */
static bool test_shader_logs(gfx_test *t) {
    logs_of_errors(t);
    logs_of_success(t);
    return true;
}

/* ---- struct_uniforms ------------------------------------------------------------- */

static const char STRUCT_EFFECT[] =
    "struct L { vec3 c; float k; };\n"
    "extern L lights[2];\n"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "    return vec4(lights[0].c.x, lights[1].c.y, lights[0].k, lights[1].k);\n"
    "}\n";

enum { STRUCT_MEMBERS = 4 };
static const char *const STRUCT_NAMES[STRUCT_MEMBERS] = {"lights[0].c", "lights[0].k",
                                                         "lights[1].c", "lights[1].k"};
static const clove_gfx_uniform_type STRUCT_TYPES[STRUCT_MEMBERS] = {
    CLOVE_GFX_UNIFORM_VEC3, CLOVE_GFX_UNIFORM_FLOAT, CLOVE_GFX_UNIFORM_VEC3,
    CLOVE_GFX_UNIFORM_FLOAT};
static const float LIGHT0_C[3] = {0.2f, 0.9f, 0.9f};
static const float LIGHT1_C[3] = {0.9f, 0.4f, 0.9f};
static const float LIGHT0_K = 0.6f;
static const float LIGHT1_K = 0.8f;

/* A struct array's members keep GL's names in the reflection, each with
 * its own type (docs 5.14), and a send to one reaches that member. */
static bool test_struct_uniforms(gfx_test *t) {
    static const float SHOWN[GT_RGBA] = {0.2f, 0.4f, 0.6f, 0.8f};
    clove_gfx_reflection r;
    clove_gfx_builtins b;
    clove_gfx_rect c = cell(0);
    clove_gfx_shader *s = love_shader(t, STRUCT_EFFECT, &r);
    if (!s) {
        return false;
    }
    for (int i = 0; i < r.count; i++) {
        gt_check(t, strcmp(r.uniforms[i].name, "lights") != 0, "no entry for the struct itself");
    }
    for (int i = 0; i < STRUCT_MEMBERS; i++) {
        int at = uniform_index(t, &r, STRUCT_NAMES[i]);
        gt_check(t,
                 at < 0 || (r.uniforms[at].type == STRUCT_TYPES[i] && r.uniforms[at].elements == 1),
                 STRUCT_NAMES[i]);
    }
    send(t, s, &r, "lights[0].c", 1, LIGHT0_C);
    send(t, s, &r, "lights[1].c", 1, LIGHT1_C);
    send(t, s, &r, "lights[0].k", 1, &LIGHT0_K);
    send(t, s, &r, "lights[1].k", 1, &LIGHT1_K);
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
    t->gfx->blend(CLOVE_GFX_BLEND_REPLACE);
    gt_builtins(t, &b);
    quad_draw(t, s, &c, WHITE, &b);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    bool read = gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height);
    if (read) {
        unsigned char want[GT_RGBA];
        gt_bytes(SHOWN, want);
        expect_cell(t, 0, want, GT_EXACT, "each member got its own send");
    }
    t->gfx->shader_free(s);
    return read;
}

/* ---- clear_null_rgba ------------------------------------------------------------- */

static const clove_gfx_rect NULL_CLEAR_RECT = {100, 100, 50, 50};
static const int NULL_CLEAR_IN[2] = {125, 125};
static const int NULL_CLEAR_OUT[2] = {20, 200};

/* clear(COLOR, NULL) clears no colour, as a load action and as a quad; with
 * DEPTH too, the depth is still cleared (GL: no glClearColor, no
 * COLOR_BUFFER_BIT). */
static bool test_clear_null_rgba(gfx_test *t) {
    if (!gt_shaders(t)) {
        return false;
    }
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, RED, 1.0f);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, NULL, 1.0f); /* before any draw: a load action */
    t->gfx->depth(true, true, CLOVE_GFX_COMPARE_LESS);
    t->gfx->clear(CLOVE_GFX_CLEAR_DEPTH, NULL, 1.0f);
    rect_at_depth(t, &NULL_CLEAR_RECT, BLUE, NEAR_DEPTH);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH, NULL, 1.0f); /* mid-pass: a quad */
    rect_at_depth(t, &NULL_CLEAR_RECT, GREEN, FAR_DEPTH);
    t->gfx->depth(false, false, CLOVE_GFX_COMPARE_LESS);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (!gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        return false;
    }
    expect_float(t, NULL_CLEAR_OUT[0], NULL_CLEAR_OUT[1], RED, "the colour is kept");
    expect_float(t, NULL_CLEAR_IN[0], NULL_CLEAR_IN[1], GREEN,
                 "COLOR | DEPTH with NULL rgba: the depth is cleared");
    gt_png(t, NULL);
    return true;
}

/* ---- state_across_targets -------------------------------------------------------- */

/* The scissor box set on a canvas, kept with a negative box after
 * set_target(SCREEN): GL keeps it in GL space, so on the screen it counts
 * from the bottom. */
static const clove_gfx_rect KEPT_BOX = {10, 10, 20, 20};
static const clove_gfx_rect NEGATIVE_BOX = {0, 0, -1, -1};
/* The viewport a canvas's bind leaves for canvas.c's set_target(SCREEN),
 * which sends none: on the screen, the bottom-left of it. */
enum { KEPT_VIEWPORT = 64, INIT_RECT = 8, PROBE_IN = 20, PROBE_BESIDE = 45 };
static const clove_gfx_rect SMALL_VIEWPORT = {0, 0, 100, 100};

/* Before any viewport(): the viewport is the screen at init, also with a
 * canvas bound. An 8x8 rect in the canvas's 64x64 units then covers 60x40
 * pixels of it (480x320 / 8), from its top-left. */
static void viewport_at_init(gfx_test *t, clove_gfx_target *canvas) {
    clove_gfx_builtins b;
    clove_gfx_rect r = {0, 0, INIT_RECT, INIT_RECT};
    int w = t->width * INIT_RECT / CANVAS;
    int h = t->height * INIT_RECT / CANVAS;
    t->gfx->begin_frame();
    t->gfx->set_target(canvas);
    t->target = canvas;
    t->target_w = CANVAS;
    t->target_h = CANVAS;
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
    gt_builtins(t, &b);
    quad_draw(t, t->plain, &r, WHITE, &b);
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, canvas, CANVAS, CANVAS)) {
        expect_float(t, w - 2, h - 2, WHITE, "init's viewport on a canvas: the screen's size");
        expect_float(t, w + 2, h - 2, BLACK, "beside it");
        expect_float(t, w - 2, h + 2, BLACK, "below it");
    }
}

static void scissor_kept(gfx_test *t, clove_gfx_target *canvas) {
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
    gt_bind(t, canvas, CANVAS, CANVAS);
    t->gfx->scissor(&KEPT_BOX);
    t->gfx->set_target(CLOVE_GFX_SCREEN);
    t->gfx->scissor(&NEGATIVE_BOX);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, WHITE, 1.0f);
    t->gfx->scissor(NULL);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        int bottom = t->height - KEPT_BOX.y - KEPT_BOX.h; /* GL's box, top-left */
        expect_float(t, KEPT_BOX.x + 1, bottom + 1, WHITE, "the kept box, counted from the bottom");
        expect_float(t, KEPT_BOX.x + 1, KEPT_BOX.y + 1, BLACK, "nothing at its top-left reading");
        gt_png(t, "scissor");
    }
}

/* canvas.c's parity bind: a canvas bound with its viewport, then the screen
 * with none; then viewport(NULL), which changes nothing. */
static void viewport_kept(gfx_test *t, clove_gfx_target *canvas) {
    clove_gfx_rect all = {0, 0, t->width, t->height};
    t->gfx->begin_frame();
    gt_bind(t, canvas, KEPT_VIEWPORT, KEPT_VIEWPORT);
    t->gfx->set_target(CLOVE_GFX_SCREEN);
    t->target = CLOVE_GFX_SCREEN;
    t->target_w = t->width;
    t->target_h = t->height;
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
    gt_rect(t, 0, 0, (float)t->width, (float)t->height, WHITE);
    t->gfx->viewport(&SMALL_VIEWPORT);
    t->gfx->viewport(NULL);
    gt_rect(t, 0, 0, (float)t->width, (float)t->height, GREEN);
    t->gfx->viewport(&all);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        expect_float(t, PROBE_IN, PROBE_IN, GREEN, "viewport(NULL) keeps the one before");
        expect_float(t, PROBE_IN, t->height - PROBE_IN, WHITE,
                     "the kept 64x64 viewport: the screen's bottom-left");
        expect_float(t, PROBE_IN, PROBE_BESIDE + KEPT_VIEWPORT, BLACK, "above it, outside both");
        expect_float(t, SMALL_VIEWPORT.w + PROBE_IN, t->height - PROBE_IN, BLACK,
                     "right of it, outside both");
        gt_png(t, "viewport");
    }
}

/* Viewport and scissor kept across a target change mean what they mean on
 * GL, which keeps them in GL space (docs 5.14, backend.h). */
static bool test_state_across_targets(gfx_test *t) {
    clove_gfx_texture *color = NULL;
    if (!gt_shaders(t)) {
        return false;
    }
    clove_gfx_target *canvas = canvas_new(t, false, &color);
    if (!canvas) {
        return false;
    }
    viewport_at_init(t, canvas);
    scissor_kept(t, canvas);
    viewport_kept(t, canvas);
    canvas_free(t, canvas, color);
    return true;
}

/* ---- unknown_enums --------------------------------------------------------------- */

enum { UNKNOWN_ENUM = 99 };
static const float HALF_WHITE[GT_RGBA] = {1.0f, 1.0f, 1.0f, 0.5f};
static const clove_gfx_rect UNKNOWN_NEAR = {100, 100, 60, 60};
static const clove_gfx_rect UNKNOWN_FAR = {130, 100, 60, 60};
static const int UNKNOWN_OVERLAP[2] = {145, 130};

/* blend() with an unknown mode selects REPLACE (and ends the initial
 * quirk); depth() with an unknown compare changes nothing at all. */
static bool test_unknown_enums(gfx_test *t) {
    if (!gt_shaders(t)) {
        return false;
    }
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
    t->gfx->blend((clove_gfx_blend)UNKNOWN_ENUM);
    gt_rect(t, CELL_MARGIN, CELL_MARGIN, CELL, CELL, HALF_WHITE);
    t->gfx->depth(true, true, CLOVE_GFX_COMPARE_LESS);
    t->gfx->clear(CLOVE_GFX_CLEAR_DEPTH, NULL, 1.0f);
    rect_at_depth(t, &UNKNOWN_NEAR, RED, NEAR_DEPTH);
    t->gfx->depth(false, false, (clove_gfx_compare)UNKNOWN_ENUM);
    rect_at_depth(t, &UNKNOWN_FAR, BLUE, FAR_DEPTH);
    t->gfx->depth(false, false, CLOVE_GFX_COMPARE_LESS);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (!gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        return false;
    }
    expect_float(t, CELL_MARGIN + CELL_PROBE, CELL_MARGIN + CELL_PROBE, HALF_WHITE,
                 "blend(99): REPLACE, alpha written as it is");
    expect_float(t, UNKNOWN_OVERLAP[0], UNKNOWN_OVERLAP[1], RED,
                 "depth with a bad compare: the test stays on");
    gt_png(t, NULL);
    return true;
}

/* ---- gl_paths --------------------------------------------------------------------- */

/* The 3D world's path (docs 12): a GLSL_330 shader whose main sampler is
 * "atlas", with a user mat3, vec3[4] and bool; non-indexed LAYOUT_3D draws
 * with the depth test on; a depth-only clear mid-pass; read_pixels. GL ES
 * refuses GLSL_330 until W3 (docs 12): skipped there. Depths stay in 0..1,
 * where GL's and Metal's clip-space z keep the same order. */
static const char PATHS_VERTEX[] = "#version 330 core\n"
                                   "layout(location = 0) in vec3 vPos;\n"
                                   "layout(location = 1) in vec2 vUV;\n"
                                   "layout(location = 2) in vec4 vColor;\n"
                                   "uniform mat3 basis;\n"
                                   "out vec2 uv;\n"
                                   "out vec4 tint;\n"
                                   "void main() {\n"
                                   "    uv = vUV;\n"
                                   "    tint = vColor;\n"
                                   "    gl_Position = vec4(basis * vPos, 1.0);\n"
                                   "}\n";
static const char PATHS_FRAGMENT[] = "#version 330 core\n"
                                     "in vec2 uv;\n"
                                     "in vec4 tint;\n"
                                     "uniform sampler2D atlas;\n"
                                     "uniform vec3 sky[4];\n"
                                     "uniform bool lit;\n"
                                     "out vec4 color;\n"
                                     "void main() {\n"
                                     "    vec3 c = lit ? texture(atlas, uv).rgb * tint.rgb : sky[2];\n"
                                     "    color = vec4(c, 1.0);\n"
                                     "}\n";

/* Rectangles in clip space, each two triangles: A (far, lit: the atlas's
 * green), B (nearer, unlit: sky[2], blue), C (farthest, unlit, drawn twice:
 * hidden, then red after the depth clear). */
enum { PATHS_QUAD = 6, PATHS_RECTS = 3, PATHS_SKY = 4, PATHS_SKY_FLOATS = 12, PATHS_MAT3 = 9 };
enum { PATHS_A = 0, PATHS_B = 1, PATHS_C = 2 };
static const float PATHS_BOX[PATHS_RECTS][5] = {
    /* x0, x1, y0, y1, z */
    {-0.8f, 0.2f, -0.5f, 0.5f, 0.5f},
    {-0.2f, 0.8f, -0.5f, 0.5f, 0.3f},
    {-0.5f, 0.5f, -0.2f, 0.2f, 0.7f},
};
static const float PATHS_IDENTITY[PATHS_MAT3] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
static const float PATHS_SKY_BLUE[PATHS_SKY_FLOATS] = {0, 0, 0, 0, 0, 0, 0, 0, 1.0f, 0, 0, 0};
static const float PATHS_SKY_RED[PATHS_SKY_FLOATS] = {0, 0, 0, 0, 0, 0, 1.0f, 0, 0, 0, 0, 0};

static void paths_vertices(clove_gfx_vertex_3d *v) {
    static const int CORNER[PATHS_QUAD][2] = {{0, 2}, {1, 2}, {0, 3}, {0, 3}, {1, 2}, {1, 3}};
    memset(v, 0, sizeof(clove_gfx_vertex_3d) * PATHS_QUAD * PATHS_RECTS);
    for (int r = 0; r < PATHS_RECTS; r++) {
        for (int k = 0; k < PATHS_QUAD; k++) {
            clove_gfx_vertex_3d *p = &v[r * PATHS_QUAD + k];
            p->pos[0] = PATHS_BOX[r][CORNER[k][0]];
            p->pos[1] = PATHS_BOX[r][CORNER[k][1]];
            p->pos[2] = PATHS_BOX[r][4];
            p->uv[0] = (float)(CORNER[k][0] & 1);
            p->uv[1] = (float)(CORNER[k][1] & 1);
            memcpy(p->color, WHITE, sizeof(p->color));
        }
    }
}

/* The uniform `name`'s index in the reflection, -1 without it. */
static int paths_uniform(const clove_gfx_reflection *r, const char *name) {
    for (int i = 0; i < r->count; i++) {
        if (strcmp(r->uniforms[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static void paths_draw(gfx_test *t, clove_gfx_buffer *vertices, clove_gfx_texture *atlas,
                       int rect) {
    const clove_gfx_draw draw = {.primitive = CLOVE_GFX_TRIANGLES,
                                 .layout = CLOVE_GFX_LAYOUT_3D,
                                 .vertex_buffer = vertices,
                                 .index_type = CLOVE_GFX_INDEX_NONE,
                                 .first = (uint32_t)(rect * PATHS_QUAD),
                                 .count = PATHS_QUAD,
                                 .texture = atlas,
                                 .line_width = 1.0f};
    t->gfx->draw(&draw);
}

/* A clip-space point as the pixel a top-down read holds. */
static void paths_pixel(const gfx_test *t, float x, float y, int *px, int *py) {
    *px = (int)((x + 1.0f) * 0.5f * (float)t->width);
    *py = (int)((1.0f - y) * 0.5f * (float)t->height);
}

static void paths_frame(gfx_test *t, clove_gfx_shader *s, const clove_gfx_reflection *r,
                        clove_gfx_buffer *vertices, clove_gfx_texture *atlas) {
    int basis = paths_uniform(r, "basis");
    int sky = paths_uniform(r, "sky");
    int lit = paths_uniform(r, "lit");
    const int32_t on = 1;
    const int32_t off = 0;
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->shader_use(s);
    t->gfx->shader_uniform(s, basis, 0, 1, PATHS_IDENTITY);
    t->gfx->shader_uniform(s, sky, 0, PATHS_SKY, PATHS_SKY_BLUE);
    t->gfx->depth(true, true, CLOVE_GFX_COMPARE_LESS);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH, BLACK, 1.0f);
    t->gfx->shader_uniform(s, lit, 0, 1, &on);
    paths_draw(t, vertices, atlas, PATHS_A);
    t->gfx->shader_uniform(s, lit, 0, 1, &off);
    paths_draw(t, vertices, atlas, PATHS_B);
    t->gfx->shader_uniform(s, sky, 0, PATHS_SKY, PATHS_SKY_RED);
    paths_draw(t, vertices, atlas, PATHS_C); /* behind A and B: hidden */
    t->gfx->clear(CLOVE_GFX_CLEAR_DEPTH, NULL, 1.0f);
    paths_draw(t, vertices, atlas, PATHS_C); /* the depth cleared: drawn */
    t->gfx->depth(false, false, CLOVE_GFX_COMPARE_LESS);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
}

static void paths_expect(gfx_test *t, float x, float y, const float rgba[GT_RGBA],
                         const char *what) {
    unsigned char bytes[GT_RGBA];
    int px = 0;
    int py = 0;
    paths_pixel(t, x, y, &px, &py);
    gt_bytes(rgba, bytes);
    gt_expect(t, px, py, bytes, GT_EXACT, what);
}

static bool test_gl_paths(gfx_test *t) {
    enum { ATLAS = 2 };
    static const unsigned char GREEN_TEXELS[ATLAS * ATLAS * GT_RGBA] = {
        0, 255, 0, 255, 0, 255, 0, 255, 0, 255, 0, 255, 0, 255, 0, 255};
    const clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_GLSL_330, PATHS_VERTEX, PATHS_FRAGMENT,
                                        "atlas"};
    clove_gfx_reflection r;
    clove_gfx_shader_result result;
    memset(&result, 0, sizeof result);
    clove_gfx_shader *s = t->gfx->shader_new(&desc, &r, &result);
    if (!s && result.status == CLOVE_GFX_SHADER_UNSUPPORTED) {
        printf("  skipped: this backend runs no GLSL_330 shader (GL ES until W3)\n");
        gt_result_free(&result);
        return true;
    }
    gt_check(t, s != NULL, gt_result_log(&result, "the 3D shader compiles"));
    gt_result_free(&result);
    if (!s) {
        return false;
    }
    gt_check(t, paths_uniform(&r, "basis") >= 0 && paths_uniform(&r, "sky") >= 0 &&
                    paths_uniform(&r, "lit") >= 0,
             "the mat3, the vec3[4] and the bool are reflected");
    clove_gfx_vertex_3d v[PATHS_QUAD * PATHS_RECTS];
    paths_vertices(v);
    clove_gfx_buffer *vertices =
        t->gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_USAGE_STATIC, sizeof v, v);
    const clove_gfx_texture_desc atlas_desc = {ATLAS, ATLAS, CLOVE_GFX_FORMAT_RGBA8, false, false,
                                               GREEN_TEXELS};
    clove_gfx_texture *atlas = t->gfx->texture_new(&atlas_desc);
    if (gt_check(t, vertices && atlas, "the vertices and the atlas")) {
        paths_frame(t, s, &r, vertices, atlas);
        if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
            paths_expect(t, -0.7f, 0.0f, GREEN, "A, lit: the atlas through the main sampler");
            paths_expect(t, 0.7f, 0.0f, BLUE, "B, unlit: sky[2]");
            paths_expect(t, 0.0f, 0.4f, BLUE, "where A and B overlap, the nearer B");
            paths_expect(t, 0.0f, 0.0f, RED, "C after the mid-pass depth clear");
            paths_expect(t, 0.9f, 0.9f, BLACK, "nothing drawn: the clear");
            gt_png(t, NULL);
        }
    }
    t->gfx->texture_free(atlas);
    t->gfx->buffer_free(vertices);
    t->gfx->shader_free(s);
    return true;
}

const gt_case gt_cases_draw[] = {
    {"blend_modes", "C", 0, test_blend_modes, 0},
    {"clear_scissor_mask", "C", 0, test_clear_scissor_mask, 0},
    {"depth_clear_mid_pass", "C", 0, test_depth_clear_mid_pass, 0},
    {"points_lines", "C", 0, test_points_lines, 0},
    {"vertex_color_hdr", "C", 0, test_vertex_color_hdr, 0},
    {"shader_uniforms", "C", 0, test_shader_uniforms, 0},
    {"pipeline_cache", "C", 0, test_pipeline_cache, GT_TRAIT_PIPELINE_CACHE},
    {"fragcoord", "C", 0, test_fragcoord, 0},
    {"shader_lifetime", "C", 0, test_shader_lifetime, 0},
    {"z_range_2d", "C", 0, test_z_range_2d, 0},
    {"sampler_types", "C", 0, test_sampler_types, 0},
    {"shader_logs", "C", 0, test_shader_logs, 0},
    {"struct_uniforms", "C", 0, test_struct_uniforms, 0},
    {"clear_null_rgba", "C", 0, test_clear_null_rgba, 0},
    {"state_across_targets", "C", 0, test_state_across_targets, 0},
    {"unknown_enums", "C", 0, test_unknown_enums, 0},
    {"gl_paths", "C", 0, test_gl_paths, 0},
};
const int gt_cases_draw_count = (int)(sizeof gt_cases_draw / sizeof gt_cases_draw[0]);
