/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "../include/shader.h"
#include "../include/graphics.h"
#include "../include/image.h"
#include "../include/utils.h"

static struct {
    graphics_Shader *activeShader;
    graphics_Shader defaultShader;
} moduleData;

/* A log the backend gave (malloc'd or NULL) as the shader keeps it: "" for
 * none. NULL only when memory ran out. */
static char *graphics_Shader_log(char *log) {
    if (log) {
        return log;
    }
    char *empty = malloc(1);
    if (empty) {
        *empty = 0;
    }
    return empty;
}

static void graphics_Shader_freeWarnings(graphics_Shader *shader) {
    free(shader->warnings.vertex);
    free(shader->warnings.fragment);
    free(shader->warnings.program);
    shader->warnings.vertex = shader->warnings.fragment = shader->warnings.program = NULL;
}

/* What master printed for a failure (shader.c's compile and link errors);
 * the backend's log already carries GL ES's hint on ES. */
static graphics_ShaderCompileStatus graphics_Shader_report(const clove_gfx_shader_result *result) {
    switch (result->status) {
    case CLOVE_GFX_SHADER_VERTEX_ERROR:
        clove_error("%s %s\n", "vertex shader compile error",
                    result->vertex_log && *result->vertex_log ? result->vertex_log : "(no log)");
        return graphics_ShaderCompileStatus_vertexError;
    case CLOVE_GFX_SHADER_FRAGMENT_ERROR:
        clove_error("%s %s\n", "fragment shader compile error",
                    result->fragment_log && *result->fragment_log ? result->fragment_log
                                                                  : "(no log)");
        return graphics_ShaderCompileStatus_fragmentError;
    default: /* LINK_ERROR, UNSUPPORTED, no backend */
        clove_error("ERROR OpenGL : unable to compile shader\n");
        clove_error("%s", result->program_log ? result->program_log : "");
        return graphics_ShaderCompileStatus_linkError;
    }
}

/* One unit per extra sampler slot (1..): the reflection numbers them in
 * alphabetical order of their names, as master's units were. */
static bool graphics_Shader_allocateUnits(graphics_Shader *shader) {
    int slots = 0;
    for (int i = 0; i < shader->reflection.count; ++i) {
        const clove_gfx_uniform *u = &shader->reflection.uniforms[i];
        if (u->type == CLOVE_GFX_UNIFORM_SAMPLER_2D && u->slot > slots) {
            slots = u->slot;
        }
    }
    shader->textureUnitCount = slots;
    shader->textureUnits = slots > 0 ? calloc((size_t)slots, sizeof(*shader->textureUnits)) : NULL;
    if (slots > 0 && !shader->textureUnits) {
        shader->textureUnitCount = 0;
        return false;
    }
    for (int s = 0; s < slots; ++s) {
        shader->textureUnits[s].slot = s + 1;
    }
    return true;
}

/* CLOVE_SHADER_DUMP=<dir>: each shader's bodies go to <dir>/<hash>.vert and
 * .frag (none for a default body), for tests/gfx_backend/reflection.sh,
 * which compares what every backend reflects of them. */
static void graphics_Shader_dumpBody(const char *dir, unsigned long hash, const char *suffix,
                                     const char *body) {
    enum { PATH_BYTES = 1024 };
    char path[PATH_BYTES];
    if (!body || snprintf(path, sizeof(path), "%s/%08lx.%s", dir, hash, suffix) >= PATH_BYTES) {
        return;
    }
    FILE *file = fopen(path, "wb");
    if (file) {
        fputs(body, file);
        fclose(file);
    }
}

static void graphics_Shader_dump(const char *vertex, const char *fragment) {
    enum { FNV_OFFSET = 2166136261u, FNV_PRIME = 16777619u, SEPARATOR = 1 };
    const unsigned long HASH_MASK = 0xffffffffUL; /* 32 bits, as the file names have */
    const char *dir = getenv("CLOVE_SHADER_DUMP");
    if (!dir || !*dir) {
        return;
    }
    unsigned long hash = FNV_OFFSET;
    const char *parts[2] = {vertex ? vertex : "", fragment ? fragment : ""};
    for (int i = 0; i < 2; i++) {
        for (const char *c = parts[i]; *c; c++) {
            hash = ((hash ^ (unsigned char)*c) * FNV_PRIME) & HASH_MASK;
        }
        hash = ((hash ^ SEPARATOR) * FNV_PRIME) & HASH_MASK;
    }
    graphics_Shader_dumpBody(dir, hash, "vert", vertex);
    graphics_Shader_dumpBody(dir, hash, "frag", fragment);
    if (!vertex && !fragment) {
        graphics_Shader_dumpBody(dir, hash, "default", "");
    }
}

graphics_ShaderCompileStatus graphics_Shader_new(graphics_Shader *shader, char const *vertexCode,
                                                 char const *fragmentCode) {
    memset(shader, 0, sizeof(*shader));
    graphics_Shader_dump(vertexCode, fragmentCode);
    const clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_LOVE_2D, vertexCode, fragmentCode, NULL};
    clove_gfx_shader_result result = {CLOVE_GFX_SHADER_LINK_ERROR, NULL, NULL, NULL};
    shader->shader = clove_gfx ? clove_gfx->shader_new(&desc, &shader->reflection, &result) : NULL;
    shader->warnings.vertex = graphics_Shader_log(result.vertex_log);
    shader->warnings.fragment = graphics_Shader_log(result.fragment_log);
    shader->warnings.program = graphics_Shader_log(result.program_log);
    if (!shader->shader) {
        graphics_ShaderCompileStatus status = graphics_Shader_report(&result);
        graphics_Shader_freeWarnings(shader);
        return status;
    }
    shader->gfx = clove_gfx;
    if (!graphics_Shader_allocateUnits(shader)) {
        clove_error("Error: out of memory for a shader's texture units\n");
    }
    shader->customShader = false;
    return graphics_ShaderCompileStatus_okay;
}

/* With the backend that made it: without GL after a shutdown. */
void graphics_Shader_free(graphics_Shader *shader) {
    for (int i = 0; i < shader->textureUnitCount && shader->textureUnits; ++i) {
        graphics_ShaderTextureUnit_set(&shader->textureUnits[i], NULL);
    }
    free(shader->textureUnits);
    shader->textureUnits = NULL;
    shader->textureUnitCount = 0;
    graphics_Shader_freeWarnings(shader);
    if (shader->gfx && shader->shader) {
        shader->gfx->shader_free(shader->shader); /* its reflection too */
    }
    shader->shader = NULL;
    shader->gfx = NULL;
    memset(&shader->reflection, 0, sizeof(shader->reflection));
    if (moduleData.activeShader == shader) {
        moduleData.activeShader = &moduleData.defaultShader;
    }
}

clove_gfx_shader *graphics_Shader_prepareDraw(void) {
    graphics_Shader *shader = moduleData.activeShader;
    if (!clove_gfx || !shader || !shader->shader || shader->gfx != clove_gfx) {
        return NULL;
    }
    for (int i = 0; i < shader->textureUnitCount; ++i) {
        const graphics_TextureRef *ref = shader->textureUnits[i].texture;
        clove_gfx->shader_texture(shader->shader, shader->textureUnits[i].slot,
                                  ref ? ref->texture : NULL);
    }
    clove_gfx->shader_use(shader->shader);
    return shader->shader;
}

bool graphics_Shader_hasCustomShader(graphics_Shader *shader) {
    return shader->customShader;
}

void graphics_setDefaultShader(void) {
    moduleData.activeShader = &moduleData.defaultShader;
    moduleData.activeShader->customShader = false;
}

void graphics_setShader(graphics_Shader *shader) {
    moduleData.activeShader = shader;
    moduleData.activeShader->customShader = shader != &moduleData.defaultShader;
}

graphics_Shader *graphics_getShader(void) {
    return moduleData.activeShader;
}

/* Made when the graphics start, not at its first draw (backend.h shader_new). */
void graphics_shader_init(void) {
    graphics_Shader_new(&moduleData.defaultShader, NULL, NULL);
    moduleData.activeShader = &moduleData.defaultShader;
}

void graphics_shader_shutdown(void) {
    graphics_Shader_free(&moduleData.defaultShader);
    moduleData.activeShader = &moduleData.defaultShader;
}

int graphics_getMaxTextureUnits(void) {
    if (!clove_gfx) {
        return 0;
    }
    clove_gfx_caps caps;
    clove_gfx->caps(&caps);
    return caps.max_texture_slots;
}

graphics_ShaderUniformType graphics_shader_toLoveType(clove_gfx_uniform_type type) {
    switch (type) {
    case CLOVE_GFX_UNIFORM_BOOL:
    case CLOVE_GFX_UNIFORM_BVEC2:
    case CLOVE_GFX_UNIFORM_BVEC3:
    case CLOVE_GFX_UNIFORM_BVEC4:
        return graphics_ShaderUniformType_bool;
    case CLOVE_GFX_UNIFORM_INT:
    case CLOVE_GFX_UNIFORM_IVEC2:
    case CLOVE_GFX_UNIFORM_IVEC3:
    case CLOVE_GFX_UNIFORM_IVEC4:
        return graphics_ShaderUniformType_int;
    case CLOVE_GFX_UNIFORM_FLOAT:
    case CLOVE_GFX_UNIFORM_VEC2:
    case CLOVE_GFX_UNIFORM_VEC3:
    case CLOVE_GFX_UNIFORM_VEC4:
    case CLOVE_GFX_UNIFORM_MAT2:
    case CLOVE_GFX_UNIFORM_MAT3:
    case CLOVE_GFX_UNIFORM_MAT4:
        return graphics_ShaderUniformType_float;
    case CLOVE_GFX_UNIFORM_SAMPLER_2D:
        return graphics_ShaderUniformType_sampler;
    default:
        return graphics_ShaderUniformType_none;
    }
}

static int graphics_Shader_compareName(const void *key, const void *member) {
    return strcmp((const char *)key, ((const clove_gfx_uniform *)member)->name);
}

/* "name[i]": the base name into `base` and i into *element; false when the
 * brackets hold anything but decimal digits. Without brackets: the name, 0. */
static bool graphics_Shader_splitElement(char const *name, char *base, size_t size, int *element) {
    size_t len = strlen(name);
    const char *open = len > 0 && name[len - 1] == ']' ? strrchr(name, '[') : NULL;
    size_t baseLen = open ? (size_t)(open - name) : len;
    if (baseLen + 1 > size) {
        return false;
    }
    memcpy(base, name, baseLen);
    base[baseLen] = 0;
    *element = 0;
    if (!open) {
        return true;
    }
    const char *digit = open + 1;
    if (*digit == ']') {
        return false;
    }
    enum { DECIMAL = 10 };
    long value = 0;
    for (; *digit != ']'; ++digit) {
        if (*digit < '0' || *digit > '9' || value > (long)INT32_MAX / DECIMAL) {
            return false;
        }
        value = value * DECIMAL + (*digit - '0');
    }
    *element = (int)value;
    return true;
}

const clove_gfx_uniform *graphics_Shader_findUniform(graphics_Shader const *shader,
                                                     char const *name, int *index, int *first) {
    enum { NAME_MAX_BYTES = 256 };
    char base[NAME_MAX_BYTES];
    int element = 0;
    if (!shader->shader || !name ||
        !graphics_Shader_splitElement(name, base, sizeof(base), &element)) {
        return NULL;
    }
    const clove_gfx_uniform *u =
        bsearch(base, shader->reflection.uniforms, (size_t)shader->reflection.count,
                sizeof(clove_gfx_uniform), graphics_Shader_compareName);
    if (!u || element >= u->elements) {
        return NULL; /* GL's -1: no such name, or an element past the array */
    }
    *index = (int)(u - shader->reflection.uniforms);
    *first = element;
    return u;
}

void graphics_Shader_send(graphics_Shader *shader, int index, int first, int count,
                          const void *data) {
    if (shader->gfx && shader->gfx == clove_gfx && shader->shader) {
        clove_gfx->shader_uniform(shader->shader, index, first, count, data);
    }
}

void graphics_ShaderTextureUnit_set(graphics_ShaderTextureUnitInfo *unit,
                                    struct graphics_TextureRef *texture) {
    graphics_TextureRef *old = unit->texture;
    unit->texture = graphics_TextureRef_retain(texture);
    graphics_TextureRef_release(old);
}
