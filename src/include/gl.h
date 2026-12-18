/*
#   clove
#
#   Copyright (C) 2017-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include "utils.h"

#ifdef CLOVE_DESKTOP
#include "../3rdparty/glew/include/GL/glew.h"
#endif

#ifdef CLOVE_WEB
#include <GL/glew.h>
#endif

#ifdef CLOVE_ANDROID
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#endif

/* iOS: OpenGL ES 3.0 through EAGL, which SDL3's UIKit backend drives. ES 3.0
 * has everything the desktop 3.3 core path uses (VAOs, R8/RG8 textures,
 * swizzles, 32-bit indices); the GLSL header in list_shaders.h switches to
 * "#version 300 es" for it. GLES_SILENCE_DEPRECATION: Apple marks OpenGL ES
 * deprecated (not removed) since iOS 12. */
#ifdef CLOVE_IOS
#ifndef GLES_SILENCE_DEPRECATION
#define GLES_SILENCE_DEPRECATION 1
#endif
#include <OpenGLES/ES3/gl.h>
#include <OpenGLES/ES3/glext.h>
#endif
