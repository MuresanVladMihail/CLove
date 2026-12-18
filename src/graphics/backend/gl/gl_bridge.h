/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

/* Phase 0b-c only (the phase plan's half-moved code): the GL names of what
 * the GL backend made, for shared code that still issues raw GL until phase
 * 0c moves it behind backend.h. Getters only, no state. Each use is marked
 * "bridge: until 0c"; 0c's last step deletes this header, and CI checks
 * that nothing includes it after that. */

#include "../backend.h"

/* The GL texture name of a backend texture (0 for NULL or one of an earlier
 * init()), for image.c's and font.c's raw draws of canvases. */
unsigned int clove_gfx_gl_texture_name(const clove_gfx_texture *texture);

/* The GL buffer name of a backend buffer (0 for NULL or one of an earlier
 * init()), for batch.c's, mesh.c's and image.c's raw draws. */
unsigned int clove_gfx_gl_buffer_name(const clove_gfx_buffer *buffer);

/* The one vertex array the backend binds for its draws (master's default
 * VAO), for mesh.c's and batch.c's raw draws. */
unsigned int clove_gfx_gl_vertex_array(void);
