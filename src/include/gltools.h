/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

/* Texture filters and wraps as CLove names them, and the calls that send
 * them to a graphics backend texture (docs/GRAPHICS_BACKEND.md 5.11). What a
 * script reads back with getFilter()/getWrap() is kept on the CPU: master read
 * it from GL, and these copies are what those reads returned. */

typedef enum {
  graphics_FilterMode_none = 0,
  graphics_FilterMode_nearest = 1,
  graphics_FilterMode_linear = 2
} graphics_FilterMode;

typedef struct {
  float maxAnisotropy;
  float mipmapLodBias;
  graphics_FilterMode minMode;
  graphics_FilterMode magMode;
  graphics_FilterMode mipmapMode;
} graphics_Filter;

/* CLove's own values (master's were GL's enums). */
typedef enum { graphics_WrapMode_clamp = 0, graphics_WrapMode_repeat = 1 } graphics_WrapMode;

typedef struct {
    graphics_WrapMode verMode;
    graphics_WrapMode horMode;
} graphics_Wrap;

struct clove_gfx_texture;

/* What a texture reads back before any setFilter(): texture_new's linear
 * filters, no mip filter, no bias, anisotropy 1 (GL's defaults). */
extern const graphics_Filter graphics_Texture_newFilter;

/* The largest anisotropy the GPU takes; 1 without anisotropic filtering. */
float graphics_Texture_getMaxAnisotropy(void);

/* Sends `filter` to the texture as master's graphics_Texture_setFilter() set
 * it: the wrap back to clamp (master's quirk, kept), and the mip chain built
 * from level 0 when there is a mip filter. *stored and *wrap become what
 * getFilter()/getWrap() then read. */
void graphics_Texture_setFilter(struct clove_gfx_texture *texture, const graphics_Filter *filter,
                                graphics_Filter *stored, graphics_Wrap *wrap);

/* Sends a wrap with the filter the texture has (`stored`); no mip chain is
 * built, as master's setWrap() built none. */
void graphics_Texture_setWrap(struct clove_gfx_texture *texture, const graphics_Filter *stored,
                              const graphics_Wrap *wrap);

/* The mip chain again, from level 0, when `stored` has a mip filter: after
 * level 0 changed (a glyph page's new glyphs, a re-rasterized vector image). */
void graphics_Texture_refreshMipmaps(struct clove_gfx_texture *texture,
                                     const graphics_Filter *stored);
