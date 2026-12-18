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

/* reference_gl.png is the scene's frame 4 ("frame 4" on screen, the wave and
 * the sprites' angles at t = 4/60). Frames 0 to 4 are rendered and
 * photographed; frame 4 is then rendered twice more and photographed again,
 * a frame that adds no glyph. By then the ring and the texture spares have
 * been reused (docs 13 photographs at frame 4 for the same reason). */
enum { SPIKE_PHOTO_FRAME = 4, SPIKE_REPEATS = 2 };

/* Room for scene_init's message and for a path. */
enum { SPIKE_ERROR_LEN = 1024, SPIKE_PATH_LEN = 1024 };

/* A pixel differs when a channel is off by more than this; at most this many
 * pixels per thousand may differ (the spikes: 100 of 153,600, all from one
 * NEAREST tie that Mesa and Apple GPUs round apart). */
/* The golden images' tolerance (tests/gfx_metal/run_golden_metal.sh): 8/255
 * per channel and 0.5% of the pixels. Apple GPUs differ from llvmpipe in 100
 * nearest-sampling ties here, CI's paravirtual Intel GPU in 200. */
enum { SPIKE_TOLERANCE = 8, SPIKE_PER_MILLE = 5, SPIKE_MILLE = 1000, SPIKE_PERCENT = 100 };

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

/* Reads the screen, writes it as <test>_<suffix>.png and compares it with
 * the reference. False when the read fails. */
static bool photograph(gfx_test *t, const char *suffix) {
    if (!gt_read(t, CLOVE_GFX_SCREEN, GFX_W, GFX_H)) {
        return false;
    }
    gt_png(t, suffix);
    check_reference(t);
    return true;
}

/* The first frame 4 adds its '4' glyph to the atlas after earlier draws of
 * the frame sampled it: v1 counts a draw as using the whole texture, so the
 * write goes in-stream (1 break, so 3 passes); the spikes' UV-hull
 * refinement would make it an upload, a phase-2 optimisation. A repeated
 * frame 4 adds no glyph: 2 passes (canvas, screen), 0 breaks. */
static bool spike_frames(gfx_test *t) {
    for (int f = 0; f <= SPIKE_PHOTO_FRAME; f++) {
        scene_frame(f);
    }
    check_stat(t, "last.breaks", 1);
    check_stat(t, "last.writes.instream", 1);
    check_stat(t, "last.passes", 2 + 1);
    if (!photograph(t, "first")) {
        return false;
    }
    for (int i = 0; i < SPIKE_REPEATS; i++) {
        scene_frame(SPIKE_PHOTO_FRAME);
    }
    check_stat(t, "last.breaks", 0);
    check_stat(t, "last.writes.instream", 0);
    check_stat(t, "last.passes", 2);
    return photograph(t, NULL);
}

/* The spike scene through the backend, compared with the GL reference. */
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
    bool ok = spike_frames(t);
    scene_shutdown();
    return ok;
}

const gt_case gt_cases_spike[] = {
    {"spike_scene", "A", 0, test_spike_scene},
};
const int gt_cases_spike_count = (int)(sizeof gt_cases_spike / sizeof gt_cases_spike[0]);
