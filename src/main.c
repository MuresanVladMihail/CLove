/*
#   clove
#
#   Copyright (C) 2015-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include <stdio.h>
#include <string.h>

#ifdef EMSCRIPTEN
# include <emscripten.h>
#endif

#ifdef USE_LUA
#include "include/lua_mainactivity.h"
#endif
#ifdef USE_FH
#include "include/fh_mainactivity.h"
#endif

#if defined(USE_LUA) && defined(USE_FH)
static int file_exists(char const *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return 0;
    }
    fclose(f);
    return 1;
}

static int ends_with(char const *s, char const *suffix) {
    size_t ls = strlen(s), lx = strlen(suffix);
    return ls >= lx && strcmp(s + ls - lx, suffix) == 0;
}
#endif

#if defined(__APPLE__) && defined(CLOVE_3D)
#include <SDL3/SDL.h>
#include <unistd.h>
#endif

#include "include/graphics.h"

/* CLOVE_HIDDEN=1 runs a game with nothing on screen; unset, empty or 0 shows
 * it as usual. CLOVE_HIDDEN=offscreen is hidden too, and draws offscreen even
 * where the window's own framebuffer would do. See graphics_setHidden(). */
static void hide_if_asked(void) {
    const char *value = SDL_getenv("CLOVE_HIDDEN");
    bool hidden = value && value[0] != '\0' && strcmp(value, "0") != 0;
    graphics_setHidden(hidden, hidden && strcmp(value, "offscreen") == 0);
}

int main(int argc, char *argv[]) {
    // Before anything starts SDL, which reads the hints this sets as it starts.
    hide_if_asked();
#if defined(__APPLE__) && defined(CLOVE_3D)
    // Finder launches bundles outside the game directory. Leave ordinary CLI
    // use alone: FH and PhysFS both resolve game files relative to cwd.
    const char *resources = SDL_GetBasePath();
    const char suffix[] = ".app/Contents/Resources/";
    size_t n = resources ? strlen(resources) : 0;
    if (n >= sizeof(suffix)-1 && strcmp(resources + n - (sizeof(suffix)-1), suffix) == 0) {
        if (chdir(resources) != 0) return 1;
    }
#endif
#if defined(USE_LUA) && defined(USE_FH)
    /* Both backends are compiled in, so this has to pick one. It used to run
     * the Lua activity to completion and then start the FH one as well, which
     * reported "can't open 'main.fh'" and returned 1 -- so a dual-backend
     * build always failed, however well the game had just run. */
    int wantLua = 0;

    if (argc > 1 && argv[1] != NULL) {
        wantLua = ends_with(argv[1], ".clove.tar") || ends_with(argv[1], ".lua");
    } else if (!file_exists("main.fh") && file_exists("main.lua")) {
        wantLua = 1;
    }

    if (wantLua) {
        lua_main_activity_load(argc, argv);
        return 0;
    }
    return fh_main_activity_load(argc, argv);
#elif defined(USE_LUA)
    lua_main_activity_load(argc, argv);
    return 0;
#elif defined(USE_FH)
    return fh_main_activity_load(argc, argv);
#else
    (void) argc;
    (void) argv;
    return 0;
#endif
}
