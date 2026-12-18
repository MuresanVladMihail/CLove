/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* What the GL and the Metal backends reflect of the same shaders (docs 11):
 * every LOVE_2D shader in a directory that CLOVE_SHADER_DUMP filled
 * (<hash>.vert and .frag, a missing one meaning the default body; .default
 * for a shader of two defaults) is made by both backends, and each uniform
 * GL lists must be in Metal's list with the same type, element count and,
 * for a sampler, slot. Metal may list more: glslang keeps uniforms the GL
 * driver drops as inactive (docs 5.10). macOS only; GL draws into a hidden
 * window that is never shown, Metal in one of its own. A built-in is
 * compared by name only: its declared type is its dialect's.
 *
 *   gfx_reflection_test DIR
 *
 * Prints REFLECTION_OK when every shader agrees. */

#include "../../src/graphics/backend/backend.h"

#include <SDL3/SDL.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const clove_gfx_backend clove_gfx_gl;
extern const clove_gfx_backend clove_gfx_metal;

enum { PATH_BYTES = 1024, MAX_SHADERS = 1024, HASH_CHARS = 8, WIDTH = 64, HEIGHT = 64 };

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = size >= 0 ? malloc((size_t)size + 1) : NULL;
    if (text && fread(text, 1, (size_t)size, f) != (size_t)size) {
        free(text);
        text = NULL;
    }
    if (text) {
        text[size] = 0;
    }
    fclose(f);
    return text;
}

static const clove_gfx_uniform *find(const clove_gfx_reflection *r, const char *name) {
    for (int i = 0; i < r->count; i++) {
        if (strcmp(r->uniforms[i].name, name) == 0) {
            return &r->uniforms[i];
        }
    }
    return NULL;
}

/* 0 when they agree; prints each difference. */
static int compare(const char *hash, const clove_gfx_reflection *gl,
                   const clove_gfx_reflection *metal) {
    int bad = 0;
    for (int i = 0; i < gl->count; i++) {
        const clove_gfx_uniform *g = &gl->uniforms[i];
        const clove_gfx_uniform *m = find(metal, g->name);
        if (!m) {
            printf("  %s: %s: GL reflects it, Metal does not\n", hash, g->name);
            bad++;
            continue;
        }
        /* A built-in's type is its dialect's (GLSL 3.30's textureRect is a
         * mat2, Metal's block member a vec4: docs 5.10); it travels in
         * clove_gfx_builtins on both, so only that it is one is compared. */
        if ((g->flags & CLOVE_GFX_UNIFORM_BUILTIN) && (m->flags & CLOVE_GFX_UNIFORM_BUILTIN)) {
            continue;
        }
        if (g->type != m->type || g->elements != m->elements ||
            (g->type == CLOVE_GFX_UNIFORM_SAMPLER_2D && g->slot != m->slot) ||
            (g->flags & CLOVE_GFX_UNIFORM_BUILTIN) != (m->flags & CLOVE_GFX_UNIFORM_BUILTIN)) {
            printf(
                "  %s: %s: GL type %d x%d slot %d flags %u, Metal type %d x%d slot %d flags %u\n",
                hash, g->name, (int)g->type, g->elements, g->slot, (unsigned)g->flags, (int)m->type,
                m->elements, m->slot, (unsigned)m->flags);
            bad++;
        }
    }
    return bad;
}

static int by_name(const void *a, const void *b) {
    return strcmp((const char *)a, (const char *)b);
}

/* The hashes in dir, each once, sorted. */
static int list_hashes(const char *dir, char (*hashes)[HASH_CHARS + 1]) {
    DIR *d = opendir(dir);
    int n = 0;
    struct dirent *e;
    while (d && (e = readdir(d)) && n < MAX_SHADERS) {
        if (strlen(e->d_name) <= HASH_CHARS || e->d_name[HASH_CHARS] != '.') {
            continue;
        }
        char hash[HASH_CHARS + 1];
        memcpy(hash, e->d_name, HASH_CHARS);
        hash[HASH_CHARS] = 0;
        bool seen = false;
        for (int i = 0; i < n && !seen; i++) {
            seen = strcmp(hashes[i], hash) == 0;
        }
        if (!seen) {
            memcpy(hashes[n++], hash, sizeof(hash));
        }
    }
    if (d) {
        closedir(d);
    }
    qsort(hashes, (size_t)n, sizeof(hashes[0]), by_name);
    return n;
}

static bool start(const clove_gfx_backend *b) {
    const clove_gfx_init_desc desc = {"gfx_reflection_test",   WIDTH, HEIGHT,
                                      CLOVE_GFX_WINDOW_HIDDEN, 0,     0};
    struct SDL_Window *window = NULL;
    if (!b->init(&desc, &window)) {
        printf("reflection: the %s backend does not start\n", b->name);
        return false;
    }
    return true;
}

/* One shader on both backends: the differences, or 1 when only one made
 * it; *compared counts the shaders both made. */
static int compare_shader(const char *dir, const char *hash, int *compared) {
    char path[PATH_BYTES];
    snprintf(path, sizeof(path), "%s/%s.vert", dir, hash);
    char *vertex = read_file(path);
    snprintf(path, sizeof(path), "%s/%s.frag", dir, hash);
    char *fragment = read_file(path);
    const clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_LOVE_2D, vertex, fragment, NULL};
    clove_gfx_reflection rg;
    clove_gfx_reflection rm;
    clove_gfx_shader *g = clove_gfx_gl.shader_new(&desc, &rg, NULL);
    clove_gfx_shader *m = clove_gfx_metal.shader_new(&desc, &rm, NULL);
    int bad = 0;
    if (!g || !m) {
        printf("  %s: GL %s, Metal %s\n", hash, g ? "made it" : "refused it",
               m ? "made it" : "refused it");
        bad = (g != NULL) != (m != NULL);
    } else {
        bad = compare(hash, &rg, &rm);
        (*compared)++;
    }
    if (g) {
        clove_gfx_gl.shader_free(g);
    }
    if (m) {
        clove_gfx_metal.shader_free(m);
    }
    free(vertex);
    free(fragment);
    return bad;
}

int main(int argc, char **argv) {
    static char hashes[MAX_SHADERS][HASH_CHARS + 1];
    if (argc != 2) {
        printf("usage: gfx_reflection_test DIR\n");
        return 2;
    }
    SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
    if (!SDL_Init(SDL_INIT_VIDEO) || !start(&clove_gfx_gl) || !start(&clove_gfx_metal)) {
        return 2;
    }
    int n = list_hashes(argv[1], hashes);
    int bad = 0;
    int compared = 0;
    for (int i = 0; i < n; i++) {
        bad += compare_shader(argv[1], hashes[i], &compared);
    }
    clove_gfx_metal.shutdown();
    clove_gfx_gl.shutdown();
    SDL_Quit();
    printf("reflection: %d shaders compared, %d differences\n", compared, bad);
    if (bad == 0 && compared > 0) {
        printf("REFLECTION_OK\n");
        return 0;
    }
    return 1;
}
