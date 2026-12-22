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

/* Multitouch: the fingers on a touch screen, LOVE-style.
 *
 * SDL numbers a finger with a 64-bit id that means nothing to a script and is
 * not reused in any useful order. A script gets a small integer instead: the
 * lowest one not held by another finger, starting at 1, and the same number
 * for as long as that finger stays down. So the first finger is 1, a second
 * one is 2, and if 1 lifts while 2 stays, the next finger down is 1 again.
 *
 * Positions are in the pixels love.graphics.getWidth()/getHeight() answer in
 * (SDL reports a finger as 0..1 of the window), so a touch lands where it is
 * drawn -- the same space the mouse callbacks use.
 *
 * Only touch screens count. A Mac trackpad also reports fingers to SDL, but in
 * trackpad coordinates that have nothing to do with the window, so those are
 * left out; so is anything else SDL calls an indirect touch device. */

/* More fingers than this at once are ignored until some lift. */
#define TOUCH_MAX_FINGERS 16

typedef struct {
    int id;         /* 1, 2, ...: stable while the finger is down */
    double x, y;    /* pixels, to 1/100 */
    float pressure; /* 0..1; 1 where the hardware cannot tell (LOVE's rule) */
    bool pen;       /* a pen's tip (an Apple Pencil on an iPad), not a finger */
} touch_Touch;

/* Before the window opens. CLOVE_MOUSE_TOUCH=1 in the environment makes SDL
 * report the mouse as a finger too (SDL_HINT_MOUSE_TOUCH_EVENTS), so touch
 * code can be tried on a desktop without a touch screen. */
void touch_init(void);

/* SDL_EVENT_FINGER_DOWN / MOTION / UP / CANCELED -> the table below and the
 * love_touchpressed / love_touchmoved / love_touchreleased callbacks.
 * A cancelled finger is released (iOS cancels touches when, say, a system
 * gesture or an alert takes them over). Other events are ignored. */
void touch_handleEvent(const SDL_Event *event);

/* Lifts every finger still down, calling love_touchreleased for each: used
 * when the app leaves the screen, so a game is not left with a finger that
 * will never come up. */
void touch_releaseAll(void);

/* The fingers down now, by id, at most `max` of them; returns how many. */
int touch_getTouches(touch_Touch *out, int max);

/* Where finger `id` is; false if no finger with that id is down. */
bool touch_getPosition(int id, double *x, double *y);
