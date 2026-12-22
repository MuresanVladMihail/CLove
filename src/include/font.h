/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <math.h>
#include <stdbool.h>
#include "image.h"
#include "quad.h"

// Use FreeType's canonical macro includes (ft2build.h sets these up); the
// per-header layout changed between versions, the macros did not.
#include "../3rdparty/freetype/include/ft2build.h"
#include FT_FREETYPE_H
#include FT_GLYPH_H

typedef struct {
    unsigned int code;
    int bearingX;
    int bearingY;
    int advance;
    int textureIdx;
    graphics_Quad textureCoords;
} graphics_Glyph;

typedef struct {
    graphics_Glyph const* glyphs;
    int numGlyphs;

} graphics_GlyphSet;

struct clove_gfx_texture;
struct clove_gfx_backend;

typedef struct {
    /* The pages: the graphics backend's textures, the backend that made
     * them, each page's filter as it reads back (gltools.h), and whether a
     * page got glyphs since its mip chain was built. */
    struct clove_gfx_texture **textures;
    const struct clove_gfx_backend *gfx;
    graphics_Filter *filters;
    unsigned char *mipmapsStale;

    graphics_GlyphSet glyphs[256];

    int numTextures;
    int currentX;
    int currentY;
    int currentRowHeight;
    int textureWidth;
    int textureHeight;

} graphics_GlyphMap;

typedef struct {
    FT_Face face;
    graphics_GlyphMap glyphs;
    int height;
    int descent;
    int ascent;
    float lineHeight;
    int ptsize;
} graphics_Font;


int graphics_Font_getWrap(graphics_Font *font, char const* line, int wraplimit, char **wrappedtext);

void graphics_font_init();

int graphics_Font_new(graphics_Font *dst, char const* filename, int ptsize);

/* An axis of a variable font (weight, width, ...) by its OpenType tag, and
 * where on it to draw, in the axis's own units. */
typedef struct {
    FT_ULong tag;
    double value;
} graphics_FontAxis;

/* graphics_Font_new() at a place on the font's axes, each value clamped to its
 * axis. The axes not named stay at their defaults; one the font lacks is
 * ignored, as is every one of them on a font without axes. */
int graphics_Font_newWithAxes(graphics_Font *dst, char const *filename, int ptsize,
                              graphics_FontAxis const *axes, int count);

/* True when the font has a glyph of its own for every character of text (line
 * breaks aside), so none of them is drawn as the "missing" box. */
bool graphics_Font_hasGlyphs(graphics_Font const *font, char const *text);

void graphics_Font_free(graphics_Font *obj);

int graphics_Font_getHeight(graphics_Font const* font);

int graphics_Font_getAscent(graphics_Font const* font);

int graphics_Font_getDescent(graphics_Font const* font);

int graphics_Font_getBaseline(graphics_Font const* font);

int graphics_Font_getWidth(graphics_Font * font, char const* line);

typedef enum {
    graphics_TextAlign_center,
    graphics_TextAlign_left,
    graphics_TextAlign_right,
    graphics_TextAlign_justify
} graphics_TextAlign;

void graphics_Font_render(graphics_Font* font, char const* text, int x, int y, float r, float sx, float sy, float ox, float oy, float kx, float ky);
void graphics_Font_printf(graphics_Font* font, char const* text, int px, int py, int limit, graphics_TextAlign align, float r, float sx, float sy, float ox, float oy, float kx, float ky);

void graphics_Font_setFilter(graphics_Font *font, graphics_Filter const* filter);
void graphics_Font_getFilter(graphics_Font *font, graphics_Filter *filter);
