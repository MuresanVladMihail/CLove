/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* iOS only (platform/ios/ios.cmake adds it): what CLove asks AVAudioSession
 * itself. SDL's CoreAudio backend sets the session up when the audio device
 * opens; platform_audioOpened() (platform.c) may then make it Playback, and
 * reads back what it is. */
#import <AVFoundation/AVFoundation.h>

#include <stdio.h>

#include "platform.h"

void platform_iosAudioSession(char *out, size_t size) {
    @autoreleasepool {
        AVAudioSession *session = [AVAudioSession sharedInstance];
        NSString *category = session.category;
        const char *name = category.UTF8String;
        if ([category isEqualToString:AVAudioSessionCategoryAmbient]) {
            name = "ambient";
        } else if ([category isEqualToString:AVAudioSessionCategorySoloAmbient]) {
            name = "soloambient";
        } else if ([category isEqualToString:AVAudioSessionCategoryPlayback]) {
            name = "playback";
        } else if ([category isEqualToString:AVAudioSessionCategoryRecord]) {
            name = "record";
        } else if ([category isEqualToString:AVAudioSessionCategoryPlayAndRecord]) {
            name = "playandrecord";
        } else if ([category isEqualToString:AVAudioSessionCategoryMultiRoute]) {
            name = "multiroute";
        }
        size_t used = (size_t)snprintf(out, size, "%s", name ? name : "unknown");

        /* AVAudioSessionCategoryOptions by value: some of the names are
         * deprecated in one SDK or missing from another. */
        static const struct {
            NSUInteger bit;
            const char *name;
        } options[] = {
            {0x1, "mix with others"},         {0x2, "duck others"},
            {0x4, "allow bluetooth"},         {0x8, "default to speaker"},
            {0x10, "interrupt spoken audio"}, {0x20, "allow bluetooth a2dp"},
            {0x40, "allow airplay"},          {0x80, "override muted microphone interruption"},
        };
        NSUInteger set = session.categoryOptions;
        for (size_t i = 0; i < sizeof(options) / sizeof(options[0]); i++) {
            if ((set & options[i].bit) && used < size) {
                used += (size_t)snprintf(out + used, size - used, ", %s", options[i].name);
                set &= ~options[i].bit;
            }
        }
        if (set && used < size) {
            snprintf(out + used, size - used, ", options 0x%lx", (unsigned long)set);
        }
    }
}

void platform_iosAudioSessionToPlayback(void) {
    @autoreleasepool {
        AVAudioSession *session = [AVAudioSession sharedInstance];
        /* The session is active: SDL activated it with the category whose
         * way with other audio the game chose (Ambient mixes, SoloAmbient
         * does not), and that much of it stays. No duck-others: iOS would
         * lower the player's music until the session is deactivated. */
        AVAudioSessionCategoryOptions options =
            session.categoryOptions & AVAudioSessionCategoryOptionMixWithOthers;
        NSError *err = nil;
        if (![session setCategory:AVAudioSessionCategoryPlayback
                             mode:AVAudioSessionModeDefault
                          options:options
                            error:&err]) {
            printf("CLove audio: could not make the iOS session Playback: %s\n",
                   err.localizedDescription.UTF8String);
        }
    }
}
