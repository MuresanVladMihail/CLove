/*
#   clove
#
#   Copyright (C) 2020-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include "gl.h"
#include "vector.h"
#include "quad.h"
#include "image.h"

struct clove_gfx_texture;
struct clove_gfx_target;

/* A canvas is the graphics backend's: a render-target texture and the
 * target that draws into it (docs/GRAPHICS_BACKEND.md §5.8). `image` draws
 * it, with the colour texture's GL name, until phase 0c moves drawing. */
struct clove_gfx_backend;

typedef struct
{
    graphics_Image image;
    const struct clove_gfx_backend *gfx; /* the backend that made it */
    struct clove_gfx_texture *color;
    struct clove_gfx_target *target;
} graphics_Canvas;

/* False, with nothing made and the screen bound, when the backend could not
 * make it (too big for the GPU, out of memory). */
bool graphics_Canvas_new(graphics_Canvas *canvas, int width, int height);
void graphics_Canvas_free(graphics_Canvas *canvas);

/* The canvas owns a graphics_Image, so its size is that image's -- but a
 * caller should not have to know the layout to ask. */
int graphics_Canvas_getWidth(graphics_Canvas const *canvas);
int graphics_Canvas_getHeight(graphics_Canvas const *canvas);
/* Everything drawn in it so far as RGBA, tightly packed, the top row first:
 * width * height * 4 bytes. Waits for the GPU. False when it cannot. */
bool graphics_Canvas_readPixels(graphics_Canvas const *canvas, unsigned char *rgba);
void graphics_Canvas_draw(graphics_Canvas *canvas, graphics_Quad const* quad,
                         float x, float y, float r, float sx, float sy,
                         float ox, float oy, float kx, float ky);
void graphics_setCanvas(graphics_Canvas* canvas);
