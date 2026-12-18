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

#include "gl.h"

/* The screen of a window that is never shown (CLOVE_HIDDEN=1), where the
 * window's own framebuffer does not do: an offscreen framebuffer built the way
 * the window's would have been. See offscreen.c. */

/* Makes it, `samples` deep (0 for none), at this size. Returns false, and
 * leaves nothing behind, if the driver cannot. */
bool offscreen_create(int width, int height, int samples);

/* Gives it a new size. What it held is gone, as a resized window's is. Does
 * nothing, and returns false, when there is none. */
bool offscreen_resize(int width, int height);

void offscreen_free(void);

/* What drawing on the screen binds: 0 when there is no offscreen screen. */
GLuint offscreen_drawFramebuffer(void);

/* What reading the screen binds. When the screen is multisampled, the samples
 * are resolved into a plain copy first, as glReadPixels does by itself for a
 * window. Leaves the framebuffer bindings as it found them. */
GLuint offscreen_readFramebuffer(void);

int offscreen_getWidth(void);

int offscreen_getHeight(void);
