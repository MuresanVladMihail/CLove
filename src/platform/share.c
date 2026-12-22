/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "share.h"

#include "../include/utils.h"

#ifdef CLOVE_IOS

#include <stdio.h>

#include "../3rdparty/SDL3/include/SDL3/SDL.h"
#include "../include/filesystem.h"
#include "../include/imagedata.h"

enum { SHARE_PATH_SIZE = 1024 };

static bool is_file(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

/* The file on disk that path means, in buffer or path itself; NULL: none. */
static const char *find_file(const char *path, char *buffer, size_t size) {
    if (path[0] == '/') {
        return is_file(path) ? path : NULL;
    }
    if (filesystem_getRealPath(path, buffer, size) && is_file(buffer)) {
        return buffer;
    }
    const char *documents = image_writePath(path, buffer, size);
    return is_file(documents) ? documents : NULL;
}

bool share_file(const char *path, const share_Anchor *anchor) {
    char buffer[SHARE_PATH_SIZE];
    const char *file = find_file(path, buffer, sizeof(buffer));
    if (!file) {
        printf("CLove share: no file '%s'\n", path);
        return false;
    }
    return share_iosPresent(file, anchor);
}

#else

bool share_file(const char *path, const share_Anchor *anchor) {
    (void)path;
    (void)anchor;
    return false;
}

#endif
