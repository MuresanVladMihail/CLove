/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "../include/audiooutput.h"

#include <math.h>
#include <string.h>

/* The gain is worked out once per block and ramps linearly across it. Looking
 * one block ahead is what lets it come down before a peak rather than at it;
 * that delays the output by two blocks, 2.9 ms at 44.1 kHz. */
#define BLOCK_FRAMES 64
#define MAX_CHANNELS 8
/* Holding the gain between the crests of a low note, and letting go slowly
 * after it, keeps the limiter from following the waveform (distortion) and
 * from being heard letting go (pumping). */
#define HOLD_SECONDS 0.02f
#define RELEASE_SECONDS 0.2f
/* Within this of unity, the gain goes the rest of the way and the mix passes
 * untouched again. */
#define UNITY_GAIN 0.9999f
/* Frames per pass through the limiter, from mojoAL's stream to the device's. */
#define CHUNK_FRAMES 1024
/* Frames per pass of the mixer for a recording: how much later than asked a
 * sound can start in it, 1.5 ms at 44.1 kHz. */
#define SLICE_FRAMES 64

/* Audio thread only. */
typedef struct {
    int channels;
    int rate;
    float delay[2][BLOCK_FRAMES * MAX_CHANNELS];
    float needed[2]; /* the gain each delayed block needs to stay within full scale */
    int current;     /* the block being played, and refilled with new input */
    int frame;       /* how far into it */
    float peak;      /* of the input that has gone into it so far */
    float gainFrom, gainTo;
    int hold;
    int holdBlocks;
    float release;
} Limiter;

static struct {
    SDL_AudioStream *stream;       /* to the device */
    SDL_AudioStream *mix;          /* what mojoAL mixes into instead, for the limiter to read */
    SDL_AudioStreamCallback mixer; /* mojoAL's, and its argument */
    void *mixerData;
    SDL_AudioStream *capture; /* to a recording instead of the device, while there is one */
    SDL_AtomicInt limiterEnabled;
    /* Peaks as the bits of a float: for values from 0 up those sort the way
     * the floats do, so an atomic int can keep the highest. */
    SDL_AtomicInt mixedPeak;
    SDL_AtomicInt outputPeak;
    Limiter limiter;
} moduleData;

static void peak_raise(SDL_AtomicInt *peak, float value) {
    int bits, old;
    memcpy(&bits, &value, sizeof bits);
    do {
        old = SDL_GetAtomicInt(peak);
        if (bits <= old) {
            return;
        }
    } while (!SDL_CompareAndSwapAtomicInt(peak, old, bits));
}

static float peak_take(SDL_AtomicInt *peak) {
    const int bits = SDL_SetAtomicInt(peak, 0);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static float peak_of(const float *samples, int count, float peak) {
    for (int i = 0; i < count; ++i) {
        const float level = fabsf(samples[i]);
        if (level > peak) {
            peak = level;
        }
    }
    return peak;
}

static void limiter_reset(Limiter *l, int channels, int rate) {
    const float blocksPerSecond = (float)rate / BLOCK_FRAMES;
    memset(l, 0, sizeof *l);
    l->channels = channels;
    l->rate = rate;
    l->needed[0] = l->needed[1] = 1.0f;
    l->gainFrom = l->gainTo = 1.0f;
    l->holdBlocks = (int)ceilf(HOLD_SECONDS * blocksPerSecond);
    l->release = 1.0f - expf(-1.0f / (RELEASE_SECONDS * blocksPerSecond));
}

/* A block of input is complete, and the one before it is next to be played. */
static void limiter_nextBlock(Limiter *l, bool enabled) {
    l->needed[l->current] = (enabled && l->peak > 1.0f) ? 1.0f / l->peak : 1.0f;
    l->peak = 0.0f;
    l->frame = 0;
    l->current = 1 - l->current;

    /* The gain where the two blocks meet has to suit both. Each block then
     * starts and ends within its limit, and so does the line between. */
    const float target = fminf(l->needed[0], l->needed[1]);
    l->gainFrom = l->gainTo;
    if (!enabled) {
        l->gainTo = 1.0f;
        l->hold = 0;
    } else if (target <= l->gainFrom) {
        l->gainTo = target;
        l->hold = l->holdBlocks;
    } else if (l->hold > 0) {
        l->hold--;
    } else {
        l->gainTo = fminf(target, l->gainFrom + (1.0f - l->gainFrom) * l->release);
        if (l->gainTo > UNITY_GAIN) {
            l->gainTo = 1.0f; /* all the way, so the mix passes untouched again */
        }
    }
}

static void limiter_process(Limiter *l, float *samples, int frames, bool enabled) {
    while (frames > 0) {
        const int n = SDL_min(frames, BLOCK_FRAMES - l->frame);
        const int count = n * l->channels;
        float *delayed = l->delay[l->current] + l->frame * l->channels;

        l->peak = peak_of(samples, count, l->peak);
        for (int i = 0; i < count; ++i) {
            const float in = samples[i];
            samples[i] = delayed[i];
            delayed[i] = in;
        }

        if (l->gainFrom < 1.0f || l->gainTo < 1.0f) {
            const float step = (l->gainTo - l->gainFrom) / BLOCK_FRAMES;
            for (int i = 0; i < n; ++i) {
                const float gain = l->gainFrom + step * (float)(l->frame + i + 1);
                for (int c = 0; c < l->channels; ++c) {
                    float *s = &samples[i * l->channels + c];
                    *s *= gain;
                    /* Rounding can leave a limited peak a hair over. */
                    if (enabled) {
                        *s = SDL_clamp(*s, -1.0f, 1.0f);
                    }
                }
            }
        }

        samples += count;
        frames -= n;
        l->frame += n;
        if (l->frame == BLOCK_FRAMES) {
            limiter_nextBlock(l, enabled);
        }
    }
}

/* Gets the limiter and mojoAL's stream ready for the format of the device
 * stream's near end. mojoAL sets that, again when the player switches to other
 * headphones. With `stream` locked, as for everything down to mix_into(). */
static bool follow_format(SDL_AudioStream *stream, SDL_AudioSpec *spec) {
    Limiter *l = &moduleData.limiter;
    if (!SDL_GetAudioStreamFormat(stream, spec, NULL)) {
        return false;
    }
    if (l->channels != spec->channels || l->rate != spec->freq) {
        SDL_ClearAudioStream(moduleData.mix);
        SDL_SetAudioStreamFormat(moduleData.mix, spec, spec);
        limiter_reset(l, spec->channels, spec->freq);
    }
    return true;
}

/* Has mojoAL mix `additional` bytes, and passes them on limited to `out`.
 * Returns how many there were: none while the context is suspended. */
static int mix_into(SDL_AudioStream *out, int channels, int additional, int total) {
    static float samples[CHUNK_FRAMES * MAX_CHANNELS];
    int bytes;
    int mixed = 0;

    moduleData.mixer(moduleData.mixerData, moduleData.mix, additional, total);

    while ((bytes = SDL_GetAudioStreamData(moduleData.mix, samples, sizeof samples)) > 0) {
        const int count = bytes / (int)sizeof(float);
        peak_raise(&moduleData.mixedPeak, peak_of(samples, count, 0.0f));
        limiter_process(&moduleData.limiter, samples, count / channels,
                        SDL_GetAtomicInt(&moduleData.limiterEnabled) != 0);
        peak_raise(&moduleData.outputPeak, peak_of(samples, count, 0.0f));
        SDL_PutAudioStreamData(out, samples, bytes);
        mixed += bytes;
    }
    return mixed;
}

/* The device wants more audio. SDL calls this on the audio thread, with
 * `stream` locked, and plays silence when it is given nothing. */
static void SDLCALL output_callback(void *userdata, SDL_AudioStream *stream, int additional,
                                    int total) {
    SDL_AudioSpec spec;
    (void)userdata;
    if (!moduleData.capture && follow_format(stream, &spec)) {
        mix_into(stream, spec.channels, additional, total);
    }
}

SDL_AudioStream *SDLCALL audio_openDeviceStream(SDL_AudioDeviceID device, const SDL_AudioSpec *spec,
                                                SDL_AudioStreamCallback callback, void *userdata) {
    /* mojoAL records through here too, and may mix in more channels than the
     * limiter has room for. Neither goes through it. */
    const bool playback =
        device == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK || SDL_IsAudioDevicePlayback(device);
    if (!playback || spec->channels > MAX_CHANNELS) {
        return SDL_OpenAudioDeviceStream(device, spec, callback, userdata);
    }

    moduleData.mix = SDL_CreateAudioStream(spec, spec);
    if (!moduleData.mix) {
        return NULL;
    }
    moduleData.mixer = callback;
    moduleData.mixerData = userdata;
    moduleData.limiter.channels = 0; /* output_callback() sets it up */
    moduleData.stream = SDL_OpenAudioDeviceStream(device, spec, output_callback, NULL);
    if (!moduleData.stream) {
        audio_outputClose();
    }
    return moduleData.stream;
}

void audio_outputInit(void) {
    SDL_SetAtomicInt(&moduleData.limiterEnabled, 1);
    SDL_SetAtomicInt(&moduleData.mixedPeak, 0);
    SDL_SetAtomicInt(&moduleData.outputPeak, 0);
}

void audio_outputClose(void) {
    SDL_DestroyAudioStream(moduleData.capture);
    moduleData.capture = NULL;
    SDL_DestroyAudioStream(moduleData.mix);
    moduleData.mix = NULL;
    moduleData.stream = NULL; /* mojoAL closes that one */
}

void audio_setLimiterEnabled(bool enabled) {
    SDL_SetAtomicInt(&moduleData.limiterEnabled, enabled ? 1 : 0);
}

bool audio_isLimiterEnabled(void) { return SDL_GetAtomicInt(&moduleData.limiterEnabled) != 0; }

void audio_takePeaks(float *mixed, float *output) {
    const float m = peak_take(&moduleData.mixedPeak);
    const float o = peak_take(&moduleData.outputPeak);
    if (mixed) {
        *mixed = m;
    }
    if (output) {
        *output = o;
    }
}

/* mojoAL mixes inside this stream's callback, which SDL runs with the stream
 * locked. Without a device there is no stream and no mixer to keep out. */
void audio_lockMixer(void) {
    if (moduleData.stream) {
        SDL_LockAudioStream(moduleData.stream);
    }
}

void audio_unlockMixer(void) {
    if (moduleData.stream) {
        SDL_UnlockAudioStream(moduleData.stream);
    }
}

void audio_outputDivert(bool diverted) {
    static const SDL_AudioSpec recorded = {SDL_AUDIO_F32, AUDIO_RECORD_CHANNELS, AUDIO_RECORD_RATE};
    if (!moduleData.stream) {
        return;
    }
    audio_lockMixer();
    SDL_DestroyAudioStream(moduleData.capture);
    moduleData.capture = diverted ? SDL_CreateAudioStream(&recorded, &recorded) : NULL;
    moduleData.limiter.channels = 0; /* follow_format() starts it, and the mix, afresh */
    audio_unlockMixer();
}

/* One pass of the mixer into the recording, silence if it gives nothing. */
static bool mix_slice(void) {
    static const float silence[SLICE_FRAMES * MAX_CHANNELS];
    SDL_AudioSpec spec;
    if (!follow_format(moduleData.stream, &spec) ||
        !SDL_SetAudioStreamFormat(moduleData.capture, &spec, NULL)) {
        return false;
    }
    const int bytes = SLICE_FRAMES * spec.channels * (int)sizeof(float);
    return mix_into(moduleData.capture, spec.channels, bytes, bytes) > 0 ||
           SDL_PutAudioStreamData(moduleData.capture, silence, bytes);
}

void audio_outputPull(float *samples, int frames) {
    const int bytes = frames * AUDIO_RECORD_CHANNELS * (int)sizeof(float);
    if (!moduleData.capture) {
        return;
    }
    audio_lockMixer();
    while (SDL_GetAudioStreamAvailable(moduleData.capture) < bytes && mix_slice()) {
    }
    SDL_GetAudioStreamData(moduleData.capture, samples, bytes);
    audio_unlockMixer();
}

void audio_outputFlush(void) {
    if (!moduleData.capture) {
        return;
    }
    audio_lockMixer();
    mix_slice();
    SDL_ClearAudioStream(moduleData.capture);
    moduleData.limiter.channels = 0;
    audio_unlockMixer();
}
