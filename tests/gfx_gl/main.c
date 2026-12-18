/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* gfx_gl_test: the backend-agnostic cases of tests/gfx_cases run against
 * the GL backend, clove_gfx_gl (src/graphics/backend/gl/gl_backend.c).
 *
 *   gfx_gl_test [--out DIR] [--list] [name ...]
 *
 * Linux only, under Xvfb with Mesa llvmpipe, in Docker off Linux:
 * tests/gfx_gl/run.sh builds and runs it there. It never runs on a Mac,
 * where a GL window would show. The last line is GFX_GL_TEST_OK when every
 * case that ran passed. */
#include "harness.h"

extern const clove_gfx_backend clove_gfx_gl;

/* The GL backend as the cases see it: no counters (every counter check is
 * skipped), no trait (it needs a window for its context, and gl_FragCoord
 * counts from the bottom of its screen). In a hidden run desktop GL
 * honours the LOD bias and does not pace at present (its swap interval is
 * 0 there: shared code paces it), and draws wide lines itself. */
static const gt_backend GL_BACKEND = {
    &clove_gfx_gl,
    "gl",
    NULL,
    0,
    CLOVE_GFX_CAP_LOD_BIAS,
    CLOVE_GFX_CAP_PRESENT_PACES | CLOVE_GFX_CAP_WIDE_LINES_AS_TRIANGLES,
    "GFX_GL_TEST_OK",
    "GFX_GL_TEST_FAIL",
};

int main(int argc, char **argv) { return gt_main(argc, argv, &GL_BACKEND); }
