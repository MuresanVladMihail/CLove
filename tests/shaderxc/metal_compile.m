/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#import <Metal/Metal.h>

#include <stdio.h>

#include "metal_compile.h"

bool metal_compile(char const *msl, bool *skipped, char *err, size_t errlen) {
    @autoreleasepool {
        static id<MTLDevice> device;
        if (!device) {
            device = MTLCreateSystemDefaultDevice();
        }
        *skipped = device == nil;
        if (!device) {
            return true;
        }
        NSError *error = nil;
        id<MTLLibrary> library = [device newLibraryWithSource:@(msl) options:nil error:&error];
        if (!library) {
            snprintf(err, errlen, "%s", error.localizedDescription.UTF8String);
        }
        return library != nil;
    }
}
