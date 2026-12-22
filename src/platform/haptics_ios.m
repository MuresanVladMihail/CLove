/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* love.haptics on iOS (platform/ios/ios.cmake adds this file, with ARC).
 *
 * Single taps are UIKit's feedback generators. iOS silences those itself when
 * the player has turned System Haptics off, so there is nothing to ask.
 * UIKit has no continuous feedback, so the texture is Core Haptics. Apple does
 * not document whether that switch silences Core Haptics too; a game that uses
 * a texture should offer its own vibration option. */
#import <CoreHaptics/CoreHaptics.h>
#import <UIKit/UIKit.h>

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

#include "haptics.h"

/* Core Haptics' longest continuous event, in seconds; the player loops it. */
static const NSTimeInterval TEXTURE_LOOP_SECONDS = 30.0;

/* Each made at its first use and kept: a generator nobody asked for would only
 * hold the motor awake. */
static UIImpactFeedbackGenerator *impacts[HAPTICS_STYLE_COUNT];
static UISelectionFeedbackGenerator *selection;
static UINotificationFeedbackGenerator *notification;

static CHHapticEngine *engine;
static id<CHHapticAdvancedPatternPlayer> texture; /* nil: none playing */
/* Core Haptics stopped the engine or its server restarted. Set on a thread of
 * its own; whatever player there was is dead. */
static atomic_bool engine_lost;

bool haptics_isSupported(void) {
    static int cached = -1;
    if (cached < 0) {
        /* CLOVE_IOS_HAPTICS=1 says yes on a device without a motor, the
         * Simulator above all, to run this code there; nothing is felt. */
        const char *forced = getenv("CLOVE_IOS_HAPTICS");
        cached =
            CHHapticEngine.capabilitiesForHardware.supportsHaptics || (forced && forced[0] == '1');
    }
    return cached == 1;
}

static UIImpactFeedbackGenerator *impact_generator(haptics_Style style) {
    static const UIImpactFeedbackStyle styles[HAPTICS_STYLE_COUNT] = {
        [HAPTICS_LIGHT] = UIImpactFeedbackStyleLight,
        [HAPTICS_MEDIUM] = UIImpactFeedbackStyleMedium,
        [HAPTICS_HEAVY] = UIImpactFeedbackStyleHeavy,
        [HAPTICS_SOFT] = UIImpactFeedbackStyleSoft,
        [HAPTICS_RIGID] = UIImpactFeedbackStyleRigid,
    };
    if (!impacts[style]) {
        impacts[style] = [[UIImpactFeedbackGenerator alloc] initWithStyle:styles[style]];
    }
    return impacts[style];
}

/* Each one prepares again right after it played: the next of a row of taps
 * then comes at once. The system lets the motor sleep after a second or two. */
bool haptics_impact(haptics_Style style, float intensity) {
    if (!haptics_isSupported()) {
        return false;
    }
    @autoreleasepool {
        UIImpactFeedbackGenerator *generator = impact_generator(style);
        [generator impactOccurredWithIntensity:intensity];
        [generator prepare];
    }
    return true;
}

bool haptics_selection(void) {
    if (!haptics_isSupported()) {
        return false;
    }
    @autoreleasepool {
        if (!selection) {
            selection = [[UISelectionFeedbackGenerator alloc] init];
        }
        [selection selectionChanged];
        [selection prepare];
    }
    return true;
}

bool haptics_notify(haptics_Notice notice) {
    static const UINotificationFeedbackType types[HAPTICS_NOTICE_COUNT] = {
        [HAPTICS_SUCCESS] = UINotificationFeedbackTypeSuccess,
        [HAPTICS_WARNING] = UINotificationFeedbackTypeWarning,
        [HAPTICS_ERROR] = UINotificationFeedbackTypeError,
    };
    if (!haptics_isSupported()) {
        return false;
    }
    @autoreleasepool {
        if (!notification) {
            notification = [[UINotificationFeedbackGenerator alloc] init];
        }
        [notification notificationOccurred:types[notice]];
        [notification prepare];
    }
    return true;
}

void haptics_prepare(void) {
    @autoreleasepool {
        for (int i = 0; i < HAPTICS_STYLE_COUNT; i++) {
            [impacts[i] prepare]; /* nil, never used: nothing */
        }
        [selection prepare];
        [notification prepare];
    }
}

static bool texture_failed(const char *what, NSError *err) {
    printf("CLove haptics: %s: %s\n", what, err.localizedDescription.UTF8String);
    texture = nil;
    return false;
}

/* The engine, made once and running. It plays no sound, so it leaves the
 * game's audio session alone, and it stops by itself when idle. */
static bool start_engine(void) {
    NSError *err = nil;
    if (!engine) {
        engine = [[CHHapticEngine alloc] initAndReturnError:&err];
        if (!engine) {
            return texture_failed("no Core Haptics engine", err);
        }
        engine.playsHapticsOnly = YES;
        engine.autoShutdownEnabled = YES;
        engine.stoppedHandler = ^(CHHapticEngineStoppedReason reason) {
          (void)reason;
          atomic_store(&engine_lost, true);
        };
        engine.resetHandler = ^{
          atomic_store(&engine_lost, true);
        };
    }
    atomic_store(&engine_lost, false);
    if (![engine startAndReturnError:&err]) {
        return texture_failed("the Core Haptics engine did not start", err);
    }
    return true;
}

/* Full strength and no sharpness; send_texture() turns it down (the
 * intensity control multiplies) and up (the sharpness control adds). */
static CHHapticPattern *texture_pattern(NSError **err) {
    CHHapticEventParameter *strength =
        [[CHHapticEventParameter alloc] initWithParameterID:CHHapticEventParameterIDHapticIntensity
                                                      value:1.0f];
    CHHapticEventParameter *sharpness =
        [[CHHapticEventParameter alloc] initWithParameterID:CHHapticEventParameterIDHapticSharpness
                                                      value:0.0f];
    CHHapticEvent *event =
        [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticContinuous
                                      parameters:@[ strength, sharpness ]
                                    relativeTime:0
                                        duration:TEXTURE_LOOP_SECONDS];
    return [[CHHapticPattern alloc] initWithEvents:@[ event ] parameters:@[] error:err];
}

static bool send_texture(float intensity, float sharpness, NSError **err) {
    CHHapticDynamicParameter *strength = [[CHHapticDynamicParameter alloc]
        initWithParameterID:CHHapticDynamicParameterIDHapticIntensityControl
                      value:intensity
               relativeTime:0];
    CHHapticDynamicParameter *sharp = [[CHHapticDynamicParameter alloc]
        initWithParameterID:CHHapticDynamicParameterIDHapticSharpnessControl
                      value:sharpness
               relativeTime:0];
    return [texture sendParameters:@[ strength, sharp ] atTime:CHHapticTimeImmediate error:err];
}

static bool play_texture(float intensity, float sharpness) {
    NSError *err = nil;
    CHHapticPattern *pattern = texture_pattern(&err);
    texture = pattern ? [engine createAdvancedPlayerWithPattern:pattern error:&err] : nil;
    if (!texture) {
        return texture_failed("no texture player", err);
    }
    texture.loopEnabled = YES;
    /* Sent before the start too, so it does not begin at full strength. */
    (void)send_texture(intensity, sharpness, NULL);
    if (![texture startAtTime:CHHapticTimeImmediate error:&err] ||
        !send_texture(intensity, sharpness, &err)) {
        return texture_failed("the texture did not start", err);
    }
    return true;
}

bool haptics_startTexture(float intensity, float sharpness) {
    if (haptics_updateTexture(intensity, sharpness)) {
        return true;
    }
    if (!haptics_isSupported()) {
        return false;
    }
    @autoreleasepool {
        return start_engine() && play_texture(intensity, sharpness);
    }
}

bool haptics_updateTexture(float intensity, float sharpness) {
    if (texture && atomic_load(&engine_lost)) {
        texture = nil;
    }
    if (!texture) {
        return false;
    }
    @autoreleasepool {
        NSError *err = nil;
        return send_texture(intensity, sharpness, &err) || texture_failed("the texture ended", err);
    }
}

void haptics_stopTexture(void) {
    if (!texture) {
        return;
    }
    @autoreleasepool {
        [texture stopAtTime:CHHapticTimeImmediate error:nil];
        texture = nil;
    }
}

void haptics_suspend(void) {
    haptics_stopTexture();
    @autoreleasepool {
        [engine stopWithCompletionHandler:nil];
    }
}
