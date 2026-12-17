/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

/* TEMPORARY, iOS only: force-included (-include) into the vendored FH's
 * c_funcs.c by CMakeLists.txt, so that the vendored FH stays an unpatched
 * copy of upstream.
 *
 * FH's os_command() calls system(), which the iOS SDK declares unavailable
 * (__IOS_PROHIBITED: an app cannot spawn processes), so c_funcs.c does not
 * compile for iOS at all. stdlib.h is included first, then system() is
 * redirected to a stub that fails the way system() does when no shell is
 * available; c_funcs.c's own #include <stdlib.h> is then a no-op.
 *
 * Delete this file, and the -include in CMakeLists.txt, once FH upstream
 * guards os_command() for iOS itself and CLove has re-synced FH. */
#include <stdlib.h>

static inline int clove_ios_system_unavailable(const char *command) {
    (void) command;
    return -1;
}

#define system(command) clove_ios_system_unavailable(command)
