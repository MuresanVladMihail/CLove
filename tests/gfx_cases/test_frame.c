/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* Device and frame cases (area A: Metal's sections 3-4, GL's sections 3-5). */

/* setenv() and unsetenv() (POSIX), for the test-only layer switch. */
#define _POSIX_C_SOURCE 200112L

#include "harness.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_video.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Samples the MSAA cases ask for. */
enum { GT_MSAA = 4 };

/* A clear colour whose bytes are exact: 0.25, 0.5, 0.75 of 255 round to 64,
 * 128 and 191. */
static const float CLEAR_RGBA[GT_RGBA] = {0.25f, 0.5f, 0.75f, 1.0f};

static const float BLACK[GT_RGBA] = {0.0f, 0.0f, 0.0f, 1.0f};
static const float WHITE[GT_RGBA] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float RED[GT_RGBA] = {1.0f, 0.0f, 0.0f, 1.0f};
static const float GREEN[GT_RGBA] = {0.0f, 1.0f, 0.0f, 1.0f};
static const float BLUE[GT_RGBA] = {0.0f, 0.0f, 1.0f, 1.0f};

/* A pixel a probe takes a few pixels in from an edge. */
enum { GT_INSET = 4 };

/* Room for a check's message. */
enum { LINE_LEN = 160 };

/* ---- helpers ------------------------------------------------------------------ */

/* Probes t->pixels at (x, y) against a float colour, exactly. */
static bool expect(gfx_test *t, int x, int y, const float rgba[GT_RGBA], const char *what) {
    unsigned char want[GT_RGBA];
    gt_bytes(rgba, want);
    return gt_expect(t, x, y, want, GT_EXACT, what);
}

static int64_t stat(const char *name) { return gt_stat(name); }

static bool check_stat(gfx_test *t, const char *name, int64_t want) {
    char line[LINE_LEN];
    int64_t got = stat(name);
    snprintf(line, sizeof line, "stat %s is %lld (want %lld)", name, (long long)got,
             (long long)want);
    return gt_check_counter(t, got == want, line);
}

static void clear_color(gfx_test *t, const float rgba[GT_RGBA]) {
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH, rgba, 1.0f);
}

/* A canvas of w x h pixels and its texture; NULL (checked) on failure. */
static clove_gfx_target *canvas_new(gfx_test *t, int w, int h, clove_gfx_texture **texture) {
    clove_gfx_texture_desc desc = {w, h, CLOVE_GFX_FORMAT_RGBA8, false, true, NULL};
    *texture = t->gfx->texture_new(&desc);
    clove_gfx_target *target = *texture ? t->gfx->target_new(*texture, false) : NULL;
    gt_check(t, target != NULL, "the canvas is made");
    return target;
}

static void canvas_free(gfx_test *t, clove_gfx_target *target, clove_gfx_texture *texture) {
    t->gfx->target_free(target);
    t->gfx->texture_free(texture);
}

/* A copy of t->pixels, or NULL (checked). */
static unsigned char *pixels_copy(gfx_test *t) {
    size_t bytes = (size_t)t->pixels_w * (size_t)t->pixels_h * GT_RGBA;
    unsigned char *copy = t->pixels ? malloc(bytes) : NULL;
    if (gt_check(t, copy != NULL, "memory for a copy of the pixels")) {
        memcpy(copy, t->pixels, bytes);
    }
    return copy;
}

/* t->pixels equals `before` (of the same size). */
static bool pixels_same(gfx_test *t, const unsigned char *before, const char *what) {
    size_t bytes = (size_t)t->pixels_w * (size_t)t->pixels_h * GT_RGBA;
    return gt_check(t, before && t->pixels && memcmp(before, t->pixels, bytes) == 0, what);
}

/* ---- init_caps, clear_readback ------------------------------------------------- */

/* init with the hidden flag, then caps: the name, limits and flags of the
 * spec's 5.13 table for this backend in a hidden run (gt_backend's
 * caps_hidden and caps_hidden_absent), no frame needed. */
static bool test_init_caps(gfx_test *t) {
    const gt_backend *backend = gt_backend_in_use;
    clove_gfx_caps caps;
    char line[LINE_LEN];
    t->gfx->caps(&caps);
    snprintf(line, sizeof line, "caps.name is %s", backend->name);
    gt_check(t, caps.name && strcmp(caps.name, backend->name) == 0, line);
    gt_check(t, caps.max_texture_size >= GT_WIDTH, "caps.max_texture_size");
    gt_check(t,
             caps.max_texture_slots >= 1 && caps.max_texture_slots <= CLOVE_GFX_MAX_TEXTURE_SLOTS,
             "caps.max_texture_slots, 1 to 16");
    gt_check(t, caps.screen_samples >= 1, "caps.screen_samples is at least 1");
    gt_check(t, (caps.flags & backend->caps_hidden) == backend->caps_hidden,
             "caps: every flag this backend has in a hidden run");
    gt_check(t, (caps.flags & backend->caps_hidden_absent) == 0,
             "caps: no flag this backend lacks in a hidden run (no PRESENT_PACES: shared code "
             "paces it)");
    gt_check(t, !(caps.flags & CLOVE_GFX_CAP_ANISOTROPY) || caps.max_anisotropy > 1.0f,
             "caps.max_anisotropy above 1 with ANISOTROPY");
    gt_check(t, caps.api_version && caps.renderer && caps.vendor, "caps strings are set");
    return true;
}

/* The smallest frame: a load-action clear of the screen, read back after
 * end_frame(OFFSCREEN), probed at three corners. */
static bool test_clear_readback(gfx_test *t) {
    unsigned char want[GT_RGBA];
    gt_bytes(CLEAR_RGBA, want);
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH, CLEAR_RGBA, 1.0f);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (!gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        return false;
    }
    gt_expect(t, 0, 0, want, GT_EXACT, "top-left");
    gt_expect(t, t->width / 2, t->height / 2, want, GT_EXACT, "centre");
    gt_expect(t, t->width - 1, t->height - 1, want, GT_EXACT, "bottom-right");
    gt_png(t, NULL);
    return true;
}

/* ---- canvas_orientation ---------------------------------------------------------- */

/* The canvas of canvas_orientation: 64 pixels square, a red bar at the top
 * left, a green square cleared at the top right, blue elsewhere. */
enum { ORIENT_SIZE = 64, ORIENT_BAR_W = 16, ORIENT_BAR_H = 8, ORIENT_GREEN_X = 48 };
enum { ORIENT_GREEN_SIZE = 16, ORIENT_AT = 100, ORIENT_GREEN_PROBE = 50, ORIENT_BLUE_PROBE = 50 };

static void orientation_paint(gfx_test *t, clove_gfx_target *canvas) {
    const clove_gfx_rect green = {ORIENT_GREEN_X, 0, ORIENT_GREEN_SIZE, ORIENT_GREEN_SIZE};
    gt_bind(t, canvas, ORIENT_SIZE, ORIENT_SIZE);
    clear_color(t, BLUE);
    gt_rect(t, 0, 0, ORIENT_BAR_W, ORIENT_BAR_H, RED);
    t->gfx->scissor(&green);
    clear_color(t, GREEN);
    t->gfx->scissor(NULL);
}

/* Canvases are not flipped on Metal and their rectangles are top-left: what
 * is drawn at canvas row 0 shows at the top where the canvas is drawn. */
static bool test_canvas_orientation(gfx_test *t) {
    clove_gfx_texture *texture = NULL;
    clove_gfx_target *canvas = canvas_new(t, ORIENT_SIZE, ORIENT_SIZE, &texture);
    if (!gt_shaders(t) || !canvas) {
        return false;
    }
    t->gfx->begin_frame();
    orientation_paint(t, canvas);
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    clear_color(t, BLACK);
    gt_image(t, NULL, texture, ORIENT_AT, ORIENT_AT, ORIENT_SIZE, ORIENT_SIZE);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        gt_png(t, "screen");
        expect(t, ORIENT_AT + 1, ORIENT_AT + 1, RED, "screen: the red bar at the top left");
        expect(t, ORIENT_AT + ORIENT_GREEN_PROBE, ORIENT_AT + 1, GREEN,
               "screen: green at top right");
        expect(t, ORIENT_AT + 1, ORIENT_AT + ORIENT_BLUE_PROBE, BLUE, "screen: blue below");
        expect(t, ORIENT_AT - 1, ORIENT_AT - 1, BLACK, "screen: black outside");
    }
    if (gt_read(t, canvas, ORIENT_SIZE, ORIENT_SIZE)) {
        gt_png(t, "canvas");
        expect(t, 0, 0, RED, "canvas: row 0 is the top (red)");
        expect(t, ORIENT_GREEN_PROBE, 1, GREEN, "canvas: scissored clear, top right");
        expect(t, ORIENT_SIZE - 1, ORIENT_SIZE - 1, BLUE, "canvas: blue bottom right");
    }
    canvas_free(t, canvas, texture);
    return true;
}

/* ---- read_pixels_mid_frame -------------------------------------------------------- */

/* One target's mid-frame read: clear red, green left half, read (green and
 * red), blue right half, end the frame, read again (green and blue). */
static void mid_frame_on(gfx_test *t, clove_gfx_target *target, int w, int h) {
    const int half = w / 2;
    t->gfx->begin_frame();
    gt_bind(t, target, w, h);
    clear_color(t, RED);
    gt_rect(t, 0, 0, (float)half, (float)h, GREEN);
    if (gt_read(t, target, w, h)) {
        expect(t, GT_INSET, h / 2, GREEN, "mid-frame: green left");
        expect(t, w - GT_INSET, h / 2, RED, "mid-frame: red right, nothing later yet");
    }
    gt_check_counter(t, stat("breaks") == 1, "the mid-frame read broke the pass once");
    gt_rect(t, (float)half, 0, (float)(w - half), (float)h, BLUE);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    check_stat(t, "last.breaks", 1);
    if (gt_read(t, target, w, h)) {
        expect(t, GT_INSET, h / 2, GREEN, "after: green left kept");
        expect(t, w - GT_INSET, h / 2, BLUE, "after: blue right drawn on top");
    }
}

enum { MID_CANVAS_W = 64, MID_CANVAS_H = 32 };

/* read_pixels in the middle of a frame finishes what was drawn, waits, reads,
 * and lets drawing continue on top (docs 5.1, backend.h read_pixels). */
static bool test_read_pixels_mid_frame(gfx_test *t) {
    clove_gfx_texture *texture = NULL;
    if (!gt_shaders(t)) {
        return false;
    }
    mid_frame_on(t, CLOVE_GFX_SCREEN, t->width, t->height);
    gt_png(t, "screen");
    clove_gfx_target *canvas = canvas_new(t, MID_CANVAS_W, MID_CANVAS_H, &texture);
    if (canvas) {
        mid_frame_on(t, canvas, MID_CANVAS_W, MID_CANVAS_H);
        gt_png(t, "canvas");
        gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
        canvas_free(t, canvas, texture);
    }
    return true;
}

/* ---- msaa_readback ----------------------------------------------------------------- */

/* Pixels either side of the diagonal searched for a partly covered one. */
enum { MSAA_SEARCH = 8, MSAA_FULL = 255 };

/* A white triangle over the top-left half: its edge runs from the top right
 * corner to the bottom left one. */
static void msaa_triangle(gfx_test *t) {
    clove_gfx_vertex_2d v[] = {
        {{0, 0}, {0, 0}, {1.0f, 1.0f, 1.0f, 1.0f}},
        {{(float)t->width, 0}, {0, 0}, {1.0f, 1.0f, 1.0f, 1.0f}},
        {{0, (float)t->height}, {0, 0}, {1.0f, 1.0f, 1.0f, 1.0f}},
    };
    gt_vertices(t, CLOVE_GFX_TRIANGLES, v, (int)(sizeof v / sizeof v[0]));
}

/* Some pixel on the edge, in the middle row, is neither black nor white. */
static bool msaa_edge_blended(gfx_test *t) {
    const int y = t->height / 2;
    for (int x = t->width / 2 - MSAA_SEARCH; x <= t->width / 2 + MSAA_SEARCH; x++) {
        int r = t->pixels[((size_t)y * (size_t)t->width + (size_t)x) * GT_RGBA];
        if (r > 0 && r < MSAA_FULL) {
            return true;
        }
    }
    return false;
}

/* A frame read with an MSAA screen comes back resolved, mid-frame and after. */
static bool test_msaa_readback(gfx_test *t) {
    clove_gfx_caps caps;
    t->gfx->caps(&caps);
    /* A GPU without StoreAndMultisampleResolve (CI's paravirtual Intel GPU,
     * which reports neither Apple3 nor Mac2) gets a 1-sample screen. */
    bool msaa = caps.screen_samples == GT_MSAA;
    if (!msaa) {
        printf("  note: no MSAA on this GPU (%d sample), the 1-sample path is checked\n",
               caps.screen_samples);
    }
    if (!gt_shaders(t)) {
        return false;
    }
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    clear_color(t, BLACK);
    msaa_triangle(t);
    unsigned char *during =
        gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height) ? pixels_copy(t) : NULL;
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        gt_png(t, NULL);
        expect(t, GT_INSET, GT_INSET, WHITE, "inside the triangle: white");
        expect(t, t->width - GT_INSET, t->height - GT_INSET, BLACK, "outside: black");
        gt_check(t, !msaa || msaa_edge_blended(t),
                 "a pixel on the edge is between black and white");
        pixels_same(t, during, "the mid-frame read equals the read after the frame");
    }
    free(during);
    return true;
}

/* ---- resize ---------------------------------------------------------------------- */

enum { RESIZE_W = 200, RESIZE_H = 100, RESIZE_MID_W = 320, RESIZE_MID_H = 240, RESIZE_BOX = 10 };

/* Resizes the screen to w x h pixels (points the same). */
static void resize_to(gfx_test *t, int w, int h) {
    t->gfx->resize(w, h, w, h);
    t->width = w;
    t->height = h;
}

/* Clears blue and puts a red box in the bottom-right corner, then checks it
 * and that a read of the old size fails. */
static void resize_paint_check(gfx_test *t, int old_w, int old_h) {
    const clove_gfx_rect old = {0, 0, old_w, old_h};
    unsigned char *scratch = malloc((size_t)old_w * (size_t)old_h * GT_RGBA);
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    clear_color(t, BLUE);
    gt_rect(t, (float)(t->width - RESIZE_BOX), (float)(t->height - RESIZE_BOX), RESIZE_BOX,
            RESIZE_BOX, RED);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        expect(t, t->width - 1, t->height - 1, RED, "the corner box at the new size");
        expect(t, t->width - RESIZE_BOX - 1, t->height - 1, BLUE, "blue left of the box");
        expect(t, 0, 0, BLUE, "blue at the top left");
    }
    gt_check(t, scratch && !t->gfx->read_pixels(CLOVE_GFX_SCREEN, &old, scratch),
             "a read of the old size is refused");
    free(scratch);
}

/* resize() recreates the screen at the new pixel size, between frames and
 * in the middle of one. */
static bool test_resize(gfx_test *t) {
    if (!gt_shaders(t)) {
        return false;
    }
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    clear_color(t, GREEN);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    resize_to(t, RESIZE_W, RESIZE_H);
    t->gfx->begin_frame();
    resize_paint_check(t, GT_WIDTH, GT_HEIGHT);
    gt_png(t, "between");
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    clear_color(t, GREEN);
    gt_rect(t, 0, 0, RESIZE_BOX, RESIZE_BOX, WHITE);
    resize_to(t, RESIZE_MID_W, RESIZE_MID_H);
    resize_paint_check(t, GT_WIDTH, GT_HEIGHT);
    gt_png(t, "mid_frame");
    return true;
}

/* ---- frames_in_flight -------------------------------------------------------------- */

enum { FLIGHT_FRAMES = 10, FLIGHT_READ_FROM = 7, FLIGHT_BOX = 40 };

/* Frame i's grey and its box's colour. */
static void flight_colors(int i, float grey[GT_RGBA], float box[GT_RGBA]) {
    const float step = 1.0f / (float)(FLIGHT_FRAMES + 1);
    for (int c = 0; c < GT_RGBA; c++) {
        grey[c] = c == GT_RGBA - 1 ? 1.0f : step * (float)(i + 1);
        box[c] = c == GT_RGBA - 1 ? 1.0f : 1.0f - grey[c];
    }
}

static void flight_check(gfx_test *t, int i) {
    float grey[GT_RGBA];
    float box[GT_RGBA];
    char what[LINE_LEN];
    flight_colors(i, grey, box);
    if (!gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        return;
    }
    snprintf(what, sizeof what, "frame %d: its grey", i);
    expect(t, t->width - 1, t->height - 1, grey, what);
    snprintf(what, sizeof what, "frame %d: its box", i);
    expect(t, FLIGHT_BOX / 2, FLIGHT_BOX / 2, box, what);
}

/* Frames in flight: many frames without stalling or reusing a busy slot. */
static bool test_frames_in_flight(gfx_test *t) {
    float grey[GT_RGBA];
    float box[GT_RGBA];
    if (!gt_shaders(t)) {
        return false;
    }
    for (int i = 0; i < FLIGHT_FRAMES; i++) {
        flight_colors(i, grey, box);
        t->gfx->begin_frame();
        gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
        clear_color(t, grey);
        gt_rect(t, 0, 0, FLIGHT_BOX, FLIGHT_BOX, box);
        t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
        if (i >= FLIGHT_READ_FROM) {
            flight_check(t, i);
        }
    }
    check_stat(t, "frames", FLIGHT_FRAMES);
    check_stat(t, "last.passes", 1);
    check_stat(t, "last.breaks", 0);
    return true;
}

/* ---- present_hidden, present_layer --------------------------------------------------- */

/* One small picture: grey with a red box, ended as asked. */
static void present_frame(gfx_test *t, clove_gfx_frame_end how) {
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    clear_color(t, CLEAR_RGBA);
    gt_rect(t, FLIGHT_BOX, FLIGHT_BOX, FLIGHT_BOX, FLIGHT_BOX, RED);
    t->gfx->end_frame(how);
}

/* end_frame(PRESENT) without a layer (hidden) commits and shows nothing. */
static bool test_present_hidden(gfx_test *t) {
    if (!gt_shaders(t)) {
        return false;
    }
    present_frame(t, CLOVE_GFX_OFFSCREEN);
    unsigned char *offscreen =
        gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height) ? pixels_copy(t) : NULL;
    for (int i = 0; i < 2; i++) {
        present_frame(t, CLOVE_GFX_PRESENT);
        check_stat(t, "last.present_skipped", 0);
        check_stat(t, "last.passes", 1);
    }
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        pixels_same(t, offscreen, "PRESENT reads back the same as OFFSCREEN");
        gt_png(t, NULL);
    }
    free(offscreen);
    return true;
}

/* Frees the test's shaders and stops the backend. */
static void backend_stop(gfx_test *t) {
    if (t->plain) {
        t->gfx->shader_free(t->plain);
    }
    if (t->image) {
        t->gfx->shader_free(t->image);
    }
    t->plain = NULL;
    t->image = NULL;
    t->gfx->shutdown();
}

/* Stops the backend and starts it again, hidden, with the test-only layer
 * switch on or off (section 3: CLOVE_METAL_TEST_LAYER). */
static bool restart(gfx_test *t, bool layer) {
    clove_gfx_init_desc desc = {"gfx_test",        GT_WIDTH,      GT_HEIGHT,
                                gt_hidden_flags(), t->test->msaa, 0};
    struct SDL_Window *window = NULL;
    backend_stop(t);
    t->width = GT_WIDTH;
    t->height = GT_HEIGHT;
    if (layer) {
        setenv("CLOVE_METAL_TEST_LAYER", "1", 1);
    } else {
        unsetenv("CLOVE_METAL_TEST_LAYER");
    }
    /* A window whenever SDL's video is up (GFX_TEST_VIDEO=1 too); none only
     * on a windowless start. */
    bool video = SDL_WasInit(SDL_INIT_VIDEO) != 0;
    return gt_check(t, t->gfx->init(&desc, &window) && (window != NULL) == video,
                    "the backend restarts");
}

enum { PRESENT_FRAMES = 5 };

/* The present path without a window: a CAMetalLayer in no window hands out
 * drawables; every frame takes one late, copies the MSAA screen's resolve
 * into it (one more pass) and presents. */
static bool test_present_layer(gfx_test *t) {
    if (!restart(t, true) || !gt_shaders(t)) {
        restart(t, false);
        return false;
    }
    int64_t skipped = 0;
    for (int i = 0; i < PRESENT_FRAMES; i++) {
        present_frame(t, CLOVE_GFX_PRESENT);
        skipped += stat("last.present_skipped");
        check_stat(t, "last.passes", 2);
    }
    gt_check_counter(t, skipped == 0, "every frame got a drawable");
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        expect(t, FLIGHT_BOX + 1, FLIGHT_BOX + 1, RED, "the screen still reads back");
    }
    restart(t, false);
    return true;
}

/* ---- present_window (CI only) -------------------------------------------------------- */

enum { WINDOW_FRAMES = 30 };

/* Stops the hidden backend, starts SDL's video and the backend with a shown
 * window (SDL_WINDOW_METAL and its view's CAMetalLayer, vsync on); the
 * screen is the window's size in pixels. */
static bool window_start(gfx_test *t, struct SDL_Window **window) {
    clove_gfx_init_desc desc = {
        "gfx_metal_test present_window", GT_WIDTH, GT_HEIGHT, 0, t->test->msaa, 1};
    char line[LINE_LEN];
    backend_stop(t);
    bool video = SDL_InitSubSystem(SDL_INIT_VIDEO);
    bool up = video && t->gfx->init(&desc, window) && *window;
    snprintf(line, sizeof line, "a shown Metal window and the backend start (%s)",
             up      ? "yes"
             : video ? "init failed, see the metal: lines"
                     : SDL_GetError());
    if (!gt_check(t, up, line) ||
        !gt_check(t, SDL_GetWindowSizeInPixels(*window, &t->width, &t->height),
                  "the window's size in pixels")) {
        return false;
    }
    clove_gfx_caps caps;
    t->gfx->caps(&caps);
    gt_check(t, (caps.flags & CLOVE_GFX_CAP_PRESENT_PACES) != 0, "caps: PRESENT_PACES");
    return gt_shaders(t);
}

/* 30 frames presented to the window, then read back. */
static void window_frames(gfx_test *t) {
    int64_t skipped = 0;
    for (int i = 0; i < WINDOW_FRAMES; i++) {
        SDL_PumpEvents();
        present_frame(t, CLOVE_GFX_PRESENT);
        skipped += stat("last.present_skipped");
    }
    gt_check_counter(t, skipped == 0, "every frame got a drawable from the window's layer");
    check_stat(t, "last.passes", 2);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        gt_png(t, NULL);
        expect(t, FLIGHT_BOX + 1, FLIGHT_BOX + 1, RED, "the box, read from the screen");
        expect(t, t->width - 1, t->height - 1, CLEAR_RGBA, "the clear, bottom right");
    }
}

/* The windowed present, the one path the hidden cases cannot reach: a real,
 * visible window, nextDrawable from its layer, the PRESENT pass and
 * presentDrawable. It opens a window, so it runs only with
 * GFX_METAL_TEST_WINDOW=1 (CI's GUI sessions), never on a developer's
 * screen by accident. */
static bool test_present_window(gfx_test *t) {
    struct SDL_Window *window = NULL;
    const char *on = getenv("GFX_METAL_TEST_WINDOW");
    if (!on || on[0] != '1') {
        printf("  skipped: it opens a window; GFX_METAL_TEST_WINDOW=1 runs it\n");
        return true;
    }
    if (window_start(t, &window)) {
        window_frames(t);
    }
    backend_stop(t);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    restart(t, false);
    return true;
}

/* ---- windowless_opt_in ------------------------------------------------------------ */

/* Without SDL's video a hidden init() is refused, as GL refuses it, unless
 * the backend's own tests opt in: CLOVE_METAL_TEST_WINDOWLESS=1, which the
 * driver sets. */
static bool test_windowless_opt_in(gfx_test *t) {
    clove_gfx_init_desc desc = {"gfx_test", GT_WIDTH, GT_HEIGHT, gt_hidden_flags(), 0, 0};
    struct SDL_Window *window = NULL;
    if (SDL_WasInit(SDL_INIT_VIDEO)) {
        printf("  skipped: SDL's video is up (GFX_TEST_VIDEO=1)\n");
        return true;
    }
    backend_stop(t);
    unsetenv("CLOVE_METAL_TEST_WINDOWLESS");
    bool up = t->gfx->init(&desc, &window);
    gt_check(t, !up && window == NULL, "without the opt-in, init() is refused");
    if (up) {
        t->gfx->shutdown();
    }
    setenv("CLOVE_METAL_TEST_WINDOWLESS", "1", 1);
    return restart(t, false);
}

/* ---- show_later ------------------------------------------------------------------- */

/* CLOVE_GFX_WINDOW_SHOW_LATER: the window is made hidden, for shared code to
 * show with its first frame (graphics_showWithFirstFrame()), and is in every
 * other way a shown window, not a hidden run: desktop GL and Metal report
 * PRESENT_PACES, which a hidden run never does (GL ES never sets it: no ES
 * run but iOS's reaches this case). The window is never shown here. It
 * needs SDL's video; iOS shows its one window as it starts and never asks
 * for this. */
static bool test_show_later(gfx_test *t) {
#ifdef SDL_PLATFORM_IOS
    printf("  skipped: iOS never makes a window to show later\n");
    return true;
#else
    clove_gfx_init_desc desc = {"gfx_test show_later",       GT_WIDTH, GT_HEIGHT,
                                CLOVE_GFX_WINDOW_SHOW_LATER, 0,        1};
    struct SDL_Window *window = NULL;
    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
        printf("  skipped: SDL's video is not up (GFX_TEST_VIDEO=1 runs it)\n");
        return true;
    }
    backend_stop(t);
    unsetenv("CLOVE_METAL_TEST_LAYER");
    bool up = t->gfx->init(&desc, &window);
    if (gt_check(t, up && window != NULL, "init() with SHOW_LATER makes a window")) {
        gt_check(t, (SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) != 0,
                 "the window is made hidden");
        clove_gfx_caps caps;
        t->gfx->caps(&caps);
        gt_check(t, (caps.flags & CLOVE_GFX_CAP_PRESENT_PACES) != 0,
                 "caps: PRESENT_PACES, as for a shown window");
    }
    return restart(t, false);
#endif
}

/* ---- outside_frame ----------------------------------------------------------------- */

/* Made before any frame: a 4x4 orange texture, a vertex buffer holding a
 * quad, a canvas, bound, with state set. */
enum { OUT_TEX = 4, OUT_CANVAS = 32, OUT_QUAD_AT = 8, OUT_QUAD = 16, OUT_ORANGE_G = 128 };
enum { OUT_FULL = 255 };

typedef struct {
    clove_gfx_texture *texture;
    clove_gfx_texture *color;
    clove_gfx_target *canvas;
    clove_gfx_buffer *quad;
} outside_things;

static void outside_make(gfx_test *t, outside_things *o) {
    unsigned char pixels[OUT_TEX * OUT_TEX * GT_RGBA];
    clove_gfx_vertex_2d v[GT_RGBA];
    const float x0 = OUT_QUAD_AT;
    const float x1 = OUT_QUAD_AT + OUT_QUAD;
    for (int i = 0; i < OUT_TEX * OUT_TEX; i++) {
        pixels[i * GT_RGBA] = OUT_FULL;
        pixels[i * GT_RGBA + 1] = OUT_ORANGE_G;
        pixels[i * GT_RGBA + 2] = 0;
        pixels[i * GT_RGBA + GT_RGBA - 1] = OUT_FULL;
    }
    clove_gfx_texture_desc desc = {OUT_TEX, OUT_TEX, CLOVE_GFX_FORMAT_RGBA8, false, false, pixels};
    o->texture = t->gfx->texture_new(&desc);
    for (int i = 0; i < GT_RGBA; i++) {
        v[i] = (clove_gfx_vertex_2d){{(i & 1) ? x1 : x0, (i & 2) ? x1 : x0},
                                     {(float)(i & 1), (float)((i & 2) / 2)},
                                     {1.0f, 1.0f, 1.0f, 1.0f}};
    }
    o->quad = t->gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_USAGE_STATIC, sizeof v, v);
    o->canvas = canvas_new(t, OUT_CANVAS, OUT_CANVAS, &o->color);
}

static void outside_draw(gfx_test *t, const outside_things *o) {
    clove_gfx_builtins b;
    clove_gfx_draw draw = {0};
    gt_builtins(t, &b);
    draw.primitive = CLOVE_GFX_TRIANGLE_STRIP;
    draw.layout = CLOVE_GFX_LAYOUT_2D;
    draw.vertex_buffer = o->quad;
    draw.index_type = CLOVE_GFX_INDEX_NONE;
    draw.count = GT_RGBA;
    draw.texture = o->texture;
    draw.builtins = &b;
    draw.line_width = 1.0f;
    t->gfx->shader_use(t->image);
    t->gfx->draw(&draw);
}

/* Creation and state outside a frame are kept; draws and clears outside a
 * frame are dropped, not crashes. */
static bool test_outside_frame(gfx_test *t) {
    static const float orange[GT_RGBA] = {1.0f, (float)OUT_ORANGE_G / OUT_FULL, 0.0f, 1.0f};
    outside_things o = {0};
    outside_make(t, &o);
    if (!gt_shaders(t) || !o.texture || !o.quad || !o.canvas) {
        return gt_check(t, false, "everything is made outside a frame");
    }
    gt_bind(t, o.canvas, OUT_CANVAS, OUT_CANVAS);
    t->gfx->blend(CLOVE_GFX_BLEND_ALPHA);
    clear_color(t, RED);
    outside_draw(t, &o);
    t->gfx->begin_frame();
    clear_color(t, BLACK);
    outside_draw(t, &o);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, o.canvas, OUT_CANVAS, OUT_CANVAS)) {
        gt_png(t, NULL);
        expect(t, OUT_QUAD_AT + 1, OUT_QUAD_AT + 1, orange, "the quad, drawn in the frame");
        expect(t, 0, 0, BLACK, "around it: the frame's clear");
    }
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    canvas_free(t, o.canvas, o.color);
    t->gfx->texture_free(o.texture);
    t->gfx->buffer_free(o.quad);
    return true;
}

/* ---- dropped_frame, background, finish_background ----------------------------------- */

enum { DROP_FRAMES = 5, DROP_SERIAL = 3, DROP_BOX = 20 };

/* Frame i (from 1): its own grey and, unless the frame is to be dropped (the
 * harness's stream_alloc check would fail there), a box of the
 * complementary colour. */
static void drop_frame(gfx_test *t, int i, bool dropped) {
    float grey[GT_RGBA];
    float box[GT_RGBA];
    flight_colors(i, grey, box);
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    clear_color(t, grey);
    if (!dropped) {
        gt_rect(t, 0, 0, DROP_BOX, DROP_BOX, box);
    }
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
}

/* A frame without a command buffer (the test-only switch stands in for a
 * nil one) draws nothing, and the frames around it, in flight, are right. */
static bool test_dropped_frame(gfx_test *t) {
    float grey[GT_RGBA];
    float box[GT_RGBA];
    if (!gt_shaders(t)) {
        return false;
    }
    setenv("CLOVE_METAL_TEST_DROP_FRAME", "3", 1);
    for (int i = 1; i <= DROP_FRAMES; i++) {
        drop_frame(t, i, i == DROP_SERIAL);
        if (i == DROP_SERIAL) {
            check_stat(t, "last.passes", 0);
            check_stat(t, "last.draws", 0);
        }
    }
    unsetenv("CLOVE_METAL_TEST_DROP_FRAME");
    check_stat(t, "frames", DROP_FRAMES);
    flight_colors(DROP_FRAMES, grey, box);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        expect(t, t->width - 1, t->height - 1, grey, "the last frame's grey");
        expect(t, DROP_BOX / 2, DROP_BOX / 2, box, "the last frame's box");
    }
    return true;
}

/* Sends an app event as SDL does on iOS (its watchers run at once). */
static void app_event(Uint32 type) {
    SDL_Event event;
    memset(&event, 0, sizeof event);
    event.type = type;
    SDL_PushEvent(&event);
}

/* A canvas of BG_CANVAS pixels square; the top half of it. */
enum { BG_CANVAS = 8, BG_HALF = 4 };

/* Writes one colour over `rect` of a BG_CANVAS-square texture (NULL: all). */
static void canvas_write(gfx_test *t, clove_gfx_texture *texture, const clove_gfx_rect *rect,
                         const float rgba[GT_RGBA]) {
    unsigned char pixels[BG_CANVAS * BG_CANVAS * GT_RGBA];
    gt_bytes(rgba, pixels);
    for (int i = 1; i < BG_CANVAS * BG_CANVAS; i++) {
        memcpy(pixels + i * GT_RGBA, pixels, GT_RGBA);
    }
    t->gfx->texture_write(texture, rect, pixels);
}

/* Back from the background: frame 1 is still on the screen, and the canvas
 * has the write held in the background (blue, top half) over the frame's
 * write from before it (green). */
static void background_check(gfx_test *t, clove_gfx_target *canvas) {
    float grey[GT_RGBA];
    float box[GT_RGBA];
    flight_colors(1, grey, box);
    if (gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height)) {
        expect(t, t->width - 1, t->height - 1, grey, "frame 1 is still on screen");
    }
    if (gt_read(t, canvas, BG_CANVAS, BG_CANVAS)) {
        expect(t, 1, 1, BLUE, "the write held in the background");
        expect(t, 1, BG_CANVAS - 1, GREEN, "the frame's write from before the background");
    }
}

/* iOS backgrounding, in the order iOS sends it. From DID_ENTER_BACKGROUND to
 * WILL_ENTER_FOREGROUND no GPU work is submitted: the open frame's work so
 * far is committed and the rest of it dropped, as later frames are; reads are
 * refused; writes are held until the app is back, never lost. */
static bool test_background(gfx_test *t) {
    unsigned char pixel[GT_RGBA];
    const clove_gfx_rect one = {0, 0, 1, 1};
    const clove_gfx_rect half = {0, 0, BG_CANVAS, BG_HALF};
    clove_gfx_texture *color = NULL;
    clove_gfx_target *canvas = canvas_new(t, BG_CANVAS, BG_CANVAS, &color);
    if (!gt_shaders(t) || !canvas) {
        return false;
    }
    drop_frame(t, 1, false);
    t->gfx->begin_frame();
    canvas_write(t, color, NULL, GREEN);
    app_event(SDL_EVENT_WILL_ENTER_BACKGROUND);
    app_event(SDL_EVENT_DID_ENTER_BACKGROUND);
    canvas_write(t, color, &half, BLUE);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    drop_frame(t, 2, true);
    check_stat(t, "last.passes", 0);
    gt_check(t, !t->gfx->read_pixels(CLOVE_GFX_SCREEN, &one, pixel), "no read in the background");
    app_event(SDL_EVENT_WILL_ENTER_FOREGROUND);
    app_event(SDL_EVENT_DID_ENTER_FOREGROUND);
    background_check(t, canvas);
    drop_frame(t, DROP_SERIAL, false);
    check_stat(t, "last.passes", 1);
    canvas_free(t, canvas, color);
    return true;
}

/* WILL_ENTER_BACKGROUND alone (the app resigning active: a call, the Control
 * Center) leaves the GPU on. finish() there, as shared code calls it on the
 * way to the background, commits the frame's uploads and then its draws: a
 * canvas write made in the frame, by upload, is kept. */
static bool test_finish_background(gfx_test *t) {
    clove_gfx_texture *color = NULL;
    clove_gfx_target *canvas = canvas_new(t, BG_CANVAS, BG_CANVAS, &color);
    if (!canvas) {
        return false;
    }
    canvas_write(t, color, NULL, BLUE);
    t->gfx->begin_frame();
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    int64_t uploads = stat("writes.upload");
    canvas_write(t, color, NULL, GREEN);
    gt_check_counter(t, stat("writes.upload") == uploads + 1, "the write is the frame's upload");
    app_event(SDL_EVENT_WILL_ENTER_BACKGROUND);
    t->gfx->finish();
    app_event(SDL_EVENT_DID_ENTER_FOREGROUND);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, canvas, BG_CANVAS, BG_CANVAS)) {
        expect(t, BG_HALF, BG_HALF, GREEN, "the frame's write is kept through finish()");
    }
    canvas_free(t, canvas, color);
    return true;
}

const gt_case gt_cases_frame[] = {
    {"init_caps", "A", 0, test_init_caps, 0},
    {"clear_readback", "A", 0, test_clear_readback, 0},
    {"canvas_orientation", "A", 0, test_canvas_orientation, 0},
    {"read_pixels_mid_frame", "A", 0, test_read_pixels_mid_frame, 0},
    {"msaa_readback", "A", GT_MSAA, test_msaa_readback, 0},
    {"resize", "A", 0, test_resize, 0},
    {"frames_in_flight", "A", 0, test_frames_in_flight, 0},
    {"present_hidden", "A", 0, test_present_hidden, 0},
    {"present_layer", "A", GT_MSAA, test_present_layer, GT_TRAIT_TEST_LAYER},
    {"present_window", "A", GT_MSAA, test_present_window, GT_TRAIT_TEST_LAYER},
    {"windowless_opt_in", "A", 0, test_windowless_opt_in, GT_TRAIT_WINDOWLESS},
    {"show_later", "A", 0, test_show_later, 0},
    {"dropped_frame", "A", 0, test_dropped_frame, GT_TRAIT_TEST_DROP_FRAME},
    {"background", "A", 0, test_background, GT_TRAIT_APP_EVENTS},
    {"finish_background", "A", 0, test_finish_background, GT_TRAIT_APP_EVENTS},
    {"outside_frame", "A", 0, test_outside_frame, 0},
};
const int gt_cases_frame_count = (int)(sizeof gt_cases_frame / sizeof gt_cases_frame[0]);
