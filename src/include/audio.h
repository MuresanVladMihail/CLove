/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include "../3rdparty/mojoAL/AL/al.h"

#include <stdbool.h>

typedef enum {
  audio_type_stream,
  audio_type_static,
} audio_Type;

void audio_init(bool stats);
void audio_setVolume(float value);
void audio_close(void);

/* Background / foreground (iOS): stop and restart all mixing; every source
 * keeps its position and state. See audio.c. */
void audio_suspend(void);
void audio_resume(void);
bool audio_isSuspended(void);

/* Whether there is sound at all: false when audio_init() found no device or
 * could make no context, and the game runs silent. A source made then has no
 * OpenAL source (name 0): it loads, and never plays. */
bool audio_isAvailable(void);
