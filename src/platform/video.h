/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stdbool.h>

#include "video_encoder.h"

/* love.video (src/fhapi/video.c): a video file from the frames a game draws
 * and the sounds it plays meanwhile. docs/VIDEO_EXPORT.md. The encoder is
 * video_encoder.h's; here are the file's name, the sound hand-over
 * (audiorecording.h) and the one writer there can be. Main thread only. */

struct graphics_Canvas;

typedef enum {
    VIDEO_WRITING,
    VIDEO_FINISHING,
    VIDEO_DONE,
    VIDEO_FAILED,
    VIDEO_STATE_COUNT,
} video_State;

typedef struct video_Writer video_Writer;

/* What is wrong with the settings, or NULL. A bitrate of 0 is set to one that
 * suits the size and rate. */
const char *video_checkSettings(video_Settings *settings);

/* Starts writing path: in the save directory, or absolute. It appears there
 * only when it is whole; until then it is path.part. NULL, with the reason in
 * video_lastError(), when it cannot, also while another writer is at work. */
video_Writer *video_newWriter(const char *path, const video_Settings *settings);
const char *video_lastError(void);

const video_Settings *video_getSettings(const video_Writer *writer);

/* The next frame, settings->height rows of RGBA with the top one first, with
 * the sound of 1 / fps second. False unless it is VIDEO_WRITING after it. */
bool video_addFrame(video_Writer *writer, const unsigned char *rgba);

/* No more frames. The game has its sound back at once; the file is complete
 * when the state says VIDEO_DONE, some frames later. */
void video_finish(video_Writer *writer);

/* Gives the file up and deletes it, unless it is done or failed already. */
void video_cancel(video_Writer *writer);

video_State video_getState(video_Writer *writer);
const char *video_getError(const video_Writer *writer); /* "" when there is none */
void video_free(video_Writer *writer);                  /* cancels it first */

/* The app goes to the background, where neither the GPU nor the encoder is to
 * be had: a file being written fails, one being finished gets a moment. */
void video_background(void);

/* The engine is ending: the same, and what is not whole by then is deleted.
 * Before audio_close(). */
void video_shutdown(void);
