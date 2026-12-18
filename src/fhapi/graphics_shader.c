/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "graphics_shader.h"

#include "../3rdparty/FH/src/value.h"
#include "../3rdparty/slre/slre.h"

#include <string.h>
#include <stdlib.h>

#include "../include/filesystem.h"
#include "../include/minmax.h"

#include "image.h"

static void shader_gc(void *data) {
    fh_graphics_Shader *shader = data;
    graphics_Shader_free(&shader->shader);
    free(shader);
}

static struct {
    struct slre fragmentSingleShaderDetectRegex;
    struct slre vertexShaderDetectRegex;
    void * sendValueBuffer;
    int sendValueBufferSize;
    fh_graphics_Shader *currentShader;
} moduleData;

static char const * fragmentSingleShaderDetectRegexSrc = "vec4\\s*effect\\s*\\(";
static char const * vertexShaderDetectRegexSrc = "vec4\\s*position\\s*\\(";

bool static isVertexShader(char const* str) {
    return slre_match(&moduleData.vertexShaderDetectRegex, str, strlen(str), NULL);
}

bool static isSingleFragmentShader(char const* str) {
    return slre_match(&moduleData.fragmentSingleShaderDetectRegex, str, strlen(str), NULL);
}

static int fn_love_graphics_newShader(struct fh_program *prog,
                                      struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 1)
        return fh_set_error(prog, "love.graphics.newShader(): expected at least 1 argument, got %d",
                            n_args);

    if (!fh_is_string(&args[0]))
        return fh_set_error(prog, "Expected vertex source");

    const char *vertexSrc = fh_get_string(&args[0]);
    const char *fragmentSrc = NULL;

    char *loadedFile1 = NULL;
    char *loadedFile2 = NULL;

    if (n_args == 2) {
        if (!fh_is_string(&args[1])) {
            return fh_set_error(prog, "expected string as second argument");
        }
        fragmentSrc = fh_get_string(&args[1]);

        // Either argument may be GLSL source or a path to a file holding it.
        // The test used to be inverted here -- source that already *was* a
        // vertex shader got handed to filesystem_read() as a filename -- so
        // newShader(vertexSource, fragmentSource), the form LOVE uses, always
        // failed. The fragment branch just below has always had it right.
        if (!isVertexShader(vertexSrc)) {
            filesystem_read(vertexSrc, &loadedFile1);
            if (!loadedFile1 || !isVertexShader(loadedFile1)) {
                free(loadedFile1);
                return fh_set_error(prog, "input 1 is not a valid vertex shader");
            }
            vertexSrc = loadedFile1;
        }

        if(!isSingleFragmentShader(fragmentSrc)) {
            filesystem_read(fragmentSrc, &loadedFile2);
            if(!loadedFile2 || !isSingleFragmentShader(loadedFile2)) {
                free(loadedFile1);
                free(loadedFile2);
                return fh_set_error(prog, "input 2 is not a valid fragment shader");
            }
            fragmentSrc = loadedFile2;
        }
    } else if (n_args == 1) {
        if(isVertexShader(vertexSrc)) {
            // nothing required
        } else if(isSingleFragmentShader(vertexSrc)) {
            fragmentSrc = vertexSrc;
            vertexSrc = NULL;
        } else {
            // TODO
            int loadedFile1Size = filesystem_read(vertexSrc, &loadedFile1);
            (void) loadedFile1Size;
            if(!loadedFile1) {
                return fh_set_error(prog, "could not open file");
            }

            if(isSingleFragmentShader(loadedFile1)) {
                fragmentSrc = loadedFile1;
                vertexSrc = NULL;
            } else if(isVertexShader(loadedFile1)) {
                vertexSrc = loadedFile1;
                fragmentSrc = NULL;
            } else {
                free(loadedFile1);
                return fh_set_error(prog, "input is not a valid shader");
            }
        }
    } else {
        return fh_set_error(prog, "Invalid parameter");
    }

    fh_graphics_Shader *shader = malloc(sizeof(fh_graphics_Shader));
    graphics_ShaderCompileStatus status = graphics_Shader_new(&shader->shader, vertexSrc, fragmentSrc);
    switch (status) {
    case graphics_ShaderCompileStatus_okay:
        break;
    case graphics_ShaderCompileStatus_linkError:
    {
        free(loadedFile1);
        free(loadedFile2);
        free(shader);
        return fh_set_error(prog, "Failed to link shader!");
    }
    case graphics_ShaderCompileStatus_vertexError:
    {
        free(loadedFile1);
        free(loadedFile2);
        free(shader);
        return fh_set_error(prog, "Failed to compile vertex shader!");
    }
    case graphics_ShaderCompileStatus_fragmentError:
    {
        free(loadedFile1);
        free(loadedFile2);
        free(shader);
        return fh_set_error(prog, "Failed to compile fragment shader!");
    }
    }

    free(loadedFile1);
    free(loadedFile2);

    shader->referencedTextures = 0;

    *ret = fh_new_c_obj(prog, shader, shader_gc, FH_GRAPHICS_SHADER);

    return 0;
}

static int fn_love_graphics_getShader(struct fh_program *prog,
                                      struct fh_value *ret, struct fh_value *args, int n_args) {
    if (!moduleData.currentShader) {
        *ret = fh_new_null();
        return 0;
    }
    *ret = fh_new_c_obj(prog, moduleData.currentShader, NULL, FH_GRAPHICS_SHADER);
    return 0;
}

static int fn_love_graphics_setShader(struct fh_program *prog,
                                      struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.graphics.setShader(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_SHADER)) {
        moduleData.currentShader = fh_get_c_obj_value(&args[0]);
        graphics_setShader(&moduleData.currentShader->shader);
    } else {
        graphics_setDefaultShader();
        moduleData.currentShader = NULL;
    }
    *ret = fh_new_null();
    return 0;
}

static char const vertexName[] = "vertex shader:\n";
static char const fragmentName[] = "\npixel shader:\n";
static char const programName[] = "\nprogram:\n";

static char *pushShaderInfoLog(graphics_Shader const* shader) {
    size_t len = strlen(shader->warnings.fragment)
            + strlen(shader->warnings.vertex)
            + strlen(shader->warnings.program)
            + strlen(vertexName)
            + strlen(fragmentName)
            + strlen(programName);

    char * fullLog = malloc(len + 1);
    strcpy(fullLog, vertexName);
    strcat(fullLog, shader->warnings.vertex);
    strcat(fullLog, fragmentName);
    strcat(fullLog, shader->warnings.fragment);
    strcat(fullLog, programName);
    strcat(fullLog, shader->warnings.program);
    fullLog[len] = '\0';
    return fullLog;
}

static int fn_love_graphics_getShaderWarnings(struct fh_program *prog,
                                              struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.graphics.getShaderWarnings(): expected 1 argument, got %d",
                            n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_SHADER))
        return fh_set_error(prog, "Expected shader");

    fh_graphics_Shader const* shader = fh_get_c_obj_value(&args[0]);

    char *warning = pushShaderInfoLog(&shader->shader);
    *ret = fh_new_string(prog, warning);
    free(warning);
    return 0;
}

/* The sends keep master's GL outcome from the reflected type (docs 5.10): a
 * send reaches only the types glUniform*v reached, anything else is ignored
 * as GL's error ignored it, and a missing name is ignored too unless the send
 * errors on it. */
static const clove_gfx_uniform *uniformOf(fh_graphics_Shader *shader, const char *name, int *index,
                                          int *first) {
    return graphics_Shader_findUniform(&shader->shader, name, index, first);
}

static bool isIntOrBool(clove_gfx_uniform_type type) {
    return type == CLOVE_GFX_UNIFORM_INT || type == CLOVE_GFX_UNIFORM_BOOL;
}

/* An int or a bool, as glUniform1iv set them (a sampler too on GL: ignored
 * from phase 0c, docs 5.14). */
static void sendInt32(fh_graphics_Shader *shader, const char *name, int32_t v) {
    int index = 0;
    int first = 0;
    const clove_gfx_uniform *u = uniformOf(shader, name, &index, &first);
    if (u && isIntOrBool(u->type)) {
        graphics_Shader_send(&shader->shader, index, first, 1, &v);
    }
}

static int fn_love_shader_sendInteger(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 3)
        return fh_set_error(prog, "Expected 3 arguments, got '%d'", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_SHADER)
            || !fh_is_string(&args[1])
            || !fh_is_number(&args[2]))
        return fh_set_error(prog, "Expected shader, 'extern' aka uniform name and an integer");

    fh_graphics_Shader *shader = fh_get_c_obj_value(&args[0]);
    sendInt32(shader, fh_get_string(&args[1]), (int32_t)(int)fh_get_number(&args[2]));
    *ret = fh_new_null();
    return 0;
}

/* A float, as glUniform1fv set it: a float, or a bool, which stores f != 0. */
static int fn_love_shader_sendFloat(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 3)
        return fh_set_error(prog, "Expected 3 arguments, got '%d'", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_SHADER)
            || !fh_is_string(&args[1])
            || !fh_is_number(&args[2]))
        return fh_set_error(prog, "Expected shader, 'extern' aka uniform name and a float");

    fh_graphics_Shader *shader = fh_get_c_obj_value(&args[0]);
    int index = 0;
    int first = 0;
    const clove_gfx_uniform *u = uniformOf(shader, fh_get_string(&args[1]), &index, &first);
    float v = (float)fh_get_number(&args[2]);
    if (u && u->type == CLOVE_GFX_UNIFORM_FLOAT) {
        graphics_Shader_send(&shader->shader, index, first, 1, &v);
    } else if (u && u->type == CLOVE_GFX_UNIFORM_BOOL) {
        int32_t b = v != 0.0f;
        graphics_Shader_send(&shader->shader, index, first, 1, &b);
    }
    *ret = fh_new_null();
    return 0;
}

static int fn_love_shader_sendBool(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 3)
        return fh_set_error(prog, "Expected 3 arguments, got '%d'", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_SHADER)
            || !fh_is_string(&args[1])
            || !fh_is_bool(&args[2]))
        return fh_set_error(prog, "Expected shader, extern' aka uniform name and a bool");

    fh_graphics_Shader *shader = fh_get_c_obj_value(&args[0]);
    sendInt32(shader, fh_get_string(&args[1]), args[2].data.b ? 1 : 0);
    *ret = fh_new_null();
    return 0;
}

/* N numbers, as glUniformNfv set them: a vecN, or a bvecN, which stores
 * f != 0 for each; never an ivecN. */
enum { VECTOR_MAX = 4 };

/* n floats to the vecN or the bvecN `name` names; anything else is GL's
 * error, ignored. */
static void sendVectorValues(fh_graphics_Shader *shader, const char *name, const float *v,
                             uint32_t n) {
    static const clove_gfx_uniform_type FLOATS[VECTOR_MAX + 1] = {
        CLOVE_GFX_UNIFORM_OTHER, CLOVE_GFX_UNIFORM_OTHER, CLOVE_GFX_UNIFORM_VEC2,
        CLOVE_GFX_UNIFORM_VEC3, CLOVE_GFX_UNIFORM_VEC4};
    static const clove_gfx_uniform_type BOOLS[VECTOR_MAX + 1] = {
        CLOVE_GFX_UNIFORM_OTHER, CLOVE_GFX_UNIFORM_OTHER, CLOVE_GFX_UNIFORM_BVEC2,
        CLOVE_GFX_UNIFORM_BVEC3, CLOVE_GFX_UNIFORM_BVEC4};
    int index = 0;
    int first = 0;
    const clove_gfx_uniform *u = uniformOf(shader, name, &index, &first);
    if (u && u->type == FLOATS[n]) {
        graphics_Shader_send(&shader->shader, index, first, 1, v);
    } else if (u && u->type == BOOLS[n]) {
        int32_t b[VECTOR_MAX];
        for (uint32_t i = 0; i < n; i++) {
            b[i] = v[i] != 0.0f;
        }
        graphics_Shader_send(&shader->shader, index, first, 1, b);
    }
}

static int fn_love_shader_sendVector(struct fh_program *prog,
                                     struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 3)
        return fh_set_error(prog, "Expected 3 arguments, got '%d'", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_SHADER)
            || !fh_is_string(&args[1])
            || !fh_is_array(&args[2]))
        return fh_set_error(prog, "Expected shader, 'extern' aka uniform name and a vector");

    fh_graphics_Shader *shader = fh_get_c_obj_value(&args[0]);
    struct fh_array *arr = GET_VAL_ARRAY(&args[2]);
    if (arr->len < 2 || arr->len > VECTOR_MAX)
        return fh_set_error(prog, "Invalid array length!");

    float v[VECTOR_MAX];
    for (uint32_t i = 0; i < arr->len; i++) {
        if (!fh_is_number(&arr->items[i]))
            return fh_set_error(prog, "Expected float got '%s'", fh_type_to_str(prog, arr->items[i].type));
        v[i] = (float)fh_get_number(&arr->items[i]);
    }

    sendVectorValues(shader, fh_get_string(&args[1]), v, arr->len);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_shader_sendMatrice(struct fh_program *prog,
                                      struct fh_value *ret, struct fh_value *args, int n_args) {

    if (n_args != 3)
        return fh_set_error(prog, "Expected 3 arguments, got '%d'", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_SHADER)
            || !fh_is_string(&args[1])
            || !fh_is_array(&args[2]))
        return fh_set_error(prog, "Expected shader, 'extern' aka uniform name and a vector");

    fh_graphics_Shader *shader = fh_get_c_obj_value(&args[0]);
    const char *name = fh_get_string(&args[1]);

    int index = 0;
    int first = 0;
    const clove_gfx_uniform *u = uniformOf(shader, name, &index, &first);
    if (!u) {
        return fh_set_error(prog, "Cannot find extern matrice named '%s'", name);
    }
    clove_gfx_uniform_type type;

    struct fh_array *arr = GET_VAL_ARRAY(&args[2]);

    // A mat2 is 4 floats, a mat3 is 9 and a mat4 is 16. This used to accept
    // 2, 3 or 4 and hand them to the *vector* upload, so it both read past
    // the end of the array and called the wrong glUniform for the location.
    if (arr->len == 4) {
        type = CLOVE_GFX_UNIFORM_MAT2;
    } else if (arr->len == 9) {
        type = CLOVE_GFX_UNIFORM_MAT3;
    } else if (arr->len == 16) {
        type = CLOVE_GFX_UNIFORM_MAT4;
    } else
        return fh_set_error(
            prog,
            "love.shader.sendMatrice(): expected 4, 9 or 16 numbers (mat2, mat3 or mat4), got %d",
            (int)arr->len);

    float *v = malloc(sizeof(float) * arr->len);
    if (!v)
        return fh_set_error(prog, "out of memory");

    for (uint32_t i = 0; i < arr->len; i++) {
        if (!fh_is_number(&arr->items[i])) {
            free(v);
            return fh_set_error(prog, "Expected float got '%s'", fh_type_to_str(prog, arr->items[i].type));
        }
        v[i] = (float)fh_get_number(&arr->items[i]);
    }
    if (u->type == type) { /* a matrix of another size: GL's error, ignored */
        graphics_Shader_send(&shader->shader, index, first, 1, v);
    }
    free(v);

    *ret = fh_new_null();
    return 0;
}

static int fn_love_shader_sendTexture(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {

    if (n_args != 3)
        return fh_set_error(prog, "Expected 3 arguments, got '%d'", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_SHADER)
            || !fh_is_string(&args[1])
            || !fh_is_c_obj_of_type(&args[2], FH_IMAGE_TYPE))
        return fh_set_error(prog, "Expected shader, extern name and a image");

    fh_graphics_Shader *shader = fh_get_c_obj_value(&args[0]);
    const char *name = fh_get_string(&args[1]);

    fh_image_t *v = fh_get_c_obj_value(&args[2]);

    int index = 0;
    int first = 0;
    if (!uniformOf(shader, name, &index, &first)) {
        return fh_set_error(prog, "Cannot find extern variable named '%s'", name);
    }

    if (shader->referencedTextures >= graphics_getMaxTextureUnits())
        return fh_set_error(prog, "Reached maximum number, '%d' of textures per shader", graphics_getMaxTextureUnits());

    // Past the shader's last extra sampler a send is ignored (docs 5.14):
    // the counter used to walk past the end of textureUnits, a heap write.
    if (shader->referencedTextures >= shader->shader.textureUnitCount) {
        *ret = fh_new_null();
        return 0;
    }

    // The image's shared name, not its GL name now: the image may make a new
    // texture later (a refresh with data of another size, a vector re-raster).
    graphics_ShaderTextureUnit_set(&shader->shader.textureUnits[shader->referencedTextures++],
                                   v->img->ref);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_graphics_getMaxTextureUnits(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    UNUSED(prog);
    UNUSED(args);
    UNUSED(n_args);
    *ret = fh_new_number(graphics_getMaxTextureUnits());
    return 0;
}

// LOVE spells all of the above as one Shader:send(name, value). Dispatching
// on the FH value's type gives the same thing, and the typed entry points
// stay available for when a script wants to be explicit.
static int fn_love_shader_send(struct fh_program *prog,
                               struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 3)
        return fh_set_error(
            prog, "love.shader.send(): expected 3 arguments (shader, name, value), got %d", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_SHADER) || !fh_is_string(&args[1]))
        return fh_set_error(prog, "Expected shader and the 'extern' aka uniform name");

    if (fh_is_bool(&args[2]))
        return fn_love_shader_sendBool(prog, ret, args, n_args);
    if (fh_is_number(&args[2]))
        return fn_love_shader_sendFloat(prog, ret, args, n_args);
    if (fh_is_c_obj_of_type(&args[2], FH_IMAGE_TYPE))
        return fn_love_shader_sendTexture(prog, ret, args, n_args);
    if (fh_is_array(&args[2])) {
        /* Four numbers are a vec4 or a mat2: the uniform's declared type
         * says which, the way LOVE's Shader:send decides. Guessing from the
         * length alone sent every vec4 as a mat2, which GL refuses
         * (GL_INVALID_OPERATION), so the uniform kept its old value. */
        fh_graphics_Shader *shader = fh_get_c_obj_value(&args[0]);
        int index = 0;
        int first = 0;
        const clove_gfx_uniform *u = uniformOf(shader, fh_get_string(&args[1]), &index, &first);
        if (u) {
            switch (u->type) {
            case CLOVE_GFX_UNIFORM_MAT2:
            case CLOVE_GFX_UNIFORM_MAT3:
            case CLOVE_GFX_UNIFORM_MAT4:
                return fn_love_shader_sendMatrice(prog, ret, args, n_args);
            default:
                return fn_love_shader_sendVector(prog, ret, args, n_args);
            }
        }
        struct fh_array *arr = GET_VAL_ARRAY(&args[2]);
        if (arr->len == 4 || arr->len == 9 || arr->len == 16)
            return fn_love_shader_sendMatrice(prog, ret, args, n_args);
        return fn_love_shader_sendVector(prog, ret, args, n_args);
    }

    return fh_set_error(prog, "love.shader.send(): don't know how to send a '%s'",
                        fh_type_to_str(prog, args[2].type));
}

#define DEF_FN(name) { #name, fn_##name }
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_graphics_newShader),
    DEF_FN(love_graphics_setShader),
    DEF_FN(love_graphics_getShader),
    DEF_FN(love_graphics_getMaxTextureUnits),
    DEF_FN(love_graphics_getShaderWarnings),
    DEF_FN(love_shader_send),
    DEF_FN(love_shader_sendFloat),
    DEF_FN(love_shader_sendInteger),
    DEF_FN(love_shader_sendBool),
    DEF_FN(love_shader_sendVector),
    DEF_FN(love_shader_sendMatrice),
    DEF_FN(love_shader_sendTexture),
};

void fh_graphics_shader_register(struct fh_program *prog) {
    moduleData.currentShader = NULL;

    slre_compile(&moduleData.fragmentSingleShaderDetectRegex, fragmentSingleShaderDetectRegexSrc);
    slre_compile(&moduleData.vertexShaderDetectRegex, vertexShaderDetectRegexSrc);

    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs)/sizeof(c_funcs[0]));
}
