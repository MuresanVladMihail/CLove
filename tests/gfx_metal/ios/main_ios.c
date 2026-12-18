/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* tests/gfx_metal in the iOS Simulator: SDL's UIKit entry point calls this
 * main (SDL_main.h renames it), which runs the test driver's own main --
 * built with -Dmain=gfx_metal_main, see build.sh -- with its pictures, its
 * output and the backend's log in the app's Documents folder. The driver
 * never starts SDL's video, so the backend runs windowless, as on macOS:
 * the driver's main sets CLOVE_METAL_TEST_WINDOWLESS=1, which allows it.
 *
 *   tests/gfx_metal/ios/build.sh <build-dir> <deps>     (GfxMetalTest.app)
 *   tests/gfx_metal/ios/run.sh --device UDID --app <build-dir>/GfxMetalTest.app
 *
 * The cases are tests/gfx_cases', with tests/gfx_metal/main.c's profile. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <stdio.h>
#include <stdlib.h>

int gfx_metal_main(int argc, char **argv);

enum { PATH_LEN = 1024 };

/* The app's Documents folder, with a trailing slash. */
static bool documents(char *path, size_t size) {
    const char *folder = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    const char *home = getenv("HOME");
    if (folder) {
        snprintf(path, size, "%s", folder);
    } else if (home) {
        snprintf(path, size, "%s/Documents/", home);
    }
    return folder || home;
}

/* The spike's reference picture travels in the app bundle (ios-pack.sh
 * copies it there); the spike case finds it through this variable. */
static void reference(void) {
    char path[PATH_LEN];
    const char *base = SDL_GetBasePath();
    if (base) {
        snprintf(path, sizeof path, "%sreference_gl.png", base);
        SDL_setenv_unsafe("GFX_SPIKE_REFERENCE", path, 1);
    }
}

int main(int argc, char *argv[]) {
    char out[PATH_LEN];
    char log[PATH_LEN];
    char err[PATH_LEN];
    (void)argc;
    (void)argv;
    if (!documents(out, sizeof out)) {
        return 1;
    }
    reference();
    bool fits = snprintf(log, sizeof log, "%sgfx_metal_test.txt", out) < (int)sizeof log &&
                snprintf(err, sizeof err, "%sgfx_metal_stderr.txt", out) < (int)sizeof err;
    if (!fits || !freopen(log, "w", stdout) || !freopen(err, "w", stderr)) {
        return 1;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    char *args[] = {"gfx_metal_test", "--out", out, NULL};
    int status = gfx_metal_main((int)(sizeof args / sizeof args[0]) - 1, args);
    printf("exit status %d\n", status);
    fflush(stdout);
    fflush(stderr);
    return status;
}
