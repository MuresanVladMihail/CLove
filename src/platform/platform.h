/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

/* What differs between the platforms CLove runs on and is not graphics:
 * where the game's files are, where it may write, what the OS wants set up
 * before SDL starts. Desktop builds compile all of this to nothing, so the
 * desktop behaviour is exactly what it was before this file existed.
 *
 * See docs/IOS_PORT.md. */

/* First thing a main activity does, before SDL_Init and before main.fh is
 * looked for. On iOS: SDL hints that must precede the window (landscape,
 * home indicator) and a chdir() into the game bundled in the app, so that
 * "main.fh", "config.fh" and every relative path a script uses resolve the
 * way they do when clove is started from a game's directory on desktop. */
void platform_init(int argc, char **argv);
