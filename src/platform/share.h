/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stdbool.h>

/* love.system.share(): hands a file to the system's share sheet, from which
 * the player sends it to someone or saves it (docs/IOS_PORT.md, 2.14).
 * iOS only; elsewhere it does nothing and answers false. */

/* What the sheet belongs to, in window pixels: on an iPad it is a popover
 * whose arrow points there. */
typedef struct {
    double x, y, w, h;
} share_Anchor;

/* path is looked for the way a game names its files: an absolute path; else
 * in the save directory and the game; else in Documents, where
 * love.graphics.captureScreenshot() writes on iOS. anchor may be NULL: the sheet
 * then stands in the middle of an iPad's screen.
 *
 * True when the sheet is coming up. False when there is no such file, when a
 * sheet is up already, and on every other platform. What the player did with
 * it is not reported. Main thread only. */
bool share_file(const char *path, const share_Anchor *anchor);

/* iOS only (share_ios.m): the sheet for a file that exists. */
bool share_iosPresent(const char *file, const share_Anchor *anchor);
