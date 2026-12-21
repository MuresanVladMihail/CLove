/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* The tilt a game sees, from gravity alone: src/platform/tilt.c without a
 * phone. tools/check.sh builds and runs it. */
#include "../../src/platform/tilt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static const double DEGREE = 3.14159265358979323846 / 180.0;
static const double LONG_AGO = 100.0; /* seconds: the smoothing is over */

static void check_near(const char *what, double got, double want) {
    const double tolerance = 1e-6;
    if (fabs(got - want) > tolerance) {
        printf("test_tilt: %s: %f, expected %f\n", what, got, want);
        exit(EXIT_FAILURE);
    }
}

/* The settled tilt after moving from one pose to another. */
static tilt_Filter moved(tilt_Vec rest, tilt_Vec now) {
    tilt_Filter filter = {0};
    tilt_step(&filter, rest, 0.0);
    tilt_step(&filter, now, LONG_AGO);
    return filter;
}

static void test_poses(void) {
    const double angle = 20.0 * DEGREE;
    const double s = sin(angle);
    const double c = cos(angle);
    const tilt_Vec flat = {0, 0, -1};
    const tilt_Vec upright = {0, -1, 0};

    tilt_Filter still = moved(flat, flat);
    check_near("at rest, x", still.x, 0);
    check_near("at rest, y", still.y, 0);

    tilt_Filter roll = moved(flat, (tilt_Vec){s, 0, -c});
    check_near("flat, right edge down, x", roll.x, s);
    check_near("flat, right edge down, y", roll.y, 0);

    tilt_Filter turn = moved(upright, (tilt_Vec){-s, -c, 0});
    check_near("upright, left edge down, x", turn.x, -s);

    /* The same turn of the wrist reads the same from both poses: the bottom
     * edge comes towards the player's eyes, the top goes away. */
    tilt_Filter lean = moved(upright, (tilt_Vec){0, -c, -s});
    check_near("upright, leaned back, x", lean.x, 0);
    check_near("upright, leaned back, y", lean.y, s);
    tilt_Filter raise = moved(flat, (tilt_Vec){0, s, -c});
    check_near("flat, bottom edge raised, y", raise.y, s);
}

static void test_smoothing(void) {
    enum { FRAMES = 60 }; /* a second of them */
    const double frame = 1.0 / FRAMES;
    const double nearly_there = 0.99;
    const double halfway = 0.5;
    const tilt_Vec flat = {0, 0, -1};
    const tilt_Vec side = {1, 0, 0};
    tilt_Filter filter = {0};
    tilt_step(&filter, flat, 0.0);

    double before = 0.0;
    for (int i = 0; i < FRAMES; i++) {
        tilt_step(&filter, side, frame);
        if (filter.x <= before || filter.x > 1.0) {
            printf("test_tilt: frame %d: %f after %f\n", i, filter.x, before);
            exit(EXIT_FAILURE);
        }
        before = filter.x;
    }
    if (before < nearly_there) {
        printf("test_tilt: only %f of the way after a second\n", before);
        exit(EXIT_FAILURE);
    }

    /* A new rest: the light eases back instead of jumping. */
    tilt_newRest(&filter);
    tilt_step(&filter, side, frame);
    if (filter.x < halfway || filter.x >= before) {
        printf("test_tilt: a new rest jumped from %f to %f\n", before, filter.x);
        exit(EXIT_FAILURE);
    }
    tilt_step(&filter, side, LONG_AGO);
    check_near("after a new rest", filter.x, 0);
}

int main(void) {
    test_poses();
    test_smoothing();
    puts("TILT_TEST_OK");
    return 0;
}
