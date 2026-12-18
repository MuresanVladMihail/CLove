/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* The backend-agnostic test cases (tests/gfx_cases): the harness every case
 * file uses. One source runs against any `const clove_gfx_backend *`: a
 * backend's driver (tests/gfx_gl/main.c, tests/gfx_metal/main.c) fills a
 * gt_backend -- its registry member, its counters if it has any, its traits
 * -- and calls gt_main(). Nothing here names a backend: what differs is a
 * trait or a profile value, never a comparison of names (the owner's rule:
 * a registry instead of type switches).
 *
 * Each case gets a fresh backend -- init() with CLOVE_GFX_WINDOW_HIDDEN,
 * windowless where the backend can be (GT_TRAIT_WINDOWLESS) unless
 * GFX_TEST_VIDEO=1 -- draws through the backend.h table only, reads pixels
 * back, probes them against analytic values and writes PNGs. No window is
 * ever shown: a GL driver runs only under Xvfb, in Docker
 * (tests/gfx_gl/run.sh).
 *
 * Case files: test_frame.c (device and frame), test_resources.c (buffers,
 * textures, targets), test_draw.c (state, shaders, draws), spike/ (the
 * spike scene). Each exports a gt_case array; gt_main() runs them in order.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "backend.h"

/* What a backend has that some cases need (gt_backend.traits); a case lists
 * the ones it needs (gt_case.needs) and is skipped on a backend without
 * them, reported as "skip". */
enum {
    /* init() runs without SDL's video and leaves *window NULL (Metal, only
     * when the driver opts in with CLOVE_METAL_TEST_WINDOWLESS=1, as
     * tests/gfx_metal/main.c does; GL needs a window for its context). */
    GT_TRAIT_WINDOWLESS = 1u << 0,
    /* CLOVE_METAL_TEST_LAYER=1: a hidden run gets a detached CAMetalLayer
     * that hands out drawables, so PRESENT has a drawable to fill. */
    GT_TRAIT_TEST_LAYER = 1u << 1,
    /* CLOVE_METAL_TEST_DROP_FRAME=<serial>: that frame's command buffer is
     * nil, as when Metal gives none. */
    GT_TRAIT_TEST_DROP_FRAME = 1u << 2,
    /* The backend watches SDL's app events itself: from DID_ENTER_BACKGROUND
     * to WILL_ENTER_FOREGROUND it submits no GPU work (frames and reads are
     * dropped, uploads held until the app is back). */
    GT_TRAIT_APP_EVENTS = 1u << 3,
    /* A per-frame ring whose buffer evacuations are counted. */
    GT_TRAIT_RING = 1u << 4,
    /* A pipeline-state cache, prebuilt by shader_new, counted. */
    GT_TRAIT_PIPELINE_CACHE = 1u << 5,
    /* gl_FragCoord.y counts from the top of the screen (Metal); without it,
     * from the bottom (GL). Canvases count from their top on both. */
    GT_TRAIT_FRAGCOORD_TOP = 1u << 6,
    /* A fragment input no vertex output feeds is refused at shader_new
     * (Metal, through glslang's cross-stage checks). Without it either
     * outcome is right: Mesa's GL links such a pair, as master hands it out. */
    GT_TRAIT_STRICT_LINK = 1u << 7
};

/* A backend under test, as its driver describes it. */
typedef struct {
    const clove_gfx_backend *gfx; /* the registry member */
    const char *name;             /* what caps.name says ("gl", "metal") */
    /* Its test counters by name, or NULL for a backend without any. A case's
     * counter checks (gt_check_counter) are skipped without them. */
    int64_t (*stat)(const char *name);
    uint32_t traits;             /* GT_TRAIT_* */
    uint32_t caps_hidden;        /* CLOVE_GFX_CAP_* it must report in a hidden run */
    uint32_t caps_hidden_absent; /* CLOVE_GFX_CAP_* it must not report there */
    const char *ok_word;         /* the run's last line when everything passed */
    const char *fail_word;       /* ... and otherwise */
} gt_backend;

/* Runs every selected case against `backend`:
 *
 *   <driver> [--out DIR] [--list] [name ...]
 *
 * One line per case and a summary; the last line is backend->ok_word when
 * every case that ran passed (and none is still a TODO), exit status 0;
 * otherwise backend->fail_word and 1. If the backend does not start at
 * all, the run stops there: every case would fail the same way. */
int gt_main(int argc, char **argv, const gt_backend *backend);

/* The backend gt_main() runs, for the cases. */
extern const gt_backend *gt_backend_in_use;

/* Whether the backend under test has a trait. */
bool gt_has(uint32_t trait);

/* GT_TRAIT_WINDOWLESS. */
bool gt_windowless(void);
/* The init flags of a hidden test run: CLOVE_GFX_WINDOW_HIDDEN, plus
 * CLOVE_GFX_WINDOW_OFFSCREEN when GFX_TEST_OFFSCREEN=1, so a second run
 * covers a backend's offscreen screen (GL: its offscreen framebuffer, which
 * Xvfb's own framebuffer otherwise makes unnecessary). GFX_TEST_SHOWN=1
 * gives 0, a shown window, for a screen nobody sees: a headless iOS
 * Simulator, a CI runner. Never set it on a desktop someone works at. */
uint32_t gt_hidden_flags(void);

/* A counter of the backend under test, -1 for an unknown name, while the
 * backend is down, or when it has no counters. */
int64_t gt_stat(const char *name);

/* The screen of every test unless a test resizes it. */
enum { GT_WIDTH = 480, GT_HEIGHT = 320 };

/* Bytes per RGBA8 pixel (and floats per colour); floats per 4x4 matrix. */
enum { GT_RGBA = 4, GT_MAT4 = 16 };

/* A probe's default tolerance per channel: rounding only. */
enum { GT_EXACT = 1 };

typedef struct gfx_test gfx_test;

typedef struct {
    const char *name;
    const char *owner; /* "A", "B" or "C": the area (device and frame; resources; draws) */
    int msaa;          /* samples asked for the screen; 0: none */
    bool (*run)(gfx_test *t);
    uint32_t needs; /* GT_TRAIT_* the case needs; skipped without them */
} gt_case;

struct gfx_test {
    const gt_case *test;
    const clove_gfx_backend *gfx;
    const char *out_dir;
    int width; /* the screen, pixels */
    int height;
    clove_gfx_target *target; /* bound by gt_bind */
    int target_w;
    int target_h;
    unsigned char *pixels; /* the last gt_read, pixels_w x pixels_h RGBA */
    int pixels_w;
    int pixels_h;
    int checks_failed;
    bool todo;
    clove_gfx_shader *plain; /* LOVE_2D whose effect() returns the colour (shapes) */
    clove_gfx_shader *image; /* LOVE_2D with the default position() and effect() */
    const clove_gfx_reflection *plain_reflection;
    const clove_gfx_reflection *image_reflection;
};

/* The test is not written yet: prints its intent, and the run cannot end in
 * its ok_word. Returns false so a body can `return gt_todo(...)`. */
bool gt_todo(gfx_test *t, const char *intent);

/* Records one check; prints it when it fails (or always with
 * GFX_TEST_VERBOSE=1). Returns ok. */
bool gt_check(gfx_test *t, bool ok, const char *what);

/* A check on the backend's counters: gt_check() where the backend has them,
 * else printed as skipped (with GFX_TEST_VERBOSE=1) and true. */
bool gt_check_counter(gfx_test *t, bool ok, const char *what);

/* The log of the step that failed (or warned): the program log, else the
 * fragment log, else the vertex log, the first that is not empty; `none`
 * when all are. */
const char *gt_result_log(const clove_gfx_shader_result *result, const char *none);

/* Frees the three logs. */
void gt_result_free(clove_gfx_shader_result *result);

/* Makes t->plain and t->image through shader_new. */
bool gt_shaders(gfx_test *t);

/* Binds a target (CLOVE_GFX_SCREEN or a canvas of w x h pixels) as shared
 * code does: set_target, then the viewport over all of it, no scissor. */
void gt_bind(gfx_test *t, clove_gfx_target *target, int w, int h);

/* Built-ins for the bound target: ortho(0, w, h, 0) through
 * device_projection, identity view and model, size (1, 1), the whole texture,
 * colour white. */
void gt_builtins(const gfx_test *t, clove_gfx_builtins *b);

/* Draws a rectangle with t->plain, vertex colour rgba (floats, may exceed 1),
 * from stream_alloc'd vertices, as geometry.c draws a filled rectangle. */
void gt_rect(gfx_test *t, float x, float y, float w, float h, const float rgba[GT_RGBA]);

/* Draws a texture stretched over a rectangle with `shader` (t->image when
 * NULL), as image.c draws an image: a unit quad scaled by the built-in size. */
void gt_image(gfx_test *t, clove_gfx_shader *shader, clove_gfx_texture *texture, float x, float y,
              float w, float h);

/* Draws count vertices of one primitive with t->plain (points, lines). */
void gt_vertices(gfx_test *t, clove_gfx_primitive primitive, const clove_gfx_vertex_2d *vertices,
                 int count);

/* Reads all of `target` (w x h pixels) into t->pixels. */
bool gt_read(gfx_test *t, clove_gfx_target *target, int w, int h);

/* Probes t->pixels at (x, y), top-left origin, against rgba +- tolerance. */
bool gt_expect(gfx_test *t, int x, int y, const unsigned char rgba[GT_RGBA], int tolerance,
               const char *what);

/* Writes t->pixels as <out>/<test>[_suffix].png. */
void gt_png(gfx_test *t, const char *suffix);

/* A float colour (0..1) as the bytes a probe expects (rounded). */
void gt_bytes(const float rgba[GT_RGBA], unsigned char out[GT_RGBA]);

/* The test lists, one per file. */
extern const gt_case gt_cases_frame[];
extern const int gt_cases_frame_count;
extern const gt_case gt_cases_resources[];
extern const int gt_cases_resources_count;
extern const gt_case gt_cases_draw[];
extern const int gt_cases_draw_count;
extern const gt_case gt_cases_spike[];
extern const int gt_cases_spike_count;
