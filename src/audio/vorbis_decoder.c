/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include <stdlib.h>

#include "../include/stb_vorbis.h"
#include "../include/vorbis_decoder.h"
#include "../include/utils.h"


int audio_vorbis_load(ALuint buffer, char const *filename, float *outSeconds) {
  short *data;
  int channels;
  int samplingrate;
  int len = stb_vorbis_decode_filename(filename, &channels, &samplingrate, &data);

  if (outSeconds) {
      /* stb_vorbis hands back the frame count, which is the length; asking
         OpenAL later would not work, see the note in wav_decoder.c. */
      *outSeconds = (len > 0 && samplingrate > 0) ? ((float) len / (float) samplingrate) : 0.0f;
  }

  /* -1 for a file that would not open, in stb_vorbis 1.04. Since 1.23 it is
     any error code, negated. */
  if(len < 0) {
      clove_error("%s %s \n", "Error in loading ", filename);
      return 0;
    }

  //printf("%s %d %d %d %d \n", "Data: ", buffer, channels, len, samplingrate);

  alBufferData(buffer, channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16, data,
               len * sizeof(ALshort) * channels, samplingrate);

  free(data);
  return 1;
}

/* Returns 0 once the stream is open, nonzero otherwise. stb_vorbis writes
 * `err` only when opening fails, so the success path must not return it. */
int audio_vorbis_loadStream(audio_vorbis_DecoderData* data, char const *filename) {
  int err = 0;
  data->vorbis = stb_vorbis_open_filename(filename, &err, NULL);
  if (!data->vorbis)
    return err ? err : -1;

  data->info = stb_vorbis_get_info(data->vorbis);
  return 0;
}

void audio_vorbis_closeStream(audio_vorbis_DecoderData *data) {
    if (data->vorbis) {
        stb_vorbis_close(data->vorbis);
        data->vorbis = NULL;
    }
}

/* Decodes the next `frames` frames into `out`, interleaved. Returns how many
 * there were: fewer at the end of the file, and 0 past it. */
int audio_vorbis_readFrames(audio_vorbis_DecoderData *data, short *out, int frames) {
    int channels = audio_vorbis_getChannelCount(data);
    return stb_vorbis_get_samples_short_interleaved(data->vorbis, channels, out, frames * channels);
}

void audio_vorbis_rewindStream(audio_vorbis_DecoderData *data) {
    stb_vorbis_seek_start(data->vorbis);
}

float audio_vorbis_getDuration(audio_vorbis_DecoderData *decoderData) {
  if (!decoderData || !decoderData->vorbis) {
    return 0.0f;
  }
  return stb_vorbis_stream_length_in_seconds(decoderData->vorbis);
}

/* Moves to frame `frame`, or to the last one when the file is shorter, and
 * returns where that is. A seek that fails leaves the decoder nowhere in
 * particular, so it goes back to the start. */
long long audio_vorbis_seekFrame(audio_vorbis_DecoderData *data, long long frame) {
    long long length = stb_vorbis_stream_length_in_samples64(data->vorbis);
    if (frame >= length) {
        frame = length - 1;
    }
    if (frame <= 0 || !stb_vorbis_seek64(data->vorbis, frame)) {
        stb_vorbis_seek_start(data->vorbis);
        return 0;
    }
    return frame;
}

int audio_vorbis_getChannelCount(audio_vorbis_DecoderData *data) {
    return data->info.channels >= 2 ? 2 : 1; // Force to mono or stereo
}

int audio_vorbis_getSampleRate(audio_vorbis_DecoderData *data) {
  return data->info.sample_rate;
}
