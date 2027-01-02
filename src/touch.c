/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "include/touch.h"

#include <string.h>

#include "include/graphics.h"
#include "platform/haptics.h"

#ifdef USE_FH
#include "fhapi/touch.h"
#endif

/* Slot i holds the finger whose script id is i + 1, so taking the lowest free
 * slot is what hands out the lowest free id. */
typedef struct {
    bool down;
    SDL_TouchID device;
    SDL_FingerID finger;
    double x, y;
    float pressure;
    bool pen; /* the tip of a pen (an Apple Pencil), not a finger */
} Slot;

static struct {
    Slot slots[TOUCH_MAX_FINGERS];
} moduleData;

void touch_init(void) {
    memset(&moduleData, 0, sizeof(moduleData));

    /* Opt-in, for trying touch code with a mouse: SDL then reports the mouse
     * as one more finger (device SDL_MOUSE_TOUCHID). Nothing changes unless
     * it is asked for. */
    const char *mouse_touch = SDL_getenv("CLOVE_MOUSE_TOUCH");
    if (mouse_touch && SDL_strcmp(mouse_touch, "1") == 0) {
        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
    }
}

/* A trackpad's fingers are in trackpad space, not window space, and a game
 * written for a touch screen would read them as touches all over the window.
 * Everything else counts: a real screen, the mouse when CLOVE_MOUSE_TOUCH
 * asks for it, and devices SDL does not know (the test fixture's). */
static bool is_screen_touch(SDL_TouchID device) {
    if (device == SDL_MOUSE_TOUCHID) {
        return true;
    }
    SDL_TouchDeviceType type = SDL_GetTouchDeviceType(device);
    return type != SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE && type != SDL_TOUCH_DEVICE_INDIRECT_RELATIVE;
}

/* 0..1 of the window to pixels, rounded to a hundredth of a pixel and kept
 * in double all the way to the script: SDL's float carries noise in its last
 * bits (a tap at pixel 1672 came out as 1672.0001220703125, and a value
 * rounded in double but stored back in a float as 278.67001342773438),
 * which is no use to anyone and spoils logs. */
static double to_pixels(float normalized, double size) {
    static const double steps_per_pixel = 100.0;
    double v = (double)normalized * size;
    return SDL_round(v * steps_per_pixel) / steps_per_pixel;
}

static int find_slot(SDL_TouchID device, SDL_FingerID finger) {
    for (int i = 0; i < TOUCH_MAX_FINGERS; i++) {
        if (moduleData.slots[i].down && moduleData.slots[i].device == device &&
            moduleData.slots[i].finger == finger) {
            return i;
        }
    }
    return -1;
}

static int take_slot(SDL_TouchID device, SDL_FingerID finger) {
    for (int i = 0; i < TOUCH_MAX_FINGERS; i++) {
        if (!moduleData.slots[i].down) {
            moduleData.slots[i].down = true;
            moduleData.slots[i].device = device;
            moduleData.slots[i].finger = finger;
            return i;
        }
    }
    return -1;
}

/* The finger in a slot, as the script hears of it. */
static touch_Touch touch_at(int slot) {
    const Slot *s = &moduleData.slots[slot];
    touch_Touch t = {slot + 1, s->x, s->y, s->pressure, s->pen};
    return t;
}

/* One finger event in the script's units. */
typedef struct {
    double x, y, dx, dy;
    float pressure;
    bool pen;
} Finger;

/* SDL gives 0..1 of the window; the script draws in the pixels
 * love.graphics.getWidth()/getHeight() report. */
static Finger to_script(const SDL_TouchFingerEvent *f) {
    bool pen = f->touchID == SDL_PEN_TOUCHID;
    double w = (double)graphics_getWidth();
    double h = (double)graphics_getHeight();
    Finger p = {to_pixels(f->x, w), to_pixels(f->y, h), to_pixels(f->dx, w), to_pixels(f->dy, h),
                /* Most touch screens (and the Simulator) cannot measure
                 * pressure and report 0 for a finger that is plainly down;
                 * LOVE's rule is 1 then. A pen does measure it, and its 0 is
                 * the lightest touch. */
                pen || f->pressure > 0.0f ? f->pressure : 1.0f, pen};
    return p;
}

/* A finger went down -- or moved without our having seen it go down (it was
 * down before the window had focus, say), which starts it, so it is not lost.
 * slot: the finger's, or -1 if it has none yet. */
static void finger_down(const SDL_TouchFingerEvent *f, int slot, const Finger *p) {
    if (slot < 0) {
        slot = take_slot(f->touchID, f->fingerID);
    }
    if (slot < 0) {
        return; /* more fingers than TOUCH_MAX_FINGERS */
    }
    Slot *s = &moduleData.slots[slot];
    s->x = p->x;
    s->y = p->y;
    s->pressure = p->pressure;
    s->pen = p->pen;
#ifdef USE_FH
    fh_touch_pressed(touch_at(slot), p->dx, p->dy);
#endif
}

/* Moved, lifted or cancelled: the finger in `slot` is down. A lifting finger
 * reads 0 on every screen, so it is reported with the pressure it last had.
 * The id is free again only after the callback, so the script can still ask
 * love.touch.getPosition() about it in there. */
static void finger_update(Uint32 type, int slot, const Finger *p) {
    Slot *s = &moduleData.slots[slot];
    s->x = p->x;
    s->y = p->y;
    if (type == SDL_EVENT_FINGER_MOTION) {
        s->pressure = p->pressure;
#ifdef USE_FH
        fh_touch_moved(touch_at(slot), p->dx, p->dy);
#endif
        return;
    }
#ifdef USE_FH
    fh_touch_released(touch_at(slot), p->dx, p->dy, type == SDL_EVENT_FINGER_CANCELED);
#endif
    s->down = false;
}

void touch_handleEvent(const SDL_Event *event) {
    const SDL_TouchFingerEvent *f = &event->tfinger;
    switch (event->type) {
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        break;
    default:
        return;
    }
    if (!is_screen_touch(f->touchID)) {
        return;
    }

    Finger p = to_script(f);
    int slot = find_slot(f->touchID, f->fingerID);
    if (event->type == SDL_EVENT_FINGER_DOWN ||
        (slot < 0 && event->type == SDL_EVENT_FINGER_MOTION)) {
        haptics_prepare();
        finger_down(f, slot, &p);
    } else if (slot >= 0) {
        finger_update(event->type, slot, &p);
    }
    /* else up / moved / cancelled for a finger that is not down */
}

void touch_releaseAll(void) {
    for (int i = 0; i < TOUCH_MAX_FINGERS; i++) {
        Slot *s = &moduleData.slots[i];
        if (!s->down) {
            continue;
        }
#ifdef USE_FH
        fh_touch_released(touch_at(i), 0.0, 0.0, true);
#endif
        s->down = false;
    }
}

int touch_getTouches(touch_Touch *out, int max) {
    int n = 0;
    for (int i = 0; i < TOUCH_MAX_FINGERS && n < max; i++) {
        const Slot *s = &moduleData.slots[i];
        if (!s->down) {
            continue;
        }
        out[n++] = touch_at(i);
    }
    return n;
}

bool touch_getPosition(int id, double *x, double *y) {
    if (id < 1 || id > TOUCH_MAX_FINGERS || !moduleData.slots[id - 1].down) {
        return false;
    }
    *x = moduleData.slots[id - 1].x;
    *y = moduleData.slots[id - 1].y;
    return true;
}
