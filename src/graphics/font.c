/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#   Big thanks to Florian Kesseler
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

// http://freetype.sourceforge.net/freetype2/docs/reference/ft2-base_interface.html#FT_GlyphSlotRec

#define _POSIX_SOURCE
#include <string.h>
#include <math.h>
#include <stdlib.h>

#include "../include/utils.h"
#include "../include/utf8.h"
#include "../include/textwrap.h"
#include "../include/minmax.h"
#include "../include/font.h"
#include "../include/quad.h"
#include "../include/graphics.h"
#include "../include/shader.h"
#include "../include/batch.h"
#include "backend/backend.h"
#include "backend/gl/gl_bridge.h" /* bridge: until 0c step 8 (a page's GL name) */
#include "vera_ttf.c"

#include FT_GLYPH_H
#include FT_MULTIPLE_MASTERS_H
#include FT_OUTLINE_H

static const int GlyphTexturePadding = 1;
/* FreeType's 26.6 fixed point to whole pixels. */
static const int FixedPointBits = 6;
/* One, in the 16.16 fixed point of a variable font's axes. */
static const double AxisUnit = 65536.0;

/* One draw batch per glyph texture page, shared by every TTF font.
 * batchcapacity is how many batches have been created so far, batchcount how
 * many the current print uses (the current font's page count). They differ as
 * soon as fonts with different page counts take turns: the batches past
 * batchcount stay alive for the next font that needs them. */
static struct {
    FT_Library ft;
    int wordcount;
    graphics_Batch *batches;
    int batchcount;
    int batchcapacity;
} moduleData;


void graphics_font_init() {
    if (FT_Init_FreeType(&moduleData.ft)) {
        clove_error("Error, could not initialize freetype! \n");
    }
    moduleData.batchcount = 0;
    moduleData.batchcapacity = 0;
    moduleData.batches = NULL;
}

/* A new page: zeros (transparent black: the padding around each glyph is
 * never written and is sampled at the glyph's edges), linear, GL's REPEAT
 * wrap. A page after the first takes its predecessor's filter without mips
 * and with anisotropy 1, through setFilter(), as master made it. */
static void graphics_GlyphMap_newTexture(graphics_GlyphMap *map) {
    int n = map->numTextures;
    struct clove_gfx_texture **textures = realloc(map->textures, sizeof(*textures) * (n + 1));
    if (textures) {
        map->textures = textures;
    }
    graphics_Filter *filters = textures ? realloc(map->filters, sizeof(*filters) * (n + 1)) : NULL;
    if (filters) {
        map->filters = filters;
    }
    unsigned char *stale = filters ? realloc(map->mipmapsStale, (size_t)n + 1) : NULL;
    if (stale) {
        map->mipmapsStale = stale;
    }
    if (!stale) {
        clove_error("Error, could not allocate memory for new glyph texture!\n");
        return;
    }
    const clove_gfx_texture_desc desc = {
        map->textureWidth, map->textureHeight, CLOVE_GFX_FORMAT_RGBA8, false, false, NULL};
    struct clove_gfx_texture *page = clove_gfx ? clove_gfx->texture_new(&desc) : NULL;
    if (!page) {
        clove_error("Error, could not make a %dx%d glyph page!\n", map->textureWidth,
                    map->textureHeight);
        return;
    }
    map->gfx = clove_gfx;
    map->textures[n] = page;
    map->filters[n] = graphics_Texture_newFilter;
    map->mipmapsStale[n] = 0;
    if (n > 0) {
        graphics_Filter filter = map->filters[n - 1];
        filter.mipmapMode = graphics_FilterMode_none;
        filter.maxAnisotropy = 1.0f;
        graphics_Wrap wrap;
        graphics_Texture_setFilter(page, &filter, &map->filters[n], &wrap);
    }
    ++map->numTextures;
    graphics_checkGLError("glyph page");
}

static graphics_Glyph const *graphics_Font_findGlyph(graphics_Font *font, unsigned unicode) {
    // only 256
    unsigned idx = unicode & 0xFF;
    graphics_GlyphSet *set = &font->glyphs.glyphs[idx];

    // Do we already have the glyph?
    int i = 0;
    for (; i < set->numGlyphs; ++i) {
        graphics_Glyph const *glyph = &set->glyphs[i];
        // The list is sorted, break early if possible
        if (glyph->code > unicode) {
            break;
        }
        if (glyph->code == unicode) {
            return glyph;
        }
    }

    // Not found -> insert before last checked position
    if (i > 0) {
        --i;
    }

    // Allocate new glyphs, copy old glyphs over and make space for the new one in the
    // right position (leave space at insert point)
    graphics_Glyph *newGlyphs = malloc(sizeof(graphics_Glyph) * (set->numGlyphs + 1));
    memcpy(newGlyphs, set->glyphs, i * sizeof(graphics_Glyph));
    memcpy(newGlyphs + i + 1, set->glyphs + i, (set->numGlyphs - i) * sizeof(graphics_Glyph));
    free((void *) set->glyphs);
    set->glyphs = newGlyphs;
    ++set->numGlyphs;

    // The storage for the new glyph data has been prepared in the last step,
    // we can just use it.
    graphics_Glyph *newGlyph = newGlyphs + i;

    // Load and render the glyph at the desired size
    unsigned index = FT_Get_Char_Index(font->face, unicode);
    FT_Load_Glyph(font->face, index, FT_LOAD_DEFAULT);
    FT_Glyph g;
    FT_Get_Glyph(font->face->glyph, &g);
    FT_Glyph_To_Bitmap(&g, FT_RENDER_MODE_NORMAL, 0, 1);
    FT_BitmapGlyph fg = (FT_BitmapGlyph) g;
    FT_Bitmap b = fg->bitmap;

    uint8_t *buf = malloc(4 * b.rows * b.width);
    uint8_t *row = b.buffer;
    for (unsigned int rowIndex = 0; rowIndex < b.rows; ++rowIndex) {
        for (unsigned int c = 0; c < b.width; ++c) {
            size_t p = 4 * (rowIndex * (size_t) b.width + c);
            buf[p + 0] = 255; // R
            buf[p + 1] = 255; // G
            buf[p + 2] = 255; // B
            buf[p + 3] = row[c]; // A (glyph coverage)
        }
        row += b.pitch;
    }

    // Is the current row in the texture too full for the glyph?
    if (font->glyphs.currentX + GlyphTexturePadding + b.width > font->glyphs.textureWidth) {
        font->glyphs.currentX = GlyphTexturePadding;
        font->glyphs.currentY += font->glyphs.currentRowHeight;
        font->glyphs.currentRowHeight = GlyphTexturePadding;
    }

    // A full page: a new one, and the cursor at its start. When no page could
    // be made the glyph gets none and the cursor stays: it must not overwrite
    // the glyphs of the last page.
    bool noPage = font->glyphs.numTextures == 0;
    if (font->glyphs.currentY + GlyphTexturePadding + b.rows > font->glyphs.textureHeight) {
        int pages = font->glyphs.numTextures;
        graphics_GlyphMap_newTexture(&font->glyphs);
        noPage = font->glyphs.numTextures == pages;
        if (!noPage) {
            font->glyphs.currentX = GlyphTexturePadding;
            font->glyphs.currentY = GlyphTexturePadding;
            font->glyphs.currentRowHeight = GlyphTexturePadding;
        }
    }

    // Upload the glyph into the current page. An empty glyph (a space) has
    // no pixels; a page with a mip filter builds its chain again before the
    // next draw (loadGlyphs()).
    int page = noPage ? -1 : font->glyphs.numTextures - 1;
    if (page >= 0 && b.width > 0 && b.rows > 0 && buf && clove_gfx &&
        font->glyphs.gfx == clove_gfx) {
        const clove_gfx_rect rect = {font->glyphs.currentX, font->glyphs.currentY, (int)b.width,
                                     (int)b.rows};
        clove_gfx->texture_write(font->glyphs.textures[page], &rect, buf);
        font->glyphs.mipmapsStale[page] =
            font->glyphs.filters[page].mipmapMode != graphics_FilterMode_none;
    }

    // Store geometric information for the glyph
    newGlyph->code = unicode;
    newGlyph->bearingX = font->face->glyph->metrics.horiBearingX >> 6;
    newGlyph->bearingY = font->face->glyph->metrics.horiBearingY >> 6;
    newGlyph->advance = font->face->glyph->metrics.horiAdvance >> 6;
    newGlyph->textureIdx = page;
    newGlyph->textureCoords.x = (float) font->glyphs.currentX / (float) font->glyphs.textureWidth;
    newGlyph->textureCoords.y = (float) font->glyphs.currentY / (float) font->glyphs.textureHeight;
    newGlyph->textureCoords.w = (float) b.width / (float) font->glyphs.textureWidth;
    newGlyph->textureCoords.h = (float) b.rows / (float) font->glyphs.textureHeight;

    // Advance to render position for next glyph
    if (!noPage) {
        font->glyphs.currentX += b.width + GlyphTexturePadding;
        font->glyphs.currentRowHeight =
            max(font->glyphs.currentRowHeight, b.rows + GlyphTexturePadding);
    }

    CLOVE_SAFE_FREE(buf);
    FT_Done_Glyph(g);

    return newGlyph;
}

static int const DEFAULT_TEXTURE_WIDTH = 128;
static int const DEFAULT_TEXTURE_HEIGHT = 128;

/* Put a variable font at the wanted place on its axes. False if the font
 * stays as it is: it has no axes, or none of the wanted ones. To be called
 * once per face: FreeType adds the metrics' changes to the face's own. */
static bool setAxes(FT_Face face, graphics_FontAxis const *axes, int count) {
    FT_MM_Var *font = NULL;
    if (count <= 0 || FT_Get_MM_Var(face, &font) != 0) {
        return false;
    }
    bool wanted = false;
    FT_Fixed *coords = malloc(sizeof(*coords) * (font->num_axis > 0 ? font->num_axis : 1));
    for (FT_UInt i = 0; coords && i < font->num_axis; i++) {
        FT_Var_Axis const *axis = &font->axis[i];
        coords[i] = axis->def;
        for (int k = 0; k < count; k++) {
            if (axes[k].tag == axis->tag) {
                double value = axes[k].value * AxisUnit;
                value = value > (double)axis->minimum ? value : (double)axis->minimum;
                coords[i] = value < (double)axis->maximum ? (FT_Fixed)value : axis->maximum;
                wanted = true;
            }
        }
    }
    wanted = wanted && FT_Set_Var_Design_Coordinates(face, font->num_axis, coords) == 0;
    free(coords);
    FT_Done_MM_Var(moduleData.ft, font);
    return wanted;
}

/* The longer side of the face's biggest glyph, in pixels. The bounding box in
 * the file is that of the default instance: a heavier or wider one can draw
 * past it, so its glyphs are measured. */
static long biggestGlyph(FT_Face face) {
    const FT_Pos partPixel = (1 << FixedPointBits) - 1;
    FT_Pos biggest = 0;
    for (FT_Long i = 0; i < face->num_glyphs; i++) {
        if (FT_Load_Glyph(face, (FT_UInt)i, FT_LOAD_NO_BITMAP) != 0 ||
            face->glyph->format != FT_GLYPH_FORMAT_OUTLINE) {
            continue;
        }
        FT_BBox box;
        FT_Outline_Get_CBox(&face->glyph->outline, &box);
        biggest = max(biggest, max(box.xMax - box.xMin, box.yMax - box.yMin));
    }
    return ((biggest + partPixel) >> FixedPointBits) + 2;
}

int graphics_Font_new(graphics_Font *dst, char const *filename, int ptsize) {
    return graphics_Font_newWithAxes(dst, filename, ptsize, NULL, 0);
}

int graphics_Font_newWithAxes(graphics_Font *dst, char const *filename, int ptsize,
                              graphics_FontAxis const *axes, int count) {
    int error;
    if (filename) {
        error = FT_New_Face(moduleData.ft, filename, 0, &dst->face);
    } else {
        error = FT_New_Memory_Face(moduleData.ft, defaultFontData, defaultFontSize, 0, &dst->face);
    }
    if (error != 0) {
        if (error == FT_Err_Unknown_File_Format) {
            clove_error("Error, unknown font format: %s\n", filename);
            return error;
        }
        clove_error("Error, the font file: %s, could not be opened or read\n", filename);
        return error;
    }

    /* Before the size: the size's metrics are made from the face's. */
    bool varied = setAxes(dst->face, axes, count);
    FT_Set_Pixel_Sizes(dst->face, 0, ptsize);
    dst->ptsize = ptsize;

    memset(&dst->glyphs, 0, sizeof(graphics_GlyphMap));

    dst->glyphs.textureWidth = DEFAULT_TEXTURE_WIDTH;
    dst->glyphs.textureHeight = DEFAULT_TEXTURE_HEIGHT;

    /* A page has to hold the biggest glyph the face draws at this size (its
     * bounding box, scaled), or glTexSubImage2D refuses that glyph
     * (GL_INVALID_VALUE) and it never appears: at 128 x 128 that happened
     * from about 90 px up -- 30 points on a 3x phone. Pages grow in powers of
     * two from 128, so smaller fonts keep the size they always had. */
    {
        FT_Size_Metrics const *m = &dst->face->size->metrics;
        long w =
            (FT_MulFix(dst->face->bbox.xMax - dst->face->bbox.xMin, m->x_scale) >> FixedPointBits) +
            2;
        long h =
            (FT_MulFix(dst->face->bbox.yMax - dst->face->bbox.yMin, m->y_scale) >> FixedPointBits) +
            2;
        long glyph = w > h ? w : h;
        if (varied) {
            long measured = biggestGlyph(dst->face);
            glyph = max(glyph, measured);
        }
        long need = glyph + 2 * GlyphTexturePadding;
        int maxSize = 0;
        if (clove_gfx) {
            clove_gfx_caps caps;
            clove_gfx->caps(&caps);
            maxSize = caps.max_texture_size;
        }
        while (dst->glyphs.textureWidth < need && dst->glyphs.textureWidth * 2 <= maxSize) {
            dst->glyphs.textureWidth *= 2;
            dst->glyphs.textureHeight *= 2;
        }
    }

    // create a new texture with no data in it.
    graphics_GlyphMap_newTexture(&dst->glyphs);

    dst->height = dst->face->size->metrics.height >> 6;
    //The ascender is the vertical distance from the horizontal baseline to the highest ‘character’ coordinate in a font face.
    dst->ascent = dst->face->size->metrics.ascender >> 6;
    //The descender is the vertical distance from the horizontal baseline to the lowest ‘character’ coordinate in a font face.
    dst->descent = dst->face->size->metrics.descender >> 6;
    dst->lineHeight = 1.0f;

    return 0;
}

static int font_advance(void *ctx, uint32_t codepoint) {
    graphics_Glyph const *g = graphics_Font_findGlyph((graphics_Font *) ctx, codepoint);
    return g ? g->advance : 0;
}

int graphics_Font_getWrap(graphics_Font *font, char const *line, int wraplimit, char **wrappedtext) {
    return graphics_wrapText(line, wraplimit, font_advance, font, wrappedtext);
}

/* Load every glyph `text` uses. Loading one can open a new texture page, and a
 * page needs a batch, so this has to happen before prepareBatches() counts the
 * pages -- not while the glyphs are being added to the batches. */
static void loadGlyphs(graphics_Font *font, char const *text) {
    uint32_t cp;
    while ((cp = utf8_scan(&text))) {
        graphics_Font_findGlyph(font, cp);
    }
    /* A page that got glyphs since its mip chain was built builds it again
     * (master left the chain as it was: the new glyphs sampled stale levels;
     * docs 5.14). */
    graphics_GlyphMap *map = &font->glyphs;
    for (int i = 0; i < map->numTextures; i++) {
        if (map->mipmapsStale[i] && map->gfx == clove_gfx) {
            graphics_Texture_refreshMipmaps(map->textures[i], &map->filters[i]);
        }
        map->mipmapsStale[i] = 0;
    }
}

/* Ready one empty batch per page of `font`, each with room for `chars` quads.
 * Batches are created once and reused afterwards, whichever font asks; one is
 * only reallocated when a longer text than it can hold comes along. Returns
 * false if memory ran out, and then nothing may be drawn. */
static bool prepareBatches(graphics_Font *font, size_t chars) {
    int pages = font->glyphs.numTextures;
    int quads = chars > 0 ? (int) chars : 1;

    if (pages > moduleData.batchcapacity) {
        graphics_Batch *newData = realloc(moduleData.batches, pages * sizeof(graphics_Batch));
        if (!newData) {
            clove_error("Error reallocating memory for font batches!\n");
            return false;
        }
        moduleData.batches = newData;
        for (int i = moduleData.batchcapacity; i < pages; ++i) {
            /* Only texID/width/height are filled in (below), so the rest (the
             * vector-art fields among them) has to start out zeroed. */
            graphics_Image *img = calloc(1, sizeof(graphics_Image));
            if (!img) {
                clove_error("Error allocating memory for a font batch!\n");
                return false;
            }
            graphics_Batch_new(&moduleData.batches[i], img, quads, graphics_BatchUsage_stream);
            moduleData.batchcapacity = i + 1;
        }
    }

    for (int i = 0; i < pages; ++i) {
        graphics_Batch *batch = &moduleData.batches[i];
        graphics_Batch_bind(batch);
        if (batch->maxCount < quads) {
            graphics_Batch_changeBufferSize(batch, max(quads, 2 * batch->maxCount));
        } else {
            graphics_Batch_clear(batch);
        }
        graphics_Image *img = (graphics_Image *) batch->texture;
        img->texture = font->glyphs.textures[i];
        img->texID = clove_gfx_gl_texture_name(font->glyphs.textures[i]); /* bridge: until 0c */
        img->width = font->glyphs.textureWidth;
        img->height = font->glyphs.textureHeight;
    }

    moduleData.batchcount = pages;
    return true;
}

void graphics_Font_render(graphics_Font *font, char const *text, int px, int py, float r, float sx, float sy, float ox,
                          float oy, float kx, float ky) {
    loadGlyphs(font, text);
    if (!prepareBatches(font, strlen(text))) {
        return;
    }
    uint32_t cp;
    float x = 0;
    float y = font->ascent;
    while ((cp = utf8_scan(&text))) {
        // This will create the glyph if required
        graphics_Glyph const *glyph = graphics_Font_findGlyph(font, cp);

        if (cp == '\n') {
            x = 0;
            y += floor(font->height * font->lineHeight + 0.5f);
            continue;
        }

        /* A glyph without a page draws nothing. */
        if (glyph->textureIdx >= 0) {
            graphics_Batch_add(&moduleData.batches[glyph->textureIdx], &glyph->textureCoords,
                               x + glyph->bearingX, y - glyph->bearingY, 0, 1, 1, 0, 0, 0, 0);
        }

        x += glyph->advance;
    }

    for (int i = 0; i < moduleData.batchcount; ++i) {
        graphics_Batch_unbind(&moduleData.batches[i]);
        graphics_Batch_draw(&moduleData.batches[i], px, py, r, sx, sy, ox, oy, kx, ky);
    }
}


/* Wrapped, aligned text -- LOVE's love.graphics.printf.
 *
 * This was a `//TODO make me` stub: it was declared, called nothing, and drew
 * nothing. It wraps with graphics_Font_getWrap() and then places each line
 * itself, because alignment needs the width of every line separately and
 * render() only knows how to lay out one block from the top left.
 *
 * All of the lines go into the same batches, so the whole paragraph is still
 * one draw call per glyph texture, the same as render(). */
void graphics_Font_printf(graphics_Font *font, char const *text, int px, int py, int limit, graphics_TextAlign align,
                          float r, float sx, float sy, float ox, float oy, float kx, float ky) {
    if (!font || !text) {
        return;
    }

    char *wrapped = NULL;
    if (graphics_Font_getWrap(font, text, limit, &wrapped) < 0 || wrapped == NULL) {
        return;
    }

    loadGlyphs(font, wrapped);
    if (!prepareBatches(font, strlen(wrapped))) {
        free(wrapped);
        return;
    }

    float lineStep = floorf(font->height * font->lineHeight + 0.5f);
    float y = (float) font->ascent;

    char const *at = wrapped;
    bool more = true;

    while (more) {
        char const *lineEnd = strchr(at, '\n');
        size_t lineLen = lineEnd ? (size_t) (lineEnd - at) : strlen(at);
        more = lineEnd != NULL;

        /* getWidth() wants a terminated string, and the line is a slice of a
         * longer one, so it gets its own copy for the measurement. */
        char *line = malloc(lineLen + 1);
        if (!line) {
            break;
        }
        memcpy(line, at, lineLen);
        line[lineLen] = '\0';

        float x = 0.0f;
        if (align != graphics_TextAlign_left && limit > 0) {
            float w = (float) graphics_Font_getWidth(font, line);
            if (align == graphics_TextAlign_center) {
                x = ((float) limit - w) * 0.5f;
            } else if (align == graphics_TextAlign_right) {
                x = (float) limit - w;
            }
            /* "justify" spaces a line out to the full width, which needs a
             * per-space stretch rather than an offset; until that exists it
             * behaves as left, which is what LOVE falls back to for the last
             * line of a paragraph anyway. */
        }

        char const *p = line;
        uint32_t cp;
        while ((cp = utf8_scan(&p))) {
            graphics_Glyph const *glyph = graphics_Font_findGlyph(font, cp);
            /* A glyph without a page draws nothing. */
            if (glyph->textureIdx >= 0) {
                graphics_Batch_add(&moduleData.batches[glyph->textureIdx], &glyph->textureCoords,
                                   x + glyph->bearingX, y - glyph->bearingY, 0, 1, 1, 0, 0, 0, 0);
            }
            x += glyph->advance;
        }

        free(line);

        y += lineStep;
        at = lineEnd ? lineEnd + 1 : at + lineLen;
    }

    free(wrapped);

    for (int i = 0; i < moduleData.batchcount; ++i) {
        graphics_Batch_unbind(&moduleData.batches[i]);
        graphics_Batch_draw(&moduleData.batches[i], px, py, r, sx, sy, ox, oy, kx, ky);
    }
}

int graphics_Font_getAscent(graphics_Font const *font) {
    return font->ascent;
}

int graphics_Font_getDescent(graphics_Font const *font) {
    return font->descent;
}

int graphics_Font_getBaseline(graphics_Font const *font) {
    return (int) floor(font->height / 1.25f + 0.5f);
}

int graphics_Font_getHeight(graphics_Font const *font) {
    return font->height;
}

bool graphics_Font_hasGlyphs(graphics_Font const *font, char const *text) {
    uint32_t cp;
    while ((cp = utf8_scan(&text))) {
        if (cp != '\n' && FT_Get_Char_Index(font->face, cp) == 0) {
            return false;
        }
    }
    /* utf8_scan() also gives 0 for a byte that starts no character. */
    return text[-1] == '\0';
}

int graphics_Font_getWidth(graphics_Font *font, char const *line) {
    uint32_t uni;
    int width = 0;
    while ((uni = utf8_scan(&line))) {
        graphics_Glyph const *g = graphics_Font_findGlyph(font, uni);
        width += g->advance;
    }
    return width;
}

void graphics_Font_setFilter(graphics_Font *font, graphics_Filter const *filter) {
    graphics_GlyphMap *map = &font->glyphs;
    for (int i = 0; i < map->numTextures; i++) {
        graphics_Wrap wrap;
        graphics_Texture_setFilter(map->gfx == clove_gfx ? map->textures[i] : NULL, filter,
                                   &map->filters[i], &wrap);
        map->mipmapsStale[i] = 0;
    }
}

/* Page 0's, as master read it back. */
void graphics_Font_getFilter(graphics_Font *font, graphics_Filter *filter) {
    *filter = font->glyphs.numTextures > 0 ? font->glyphs.filters[0] : graphics_Texture_newFilter;
}

/* The pages go back to the backend that made them, which frees them without
 * GL after a shutdown (backend.h). */
void graphics_GlyphMap_free(graphics_GlyphMap *map) {
    for (int i = 0; i < map->numTextures && map->gfx; i++) {
        map->gfx->texture_free(map->textures[i]);
    }
    map->numTextures = 0;
    map->gfx = NULL;
    CLOVE_SAFE_FREE(map->textures);
    CLOVE_SAFE_FREE(map->filters);
    CLOVE_SAFE_FREE(map->mipmapsStale);
}

void graphics_Font_free(graphics_Font *obj) {
    FT_Done_Face(obj->face);
    graphics_GlyphMap_free(&obj->glyphs);
}
