/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* The graphics backends' registry (docs/GRAPHICS_BACKEND.md §3): the
 * members this build has, in the order they are tried, and the one that
 * started. The only file that names the members; shared code calls
 * clove_gfx->fn(...) and never asks which backend runs.
 *
 * CLOVE_GFX=<name> tries only that member, with no fallback, so a test that
 * asks for Metal never silently runs GL. Without it, members are tried in
 * order and the first whose init() succeeds is kept; init() returning false
 * leaves nothing behind and logs why. */
#include "backend.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CLOVE_GFX_METAL
extern const clove_gfx_backend clove_gfx_metal;
#endif
#ifdef CLOVE_GFX_GL
extern const clove_gfx_backend clove_gfx_gl;
#endif

/* tests/gfx_backend/registry.c brings members of its own. */
#ifndef CLOVE_GFX_REGISTRY
/* Ends with NULL, which also keeps the array non-empty in a build with no
 * backend at all. */
static const clove_gfx_backend *const registry[] = {
#ifdef CLOVE_GFX_METAL
    &clove_gfx_metal,
#endif
#ifdef CLOVE_GFX_GL
    &clove_gfx_gl,
#endif
    NULL};
#define CLOVE_GFX_REGISTRY registry
#endif

const clove_gfx_backend *clove_gfx;

/* CLOVE_GFX, or NULL when it is unset or empty. getenv, not SDL_getenv: SDL
 * keeps a copy of the environment taken at its start. */
static const char *wanted_backend(void) {
    const char *want = getenv("CLOVE_GFX");
    return want && want[0] ? want : NULL;
}

static bool built_in(const char *name) {
    for (const clove_gfx_backend *const *member = CLOVE_GFX_REGISTRY; *member; member++) {
        if (strcmp((*member)->name, name) == 0) {
            return true;
        }
    }
    return false;
}

/* "CLOVE_GFX=vulkan is not built in; this build has: metal gl". */
static void print_unknown(const char *want) {
    printf("graphics: CLOVE_GFX=%s is not built in; this build has:", want);
    for (const clove_gfx_backend *const *member = CLOVE_GFX_REGISTRY; *member; member++) {
        printf(" %s", (*member)->name);
    }
    printf("\n");
}

bool clove_gfx_start(const clove_gfx_init_desc *desc, struct SDL_Window **window) {
    const char *want = wanted_backend();
    if (clove_gfx) {
        printf("graphics: the %s backend is running already\n", clove_gfx->name);
        return false;
    }
    if (want && !built_in(want)) {
        print_unknown(want);
        return false;
    }
    for (const clove_gfx_backend *const *member = CLOVE_GFX_REGISTRY; *member; member++) {
        if (want && strcmp((*member)->name, want) != 0) {
            continue;
        }
        if ((*member)->init(desc, window)) {
            clove_gfx = *member;
            printf("graphics: %s backend\n", clove_gfx->name);
            return true;
        }
        printf("graphics: the %s backend cannot run here%s\n", (*member)->name,
               want ? " (CLOVE_GFX asks for it)" : "");
    }
    printf("graphics: no graphics backend could start\n");
    return false;
}

void clove_gfx_stop(void) {
    if (clove_gfx) {
        clove_gfx->shutdown();
        clove_gfx = NULL;
    }
}
