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

#include "../graphics/backend/backend.h"
#include "quad.h"
#include "vector.h"

/* A LÖVE-style shader is the graphics backend's (docs/GRAPHICS_BACKEND.md
 * 5.10): shared code hands the bodies to shader_new(), which wraps them in its
 * dialect, and keeps the reflection, the extra samplers' textures and the
 * three logs. */

typedef enum {
    graphics_ShaderUniformType_float,
    graphics_ShaderUniformType_int,
    graphics_ShaderUniformType_bool,
    graphics_ShaderUniformType_sampler,
    graphics_ShaderUniformType_none
} graphics_ShaderUniformType;

struct graphics_TextureRef;

/* An extra sampler's slot (1..) and the image texture it samples: the image's
 * shared name (image.h graphics_TextureRef), which follows the image to a new
 * texture and goes to NULL when the image is freed. */
typedef struct {
    int slot;
    struct graphics_TextureRef *texture;
} graphics_ShaderTextureUnitInfo;

/* Points a unit at an image's texture (NULL: none), holding its name. */
void graphics_ShaderTextureUnit_set(graphics_ShaderTextureUnitInfo *unit,
                                    struct graphics_TextureRef *texture);

typedef struct {
    clove_gfx_shader *shader;
    const clove_gfx_backend *gfx; /* the backend that made it */
    clove_gfx_reflection reflection;

    int textureUnitCount; /* the extra samplers: units[slot - 1] */
    graphics_ShaderTextureUnitInfo *textureUnits;

    /* love.graphics.getShaderWarnings(): each stage's log and the program's,
     * "" when empty, kept on success too. */
    struct {
        char *fragment;
        char *vertex;
        char *program;
    } warnings;

    /* True for a script's shader, false for CLove's own. */
    bool customShader;
} graphics_Shader;

typedef enum {
    graphics_ShaderCompileStatus_okay,
    graphics_ShaderCompileStatus_linkError,
    graphics_ShaderCompileStatus_vertexError,
    graphics_ShaderCompileStatus_fragmentError
} graphics_ShaderCompileStatus;

/* NULL vertex or fragment code: the default position() or effect(). On a
 * failure the error is printed, as master printed it, and nothing is left
 * to free. */
graphics_ShaderCompileStatus graphics_Shader_new(graphics_Shader *shader, char const *vertexCode,
                                                 char const *fragmentCode);
void graphics_Shader_free(graphics_Shader *shader);

graphics_Shader *graphics_getShader(void);
void graphics_shader_init(void);
void graphics_shader_shutdown(void);
void graphics_setDefaultShader(void);
void graphics_setShader(graphics_Shader *shader);
bool graphics_Shader_hasCustomShader(graphics_Shader *shader);

/* The active shader, ready for a draw: its extra samplers given their
 * textures as they are now, and made the backend's current shader. */
clove_gfx_shader *graphics_Shader_prepareDraw(void);

/* The uniform `name` names: a reflected name, or "name[i]" for element i of
 * an array (what glGetUniformLocation took). Its index in the reflection and
 * the element i; NULL when there is none, or i is past the array. */
const clove_gfx_uniform *graphics_Shader_findUniform(graphics_Shader const *shader,
                                                     char const *name, int *index, int *first);

/* `count` elements from element `first` of the uniform at `index`, as its
 * declared type: floats for the float types, int32 for ints and bools,
 * matrices column-major (backend.h shader_uniform). */
void graphics_Shader_send(graphics_Shader *shader, int index, int first, int count,
                          const void *data);

/* The texture slots a shader can have: caps.max_texture_slots (docs 5.13). */
int graphics_getMaxTextureUnits(void);

/* The clove_gfx type's CLove kind. */
graphics_ShaderUniformType graphics_shader_toLoveType(clove_gfx_uniform_type type);
