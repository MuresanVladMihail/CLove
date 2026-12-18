/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include "../3rdparty/SDL3/include/SDL3/SDL.h"

/* mojoAL mixes in the format the device had when the context was made, and
 * keeps it when the device changes: when the player unplugs a monitor or
 * headphones and the system moves CLove to another output, SDL converts.
 *
 * mojoAL itself follows the device, and that overflows its mix buffer when the
 * new device has more channels. CMakeLists.txt compiles mojoal.c, which stays
 * as upstream ships it, with these two in place of the SDL functions of the
 * same name: the first remembers the context's device and format, the second
 * gives that format back when mojoAL asks after a change. */
SDL_AudioDeviceID SDLCALL audio_getStreamDevice(SDL_AudioStream *stream);
bool SDLCALL audio_getDeviceFormat(SDL_AudioDeviceID devid, SDL_AudioSpec *spec,
                                   int *sample_frames);
