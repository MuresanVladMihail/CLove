/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* Device and frame cases: worker A (metal_backend.m, metal_frame.m). */
#include "harness.h"

#include <string.h>

/* Samples the MSAA cases ask for. */
enum { GT_MSAA = 4 };

/* A clear colour whose bytes are exact: 0.25, 0.5, 0.75 of 255 round to 64,
 * 128 and 191. */
static const float CLEAR_RGBA[GT_RGBA] = {0.25f, 0.5f, 0.75f, 1.0f};

/* init with the hidden flag, then caps: the name, limits and flags of the
 * spec's 5.13 table for this platform, no frame needed. */
static bool test_init_caps(gfx_test *t) {
    clove_gfx_caps caps;
    t->gfx->caps(&caps);
    gt_check(t, caps.name && strcmp(caps.name, "metal") == 0, "caps.name is metal");
    gt_check(t, caps.max_texture_size >= GT_WIDTH, "caps.max_texture_size");
    gt_check(t, caps.max_texture_slots == CLOVE_GFX_MAX_TEXTURE_SLOTS, "caps.max_texture_slots");
    gt_check(t, caps.screen_samples >= 1, "caps.screen_samples is at least 1");
    gt_check(t, (caps.flags & CLOVE_GFX_CAP_PRESENT_PACES) != 0, "caps: PRESENT_PACES");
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

/* Canvases are not flipped on Metal and their rectangles are top-left. */
static bool test_canvas_orientation(gfx_test *t) {
    return gt_todo(t, "64x64 canvas with depth=false; bind it; clear blue; rect at (0,0,16,8) "
                      "red; scissor {48,0,16,16} + clear green; draw the canvas on the screen "
                      "at (100,100) with t->image; read the screen: (101,101) red, (150,101) "
                      "green, (101,150) blue; read the canvas itself: (0,0) red (row 0 = top)");
}

/* read_pixels in the middle of a frame finishes what was drawn, waits, reads,
 * and lets drawing continue on top (docs 5.1, backend.h read_pixels). */
static bool test_read_pixels_mid_frame(gfx_test *t) {
    return gt_todo(t, "frame: clear red, rect green left half, read_pixels (probe red/green), "
                      "rect blue right half, end_frame; read again: green left, blue right; "
                      "stat last.breaks counts the read; repeat on a canvas");
}

/* A frame read with an MSAA screen comes back resolved. */
static bool test_msaa_readback(gfx_test *t) {
    return gt_todo(t, "msaa 4: caps.screen_samples is 4 (or what the GPU gave); clear black, "
                      "a triangle with a diagonal edge in white; the probe off the edge is "
                      "exact, a pixel on the edge has a value strictly between 0 and 255 "
                      "(resolved), and two reads of the same frame are identical");
}

/* resize() recreates the screen at the new pixel size. */
static bool test_resize(gfx_test *t) {
    return gt_todo(t, "frame at 480x320; resize(200,100,200,100) between frames; clear and "
                      "rect in the bottom-right corner (190,90,10,10); read 200x100: corner "
                      "probes right; read_pixels of a 480x320 rect now returns false; resize "
                      "mid-frame (after a draw) also works and keeps no stale size");
}

/* Frames in flight: many frames without stalling or reusing a busy slot. */
static bool test_frames_in_flight(gfx_test *t) {
    return gt_todo(t, "10 frames, each clears to a different grey and draws a rect; read after "
                      "each of the last three: the right grey each time (no frame shows "
                      "another's), and every frame's read is the right one, "
                      "stat frames == 10");
}

/* end_frame(PRESENT) without a layer (hidden) commits and shows nothing. */
static bool test_present_hidden(gfx_test *t) {
    return gt_todo(t, "hidden run: end_frame(PRESENT) twice behaves as OFFSCREEN (no drawable, "
                      "no crash, present_skipped stays 0 because there is no layer), the "
                      "picture reads back the same as with OFFSCREEN");
}

/* begin_frame-less state calls and creation outside a frame are safe. */
static bool test_outside_frame(gfx_test *t) {
    return gt_todo(t, "before any begin_frame: texture_new with pixels, buffer_new with data, "
                      "shader_new, set_target(canvas), viewport, blend; then a frame draws "
                      "them correctly; draw/clear outside a frame are dropped (logged once), "
                      "not crashes");
}

const gt_case gt_cases_frame[] = {
    {"init_caps", "A", 0, test_init_caps},
    {"clear_readback", "A", 0, test_clear_readback},
    {"canvas_orientation", "A", 0, test_canvas_orientation},
    {"read_pixels_mid_frame", "A", 0, test_read_pixels_mid_frame},
    {"msaa_readback", "A", GT_MSAA, test_msaa_readback},
    {"resize", "A", 0, test_resize},
    {"frames_in_flight", "A", 0, test_frames_in_flight},
    {"present_hidden", "A", 0, test_present_hidden},
    {"outside_frame", "A", 0, test_outside_frame},
};
const int gt_cases_frame_count = (int)(sizeof gt_cases_frame / sizeof gt_cases_frame[0]);
