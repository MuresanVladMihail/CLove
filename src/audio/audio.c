/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include <stdio.h>

#include "../3rdparty/mojoAL/AL/al.h"
#include "../3rdparty/mojoAL/AL/alc.h"

#include "../include/utils.h"
#include "../include/audio.h"
#include "../include/audiooutput.h"
#include "../include/streamsource.h"

static struct {
    ALCdevice *device;
    ALCcontext *context;
    bool suspended; /* audio_suspend(): the app is in the background */
} moduleData;

static int check_openal_alc_error(ALCdevice *device, const char *where)
{
    const ALCenum err = alcGetError(device);
    if (err != AL_NONE) {
        printf("ALC Error at %s! %s (%u)\n", where, alcGetString(device, err), (unsigned int) err);
        return 1;
    }
    return 0;
}

void audio_init(bool stats) {
    audio_outputInit();
    /* The stream list exists even when there is no sound, so the engine can
     * run silent: on iOS the device or the context can fail to come up (a
     * launch during an audio interruption), and the game should still start. */
    audio_StreamInit();
    moduleData.device = alcOpenDevice(NULL);
    check_openal_alc_error(moduleData.device, "alcOpenDevice");
    if (!moduleData.device) {
        clove_error("Couldn't open OpenAL default device: the game runs without sound.\n");
        return;
    }
    moduleData.context = alcCreateContext(moduleData.device, NULL);
    check_openal_alc_error(moduleData.device, "alcCreateContext");
    if (!moduleData.context) {
        clove_error("Couldn't create OpenAL context: the game runs without sound.\n");
        alcCloseDevice(moduleData.device);
        moduleData.device = NULL; /* audio_close() must not close it again */
        return;
    }

    alcMakeContextCurrent(moduleData.context);
    check_openal_alc_error(moduleData.device, "alcMakeContextCurrent");

    if (stats > 0) {
        clove_error("OpenAL version: %s\n", alGetString(AL_VERSION));
    }
}

/* The app left the screen: stop making sound, and keep every source where
 * it is. mojoAL has no device-pause extension (ALC_SOFT_pause_device), but
 * suspending the context is plain OpenAL and in mojoAL it stops the mixer
 * outright: nothing is mixed, so no source advances -- static or streaming,
 * playing or not -- and processing the context again carries on from the
 * same sample. Sources the script paused stay paused; the ones it left
 * playing play on. SDL keeps the audio device itself open (silence), and on
 * a phone the OS suspends the whole app shortly after anyway (the Simulator
 * keeps an app with an open device running, idle in the background wait).
 *
 * A system interruption (a phone call, an alarm) is SDL's business: its
 * CoreAudio backend pauses the device when the interruption begins and
 * restarts it when it ends or the app becomes active again. */
void audio_suspend(void) {
    if (moduleData.context && !moduleData.suspended) {
        alcSuspendContext(moduleData.context);
        check_openal_alc_error(moduleData.device, "alcSuspendContext");
        moduleData.suspended = true;
    }
}

void audio_resume(void) {
    if (moduleData.context && moduleData.suspended) {
        alcProcessContext(moduleData.context);
        check_openal_alc_error(moduleData.device, "alcProcessContext");
        moduleData.suspended = false;
    }
}

bool audio_isSuspended(void) { return moduleData.suspended; }

/* Without a context nothing can make a sound: no OpenAL source or buffer can
 * be made, and every OpenAL call returns without an answer. The sources a
 * script makes then are silent (staticsource.c, streamsource.c). */
bool audio_isAvailable(void) { return moduleData.context != NULL; }

void audio_setVolume(float value) {
	alListenerf(AL_GAIN, value);
}

void audio_close(void) {
    if (moduleData.context) {
        alcMakeContextCurrent(NULL);
        check_openal_alc_error(moduleData.device, "alcMakeContextCurrent(NULL)");
        alcDestroyContext(moduleData.context);
        check_openal_alc_error(moduleData.device, "alcDestroyContext");
        moduleData.context = NULL;
    }
    audio_outputClose();
    if (moduleData.device) {
        alcCloseDevice(moduleData.device);
        check_openal_alc_error(NULL, "alcCloseDevice");
        moduleData.device = NULL;
    }
    moduleData.suspended = false;
}
