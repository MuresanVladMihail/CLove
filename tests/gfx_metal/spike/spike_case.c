/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* The spike scene through clove_gfx_metal: the picture every Metal spike
 * rendered, compared with its GL reference. Worker A. */
#include "../harness.h"
#include "scene.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "../../../src/include/stb_image.c"

void gfx_adapter_bind(gfx_test *t);

/* Frames rendered before the photograph: the ring and the texture spares are
 * being reused by then (docs 13 photographs at frame 4 for the same reason). */
enum { SPIKE_FRAMES = 5 };

/* Room for scene_init's message and for a path. */
enum { SPIKE_ERROR_LEN = 1024, SPIKE_PATH_LEN = 1024 };

/* A pixel differs when a channel is off by more than this; at most this many
 * pixels per thousand may differ (the spikes: 100 of 153,600, all from one
 * NEAREST tie that Mesa and Apple GPUs round apart). */
enum { SPIKE_TOLERANCE = 8, SPIKE_PER_MILLE = 1, SPIKE_MILLE = 1000, SPIKE_PERCENT = 100 };

/* reference_gl.png, next to this file (or GFX_METAL_SPIKE_REFERENCE). */
static void reference_path(char *path, size_t size) {
    const char *env = getenv("GFX_METAL_SPIKE_REFERENCE");
    const char *slash = strrchr(__FILE__, '/');
    if (env && env[0]) {
        snprintf(path, size, "%s", env);
    } else {
        snprintf(path, size, "%.*s/reference_gl.png", slash ? (int)(slash - __FILE__) : 1,
                 slash ? __FILE__ : ".");
    }
}

typedef struct {
    long differing;
    long total;
    int worst;
} spike_diff;

static void compare(const unsigned char *got, const unsigned char *want, long pixels,
                    spike_diff *d) {
    memset(d, 0, sizeof *d);
    d->total = pixels;
    for (long i = 0; i < pixels; i++) {
        int off = 0;
        for (int c = 0; c < GT_RGBA; c++) {
            int e = abs((int)got[i * GT_RGBA + c] - (int)want[i * GT_RGBA + c]);
            off = e > off ? e : off;
        }
        d->worst = off > d->worst ? off : d->worst;
        d->differing += off > SPIKE_TOLERANCE;
    }
}

/* t->pixels against the GL reference. */
static void check_reference(gfx_test *t) {
    char path[SPIKE_PATH_LEN];
    char line[SPIKE_PATH_LEN];
    int w = 0;
    int h = 0;
    int n = 0;
    spike_diff d;
    reference_path(path, sizeof path);
    unsigned char *want = stbi_load(path, &w, &h, &n, GT_RGBA);
    if (!gt_check(t, want && w == t->pixels_w && h == t->pixels_h, "reference_gl.png loads")) {
        stbi_image_free(want);
        return;
    }
    compare(t->pixels, want, (long)w * h, &d);
    stbi_image_free(want);
    snprintf(line, sizeof line, "%ld of %ld pixels differ by more than %d (%.3f%%), worst %d",
             d.differing, d.total, SPIKE_TOLERANCE,
             (double)d.differing * SPIKE_PERCENT / (double)d.total, d.worst);
    printf("  spike: %s\n", line);
    gt_check(t, d.differing * SPIKE_MILLE <= d.total * SPIKE_PER_MILLE, line);
}

static void check_stat(gfx_test *t, const char *name, int64_t want) {
    char line[SPIKE_ERROR_LEN];
    int64_t got = clove_gfx_metal_stat(name);
    snprintf(line, sizeof line, "stat %s is %lld (want %lld)", name, (long long)got,
             (long long)want);
    gt_check(t, got == want, line);
}

/* The spike scene at frame 4, read back and compared with reference_gl.png.
 * The photographed frame has 2 passes (canvas, screen) and 1 break: its new
 * '4' glyph is written into the atlas after earlier draws of the frame
 * sampled it, and v1 counts a draw as using the whole texture, so the write
 * goes in-stream. The spikes' UV-hull refinement (a draw with the default
 * effect uses only its texels) would make it an upload and the break 0; it
 * is a phase-2 optimisation (metal-plan.md). */
static bool test_spike_scene(gfx_test *t) {
    char err[SPIKE_ERROR_LEN] = "";
    gfx_adapter_bind(t);
    if (!gt_shaders(t)) {
        return false;
    }
    if (scene_init(err, sizeof err) != 0) {
        scene_shutdown();
        printf("  scene_init: %s\n", err);
        return gt_check(t, false, "scene_init");
    }
    for (int f = 0; f < SPIKE_FRAMES; f++) {
        scene_frame(f);
    }
    check_stat(t, "last.breaks", 1);
    check_stat(t, "last.writes.instream", 1);
    check_stat(t, "last.passes", 2);
    bool read = gt_read(t, CLOVE_GFX_SCREEN, GFX_W, GFX_H);
    scene_shutdown();
    if (read) {
        gt_png(t, NULL);
        check_reference(t);
    }
    return read;
}

const gt_case gt_cases_spike[] = {
    {"spike_scene", "A", 0, test_spike_scene},
};
const int gt_cases_spike_count = (int)(sizeof gt_cases_spike / sizeof gt_cases_spike[0]);
