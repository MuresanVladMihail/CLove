/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include "../3rdparty/FH/src/fh.h"

#include "../include/imagedata.h"
#include "../include/image.h"

#define FH_IMAGE_TYPE 9
#define FH_IMAGE_DATA_TYPE 11

typedef struct {
    image_ImageData *data;
    graphics_Image *img;
    /* False when `data` is the pixels of the ImageData handle the image was
     * made from (love.graphics.newImage(imageData)): that handle frees them,
     * and the image's c_obj retains the handle, so they outlive the image. */
    bool ownsData;
} fh_image_t;

void fh_image_freeCallback(void *ptr);

void fh_image_register(struct fh_program *prog);
