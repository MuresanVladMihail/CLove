/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "graphics_bitmapfont.h"

#include "graphics_args.h"

#include "../include/bitmap_font.h"

static void gcFont(void *data) {
    graphics_BitmapFont *font = data;
    graphics_BitmapFont_free(font);
    free(font);
}

static int fn_love_graphics_newBitmapFont(struct fh_program *prog,
                                          struct fh_value *ret, struct fh_value *args, int n_args)
{
    if (n_args < 2)
        return fh_set_error(prog, "Expected a bitmap font filename and glyph string");

    if (!fh_is_string(&args[0]) || !fh_is_string(&args[1]))
        return fh_set_error(prog, "Illegal argument type");

    const char *filename = fh_get_string(&args[0]);
    const char *glyphs = fh_get_string(&args[1]);
    if (!*glyphs || strlen(glyphs) > UINT16_MAX)
        return fh_set_error(prog, "Invalid bitmap font glyph string");
    for (int i = 2; i < n_args && i < 4; i++) {
        if (!fh_is_null(&args[i]) && !graphics_isIntegerInRange(&args[i], 0, INT_MAX))
            return fh_set_error(prog, "Expected non-negative integer glyph dimensions");
    }
    if (n_args > 4 && !fh_is_null(&args[4]) && !graphics_isBatchSize(&args[4]))
        return fh_set_error(prog, "Expected a positive integer bitmap font batch size");
    int gw = (int)fh_optnumber(args, n_args, 2, 0.0);
    int gh = (int)fh_optnumber(args, n_args, 3, 0.0);
    int max_size = (int)fh_optnumber(args, n_args, 4, 128.0);

    graphics_BitmapFont *font = malloc(sizeof (graphics_BitmapFont));

    graphics_BitmapFont_new(font, filename, max_size, glyphs, gw, gh);

    *ret = fh_new_c_obj(prog, font, gcFont, FH_BITMAP_FONT_TYPE);

    return 0;
}

#define DEF_FN(name) { #name, fn_##name }
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_graphics_newBitmapFont),
};

void fh_graphics_bitmap_font_register(struct fh_program *prog) {
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs)/sizeof(c_funcs[0]));
}
