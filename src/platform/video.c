/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../3rdparty/SDL3/include/SDL3/SDL.h"
#include "../include/audiorecording.h"
#include "../include/filesystem.h"

enum {
    PATH_SIZE = 1024,
    MIN_SIDE = 16, /* a macroblock of H.264 */
    MAX_SIDE = 4096,
    MAX_FPS = 120,
    MIN_BITRATE = 100000,
    MAX_BITRATE = 100000000,
};

/* Bits per pixel and frame where the game names no bitrate: 12 Mbit/s for
 * 1080 x 1920 at 30 frames a second. */
static const double DEFAULT_BITS_PER_PIXEL = 0.2;

/* How long the app waits, leaving or ending, for a file that is being
 * completed. iOS gives it about five seconds in all. */
static const Uint64 LEAVE_TIMEOUT_MS = 2000;

static const char PART_SUFFIX[] = ".part";

struct video_Writer {
    video_State state;
    video_Settings settings;
    video_Encoder *encoder; /* NULL once done, failed or cancelled */
    float *samples;
    int remainder; /* of AUDIO_RECORD_RATE / fps, carried from frame to frame */
    long long frames;
    char error[VIDEO_ERROR_SIZE];
    char path[PATH_SIZE];
    char part[PATH_SIZE];
};

static struct {
    video_Writer *active; /* the one with an encoder */
    char error[VIDEO_ERROR_SIZE];
} moduleData;

const char *video_checkSettings(video_Settings *s) {
    if (s->width < MIN_SIDE || s->height < MIN_SIDE || s->width > MAX_SIDE ||
        s->height > MAX_SIDE) {
        return "width and height must be from 16 to 4096 pixels";
    }
    if (s->width % 2 != 0 || s->height % 2 != 0) {
        return "width and height must be even: H.264 keeps the colour of two by two pixels";
    }
    if (s->fps < 1 || s->fps > MAX_FPS) {
        return "fps must be from 1 to 120";
    }
    if (s->bitrate == 0) {
        const double bits = DEFAULT_BITS_PER_PIXEL * s->width * s->height * s->fps;
        s->bitrate = (int)SDL_clamp(bits, MIN_BITRATE, MAX_BITRATE);
    }
    if (s->bitrate < MIN_BITRATE || s->bitrate > MAX_BITRATE) {
        return "bitrate must be from 100000 to 100000000 bits per second";
    }
    return NULL;
}

/* Lets go of the encoder, the sound and the unfinished file. */
static void end_writing(video_Writer *writer, video_State state) {
    if (writer->state == VIDEO_WRITING) {
        audio_recordEnd();
    }
    writer->state = state;
    video_encoderClose(writer->encoder);
    writer->encoder = NULL;
    if (state == VIDEO_FAILED) {
        SDL_RemovePath(writer->part);
    }
    free(writer->samples);
    writer->samples = NULL;
    moduleData.active = NULL;
}

static void fail(video_Writer *writer, const char *error) {
    if (writer->encoder) {
        snprintf(writer->error, sizeof writer->error, "%s", error);
        end_writing(writer, VIDEO_FAILED);
    }
}

/* Sees whether the encoder has completed the file, or given up. */
static void check_encoder(video_Writer *writer) {
    if (!writer->encoder) {
        return;
    }
    const video_EncoderState state = video_encoderState(writer->encoder);
    if (state == VIDEO_ENCODER_FAILED) {
        fail(writer, video_encoderError(writer->encoder));
    } else if (state == VIDEO_ENCODER_FINISHED) {
        if (SDL_RenamePath(writer->part, writer->path)) {
            end_writing(writer, VIDEO_DONE);
        } else {
            fail(writer, SDL_GetError());
        }
    }
}

/* The names, and the folder they are in. */
static bool prepare_file(video_Writer *writer, const char *path) {
    char folder[PATH_SIZE];
    if (!filesystem_getWritePath(path, writer->path, sizeof writer->path) ||
        snprintf(writer->part, sizeof writer->part, "%s%s", writer->path, PART_SUFFIX) >=
            (int)sizeof writer->part) {
        snprintf(moduleData.error, sizeof moduleData.error, "cannot write to '%s'", path);
        return false;
    }
    snprintf(folder, sizeof folder, "%s", writer->path);
    *strrchr(folder, '/') = '\0';
    if (folder[0] != '\0' && !SDL_CreateDirectory(folder)) {
        snprintf(moduleData.error, sizeof moduleData.error, "%s", SDL_GetError());
        return false;
    }
    SDL_RemovePath(writer->part); /* left by a crash; the encoder wants no file there */
    return true;
}

static bool start(video_Writer *writer, const char *path) {
    const int most = AUDIO_RECORD_RATE / writer->settings.fps + 1;
    writer->samples = malloc((size_t)most * AUDIO_RECORD_CHANNELS * sizeof *writer->samples);
    if (!writer->samples || !prepare_file(writer, path)) {
        return false;
    }
    writer->encoder =
        video_encoderOpen(writer->part, &writer->settings, AUDIO_RECORD_RATE, moduleData.error);
    if (!writer->encoder) {
        SDL_RemovePath(writer->part);
        return false;
    }
    return true;
}

video_Writer *video_newWriter(const char *path, const video_Settings *settings) {
    snprintf(moduleData.error, sizeof moduleData.error, "out of memory");
    if (!video_encoderSupported()) {
        snprintf(moduleData.error, sizeof moduleData.error, "this platform has no video encoder");
        return NULL;
    }
    if (moduleData.active) {
        check_encoder(moduleData.active); /* it may be done, and nobody has asked */
    }
    if (moduleData.active) {
        snprintf(moduleData.error, sizeof moduleData.error, "another video is being written");
        return NULL;
    }
    video_Writer *writer = calloc(1, sizeof *writer);
    if (!writer) {
        return NULL;
    }
    writer->settings = *settings;
    if (!start(writer, path)) {
        free(writer->samples);
        free(writer);
        return NULL;
    }
    moduleData.error[0] = '\0';
    moduleData.active = writer;
    audio_recordBegin();
    return writer;
}

const char *video_lastError(void) { return moduleData.error; }

const video_Settings *video_getSettings(const video_Writer *writer) { return &writer->settings; }

bool video_addFrame(video_Writer *writer, const unsigned char *rgba) {
    if (writer->state != VIDEO_WRITING) {
        return false;
    }
    const int fps = writer->settings.fps;
    const int due = AUDIO_RECORD_RATE + writer->remainder;
    const int sampleFrames = due / fps;
    writer->remainder = due % fps;
    audio_recordPull(writer->samples, sampleFrames);
    if (!video_encoderAdd(writer->encoder, rgba, writer->samples, sampleFrames)) {
        fail(writer, video_encoderError(writer->encoder));
        return false;
    }
    writer->frames++;
    return true;
}

void video_finish(video_Writer *writer) {
    if (writer->state != VIDEO_WRITING) {
        return;
    }
    if (writer->frames == 0) {
        fail(writer, "no frame was added");
        return;
    }
    video_encoderFinish(writer->encoder);
    audio_recordEnd();
    writer->state = VIDEO_FINISHING;
    check_encoder(writer);
}

void video_cancel(video_Writer *writer) { fail(writer, "cancelled"); }

video_State video_getState(video_Writer *writer) {
    check_encoder(writer);
    return writer->state;
}

const char *video_getError(const video_Writer *writer) { return writer->error; }

void video_free(video_Writer *writer) {
    video_cancel(writer);
    free(writer);
}

void video_background(void) {
    video_Writer *writer = moduleData.active;
    if (!writer) {
        return;
    }
    if (writer->state == VIDEO_WRITING) {
        fail(writer, "the app went to the background");
        return;
    }
    const Uint64 limit = SDL_GetTicks() + LEAVE_TIMEOUT_MS;
    while (video_getState(writer) == VIDEO_FINISHING && SDL_GetTicks() < limit) {
        SDL_Delay(1);
    }
}

void video_shutdown(void) {
    video_background();
    if (moduleData.active) {
        video_cancel(moduleData.active);
    }
}
