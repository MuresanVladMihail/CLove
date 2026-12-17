/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#ifndef UTILS_H_
#define UTILS_H_

#include <stdbool.h>

#define CLOVE_SAFE_FREE(o) {  if (o) { free(o); o = NULL; } }

#define CLOVE_DEBUG(x) { printf("CLove Debug: %s %s %s %s %s \n", x , " at line " __LINE__, " in file  ", __FILE__ ); }

int clove_error(const char *format, ...);

/* Used in the main loop in FH and Lua(to be done) activities.
 * Declared extern here and defined once in src/tools/utils.c: a plain
 * definition in this header gave every translation unit including it its own
 * tentative definition, which fails to link under -fno-common (the default
 * since GCC 10). */
extern bool clove_running;
extern bool clove_reload;

#ifndef USE_NATIVE
#define USE_NATIVE 100
#endif

#if defined(linux) || defined(__linux) || defined(__linux__)
#	define CLOVE_LINUX 1
#endif

/* __APPLE__ alone is every Apple OS. TargetConditionals.h tells an iPhone or
 * iPad (device or Simulator) apart from a Mac: CLOVE_IOS is a phone/tablet
 * build -- OpenGL ES 3.0, UIKit, a read-only app bundle -- and must not pick
 * up CLOVE_MACOSX, which (through CLOVE_DESKTOP) means GLEW and desktop GL. */
#if defined(__APPLE__)
#	include <TargetConditionals.h>
#	if TARGET_OS_IPHONE
#		define CLOVE_IOS 6
#		define CLOVE_ES 10
#	else
#		define CLOVE_MACOSX 2
#	endif
#endif

#if defined(WIN32) || defined(_WIN32)
#	define CLOVE_WINDOWS 3
#endif

#if defined(EMSCRIPTEN) || defined(__EMSCRIPTEN__)
#  define CLOVE_WEB 4
#  define CLOVE_ES 10
#endif

#if defined(__ANDROID__) || defined(ANDROID)
# 	define CLOVE_ANDROID 5
#   define CLOVE_ES 10
#endif

#if defined(CLOVE_MACOSX) || defined(CLOVE_LINUX) || defined(CLOVE_IOS)
#   define CLOVE_UNIX 20
#endif

/* A touch screen and an OS that owns the app's lifetime: no window to size,
 * no quit button, saves outside the (read-only) game directory. */
#if defined(CLOVE_IOS) || defined(CLOVE_ANDROID)
#   define CLOVE_MOBILE 30
#endif

#if defined(CLOVE_MACOSX) || defined(CLOVE_LINUX) || defined(CLOVE_WINDOWS)
#   define CLOVE_DESKTOP 20
#endif

#endif
