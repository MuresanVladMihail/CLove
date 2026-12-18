/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once


#ifdef USE_FH

#include "../3rdparty/FH/src/fh.h"

#include "../include/joystick.h"

void fh_joystick_register(struct fh_program *prog);

/* SDL_EVENT_GAMEPAD_BUTTON_DOWN/UP and SDL_EVENT_JOYSTICK_BUTTON_DOWN/UP:
 * love_joystickpressed(j) / love_joystickreleased(j), j = [id, button]. */
void fh_joystick_gamepadButton(const SDL_GamepadButtonEvent *event);
void fh_joystick_joystickButton(const SDL_JoyButtonEvent *event);

#endif
