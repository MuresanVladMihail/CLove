/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* The Metal backend's test driver (tests/gfx_metal): the harness every test
 * file uses. Each test gets a fresh backend -- clove_gfx_metal.init() with
 * CLOVE_GFX_WINDOW_HIDDEN, windowless unless GFX_METAL_TEST_VIDEO=1 -- draws
 * through the backend.h table only, reads pixels back, probes them against
 * analytic values and writes PNGs. No window is ever shown.
 *
 * Test files: test_frame.c (worker A), test_resources.c (worker B),
 * test_draw.c (worker C), spike/ (worker A: the spike scene). Each exports a
 * gt_case array; gfx_metal_test.c runs them in order.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "backend.h"

/* What tests/gfx_metal calls in src/graphics/backend/metal/metal_backend.m:
 * the registry member, and one counter by name (the names are listed above
 * clove_gfx_metal_stat in that file; -1 for an unknown one). */
extern const clove_gfx_backend clove_gfx_metal;
int64_t clove_gfx_metal_stat(const char *name);

/* The screen of every test unless a test resizes it. */
enum { GT_WIDTH = 480, GT_HEIGHT = 320 };

/* Bytes per RGBA8 pixel (and floats per colour); floats per 4x4 matrix. */
enum { GT_RGBA = 4, GT_MAT4 = 16 };

/* A probe's default tolerance per channel: rounding only. */
enum { GT_EXACT = 1 };

typedef struct gfx_test gfx_test;

typedef struct {
    const char *name;
    const char *owner; /* "A", "B" or "C": the worker who fills it in */
    int msaa;          /* samples asked for the screen; 0: none */
    bool (*run)(gfx_test *t);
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
 * GFX_METAL_TEST_OK. Returns false so a body can `return gt_todo(...)`. */
bool gt_todo(gfx_test *t, const char *intent);

/* Records one check; prints it when it fails (or always with
 * GFX_METAL_TEST_VERBOSE=1). Returns ok. */
bool gt_check(gfx_test *t, bool ok, const char *what);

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
