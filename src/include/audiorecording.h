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

#include "audiooutput.h"
#include "source.h"

/* Taking the game's sound over, to write it into a file instead of playing it
 * (love.video, docs/VIDEO_EXPORT.md). While a recording runs, the device stays
 * open and plays silence, and the mix advances only when the recorder asks
 * for the next samples, however long that takes on the clock.
 *
 * What was sounding when the recording began is set aside, so the recording
 * starts in silence, and carries on from the same place, at the same volume,
 * once it ends. What the recording itself started ends with it. Main thread
 * only. */

/* How a kind of source is set aside and brought back: one per source file. */
typedef struct {
    /* Notes where the source is, if it sounds or is paused, and stops it. */
    void (*setAside)(void *source);
    /* Stops it, whatever it does. */
    void (*silence)(void *source);
    /* Carries on from what setAside() noted, if anything. */
    void (*bringBack)(void *source);
} audio_SourceKind;

/* Every source from the moment it is loaded until it is freed. */
void audio_registerSource(void *source, const audio_SourceKind *kind);
void audio_forgetSource(void *source);

/* False when a recording runs already. */
bool audio_recordBegin(void);
void audio_recordEnd(void); /* nothing when none runs */

/* The next `frames` sample frames of the mix as it leaves the limiter:
 * interleaved floats, AUDIO_RECORD_CHANNELS at AUDIO_RECORD_RATE whatever the
 * device has. Always exactly that many, with silence where nothing sounds or
 * there is no audio device. Refills the streaming sources once, so ask for a
 * second at most. */
void audio_recordPull(float *samples, int frames);
