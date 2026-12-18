/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "../include/audiodevice.h"

/* The logical device mojoAL plays through, and the format it mixes in. CLove
 * makes one OpenAL context. Both are set and read on the main thread: mojoAL
 * asks when it creates the context, and again from an SDL event watcher, which
 * runs where SDL pumps events. */
static struct {
    SDL_AudioDeviceID device;
    SDL_AudioSpec spec;
} moduleData;

/* mojoAL calls this once, right after it opens the stream it mixes into. The
 * stream's own end is in the format mojoAL chose for the context. */
SDL_AudioDeviceID SDLCALL audio_getStreamDevice(SDL_AudioStream *stream) {
    SDL_AudioSpec spec;
    const SDL_AudioDeviceID device = SDL_GetAudioStreamDevice(stream);
    if (device && SDL_GetAudioStreamFormat(stream, &spec, NULL)) {
        moduleData.device = device;
        moduleData.spec = spec;
    }
    return device;
}

/* After SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED mojoAL asks for the device's
 * format and switches the context to it, all but the frame size, which it
 * keeps: with more channels than before, each mix then writes past the end of
 * its buffer (2 to 8 channels: four times its size). Answering with the
 * context's own format leaves the context as it is, and SDL's stream, already
 * connected to the new device, converts. */
bool SDLCALL audio_getDeviceFormat(SDL_AudioDeviceID devid, SDL_AudioSpec *spec,
                                   int *sample_frames) {
    if (!SDL_GetAudioDeviceFormat(devid, spec, sample_frames)) {
        return false;
    }
    if (devid != 0 && devid == moduleData.device) {
        *spec = moduleData.spec;
    }
    return true;
}
