/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "../include/utils.h"
#include "../include/audio.h"
#include "../include/source.h"
#include "../include/audiooutput.h"

void audio_SourceCommon_init(audio_SourceCommon *source) {

    source->loop = false;
    source->state = audio_SourceState_stopped;
    /* Name 0 is no source: a silent one, which play() leaves stopped. */
    source->source = 0;
    if (!audio_isAvailable()) {
        return; /* no sound at all; audio_init() said so once */
    }

    ALenum err; // openAL error checker

    /* OpenAL keeps the first error until someone asks, so whatever an earlier
     * call left would count against alGenSources(). */
    (void)alGetError();
    alGenSources(1, &source->source);
    err = alGetError();

    if (err != AL_NO_ERROR) {
        clove_error("Error: Could not generate openAL source \n");
        source->source = 0;
        return;
    }

    alSourcef(source->source, AL_PITCH, 1);
    err = alGetError();

    if (err != AL_NO_ERROR)
        clove_error("Error: Could not set openAL pitch \n");

    alSourcef(source->source, AL_GAIN, 1);
    err = alGetError();

    if (err != AL_NO_ERROR)
        clove_error("Error: Could not set openAL gain \n");

    alSource3f(source->source, AL_POSITION, 0.0f, 0.0f, 0.0f);
    err = alGetError();

    if (err != AL_NO_ERROR)
        clove_error("Error: Could not set openAL position \n");

    alSource3f(source->source, AL_VELOCITY, 0.0f, 0.0f, 0.0f);
    err = alGetError();

    if (err != AL_NO_ERROR)
        clove_error("Error: Could not set openAL velocity \n");

    alSourcei(source->source, AL_LOOPING, AL_FALSE);
    err = alGetError();

    if (err != AL_NO_ERROR)
        clove_error("Error: Could not set openAL looping \n");
}

void audio_SourceCommon_setLooping(audio_SourceCommon *source, bool value){
    // The parameter used to be const, so this only told OpenAL and never
    // updated source->loop -- which is exactly what isLooping() reads back.
    source->loop = value;
    alSourcei(source->source, AL_LOOPING, value ? AL_TRUE : AL_FALSE);
}

void audio_SourceCommon_play(audio_SourceCommon *source) {
    if (source->source == 0) {
        return; /* silent: it ends as soon as it starts */
    }
    source->state = audio_SourceState_playing;
    alSourcePlay(source->source);
}

void audio_SourceCommon_stop(audio_SourceCommon *source) {
  source->state = audio_SourceState_stopped;
  alSourceStop(source->source);
}

/* mojoAL hands play() to its mixer thread, which then loads the source's
 * buffer into the source's SDL stream without a lock. Deleting the source
 * frees that stream, and lets go of the buffer, so a source dropped right
 * after play() took the mixer down with it: the mixer is kept out meanwhile.
 * Once deleted, it is stopped and has no stream or buffer, and the mixer
 * passes over it. */
void audio_SourceCommon_free(audio_SourceCommon *source) {
    audio_lockMixer();
    audio_SourceCommon_stop(source);
    alSourcei(source->source, AL_BUFFER, AL_NONE);
    alDeleteSources(1, &source->source);
    audio_unlockMixer();
}

audio_SourceState audio_SourceCommon_getState(audio_SourceCommon const *source) {
  ALint state;
  alGetSourcei(source->source, AL_SOURCE_STATE, &state);
  return state;
}

void audio_SourceCommon_pause(audio_SourceCommon *source) {
  if(source->state == audio_SourceState_playing) {
    alSourcePause(source->source);
    source->state = audio_SourceState_paused;
  }
}

void audio_SourceCommon_resume(audio_SourceCommon *source) {
  if(source->state == audio_SourceState_paused) {
    alSourcePlay(source->source);
    source->state = audio_SourceState_playing;
  }
}

bool audio_SourceCommon_isLooping(audio_SourceCommon const* source) {
    return source->loop;
}

bool audio_SourceCommon_isPlaying(audio_SourceCommon const* source) {
  return source->state == audio_SourceState_playing;
}

bool audio_SourceCommon_isStopped(audio_SourceCommon const* source) {
  return source->state == audio_SourceState_stopped;
}


bool audio_SourceCommon_isPaused(audio_SourceCommon const* source) {
  return source->state == audio_SourceState_paused;
}

void audio_SourceCommon_setVolume(audio_SourceCommon const* source, float gain) {
  alSourcef(source->source, AL_GAIN, gain);
}

float audio_SourceCommon_getVolume(audio_SourceCommon const *source) {
    float gain = 1.0f; /* what OpenAL starts with, and a silent source says */
    alGetSourcef(source->source, AL_GAIN, &gain);
    return gain;
}

float audio_SourceCommon_getPitch(audio_SourceCommon const *source) {
    float gain = 1.0f;
    alGetSourcef(source->source, AL_PITCH, &gain);
    return gain;
}

void audio_SourceCommon_setPitch(audio_SourceCommon const* source, float gain) {
  alSourcef(source->source, AL_PITCH, gain);
}

void audio_SourceCommon_setVelocity(audio_SourceCommon const* source, float x, float y, float z){
  alSource3f(source->source, AL_VELOCITY, x, y, z);
}

void audio_SourceCommon_setPosition(audio_SourceCommon const* source, float x, float y, float z){
  //In order to have this working you need to have a mono sound file!
  //alSourcei(source->source, AL_SOURCE_RELATIVE, AL_FALSE);
  //alListener3f(AL_POSITION, x, y, z);
  //float vec[6] = {x, y, z, 0.0f, 1.0f, 0.0f};
  //alListenerfv(AL_ORIENTATION, vec);
  alSource3f(source->source, AL_POSITION, x, y, z);
}
