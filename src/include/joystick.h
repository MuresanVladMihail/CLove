/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#pragma once

#include "../3rdparty/SDL3/include/SDL3/SDL.h"
#include "stdbool.h"

/* One connected joystick. `controller` is set when SDL knows how to read it
 * as a gamepad (it has a mapping); a plain joystick has only `joystick`. */
typedef struct {
    SDL_Joystick *joystick;
    SDL_JoystickID id;
    SDL_Gamepad *controller;
} joystick_Joystick;

// events
float joystick_getAxis(joystick_Joystick *joystick, int axis);

void joystick_buttonDown(int id, int button, int state);

void joystick_buttonUp(int id, int button, int state);

/* A raw joystick button, by its number. */
bool joystick_isDown(joystick_Joystick *joystick, int button);

/* A gamepad button (SDL_GamepadButton), wherever the pad's mapping puts it. */
bool joystick_isGamepadButtonDown(joystick_Joystick *joystick, int button);

// common functions
void joystick_init();

/* NULL when no joystick with that id is connected. */
joystick_Joystick *joystick_get(SDL_JoystickID id);

/* How many joysticks are connected, and the id of the index-th of them in
 * the order they were connected (0 past the end). */
int joystick_getCount();

SDL_JoystickID joystick_getIdAt(int index);

int joystick_getNumAxes(joystick_Joystick *joystick);

int joystick_getNumButtons(joystick_Joystick *joystick);

int joystick_getNumBalls(joystick_Joystick *joystick);

const char *joystick_getName(joystick_Joystick *joystick);

bool joystick_isConnected(joystick_Joystick *joystick);

bool joystick_isGamepad(joystick_Joystick *joystick);

int joystick_getHatCount(joystick_Joystick *joystick);

int joystick_getHat(joystick_Joystick *joystick, int hat);

float joystick_getGamepadAxis(joystick_Joystick *joystick, int axis);

/* SDL's name for the kind of pad: "ps5", "xboxone", "switchpro", ...;
 * "unknown" for a joystick that is not a gamepad. */
const char *joystick_getGamepadType(joystick_Joystick *joystick);

/* What is printed on a gamepad button (SDL_GamepadButton): "a", "b", "x",
 * "y", "cross", "circle", "square", "triangle", or "unknown" (not a face
 * button, or not a gamepad). */
const char *joystick_getButtonLabel(joystick_Joystick *joystick, int button);

/* Whether SDL can rumble this joystick. */
bool joystick_hasVibration(joystick_Joystick *joystick);

/* Rumble with the low- and high-frequency motors at 0..1 for `seconds`;
 * 0 seconds stops it. SDL ends a rumble after 65.535 s at the most. True
 * if the joystick took it; false from one with no motors, even to a stop. */
bool joystick_setVibration(joystick_Joystick *joystick, double low, double high, double seconds);

void joystick_added(SDL_JoystickID id);

void joystick_close();

void joystick_remove(SDL_JoystickID id);

/* SDL's gamepad button names: "a", "b", "x", "y" (the south, east, west and
 * north buttons, whatever is printed on them), "back", "guide", "start",
 * "leftstick", ..., "dpright", "misc1", "paddle1".."paddle4", "touchpad",
 * "misc2".."misc6". -1 for a name that is none of them. */
int joystick_convert_str_to_button(const char *v);

/* The name of a gamepad button, "" for a number that is none. */
const char *joystick_convert_button_to_str(int v);
