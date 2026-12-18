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
/* Before SDL makes the window. */
static void ios_setHints(void) {
    /* Must be set before the window exists. Info.plist says the same; the
     * hint is what SDL's view controller actually asks. */
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    /* No audio category here: SDL's default on iOS is the one a game wants,
     * Playback mixed with other audio (which it ducks), so the game is heard
     * with Silent mode on and the player's own music plays on underneath,
     * lowered. config.fh's c.audio_category can choose another
     * (platform_setAudioCategory), and the device opens after config.fh for
     * that. It used to be "ambient", which Silent mode mutes: on a phone in
     * Silent mode a game made no sound at all. Interruptions (a call, an
     * alarm) are handled by SDL's CoreAudio backend: it pauses the device
     * and restarts it afterwards. */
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

/* Each name config.fh's c.audio_category may take, and the value of
 * SDL_HINT_AUDIO_CATEGORY it stands for (SDL_coreaudio.m, UpdateAudioSession).
 * NULL: no hint, SDL's own session: Playback, mix with others, duck others.
 *
 * No Playback that stops other audio: SDL's "playback" asks for Playback
 * with duck-others alone, and iOS adds mix-with-others to duck-others, so
 * the session comes out the same as with no hint at all (read back in the
 * iOS 26 simulator). Only SoloAmbient stops other audio, and Silent mode
 * mutes it. */
static const struct {
    const char *name;
    const char *hint;
} audio_categories[] = {
    {"mix", NULL},
    {"ambient", "ambient"},
    {"soloambient", "AVAudioSessionCategorySoloAmbient"},
};

bool platform_setAudioCategory(const char *name) {
    for (size_t i = 0; i < SDL_arraysize(audio_categories); i++) {
        if (SDL_strcmp(name, audio_categories[i].name) != 0) {
            continue;
        }
#ifdef CLOVE_IOS
        /* Normal priority: an SDL_AUDIO_CATEGORY environment variable wins,
         * which is how a test or a developer overrides a game's choice. */
        if (audio_categories[i].hint) {
            SDL_SetHint(SDL_HINT_AUDIO_CATEGORY, audio_categories[i].hint);
        } else {
            SDL_ResetHint(SDL_HINT_AUDIO_CATEGORY);
        }
#endif
        return true;
    }
    return false;
}

void platform_reportAudio(void) {
#ifdef CLOVE_IOS
    char session[256];
    platform_iosAudioSession(session, sizeof(session));
    /* With another audio driver (SDL_AUDIO_DRIVER=dummy) SDL never sets the
     * session up, and what it says is iOS's default, not the game's. */
    const char *driver = SDL_GetCurrentAudioDriver();
    if (driver && SDL_strcmp(driver, "coreaudio") == 0) {
        printf("CLove audio: iOS session %s\n", session);
    } else {
        printf("CLove audio: iOS session %s (audio driver %s: SDL did not set it up)\n", session,
               driver ? driver : "none");
    }
#endif
}
