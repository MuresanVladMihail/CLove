/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include "gl.h"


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

float graphics_Texture_getMaxAnisotropy(void);
void graphics_Texture_getFilter(GLuint texID, graphics_Filter *filter);
/* Sets the filter of a 2D texture. width x height is the size of its level 0
 * as uploaded (0 x 0 if nothing is yet): mipmaps are only built over a real
 * level 0, and the mip chain is sized from it. Desktop GL asks the texture
 * itself; OpenGL ES 3.0 cannot (glGetTexLevelParameteriv is ES 3.1), so it
 * goes by what the caller says. */
void graphics_Texture_setFilter(GLuint texID, const graphics_Filter *filter, int width, int height);
