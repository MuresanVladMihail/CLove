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
#include <stddef.h>

/* The system's video encoder, for video.h: H.264 and AAC in an .mp4 file.
 * video_apple.m is the one there is (AVFoundation, iOS and macOS);
 * video_none.c answers everywhere else. Main thread only. */

typedef struct {
    int width; /* pixels, even */
    int height;
    int fps;
    int bitrate; /* of the picture, bits per second */
} video_Settings;

typedef struct video_Encoder video_Encoder;

typedef enum {
    VIDEO_ENCODER_WRITING,
    VIDEO_ENCODER_FINISHING,
    VIDEO_ENCODER_FINISHED, /* the file is whole */
    VIDEO_ENCODER_FAILED,
} video_EncoderState;

/* Room for a message about what went wrong. */
enum { VIDEO_ERROR_SIZE = 256 };

bool video_encoderSupported(void);

/* Starts a file at path, which must not exist, with sound of `rate` frames a
 * second in two channels. NULL, with the reason in error, when it cannot. */
video_Encoder *video_encoderOpen(const char *path, const video_Settings *settings, int rate,
                                 char error[VIDEO_ERROR_SIZE]);

/* The next frame: tightly packed RGBA rows, the top one first, and the sound
 * that goes with it, interleaved floats. Waits while the encoder is busy, but
 * not for ever. False once the encoder has failed. */
bool video_encoderAdd(video_Encoder *encoder, const unsigned char *rgba, const float *samples,
                      int sampleFrames);

/* No more frames: completes the file in the background. */
void video_encoderFinish(video_Encoder *encoder);

video_EncoderState video_encoderState(const video_Encoder *encoder);

/* Why it is VIDEO_ENCODER_FAILED. */
const char *video_encoderError(const video_Encoder *encoder);

/* Ends it in any state and frees it. A file that was not complete is no use:
 * the caller deletes it. */
void video_encoderClose(video_Encoder *encoder);
