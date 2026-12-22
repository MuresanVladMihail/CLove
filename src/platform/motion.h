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

#include "tilt.h"

/* love.motion: how far the phone is tilted from the pose it rested in, for
 * light that moves over gold and varnish (docs/IOS_PORT.md, 2.13).
 *
 * It reads gravity alone, from Core Motion's device motion. iOS asks the
 * player for no permission for that (the prompt belongs to the step counter
 * and activity APIs, which CLove does not use), and the sensors run only
 * between start and stop, and not in the background.
 *
 * No sensor -- desktop, the Simulator: motion_start() is false and the tilt
 * stays 0. CLOVE_TILT=<x>,<y> in the environment is a sensor that always
 * reads that tilt, on every platform, to look at an effect or photograph it
 * without a phone. Main thread only. */

bool motion_isSupported(void);
bool motion_start(void); /* also makes the pose of this moment the rest */
void motion_stop(void);
void motion_recenter(void); /* the pose of this moment is the rest */

/* Each -1..1, the sine of the angle: x above 0 with the right edge down, y
 * above 0 with the top edge leaned away from the player. 0, 0 when not
 * started. Reads the sensor, so call it once a frame. */
void motion_getTilt(double *x, double *y);

/* The app leaves the screen and comes back: the sensors rest meanwhile, and
 * the pose it comes back in is the new rest. */
void motion_suspend(void);
void motion_resume(void);

/* iOS only (motion_ios.m). Gravity in tilt.h's axes, and which way the
 * picture is turned as a number that changes when it turns; false until the
 * sensor's first reading. */
bool motion_iosAvailable(void);
void motion_iosStart(void);
void motion_iosStop(void);
bool motion_iosGravity(tilt_Vec *gravity, int *orientation);
