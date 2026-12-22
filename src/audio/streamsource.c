/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "../include/streamsource.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// loaders
#include "../include/wav_decoder.h"
#include "../include/vorbis_decoder.h"
#include "../include/utils.h"
#include "../include/audio.h"
#include "../include/audiooutput.h"
#include "../include/audiorecording.h"

/* Decoded per stream and frame, ahead of the buffers that will need it: 4096
 * frames at 60 fps is several times what a stream plays. */
#define DECODE_PER_UPDATE 4096

static struct {
    audio_StreamSource ** playingStreams;
    int playingStreamSize;
    int playingStreamCount;
} moduleData;

void audio_StreamInit() {
    moduleData.playingStreamCount = 0;
    moduleData.playingStreamSize  = 16;
    moduleData.playingStreams     = malloc(sizeof(audio_StreamSource*) * 16);
}

/* Decodes up to `frames` more frames into the staging buffer. A looping stream
 * carries on from the start of the file where it ends, so a buffer can hold
 * both sides of the loop point and nothing is heard there. */
static void decode(audio_StreamSource *source, int frames) {
    if (source->staged == 0) {
        source->stagedStart = source->decoded;
    }
    if (frames > source->stagingFrames - source->staged) {
        frames = source->stagingFrames - source->staged;
    }

    while (frames > 0) {
        int got = audio_vorbis_readFrames(
            source->decoderData, source->staging + source->staged * source->channels, frames);
        if (got > 0) {
            source->staged += got;
            source->decoded += got;
            frames -= got;
        } else if (source->loop && source->decoded > 0) {
            source->length = source->decoded;
            source->decoded = 0;
            audio_vorbis_rewindStream(source->decoderData);
        } else {
            return; /* the end */
        }
    }
}

/* Queues a buffer of audio for every one that is free, while there is any. */
static void fillQueue(audio_StreamSource *source) {
    while (source->queued < AUDIO_STREAM_BUFFERS) {
        decode(source, source->stagingFrames);
        if (source->staged == 0) {
            return;
        }

        int i = (source->first + source->queued) % AUDIO_STREAM_BUFFERS;
        alBufferData(source->buffers[i],
                     source->channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16, source->staging,
                     source->staged * source->channels * (ALsizei)sizeof(short),
                     source->sampleRate);
        alSourceQueueBuffers(source->source, 1, &source->buffers[i]);
        source->chunks[i].start = source->stagedStart;
        source->chunks[i].frames = source->staged;
        source->queued++;
        source->staged = 0;
    }
}

/* Builds the queue of a source that has none, from where the decoder is.
 *
 * The primer is for a source that was stopped and is played again before the
 * mixer has run. mojoAL then still has it in its playlist and does not load
 * the first buffer again: it finds nothing to play there and takes the buffer
 * for finished, so half a second goes missing. The buffer after that one
 * loads as it should. So the first one is empty. */
static void primeQueue(audio_StreamSource *source) {
    alSourceQueueBuffers(source->source, 1, &source->primer);
    source->primerQueued = true;
    fillQueue(source);
}

/* Stops the source and empties its queue. What was decoded ahead goes too. */
static void dropQueue(audio_StreamSource *source) {
    if (source->source != 0) {
        audio_lockMixer();
        alSourceStop(source->source);
        alSourcei(source->source, AL_BUFFER, AL_NONE); /* unqueues everything */
        audio_unlockMixer();
    }

    source->first = 0;
    source->queued = 0;
    source->staged = 0;
    source->primerQueued = false;
}

/* Back to the start of the file, as LÖVE does when a source stops or ends. */
static void stopAndRewind(audio_StreamSource *source) {
    source->state = audio_SourceState_stopped;
    dropQueue(source);
    audio_vorbis_rewindStream(source->decoderData);
    source->decoded = 0;
}

/* The OpenAL source and its buffers; false, with none of them left, when
 * OpenAL could not make them all. */
static bool makeOpenALSource(audio_StreamSource *source) {
    (void)alGetError(); /* an older error would count against these */
    alGenSources(1, &source->source);
    if (alGetError() != AL_NO_ERROR) {
        source->source = 0;
        clove_error("Error: Could not generate openAL source \n");
        return false;
    }
    alGenBuffers(AUDIO_STREAM_BUFFERS, source->buffers);
    bool buffers = alGetError() == AL_NO_ERROR;
    alGenBuffers(1, &source->primer);
    bool primer = alGetError() == AL_NO_ERROR;
    if (!buffers || !primer) {
        clove_error("Error: Could not generate openAL buffer \n");
        if (buffers) {
            alDeleteBuffers(AUDIO_STREAM_BUFFERS, source->buffers);
        }
        memset(source->buffers, 0, sizeof source->buffers);
        source->primer = 0;
        alDeleteSources(1, &source->source);
        source->source = 0;
        return false;
    }

    alSourcef(source->source, AL_PITCH, 1.0f);
    alSourcef(source->source, AL_GAIN, 1.0f);
    alSource3f(source->source, AL_POSITION, 0.0f, 0.0f, 0.0f);
    alSource3f(source->source, AL_VELOCITY, 0.0f, 0.0f, 0.0f);
    alSourcei(source->source, AL_LOOPING, AL_FALSE);
    alBufferData(source->primer, source->channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16,
                 source->staging, 0, source->sampleRate);
    return true;
}

static void setAside(void *ptr) {
    audio_StreamSource *source = ptr;
    source->held.held = source->state != audio_SourceState_stopped;
    if (source->held.held) {
        source->held.paused = source->state == audio_SourceState_paused;
        source->held.loop = source->loop;
        source->held.seconds = audio_StreamSource_tell(source);
        source->held.volume = audio_StreamSource_getVolume(source);
        source->held.pitch = audio_StreamSource_getPitch(source);
        audio_StreamSource_stop(source);
    }
}

static void silence(void *ptr) { audio_StreamSource_stop(ptr); }

static void bringBack(void *ptr) {
    audio_StreamSource *source = ptr;
    if (!source->held.held) {
        return;
    }
    source->held.held = false;
    audio_StreamSource_setLooping(source, source->held.loop);
    audio_StreamSource_setVolume(source, source->held.volume);
    audio_StreamSource_setPitch(source, source->held.pitch);
    audio_StreamSource_seek(source, source->held.seconds);
    audio_StreamSource_play(source);
    if (source->held.paused) {
        audio_StreamSource_pause(source);
    }
}

static const audio_SourceKind streamKind = {setAside, silence, bringBack};

int audio_loadStream(audio_StreamSource *source, char const * filename) {
    memset(source, 0, sizeof *source);
    source->state = audio_SourceState_stopped;
    source->decoderData = malloc(sizeof(audio_vorbis_DecoderData));

    //NOTE: CLove only supports vorbis files when it comes to streaming!
    // any nonzero stb_vorbis error means the decoder was not opened
    if (audio_vorbis_loadStream(source->decoderData, filename) != 0) {
        free(source->decoderData);
        source->decoderData = NULL;
        return 0;
    }

    source->channels = audio_vorbis_getChannelCount(source->decoderData);
    source->sampleRate = audio_vorbis_getSampleRate(source->decoderData);
    source->stagingFrames = source->sampleRate / 2;
    source->staging = malloc((size_t)source->stagingFrames * source->channels * sizeof(short));
    audio_registerSource(source, &streamKind);

    /* Without sound the source stays silent (name 0): the file is open, so
     * its duration is known and seek() and tell() answer, and play() leaves
     * it stopped. Nothing is ever queued for it. */
    if (!audio_isAvailable() || !makeOpenALSource(source)) {
        return 1;
    }

    primeQueue(source); /* now, so that play() has no decoding to do */
    return 1;
}

/* Takes the buffers the mixer is done with off the queue: `processed` of
 * them, and never more than are queued -- `queued` must not go below 0, it
 * indexes chunks[]. */
static void unqueuePlayed(audio_StreamSource *source, ALint processed) {
    for (; processed > 0 && (source->primerQueued || source->queued > 0); --processed) {
        ALuint buffer;
        alSourceUnqueueBuffers(source->source, 1, &buffer);
        if (source->primerQueued) {
            source->primerQueued = false;
        } else {
            source->first = (source->first + 1) % AUDIO_STREAM_BUFFERS;
            source->queued--;
        }
    }
}

/* Returns false once the stream has played to its end. */
static bool updateStream(audio_StreamSource *source) {
    /* OpenAL writes nothing when it cannot answer: no context, a source it
     * does not know. Then the source counts as stopped with nothing played. */
    ALint state = AL_STOPPED;
    ALint processed = 0;
    /* The state first. Once it says stopped, every buffer counts as processed;
     * asked the other way round, the last one could finish in between, and
     * would look like one still to be played. */
    alGetSourcei(source->source, AL_SOURCE_STATE, &state);
    alGetSourcei(source->source, AL_BUFFERS_PROCESSED, &processed);
    unqueuePlayed(source, processed);

    decode(source, DECODE_PER_UPDATE);
    fillQueue(source);

    if (state != AL_PLAYING) {
        if (source->queued == 0) {
            return false;
        }
        /* It ran dry: the game was in the background, or one frame took longer
         * than the queue lasts. OpenAL has stopped the source, and only play
         * starts it again, from the audio that was due next. */
        alSourcePlay(source->source);
    }
    return true;
}

void audio_updateStreams() {
    int kept = 0;
    for (int i = 0; i < moduleData.playingStreamCount; ++i) {
        audio_StreamSource *source = moduleData.playingStreams[i];
        if (source->state != audio_SourceState_playing) {
            continue; /* paused or stopped: play() lists it again */
        }
        if (!updateStream(source)) {
            stopAndRewind(source);
            continue;
        }
        moduleData.playingStreams[kept++] = source;
    }
    moduleData.playingStreamCount = kept;
}

/* Lists the source for audio_updateStreams(), once. */
static bool listPlaying(audio_StreamSource *source) {
    for (int i = 0; i < moduleData.playingStreamCount; ++i) {
        if (moduleData.playingStreams[i] == source) {
            return true;
        }
    }

    if(moduleData.playingStreamCount == moduleData.playingStreamSize) {
        audio_StreamSource **grown = realloc(moduleData.playingStreams,
                                             moduleData.playingStreamSize * 2 * sizeof(audio_StreamSource*));
        if (!grown) {
            clove_error("audio: out of memory growing playing stream list");
            return false;
        }
        moduleData.playingStreamSize *= 2;
        moduleData.playingStreams = grown;
    }

    moduleData.playingStreams[moduleData.playingStreamCount] = source;
    ++moduleData.playingStreamCount;
    return true;
}

/* Starts a stopped source where it stands, which is the start of the file
 * unless it was sought elsewhere, and carries on with a paused one. */
void audio_StreamSource_play(audio_StreamSource *source) {
    if (source->source == 0) {
        return; /* silent: it ends as soon as it starts */
    }
    if (source->state == audio_SourceState_playing || !listPlaying(source)) {
        return;
    }
    if (source->queued == 0) { /* it was stopped, or sought while it was not playing */
        primeQueue(source);
    }
    source->state = audio_SourceState_playing;
    alSourcePlay(source->source);
}

void audio_StreamSource_setLooping(audio_StreamSource* source, int value) {
    source->loop = value;
}

void audio_StreamSource_stop(audio_StreamSource* source) {
    if (source->state != audio_SourceState_stopped) {
        stopAndRewind(source);
    }
}

void audio_StreamSource_resume(audio_StreamSource* source) {
    if (source->state == audio_SourceState_paused) {
        audio_StreamSource_play(source);
    }
}

void audio_StreamSource_pause(audio_StreamSource* source) {
    if (source->state == audio_SourceState_playing) {
        alSourcePause(source->source);
        source->state = audio_SourceState_paused;
    }
}

void audio_StreamSource_setVolume(audio_StreamSource* source, float gain) {
    alSourcef(source->source, AL_GAIN, gain);
}

float audio_StreamSource_getVolume(audio_StreamSource* source) {
    float gain = 1.0f; /* what OpenAL starts with, and a silent source says */
    alGetSourcef(source->source, AL_GAIN, &gain);
    return gain;
}

float audio_StreamSource_getPitch(audio_StreamSource* source) {
    float gain = 1.0f;
    alGetSourcef(source->source, AL_PITCH, &gain);
    return gain;
}

void audio_StreamSource_setPitch(audio_StreamSource* source, float gain) {
    alSourcef(source->source, AL_PITCH, gain);
}

void audio_StreamSource_setVelocity(audio_StreamSource* source, float x, float y, float z){
    alSource3f(source->source, AL_VELOCITY, x, y, z);
}

bool audio_StreamSource_isLooping(audio_StreamSource* source) {
    return source->loop;
}

bool audio_StreamSource_isPlaying(audio_StreamSource* source) {
    return source->state == audio_SourceState_playing;
}

bool audio_StreamSource_isStopped(audio_StreamSource* source) {
    return source->state == audio_SourceState_stopped;
}

bool audio_StreamSource_isPaused(audio_StreamSource* source) {
    return source->state == audio_SourceState_paused;
}

void audio_StreamSource_setPosition(audio_StreamSource *source, float x, float y, float z) {
    alSource3f(source->source, AL_POSITION, x, y, z);
}

void audio_StreamSource_free(audio_StreamSource* source) {
    audio_forgetSource(source);
    // If this source is still in the playing-streams list (e.g. the script
    // dropped its last reference while the sound was still playing),
    // audio_updateStreams() would dereference it next frame after we free
    // it below - remove it first.
    for (int i = 0; i < moduleData.playingStreamCount; ++i) {
        if (moduleData.playingStreams[i] == source) {
            moduleData.playingStreams[i] = moduleData.playingStreams[moduleData.playingStreamCount - 1];
            moduleData.playingStreamCount--;
            break;
        }
    }

    if (source->source != 0) {
        /* The mixer may be about to start it: see audio_SourceCommon_free(). */
        audio_lockMixer();
        dropQueue(source);
        alDeleteSources(1, &source->source);
        audio_unlockMixer();
        alDeleteBuffers(AUDIO_STREAM_BUFFERS, source->buffers);
        alDeleteBuffers(1, &source->primer);
    }
    free(source->staging);
    source->staging = NULL;

    if (source->decoderData) {
        audio_vorbis_closeStream(source->decoderData);
        free(source->decoderData);
        source->decoderData = NULL;
    }
}



float audio_StreamSource_getDuration(audio_StreamSource *source) {
    if (!source || !source->decoderData) {
        return 0.0f;
    }
    return audio_vorbis_getDuration(source->decoderData);
}

/* Where the speaker is, not where the decoder is: that runs up to three
 * seconds ahead, and in a looping stream it wraps that much early. So this
 * goes by what each queued buffer holds, and how far the mixer is into the
 * one it is playing. */
float audio_StreamSource_tell(audio_StreamSource *source) {
    if (!source || source->sampleRate <= 0) {
        return 0.0f;
    }

    ALint processed = 0, bytes = 0;
    if (source->source != 0) {
        audio_lockMixer();
        alGetSourcei(source->source, AL_BUFFERS_PROCESSED, &processed);
        alGetSourcei(source->source, AL_BYTE_OFFSET, &bytes);
        audio_unlockMixer();
    }

    int played = processed;
    if (source->primerQueued && played > 0) {
        played--;
    }

    long long frame;
    if (played >= source->queued) {
        /* Nothing left in the queue: what comes next is what was decoded next. */
        frame = source->staged > 0 ? source->stagedStart : source->decoded;
    } else {
        const audio_StreamChunk *chunk =
            &source->chunks[(source->first + played) % AUDIO_STREAM_BUFFERS];
        /* mojoAL counts from the start of the queue and takes every buffer
         * already played for as long as this one, so that much comes off. In
         * bytes, because its AL_SAMPLE_OFFSET divides by the size of a float32
         * frame, and these are 16-bit: it would run at half speed. */
        const int frameSize = source->channels * (int)sizeof(short);
        int offset = bytes / frameSize - processed * chunk->frames;
        if (offset < 0) {
            offset = 0; /* the mixer has not got to the queue yet */
        } else if (offset > chunk->frames) {
            offset = chunk->frames;
        }
        frame = chunk->start + offset;
    }

    if (source->length > 0) {
        frame %= source->length;
    }
    return (float)((double)frame / source->sampleRate);
}

void audio_StreamSource_seek(audio_StreamSource *source, float seconds) {
    if (!source || !source->decoderData || source->sampleRate <= 0) {
        return;
    }
    if (seconds < 0.0f) {
        seconds = 0.0f;
    }

    /* Everything queued and decoded belongs to the old position. */
    dropQueue(source);
    source->decoded = audio_vorbis_seekFrame(source->decoderData,
                                             (long long)((double)seconds * source->sampleRate));

    /* A source that isn't playing gets its queue when it is played. */
    if (source->state == audio_SourceState_playing) {
        primeQueue(source);
        alSourcePlay(source->source);
    }
}
