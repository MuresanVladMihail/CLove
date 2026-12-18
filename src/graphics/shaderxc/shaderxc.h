/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/*
 * The run-time shader translator (docs/GRAPHICS_BACKEND.md, sections 5.10
 * and 11). A game's shader is CLove's GLSL 3.30 dialect -- LOVE-style
 * position() and effect() bodies -- and Idolbreakers builds shader text while
 * it runs, so a backend that is not OpenGL has to translate when newShader is
 * called:
 *
 *   GLSL 3.30 --glslang, Vulkan relaxed rules--> SPIR-V --SPIRV-Cross--> MSL
 *
 * Two kinds of input:
 *   - LOVE-style bodies (shaderxc_translateLove): shaderxc wraps them in the
 *     Metal variant of list_shaders.h's header and footer, with the per-draw
 *     built-ins in the explicit block CloveBuiltins (projection, view, model,
 *     textureRect as a vec4, size, color: 240 bytes, std140).
 *   - Complete GLSL 3.30 sources (shaderxc_translate), as the 3D world
 *     shader.
 * Every other uniform the game declares (`extern` or `uniform`) goes into one
 * user block, the same in both stages. Its reflection -- names, offsets,
 * strides, types -- replaces glGetActiveUniform and glGetUniformLocation; a
 * backend keeps a CPU copy of the user block, writes love.shader.send values
 * into it with shaderxc_pack and uploads it when it draws.
 *
 * Nothing here knows about a GPU. The translator is built where
 * CLOVE_SHADERXC is on (Apple by default, and tools/check.sh everywhere so
 * that CI tests it).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SHADERXC_MAX_UNIFORMS 64
#define SHADERXC_MAX_TEXTURES 16
#define SHADERXC_NAME_LEN 64
#define SHADERXC_ENTRY_LEN 32

/* The explicit block of the per-draw built-ins, and its size. */
#define SHADERXC_BUILTIN_BLOCK "CloveBuiltins"
#define SHADERXC_BUILTIN_BLOCK_SIZE 240

typedef enum { SHADERXC_MSL_MACOS, SHADERXC_MSL_IOS } shaderxc_Platform;

typedef enum { SHADERXC_VERTEX = 0, SHADERXC_FRAGMENT = 1, SHADERXC_STAGES = 2 } shaderxc_Stage;

typedef enum { SHADERXC_FLOAT = 1, SHADERXC_INT, SHADERXC_UINT, SHADERXC_BOOL } shaderxc_BaseType;

/* Where the MSL looks for things (the spec's Metal argument table), and the
 * clip-space conventions. */
typedef struct {
    shaderxc_Platform platform;
    int mslMajor; /* 0: MSL 2.1, what macOS 10.15 and iOS 13 run */
    int mslMinor;
    int builtinBuffer; /* [[buffer(n)]] of CloveBuiltins, in both stages */
    int userBuffer;    /* [[buffer(n)]] of the user block, in both stages */
    int textureBase;   /* [[texture(n)]]/[[sampler(n)]] of slot 0 */
    /* The sampler slot 0 binds: NULL for "tex", the LOVE-style name; the 3D
     * world shader's is "atlas". The others take slots 1.. by name. */
    char const *mainSampler;
    /* gl_Position.z from GL's -1..1 to Metal's 0..1, in the vertex shader.
     * CLove's Metal backend sets it for every shader it translates and
     * leaves the depth of its CPU projection alone, so the fix-up happens
     * exactly once, also in shaders that build gl_Position without the
     * projection uniform (the 3D world shader, a game's position()). */
    bool fixupClipSpace;
    bool flipVertexY; /* negate gl_Position.y */
    bool pointSize;   /* write [[point_size]] = 1, which Metal points need */
    /* Bytes the user block may take: a larger one is SHADERXC_UNSUPPORTED,
     * its size in the message (the Metal backend's 64 KB, the iOS
     * Simulator's constant-buffer limit). 0: no limit. */
    int maxUserBlockSize;
} shaderxc_Options;

/* One uniform: a member of CloveBuiltins or of the user block. A struct is
 * not one: each of its members is, under the name GL's reflection gives it
 * ("light.c", "lights[1].k", "a[0].b[2].c"; an array member keeps its name
 * without "[0]"), at its offset in the block. */
typedef struct {
    char name[SHADERXC_NAME_LEN];
    bool builtin; /* in CloveBuiltins (its offset is into that block) */
    int offset;   /* bytes into its block */
    int size;     /* bytes, a whole array */
    shaderxc_BaseType baseType;
    int components;   /* rows of a vector or a matrix column: 1..4 */
    int columns;      /* 1 unless a matrix */
    int arraySize;    /* 0 when not an array */
    int arrayStride;  /* bytes between elements */
    int matrixStride; /* bytes between matrix columns */
} shaderxc_Uniform;

/* A sampler's dimension (SPIR-V's Dim, reduced to what GLSL 3.30 declares). */
typedef enum {
    SHADERXC_DIM_1D,
    SHADERXC_DIM_2D,
    SHADERXC_DIM_3D,
    SHADERXC_DIM_CUBE,
    SHADERXC_DIM_RECT,   /* sampler2DRect */
    SHADERXC_DIM_BUFFER, /* samplerBuffer */
    SHADERXC_DIMS
} shaderxc_Dimension;

/* A sampler. Only a plain sampler2D (2D, float, not arrayed, not a shadow
 * sampler) has a slot, as only those get a texture unit on CLove's GL path:
 * the main sampler is 0, the others follow by name. Every other kind
 * (samplerCube, sampler3D, sampler2DArray, sampler2DShadow, isampler2D, ...)
 * has slot -1 and the MSL indices after the slotted ones, by name: a backend
 * binds something of its type there itself (GL reflects them as OTHER).
 * Multisampled and 1D shadow samplers are refused (SHADERXC_UNSUPPORTED):
 * Metal has no 1D depth texture, and no CLove texture is multisampled. */
typedef struct {
    char name[SHADERXC_NAME_LEN];
    int slot;       /* -1 unless a plain sampler2D */
    int mslTexture; /* [[texture(n)]] */
    int mslSampler; /* [[sampler(n)]] */
    uint32_t set;   /* SPIR-V decorations, for a SPIR-V consumer */
    uint32_t binding;
    shaderxc_Dimension dimension;
    shaderxc_BaseType sampledType; /* FLOAT; INT for isampler*, UINT for usampler* */
    bool arrayed;                  /* sampler2DArray, sampler1DArray */
    bool depth;                    /* a shadow sampler: it compares */
} shaderxc_Texture;

typedef struct {
    char *msl[SHADERXC_STAGES];                      /* malloc'd */
    char entry[SHADERXC_STAGES][SHADERXC_ENTRY_LEN]; /* "main0" */
    uint32_t *spirv[SHADERXC_STAGES];                /* malloc'd */
    size_t spirvWords[SHADERXC_STAGES];
    int builtinBlockSize; /* SHADERXC_BUILTIN_BLOCK_SIZE, or 0 without built-ins */
    int userBlockSize;    /* bytes of the user block, 0 when there is none */
    int uniformCount;
    shaderxc_Uniform uniforms[SHADERXC_MAX_UNIFORMS]; /* sorted by name */
    int textureCount;
    shaderxc_Texture textures[SHADERXC_MAX_TEXTURES]; /* by MSL index: slotted ones first */
    /* The fragment stage reads gl_FragCoord. Its y counts from the bottom of
     * the target on OpenGL and from the top on Metal; MSL has no switch for
     * that, so a backend that must match GL flips it itself. */
    bool usesFragCoord;
    /* Each stage's glslang log of a successful compile, malloc'd, or NULL
     * when it said nothing. */
    char *warnings[SHADERXC_STAGES];
} shaderxc_Result;

/* Why a translation failed. */
typedef enum {
    SHADERXC_OK,
    SHADERXC_VERTEX_ERROR,
    SHADERXC_FRAGMENT_ERROR,
    SHADERXC_LINK_ERROR, /* linking, or SPIRV-Cross */
    SHADERXC_UNSUPPORTED /* a dialect gap shaderxc refuses, named in the message */
} shaderxc_Status;

bool shaderxc_init(void);
void shaderxc_shutdown(void);

/* LOVE-style bodies, as newShader takes them: vertexBody defines position()
 * or is NULL, fragmentBody defines effect() or is NULL (the defaults). On
 * failure, err holds a message for the game and the result is empty. */
shaderxc_Status shaderxc_translateLove(char const *vertexBody, char const *fragmentBody,
                                       shaderxc_Options const *options, shaderxc_Result *out,
                                       char *err, size_t errlen);

/* Complete GLSL 3.30 sources of both stages, used as they are. */
shaderxc_Status shaderxc_translate(char const *vertex, char const *fragment,
                                   shaderxc_Options const *options, shaderxc_Result *out, char *err,
                                   size_t errlen);

/* The full GLSL shaderxc_translateLove compiles, malloc'd: for logs and tests. */
char *shaderxc_wrapLove(shaderxc_Stage stage, char const *body);

void shaderxc_free(shaderxc_Result *result);

shaderxc_Uniform const *shaderxc_findUniform(shaderxc_Result const *result, char const *name);
shaderxc_Texture const *shaderxc_findTexture(shaderxc_Result const *result, char const *name);

/* Writes count values into the uniform's place in a CPU copy of its block,
 * element by element along the reflected strides; values are floats, int and
 * bool members get them converted. Extra values are ignored. */
void shaderxc_pack(shaderxc_Uniform const *uniform, uint8_t *block, float const *values, int count);
