/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* Resource cases: worker B (metal_buffer.m, metal_texture.m). */
#include "harness.h"

/* One vertex buffer rewritten three times in a frame, a draw after each:
 * every draw shows its own data (docs 5.6, golden `batch`). */
static bool test_buffer_rename(gfx_test *t) {
    return gt_todo(t, "DYNAMIC buffer of 4 vertices; frame: write a red quad at x=0, draw; "
                      "write green at x=100, draw; write blue at x=200 with KEEP over only "
                      "the colours, draw; read: red, green, blue quads at their places; "
                      "buffer_renames == 2 (the first write is in place); same with "
                      "STATIC; then DISCARD");
}

/* Ring regions are reused after CLOVE_GFX_FRAMES_IN_FLIGHT frames, and a
 * buffer left unwritten survives the rewind (evacuated, not recycled). */
static bool test_ring_reuse(gfx_test *t) {
    return gt_todo(t, "6 frames; buffer X written in frame 1 only, drawn every frame; buffer Y "
                      "rewritten every frame with that frame's colour; stream_alloc quads "
                      "every frame; read each frame: X keeps frame 1's data in frames 4-6 "
                      "(buffer_evacuations >= 1), Y and the stream quads show this frame's; "
                      "ring_grows is 0 after frame 3 with a 1 MiB ring");
}

/* stream_alloc: 256-aligned offsets, valid until end_frame, big requests. */
static bool test_stream_alloc(gfx_test *t) {
    return gt_todo(t, "offsets % CLOVE_GFX_RING_ALIGNMENT == 0; 100 allocations of odd sizes "
                      "draw correct quads; one allocation of 3 MiB (> the first chunk) works "
                      "and grows the ring; NULL outside a frame");
}

/* A texture written after a draw sampled it: the earlier draw keeps the old
 * texels (docs 5.6, goldens `fonts`, `images`). */
static bool test_texture_write_after_use(gfx_test *t) {
    return gt_todo(t, "4x4 blue texture; frame: draw it at A; write a 2x2 white corner; draw at "
                      "B; read: A all blue, B white corner + blue rest (INSTREAM path); also "
                      "a write to a rect not yet used this frame (UPLOAD, no break), a whole "
                      "rewrite of a busy texture twice in a frame (RENAME), a write into a "
                      "canvas right after its pending clear (in-stream, after the clear), "
                      "and the writes.* counters match each case");
}

/* ALPHA8 samples (1, 1, 1, r); LUMINANCE_ALPHA8 samples (l, l, l, a). */
static bool test_texture_formats(gfx_test *t) {
    return gt_todo(t, "ALPHA8 2x1 {0, 128} and LUMINANCE_ALPHA8 2x1 {(64,255), (200,128)}, "
                      "drawn NEAREST with REPLACE onto black: (255,255,255,0) / "
                      "(255,255,255,128) and (64,64,64,255) / (200,200,200,128); again "
                      "with CLOVE_METAL_NO_SWIZZLE=1 (CPU expansion), same bytes; and a "
                      "texture_write into each format");
}

/* Mipmaps: texture_mipmaps after a write; samplers with mip filters. */
static bool test_mipmaps(gfx_test *t) {
    return gt_todo(t, "64x64 checker 1-texel black/white with mipmaps; texture_mipmaps; draw "
                      "it at 4x4 with LINEAR/LINEAR/MIP_LINEAR: grey (~128); without the "
                      "mip filter: not grey; rewrite level 0 white mid-frame after a draw + "
                      "texture_mipmaps: the next draw is white, the earlier one grey");
}

/* Samplers: filter and wrap from texture_sampler, cached. */
static bool test_samplers(gfx_test *t) {
    return gt_todo(t, "2x1 texture {black, white} drawn 4x wider: NEAREST gives a hard edge, "
                      "LINEAR a ramp; REPEAT vs CLAMP with uv 0..2 via textureRect; two "
                      "textures with equal samplers share one MTLSamplerState");
}

/* Frees are deferred: freeing what a queued frame uses is safe. */
static bool test_deferred_free(gfx_test *t) {
    return gt_todo(t, "frame: draw with a texture, a buffer, a canvas and a shader, free all "
                      "four before end_frame; next frames draw fine; stat deferred_pending "
                      "drops to 0 once those frames complete; freeing a shader slot's texture "
                      "makes the slot sample white; target_free of the bound canvas binds "
                      "the screen");
}

const gt_case gt_cases_resources[] = {
    {"buffer_rename", "B", 0, test_buffer_rename},
    {"ring_reuse", "B", 0, test_ring_reuse},
    {"stream_alloc", "B", 0, test_stream_alloc},
    {"texture_write_after_use", "B", 0, test_texture_write_after_use},
    {"texture_formats", "B", 0, test_texture_formats},
    {"mipmaps", "B", 0, test_mipmaps},
    {"samplers", "B", 0, test_samplers},
    {"deferred_free", "B", 0, test_deferred_free},
};
const int gt_cases_resources_count =
    (int)(sizeof gt_cases_resources / sizeof gt_cases_resources[0]);
