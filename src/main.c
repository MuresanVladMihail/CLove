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

/* On iOS the process has to enter UIApplicationMain before anything can draw.
 * SDL_main.h does that: it renames the main() below to SDL_main() and supplies
 * the real main(), which starts UIKit and then calls SDL_main() from inside
 * the app's launch callback. The game loop then runs there as usual; SDL
 * keeps UIKit alive by spinning the run loop in SDL_PollEvent(). Desktop
 * builds keep a plain main() and never include it. */
#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#include <stdlib.h>
#include <SDL3/SDL_main.h>
#define CLOVE_MAIN_EXITS 1
#endif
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

/* What main() hands back. On iOS that is the end of the process: SDL3 calls
 * main() from inside UIKit's launch callback and, when it returns, keeps the
 * app running with nothing in it (its own exit() is commented out, so an app
 * can set up in main and live on in the run loop). For CLove the game is
 * over by then -- love.event.quit(), or an error after its screen -- and the
 * window is gone, so a live app would be a black screen the player has to
 * swipe away, and a test on the Simulator could never tell that it ended.
 * So the process ends here, with the game's exit code. A shipped iOS game
 * must not offer a way to quit (App Review), which leaves this to tests and
 * to errors. Desktop: a plain return, as always. */
static int finish(int code) {
#ifdef CLOVE_MAIN_EXITS
    fflush(stdout);
    fflush(stderr);
    exit(code);
#endif
    return code;
}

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
        return finish(0);
    }
    return finish(fh_main_activity_load(argc, argv));
#elif defined(USE_LUA)
    lua_main_activity_load(argc, argv);
    return finish(0);
#elif defined(USE_FH)
    return finish(fh_main_activity_load(argc, argv));
#else
    (void) argc;
    (void) argv;
    return 0;
#endif
}
