/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "image.h"

#include <stdlib.h>

#include "../include/svg.h"

#include "../3rdparty/FH/src/value.h"

/* Shared with src/fhapi/asset.c, which builds the same fh_image_t from an
 * ImageData a worker thread decoded. */
void fh_image_freeCallback(void *ptr) {
    fh_image_t *data = ptr;
    graphics_Image_free(data->img);
    // Borrowed pixels belong to the ImageData handle the image was made
    // from (see newImage() below), which frees them itself. Either may be
    // collected first, so this must not touch them.
    if (data->ownsData) {
        image_ImageData_free(data->data);
        free(data->data);
    }
    free(data->img);
    free(data);
}

static void imageDataFreeCallback(void *ptr) {
    image_ImageData *data = ptr;
    image_ImageData_free(data);
    free(data);
}

static int fn_love_graphics_newImageData(struct fh_program *prog,
                                         struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(
            prog, "love.graphics.newImageData(): expected 2 arguments (width, height), got %d",
            n_args);

    if (!fh_is_number(&args[0]) || !fh_is_number(&args[1]))
        return fh_set_error(prog, "Expected width & height");

    image_ImageData* data = malloc(sizeof(image_ImageData));

    image_ImageData_new_with_size(data, (int) fh_get_number(&args[0]),
            (int) fh_get_number(&args[1]), 4);
    *ret = fh_new_c_obj(prog, data, imageDataFreeCallback, FH_IMAGE_DATA_TYPE);
    return 0;
}

/* The c_obj of an image made from `data`. ownsData says whether the image
 * frees the pixels itself (see fh_image_t). */
static struct fh_value newImageObject(struct fh_program *prog, image_ImageData *data,
                                      bool ownsData) {
    fh_image_t *img = malloc(sizeof(fh_image_t));
    img->img = malloc(sizeof(graphics_Image));
    img->data = data;
    img->ownsData = ownsData;
    graphics_Image_new_with_ImageData(img->img, data);
    return fh_new_c_obj(prog, img, fh_image_freeCallback, FH_IMAGE_TYPE);
}

static int newImageFromPath(struct fh_program *prog, struct fh_value *ret, const char *path,
                            double scale) {
    image_ImageData *data = malloc(sizeof(image_ImageData));
    if (svg_isVectorPath(path) && scale > 0.0)
        image_ImageData_new_with_svg(data, path, (float)scale);
    else
        image_ImageData_new_with_filename(data, path);
    if (!data->surface) {
        // Load failed (missing/corrupt file) - data->pixels is NULL at this
        // point; proceeding into graphics_Image_new_with_ImageData() would
        // dereference it.
        free(data);
        return fh_set_error(prog, "Could not load image: %s", path);
    }
    *ret = newImageObject(prog, data, true);

    // Pins the scale so the image keeps the resolution that was asked for
    // instead of following what it is drawn at.
    fh_image_t *img = fh_get_c_obj_value(ret);
    if (scale > 0.0 && graphics_Image_isVector(img->img))
        graphics_Image_setVectorScale(img->img, (float)scale);
    return 0;
}

/* The image shares the ImageData's pixels instead of taking them over: the
 * handle stays usable, so a game edits it and hands it to
 * love.image.refresh() to update the texture (LÖVE's replacePixels). The
 * image's c_obj retains the handle, which frees the pixels once neither is
 * reachable. Taking them over used to empty the handle, and every binding
 * given it afterwards -- love.image.refresh() first -- dereferenced NULL. */
static int newImageFromData(struct fh_program *prog, struct fh_value *ret,
                            struct fh_value *handle) {
    *ret = newImageObject(prog, fh_get_c_obj_value(handle), false);
    fh_get_c_obj(ret)->retained = *handle;
    return 0;
}

static int fn_love_graphics_newImage(struct fh_program *prog,
                                     struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args == 0)
        return fh_set_error(prog, "Expected path");

    // Optional rasterization scale, only meaningful for vector art (.svg):
    // 1.0 is the size the drawing was authored at. Left out, vector art starts
    // at its authored size and is re-rasterized on its own as it is drawn
    // bigger; given here, it stays pinned at that scale.
    double scale = 0.0;
    if (n_args > 1) {
        if (!fh_is_number(&args[1]))
            return fh_set_error(
                prog,
                "love.graphics.newImage(): expected a number as second argument (vector scale)");
        scale = fh_get_number(&args[1]);
    }

    if (fh_is_string(&args[0]))
        return newImageFromPath(prog, ret, fh_get_string(&args[0]), scale);
    if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE))
        return newImageFromData(prog, ret, &args[0]);
    return fh_set_error(prog, "Expected image data or path to image");
}

static int fn_love_image_getWidth(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.image.getWidth(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE)) {
        // img->img->width, not img->data->w: for vector art the two differ,
        // the texture being whatever resolution it was last rasterized at.
        fh_image_t *img = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(img->img->width);
    } else if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE)) {
        image_ImageData *data = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(image_ImageData_getWidth(data));
    } else
        return fh_set_error(prog, "Expected image");

    return 0;
}

static int fn_love_image_getHeight(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.image.getHeight(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE)) {
        fh_image_t *img = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(img->img->height);
    } else if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE)) {
        image_ImageData *data = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(image_ImageData_getHeight(data));
    } else
        return fh_set_error(prog, "Expected image");
    return 0;
}

static int fn_love_image_getDimensions(struct fh_program *prog,
                                       struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.image.getDimensions(): expected 1 argument, got %d",
                            n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE))
        return fh_set_error(prog, "Expected image");

    fh_image_t *img = fh_get_c_obj_value(&args[0]);

    int pin_state = fh_get_pin_state(prog);
    struct fh_array *arr = fh_make_array(prog, true);
    if (!fh_grow_array_object(prog, arr, 2))
        return fh_set_error(prog, "out of memory");

    struct fh_value new_val = fh_new_array(prog);

    arr->items[0] = fh_new_number(img->img->width);
    arr->items[1] = fh_new_number(img->img->height);

    fh_restore_pin_state(prog, pin_state);
    new_val.data.obj = arr;;
    *ret = new_val;

    return 0;
}

static int fn_love_image_getPath(struct fh_program *prog,
                                 struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.image.getPath(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE)) {
        fh_image_t *img = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_string(prog, image_ImageData_getPath(img->data));
    } else if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE)) {
        image_ImageData *data = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_string(prog, image_ImageData_getPath(data));
    } else
        return fh_set_error(prog, "Expected image");

    return 0;
}

static int fn_love_image_getChannels(struct fh_program *prog,
                                     struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.image.getChannels(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE)) {
        fh_image_t *img = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(image_ImageData_getChannels(img->data));
    } else if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE)) {
        image_ImageData *data = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(image_ImageData_getChannels(data));
    } else
        return fh_set_error(prog, "Expected image");
    return 0;
}

static int fn_love_image_refresh(struct fh_program *prog,
                                 struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(prog, "love.image.refresh(): expected 2 arguments, got %d", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE))
        return fh_set_error(prog, "Expected image");
    if (!fh_is_c_obj_of_type(&args[1], FH_IMAGE_DATA_TYPE))
        return fh_set_error(prog, "Expected image data as second argument");

    // FH_IMAGE_DATA_TYPE c_objs wrap a raw image_ImageData* directly (see
    // newImageData() above), not an fh_image_t* - reading it as one (as
    // this used to) reinterprets unrelated struct bytes as a pointer.
    fh_image_t *img = fh_get_c_obj_value(&args[0]);
    image_ImageData *imgd = fh_get_c_obj_value(&args[1]);

    graphics_Image_refresh(img->img, imgd);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_image_setPixel(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 7)
        return fh_set_error(prog, "Expected 7 arguments (image, x, y, r, g, b, a)");

    if (!fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE) &&
        !fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE))
        return fh_set_error(prog, "Expected image");

    for (int i = 1; i <= 6; i++) {
        if (!fh_is_number(&args[i]))
            return fh_set_error(prog, "Expected number at index: %d", i);
    }

	int x = (int) fh_get_number(&args[1]);
	int y = (int) fh_get_number(&args[2]);

	pixel p;
	p.r = (unsigned char) fh_get_number(&args[3]);
	p.g = (unsigned char) fh_get_number(&args[4]);
	p.b = (unsigned char) fh_get_number(&args[5]);
	p.a = (unsigned char) fh_get_number(&args[6]);


	if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE)) {
		image_ImageData *data = fh_get_c_obj_value(&args[0]);

		if (x < 0 || x >= data->w || y < 0 || y >= data->h)
			return fh_set_error(prog, "Index out of bounds %d %d", x, y);

		image_ImageData_setPixel(data, x, y, p);
	} else if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE)) {
		fh_image_t *img = fh_get_c_obj_value(&args[0]);
		image_ImageData *data = img->data;
		if (!data->surface)
			return fh_set_error(prog, "This image has no pixels in memory (love.image.releasePixels())");

		if (x < 0 || x >= data->w || y < 0 || y >= data->h)
			return fh_set_error(prog, "Index out of bounds %d %d", x, y);

		image_ImageData_setPixel(data, x, y, p);
	}  else {
        return fh_set_error(prog, "Expected image");
	}

    *ret = fh_new_null();
    return 0;
}

static int fn_love_image_getPixel(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 3)
        return fh_set_error(prog, "Expected 3 arguments (image, x, y)");

    for (int i = 1; i <= 2; i++) {
        if (!fh_is_number(&args[i]))
            return fh_set_error(prog, "Expected number at index: %d", i);
    }

	int x = (int) fh_get_number(&args[1]);
	int y = (int) fh_get_number(&args[2]);

	if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE)) {
		image_ImageData *data = fh_get_c_obj_value(&args[0]);

		if (x < 0 || x >= data->w || y < 0 || y >= data->h)
			return fh_set_error(prog, "Index out of bounds %d %d", x, y);

		pixel p = image_ImageData_getPixel(data, x, y);

		int pin_state = fh_get_pin_state(prog);
		struct fh_array *arr= fh_make_array(prog, true);
		if (!fh_grow_array_object(prog, arr, 4))
			return fh_set_error(prog, "out of memory");

		struct fh_value new_val = fh_new_array(prog);

		arr->items[0] = fh_new_number(p.r);
		arr->items[1] = fh_new_number(p.g);
		arr->items[2] = fh_new_number(p.b);
		arr->items[3] = fh_new_number(p.a);

		new_val.data.obj = arr;

		*ret = new_val;
		fh_restore_pin_state(prog, pin_state);
	} else if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE)) {
		fh_image_t *img = fh_get_c_obj_value(&args[0]);
		image_ImageData *data = img->data;
		if (!data->surface)
			return fh_set_error(prog, "This image has no pixels in memory (love.image.releasePixels())");

		if (x < 0 || x >= data->w || y < 0 || y >= data->h)
			return fh_set_error(prog, "Index out of bounds %d %d", x, y);

		pixel p = image_ImageData_getPixel(data, x, y);

		int pin_state = fh_get_pin_state(prog);
		struct fh_array *arr= fh_make_array(prog, true);
		if (!fh_grow_array_object(prog, arr, 4))
			return fh_set_error(prog, "out of memory");

		struct fh_value new_val = fh_new_array(prog);

		arr->items[0] = fh_new_number(p.r);
		arr->items[1] = fh_new_number(p.g);
		arr->items[2] = fh_new_number(p.b);
		arr->items[3] = fh_new_number(p.a);

		new_val.data.obj = arr;

		*ret = new_val;
		fh_restore_pin_state(prog, pin_state);
	} else {
		return fh_set_error(prog, "Expected image");
	}

    return 0;
}

static int fn_love_image_getWrap(struct fh_program *prog,
                                 struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.image.getWrap(): expected 1 argument, got %d", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE))
        return fh_set_error(prog, "Expected image");

    fh_image_t *img = fh_get_c_obj_value(&args[0]);

    graphics_Wrap wrap;
    graphics_Image_getWrap(img->img, &wrap);

    int pin_state = fh_get_pin_state(prog);
    struct fh_array *arr= fh_make_array(prog, true);
    if (!fh_grow_array_object(prog, arr, 2))
        return fh_set_error(prog, "out of memory");

    struct fh_value new_val = fh_new_array(prog);

    if (wrap.horMode == graphics_WrapMode_clamp)
        arr->items[0] = fh_new_string(prog, "clamp");
    else if (wrap.horMode == graphics_WrapMode_repeat) {
        arr->items[0] = fh_new_string(prog, "repeat");
    }

    if (wrap.verMode == graphics_WrapMode_clamp)
        arr->items[1] = fh_new_string(prog, "clamp");
    else if (wrap.verMode == graphics_WrapMode_repeat) {
        arr->items[1] = fh_new_string(prog, "repeat");
    }

    fh_restore_pin_state(prog, pin_state);
    new_val.data.obj = arr;
    *ret = new_val;

    return 0;
}

static int fn_love_image_setWrap(struct fh_program *prog,
                                 struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 3)
        return fh_set_error(prog, "love.image.setWrap(): expected 3 arguments, got %d", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE) || !fh_is_string(&args[1]) || !fh_is_string(&args[2]))
        return fh_set_error(prog, "Expected image, horizontal and veritical string mode");

    fh_image_t *img = fh_get_c_obj_value(&args[0]);
    const char *horMode = fh_get_string(&args[1]);
    const char *verMode = fh_get_string(&args[2]);

    // An unknown mode used to leave the field uninitialised and send it to GL.
    graphics_Wrap wrap;
    const char *modes[2] = {horMode, verMode};
    graphics_WrapMode *fields[2] = {&wrap.horMode, &wrap.verMode};
    for (int i = 0; i < 2; i++) {
        if (strcmp(modes[i], "clamp") == 0) {
            *fields[i] = graphics_WrapMode_clamp;
        } else if (strcmp(modes[i], "repeat") == 0) {
            *fields[i] = graphics_WrapMode_repeat;
        } else {
            return fh_set_error(
                prog, "love.image.setWrap(): unknown wrap mode '%s' (clamp or repeat)", modes[i]);
        }
    }

    graphics_Image_setWrap(img->img, &wrap);

    *ret = fh_new_null();
    return 0;
}

static int fn_love_image_getFilter(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.image.getFilter(): expected 1 argument, got %d", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE))
        return fh_set_error(prog, "Expected image");

    fh_image_t *img = fh_get_c_obj_value(&args[0]);

    graphics_Filter filter;
    graphics_Image_getFilter(img->img, &filter);

    int pin_state = fh_get_pin_state(prog);
    struct fh_array *arr = fh_make_array(prog, true);
    // Three items: min, mag and the anisotropy. Grown to 2, the anisotropy
    // was written past the array's length and a script read null there.
    enum { FILTER_ITEMS = 3 };
    if (!fh_grow_array_object(prog, arr, FILTER_ITEMS))
        return fh_set_error(prog, "out of memory");

    struct fh_value new_val = fh_new_array(prog);

    if (filter.minMode == graphics_FilterMode_none)
        arr->items[0] = fh_new_string(prog, "none");
    else if (filter.minMode == graphics_FilterMode_linear)
        arr->items[0] = fh_new_string(prog, "linear");
    else if (filter.minMode == graphics_FilterMode_nearest)
        arr->items[0] = fh_new_string(prog, "nearest");

    if (filter.magMode == graphics_FilterMode_none)
        arr->items[1] = fh_new_string(prog, "none");
    else if (filter.magMode == graphics_FilterMode_linear)
        arr->items[1] = fh_new_string(prog, "linear");
    else if (filter.magMode == graphics_FilterMode_nearest)
        arr->items[1] = fh_new_string(prog, "nearest");

    arr->items[2] = fh_new_number(filter.maxAnisotropy);

    fh_restore_pin_state(prog, pin_state);
    new_val.data.obj = arr;
    *ret = new_val;

    return 0;
}

static int fn_love_image_setFilter(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 3)
        return fh_set_error(prog, "love.image.setFilter(): expected at least 3 arguments, got %d",
                            n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE) || !fh_is_string(&args[1]) || !fh_is_string(&args[2]))
        return fh_set_error(prog, "Expected image, min and mag string mode");

    fh_image_t *img = fh_get_c_obj_value(&args[0]);
    const char *min = fh_get_string(&args[1]);
    const char *mag = fh_get_string(&args[2]);

    graphics_Filter newFilter;
    graphics_Image_getFilter(img->img, &newFilter);

    newFilter.maxAnisotropy = (float)fh_optnumber(args, n_args, 3, 1.0);

    if (strcmp(min, "none") == 0) {
        newFilter.minMode = graphics_FilterMode_none;
    } else if (strcmp(min, "linear") == 0) {
        newFilter.minMode = graphics_FilterMode_linear;
    } else if (strcmp(min, "nearest") == 0) {
        newFilter.minMode = graphics_FilterMode_nearest;
    }

    if (strcmp(mag, "none") == 0) {
        newFilter.magMode = graphics_FilterMode_none;
    } else if (strcmp(mag, "linear") == 0) {
        newFilter.magMode = graphics_FilterMode_linear;
    } else if (strcmp(mag, "nearest") == 0) {
        newFilter.magMode = graphics_FilterMode_nearest;
    }

    graphics_Image_setFilter(img->img, &newFilter);

    *ret = fh_new_null();
    return 0;
}

static int fn_love_image_setMipmapFilter(struct fh_program *prog,
                                         struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 2)
        return fh_set_error(
            prog, "love.image.setMipmapFilter(): expected at least 2 arguments, got %d", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE))
        return fh_set_error(prog, "Expected image, min and mag string mode");

    fh_image_t *img = fh_get_c_obj_value(&args[0]);

    graphics_Filter newFilter;
    graphics_Image_getFilter(img->img, &newFilter);

    if (fh_is_null(&args[1])) {
        newFilter.mipmapMode = graphics_FilterMode_none;
        newFilter.mipmapLodBias = 0.0f;
    } else {
        if (!fh_is_string(&args[1]) || !fh_is_number(&args[2]))
            return fh_set_error(prog, "Illegal parameters, expected string and number");
        const char *mipmapMode = fh_get_string(&args[1]);
        if (strcmp(mipmapMode, "none") == 0) {
            newFilter.mipmapMode = graphics_FilterMode_none;
        } else if (strcmp(mipmapMode, "linear") == 0) {
            newFilter.mipmapMode = graphics_FilterMode_linear;
        } else if (strcmp(mipmapMode, "nearest") == 0) {
            newFilter.mipmapMode = graphics_FilterMode_nearest;
        }
        /* param 2 is supposed to be "sharpness", which is exactly opposite to LOD,
         * therefore we use the negative value */
        double sharpness = fh_get_number(&args[2]);
        newFilter.mipmapLodBias = -sharpness;
    }

    graphics_Image_setFilter(img->img, &newFilter);

    *ret = fh_new_null();
    return 0;
}

static int fn_love_image_getMipmapFilter(struct fh_program *prog,
                                         struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.image.getMipmapFilter(): expected 1 argument, got %d",
                            n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE))
        return fh_set_error(prog, "Expected image");

    fh_image_t *img = fh_get_c_obj_value(&args[0]);

    graphics_Filter filter;
    graphics_Image_getFilter(img->img, &filter);

    int pin_state = fh_get_pin_state(prog);
    struct fh_array *arr = fh_make_array(prog, true);
    if (!fh_grow_array_object(prog, arr, 2))
        return fh_set_error(prog, "out of memory");

    struct fh_value new_val = fh_new_array(prog);

    if (filter.mipmapMode == graphics_FilterMode_none)
        arr->items[0] = fh_new_string(prog, "none");
    else if (filter.mipmapMode == graphics_FilterMode_linear)
        arr->items[0] = fh_new_string(prog, "linear");
    else if (filter.mipmapMode == graphics_FilterMode_nearest)
        arr->items[0] = fh_new_string(prog, "nearest");

    arr->items[1] = fh_new_number(filter.mipmapLodBias);

    fh_restore_pin_state(prog, pin_state);
    new_val.data.obj = arr;
    *ret = new_val;

    return 0;
}

/*
 * love.image.getVectorContours(image, [tolerance]) -> [contour, ...]
 *
 * Each contour is { "points": [x0, y0, x1, y1, ...], "closed": bool }, in the
 * drawing's own coordinates (0..width, 0..height), so the caller scales them
 * onto whatever the sprite is drawn at.
 *
 * This is derived data: it comes from the artwork, so recompute it on load
 * rather than storing it in a level file, and the collision follows the art
 * when the art changes.
 */
static int fn_love_image_getVectorContours(struct fh_program *prog,
                                           struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 1)
        return fh_set_error(
            prog, "love.image.getVectorContours(): expected at least 1 argument, got %d", n_args);

    svg_Document *doc = NULL;
    if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE)) {
        fh_image_t *img = fh_get_c_obj_value(&args[0]);
        doc = img->img->svg;
    } else if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE)) {
        image_ImageData *data = fh_get_c_obj_value(&args[0]);
        doc = data->svg;
    } else {
        return fh_set_error(prog, "Expected an image or image data as argument 0");
    }

    if (!doc)
        return fh_set_error(prog, "love.image.getVectorContours(): this image is not vector art");

    float tolerance = (float) fh_optnumber(args, n_args, 1, 0.0);

    int count = 0;
    svg_Contour *contours = svg_Document_getContours(doc, tolerance, &count);

    int pin_state = fh_get_pin_state(prog);
    struct fh_array *outer = fh_make_array(prog, true);
    fh_grow_array_object(prog, outer, count);

    for (int i = 0; i < count; i++) {
        struct fh_array *pts = fh_make_array(prog, true);
        fh_grow_array_object(prog, pts, contours[i].count * 2);
        for (int p = 0; p < contours[i].count * 2; p++) {
            pts->items[p] = fh_new_number(contours[i].points[p]);
        }
        struct fh_value pts_value = fh_new_array(prog);
        pts_value.data.obj = pts;

        struct fh_value entry = fh_new_map(prog);
        struct fh_value key_points = fh_new_string(prog, "points");
        struct fh_value key_closed = fh_new_string(prog, "closed");
        struct fh_value closed = fh_new_bool(contours[i].closed != 0);
        fh_add_map_entry(prog, &entry, &key_points, &pts_value);
        fh_add_map_entry(prog, &entry, &key_closed, &closed);

        outer->items[i] = entry;
    }

    svg_Contours_free(contours, count);

    struct fh_value out = fh_new_array(prog);
    out.data.obj = outer;
    *ret = out;
    fh_restore_pin_state(prog, pin_state);
    return 0;
}

static int fn_love_image_isVector(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.image.isVector(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE)) {
        fh_image_t *img = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_bool(graphics_Image_isVector(img->img));
    } else if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE)) {
        image_ImageData *data = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_bool(image_ImageData_isVector(data));
    } else
        return fh_set_error(prog, "Expected image");

    return 0;
}

static int fn_love_image_getVectorScale(struct fh_program *prog,
                                        struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.image.getVectorScale(): expected 1 argument, got %d",
                            n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE)) {
        fh_image_t *img = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(graphics_Image_getVectorScale(img->img));
    } else if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE)) {
        image_ImageData *data = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(image_ImageData_getVectorScale(data));
    } else
        return fh_set_error(prog, "Expected image");

    return 0;
}

static int fn_love_image_setVectorScale(struct fh_program *prog,
                                        struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(prog, "love.image.setVectorScale(): expected 2 arguments, got %d",
                            n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE))
        return fh_set_error(prog, "Expected image");
    if (!fh_is_number(&args[1]))
        return fh_set_error(prog, "Expected a number as second argument (vector scale)");

    fh_image_t *img = fh_get_c_obj_value(&args[0]);

    // false for raster images (nothing to rasterize) and when the
    // rasterization itself failed; the image is left as it was either way.
    *ret = fh_new_bool(graphics_Image_setVectorScale(img->img, (float) fh_get_number(&args[1])));
    return 0;
}

/* love.image.save(imageData, path) -> bool
 *
 * image_ImageData_save() has been in the engine writing PNGs through
 * stb_image_write for as long as the module has existed, and nothing exposed
 * it -- so a game could read and edit pixels but never write them out. That is
 * what a level thumbnail, a photo mode, or a paint tool needs.
 *
 * love.graphics.captureScreenshot() writes the framebuffer; this writes an
 * ImageData a script built or edited itself. */
static int fn_love_image_save(struct fh_program *prog,
                              struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(
            prog, "love.image.save(): expected 2 arguments (imageData, path), got %d", n_args);

    if (!fh_is_string(&args[1]))
        return fh_set_error(prog, "love.image.save(): the path must be a string");

    image_ImageData *data = NULL;
    if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_DATA_TYPE)) {
        data = fh_get_c_obj_value(&args[0]);
    } else if (fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE)) {
        /* An Image keeps the pixels it was loaded from, so saving one is the
         * obvious thing to want and there is no reason to make the caller dig
         * the ImageData out first. */
        fh_image_t *img = fh_get_c_obj_value(&args[0]);
        data = img->data;
    } else {
        return fh_set_error(prog, "love.image.save(): expected image data or an image");
    }

    if (!data || !data->surface)
        return fh_set_error(prog, "love.image.save(): this image has no pixels to save");

    const char *path = fh_get_string(&args[1]);
    *ret = fh_new_bool(image_ImageData_save(data, "png", path) != 0);
    return 0;
}

/* love.image.releasePixels(image) -> bool
 *
 * An Image keeps the pixels it was decoded from beside its texture, for
 * getPixel(), setPixel() and save(). A game that only draws it pays for every
 * picture twice; this gives that half back. The image draws as before. True
 * when there was something to free; false when the pixels are gone already, or
 * belong to an ImageData the game made, which frees them itself. */
static int fn_love_image_releasePixels(struct fh_program *prog,
                                       struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1 || !fh_is_c_obj_of_type(&args[0], FH_IMAGE_TYPE))
        return fh_set_error(prog, "love.image.releasePixels(): expected an image");

    fh_image_t *img = fh_get_c_obj_value(&args[0]);
    bool had = img->ownsData && img->data && img->data->surface;
    if (had) {
        image_ImageData_releasePixels(img->data);
    }
    *ret = fh_new_bool(had);
    return 0;
}

#define DEF_FN(name) { #name, fn_##name }
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_graphics_newImageData),
    DEF_FN(love_graphics_newImage),
    DEF_FN(love_image_getWidth),
    DEF_FN(love_image_getHeight),
    DEF_FN(love_image_getPath),
    DEF_FN(love_image_getChannels),
    DEF_FN(love_image_refresh),
    DEF_FN(love_image_getDimensions),
    DEF_FN(love_image_getFilter),
    DEF_FN(love_image_setFilter),
    DEF_FN(love_image_getWrap),
    DEF_FN(love_image_setWrap),
    DEF_FN(love_image_setMipmapFilter),
    DEF_FN(love_image_getMipmapFilter),
    DEF_FN(love_image_getPixel),
    DEF_FN(love_image_releasePixels),
    DEF_FN(love_image_setPixel),
    DEF_FN(love_image_save),
    DEF_FN(love_image_isVector),
    DEF_FN(love_image_getVectorContours),
    DEF_FN(love_image_getVectorScale),
    DEF_FN(love_image_setVectorScale),
};

void fh_image_register(struct fh_program *prog) {
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs)/sizeof(c_funcs[0]));
}
