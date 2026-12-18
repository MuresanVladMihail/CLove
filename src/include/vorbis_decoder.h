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

#include "audio.h"
#include "streamsource.h"

int audio_vorbis_load(ALuint buffer, char const *filename, float *outSeconds);
int audio_vorbis_loadStream(audio_vorbis_DecoderData* data, char const *filename);
void audio_vorbis_closeStream(audio_vorbis_DecoderData *data);
int audio_vorbis_readFrames(audio_vorbis_DecoderData *data, short *out, int frames);
void audio_vorbis_rewindStream(audio_vorbis_DecoderData *data);
float audio_vorbis_getDuration(audio_vorbis_DecoderData *decoderData);
long long audio_vorbis_seekFrame(audio_vorbis_DecoderData *data, long long frame);
int audio_vorbis_getChannelCount(audio_vorbis_DecoderData *data);
int audio_vorbis_getSampleRate(audio_vorbis_DecoderData *data);
