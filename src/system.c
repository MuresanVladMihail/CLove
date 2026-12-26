/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* This was wrapped in #ifdef USE_LUA, which is why love.system existed on the
 * Lua side and not on the FH one -- the module was simply not compiled. There
 * is nothing Lua-specific in it. */

#include "include/system.h"

#include "3rdparty/SDL3/include/SDL3/SDL.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct
{
  char* clipboardText;
} moduleData;

const char* system_getOS() {
    return SDL_GetPlatform();
}

int system_getProcessorCount()
{
  return SDL_GetNumLogicalCPUCores();
}

const char* system_getClipboardText()
{
  char* text = SDL_GetClipboardText(); //it's not null terminated

  if (text)
    {
      free(moduleData.clipboardText);
      moduleData.clipboardText = malloc(strlen(text) + 1);
      strcpy(moduleData.clipboardText, text);
      SDL_free(text);

      return moduleData.clipboardText;
    }

  return "";
}

void system_setClipboardText(const char* text)
{
  free(moduleData.clipboardText);
  moduleData.clipboardText = text ? strdup(text) : NULL;
  SDL_SetClipboardText(text);
}

system_PowerState system_getPowerInfo() {
  int seconds, percent;
  SDL_PowerState power = SDL_GetPowerInfo(&seconds, &percent);

  const char* state;
  if (power == SDL_POWERSTATE_UNKNOWN)
    state = "power_state_unknown";
  else if (power == SDL_POWERSTATE_CHARGED)
    state = "battery_charged";
  else if (power == SDL_POWERSTATE_CHARGING)
    state = "battery_charging";
  else if (power == SDL_POWERSTATE_ON_BATTERY)
    state = "not_plugged_running_on_battery";
  else if (power == SDL_POWERSTATE_NO_BATTERY)
    state = "plugged_in_no_battery";
  else
    state = "unknown";

  system_PowerState powerState = {
    state,
    seconds,
    percent
  };
  return powerState;
}

bool system_isWebURL(const char *url) {
    static const char scheme[] = "https://";
    const size_t schemeLength = sizeof(scheme) - 1;
    if (!url || strncmp(url, scheme, schemeLength) != 0) {
        return false;
    }
    const char *host = url + schemeLength;
    if (*host == '\0' || *host == '/') {
        return false;
    }
    for (const unsigned char *c = (const unsigned char *)host; *c; c++) {
        if (*c <= ' ' || *c == '"' || *c == '\\' || *c == '\x7f') {
            return false;
        }
    }
    return true;
}

/* CLOVE_HIDDEN set to anything but "" and "0", as src/main.c reads it. */
static bool runIsHidden(void) {
    const char *value = SDL_getenv("CLOVE_HIDDEN");
    return value && *value && strcmp(value, "0") != 0;
}

bool system_openURL(const char *url) {
    if (!system_isWebURL(url)) {
        return false;
    }
    if (runIsHidden()) {
        printf("Hidden run (CLOVE_HIDDEN): not opened: %s\n", url);
        return true;
    }
    return SDL_OpenURL(url);
}
