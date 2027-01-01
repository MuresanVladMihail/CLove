/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* love.touch: the fingers on a touch screen (src/touch.c).
 *
 * Callbacks, all optional -- a game that does not define them sees fingers
 * only as the mouse SDL synthesizes from the first one:
 *
 *     love_touchpressed(t)     t = [id, x, y, dx, dy, pressure, pen]
 *     love_touchmoved(t)
 *     love_touchreleased(t)    t = [id, x, y, dx, dy, pressure, pen, canceled]
 *
 * Polling:
 *
 *     love.touch.getTouches()     -> [[id, x, y, pressure, pen], ...]  by id
 *     love.touch.getPosition(id)  -> [x, y], or null if that finger is up
 */

#include "touch.h"

#include "callback.h"

#include "../include/touch.h"
#include "../include/utils.h"

#include "../3rdparty/FH/src/value.h"

static struct {
    struct fh_program *prog;
} moduleData;

/* The callbacks' t = [id, x, y, dx, dy, pressure, pen]. */
enum { TOUCH_ID, TOUCH_X, TOUCH_Y, TOUCH_DX, TOUCH_DY, TOUCH_PRESSURE, TOUCH_PEN, TOUCH_ARG_COUNT };
/* Only the release callback carries the extra flag. */
enum { TOUCH_CANCELED = TOUCH_ARG_COUNT, RELEASE_ARG_COUNT };
/* One entry of getTouches(): [id, x, y, pressure, pen]. */
enum { POLL_ID, POLL_X, POLL_Y, POLL_PRESSURE, POLL_PEN, POLL_ARG_COUNT };

/* id is an integer (it is a key, and "${id}" should print 1, not 1.0); the
 * rest are numbers in pixels, like the mouse. */
static void call_touch(const char *name, touch_Touch touch, double dx, double dy,
                       const bool *canceled) {
    struct fh_program *prog = moduleData.prog;
    if (!fh_callback_wanted(prog, name)) {
        return;
    }

    struct fh_value t = fh_new_array(prog);
    const int count = canceled ? RELEASE_ARG_COUNT : TOUCH_ARG_COUNT;
    struct fh_value *items = fh_grow_array(prog, &t, count);
    if (!items) {
        return;
    }
    items[TOUCH_ID] = fh_new_integer(touch.id);
    items[TOUCH_X] = fh_new_number(touch.x);
    items[TOUCH_Y] = fh_new_number(touch.y);
    items[TOUCH_DX] = fh_new_number(dx);
    items[TOUCH_DY] = fh_new_number(dy);
    items[TOUCH_PRESSURE] = fh_new_number(touch.pressure);
    items[TOUCH_PEN] = fh_new_bool(touch.pen);
    if (canceled) {
        items[TOUCH_CANCELED] = fh_new_bool(*canceled);
    }
    fh_callback_call(prog, name, &t, 1);
}

void fh_touch_pressed(touch_Touch touch, double dx, double dy) {
    call_touch("love_touchpressed", touch, dx, dy, NULL);
}

void fh_touch_moved(touch_Touch touch, double dx, double dy) {
    call_touch("love_touchmoved", touch, dx, dy, NULL);
}

void fh_touch_released(touch_Touch touch, double dx, double dy, bool canceled) {
    call_touch("love_touchreleased", touch, dx, dy, &canceled);
}

/* love.touch.getTouches() -> [[id, x, y, pressure, pen], ...], lowest id first;
 * [] when no finger is down (always, on a machine with no touch screen). */
static int fn_love_touch_getTouches(struct fh_program *prog, struct fh_value *ret,
                                    struct fh_value *args, int n_args) {
    UNUSED(args);
    if (n_args != 0)
        return fh_set_error(prog, "love.touch.getTouches(): expected no arguments, got %d", n_args);

    touch_Touch touches[TOUCH_MAX_FINGERS];
    int n = touch_getTouches(touches, TOUCH_MAX_FINGERS);

    /* Every array made here stays reachable until this binding returns, and
     * the inner ones are reachable through the outer one after that. */
    struct fh_value list = fh_new_array(prog);
    if (n > 0 && !fh_grow_array(prog, &list, (uint32_t)n))
        return fh_set_error(prog, "love.touch.getTouches(): out of memory");

    for (int i = 0; i < n; i++) {
        struct fh_value t = fh_new_array(prog);
        struct fh_value *items = fh_grow_array(prog, &t, POLL_ARG_COUNT);
        if (!items)
            return fh_set_error(prog, "love.touch.getTouches(): out of memory");
        items[POLL_ID] = fh_new_integer(touches[i].id);
        items[POLL_X] = fh_new_number(touches[i].x);
        items[POLL_Y] = fh_new_number(touches[i].y);
        items[POLL_PRESSURE] = fh_new_number(touches[i].pressure);
        items[POLL_PEN] = fh_new_bool(touches[i].pen);
        GET_VAL_ARRAY(&list)->items[i] = t;
    }

    *ret = list;
    return 0;
}

/* love.touch.getPosition(id) -> [x, y], or null if no finger with that id is
 * down -- which is the normal answer the frame after it lifts, so it is not
 * an error. A non-number id is. */
static int fn_love_touch_getPosition(struct fh_program *prog, struct fh_value *ret,
                                     struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(
            prog, "love.touch.getPosition(): expected 1 argument (the touch id), got %d", n_args);
    if (!fh_is_number(&args[0]))
        return fh_set_error(prog, "love.touch.getPosition(): the touch id must be a number, got %s",
                            fh_type_to_str(prog, args[0].type));

    double x, y;
    if (!touch_getPosition((int)fh_get_number(&args[0]), &x, &y)) {
        *ret = fh_new_null();
        return 0;
    }

    struct fh_value pos = fh_new_array(prog);
    struct fh_value *items = fh_grow_array(prog, &pos, 2);
    if (!items)
        return fh_set_error(prog, "love.touch.getPosition(): out of memory");
    items[0] = fh_new_number(x);
    items[1] = fh_new_number(y);

    *ret = pos;
    return 0;
}

/* clang-format versions disagree on the spaces in this one (18.1.8 and the
 * 18.1.3 CI has), so it is left as the other bindings write it. */
// clang-format off
#define DEF_FN(name) { #name, fn_##name }
// clang-format on
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_touch_getTouches),
    DEF_FN(love_touch_getPosition),
};

void fh_touch_register(struct fh_program *prog) {
    moduleData.prog = prog;
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs) / sizeof(c_funcs[0]));
}
