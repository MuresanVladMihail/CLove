/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stdbool.h>

#include "stb_vorbis.h"

#include "audio.h"
#include "source.h"

/* Each buffer holds half a second, so a full queue rides out a hitch of about
 * three seconds before the source runs dry. */
#define AUDIO_STREAM_BUFFERS 6

typedef struct {
    stb_vorbis *vorbis;
    stb_vorbis_info info;
} audio_vorbis_DecoderData;

/* What one queued buffer holds: `frames` frames of the file from `start` on.
 * In a looping stream it may run past the loop point. */
typedef struct {
    long long start;
    int       frames;
} audio_StreamChunk;

typedef struct {
    audio_vorbis_DecoderData *decoderData;
    audio_SourceState state;
    bool   loop;
    int    channels;        /* 1 or 2: what the decoder hands out */
    int    sampleRate;
    ALuint source;

    /* OpenAL's queue: `queued` buffers from buffers[first] on, going round.
     * chunks[i] describes buffers[i]. */
    ALuint buffers[AUDIO_STREAM_BUFFERS];
    audio_StreamChunk chunks[AUDIO_STREAM_BUFFERS];
    int    first;
    int    queued;
    ALuint primer;          /* empty, and first in every queue: see primeQueue() */
    bool   primerQueued;

    /* Decoded and not yet in a buffer. Filled a little per frame. */
    short    *staging;
    int       stagingFrames;  /* its size, which is the size of a full buffer */
    int       staged;
    long long stagedStart;

    long long decoded;      /* the decoder's position, in frames of the file */
    long long length;       /* frames in the file; 0 until a loop has reached its end */
} audio_StreamSource;

void audio_updateStreams(void);
void audio_StreamInit(void);
int audio_loadStream(audio_StreamSource* source, char const* filename);
void audio_StreamSource_stop(audio_StreamSource* source);
void audio_StreamSource_play(audio_StreamSource* source);
void audio_StreamSource_pause(audio_StreamSource *source);
void audio_StreamSource_resume(audio_StreamSource *source);
bool audio_StreamSource_isLooping(audio_StreamSource* source);
bool audio_StreamSource_isPlaying(audio_StreamSource* source);
bool audio_StreamSource_isStopped(audio_StreamSource* source);
bool audio_StreamSource_isPaused(audio_StreamSource* source);
void audio_StreamSource_setVolume(audio_StreamSource* source, float gain);
float audio_StreamSource_getVolume(audio_StreamSource* source);
float audio_StreamSource_getPitch(audio_StreamSource* source);
void audio_StreamSource_setPitch(audio_StreamSource* source, float gain);
void audio_StreamSource_setPosition(audio_StreamSource* source, float x, float y, float z);
void audio_StreamSource_setVelocity(audio_StreamSource* source, float x, float y, float z);
void audio_StreamSource_setLooping(audio_StreamSource* source, int value);
void audio_StreamSource_free(audio_StreamSource* source);
float audio_StreamSource_getDuration(audio_StreamSource* source);
float audio_StreamSource_tell(audio_StreamSource* source);
void audio_StreamSource_seek(audio_StreamSource* source, float seconds);
