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

/* love.haptics: what the player's hand feels (docs/IOS_PORT.md, 2.12).
 *
 * An iPhone plays them (haptics_ios.m: UIKit's feedback generators for single
 * taps, Core Haptics for a texture that lasts as long as a gesture).
 * Everywhere else -- desktop, an iPad, the Simulator -- every function here
 * does nothing and answers false (haptics.c), so a game calls them without
 * asking first. Main thread only. */

typedef enum {
    HAPTICS_LIGHT,
    HAPTICS_MEDIUM,
    HAPTICS_HEAVY,
    HAPTICS_SOFT,
    HAPTICS_RIGID,
    HAPTICS_STYLE_COUNT
} haptics_Style;

typedef enum {
    HAPTICS_SUCCESS,
    HAPTICS_WARNING,
    HAPTICS_ERROR,
    HAPTICS_NOTICE_COUNT
} haptics_Notice;

/* Whether this device can play them. The player may still have turned them
 * off in the system's settings, which iOS does not tell an app. */
bool haptics_isSupported(void);

/* One tap, one step of a selection, one message. intensity is 0..1. True
 * when the tap was handed to the system. */
bool haptics_impact(haptics_Style style, float intensity);
bool haptics_selection(void);
bool haptics_notify(haptics_Notice notice);

/* One continuous vibration at a time, for rubbing and dragging: start it,
 * change it as the finger moves (cheap enough for every frame), stop it.
 * Both numbers are 0..1. haptics_updateTexture() is false when none is
 * playing -- never started, stopped, or ended by the system. */
bool haptics_startTexture(float intensity, float sharpness);
bool haptics_updateTexture(float intensity, float sharpness);
void haptics_stopTexture(void);

/* A finger came down: wakes the generators the game has used, so the tap that
 * may follow comes without the motor's start-up delay. */
void haptics_prepare(void);

/* The app is no longer in front: ends the texture and lets the motor go. The
 * next call starts it again. */
void haptics_suspend(void);
