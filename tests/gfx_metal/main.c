/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* gfx_metal_test: the backend-agnostic cases of tests/gfx_cases run against
 * the Metal backend, clove_gfx_metal (src/graphics/backend/metal/
 * metal_backend.m).
 *
 *   gfx_metal_test [--out DIR] [--list] [name ...]
 *
 * macOS, windowless (no SDL video, no window, nothing on screen): run it
 * through tests/gfx_metal/run.sh, with the Metal debug layer logging instead
 * of aborting. The iOS Simulator through tests/gfx_metal/ios/ (headless,
 * never with Metal validation). The last line is GFX_METAL_TEST_OK when
 * every case that ran passed. */

/* setenv() (POSIX). */
#define _POSIX_C_SOURCE 200112L

#include "harness.h"

#include <stdlib.h>

extern const clove_gfx_backend clove_gfx_metal;
int64_t clove_gfx_metal_stat(const char *name);

/* The Metal backend as the cases see it: its counters; it starts without a
 * window, with a test layer to present into and a switch to drop a frame;
 * it takes app events; it has a frame ring and a pipeline cache;
 * gl_FragCoord counts from the top of its screen; and a link GL would only
 * warn about is refused. In a hidden run it filters anisotropically and
 * does not pace at present. */
static const gt_backend METAL_BACKEND = {
    &clove_gfx_metal,
    "metal",
    clove_gfx_metal_stat,
    GT_TRAIT_WINDOWLESS | GT_TRAIT_TEST_LAYER | GT_TRAIT_TEST_DROP_FRAME | GT_TRAIT_APP_EVENTS |
        GT_TRAIT_RING | GT_TRAIT_PIPELINE_CACHE | GT_TRAIT_FRAGCOORD_TOP | GT_TRAIT_STRICT_LINK,
    CLOVE_GFX_CAP_ANISOTROPY,
    CLOVE_GFX_CAP_PRESENT_PACES,
    "GFX_METAL_TEST_OK",
    "GFX_METAL_TEST_FAIL",
};

/* The backend starts windowless only when its own tests ask for it; the iOS
 * driver (ios/main_ios.c) runs this main too. */
int main(int argc, char **argv) {
    setenv("CLOVE_METAL_TEST_WINDOWLESS", "1", 1);
    return gt_main(argc, argv, &METAL_BACKEND);
}
