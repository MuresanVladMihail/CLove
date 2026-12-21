/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* love.motion: how far the phone is tilted from its resting pose
 * (src/platform/motion.h).
 *
 *     love.motion.isSupported() -> bool
 *     love.motion.start()       -> bool, false where there is no sensor
 *     love.motion.getTilt()     -> [x, y], each -1..1; [0, 0] when not started
 *     love.motion.recenter()       the pose of this moment is the rest
 *     love.motion.stop()
 */

#include "motion.h"

#include "../include/utils.h"
#include "../platform/motion.h"

#include "../3rdparty/FH/src/value.h"

static int no_arguments(struct fh_program *prog, const char *name, int n_args) {
    if (n_args == 0) {
        return 0;
    }
    return fh_set_error(prog, "love.motion.%s(): expected no arguments, got %d", name, n_args);
}

static int fn_love_motion_isSupported(struct fh_program *prog, struct fh_value *ret,
                                      struct fh_value *args, int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "isSupported", n_args) < 0) {
        return -1;
    }
    *ret = fh_new_bool(motion_isSupported());
    return 0;
}

static int fn_love_motion_start(struct fh_program *prog, struct fh_value *ret,
                                struct fh_value *args, int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "start", n_args) < 0) {
        return -1;
    }
    *ret = fh_new_bool(motion_start());
    return 0;
}

static int fn_love_motion_stop(struct fh_program *prog, struct fh_value *ret, struct fh_value *args,
                               int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "stop", n_args) < 0) {
        return -1;
    }
    motion_stop();
    *ret = fh_new_null();
    return 0;
}

static int fn_love_motion_recenter(struct fh_program *prog, struct fh_value *ret,
                                   struct fh_value *args, int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "recenter", n_args) < 0) {
        return -1;
    }
    motion_recenter();
    *ret = fh_new_null();
    return 0;
}

static int fn_love_motion_getTilt(struct fh_program *prog, struct fh_value *ret,
                                  struct fh_value *args, int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "getTilt", n_args) < 0) {
        return -1;
    }
    double x, y;
    motion_getTilt(&x, &y);
    struct fh_value tilt = fh_new_array(prog);
    struct fh_value *items = fh_grow_array(prog, &tilt, 2);
    if (!items) {
        return fh_set_error(prog, "love.motion.getTilt(): out of memory");
    }
    items[0] = fh_new_number(x);
    items[1] = fh_new_number(y);
    *ret = tilt;
    return 0;
}

// clang-format off
#define DEF_FN(name) { #name, fn_##name }
// clang-format on
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_motion_isSupported), DEF_FN(love_motion_start),   DEF_FN(love_motion_stop),
    DEF_FN(love_motion_recenter),    DEF_FN(love_motion_getTilt),
};

void fh_motion_register(struct fh_program *prog) {
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs) / sizeof(c_funcs[0]));
}
