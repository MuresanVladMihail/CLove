/*
#   clove
#
#   Copyright (C) 2017-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "../include/bitmap_font.h"
#include "../include/shader.h"
#include "../include/batch.h"
#include "../include/utf8.h"
#include "../include/textwrap.h"

/* TODO: A better implementation would be by using hashmaps instead of arrays. */

void graphics_BitmapFont_new(graphics_BitmapFont *font, char const *filename,
                             int max_size, char const *glyphs, float glyph_width, float glyph_height) {
    size_t glyphs_len = strlen(glyphs);

    font->glyphs_t = malloc(sizeof(glyph_t) * glyphs_len);
    font->image = malloc(sizeof(graphics_Image));
    font->data = malloc(sizeof(image_ImageData));
    font->batches = malloc(sizeof(graphics_Batch));

    image_ImageData_new_with_filename(font->data, filename);

    graphics_Image_new_with_ImageData(font->image, font->data);

    int img_width = image_ImageData_getWidth(font->data);
    int img_height = image_ImageData_getHeight(font->data);

    // In case we did not specify these two we calculate them manually
    font->glyph_width = glyph_width = glyph_width == 0 ? (int) (img_width / glyphs_len) : glyph_width;
    font->glyph_height = glyph_height = glyph_height == 0 ? img_height : glyph_height;

    font->indexer_map_size = glyphs_len;

    // Get all the glyphs from the font
    uint16_t i = 0;
    uint32_t word = 0;

    graphics_Batch_new(font->batches, font->image, max_size, graphics_BatchUsage_static);
    while (word = utf8_scan(&glyphs)) {
        font->glyphs_t[i].quad = malloc(sizeof(graphics_Quad));
        graphics_Quad_newWithRef(font->glyphs_t[i].quad, glyph_width * i, 0,
                                 glyph_width, glyph_height, img_width, img_height);
        font->glyphs_t[i].word = word;
        font->glyphs_t[i].index = i;
        font->glyphs_t[i].offsetx = 0;
        font->glyphs_t[i].offsety = 0;
        i++;
    }
    font->allocated_glyphs = i;
}

void graphics_BitmapFont_setGlyphOffsetX(graphics_BitmapFont *font, float off, char const *glyph) {
    uint32_t convert_glyph = utf8_scan(&glyph);
    for (uint16_t i = 0; i < font->indexer_map_size; i++) {
        if (font->glyphs_t[i].word == convert_glyph) {
            font->glyphs_t[i].offsetx = off;
        }
    }
}

void graphics_BitmapFont_setGlyphOffsetY(graphics_BitmapFont *font, float off, char const *glyph) {
    uint32_t convert_glyph = utf8_scan(&glyph);
    for (uint16_t i = 0; i < font->indexer_map_size; i++) {
        if (font->glyphs_t[i].word == convert_glyph) {
            font->glyphs_t[i].offsety = off;
        }
    }
}

void graphics_BitmapFont_setFilter(graphics_BitmapFont *font, graphics_Filter const *filter) {
    graphics_Image_setFilter(font->image, filter);
}

void graphics_BitmapFont_getFilter(graphics_BitmapFont *font, graphics_Filter *filter) {
    graphics_Image_getFilter(font->image, filter);
}

int graphics_BitmapFont_getWidth(graphics_BitmapFont *font, char const *line) {
    int width = 0;
    while (utf8_scan(&line)) {
        width += font->glyph_width;
    }
    return width;
}

static int bitmap_advance(void *ctx, uint32_t codepoint) {
    (void) codepoint;   // every cell in a bitmap font is the same width
    return ((graphics_BitmapFont *) ctx)->glyph_width;
}

int graphics_BitmapFont_getWrap(graphics_BitmapFont *font, char const *line, int wraplimit, char **wrappedtext) {
    return graphics_wrapText(line, wraplimit, bitmap_advance, font, wrappedtext);
}

static glyph_t *find_glyph(graphics_BitmapFont const *font, uint32_t what) {
    /* The array has an entry per byte of the character list; only those of
     * its characters are filled in. */
    for (uint32_t i = 0; i < font->allocated_glyphs; i++) {
        uint32_t get_word = font->glyphs_t[i].word;
        if (get_word == what) {
            return &font->glyphs_t[i];
        }
    }
    return NULL;
}

bool graphics_BitmapFont_hasGlyphs(graphics_BitmapFont const *font, char const *text) {
    uint32_t cp;
    while ((cp = utf8_scan(&text))) {
        if (!find_glyph(font, cp)) {
            return false;
        }
    }
    /* utf8_scan() also gives 0 for a byte that starts no character. */
    return text[-1] == '\0';
}

void graphics_BitmapFont_render(graphics_BitmapFont *dst, char const *text,
                                int x, int y, float r, float sx, float sy, float ox, float oy, float kx,
                                float ky) {
    graphics_Shader *shader = graphics_getShader();
    graphics_setDefaultShader();

    uint32_t g = 0;
    float posx = 0;
    float posy = 0;

    graphics_Batch_clear(dst->batches);
    while (g = utf8_scan(&text)) {
        glyph_t *map = find_glyph(dst, g);
        if (map != NULL && map->word == g) {
            if (g == '\n') {
                posx = 0;
                posy += floor(dst->glyph_height + 1.0 + 0.5);
                continue;
            }
            graphics_Batch_add(dst->batches, map->quad, posx + map->offsetx,
                               posy + map->offsety, 0, 1, 1, 0, 0, 0, 0);
            posx += dst->glyph_width;
        }
    }

    graphics_Batch_bind(dst->batches);
    graphics_Batch_draw(dst->batches, x, y, r, sx, sy, ox, oy, kx, ky);
    graphics_Batch_unbind(dst->batches);

    graphics_setShader(shader);
}

/* The bitmap equivalent of graphics_Font_printf(). Every cell is the same
 * width here, so a line's width is just its length times glyph_width -- no
 * per-glyph measurement needed. */
void graphics_BitmapFont_printf(graphics_BitmapFont *dst, char const *text,
                                int x, int y, int limit, graphics_TextAlign align,
                                float r, float sx, float sy, float ox, float oy, float kx, float ky) {
    if (!dst || !text) {
        return;
    }

    char *wrapped = NULL;
    if (graphics_BitmapFont_getWrap(dst, text, limit, &wrapped) < 0 || wrapped == NULL) {
        return;
    }

    graphics_Batch_clear(dst->batches);

    float posy = 0.0f;
    char const *at = wrapped;
    bool more = true;

    while (more) {
        char const *lineEnd = strchr(at, '\n');
        size_t lineLen = lineEnd ? (size_t) (lineEnd - at) : strlen(at);
        more = lineEnd != NULL;

        /* Count codepoints, not bytes, so a multi-byte character is one cell. */
        int glyphs = 0;
        {
            char const *p = at;
            char const *stop = at + lineLen;
            while (p < stop && utf8_scan(&p)) {
                glyphs++;
            }
        }

        float posx = 0.0f;
        if (align != graphics_TextAlign_left && limit > 0) {
            float w = (float) glyphs * dst->glyph_width;
            if (align == graphics_TextAlign_center) {
                posx = ((float) limit - w) * 0.5f;
            } else if (align == graphics_TextAlign_right) {
                posx = (float) limit - w;
            }
        }

        char const *p = at;
        char const *stop = at + lineLen;
        while (p < stop) {
            uint32_t g = utf8_scan(&p);
            if (g == 0) {
                break;
            }
            glyph_t *map = find_glyph(dst, g);
            if (map != NULL && map->word == g) {
                graphics_Batch_add(dst->batches, map->quad, posx + map->offsetx,
                                   posy + map->offsety, 0, 1, 1, 0, 0, 0, 0);
            }
            posx += dst->glyph_width;
        }

        posy += floor(dst->glyph_height + 1.0 + 0.5);
        at = lineEnd ? lineEnd + 1 : at + lineLen;
    }

    free(wrapped);

    graphics_Batch_bind(dst->batches);
    graphics_Batch_draw(dst->batches, x, y, r, sx, sy, ox, oy, kx, ky);
    graphics_Batch_unbind(dst->batches);
}

void graphics_BitmapFont_free(graphics_BitmapFont *dst) {
    graphics_Batch_free(dst->batches);
    for (size_t i = 0; i < dst->allocated_glyphs; i++) {
        free(dst->glyphs_t[i].quad);
    }
    free(dst->glyphs_t);
    image_ImageData_free(dst->data);
    graphics_Image_free(dst->image);
    free(dst->image);
    free(dst->data);
}
