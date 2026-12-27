/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <stdbool.h>

#include "svg.h"

typedef struct {
    unsigned char r, g, b, a;
} pixel;

typedef struct {
    int w;
    int h;
    int x;
    int y;
    unsigned int c;
    /* Normally borrowed from the caller. The async loader decodes on a worker
     * thread, where the caller's string is gone by the time anyone reads it,
     * so it hands over a copy and sets ownsPath -- and only then does
     * image_ImageData_free() release it. */
    const char *path;
    bool ownsPath;
    unsigned char *surface;
    pixel *pixels;
    /* Vector art only (see image_ImageData_new_with_svg): the drawing the
     * pixels above were rasterized from, and the scale used for it. `svg` is
     * NULL for ordinary raster images, and also once a graphics_Image has
     * taken the document over (image_ImageData_releaseVector). */
    svg_Document *svg;
    float svg_scale;
} image_ImageData;

char const *image_error(void);

void image_ImageData_new_with_size(image_ImageData *dst, int width, int height,
                                   int num_channels);

void image_ImageData_new_with_surface(image_ImageData *dst, unsigned char *surface,
                                      unsigned int width, unsigned int height, unsigned int num_channels);

void image_ImageData_new_with_filename(image_ImageData *dst, char const *filename);

/* Loads vector art and rasterizes it at `scale` (1.0 = the size the drawing
 * was authored at). image_ImageData_new_with_filename() calls this by itself
 * for ".svg" files, so scripts never have to care. */
void image_ImageData_new_with_svg(image_ImageData *dst, char const *filename, float scale);

int image_ImageData_isVector(image_ImageData *dst);

float image_ImageData_getVectorScale(image_ImageData *dst);

/* Re-rasterizes vector art at a new scale, replacing the pixels. Returns 0 for
 * raster images or when the rasterization failed (the old pixels are kept). */
int image_ImageData_setVectorScale(image_ImageData *dst, float scale);

/* Hands the vector document over to the caller, who is then responsible for
 * freeing it. The pixels stay behind untouched. */
svg_Document *image_ImageData_releaseVector(image_ImageData *dst);

int image_ImageData_getWidth(image_ImageData *dst);

int image_ImageData_getHeight(image_ImageData *dst);

int image_ImageData_getChannels(image_ImageData *dst);

pixel image_ImageData_getPixel(image_ImageData *dst, int x, int y);

int image_ImageData_setPixel(image_ImageData *dst, int x, int y, pixel p);

/* Where an image the engine writes under `path` really goes: on iOS a
 * relative path lands in the app's Documents folder (the bundle a game runs
 * from is read-only on a device), written into `buffer`; anywhere else, and
 * for an absolute path, `path` itself. Loading an image by a relative name
 * looks in Documents too when the game has no such file. */
const char *image_writePath(const char *path, char *buffer, size_t size);
/* Room enough for any path image_writePath() makes. */
enum { IMAGE_PATH_SIZE = 4096 };

// named encode in Love. A relative filename goes through image_writePath().
int image_ImageData_save(image_ImageData *dst, const char *format, const char *filename);

const char *image_ImageData_getPath(image_ImageData *dst);

unsigned char *image_ImageData_getSurface(image_ImageData *dst);

void image_ImageData_setSurface(image_ImageData *dst, unsigned char *data);

/* Frees the pixels and nothing else: size, path and channels still answer. */
void image_ImageData_releasePixels(image_ImageData *data);

void image_ImageData_free(image_ImageData *data);

void image_init(void);
