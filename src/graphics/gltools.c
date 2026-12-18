/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "../include/gltools.h"

#include <stdio.h>

#include "../include/gl.h"
#include "../include/minmax.h"

#include <string.h>

/* Anisotropic filtering is an extension on both GL and GLES. GLEW answers
 * for desktop; OpenGL ES has no GLEW, so ask the context (ES 3.0 lists its
 * extensions with glGetStringi). The answer cannot change, so it is cached. */
#ifdef CLOVE_ES
#ifndef GL_TEXTURE_MAX_ANISOTROPY
#define GL_TEXTURE_MAX_ANISOTROPY GL_TEXTURE_MAX_ANISOTROPY_EXT
#endif
static bool hasAnisotropy(void) {
    static int cached = -1;
    if (cached < 0) {
        GLint n = 0;
        cached = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &n);
        for (GLint i = 0; i < n; i++) {
            const char *ext = (const char *)glGetStringi(GL_EXTENSIONS, (GLuint)i);
            if (ext && strcmp(ext, "GL_EXT_texture_filter_anisotropic") == 0) {
                cached = 1;
                break;
            }
        }
    }
    return cached == 1;
}
#else
static bool hasAnisotropy(void) {
    return glewIsExtensionSupported("GL_EXT_texture_filter_anisotropic") ||
           GLEW_EXT_texture_filter_anisotropic;
}
#endif

/* The size of the bound texture's level 0; 0 x 0 if nothing is uploaded. */
static void level0Size(int width, int height, GLint *level0w, GLint *level0h) {
#ifdef CLOVE_ES
    /* glGetTexLevelParameteriv is OpenGL ES 3.1; ES 3.0 cannot ask, so the
     * caller says what it uploaded (0 x 0: nothing yet). */
    *level0w = width;
    *level0h = height;
#else
    (void)width;
    (void)height;
    *level0w = 0;
    *level0h = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, level0w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, level0h);
#endif
}

/* GL's minification filter for a filter mode, with mipmaps or without. */
static GLint minFilterFor(const graphics_Filter *filter, bool mipmaps) {
    bool linear = filter->minMode == graphics_FilterMode_linear;
    if (!mipmaps) {
        return linear ? GL_LINEAR : GL_NEAREST;
    }
    if (filter->mipmapMode == graphics_FilterMode_nearest) {
        return linear ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST;
    }
    return linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR;
}

/* Set a sane max mip level based on the current size -- before the mipmaps
 * are built: glGenerateMipmap only fills the levels up to
 * GL_TEXTURE_MAX_LEVEL, and an image arrives here with 0 there (its first,
 * mipmap-less filter), so building them first left levels 1..n undefined and
 * the texture incomplete: it drew black. */
static void buildMipmaps(GLint level0w, GLint level0h) {
    GLint m = level0w > level0h ? level0w : level0h;
    GLint maxLevel = 0;
    while (m > 1) {
        m >>= 1;
        maxLevel++;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, maxLevel);
    glGenerateMipmap(GL_TEXTURE_2D);
}

/*
 * https://www.khronos.org/opengl/wiki/Sampler_Object
 * Note: Though this feature only became core in OpenGL 4.6, it is widely
 * available through the EXT_texture_filter_anisotropic extension.
 */
static void setAnisotropy(const graphics_Filter *filter) {
    if (hasAnisotropy()) {
        GLfloat fLargest;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &fLargest);
        // GL_TEXTURE_MAX_ANISOTROPY does not accept values less than 1.0f!
        GLfloat anisotropy = clampf(filter->maxAnisotropy, 1.0f, fLargest);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, anisotropy);
    }
}

void graphics_Texture_setFilter(const GLuint texID, const graphics_Filter *filter, int width,
                                int height) {
    glBindTexture(GL_TEXTURE_2D, texID);

    // Keep textures "complete" on strict drivers (macOS core profile).
    // These are safe defaults and can be overridden elsewhere if needed.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Always start from base level 0.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);

    // If mipmaps are requested but the texture has no level-0 storage yet,
    // fall back to non-mipmap filtering to avoid incomplete/unloadable textures.
    GLint level0w, level0h;
    level0Size(width, height, &level0w, &level0h);
    bool mipmaps = filter->mipmapMode != graphics_FilterMode_none && level0w > 0 && level0h > 0;
    if (mipmaps) {
        buildMipmaps(level0w, level0h);
    } else {
        // Force max level to 0 so the texture is complete.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    }

    int magFilter = (filter->magMode == graphics_FilterMode_linear) ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilterFor(filter, mipmaps));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magFilter);

    /*
     * Not supported by WebGL, still interesting for native builds.
     * Accept GL_INVALID_ENUM on WebGL
     */
#if !defined(EMSCRIPTEN) && !defined(CLOVE_ES)
    if (filter->mipmapMode != graphics_FilterMode_none) {
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, filter->mipmapLodBias);
    }
#endif

    setAnisotropy(filter);
}

float graphics_Texture_getMaxAnisotropy(void) {
    if (hasAnisotropy()) {
        GLfloat fLargest;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &fLargest);
        return fLargest;
    }
    return 1.0f;
}

void graphics_Texture_getFilter(GLuint texID, graphics_Filter *filter) {
    glBindTexture(GL_TEXTURE_2D, texID);
    // Ensure we query from base level 0.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    int fil;
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &fil);
    switch (fil) {
    case GL_NEAREST:
        filter->minMode = graphics_FilterMode_nearest;
        filter->mipmapMode = graphics_FilterMode_none;
        break;
    case GL_LINEAR:
        filter->minMode = graphics_FilterMode_linear;
        filter->mipmapMode = graphics_FilterMode_none;
        break;
    case GL_NEAREST_MIPMAP_NEAREST:
        filter->minMode = graphics_FilterMode_nearest;
        filter->mipmapMode = graphics_FilterMode_nearest;
        break;
    case GL_NEAREST_MIPMAP_LINEAR:
        filter->minMode = graphics_FilterMode_nearest;
        filter->mipmapMode = graphics_FilterMode_linear;
        break;
    case GL_LINEAR_MIPMAP_NEAREST:
        filter->minMode = graphics_FilterMode_linear;
        filter->mipmapMode = graphics_FilterMode_nearest;
        break;
    case GL_LINEAR_MIPMAP_LINEAR:
        filter->minMode = graphics_FilterMode_linear;
        filter->mipmapMode = graphics_FilterMode_linear;
        break;
    default:
        filter->minMode = graphics_FilterMode_linear;
        filter->mipmapMode = graphics_FilterMode_none;
        break;
    }

#if !defined(EMSCRIPTEN) && !defined(CLOVE_ES)
    if (filter->mipmapMode == graphics_FilterMode_none) {
#endif
        filter->mipmapLodBias = 0.0f;
#if !defined(EMSCRIPTEN) && !defined(CLOVE_ES)
    } else {
        glGetTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, &filter->mipmapLodBias);
    }
#endif

    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &fil);

    filter->magMode = (fil == GL_LINEAR) ? graphics_FilterMode_linear : graphics_FilterMode_nearest;

    if (hasAnisotropy()) {
        glGetTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, &filter->maxAnisotropy);
    } else {
        filter->maxAnisotropy = 1.0f;
    }
}
