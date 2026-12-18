/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include <math.h>
#include <stdint.h>

#include "joystick.h"

#include "callback.h"

#include "../include/joystick.h"

#include "../include/utils.h"

#include "../3rdparty/FH/src/value.h"

static struct {
    struct fh_program *prog;
} moduleData;

/* The callbacks' j = [id, button]. */
enum { BUTTON_ID, BUTTON_NAME, BUTTON_ARG_COUNT };

/* id is an integer, as getJoysticks() gives it; button is a name for a
 * gamepad ("a", "dpup", ...) and a number for a plain joystick. */
static void call_button(const char *callback, SDL_JoystickID id, struct fh_value button) {
    struct fh_program *prog = moduleData.prog;
    if (!fh_callback_wanted(prog, callback)) {
        return;
    }
    struct fh_value j = fh_new_array(prog);
    struct fh_value *items = fh_grow_array(prog, &j, BUTTON_ARG_COUNT);
    if (!items) {
        return;
    }
    items[BUTTON_ID] = fh_new_integer(id);
    items[BUTTON_NAME] = button;
    fh_callback_call(prog, callback, &j, 1);
}

static const char *button_callback(bool down) {
    return down ? "love_joystickpressed" : "love_joystickreleased";
}

/* SDL reports a gamepad's press twice: as the raw joystick button and as the
 * gamepad button its mapping makes of that. Scripts hear the gamepad one,
 * by the name isDown() takes, and the raw one only from a joystick that is
 * not a gamepad. */
void fh_joystick_gamepadButton(const SDL_GamepadButtonEvent *event) {
    if (!fh_callback_wanted(moduleData.prog, button_callback(event->down))) {
        return;
    }
    const char *name = joystick_convert_button_to_str(event->button);
    call_button(button_callback(event->down), event->which, fh_new_string(moduleData.prog, name));
}

void fh_joystick_joystickButton(const SDL_JoyButtonEvent *event) {
    joystick_Joystick *js = joystick_get(event->which);
    if (!js || joystick_isGamepad(js)) {
        return;
    }
    call_button(button_callback(event->down), event->which, fh_new_integer(event->button));
}

/* The joystick an id names, as getJoysticks() and the callbacks give it:
 * SDL's instance id, an integer 1..2^32-1. NULL for any other number, which
 * would not even convert to an SDL_JoystickID (-1, NaN, 2^40), and for an id
 * that is not plugged in. */
static joystick_Joystick *stick_by_id(struct fh_value *arg) {
    double id = fh_get_number(arg);
    if (!(id >= 1 && id <= UINT32_MAX) || id != floor(id)) {
        return NULL;
    }
    return joystick_get((SDL_JoystickID)id);
}

// Every call takes the joystick's id. The engine functions below all
// dereference the joystick, so each binding checks it is there.
static joystick_Joystick *require_stick(struct fh_program *prog, struct fh_value *args,
                                        int n_args, char const *fn) {
    if (n_args < 1) {
        fh_set_error(prog, "%s: expected at least 1 argument (the joystick id), got %d", fn, n_args);
        return NULL;
    }
    if (!fh_is_number(&args[0])) {
        fh_set_error(prog, "%s: the joystick id must be a number", fn);
        return NULL;
    }

    joystick_Joystick *js = stick_by_id(&args[0]);
    if (!js) {
        fh_set_error(prog, "%s: no joystick with id %g is connected", fn, fh_get_number(&args[0]));
        return NULL;
    }
    return js;
}

static int fn_love_joystick_getCount(struct fh_program *prog,
                                     struct fh_value *ret, struct fh_value *args, int n_args) {
    UNUSED(args);
    if (n_args != 0)
        return fh_set_error(prog, "love.joystick.getCount(): expected no arguments, got %d",
                            n_args);

    *ret = fh_new_number(joystick_getCount());
    return 0;
}

static int fn_love_joystick_getName(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.getName()");
    if (!js) return -1;

    char const *name = joystick_getName(js);
    *ret = fh_new_string(prog, name ? name : "");
    return 0;
}

static int fn_love_joystick_isConnected(struct fh_program *prog,
                                        struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.joystick.isConnected(): expected 1 argument, got %d",
                            n_args);
    if (!fh_is_number(&args[0]))
        return fh_set_error(prog, "love.joystick.isConnected(): the joystick id must be a number");

    // Unlike the rest, this one answers for an id that is not there rather
    // than erroring -- that is the question it is being asked.
    joystick_Joystick *js = stick_by_id(&args[0]);
    *ret = fh_new_bool(js != NULL && joystick_isConnected(js));
    return 0;
}

static int fn_love_joystick_isGamepad(struct fh_program *prog,
                                      struct fh_value *ret, struct fh_value *args, int n_args) {
    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.isGamepad()");
    if (!js) return -1;

    *ret = fh_new_bool(joystick_isGamepad(js));
    return 0;
}

/* A button name ("a", "dpup", ...) as a button number, or -1 with the
 * script's error set. */
static int require_button(struct fh_program *prog, struct fh_value *arg, char const *fn) {
    if (!fh_is_string(arg)) {
        fh_set_error(prog, "%s: expected a button name such as \"a\"", fn);
        return -1;
    }
    int button = joystick_convert_str_to_button(fh_get_string(arg));
    if (button < 0) {
        fh_set_error(prog, "%s: '%s' is not a button name", fn, fh_get_string(arg));
    }
    return button;
}

/* A number is the raw joystick button. A name is the gamepad button,
 * wherever this pad's mapping puts it; on a joystick that is not a gamepad
 * it is the raw button with the gamepad button's number ("a" 0, "b" 1, ...). */
static int fn_love_joystick_isDown(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(
            prog, "love.joystick.isDown(): expected 2 arguments (id, button), got %d", n_args);

    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.isDown()");
    if (!js) return -1;

    if (fh_is_number(&args[1])) {
        *ret = fh_new_bool(joystick_isDown(js, (int)fh_get_number(&args[1])));
        return 0;
    }
    if (!fh_is_string(&args[1]))
        return fh_set_error(prog, "love.joystick.isDown(): expected a button name or number");
    int button = require_button(prog, &args[1], "love.joystick.isDown()");
    if (button < 0)
        return -1;

    bool down = joystick_isGamepad(js) ? joystick_isGamepadButtonDown(js, button)
                                       : joystick_isDown(js, button);
    *ret = fh_new_bool(down);
    return 0;
}

static int fn_love_joystick_getAxis(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(
            prog, "love.joystick.getAxis(): expected 2 arguments (id, axis), got %d", n_args);

    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.getAxis()");
    if (!js) return -1;

    if (!fh_is_number(&args[1]))
        return fh_set_error(prog, "love.joystick.getAxis(): the axis must be a number");

    int axis = (int) fh_get_number(&args[1]);
    if (axis < 0 || axis >= joystick_getNumAxes(js))
        return fh_set_error(prog,
                            "love.joystick.getAxis(): this joystick has %d axes, asked for %d",
                            joystick_getNumAxes(js), axis);

    *ret = fh_new_number((double) joystick_getAxis(js, axis));
    return 0;
}

static int fn_love_joystick_getGamepadAxis(struct fh_program *prog,
                                           struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(
            prog, "love.joystick.getGamepadAxis(): expected 2 arguments (id, axis), got %d",
            n_args);

    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.getGamepadAxis()");
    if (!js) return -1;

    if (!fh_is_number(&args[1]))
        return fh_set_error(prog, "love.joystick.getGamepadAxis(): the axis must be a number");

    *ret = fh_new_number((double) joystick_getGamepadAxis(js, (int) fh_get_number(&args[1])));
    return 0;
}

static int fn_love_joystick_getAxisCount(struct fh_program *prog,
                                         struct fh_value *ret, struct fh_value *args, int n_args) {
    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.getAxisCount()");
    if (!js) return -1;

    *ret = fh_new_number(joystick_getNumAxes(js));
    return 0;
}

static int fn_love_joystick_getButtonCount(struct fh_program *prog,
                                           struct fh_value *ret, struct fh_value *args, int n_args) {
    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.getButtonCount()");
    if (!js) return -1;

    *ret = fh_new_number(joystick_getNumButtons(js));
    return 0;
}

static int fn_love_joystick_getBallCount(struct fh_program *prog,
                                         struct fh_value *ret, struct fh_value *args, int n_args) {
    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.getBallCount()");
    if (!js) return -1;

    *ret = fh_new_number(joystick_getNumBalls(js));
    return 0;
}

static int fn_love_joystick_getHatCount(struct fh_program *prog,
                                        struct fh_value *ret, struct fh_value *args, int n_args) {
    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.getHatCount()");
    if (!js) return -1;

    *ret = fh_new_number(joystick_getHatCount(js));
    return 0;
}

static int fn_love_joystick_getHat(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(prog, "love.joystick.getHat(): expected 2 arguments (id, hat), got %d",
                            n_args);

    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.getHat()");
    if (!js) return -1;

    if (!fh_is_number(&args[1]))
        return fh_set_error(prog, "love.joystick.getHat(): the hat must be a number");

    *ret = fh_new_number(joystick_getHat(js, (int) fh_get_number(&args[1])));
    return 0;
}

static int fn_love_joystick_getJoysticks(struct fh_program *prog, struct fh_value *ret,
                                         struct fh_value *args, int n_args) {
    UNUSED(args);
    if (n_args != 0)
        return fh_set_error(prog, "love.joystick.getJoysticks(): expected no arguments, got %d",
                            n_args);

    int count = joystick_getCount();
    struct fh_value ids = fh_new_array(prog);
    struct fh_value *items = fh_grow_array(prog, &ids, count);
    if (!items && count > 0)
        return fh_set_error(prog, "love.joystick.getJoysticks(): out of memory");
    for (int i = 0; i < count; i++) {
        items[i] = fh_new_integer(joystick_getIdAt(i));
    }
    *ret = ids;
    return 0;
}

static int fn_love_joystick_getGamepadType(struct fh_program *prog, struct fh_value *ret,
                                           struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(
            prog, "love.joystick.getGamepadType(): expected 1 argument (id), got %d", n_args);
    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.getGamepadType()");
    if (!js)
        return -1;

    *ret = fh_new_string(prog, joystick_getGamepadType(js));
    return 0;
}

static int fn_love_joystick_getButtonLabel(struct fh_program *prog, struct fh_value *ret,
                                           struct fh_value *args, int n_args) {
    char const *fn = "love.joystick.getButtonLabel()";
    if (n_args != 2)
        return fh_set_error(prog, "%s: expected 2 arguments (id, button), got %d", fn, n_args);
    joystick_Joystick *js = require_stick(prog, args, n_args, fn);
    if (!js)
        return -1;
    int button = require_button(prog, &args[1], fn);
    if (button < 0)
        return -1;

    *ret = fh_new_string(prog, joystick_getButtonLabel(js, button));
    return 0;
}

static int fn_love_joystick_hasVibration(struct fh_program *prog, struct fh_value *ret,
                                         struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.joystick.hasVibration(): expected 1 argument (id), got %d",
                            n_args);
    joystick_Joystick *js = require_stick(prog, args, n_args, "love.joystick.hasVibration()");
    if (!js)
        return -1;

    *ret = fh_new_bool(joystick_hasVibration(js));
    return 0;
}

/* A motor strength, 0..1. NaN fails the comparison too. */
static bool read_strength(struct fh_program *prog, struct fh_value *arg, char const *what,
                          double *out) {
    char const *fn = "love.joystick.setVibration()";
    if (!fh_is_number(arg)) {
        fh_set_error(prog, "%s: %s must be a number", fn, what);
        return false;
    }
    *out = fh_get_number(arg);
    if (!(*out >= 0 && *out <= 1)) {
        fh_set_error(prog, "%s: %s must be between 0 and 1, got %g", fn, what, *out);
        return false;
    }
    return true;
}

static bool read_seconds(struct fh_program *prog, struct fh_value *arg, double *out) {
    char const *fn = "love.joystick.setVibration()";
    if (!fh_is_number(arg)) {
        fh_set_error(prog, "%s: seconds must be a number", fn);
        return false;
    }
    *out = fh_get_number(arg);
    if (!(*out >= 0) || isinf(*out)) {
        fh_set_error(prog, "%s: seconds must be 0 or more and finite, got %g", fn, *out);
        return false;
    }
    return true;
}

/* setVibration(id, low, high, seconds) -> true if the pad took it. */
enum { VIBRATION_ID, VIBRATION_LOW, VIBRATION_HIGH, VIBRATION_SECONDS, VIBRATION_ARG_COUNT };

static int fn_love_joystick_setVibration(struct fh_program *prog, struct fh_value *ret,
                                         struct fh_value *args, int n_args) {
    char const *fn = "love.joystick.setVibration()";
    if (n_args != VIBRATION_ARG_COUNT)
        return fh_set_error(prog, "%s: expected 4 arguments (id, low, high, seconds), got %d", fn,
                            n_args);
    joystick_Joystick *js = require_stick(prog, args, n_args, fn);
    if (!js)
        return -1;

    double low, high, seconds;
    if (!read_strength(prog, &args[VIBRATION_LOW], "low", &low) ||
        !read_strength(prog, &args[VIBRATION_HIGH], "high", &high) ||
        !read_seconds(prog, &args[VIBRATION_SECONDS], &seconds))
        return -1;

    *ret = fh_new_bool(joystick_setVibration(js, low, high, seconds));
    return 0;
}

#define DEF_FN(name) { #name, fn_##name }
// One binding a line, as the other modules list theirs.
// clang-format off
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_joystick_getCount),
    DEF_FN(love_joystick_getName),
    DEF_FN(love_joystick_isConnected),
    DEF_FN(love_joystick_isGamepad),
    DEF_FN(love_joystick_isDown),
    DEF_FN(love_joystick_getAxis),
    DEF_FN(love_joystick_getGamepadAxis),
    DEF_FN(love_joystick_getAxisCount),
    DEF_FN(love_joystick_getButtonCount),
    DEF_FN(love_joystick_getBallCount),
    DEF_FN(love_joystick_getHatCount),
    DEF_FN(love_joystick_getHat),
    DEF_FN(love_joystick_getJoysticks),
    DEF_FN(love_joystick_getGamepadType),
    DEF_FN(love_joystick_getButtonLabel),
    DEF_FN(love_joystick_hasVibration),
    DEF_FN(love_joystick_setVibration),
};
// clang-format on

void fh_joystick_register(struct fh_program *prog) {
    moduleData.prog = prog;
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs)/sizeof(c_funcs[0]));
}
