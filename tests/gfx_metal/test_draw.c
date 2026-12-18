/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* Pipeline, shader and draw cases: worker C (metal_state.m, metal_shader.m,
 * metal_draw.m). */
#include "harness.h"

/* The seven blend modes and the initial state, each over a known
 * background, with the factors of docs 5.9 computed on the CPU. */
static bool test_blend_modes(gfx_test *t) {
    return gt_todo(t, "background (0.2,0.4,0.6,0.8) by clear; per mode a rect of "
                      "(0.8,0.6,0.4,0.5): probe = the 5.9 formula (rounding +-1), alpha "
                      "too; first a rect before any blend() call: alpha uses SRC_ALPHA / "
                      "ONE_MINUS_SRC_ALPHA (initial state), then blend(ALPHA) changes it");
}

/* Clears with a scissor and a colour mask, mid-pass, on the screen and on a
 * canvas: only inside the box, only the masked channels (docs 5.8). */
static bool test_clear_scissor_mask(gfx_test *t) {
    return gt_todo(t, "screen: clear red (load action), draw a rect, scissor {10,10,20,20} + "
                      "clear green (quad), mask (r=0,g=1,b=1,a=1) + clear (0,0,1,1) "
                      "unscissored: probes in/out of the box and per channel; a scissored "
                      "clear before any draw is a quad, not a load (clear_quads/loads); "
                      "the same on a 64x64 canvas with its own top-left box; an empty box "
                      "clears nothing; a box partly outside is clipped");
}

/* A depth-only clear mid-pass with depth test on, as the 3D layer does
 * (render.c view_begin and LAYER_TOOL). */
static bool test_depth_clear_mid_pass(gfx_test *t) {
    return gt_todo(t, "depth(true,true,LESS); clear DEPTH 1.0; rect A z near (custom projection "
                      "z) red; rect B behind it blue: hidden; clear DEPTH only (colour kept, "
                      "breaks 0); rect B again: now visible; depth writes off + clear DEPTH "
                      "does nothing (glDepthMask); a canvas without depth ignores it");
}

/* Points and lines: one pixel each, with every vertex function writing the
 * point size (docs 5.5). */
static bool test_points_lines(gfx_test *t) {
    return gt_todo(t, "POINTS at pixel centres (10.5,10.5) .. : exactly those pixels lit; "
                      "LINES and LINE_STRIP horizontal at y=20.5 from x=10 to 50: row 20 lit, "
                      "rows 19 and 21 not; no validation error (topology unspecified)");
}

/* Vertex colours are floats and above 1.0 reach the shader (docs 5.4,
 * golden shader_hdr). */
static bool test_vertex_color_hdr(gfx_test *t) {
    return gt_todo(t, "effect decodes n = floor(c.r * 0.5 + 0.25) and outputs n / 255; vertex "
                      "red 0.8 + 2 * 85: probe red 85");
}

/* User uniforms: send, persist across draws and frames, re-upload only when
 * dirty; extra sampler slots by name (docs 5.10). */
static bool test_shader_uniforms(gfx_test *t) {
    return gt_todo(t, "shader with extern float amount; extern vec2 off; extern Image other; "
                      "extern int k; mat2/mat3/float[3] uniforms: reflection sorted, offsets, "
                      "slots (tex 0, other 1), BUILTIN flags; draw with amount 0.5 then 1.0 "
                      "in one frame: both draws right; next frame unchanged value still "
                      "right; int 16777217 arrives exact; shader_texture slot 1");
}

/* The pipeline cache: prebuilt states, no build on the first draw. */
static bool test_pipeline_cache(gfx_test *t) {
    return gt_todo(t, "after shader_new: pipelines_built covers 16 prebuilt; a frame with every "
                      "blend on screen and canvas builds none; a colour mask or a depth "
                      "canvas builds one each, once; a failing build is logged once");
}

/* gl_FragCoord is recorded, not emulated: on Metal its y counts from the top
 * of the screen and of a canvas. */
static bool test_fragcoord(gfx_test *t) {
    return gt_todo(t, "effect returns vec4(gl_FragCoord.y / 320.0); screen row 0 reads ~0 on "
                      "Metal (GL: ~255); a canvas row 0 reads ~0 (as GL); the result is "
                      "printed so SKILLS.md can quote it");
}

const gt_case gt_cases_draw[] = {
    {"blend_modes", "C", 0, test_blend_modes},
    {"clear_scissor_mask", "C", 0, test_clear_scissor_mask},
    {"depth_clear_mid_pass", "C", 0, test_depth_clear_mid_pass},
    {"points_lines", "C", 0, test_points_lines},
    {"vertex_color_hdr", "C", 0, test_vertex_color_hdr},
    {"shader_uniforms", "C", 0, test_shader_uniforms},
    {"pipeline_cache", "C", 0, test_pipeline_cache},
    {"fragcoord", "C", 0, test_fragcoord},
};
const int gt_cases_draw_count = (int)(sizeof gt_cases_draw / sizeof gt_cases_draw[0]);
