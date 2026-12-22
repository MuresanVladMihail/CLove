/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

/* The video encoder (src/platform/video_encoder.h) fed from the Metal backend,
 * which clove itself does not use yet: the frames of tests/video/main.fh's
 * "click" case, drawn with clears and read back from a canvas, and the click
 * as made-up samples. tests/video/check.m reads the file. Windowless.
 *
 *   video_metal_test FILE       320 x 480, 30 frames
 *   video_metal_test --measure  the read-back of a 1080 x 1920 canvas
 */

/* setenv() (POSIX). */
#define _POSIX_C_SOURCE 200112L

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/3rdparty/SDL3/include/SDL3/SDL.h"
#include "../../src/platform/video_encoder.h"
#include "backend.h"

extern const clove_gfx_backend clove_gfx_metal;

enum {
    FPS = 30,
    FRAMES = 30,
    FLASH = 15,
    RATE = 48000,
    CHANNELS = 2,
    RGBA = 4,
    CLICK_FRAMES = RATE / 50,
    WIDTH = 320,
    HEIGHT = 480,
    PHONE_WIDTH = 1080, /* what --measure reads back */
    PHONE_HEIGHT = 1920,
    BAND = 4, /* the band on top is a quarter of the picture */
};

typedef struct {
    int width, height;
    clove_gfx_texture *color;
    clove_gfx_target *target;
    unsigned char *pixels;
} Canvas;

static bool canvas_new(Canvas *c, int width, int height) {
    const clove_gfx_texture_desc desc = {width, height, CLOVE_GFX_FORMAT_RGBA8, false, true, NULL};
    c->width = width;
    c->height = height;
    c->pixels = malloc((size_t)width * height * RGBA);
    c->color = clove_gfx_metal.texture_new(&desc);
    c->target = c->color ? clove_gfx_metal.target_new(c->color, false) : NULL;
    return c->pixels && c->target;
}

static void canvas_free(Canvas *c) {
    clove_gfx_metal.target_free(c->target);
    clove_gfx_metal.texture_free(c->color);
    free(c->pixels);
}

static bool draw_and_read(Canvas *c, int frame) {
    static const float red[] = {1, 0, 0, 1};
    static const float white[] = {1, 1, 1, 1};
    static const float green[] = {0, 1, 0, 1};
    static const float blue[] = {0, 0, 1, 1};
    const clove_gfx_rect all = {0, 0, c->width, c->height};
    const clove_gfx_rect top = {0, 0, c->width, c->height / BAND};
    const float *later = frame == FLASH ? white : green;
    clove_gfx_metal.begin_frame();
    clove_gfx_metal.set_target(c->target);
    clove_gfx_metal.scissor(NULL);
    clove_gfx_metal.clear(CLOVE_GFX_CLEAR_COLOR, frame < FLASH ? red : later, 1);
    clove_gfx_metal.scissor(&top);
    clove_gfx_metal.clear(CLOVE_GFX_CLEAR_COLOR, blue, 1);
    clove_gfx_metal.scissor(NULL);
    const bool read = clove_gfx_metal.read_pixels(c->target, &all, c->pixels);
    clove_gfx_metal.end_frame(CLOVE_GFX_OFFSCREEN);
    return read;
}

static void click(float *samples, int count) {
    const float volume = 0.8f;
    const double hertz = 2000;
    for (int i = 0; i < count * CHANNELS; i++) {
        const int at = i / CHANNELS;
        samples[i] = at < CLICK_FRAMES ? volume * (float)cos(2 * SDL_PI_D * hertz * at / RATE) : 0;
    }
}

static bool write_video(const char *path, Canvas *c) {
    const video_Settings settings = {c->width, c->height, FPS, 1000000};
    char error[VIDEO_ERROR_SIZE] = "";
    float samples[RATE / FPS * CHANNELS];
    video_Encoder *encoder = video_encoderOpen(path, &settings, RATE, error);
    if (!encoder) {
        printf("open: %s\n", error);
        return false;
    }
    bool ok = true;
    for (int i = 0; ok && i < FRAMES; i++) {
        memset(samples, 0, sizeof samples);
        if (i == FLASH) {
            click(samples, RATE / FPS);
        }
        ok = draw_and_read(c, i) && video_encoderAdd(encoder, c->pixels, samples, RATE / FPS);
    }
    video_encoderFinish(encoder);
    while (video_encoderState(encoder) == VIDEO_ENCODER_FINISHING) {
        SDL_Delay(1);
    }
    ok = ok && video_encoderState(encoder) == VIDEO_ENCODER_FINISHED;
    if (!ok) {
        printf("write: %s\n", video_encoderError(encoder));
    }
    video_encoderClose(encoder);
    return ok;
}

static bool measure(Canvas *c) {
    const Uint64 start = SDL_GetTicksNS();
    for (int i = 0; i < FRAMES; i++) {
        if (!draw_and_read(c, i)) {
            return false;
        }
    }
    const double ms = (double)(SDL_GetTicksNS() - start) / SDL_NS_PER_MS / FRAMES;
    printf("Metal: %.2f ms to clear and read back a %dx%d canvas\n", ms, c->width, c->height);
    return true;
}

int main(int argc, char **argv) {
    const clove_gfx_init_desc desc = {"video_metal_test",      WIDTH, HEIGHT,
                                      CLOVE_GFX_WINDOW_HIDDEN, 0,     0};
    SDL_Window *window = NULL;
    Canvas canvas = {0};
    if (argc != 2) {
        printf("usage: video_metal_test FILE | --measure\n");
        return 2;
    }
    const bool measuring = strcmp(argv[1], "--measure") == 0;
    setenv("CLOVE_METAL_TEST_WINDOWLESS", "1", 1);
    if (!SDL_Init(0) || !clove_gfx_metal.init(&desc, &window)) {
        printf("no Metal here\n");
        return 1;
    }
    bool ok = measuring ? canvas_new(&canvas, PHONE_WIDTH, PHONE_HEIGHT) && measure(&canvas)
                        : canvas_new(&canvas, WIDTH, HEIGHT) && write_video(argv[1], &canvas);
    canvas_free(&canvas);
    clove_gfx_metal.shutdown();
    SDL_Quit();
    puts(ok ? "VIDEO_METAL_OK" : "VIDEO_METAL_FAILED");
    return ok ? 0 : 1;
}
