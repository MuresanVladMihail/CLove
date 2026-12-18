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

#ifdef CLOVE_IOS
/* Before SDL makes the window and opens the audio device. */
static void ios_setHints(void) {
    /* Must be set before the window exists. Info.plist says the same; the
     * hint is what SDL's view controller actually asks. */
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    /* The audio session, before the audio device opens (audio_init). SDL's
     * default on iOS is Playback + mix-with-others, which plays through the
     * silent switch. A game is "ambient": the ring/silent switch and the
     * screen lock mute it, and the music the player already has on keeps
     * playing underneath. An environment variable still wins (SDL_SetHint
     * has normal priority), e.g. SIMCTL_CHILD_SDL_AUDIO_CATEGORY=playback.
     * Interruptions (a call, an alarm) are handled by SDL's CoreAudio
     * backend: it pauses the device and restarts it afterwards. */
    SDL_SetHint(SDL_HINT_AUDIO_CATEGORY, "ambient");
}

/* The app bundle is read-only and the process starts in "/". A game is
 * written to be run from its own directory, so go there. */
static void ios_enterGame(void) {
    enum { PATH_SIZE = 4096 };
    const char *base = SDL_GetBasePath(); /* "<...>/Name.app/", owned by SDL */
    if (!base) {
        clove_error("Error: SDL_GetBasePath(): %s\n", SDL_GetError());
        return;
    }
    /* CLOVE_IOS_GAME=<subdir> runs game/<subdir>/main.fh instead, so one app
     * can carry many small games -- the engine's tests, say -- and a launch
     * picks one (SIMCTL_CHILD_CLOVE_IOS_GAME=test_window). */
    const char *sub = SDL_getenv("CLOVE_IOS_GAME");
    char path[PATH_SIZE];
    if (sub && *sub) {
        snprintf(path, sizeof(path), "%s%s/%s", base, CLOVE_IOS_GAME_FOLDER, sub);
    } else {
        snprintf(path, sizeof(path), "%s%s", base, CLOVE_IOS_GAME_FOLDER);
    }
    if (chdir(path) != 0) {
        clove_error("Error: no game in the app bundle (%s)\n", path);
    }
}
#endif

void platform_init(int argc, char **argv) {
    (void)argc;
    (void)argv;
#ifdef CLOVE_IOS
    /* The console is how a test on the Simulator learns anything (the exit
     * code is not visible), and `simctl launch --stdout=<file>` makes stdout
     * a file, which C buffers in blocks: println() output would sit in the
     * buffer until exit, and be lost if the app is killed. Line by line, as
     * on a terminal. */
    setvbuf(stdout, NULL, _IOLBF, 0);
    ios_setHints();
    ios_enterGame();
#endif
}
