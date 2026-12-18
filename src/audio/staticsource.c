/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "../include/staticsource.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../include/audio.h"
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

    return loaded;
}

void audio_StaticSource_play(audio_StaticSource *source) {
	if(source->common.state != audio_SourceState_playing) {
		audio_SourceCommon_play(&source->common);
	}
}

/* The decoder measured this at load time. Asking OpenAL instead does not
 * work here: mojoAL reports AL_SIZE in its own float32 representation while
 * AL_BITS stays the source file's depth, so the two do not divide into each
 * other -- the answer came out exactly twice too long. */
float audio_StaticSource_getDuration(audio_StaticSource *source) {
	return source ? source->duration : 0.0f;
}

float audio_StaticSource_tell(audio_StaticSource *source) {
	if (!source) {
		return 0.0f;
	}
	ALfloat secs = 0.0f;
	alGetSourcef(source->common.source, AL_SEC_OFFSET, &secs);
	return secs;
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

	/* Seconds go in as a *sample* offset, not as AL_SEC_OFFSET.
	 *
	 * mojoAL's AL_SEC_OFFSET setter reads `((int) value) * freq * framesize`
	 * -- it truncates the seconds to a whole number before scaling, so every
	 * seek inside the first second lands on zero and 1.75s lands on 1s. That
	 * is upstream's bug, not something CLove should patch its copy of mojoAL
	 * for; samples are whole numbers, so AL_SAMPLE_OFFSET has no such
	 * problem and is the more precise thing to ask for anyway. */
	ALint freq = 0;
	alGetBufferi(source->buffer, AL_FREQUENCY, &freq);
	if (freq <= 0) {
		alSourcef(source->common.source, AL_SEC_OFFSET, seconds);
		return;
	}

	alSourcei(source->common.source, AL_SAMPLE_OFFSET, (ALint) (seconds * (float) freq));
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
    alDeleteBuffers(1, &source->buffer);
    //check_openal_error("alDeleteBuffers");
}

