/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* love.haptics: what the player's hand feels (src/platform/haptics.h).
 *
 *     love.haptics.isSupported()                -> bool
 *     love.haptics.impact(style[, intensity])   -> bool
 *     love.haptics.selection()                  -> bool
 *     love.haptics.notify(kind)                 -> bool
 *     love.haptics.startTexture(intensity, sharpness)  -> bool
 *     love.haptics.updateTexture(intensity, sharpness) -> bool
 *     love.haptics.stopTexture()
 *
 * Where there is nothing to feel they answer false. A wrong name or argument
 * is an error on every platform, so a typo shows up on desktop too. */

#include "haptics.h"

#include <string.h>

#include "../include/utils.h"
#include "../platform/haptics.h"

#include "../3rdparty/FH/src/value.h"

static const char *const style_names[HAPTICS_STYLE_COUNT] = {
    [HAPTICS_LIGHT] = "light", [HAPTICS_MEDIUM] = "medium", [HAPTICS_HEAVY] = "heavy",
    [HAPTICS_SOFT] = "soft",   [HAPTICS_RIGID] = "rigid",
};

static const char *const notice_names[HAPTICS_NOTICE_COUNT] = {
    [HAPTICS_SUCCESS] = "success",
    [HAPTICS_WARNING] = "warning",
    [HAPTICS_ERROR] = "error",
};

/* The name's index, or -1: not a string, or not one of them. */
static int name_index(const struct fh_value *value, const char *const *names, int count) {
    if (!fh_is_string(value)) {
        return -1;
    }
    for (int i = 0; i < count; i++) {
        if (strcmp(fh_get_string(value), names[i]) == 0) {
            return i;
        }
    }
    return -1;
}

/* 0..1; anything outside is brought to the nearer end, NaN to 0. */
static float unit(const struct fh_value *value) {
    double v = fh_get_number(value);
    if (!(v > 0.0)) {
        return 0.0f;
    }
    return v < 1.0 ? (float)v : 1.0f;
}

static int no_arguments(struct fh_program *prog, const char *name, int n_args) {
    if (n_args == 0) {
        return 0;
    }
    return fh_set_error(prog, "love.haptics.%s(): expected no arguments, got %d", name, n_args);
}

static int fn_love_haptics_isSupported(struct fh_program *prog, struct fh_value *ret,
                                       struct fh_value *args, int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "isSupported", n_args) < 0) {
        return -1;
    }
    *ret = fh_new_bool(haptics_isSupported());
    return 0;
}

static int fn_love_haptics_impact(struct fh_program *prog, struct fh_value *ret,
                                  struct fh_value *args, int n_args) {
    if (n_args != 1 && n_args != 2) {
        return fh_set_error(prog,
                            "love.haptics.impact(): expected (style[, intensity]), got %d "
                            "arguments",
                            n_args);
    }
    int style = name_index(&args[0], style_names, HAPTICS_STYLE_COUNT);
    if (style < 0) {
        return fh_set_error(prog, "love.haptics.impact(): the style must be \"light\", \"medium\", "
                                  "\"heavy\", \"soft\" or \"rigid\"");
    }
    if (n_args == 2 && !fh_is_number(&args[1])) {
        return fh_set_error(prog, "love.haptics.impact(): the intensity must be a number, 0 to 1");
    }
    float intensity = n_args == 2 ? unit(&args[1]) : 1.0f;
    *ret = fh_new_bool(haptics_impact((haptics_Style)style, intensity));
    return 0;
}

static int fn_love_haptics_selection(struct fh_program *prog, struct fh_value *ret,
                                     struct fh_value *args, int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "selection", n_args) < 0) {
        return -1;
    }
    *ret = fh_new_bool(haptics_selection());
    return 0;
}

static int fn_love_haptics_notify(struct fh_program *prog, struct fh_value *ret,
                                  struct fh_value *args, int n_args) {
    int notice = n_args == 1 ? name_index(&args[0], notice_names, HAPTICS_NOTICE_COUNT) : -1;
    if (notice < 0) {
        return fh_set_error(prog, "love.haptics.notify(): expected \"success\", \"warning\" or "
                                  "\"error\"");
    }
    *ret = fh_new_bool(haptics_notify((haptics_Notice)notice));
    return 0;
}

static int texture_arguments(struct fh_program *prog, const char *name, struct fh_value *args,
                             int n_args) {
    if (n_args == 2 && fh_is_number(&args[0]) && fh_is_number(&args[1])) {
        return 0;
    }
    return fh_set_error(prog,
                        "love.haptics.%s(): expected (intensity, sharpness), two numbers "
                        "from 0 to 1",
                        name);
}

static int fn_love_haptics_startTexture(struct fh_program *prog, struct fh_value *ret,
                                        struct fh_value *args, int n_args) {
    if (texture_arguments(prog, "startTexture", args, n_args) < 0) {
        return -1;
    }
    *ret = fh_new_bool(haptics_startTexture(unit(&args[0]), unit(&args[1])));
    return 0;
}

static int fn_love_haptics_updateTexture(struct fh_program *prog, struct fh_value *ret,
                                         struct fh_value *args, int n_args) {
    if (texture_arguments(prog, "updateTexture", args, n_args) < 0) {
        return -1;
    }
    *ret = fh_new_bool(haptics_updateTexture(unit(&args[0]), unit(&args[1])));
    return 0;
}

static int fn_love_haptics_stopTexture(struct fh_program *prog, struct fh_value *ret,
                                       struct fh_value *args, int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "stopTexture", n_args) < 0) {
        return -1;
    }
    haptics_stopTexture();
    *ret = fh_new_null();
    return 0;
}

// clang-format off
#define DEF_FN(name) { #name, fn_##name }
// clang-format on
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_haptics_isSupported),  DEF_FN(love_haptics_impact),
    DEF_FN(love_haptics_selection),    DEF_FN(love_haptics_notify),
    DEF_FN(love_haptics_startTexture), DEF_FN(love_haptics_updateTexture),
    DEF_FN(love_haptics_stopTexture),
};

void fh_haptics_register(struct fh_program *prog) {
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs) / sizeof(c_funcs[0]));
}
