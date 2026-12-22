/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "../include/audiorecording.h"

#include <stdlib.h>
#include <string.h>

#include "../include/streamsource.h"
#include "../include/utils.h"

enum { FIRST_CAPACITY = 32 };

typedef struct {
    void *source;
    const audio_SourceKind *kind;
} Entry;

static struct {
    Entry *entries;
    int count;
    int capacity;
    bool recording;
} moduleData;

void audio_registerSource(void *source, const audio_SourceKind *kind) {
    if (moduleData.count == moduleData.capacity) {
        const int capacity = moduleData.capacity ? moduleData.capacity * 2 : FIRST_CAPACITY;
        Entry *grown = realloc(moduleData.entries, (size_t)capacity * sizeof *grown);
        if (!grown) {
            clove_error("audio: out of memory listing a source\n");
            return; /* it plays all the same; a recording does not set it aside */
        }
        moduleData.entries = grown;
        moduleData.capacity = capacity;
    }
    moduleData.entries[moduleData.count++] = (Entry){source, kind};
}

void audio_forgetSource(void *source) {
    for (int i = 0; i < moduleData.count; ++i) {
        if (moduleData.entries[i].source == source) {
            moduleData.entries[i] = moduleData.entries[--moduleData.count];
            break;
        }
    }
    if (moduleData.count == 0) {
        free(moduleData.entries);
        moduleData.entries = NULL;
        moduleData.capacity = 0;
    }
}

/* The mixer is kept out first, so every source is noted at the same instant.
 * Then it runs once with everything stopped: a source it still had listed
 * would not start again from where it is told to (see primeQueue()). */
bool audio_recordBegin(void) {
    if (moduleData.recording) {
        return false;
    }
    moduleData.recording = true;
    audio_outputDivert(true);
    for (int i = 0; i < moduleData.count; ++i) {
        moduleData.entries[i].kind->setAside(moduleData.entries[i].source);
    }
    audio_outputFlush();
    return true;
}

void audio_recordEnd(void) {
    if (!moduleData.recording) {
        return;
    }
    moduleData.recording = false;
    for (int i = 0; i < moduleData.count; ++i) {
        moduleData.entries[i].kind->silence(moduleData.entries[i].source);
    }
    audio_outputFlush();
    for (int i = 0; i < moduleData.count; ++i) {
        moduleData.entries[i].kind->bringBack(moduleData.entries[i].source);
    }
    audio_outputDivert(false);
}

void audio_recordPull(float *samples, int frames) {
    memset(samples, 0, (size_t)frames * AUDIO_RECORD_CHANNELS * sizeof *samples);
    if (moduleData.recording) {
        audio_updateStreams();
        audio_outputPull(samples, frames);
    }
}
