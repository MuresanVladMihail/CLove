/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "../include/staticsource.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../include/audio.h"
#include "../include/audiooutput.h"
#include "../include/audiorecording.h"
#include "../include/utils.h"
// loaders
#include "../include/wav_decoder.h"
#include "../include/vorbis_decoder.h"

static int check_openal_error(const char *where)
{
    const ALenum err = alGetError();
    if (err != AL_NONE) {
        printf("OpenAL Error at %s! %s (%u)\n", where, alGetString(err), (unsigned int) err);
        return 1;
    }
    return 0;
}

static const char* get_filename_ext(const char *filename) {
	const char *dot = strrchr(filename, '.');
	if(!dot || dot == filename) return "";
	return dot+1;
}

/* The OpenAL buffer the file is decoded into. With no sound at all it stays
 * 0, which OpenAL ignores, and the file is decoded all the same: a missing or
 * broken one is the same error as with sound, and the length is known. */
static bool makeBuffer(audio_StaticSource *source) {
    source->buffer = 0;
    if (audio_isAvailable()) {
        alGenBuffers(1, &source->buffer);
        if (alGetError() != AL_NO_ERROR) {
            clove_error("Error: Could not generate openAL buffer \n");
            return false;
        }
    }
    return true;
}

/* OpenAL knows what the source is doing; common.state stays "playing" after a
 * sound that has ended by itself. */
static ALint soundingState(const audio_StaticSource *source) {
    ALint state = AL_STOPPED;
    alGetSourcei(source->common.source, AL_SOURCE_STATE, &state);
    return state;
}

static void setAside(void *ptr) {
    audio_StaticSource *source = ptr;
    const ALint state = soundingState(source);
    source->held.held = state == AL_PLAYING || state == AL_PAUSED;
    if (source->held.held) {
        source->held.paused = state == AL_PAUSED;
        source->held.loop = audio_SourceCommon_isLooping(&source->common);
        source->held.seconds = audio_StaticSource_tell(source);
        source->held.volume = audio_SourceCommon_getVolume(&source->common);
        source->held.pitch = audio_SourceCommon_getPitch(&source->common);
        audio_StaticSource_stop(source);
    }
}

static void silence(void *ptr) {
    audio_StaticSource *source = ptr;
    const ALint state = soundingState(source);
    if (source->held.held || state == AL_PLAYING || state == AL_PAUSED) {
        audio_StaticSource_stop(source);
    }
}

static void bringBack(void *ptr) {
    audio_StaticSource *source = ptr;
    if (!source->held.held) {
        return;
    }
    source->held.held = false;
    audio_SourceCommon_setLooping(&source->common, source->held.loop);
    audio_SourceCommon_setVolume(&source->common, source->held.volume);
    audio_SourceCommon_setPitch(&source->common, source->held.pitch);
    audio_StaticSource_seek(source, source->held.seconds);
    audio_StaticSource_play(source);
    if (source->held.paused) {
        audio_StaticSource_pause(source);
    }
}

static const audio_SourceKind staticKind = {setAside, silence, bringBack};

int audio_loadStatic(audio_StaticSource *source, char const *filename) {
    audio_SourceCommon_init(&source->common);
    if (!makeBuffer(source)) {
        audio_SourceCommon_free(&source->common);
        return 0;
    }

    int loaded = 1; // error checker ;)
    source->duration = 0.0f;

    if (strcmp(get_filename_ext(filename), "wav") == 0) {
        loaded = audio_wav_load(source->buffer, filename, &source->duration);
    } else if ((strcmp(get_filename_ext(filename), "ogg")) == 0) {
        loaded = audio_vorbis_load(source->buffer, filename, &source->duration);
    } else {
        audio_SourceCommon_free(&source->common);
        alDeleteBuffers(1, &source->buffer);
        return -1; // Unknow file type :(
    }

    if (loaded <= 0) {
        audio_SourceCommon_free(&source->common);
        alDeleteBuffers(1, &source->buffer);
        return loaded;
    }

    alSourcei(source->common.source, AL_BUFFER, source->buffer);
    source->held.held = false;
    audio_registerSource(source, &staticKind);

    return loaded;
}

/* The buffer is put in place a second time, for a source that was stopped and
 * is played again before the mixer has run: mojoAL then still has it in its
 * playlist, does not load the buffer again, and nothing was heard. */
void audio_StaticSource_play(audio_StaticSource *source) {
    if (source->common.state == audio_SourceState_playing) {
        return;
    }
    const bool stopped = source->common.state == audio_SourceState_stopped;
    ALint offset = 0;
    alGetSourcei(source->common.source, AL_BYTE_OFFSET, &offset);
    audio_lockMixer();
    audio_SourceCommon_play(&source->common);
    if (stopped && source->common.source != 0) {
        alSourcei(source->common.source, AL_BYTE_OFFSET, offset);
    }
    audio_unlockMixer();
}

/* The decoder measured this at load time. Asking OpenAL instead does not
 * work here: mojoAL reports AL_SIZE in its own float32 representation while
 * AL_BITS stays the source file's depth, so the two do not divide into each
 * other -- the answer came out exactly twice too long. */
float audio_StaticSource_getDuration(audio_StaticSource *source) {
	return source ? source->duration : 0.0f;
}

/* Bytes per second of the buffer, and per frame; 0 without one.
 *
 * Positions go to and come from mojoAL in bytes. Its AL_SAMPLE_OFFSET and
 * AL_SEC_OFFSET take every frame for one of float32, and these buffers are 16
 * bits: a seek landed twice as far as asked, and tell() ran at half speed. */
static int bytesPerSecond(const audio_StaticSource *source, int *frameBytes) {
    ALint rate = 0;
    ALint channels = 0;
    ALint bits = 0;
    alGetBufferi(source->buffer, AL_FREQUENCY, &rate);
    alGetBufferi(source->buffer, AL_CHANNELS, &channels);
    alGetBufferi(source->buffer, AL_BITS, &bits);
    *frameBytes = channels * bits / CHAR_BIT;
    return rate * *frameBytes;
}

float audio_StaticSource_tell(audio_StaticSource *source) {
    if (!source) {
        return 0.0f;
    }
    int frame;
    const int rate = bytesPerSecond(source, &frame);
    ALint offset = 0;
    alGetSourcei(source->common.source, AL_BYTE_OFFSET, &offset);
    return rate > 0 ? (float)((double)offset / rate) : 0.0f;
}

void audio_StaticSource_seek(audio_StaticSource *source, float seconds) {
    if (!source) {
        return;
    }

    /* OpenAL treats an out-of-range offset as an error; a game wants it
     * clamped, so the clamping happens here rather than in the AL layer. */
    if (seconds < 0.0f) {
        seconds = 0.0f;
    }
    if (source->duration > 0.0f && seconds > source->duration) {
        seconds = source->duration;
    }

    int frame;
    const int rate = bytesPerSecond(source, &frame);
    if (rate > 0) {
        const double frames = (double)seconds * rate / frame;
        alSourcei(source->common.source, AL_BYTE_OFFSET, (ALint)frames * frame);
    }
}

void audio_StaticSource_setLooping(audio_StaticSource *source, bool loop) {
	alSourcei(source->common.source, AL_LOOPING, loop);
}

void audio_StaticSource_stop(audio_StaticSource *source) {
	audio_SourceCommon_stop(&source->common);
	audio_StaticSource_rewind(source);
}

void audio_StaticSource_rewind(audio_StaticSource *source) {
	alSourceRewindv(1, &source->common.source);

	if(source->common.state == audio_SourceState_playing) {
		audio_SourceCommon_play(&source->common);
	}
}

void audio_StaticSource_pause(audio_StaticSource *source) {
	audio_SourceCommon_pause(&source->common);
}

void audio_StaticSource_resume(audio_StaticSource *source) {
	audio_SourceCommon_resume(&source->common);
}

/* After audio_SourceCommon_free(), which has let go of the buffer and deleted
 * the source. Unqueueing from that source as well, as this used to, only left
 * an error behind for the next source made. */
void audio_StaticSource_free(audio_StaticSource *source) {
    audio_forgetSource(source);
    alDeleteBuffers(1, &source->buffer);
    //check_openal_error("alDeleteBuffers");
}

