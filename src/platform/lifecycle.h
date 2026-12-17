/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stdbool.h>

#include "../3rdparty/SDL3/include/SDL3/SDL.h"

/* The app's life as a phone OS runs it: it goes to the background and comes
 * back, it is told memory is short, it is told it is about to be killed.
 * See docs/IOS_PORT.md, section 2.6.
 *
 * SDL3 does not put these events in the queue. It hands them to event
 * watchers, from inside the OS callback that announced them (on iOS, the
 * UIScene delegate on the main thread), because that is the only moment the
 * OS guarantees: an app that keeps drawing after it entered the background is
 * killed, and one that is suspended may never run again. So this module
 * watches for them, and a main activity reacts through one handler.
 *
 * The handler runs on the main thread, and only where calling into the script
 * is safe: right away if the event arrives while the main loop is waiting in
 * the event pump (lifecycle_beginPump/endPump around SDL_PollEvent), which is
 * where UIKit delivers them; otherwise it is queued and runs at the next
 * lifecycle_dispatchPending(). Whether the app is in the background is known
 * at once either way, from any thread, through lifecycle_inBackground().
 *
 * SDL on iOS announces every transition twice (UIScene delegate and
 * UIApplication notification); the handler hears each once. A transition
 * that skips a step (DID_ENTER_BACKGROUND with no WILL first) gets the
 * missing step delivered ahead of it.
 *
 * Desktop SDL never sends these events, so on desktop nothing here does
 * anything unless a test pushes them (tests/input/events.c). */

typedef enum {
    LIFECYCLE_WILL_ENTER_BACKGROUND,   /* iOS: the scene resigns active   */
    LIFECYCLE_DID_ENTER_BACKGROUND,    /* off screen: no more GL          */
    LIFECYCLE_WILL_ENTER_FOREGROUND,   /* about to be on screen again     */
    LIFECYCLE_DID_ENTER_FOREGROUND,    /* iOS: the scene is active again  */
    LIFECYCLE_LOW_MEMORY,
    LIFECYCLE_TERMINATING
} lifecycle_Event;

typedef void (*lifecycle_Handler)(lifecycle_Event event);

/* Installs the SDL event watch. Call once SDL is initialised. */
void lifecycle_init(lifecycle_Handler handler);
/* Removes it; queued events are dropped. */
void lifecycle_quit(void);

/* True from DID_ENTER_BACKGROUND to WILL_ENTER_FOREGROUND: the app must not
 * draw, swap or touch GL. Set by the watch itself, so it is already true
 * when a game's love_draw would otherwise run once more. */
bool lifecycle_inBackground(void);

/* Bracket a call that pumps SDL events (SDL_PollEvent, SDL_WaitEvent*) from
 * the main loop: inside, an event is handled the moment it arrives. Outside
 * -- in a script callback that happens to pump, say -- it is queued, so the
 * script is never re-entered from the middle of itself. beginPump first runs
 * whatever was queued. */
void lifecycle_beginPump(void);
void lifecycle_endPump(void);

/* Runs queued events on the main thread, in the order they arrived. */
void lifecycle_dispatchPending(void);

/* True for the SDL event types this module owns. They are delivered through
 * the watch; if one also turns up in the queue (SDL_PushEvent puts it in
 * both), the pump must skip it. */
bool lifecycle_isLifecycleEvent(Uint32 type);
