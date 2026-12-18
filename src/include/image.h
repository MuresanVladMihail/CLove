/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stdbool.h>

#include "imagedata.h"
#include "gl.h"
#include "vector.h"
#include "quad.h"
#include "gltools.h"

struct clove_gfx_backend;
struct clove_gfx_texture;

/* The GL name an image's texture has now, shared with the shader texture
 * units it was sent to: an image that makes a new texture (a refresh with
 * data of another size, a vector re-rasterize) updates it, and a freed image
 * sets it to 0, so a shader never samples a deleted name. Freed with its
 * last holder. */
typedef struct graphics_TextureRef {
    unsigned int texID;
    struct clove_gfx_texture *texture; /* what a shader's slot samples */
    int holders;
} graphics_TextureRef;

graphics_TextureRef *graphics_TextureRef_retain(graphics_TextureRef *ref);
void graphics_TextureRef_release(graphics_TextureRef *ref);

typedef struct {
    // The graphics backend's texture, the backend that made it (an image freed
    // after the graphics shut down still frees it), and its GL name for the
    // raw-GL draws of phase 0c (bridge: until 0c step 8).
    struct clove_gfx_texture *texture;
    const struct clove_gfx_backend *gfx;
    unsigned int texID;
    // The name shaders hold (NULL for a canvas's or a glyph page's image).
    graphics_TextureRef *ref;
    // What getFilter()/getWrap() read back (gltools.h).
    graphics_Filter filter;
    graphics_Wrap wrap;
    // Size the image is drawn at. For vector art this stays the size the drawing
    // was authored at, no matter how big the texture behind it currently is.
    int width;
    int height;
    // Size and clove_gfx_format of the texture actually held by the GPU.
    int texWidth;
    int texHeight;
    int format;
    // Used to store the path to loaded image. May return null.
    const char *path;
    mat4x4 tr2d;
    // Vector art only: the drawing this image was rasterized from (owned here,
    // freed by graphics_Image_free), the scale the current texture was rasterized
    // at, and a scale pinned by the game. NULL/0 for ordinary raster images.
    svg_Document *svg;
    float vectorScale;
    float vectorPinScale;
} graphics_Image;

// The unit quad every image and canvas draws (one vertex array and two
// backend buffers for them all); made when the graphics start, freed before
// they stop.
void graphics_image_init(void);
void graphics_image_shutdown(void);

// False, with no texture made, when the backend could not make it (bigger
// than the GPU's largest texture, out of memory, no window).
bool graphics_Image_new_with_ImageData(graphics_Image *dst, image_ImageData *data);

void graphics_Image_free(graphics_Image *obj);

void graphics_Image_setFilter(graphics_Image *img, graphics_Filter const *filter);

void graphics_Image_getFilter(graphics_Image *img, graphics_Filter *filter);

void graphics_Image_setWrap(graphics_Image *img, graphics_Wrap const *wrap);

void graphics_Image_getWrap(graphics_Image *img, graphics_Wrap *wrap);

// False when the backend could not make the new texture; the image then
// has none.
bool graphics_Image_refresh(graphics_Image *img, image_ImageData *data);

//True when the image was loaded from vector art and can still be re-rasterized.
int graphics_Image_isVector(graphics_Image const *img);

//Scale the texture currently held by the image was rasterized at.
float graphics_Image_getVectorScale(graphics_Image const *img);

//Pins the rasterization scale of vector art (1.0 = the authored size), which
//also turns off the automatic re-rasterization done while drawing. A scale <= 0
//hands the image back to automatic mode. Returns 0 for raster images and when
//the rasterization failed.
int graphics_Image_setVectorScale(graphics_Image *img, float scale);

//Largest rasterization the GL can (and CLove is willing to) hold.
int graphics_Image_getMaxVectorSize(void);

void graphics_Image_draw(graphics_Image *image, graphics_Quad const *quad, float x, float y, float r, float sx,
                         float sy, float ox, float oy, float kx, float ky);
