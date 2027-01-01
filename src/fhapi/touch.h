/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include "../3rdparty/FH/src/fh.h"
#include "../include/touch.h"

void fh_touch_register(struct fh_program *prog);

/* The optional callbacks, each with one argument t = [id, x, y, dx, dy,
 * pressure, pen]. Release appends a boolean: did the OS cancel it? */
void fh_touch_pressed(touch_Touch touch, double dx, double dy);
void fh_touch_moved(touch_Touch touch, double dx, double dy);
void fh_touch_released(touch_Touch touch, double dx, double dy, bool canceled);
