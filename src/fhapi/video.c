/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* love.video: a video file from what the game draws and plays
 * (src/platform/video.h, docs/VIDEO_EXPORT.md).
 *
 *     love.video.isSupported()             -> bool (iOS and macOS)
 *     love.video.newWriter(path, options)  -> writer, or null (see getError)
 *     love.video.addFrame(writer, canvas)  -> bool
 *     love.video.finish(writer)
 *     love.video.cancel(writer)
 *     love.video.getState(writer)          -> "writing", "finishing", "done", "failed"
 *     love.video.getError([writer])        -> string, or null
 *
 * options: width and height, even; fps (30); bitrate (by size and rate). A
 * wrong name, type or size is an error on every platform, so a mistake shows
 * up on Windows and Linux too, where newWriter() gives null. */

#include "video.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "../include/canvas.h"
#include "../include/utils.h"
#include "../platform/video.h"
#include "graphics_args.h"
#include "graphics_canvas.h"

#include "../3rdparty/FH/src/value.h"

enum { DEFAULT_FPS = 30, RGBA_BYTES = 4 };

static const char *const state_names[VIDEO_STATE_COUNT] = {
    [VIDEO_WRITING] = "writing",
    [VIDEO_FINISHING] = "finishing",
    [VIDEO_DONE] = "done",
    [VIDEO_FAILED] = "failed",
};

/* A video_Writer is the engine's; the canvas's pixels on their way to it are
 * kept from frame to frame. */
typedef struct {
    video_Writer *video;
    unsigned char *rgba;
} Writer;

static void gcWriter(void *ptr) {
    Writer *writer = ptr;
    video_free(writer->video);
    free(writer->rgba);
    free(writer);
}

static int fn_love_video_isSupported(struct fh_program *prog, struct fh_value *ret,
                                     struct fh_value *args, int n_args) {
    UNUSED(args);
    if (n_args != 0) {
        return fh_set_error(prog, "love.video.isSupported(): expected no arguments, got %d",
                            n_args);
    }
    *ret = fh_new_bool(video_encoderSupported());
    return 0;
}

/* Where the option called name goes, or NULL. */
static int *setting(video_Settings *settings, const char *name) {
    const struct {
        const char *name;
        int *value;
    } options[] = {
        {"width", &settings->width},
        {"height", &settings->height},
        {"fps", &settings->fps},
        {"bitrate", &settings->bitrate},
    };
    for (size_t i = 0; i < sizeof options / sizeof options[0]; i++) {
        if (strcmp(options[i].name, name) == 0) {
            return options[i].value;
        }
    }
    return NULL;
}

static int read_options(struct fh_program *prog, const struct fh_value *options,
                        video_Settings *settings) {
    struct fh_map *map = GET_VAL_MAP(options);
    struct fh_value key = fh_new_null();
    struct fh_value next;
    struct fh_value value;
    while (fh_next_map_object_key(map, &key, &next) == 0 && !fh_is_null(&next)) {
        key = next;
        int *to = fh_is_string(&key) ? setting(settings, fh_get_string(&key)) : NULL;
        if (!to) {
            return fh_set_error(prog, "love.video.newWriter(): the options are \"width\", "
                                      "\"height\", \"fps\" and \"bitrate\"");
        }
        if (fh_get_map_object_value(map, &key, &value) != 0 ||
            !graphics_isIntegerInRange(&value, 1, INT_MAX)) {
            return fh_set_error(prog, "love.video.newWriter(): %s must be a whole number above 0",
                                fh_get_string(&key));
        }
        *to = (int)fh_get_number(&value);
    }
    const char *wrong = video_checkSettings(settings);
    return wrong ? fh_set_error(prog, "love.video.newWriter(): %s", wrong) : 0;
}

static int fn_love_video_newWriter(struct fh_program *prog, struct fh_value *ret,
                                   struct fh_value *args, int n_args) {
    video_Settings settings = {.fps = DEFAULT_FPS};
    if (n_args != 2 || !fh_is_string(&args[0]) || !fh_is_map(&args[1])) {
        return fh_set_error(prog, "love.video.newWriter(): expected (path, {\"width\": w, "
                                  "\"height\": h, ...})");
    }
    if (read_options(prog, &args[1], &settings) < 0) {
        return -1;
    }
    *ret = fh_new_null();
    Writer *writer = calloc(1, sizeof *writer);
    if (!writer) {
        return fh_set_error(prog, "Out of memory for a video");
    }
    writer->rgba = malloc((size_t)settings.width * settings.height * RGBA_BYTES);
    writer->video = writer->rgba ? video_newWriter(fh_get_string(&args[0]), &settings) : NULL;
    if (!writer->video) {
        free(writer->rgba);
        free(writer);
        return 0;
    }
    *ret = fh_new_c_obj(prog, writer, gcWriter, FH_VIDEO_WRITER);
    return 0;
}

/* The writer a function got as its first of `expected` arguments, or NULL
 * with the script error set. */
static Writer *writer_argument(struct fh_program *prog, const char *name, struct fh_value *args,
                               int n_args, int expected) {
    if (n_args != expected) {
        fh_set_error(prog, "love.video.%s(): expected %d argument(s), got %d", name, expected,
                     n_args);
        return NULL;
    }
    if (!fh_is_c_obj_of_type(&args[0], FH_VIDEO_WRITER)) {
        fh_set_error(prog, "love.video.%s(): expected a writer from love.video.newWriter()", name);
        return NULL;
    }
    return fh_get_c_obj_value(&args[0]);
}

static int fn_love_video_addFrame(struct fh_program *prog, struct fh_value *ret,
                                  struct fh_value *args, int n_args) {
    Writer *writer = writer_argument(prog, "addFrame", args, n_args, 2);
    if (!writer) {
        return -1;
    }
    if (!fh_is_c_obj_of_type(&args[1], FH_GRAPHICS_CANVAS)) {
        return fh_set_error(prog, "love.video.addFrame(): expected a canvas");
    }
    const graphics_Canvas *canvas = fh_get_c_obj_value(&args[1]);
    const video_Settings *size = video_getSettings(writer->video);
    const int width = graphics_Canvas_getWidth(canvas);
    const int height = graphics_Canvas_getHeight(canvas);
    if (width != size->width || height != size->height) {
        return fh_set_error(prog, "love.video.addFrame(): the canvas is %dx%d, the video %dx%d",
                            width, height, size->width, size->height);
    }
    if (video_getState(writer->video) != VIDEO_WRITING) {
        *ret = fh_new_bool(false);
        return 0;
    }
    if (!graphics_Canvas_readPixels(canvas, writer->rgba)) {
        return fh_set_error(prog, "love.video.addFrame(): could not read the canvas");
    }
    *ret = fh_new_bool(video_addFrame(writer->video, writer->rgba));
    return 0;
}

static int fn_love_video_finish(struct fh_program *prog, struct fh_value *ret,
                                struct fh_value *args, int n_args) {
    Writer *writer = writer_argument(prog, "finish", args, n_args, 1);
    if (!writer) {
        return -1;
    }
    video_finish(writer->video);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_video_cancel(struct fh_program *prog, struct fh_value *ret,
                                struct fh_value *args, int n_args) {
    Writer *writer = writer_argument(prog, "cancel", args, n_args, 1);
    if (!writer) {
        return -1;
    }
    video_cancel(writer->video);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_video_getState(struct fh_program *prog, struct fh_value *ret,
                                  struct fh_value *args, int n_args) {
    Writer *writer = writer_argument(prog, "getState", args, n_args, 1);
    if (!writer) {
        return -1;
    }
    *ret = fh_new_string(prog, state_names[video_getState(writer->video)]);
    return 0;
}

/* Without a writer: why the last newWriter() gave null. */
static int fn_love_video_getError(struct fh_program *prog, struct fh_value *ret,
                                  struct fh_value *args, int n_args) {
    const char *error = video_lastError();
    if (n_args > 0) {
        Writer *writer = writer_argument(prog, "getError", args, n_args, 1);
        if (!writer) {
            return -1;
        }
        video_getState(writer->video); /* it may have failed since */
        error = video_getError(writer->video);
    }
    *ret = error[0] != '\0' ? fh_new_string(prog, error) : fh_new_null();
    return 0;
}

// clang-format off
#define DEF_FN(name) { #name, fn_##name }
// clang-format on
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_video_isSupported), DEF_FN(love_video_newWriter), DEF_FN(love_video_addFrame),
    DEF_FN(love_video_finish),      DEF_FN(love_video_cancel),    DEF_FN(love_video_getState),
    DEF_FN(love_video_getError),
};

void fh_video_register(struct fh_program *prog) {
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs) / sizeof(c_funcs[0]));
}
