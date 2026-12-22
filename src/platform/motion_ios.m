/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* love.motion's sensor on iOS (platform/ios/ios.cmake adds this file, with
 * ARC). Device motion's gravity is the accelerometer and the gyroscope
 * together, so a hand's shake is already mostly out of it. No permission: only
 * CMMotionActivityManager, CMPedometer and their like ask for one. */
#import <CoreMotion/CoreMotion.h>
#import <UIKit/UIKit.h>

#include "motion.h"

static const NSTimeInterval UPDATE_SECONDS = 1.0 / 60.0;

/* When the sensor was last started, in the clock of its readings. */
static NSTimeInterval started_at;

static CMMotionManager *shared_manager(void) {
    static CMMotionManager *manager;
    if (!manager) {
        manager = [[CMMotionManager alloc] init];
        manager.deviceMotionUpdateInterval = UPDATE_SECONDS;
    }
    return manager;
}

bool motion_iosAvailable(void) { return shared_manager().deviceMotionAvailable; }

void motion_iosStart(void) {
    @autoreleasepool {
        started_at = NSProcessInfo.processInfo.systemUptime;
        [shared_manager() startDeviceMotionUpdates];
    }
}

void motion_iosStop(void) {
    @autoreleasepool {
        [shared_manager() stopDeviceMotionUpdates];
    }
}

static UIInterfaceOrientation interface_orientation(void) {
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if ([scene isKindOfClass:[UIWindowScene class]]) {
            return ((UIWindowScene *)scene).interfaceOrientation;
        }
    }
    return UIInterfaceOrientationPortrait;
}

/* Core Motion's axes belong to the phone held upright: x to its right side, y
 * to its top. The picture's follow the way it is turned. LandscapeRight has
 * the phone's bottom at the picture's right; LandscapeLeft its top. */
static tilt_Vec to_picture(CMAcceleration g, UIInterfaceOrientation orientation) {
    switch (orientation) {
    case UIInterfaceOrientationLandscapeRight:
        return (tilt_Vec){-g.y, g.x, g.z};
    case UIInterfaceOrientationLandscapeLeft:
        return (tilt_Vec){g.y, -g.x, g.z};
    case UIInterfaceOrientationPortraitUpsideDown:
        return (tilt_Vec){-g.x, -g.y, g.z};
    default:
        return (tilt_Vec){g.x, g.y, g.z};
    }
}

bool motion_iosGravity(tilt_Vec *gravity, int *orientation) {
    @autoreleasepool {
        CMDeviceMotion *motion = shared_manager().deviceMotion;
        /* Older: from before the sensor was stopped, another pose. */
        if (!motion || motion.timestamp < started_at) {
            return false;
        }
        UIInterfaceOrientation turned = interface_orientation();
        *gravity = to_picture(motion.gravity, turned);
        *orientation = (int)turned;
        return true;
    }
}
