/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* love.haptics where there is no motor to drive: every platform but iOS, whose
 * half is haptics_ios.m. */
#include "haptics.h"

#include "../include/utils.h"

#ifndef CLOVE_IOS

bool haptics_isSupported(void) { return false; }

bool haptics_impact(haptics_Style style, float intensity) {
    (void)style;
    (void)intensity;
    return false;
}

bool haptics_selection(void) { return false; }

bool haptics_notify(haptics_Notice notice) {
    (void)notice;
    return false;
}

bool haptics_startTexture(float intensity, float sharpness) {
    (void)intensity;
    (void)sharpness;
    return false;
}

bool haptics_updateTexture(float intensity, float sharpness) {
    (void)intensity;
    (void)sharpness;
    return false;
}

void haptics_stopTexture(void) {}

void haptics_prepare(void) {}

void haptics_suspend(void) {}

#endif
