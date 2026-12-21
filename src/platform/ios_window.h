/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

/* The game's window as UIKit sees it (iOS, Objective-C files only: nothing in it for
 * C, so that a check of every header on Linux can read it). */
#ifdef __OBJC__

#import <UIKit/UIKit.h>

/* SDL's view controller, the one that shows the game; nil before the window. */
UIViewController *ios_gameController(void);

#endif
