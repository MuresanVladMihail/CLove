/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* tests/gfx_gl in the iOS Simulator: SDL's UIKit entry point calls this
 * main (SDL_main.h renames it). It runs the test driver's own main, built
 * with -Dmain=gfx_gl_main (see build.sh), with its pictures, its output and
 * the backend's log in the app's Documents folder. Then, with
 * GFX_GL_PRESENT_PROBE=1, it runs the present probe below and keeps
 * presenting long enough for run.sh to take the simulator's screenshot.
 *
 * Only for a headless simulator (xcrun simctl boot, never Simulator.app):
 * tests/gfx_gl/ios/run.sh. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "backend.h"

int gfx_gl_main(int argc, char **argv);
extern const clove_gfx_backend clove_gfx_gl;

enum { PATH_LEN = 1024 };

/* The present probe: a 4x MSAA screen, a 64x64 canvas with a depth buffer,
 * and a scissor box on the canvas. */
enum { PROBE_W = 400, PROBE_H = 300, PROBE_MSAA = 4, PROBE_CANVAS = 64, PROBE_BOX = 8 };
/* How long it keeps presenting, for the screenshot. */
enum { PROBE_MS = 8000 };
/* An RGBA8 pixel: its channels, and the blue the probe's clear writes. */
enum { RGBA = 4, R = 0, G = 1, B = 2, A = 3, FULL = 255 };

static const float RED[CLOVE_GFX_VEC4_FLOATS] = {1.0f, 0.0f, 0.0f, 1.0f};
static const float GREEN[CLOVE_GFX_VEC4_FLOATS] = {0.0f, 1.0f, 0.0f, 1.0f};
static const float BLUE[CLOVE_GFX_VEC4_FLOATS] = {0.0f, 0.0f, 1.0f, 1.0f};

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

/* The spike's reference picture travels in the app bundle (run.sh copies it
 * there); the spike case finds it through this variable. */
static void reference(void) {
    char path[PATH_LEN];
    const char *base = SDL_GetBasePath();
    if (base) {
        snprintf(path, sizeof path, "%sreference_gl.png", base);
        SDL_setenv_unsafe("GFX_SPIKE_REFERENCE", path, 1);
    }
}

/* One frame that ends with the canvas bound and the scissor on, as a game
 * may end love_draw. SDL's UIKit swap presents the bound renderbuffer and,
 * with MSAA, resolves from the bound READ framebuffer under the scissor:
 * the backend must hand it the screen, whole. */
static void probe_frame(const clove_gfx_backend *gl, clove_gfx_target *canvas) {
    const clove_gfx_rect box = {0, 0, PROBE_BOX, PROBE_BOX};
    gl->begin_frame();
    gl->set_target(CLOVE_GFX_SCREEN);
    gl->scissor(NULL);
    gl->clear(CLOVE_GFX_CLEAR_COLOR, RED, 1.0f);
    gl->set_target(canvas);
    gl->scissor(&box);
    gl->clear(CLOVE_GFX_CLEAR_COLOR, GREEN, 1.0f);
    gl->end_frame(CLOVE_GFX_PRESENT);
}

/* After a frame that ended with the canvas bound: the next frame's clear,
 * with no set_target(), lands in the canvas (backend.h begin_frame: the
 * bound target persists across frames). */
static bool probe_binding_persists(const clove_gfx_backend *gl, clove_gfx_target *canvas) {
    const clove_gfx_rect whole = {0, 0, PROBE_CANVAS, PROBE_CANVAS};
    const clove_gfx_rect corner = {PROBE_CANVAS - 1, PROBE_CANVAS - 1, 1, 1};
    unsigned char pixel[RGBA] = {0};
    gl->begin_frame();
    gl->scissor(NULL);
    gl->viewport(&whole);
    gl->clear(CLOVE_GFX_CLEAR_COLOR, BLUE, 1.0f);
    gl->end_frame(CLOVE_GFX_PRESENT);
    bool read = gl->read_pixels(canvas, &corner, pixel);
    printf("present probe: the canvas after a frame with no set_target: %d,%d,%d,%d\n", pixel[R],
           pixel[G], pixel[B], pixel[A]);
    return read && pixel[R] == 0 && pixel[G] == 0 && pixel[B] == FULL;
}

/* Prints PRESENT_PROBE_SHOWING, then presents for PROBE_MS: what the
 * screenshot must show is red, the whole screen. */
static int present_probe(void) {
    SDL_Window *window = NULL;
    const clove_gfx_backend *gl = &clove_gfx_gl;
    clove_gfx_init_desc desc = {"gfx_gl present probe", PROBE_W, PROBE_H, 0, PROBE_MSAA, 1};
    if (!SDL_Init(SDL_INIT_VIDEO) || !gl->init(&desc, &window)) {
        printf("present probe: no GL backend: %s\n", SDL_GetError());
        return 1;
    }
    clove_gfx_caps caps;
    gl->caps(&caps);
    printf("present probe: screen samples %d\n", caps.screen_samples);
    clove_gfx_texture_desc colour = {PROBE_CANVAS, PROBE_CANVAS, CLOVE_GFX_FORMAT_RGBA8,
                                     false,        true,         NULL};
    clove_gfx_texture *texture = gl->texture_new(&colour);
    clove_gfx_target *canvas = texture ? gl->target_new(texture, true) : NULL;
    if (!canvas) {
        printf("present probe: no depth canvas\n");
        gl->shutdown();
        SDL_Quit();
        return 1;
    }
    probe_frame(gl, canvas);
    bool persists = probe_binding_persists(gl, canvas);
    printf("present probe: binding persists across frames: %s\n", persists ? "yes" : "NO");
    printf("PRESENT_PROBE_SHOWING\n");
    fflush(stdout);
    Uint64 end = SDL_GetTicks() + PROBE_MS;
    while (SDL_GetTicks() < end) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
        }
        probe_frame(gl, canvas);
    }
    printf("PRESENT_PROBE_DONE\n");
    gl->target_free(canvas);
    gl->texture_free(texture);
    gl->shutdown();
    SDL_Quit();
    return persists ? 0 : 1;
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
    snprintf(log, sizeof log, "%sgfx_gl_test.txt", out);
    snprintf(err, sizeof err, "%sgfx_gl_stderr.txt", out);
    if (!freopen(log, "w", stdout) || !freopen(err, "w", stderr)) {
        return 1;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *probe = getenv("GFX_GL_PRESENT_PROBE");
    int status = 0;
    if (!(probe && strcmp(probe, "only") == 0)) {
        char *args[] = {"gfx_gl_test", "--out", out, NULL};
        status = gfx_gl_main((int)(sizeof args / sizeof args[0]) - 1, args);
        printf("exit status %d\n", status);
    }
    if (probe && (strcmp(probe, "1") == 0 || strcmp(probe, "only") == 0)) {
        int probed = present_probe();
        printf("present probe status %d\n", probed);
        status = status ? status : probed;
    }
    fflush(stdout);
    fflush(stderr);
    return status;
}
