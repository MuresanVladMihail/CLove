/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "platform.h"

#include <stdio.h>

#include "../include/utils.h"
#include "../3rdparty/SDL3/include/SDL3/SDL.h"

#ifdef CLOVE_IOS
#include <unistd.h>

/* The folder inside the .app that holds main.fh. CMake copies the game named
 * by CLOVE_IOS_GAME_DIR there (platform/ios/demo by default). */
#define CLOVE_IOS_GAME_FOLDER "game"
#endif

void platform_init(int argc, char **argv) {
    (void) argc;
    (void) argv;
#ifdef CLOVE_IOS
    /* Must be set before the window exists. Info.plist says the same; the
     * hint is what SDL's view controller actually asks. */
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    /* The app bundle is read-only and the process starts in "/". A game is
     * written to be run from its own directory, so go there. */
    const char *base = SDL_GetBasePath();   /* "<...>/Name.app/", owned by SDL */
    if (base) {
        /* CLOVE_IOS_GAME=<subdir> runs game/<subdir>/main.fh instead, so one
         * app can carry many small games -- the engine's tests, say -- and a
         * launch picks one (SIMCTL_CHILD_CLOVE_IOS_GAME=test_window). */
        const char *sub = SDL_getenv("CLOVE_IOS_GAME");
        char path[4096];
        if (sub && *sub) {
            snprintf(path, sizeof(path), "%s%s/%s", base, CLOVE_IOS_GAME_FOLDER, sub);
        } else {
            snprintf(path, sizeof(path), "%s%s", base, CLOVE_IOS_GAME_FOLDER);
        }
        if (chdir(path) != 0) {
            clove_error("Error: no game in the app bundle (%s)\n", path);
        }
    } else {
        clove_error("Error: SDL_GetBasePath(): %s\n", SDL_GetError());
    }
#endif
}
