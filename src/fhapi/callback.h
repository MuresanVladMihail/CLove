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

#include "../3rdparty/FH/src/fh.h"

/* The script's callbacks that the engine calls on an event: love_keypressed,
 * love_mousepressed, love_touchpressed, love_joystickpressed, love_focus,
 * love_resize, ...
 *
 * Once the script has failed, the game is stopping with that error, and FH
 * has left the failed call's frames on its stack for the traceback. Another
 * call would run on top of them, and if it failed too its message would
 * replace the first one. So no callback runs after a failure. */

/* Whether the script defines `name` and it may be called now. */
bool fh_callback_wanted(struct fh_program *prog, const char *name);

/* Calls it, if it may be. On a failure the error stays as FH set it, for the
 * main loop to report once, the game stops, and the result is -1. */
int fh_callback_call(struct fh_program *prog, const char *name, struct fh_value *args, int n_args);
