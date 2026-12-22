/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "graphics_font.h"
#include "graphics_bitmapfont.h"

#include "graphics_args.h"

#include "../include/font.h"
#include "../include/matrixstack.h"
#include "../include/graphics.h"
#include "../include/bitmap_font.h"
#include "../3rdparty/FH/src/program.h"   /* fh_add_global_var */

static struct {
    graphics_Font defaultFont;
    graphics_Font *currentFont;
    int currentFontSize;
    graphics_BitmapFont *currentBitmapFont;
    /**
     * When this is set to true then we're rendering a bitmap image font
     */
    bool isBitmapFont;
    /* defaultFont holds a live FreeType face and glyph textures. */
    bool defaultFontLoaded;
} moduleData;

/* The font a script passes to setFont() becomes the one print() draws with,
 * but currentFont / currentBitmapFont are plain C pointers: nothing told the
 * collector the font was still in use. A script that set a font without
 * keeping its own reference -- love.graphics.setFont(love.graphics.newFont(..))
 * -- had it collected at the next collection, and the following print()
 * read a freed font (its texture array already NULL): a crash in
 * prepareBatches. The current font's value is kept in a global the collector
 * marks, and replaced (so released) when another font is set. */
static const char *const CurrentFontRoot = "$clove.current_font";

static void keepCurrentFont(struct fh_program *prog, struct fh_value *font) {
    struct fh_value none = fh_new_null();
    fh_add_global_var(prog, CurrentFontRoot, font ? font : &none);
}

static void gcFont(void *data) {
    graphics_Font *font = data;
    graphics_Font_free(font);
    free(font);
}

/* What newFont()'s options may set: an axis by a word, or by its OpenType tag. */
static const struct {
    const char *word;
    const char *tag;
} axisNames[] = {
    {"weight", "wght"}, {"width", "wdth"},  {"opticalSize", "opsz"},
    {"slant", "slnt"},  {"italic", "ital"},
};

enum { AXIS_TAG_LENGTH = 4, MAX_FONT_AXES = 16 };

/* A font's own axis: OpenType gives it a tag of capitals and digits, and keeps
 * lower case for the axes it defines, so a misspelt option is no axis. */
static bool isOwnAxisTag(const char *name) {
    if (strlen(name) != AXIS_TAG_LENGTH || name[0] < 'A' || name[0] > 'Z') {
        return false;
    }
    return strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") == AXIS_TAG_LENGTH;
}

/* The axis an option names, or 0. */
static FT_ULong axisTag(const char *name) {
    const char *tag = isOwnAxisTag(name) ? name : NULL;
    for (size_t i = 0; i < sizeof axisNames / sizeof axisNames[0]; i++) {
        if (strcmp(name, axisNames[i].word) == 0 || strcmp(name, axisNames[i].tag) == 0) {
            tag = axisNames[i].tag;
        }
    }
    return tag ? FT_MAKE_TAG(tag[0], tag[1], tag[2], tag[3]) : 0;
}

/* newFont()'s {"weight": 600, ...} into axes[MAX_FONT_AXES]. How many there
 * are, or -1 with the script error set. */
static int readAxes(struct fh_program *prog, const struct fh_value *options,
                    graphics_FontAxis *axes) {
    struct fh_map *map = GET_VAL_MAP(options);
    struct fh_value key = fh_new_null();
    struct fh_value next;
    struct fh_value value;
    int count = 0;
    while (fh_next_map_object_key(map, &key, &next) == 0 && !fh_is_null(&next)) {
        key = next;
        const char *name = fh_is_string(&key) ? fh_get_string(&key) : "";
        const FT_ULong tag = axisTag(name);
        if (tag == 0) {
            return fh_set_error(prog,
                                "love.graphics.newFont(): '%s' is not an option (\"weight\", "
                                "\"width\", \"opticalSize\", \"slant\", \"italic\" or an "
                                "axis's tag, such as \"wght\" or \"GRAD\")",
                                name);
        }
        for (int i = 0; i < count; i++) {
            if (axes[i].tag == tag) {
                return fh_set_error(prog, "love.graphics.newFont(): '%s' is given twice", name);
            }
        }
        if (fh_get_map_object_value(map, &key, &value) != 0 || !fh_is_number(&value) ||
            !isfinite(fh_get_number(&value))) {
            return fh_set_error(prog, "love.graphics.newFont(): '%s' must be a number", name);
        }
        if (count == MAX_FONT_AXES) {
            return fh_set_error(prog, "love.graphics.newFont(): more than %d axes", MAX_FONT_AXES);
        }
        axes[count++] = (graphics_FontAxis){tag, fh_get_number(&value)};
    }
    return count;
}

/* love.graphics.newFont([size]) or (path [, size [, options]]): options is a
 * map of a variable font's axes, by word or tag; see readAxes(). */
static int fn_love_graphics_newFont(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 1)
        return fh_set_error(prog, "love.graphics.newFont(): expected at least 1 argument, got %d",
                            n_args);

    const char *filename = NULL;
    moduleData.currentFontSize = 12;

    if (!fh_is_null(&args[0])) {
        enum fh_value_type type = args[0].type;
        if (type == FH_VAL_STRING) {
            filename = fh_get_string(&args[0]);
            if (n_args > 1 && !fh_is_null(&args[1])) {
                if (!graphics_isIntegerInRange(&args[1], 1, INT_MAX))
                    return fh_set_error(prog, "Expected a positive integer font size");
                moduleData.currentFontSize = (int) fh_get_number(&args[1]);
            }
        } else if (graphics_isIntegerInRange(&args[0], 1, INT_MAX)) {
            moduleData.currentFontSize = (int) fh_get_number(&args[0]);
        } else {
            return fh_set_error(prog, "Illegal parameter, expected null, string or number for the first argument");
        }
    }

    graphics_FontAxis axes[MAX_FONT_AXES];
    int axisCount = 0;
    if (n_args > 2 && !fh_is_null(&args[2])) {
        if (!fh_is_map(&args[2]))
            return fh_set_error(prog, "love.graphics.newFont(): the options must be a map, "
                                      "such as {\"weight\": 600}");
        axisCount = readAxes(prog, &args[2], axes);
        if (axisCount < 0)
            return -1;
    }

    graphics_Font *font = malloc(sizeof(graphics_Font));
    int err =
        graphics_Font_newWithAxes(font, filename, moduleData.currentFontSize, axes, axisCount);
    if (err != 0) {
        free(font);
        return fh_set_error(prog, "Error loading font");
    }

    *ret = fh_new_c_obj(prog, font, gcFont, FH_FONT_TYPE);
    return 0;
}

/* (Re)create the built-in font at `size`. Each setFont(size) used to make a
 * new face and new glyph textures on top of the old ones and never free them. */
static void graphics_newDefaultFont(int size) {
    if (moduleData.defaultFontLoaded) {
        graphics_Font_free(&moduleData.defaultFont);
        moduleData.defaultFontLoaded = false;
    }
    if (graphics_Font_new(&moduleData.defaultFont, NULL, size) == 0) {
        moduleData.defaultFontLoaded = true;
    }
}

static void graphics_loadDefaultFont() {
    moduleData.currentFontSize = 12;
    graphics_newDefaultFont(12);
    moduleData.currentFont = &moduleData.defaultFont;
}

/*
 * The metric getters used to fall back to &moduleData.defaultFont, which is
 * only a valid FT face once graphics_loadDefaultFont() has run -- measuring
 * before any font was set dereferenced an uninitialised face and crashed.
 * Going through here loads the default font on demand, exactly like
 * love.graphics.print() does.
 */
static graphics_Font *graphics_measuringFont(void) {
    if (!moduleData.currentFont) {
        graphics_loadDefaultFont();
    }
    return moduleData.currentFont;
}

static int fn_love_graphics_setFont(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.graphics.setFont(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE)) {
        moduleData.isBitmapFont = false;
        moduleData.currentFont = fh_get_c_obj_value(&args[0]);
        keepCurrentFont(prog, &args[0]);
    } else if (fh_is_c_obj_of_type(&args[0], FH_BITMAP_FONT_TYPE)) {
        moduleData.isBitmapFont = true;
        moduleData.currentBitmapFont = fh_get_c_obj_value(&args[0]);
        keepCurrentFont(prog, &args[0]);
    } else if (fh_is_number(&args[0])) {
        if (!graphics_isIntegerInRange(&args[0], 1, INT_MAX))
            return fh_set_error(prog, "Expected a positive integer font size");
        moduleData.isBitmapFont = false;
        graphics_newDefaultFont((int) fh_get_number(&args[0]));
        moduleData.currentFont = &moduleData.defaultFont;
        keepCurrentFont(prog, NULL);   /* the built-in font is not collected */
    } else {
        return fh_set_error(prog, "Expected font, number or image font");
    }

    *ret = fh_new_null();
    return 0;
}

static int fn_love_graphics_getFont(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    if (moduleData.isBitmapFont) {
        if (!moduleData.currentBitmapFont) {
            *ret = fh_new_null();
            return 0;
        }
        *ret = fh_new_c_obj(prog, moduleData.currentBitmapFont, NULL, FH_BITMAP_FONT_TYPE);
    } else {
        if (!moduleData.currentFont) {
            *ret = fh_new_null();
            return 0;
        }
        *ret = fh_new_c_obj(prog, moduleData.currentFont, NULL, FH_FONT_TYPE);
    }
    return 0;
}

static int fn_love_graphics_print(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 1)
        return fh_set_error(prog, "love.graphics.print(): expected at least 1 argument, got %d",
                            n_args);

    if (!fh_is_string(&args[0]))
        return fh_set_error(prog, "Expected string");

    if (!moduleData.currentFont && !moduleData.isBitmapFont) {
        graphics_loadDefaultFont();
    }

    const char *text = fh_get_string(&args[0]);

    double x = fh_optnumber(args, n_args, 1, 0);
    double y = fh_optnumber(args, n_args, 2, 0);
    double r = fh_optnumber(args, n_args, 3, 0);
    double sx = fh_optnumber(args, n_args, 4, 1.0);
    double sy = fh_optnumber(args, n_args, 5, 1.0);
    double ox = fh_optnumber(args, n_args, 6, 0);
    double oy = fh_optnumber(args, n_args, 7, 0);
    double kx = fh_optnumber(args, n_args, 8, 0);
    double ky = fh_optnumber(args, n_args, 9, 0);

    if (moduleData.isBitmapFont) {
        graphics_BitmapFont_render(moduleData.currentBitmapFont, text, x, y, r, sx, sy, ox, oy, kx, ky);
    } else {
        graphics_Font_render(moduleData.currentFont, text, x, y, r, sx, sy, ox, oy, kx, ky);
    }
    *ret = fh_new_null();
    return 0;
}

/* love.graphics.printf(text, x, y, limit [, align [, r, sx, sy, ox, oy, kx, ky]])
 *
 * Wrapped, aligned text -- LOVE's love.graphics.printf. `limit` is the width
 * to wrap at, in pixels, and the alignment is relative to that width, not to
 * the window. graphics_Font_printf() was a stub that drew nothing until now,
 * so this is the first time it has been reachable at all. */
static int fn_love_graphics_printf(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 4)
        return fh_set_error(prog,
                            "love.graphics.printf(): expected at least 4 arguments "
                            "(text, x, y, limit), got %d",
                            n_args);

    if (!fh_is_string(&args[0]))
        return fh_set_error(prog, "love.graphics.printf(): expected a string to print");

    for (int i = 1; i <= 3; i++) {
        if (!fh_is_number(&args[i]))
            return fh_set_error(prog, "love.graphics.printf(): argument %d must be a number",
                                i + 1);
    }

    if (!moduleData.currentFont && !moduleData.isBitmapFont) {
        graphics_loadDefaultFont();
    }

    const char *text = fh_get_string(&args[0]);
    double x = fh_get_number(&args[1]);
    double y = fh_get_number(&args[2]);
    int limit = (int) fh_get_number(&args[3]);

    graphics_TextAlign align = graphics_TextAlign_left;
    if (n_args > 4 && !fh_is_null(&args[4])) {
        if (!fh_is_string(&args[4]))
            return fh_set_error(prog, "love.graphics.printf(): the alignment must be a string");

        const char *a = fh_get_string(&args[4]);
        if (strcmp(a, "left") == 0)         align = graphics_TextAlign_left;
        else if (strcmp(a, "center") == 0)  align = graphics_TextAlign_center;
        else if (strcmp(a, "right") == 0)   align = graphics_TextAlign_right;
        else if (strcmp(a, "justify") == 0) align = graphics_TextAlign_justify;
        else
            return fh_set_error(prog,
                                "love.graphics.printf(): '%s' is not an alignment "
                                "(\"left\", \"center\", \"right\" or \"justify\")",
                                a);
    }

    double r  = fh_optnumber(args, n_args, 5, 0);
    double sx = fh_optnumber(args, n_args, 6, 1.0);
    double sy = fh_optnumber(args, n_args, 7, 1.0);
    double ox = fh_optnumber(args, n_args, 8, 0);
    double oy = fh_optnumber(args, n_args, 9, 0);
    double kx = fh_optnumber(args, n_args, 10, 0);
    double ky = fh_optnumber(args, n_args, 11, 0);

    if (moduleData.isBitmapFont) {
        graphics_BitmapFont_printf(moduleData.currentBitmapFont, text, (int) x, (int) y, limit, align,
                                   r, sx, sy, ox, oy, kx, ky);
    } else {
        graphics_Font_printf(moduleData.currentFont, text, (int) x, (int) y, limit, align,
                             r, sx, sy, ox, oy, kx, ky);
    }

    *ret = fh_new_null();
    return 0;
}

static int fn_love_font_getHeight(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args > 1)
        return fh_set_error(prog, "love.font.getHeight(): expected at most 1 argument, got %d",
                            n_args);

    if (n_args == 0) {
        /* no font given: measure with the default one, the same fallback
         * love.font.getWidth() takes */
        *ret = fh_new_number((int) graphics_Font_getHeight(graphics_measuringFont()));
        return 0;
    }

    if (fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE)) {
        graphics_Font *font = fh_get_c_obj_value(&args[0]);

        *ret = fh_new_number((int)graphics_Font_getHeight(font));
    } else if (fh_is_c_obj_of_type(&args[0], FH_BITMAP_FONT_TYPE)) {
        graphics_BitmapFont *font = fh_get_c_obj_value(&args[0]);

        *ret = fh_new_number((int)font->image->height);
    } else {
        *ret = fh_new_number((int) graphics_Font_getHeight(graphics_measuringFont()));
    }
    return 0;
}

static int fn_love_font_getWidth(struct fh_program *prog,
                                 struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 1)
        return fh_set_error(prog, "love.font.getWidth(): expected at least 1 argument, got %d",
                            n_args);

    int string_index = 0;
    if (fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE) ||
        fh_is_c_obj_of_type(&args[0], FH_BITMAP_FONT_TYPE)) {
        if (n_args < 2) {
            return fh_set_error(
                prog, "love.font.getWidth(): expected a string after the font, got %d argument(s)",
                n_args);
        }
        if (!fh_is_string(&args[1])) {
            return fh_set_error(prog, "Expected string");
        }
        string_index = 1;
    } else {
        if (!fh_is_string(&args[0])) {
            return fh_set_error(prog, "Expected string");
        }
    }

    char const *line = fh_get_string(&args[string_index]);

    graphics_Font *font;
    graphics_BitmapFont *bitmap;

    if (fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE)) {
        font = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number((int)graphics_Font_getWidth(font, line));
    } else if (fh_is_c_obj_of_type(&args[0], FH_BITMAP_FONT_TYPE)) {
        bitmap = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number((int)graphics_BitmapFont_getWidth(bitmap, line));
    } else {
        *ret = fh_new_number((int) graphics_Font_getWidth(graphics_measuringFont(), line));
    }

    return 0;
}

/* love.font.hasGlyphs([font,] text): whether the font can draw every
 * character of text itself, for a test of a game's translations. */
static int fn_love_font_hasGlyphs(struct fh_program *prog, struct fh_value *ret,
                                  struct fh_value *args, int n_args) {
    const bool isFont = n_args > 0 && fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE);
    const bool isBitmap = n_args > 0 && fh_is_c_obj_of_type(&args[0], FH_BITMAP_FONT_TYPE);
    const int textAt = isFont || isBitmap ? 1 : 0;
    if (n_args != textAt + 1 || !fh_is_string(&args[textAt]))
        return fh_set_error(prog, "love.font.hasGlyphs(): expected ([font,] text)");

    const char *text = fh_get_string(&args[textAt]);
    if (isBitmap) {
        *ret = fh_new_bool(graphics_BitmapFont_hasGlyphs(fh_get_c_obj_value(&args[0]), text));
    } else {
        const graphics_Font *font =
            isFont ? fh_get_c_obj_value(&args[0]) : graphics_measuringFont();
        *ret = fh_new_bool(graphics_Font_hasGlyphs(font, text));
    }
    return 0;
}

static int fn_love_font_getDescent(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.font.getDescent(): expected 1 argument, got %d", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE)) {
        return fh_set_error(prog, "Expected font");
    }
    graphics_Font *font = fh_get_c_obj_value(&args[0]);

    *ret = fh_new_number((int)graphics_Font_getDescent(font));
    return 0;
}

static int fn_love_font_getAscent(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.font.getAscent(): expected 1 argument, got %d", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE)) {
        return fh_set_error(prog, "Expected font");
    }
    graphics_Font *font = fh_get_c_obj_value(&args[0]);

    *ret = fh_new_number((int)graphics_Font_getAscent(font));
    return 0;
}

static int fn_love_font_getBaseline(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.font.getBaseline(): expected 1 argument, got %d", n_args);

    if (!fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE)) {
        return fh_set_error(prog, "Expected font");
    }
    graphics_Font *font = fh_get_c_obj_value(&args[0]);

    *ret = fh_new_number((int)graphics_Font_getBaseline(font));
    return 0;
}


static int fn_love_font_getWrap(struct fh_program *prog,
                                struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 3)
        return fh_set_error(prog, "love.font.getWrap(): expected 3 arguments, got %d", n_args);

    if (!fh_is_string(&args[1]) || !fh_is_number(&args[2])) {
        return fh_set_error(prog, "Expected string and wrap limit");
    }
    graphics_Font *font;
    graphics_BitmapFont *bitmap;
    bool isBitmap = false;

    if (fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE))
        font = fh_get_c_obj_value(&args[0]);
    else if (fh_is_c_obj_of_type(&args[0], FH_BITMAP_FONT_TYPE)) {
        isBitmap = true;
        bitmap = fh_get_c_obj_value(&args[0]);
    } else {
        return fh_set_error(prog, "Expected font or bitmap font");
    }

    const char *line = fh_get_string(&args[1]);
    int wraplimit = (int) fh_get_number(&args[2]);

    // getWrap() allocates and grows its own buffer now. The malloc here used
    // to be strlen(line) -- one byte short of even an unwrapped copy, before
    // any newline was inserted.
    char *wrappedtext = NULL;
    int wrappedlines;

    if (isBitmap) {
        wrappedlines = graphics_BitmapFont_getWrap(bitmap, line, wraplimit, &wrappedtext);
    } else {
        wrappedlines = graphics_Font_getWrap(font, line, wraplimit, &wrappedtext);
    }

    if (wrappedlines < 0) {
        return fh_set_error(prog, "out of memory");
    }

    int pin_state = fh_get_pin_state(prog);
    struct fh_array *ret_arr = fh_make_array(prog, true);
    if (!fh_grow_array_object(prog, ret_arr, 2))
        return fh_set_error(prog, "out of memory");

    struct fh_value new_val = fh_new_array(prog);

    ret_arr->items[0] = fh_new_string(prog, wrappedtext);
    ret_arr->items[1] = fh_new_number((int)wrappedlines);

    fh_restore_pin_state(prog, pin_state);
    new_val.data.obj = ret_arr;
    *ret = new_val;

    free(wrappedtext);
    return 0;
}

static int fn_love_font_setFilter(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 3) {
        return fh_set_error(prog, "Expected 3 arguments!");
    }

    graphics_Font *font = NULL;
    graphics_BitmapFont *bitmapFont = NULL;
    bool isBitmapFont = false;

    if (fh_is_c_obj_of_type(&args[0], FH_BITMAP_FONT_TYPE)) {
        isBitmapFont = true;
        bitmapFont = fh_get_c_obj_value(&args[0]);
    } else if (fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE)) {
        font = fh_get_c_obj_value(&args[0]);
    } else {
        return fh_set_error(prog, "Expected bitmap font or ttf font");
    }

    if (!fh_is_string(&args[1]) || !fh_is_string(&args[2])) {
        return fh_set_error(prog, "Expected minMode and magMode as strings");
    }

    const char *min = fh_get_string(&args[1]);
    const char *mag = fh_get_string(&args[2]);

    // Start from the filter the font already has, so mipmapMode and
    // mipmapLodBias keep their real values. Declaring the struct and setting
    // only min/mag/anisotropy left those two as whatever was on the stack --
    // and a garbage mipmapMode sent graphics_Texture_setFilter down its
    // mipmap branch, which is why a bitmap font drew as a solid black block.
    graphics_Filter newFilter;
    if (isBitmapFont) {
        graphics_BitmapFont_getFilter(bitmapFont, &newFilter);
    } else {
        graphics_Font_getFilter(font, &newFilter);
    }

    newFilter.maxAnisotropy = (float) fh_optnumber(args, n_args, 3, 1.0);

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

    if (isBitmapFont) {
        graphics_BitmapFont_setFilter(bitmapFont, &newFilter);
    } else {
        graphics_Font_setFilter(font, &newFilter);
    }

    *ret = fh_new_null();
    return 0;
}

static int fn_love_font_getFilter(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.font.getFilter(): expected 1 argument, got %d", n_args);

    graphics_Font *font = NULL;
    graphics_BitmapFont *bitmapFont = NULL;
    bool isBitmapFont = false;

    graphics_Filter filter;

    if (fh_is_c_obj_of_type(&args[0], FH_BITMAP_FONT_TYPE)) {
        isBitmapFont = true;
        bitmapFont = fh_get_c_obj_value(&args[0]);
        graphics_BitmapFont_getFilter(bitmapFont, &filter);
    } else if (fh_is_c_obj_of_type(&args[0], FH_FONT_TYPE)) {
        font = fh_get_c_obj_value(&args[0]);
        graphics_Font_getFilter(font, &filter);
    } else {
        return fh_set_error(prog, "Expected bitmap font or ttf font");
    }

    int pin_state = fh_get_pin_state(prog);
    struct fh_array *arr = fh_make_array(prog, true);
    if (!fh_grow_array_object(prog, arr, 3))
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

    arr->items[2] = fh_new_number((double)filter.maxAnisotropy);

    fh_restore_pin_state(prog, pin_state);
    new_val.data.obj = arr;
    *ret = new_val;

    return 0;
}

#define DEF_FN(name) { #name, fn_##name }
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_graphics_newFont), DEF_FN(love_graphics_setFont), DEF_FN(love_graphics_getFont),
    DEF_FN(love_font_getHeight),   DEF_FN(love_font_getWidth),    DEF_FN(love_font_getBaseline),
    DEF_FN(love_font_getAscent),   DEF_FN(love_font_getDescent),  DEF_FN(love_font_getWrap),
    DEF_FN(love_font_hasGlyphs),   DEF_FN(love_font_setFilter),   DEF_FN(love_font_getFilter),
    DEF_FN(love_graphics_print),   DEF_FN(love_graphics_printf),
};

void fh_graphics_font_register(struct fh_program *prog) {
    moduleData.currentFont = NULL;
    moduleData.currentBitmapFont = NULL;
    moduleData.isBitmapFont = false;

    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs) / sizeof(c_funcs[0]));
}
