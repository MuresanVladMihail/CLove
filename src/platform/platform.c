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

/* Room for all four of SDL_HINT_ORIENTATIONS' names. */
enum { ORIENTATIONS_SIZE = 128 };
#endif

#ifdef CLOVE_IOS
/* Before SDL makes the window. */
static void ios_setHints(void) {
    /* Must be set before the window exists, which SDL makes tall or wide by
     * it. What the app was built to allow (build_ios.sh --orientation);
     * config.fh's c.orientation may narrow it later. */
    char orientations[ORIENTATIONS_SIZE];
    platform_iosPlistOrientations(orientations, sizeof(orientations));
    SDL_SetHint(SDL_HINT_ORIENTATIONS, orientations);

    /* The audio session config.fh does not choose: "mix", Playback mixed
     * with other audio, so the game is heard with Silent mode on and the
     * player's own music plays on underneath at its own volume. config.fh's
     * c.audio_category can choose another (platform_setAudioCategory), and
     * the device opens after config.fh for that. It used to be "ambient",
     * which Silent mode mutes: on a phone in Silent mode a game made no
     * sound at all. Interruptions (a call, an alarm) are handled by SDL's
     * CoreAudio backend: it pauses the device and restarts it afterwards. */
    platform_setAudioCategory("mix");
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

/* Each name config.fh's c.orientation may take, as SDL_HINT_ORIENTATIONS. SDL
 * leaves PortraitUpsideDown out on an iPhone. */
static const struct {
    const char *name;
    const char *hint;
} orientations[] = {
    {"landscape", "LandscapeLeft LandscapeRight"},
    {"portrait", "Portrait PortraitUpsideDown"},
    {"any", "LandscapeLeft LandscapeRight Portrait PortraitUpsideDown"},
};

#ifdef CLOVE_IOS
/* An app can only narrow what its Info.plist allows. */
static void ios_checkOrientation(const char *name) {
    char allowed[ORIENTATIONS_SIZE];
    platform_iosPlistOrientations(allowed, sizeof(allowed));
    bool landscape = SDL_strstr(allowed, "Landscape") != NULL;
    bool portrait = SDL_strstr(allowed, "Portrait") != NULL;
    bool wants_landscape = SDL_strcmp(name, "portrait") != 0;
    bool wants_portrait = SDL_strcmp(name, "landscape") != 0;
    if ((wants_landscape && !landscape) || (wants_portrait && !portrait)) {
        printf("CLove: c.orientation is \"%s\", but the app's Info.plist allows only %s "
               "(build_ios.sh --orientation)\n",
               name, allowed);
    }
}
#endif

bool platform_setOrientation(const char *name) {
    for (size_t i = 0; i < SDL_arraysize(orientations); i++) {
        if (SDL_strcmp(name, orientations[i].name) != 0) {
            continue;
        }
#ifdef CLOVE_IOS
        ios_checkOrientation(name);
        SDL_SetHint(SDL_HINT_ORIENTATIONS, orientations[i].hint);
        platform_iosOrientationsChanged();
#endif
        return true;
    }
    return false;
}

/* Each name config.fh's c.audio_category may take: the value of
 * SDL_HINT_AUDIO_CATEGORY the audio device opens with (SDL_coreaudio.m,
 * UpdateAudioSession), and whether CLove then makes the session Playback.
 *
 * SDL cannot set up a Playback session that leaves the player's music at
 * its own volume: it adds duck-others to every Playback session, and iOS
 * lowers the music for as long as the session is active, which is the whole
 * game (the device opens at start and closes at quit). Only deactivating the
 * session undoes that. So "mix" and "solo" open the device with the category
 * that treats other audio the way they want and ducks nothing: Ambient
 * mixes, SoloAmbient stops other audio. Right after the device opens,
 * platform_audioOpened() makes the active session Playback with the same
 * options, which Silent mode does not mute. SDL sets the session again only
 * when a device opens or closes, so that holds for the run. With an
 * SDL_AUDIO_CATEGORY environment variable, SDL's session stays as it is. */
static const struct {
    const char *name;
    const char *hint;
    bool playback;
} audio_categories[] = {
    {"mix", "ambient", true},
    {"solo", "AVAudioSessionCategorySoloAmbient", true},
    {"ambient", "ambient", false},
    {"soloambient", "AVAudioSessionCategorySoloAmbient", false},
};

#ifdef CLOVE_IOS
/* The chosen entry's playback flag: "mix" until config.fh says otherwise. */
static bool audio_playback;
#endif

bool platform_setAudioCategory(const char *name) {
    for (size_t i = 0; i < SDL_arraysize(audio_categories); i++) {
        if (SDL_strcmp(name, audio_categories[i].name) != 0) {
            continue;
        }
#ifdef CLOVE_IOS
        /* Normal priority: an SDL_AUDIO_CATEGORY environment variable wins,
         * which is how a test or a developer overrides a game's choice. */
        SDL_SetHint(SDL_HINT_AUDIO_CATEGORY, audio_categories[i].hint);
        audio_playback = audio_categories[i].playback;
#endif
        return true;
    }
    return false;
}

void platform_audioOpened(bool device_open) {
#ifdef CLOVE_IOS
    /* With another audio driver (SDL_AUDIO_DRIVER=dummy) SDL never sets the
     * session up, and what it says is iOS's default, not the game's. */
    const char *driver = SDL_GetCurrentAudioDriver();
    bool coreaudio = driver && SDL_strcmp(driver, "coreaudio") == 0;
    if (audio_playback && device_open && coreaudio && !SDL_getenv(SDL_HINT_AUDIO_CATEGORY)) {
        platform_iosAudioSessionToPlayback();
    }

    char session[256];
    platform_iosAudioSession(session, sizeof(session));
    if (coreaudio) {
        printf("CLove audio: iOS session %s\n", session);
    } else {
        printf("CLove audio: iOS session %s (audio driver %s: SDL did not set it up)\n", session,
               driver ? driver : "none");
    }
#else
    (void)device_open;
#endif
}
