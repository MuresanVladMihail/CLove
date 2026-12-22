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

/* From the direction of gravity to the two numbers a light effect needs, as
 * plain C with no engine and no phone in it (tests/motion/test_tilt.c).
 *
 * Gravity comes in the axes of the picture on the screen, whichever way the
 * phone is turned: x to the right, y up, z out of the glass towards the
 * player; length 1. A phone lying on a table reads (0, 0, -1), one held
 * upright (0, -1, 0). */
typedef struct {
    double x, y, z;
} tilt_Vec;

typedef struct {
    bool hasRest;
    tilt_Vec rest; /* the pose the tilt is measured from */
    double x, y;   /* the smoothed tilt */
} tilt_Filter;

/* Forgets the pose: the next step's gravity is the new rest. The smoothed
 * tilt eases to 0 from where it is, so a light does not jump. */
void tilt_newRest(tilt_Filter *filter);

/* One more reading, dt seconds after the last. */
void tilt_step(tilt_Filter *filter, tilt_Vec gravity, double dt);
