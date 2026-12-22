/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* iOS: SDL's view controller, and which ways the picture may turn
 * (platform/ios/ios.cmake adds this file, with ARC). */
#import "ios_window.h"

#include "../3rdparty/SDL3/include/SDL3/SDL.h"
#include "../include/graphics.h"
#include "platform.h"

UIViewController *ios_gameController(void) {
    SDL_PropertiesID properties = SDL_GetWindowProperties(graphics_getWindow());
    UIWindow *window = (__bridge UIWindow *)SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);
    return window.rootViewController;
}

/* objectForInfoDictionaryKey: picks an iPad's own list (~ipad) by itself. */
void platform_iosPlistOrientations(char *out, size_t size) {
    @autoreleasepool {
        id list =
            [NSBundle.mainBundle objectForInfoDictionaryKey:@"UISupportedInterfaceOrientations"];
        NSString *names = [list isKindOfClass:[NSArray class]]
                              ? [(NSArray *)list componentsJoinedByString:@" "]
                              : @"";
        names = [names stringByReplacingOccurrencesOfString:@"UIInterfaceOrientation"
                                                 withString:@""];
        SDL_strlcpy(out, names.UTF8String, size);
    }
}

/* UIKit asks SDL's view controller again, and turns the picture if it stands
 * in a way that is no longer allowed. */
void platform_iosOrientationsChanged(void) {
    @autoreleasepool {
        [ios_gameController() setNeedsUpdateOfSupportedInterfaceOrientations];
    }
}
