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

#include "../3rdparty/SDL3/include/SDL3/SDL.h"

/* The end of the audio path: what mojoAL has mixed, on its way to the device.
 *
 * mojoAL opens its SDL stream itself and keeps it to itself, and its source
 * stays as upstream ships it. So CMakeLists.txt compiles mojoal.c with
 * SDL_OpenAudioDeviceStream defined as audio_openDeviceStream, which opens
 * the stream for it and puts the limiter between the two.
 *
 * SDL's own place for this, SDL_SetAudioPostmixCallback(), comes too late:
 * with one set, SDL clips the mix to full scale before it calls it. */
SDL_AudioStream *SDLCALL audio_openDeviceStream(SDL_AudioDeviceID device, const SDL_AudioSpec *spec,
                                                SDL_AudioStreamCallback callback, void *userdata);

/* Back to the defaults, before mojoAL opens a device. */
void audio_outputInit(void);
/* Once the OpenAL context is gone, and with it the stream to the device, but
 * before the OpenAL device is: closing that shuts SDL's audio down. */
void audio_outputClose(void);

/* The limiter holds the mix at full scale, where the device would clip it.
 * A mix that never goes over comes out exactly as it went in. On by default. */
void audio_setLimiterEnabled(bool enabled);
bool audio_isLimiterEnabled(void);

/* The loudest sample since the last call, 1 being full scale: `mixed` as the
 * sources summed up, `output` as it left the limiter. Either may be NULL. */
void audio_takePeaks(float *mixed, float *output);

/* Keep the mixer out between the two calls, to read or change several things
 * about a source as one. The audio device waits meanwhile, so be brief. */
void audio_lockMixer(void);
void audio_unlockMixer(void);

/* For audiorecording.h, which says what a recording is. The format it gets: */
#define AUDIO_RECORD_RATE 48000
#define AUDIO_RECORD_CHANNELS 2

/* true: the device plays silence, and the mix waits for audio_outputPull().
 * false: back to the device. Either way the limiter starts afresh. */
void audio_outputDivert(bool diverted);
/* The next `frames` frames of the diverted mix. `samples` is left as it is
 * where there is no more to be had: no device, or a suspended context. */
void audio_outputPull(float *samples, int frames);
/* Runs the mixer for a moment and throws the result away, so that it lets go
 * of the sources that have stopped. Only while diverted. */
void audio_outputFlush(void);
