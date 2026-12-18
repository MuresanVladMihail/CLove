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

void gfx_adapter_bind(gfx_test *t);

/* Frames rendered before the photograph: the ring and the texture spares are
 * being reused by then (docs 13 photographs at frame 4 for the same reason). */
enum { SPIKE_FRAMES = 5 };

/* Room for scene_init's message. */
enum { SPIKE_ERROR_LEN = 1024 };

/* The spike scene at frame 4, read back and compared with reference_gl.png:
 * the spikes measured 100 differing pixels (0.065%) at a tolerance of 8,
 * all from Mesa's and Apple's different rounding of one NEAREST tie. */
static bool test_spike_scene(gfx_test *t) {
    char err[SPIKE_ERROR_LEN] = "";
    gfx_adapter_bind(t);
    if (scene_init(err, sizeof err) != 0) {
        return t->todo ? false : gt_check(t, false, "scene_init");
    }
    for (int f = 0; f < SPIKE_FRAMES; f++) {
        scene_frame(f);
    }
    scene_shutdown();
    return gt_todo(t, "read the screen, write the PNG, load reference_gl.png (stb_image from "
                      "src/include), count pixels differing by more than 8 in any channel: "
                      "at most 0.1%; stats last.breaks 0, last.passes 2");
}

const gt_case gt_cases_spike[] = {
    {"spike_scene", "A", 0, test_spike_scene},
};
const int gt_cases_spike_count = (int)(sizeof gt_cases_spike / sizeof gt_cases_spike[0]);
