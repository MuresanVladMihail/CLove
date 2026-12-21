/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "tilt.h"

#include <math.h>

/* How long the tilt takes to cover most (1 - 1/e) of a change, in seconds:
 * long enough to hide a hand's tremble, short enough to feel attached. */
static const double SMOOTH_SECONDS = 0.12;

void tilt_newRest(tilt_Filter *filter) { filter->hasRest = false; }

static double clamp_unit(double v) { return fmin(fmax(v, -1.0), 1.0); }

void tilt_step(tilt_Filter *filter, tilt_Vec gravity, double dt) {
    if (!filter->hasRest) {
        filter->rest = gravity;
        filter->hasRest = true;
    }
    const tilt_Vec *rest = &filter->rest;

    /* Sideways: how much more gravity pulls towards the right edge. It sees a
     * roll of a phone lying flat and the turn of one held upright alike.
     * Forwards and back: the turn about the screen's x axis, as the cross
     * product of the two directions seen from the side -- the change of y alone
     * would be next to nothing around an upright pose. */
    double side = clamp_unit(gravity.x - rest->x);
    double pitch = clamp_unit(rest->y * gravity.z - rest->z * gravity.y);

    double follow = dt > 0.0 ? 1.0 - exp(-dt / SMOOTH_SECONDS) : 0.0;
    filter->x += (side - filter->x) * follow;
    filter->y += (pitch - filter->y) * follow;
}
