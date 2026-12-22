/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "video_encoder.h"

#include "../include/utils.h"

/* Where the system has no encoder to rely on: love.video.isSupported() is
 * false and no writer is ever made. */
#if !defined(CLOVE_IOS) && !defined(CLOVE_MACOSX)

#include <stdio.h>

bool video_encoderSupported(void) { return false; }

video_Encoder *video_encoderOpen(const char *path, const video_Settings *settings, int rate,
                                 char error[VIDEO_ERROR_SIZE]) {
    (void)path;
    (void)settings;
    (void)rate;
    snprintf(error, VIDEO_ERROR_SIZE, "this platform has no video encoder");
    return NULL;
}

bool video_encoderAdd(video_Encoder *encoder, const unsigned char *rgba, const float *samples,
                      int sampleFrames) {
    (void)encoder;
    (void)rgba;
    (void)samples;
    (void)sampleFrames;
    return false;
}

void video_encoderFinish(video_Encoder *encoder) { (void)encoder; }

video_EncoderState video_encoderState(const video_Encoder *encoder) {
    (void)encoder;
    return VIDEO_ENCODER_FAILED;
}

const char *video_encoderError(const video_Encoder *encoder) {
    (void)encoder;
    return "";
}

void video_encoderClose(video_Encoder *encoder) { (void)encoder; }

#endif
