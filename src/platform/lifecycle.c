/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "lifecycle.h"

/* Events that arrived while the script could not be called. A handful at
 * most in practice (background + foreground is four); if it ever fills, the
 * oldest are kept and later ones dropped, which loses callbacks but never
 * the background state -- that is tracked separately, below. */
#define PENDING_MAX 32

/* Where the app is, as far as delivered events go. SDL on iOS reports every
 * transition twice -- from the UIScene delegate and again from the
 * UIApplication notifications it also observes -- so an event that does not
 * move the app from one of these to another is dropped, and a game hears
 * each change once. */
typedef enum {
    PHASE_ACTIVE,    /* on screen, in front (the start) */
    PHASE_INACTIVE,  /* on screen or about to be, not in front */
    PHASE_BACKGROUND /* off screen */
} Phase;

static struct {
    lifecycle_Handler handler;
    bool installed;
    Phase phase; /* guarded by lock */

    /* 1 while off screen. Written by the watch (any thread), read by the
     * main loop. */
    SDL_AtomicInt background;

    /* Main thread only: inside lifecycle_beginPump/endPump, and not already
     * running the handler (a handler that pumps must not nest). */
    bool pumping;
    bool dispatching;

    SDL_SpinLock lock; /* guards the ring below */
    lifecycle_Event pending[PENDING_MAX];
    int head;
    int count;
} moduleData;

bool lifecycle_isLifecycleEvent(Uint32 type) {
    switch (type) {
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
    case SDL_EVENT_WILL_ENTER_FOREGROUND:
    case SDL_EVENT_DID_ENTER_FOREGROUND:
    case SDL_EVENT_LOW_MEMORY:
    case SDL_EVENT_TERMINATING:
        return true;
    default:
        return false;
    }
}

static bool to_lifecycle(Uint32 type, lifecycle_Event *out) {
    switch (type) {
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
        *out = LIFECYCLE_WILL_ENTER_BACKGROUND;
        return true;
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        *out = LIFECYCLE_DID_ENTER_BACKGROUND;
        return true;
    case SDL_EVENT_WILL_ENTER_FOREGROUND:
        *out = LIFECYCLE_WILL_ENTER_FOREGROUND;
        return true;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        *out = LIFECYCLE_DID_ENTER_FOREGROUND;
        return true;
    case SDL_EVENT_LOW_MEMORY:
        *out = LIFECYCLE_LOW_MEMORY;
        return true;
    case SDL_EVENT_TERMINATING:
        *out = LIFECYCLE_TERMINATING;
        return true;
    default:
        return false;
    }
}

/* lock held */
static void push_locked(lifecycle_Event event) {
    if (moduleData.count < PENDING_MAX) {
        moduleData.pending[(moduleData.head + moduleData.count) % PENDING_MAX] = event;
        moduleData.count++;
    }
}

/* Leaving: WILL_ENTER_BACKGROUND (the app is inactive) and then
 * DID_ENTER_BACKGROUND. Lock held; false for a repeat. */
static bool leave_locked(lifecycle_Event event) {
    if (event == LIFECYCLE_WILL_ENTER_BACKGROUND) {
        if (moduleData.phase != PHASE_ACTIVE) {
            return false;
        }
        moduleData.phase = PHASE_INACTIVE;
        push_locked(event);
        return true;
    }
    if (moduleData.phase == PHASE_ACTIVE) {
        push_locked(LIFECYCLE_WILL_ENTER_BACKGROUND);
    }
    if (moduleData.phase == PHASE_BACKGROUND) {
        return false;
    }
    moduleData.phase = PHASE_BACKGROUND;
    SDL_SetAtomicInt(&moduleData.background, 1);
    push_locked(event);
    return true;
}

/* Coming back: WILL_ENTER_FOREGROUND (inactive again) and then
 * DID_ENTER_FOREGROUND. Lock held; false for a repeat, which includes the
 * DID_ENTER_FOREGROUND at launch: the app is already active. */
static bool come_back_locked(lifecycle_Event event) {
    if (event == LIFECYCLE_WILL_ENTER_FOREGROUND) {
        if (moduleData.phase != PHASE_BACKGROUND) {
            return false;
        }
        moduleData.phase = PHASE_INACTIVE;
        SDL_SetAtomicInt(&moduleData.background, 0);
        push_locked(event);
        return true;
    }
    if (moduleData.phase == PHASE_BACKGROUND) {
        SDL_SetAtomicInt(&moduleData.background, 0);
        push_locked(LIFECYCLE_WILL_ENTER_FOREGROUND);
    }
    if (moduleData.phase == PHASE_ACTIVE) {
        return false;
    }
    moduleData.phase = PHASE_ACTIVE;
    push_locked(event);
    return true;
}

/* Queues the event if it changes the phase, with the step before it if that
 * one never came (a DID without its WILL), so the handler always sees whole
 * transitions. Returns false for a repeat. */
static bool push_transition(lifecycle_Event event) {
    bool queued = true;
    SDL_LockSpinlock(&moduleData.lock);
    switch (event) {
    case LIFECYCLE_WILL_ENTER_BACKGROUND:
    case LIFECYCLE_DID_ENTER_BACKGROUND:
        queued = leave_locked(event);
        break;
    case LIFECYCLE_WILL_ENTER_FOREGROUND:
    case LIFECYCLE_DID_ENTER_FOREGROUND:
        queued = come_back_locked(event);
        break;
    case LIFECYCLE_LOW_MEMORY:
    case LIFECYCLE_TERMINATING:
        push_locked(event); /* not transitions: every one counts */
        break;
    }
    SDL_UnlockSpinlock(&moduleData.lock);
    return queued;
}

static bool pop_pending(lifecycle_Event *event) {
    bool got = false;
    SDL_LockSpinlock(&moduleData.lock);
    if (moduleData.count > 0) {
        *event = moduleData.pending[moduleData.head];
        moduleData.head = (moduleData.head + 1) % PENDING_MAX;
        moduleData.count--;
        got = true;
    }
    SDL_UnlockSpinlock(&moduleData.lock);
    return got;
}

void lifecycle_dispatchPending(void) {
    if (!moduleData.handler || moduleData.dispatching || !SDL_IsMainThread()) {
        return;
    }
    moduleData.dispatching = true;
    lifecycle_Event event;
    while (pop_pending(&event)) {
        moduleData.handler(event);
    }
    moduleData.dispatching = false;
}

/* Called by SDL for every event, from whichever thread sent it; everything
 * that is not ours returns at once. The return value is ignored for
 * watches. */
static bool SDLCALL lifecycle_watch(void *userdata, SDL_Event *sdl_event) {
    (void)userdata;
    lifecycle_Event event;
    if (!to_lifecycle(sdl_event->type, &event)) {
        return true;
    }

    /* The background state changes in here, before the handler runs, so
     * that even if the handler has to wait the main loop already knows not
     * to draw. */
    if (!push_transition(event)) {
        return true;
    }

    /* On iOS this is the usual case: UIKit calls the scene delegate while
     * the main loop sits in SDL_PollEvent, so the game hears about it
     * inside the OS callback, which is the time the OS gives it. */
    if (moduleData.pumping && SDL_IsMainThread()) {
        lifecycle_dispatchPending();
    }
    return true;
}

void lifecycle_init(lifecycle_Handler handler) {
    moduleData.handler = handler;
    moduleData.head = 0;
    moduleData.count = 0;
    moduleData.pumping = false;
    moduleData.dispatching = false;
    moduleData.phase = PHASE_ACTIVE;
    SDL_SetAtomicInt(&moduleData.background, 0);
    if (!moduleData.installed) {
        moduleData.installed = SDL_AddEventWatch(lifecycle_watch, NULL);
    }
}

void lifecycle_quit(void) {
    if (moduleData.installed) {
        SDL_RemoveEventWatch(lifecycle_watch, NULL);
        moduleData.installed = false;
    }
    moduleData.handler = NULL;
    SDL_LockSpinlock(&moduleData.lock);
    moduleData.count = 0;
    SDL_UnlockSpinlock(&moduleData.lock);
}

bool lifecycle_inBackground(void) { return SDL_GetAtomicInt(&moduleData.background) != 0; }

void lifecycle_beginPump(void) {
    lifecycle_dispatchPending();
    moduleData.pumping = true;
}

void lifecycle_endPump(void) { moduleData.pumping = false; }
