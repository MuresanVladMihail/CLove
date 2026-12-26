/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stdbool.h>

typedef struct {
 	const char* state;
    int seconds;
    int percent;
} system_PowerState;

const char* system_getClipboardText();
void system_setClipboardText(const char* text);
int system_getProcessorCount();
const char* system_getOS();
system_PowerState system_getPowerInfo();

/* Whether system_openURL() takes this address: "https://" and a host, with no
 * space or control character in it. */
bool system_isWebURL(const char *url);

/* Hands a web page to the system's browser, or a page of the App Store to the
 * App Store. True when the system took it. A hidden run (CLOVE_HIDDEN) opens
 * nothing: it prints the address and answers true. */
bool system_openURL(const char *url);
