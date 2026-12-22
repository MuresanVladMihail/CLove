/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "motion.h"

#include <stdio.h>

#include "../include/utils.h"
#include "../3rdparty/SDL3/include/SDL3/SDL.h"

static struct {
    bool running;
    int orientation; /* the one the rest was taken in */
    Uint64 read_ns;
    tilt_Filter filter;
} moduleData;

/* CLOVE_TILT=<x>,<y>, both -1..1: false when unset or not two numbers. */
static bool fixed_tilt(double *x, double *y) {
    const char *text = SDL_getenv("CLOVE_TILT");
    double a = 0.0;
    double b = 0.0;
    if (!text || sscanf(text, "%lf,%lf", &a, &b) != 2) {
        return false;
    }
    *x = SDL_clamp(a, -1.0, 1.0);
    *y = SDL_clamp(b, -1.0, 1.0);
    return true;
}

static bool sensor_available(void) {
#ifdef CLOVE_IOS
    return motion_iosAvailable();
#else
    return false;
#endif
}

static void sensor_run(bool on) {
#ifdef CLOVE_IOS
    if (on) {
        motion_iosStart();
    } else {
        motion_iosStop();
    }
#else
    (void)on;
#endif
}

bool motion_isSupported(void) {
    double x, y;
    return fixed_tilt(&x, &y) || sensor_available();
}

bool motion_start(void) {
    if (!motion_isSupported()) {
        return false;
    }
    if (!moduleData.running) {
        SDL_zero(moduleData.filter);
        moduleData.running = true;
        moduleData.read_ns = SDL_GetTicksNS();
        sensor_run(true);
    }
    motion_recenter();
    return true;
}

void motion_stop(void) {
    if (moduleData.running) {
        moduleData.running = false;
        sensor_run(false);
    }
}

void motion_recenter(void) { tilt_newRest(&moduleData.filter); }

void motion_suspend(void) {
    if (moduleData.running) {
        sensor_run(false);
    }
}

void motion_resume(void) {
    if (moduleData.running) {
        sensor_run(true);
        motion_recenter();
    }
}

/* One reading into the filter. The picture turning a quarter is no tilt: the
 * axes changed under the reading, so it starts a new rest. */
static void read_sensor(void) {
#ifdef CLOVE_IOS
    tilt_Vec gravity;
    int orientation = 0;
    if (!motion_iosGravity(&gravity, &orientation)) {
        return;
    }
    if (orientation != moduleData.orientation) {
        moduleData.orientation = orientation;
        motion_recenter();
    }
    Uint64 now = SDL_GetTicksNS();
    double dt = (double)(now - moduleData.read_ns) / (double)SDL_NS_PER_SECOND;
    moduleData.read_ns = now;
    tilt_step(&moduleData.filter, gravity, dt);
#endif
}

void motion_getTilt(double *x, double *y) {
    *x = 0.0;
    *y = 0.0;
    if (!moduleData.running || fixed_tilt(x, y)) {
        return;
    }
    read_sensor();
    *x = moduleData.filter.x;
    *y = moduleData.filter.y;
}
