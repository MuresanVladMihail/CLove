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

void fh_touch_register(struct fh_program *prog);

/* The optional callbacks, each with one argument t = [id, x, y, dx, dy,
 * pressure]; called from src/touch.c. */
void fh_touch_pressed(int id, float x, float y, float dx, float dy, float pressure);
void fh_touch_moved(int id, float x, float y, float dx, float dy, float pressure);
void fh_touch_released(int id, float x, float y, float dx, float dy, float pressure);
