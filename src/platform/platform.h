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
#include <stddef.h>

/* What differs between the platforms CLove runs on and is not graphics:
 * where the game's files are, where it may write, what the OS wants set up
 * before SDL starts. Desktop builds compile all of this to nothing (only
 * platform_setAudioCategory's and platform_setOrientation's check of the name
 * is left), so the desktop
 * behaviour is exactly what it was before this file existed.
 *
 * See docs/IOS_PORT.md. */

/* First thing a main activity does, before SDL_Init and before main.fh is
 * looked for. On iOS: SDL hints that must precede the window (orientations,
 * audio session) and a chdir() into the game bundled in the app, so that
 * "main.fh", "config.fh" and every relative path a script uses resolve the
 * way they do when clove is started from a game's directory on desktop. */
void platform_init(int argc, char **argv);

/* config.fh's c.orientation: which ways the picture may stand on a phone.
 *   "landscape"  either way round (the default)
 *   "portrait"   upright; on an iPad upside down too
 *   "any"        turns with the phone
 * iOS only, and within what the app's Info.plist allows (build_ios.sh
 * --orientation, which reads the same key). The window exists already: when
 * this turns it, love_resize gets the new size. Elsewhere a valid name
 * changes nothing. Returns false for any other name. */
bool platform_setOrientation(const char *name);

/* config.fh's c.audio_category: how the game's sound gets along with the
 * phone's Silent mode and with music the player already has playing.
 *   "mix"          plays in Silent mode; other audio plays on (the default)
 *   "solo"         plays in Silent mode; other audio stops
 *   "ambient"      Silent mode mutes it; other audio plays on
 *   "soloambient"  Silent mode mutes it; other audio stops
 * iOS only: it picks the audio session the device opens with
 * (SDL_HINT_AUDIO_CATEGORY), so it is set before audio_init(), and
 * platform_audioOpened() finishes it. An SDL_AUDIO_CATEGORY environment
 * variable still wins. Elsewhere a valid name changes nothing. Returns false
 * for any other name. */
bool platform_setAudioCategory(const char *name);

/* Once, right after audio_init() (iOS), device_open saying whether it opened
 * a device: makes the session Playback for "mix" and "solo" (see
 * platform.c), then prints the session as AVAudioSession reports it, e.g.
 *   CLove audio: iOS session playback, mix with others
 * platform/ios/run_tests_sim.sh matches that line. Nothing elsewhere. */
void platform_audioOpened(bool device_open);

/* iOS only (src/platform/ios_window.m). The orientations the app's Info.plist
 * allows on this device, in SDL_HINT_ORIENTATIONS' words; and: the hint has
 * changed, look at it again. */
void platform_iosPlistOrientations(char *out, size_t size);
void platform_iosOrientationsChanged(void);

/* iOS only (src/platform/audio_session.m). platform_iosAudioSession: the
 * shared AVAudioSession's category and options in words, "playback, mix with
 * others". platform_iosAudioSessionToPlayback: the active session becomes
 * Playback, keeping its mix-with-others option, so Silent mode no longer
 * mutes it; if iOS refuses, it prints why. */
void platform_iosAudioSession(char *out, size_t size);
void platform_iosAudioSessionToPlayback(void);
