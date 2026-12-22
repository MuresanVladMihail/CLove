/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* The share sheet on iOS (platform/ios/ios.cmake adds this file, with ARC). */
#import "ios_window.h"

#include <stdio.h>

#include "../3rdparty/SDL3/include/SDL3/SDL.h"
#include "../include/graphics.h"
#include "share.h"

/* On an iPad the sheet is a popover, which must know what it belongs to: iOS
 * ends the app otherwise. On an iPhone there is no popover to anchor (nil). */
static void anchor_popover(UIPopoverPresentationController *popover, UIView *view,
                           const share_Anchor *anchor) {
    popover.sourceView = view;
    if (!anchor) {
        popover.sourceRect =
            CGRectMake(CGRectGetMidX(view.bounds), CGRectGetMidY(view.bounds), 0, 0);
        popover.permittedArrowDirections = 0;
        return;
    }
    /* From the game's pixels to UIKit's points. */
    CGFloat density = SDL_GetWindowPixelDensity(graphics_getWindow());
    density = density > 0 ? density : 1;
    popover.sourceRect = CGRectMake(anchor->x / density, anchor->y / density, anchor->w / density,
                                    anchor->h / density);
}

/* "Save Image" writes to the player's photos, and iOS ends an app that does so
 * without a reason in its Info.plist. Without one the sheet leaves it out. */
static void leave_out_photos(UIActivityViewController *sheet) {
    if ([NSBundle.mainBundle objectForInfoDictionaryKey:@"NSPhotoLibraryAddUsageDescription"]) {
        return;
    }
    sheet.excludedActivityTypes = @[ UIActivityTypeSaveToCameraRoll ];
    puts("CLove share: no \"Save Image\" in the sheet, the app gives no reason for the photo "
         "library (build_ios.sh --photos-text)");
}

/* The sheet that is up or on its way: UIKit shows it a moment after it is
 * asked to, and says presentedViewController only then. Weak, so one that
 * never came does not block the next. */
static __weak UIActivityViewController *current;

bool share_iosPresent(const char *file, const share_Anchor *anchor) {
    @autoreleasepool {
        UIViewController *game = ios_gameController();
        if (!game || current || game.presentedViewController) {
            return false;
        }
        NSURL *url = [NSURL fileURLWithPath:@(file)];
        UIActivityViewController *sheet =
            [[UIActivityViewController alloc] initWithActivityItems:@[ url ]
                                              applicationActivities:nil];
        sheet.completionWithItemsHandler =
            ^(UIActivityType type, BOOL completed, NSArray *items, NSError *error) {
              (void)type;
              (void)completed;
              (void)items;
              (void)error;
              current = nil;
            };
        current = sheet;
        leave_out_photos(sheet);
        anchor_popover(sheet.popoverPresentationController, game.view, anchor);
        [game presentViewController:sheet animated:YES completion:nil];
        return true;
    }
}
