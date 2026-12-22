#include "../include/canvas.h"
#include "../include/graphics.h"
#include "../include/vertex.h"
#include "backend/backend.h"
#include "backend/gl/gl_bridge.h" /* bridge: until 0c (the colour texture's GL name) */

#include <stddef.h>
#include <stdlib.h>

/* The colour texture: RGBA8, zeros (transparent black), linear filters, as
 * master's glTexImage2D(NULL) gave it; then the target, and the screen bound
 * after with no viewport, as master's graphics_Canvas_new() left it
 * (docs 5.14). */
bool graphics_Canvas_new(graphics_Canvas *c, int width, int height) {
    if (!clove_gfx) {
        return false;
    }
    c->gfx = clove_gfx;
    const clove_gfx_texture_desc desc = {width, height, CLOVE_GFX_FORMAT_RGBA8, false, true, NULL};
    c->color = clove_gfx->texture_new(&desc);
    c->target = c->color ? clove_gfx->target_new(c->color, false) : NULL;
    graphics_bindScreen();
    graphics_checkGLError("graphics_Canvas_new");
    if (!c->target) { /* the backend said why; the caller reports it */
        clove_gfx->texture_free(c->color);
        c->color = NULL;
        c->gfx = NULL;
        return false;
    }

    c->image.texID = clove_gfx_gl_texture_name(c->color); /* bridge: until 0c step 8 */
    /* The canvas owns the texture (gfx stays NULL: graphics_Image_free()
     * does not free it). It reads back as texture_new() made it: linear,
     * and repeating, GL's own wrap, which no setFilter() ever clamped. */
    c->image.texture = c->color;
    c->image.gfx = NULL;
    c->image.format = (int)CLOVE_GFX_FORMAT_RGBA8;
    c->image.filter = graphics_Texture_newFilter;
    c->image.wrap = (graphics_Wrap){graphics_WrapMode_repeat, graphics_WrapMode_repeat};
    c->image.width = width;
    c->image.height = height;
    c->image.texWidth = width;
    c->image.texHeight = height;
    /* A canvas is always plain pixels; graphics_Image_draw() and
     * graphics_Image_free() both look at these. */
    c->image.svg = NULL;
    c->image.vectorScale = 1.0f;
    c->image.vectorPinScale = 0.0f;
    return true;
}

/* The target before its texture; the bound canvas leaves the screen bound
 * (backend.h target_free). Freed after the graphics shut down (by a script's
 * garbage collector that runs last), there is no GL for the quad, and the
 * backend that made it frees its handles without GL (backend.h shutdown). */
void graphics_Canvas_free(graphics_Canvas *canvas) {
    const clove_gfx_backend *gfx = canvas->gfx;
    if (!gfx) {
        return;
    }
    if (clove_gfx) {
        graphics_releaseTarget(canvas->target);
    }
    gfx->target_free(canvas->target);
    gfx->texture_free(canvas->color);
    canvas->gfx = NULL;
    canvas->target = NULL;
    canvas->color = NULL;
    canvas->image.texID = 0;
    canvas->image.texture = NULL;
}

void graphics_Canvas_draw(graphics_Canvas *canvas, graphics_Quad const *quad, float x, float y,
                          float r, float sx, float sy, float ox, float oy, float kx, float ky) {
    graphics_Image_draw(&canvas->image, quad, x, y, r, sx, sy, ox, oy, kx, ky);
}

void graphics_setCanvas(graphics_Canvas *canvas) {
    if (!clove_gfx) {
        return;
    }
    if (canvas != NULL) {
        int width = canvas->image.width;
        int height = canvas->image.height;
        graphics_setTarget(canvas->target);
        graphics_setViewport(0, 0, width, height);
        graphics_setProjection2d(canvas->target, width, height);
    } else {
        int width = graphics_getWidth();
        int height = graphics_getHeight();
        graphics_bindScreen();
        graphics_setViewport(0, 0, width, height);
        graphics_setProjection2d(CLOVE_GFX_SCREEN, width, height);
    }
}

int graphics_Canvas_getWidth(graphics_Canvas const *canvas) {
    return canvas ? canvas->image.width : 0;
}

int graphics_Canvas_getHeight(graphics_Canvas const *canvas) {
    return canvas ? canvas->image.height : 0;
}

bool graphics_Canvas_readPixels(graphics_Canvas const *canvas, unsigned char *rgba) {
    if (!clove_gfx || canvas->gfx != clove_gfx) {
        return false;
    }
    const clove_gfx_rect all = {0, 0, canvas->image.width, canvas->image.height};
    return clove_gfx->read_pixels(canvas->target, &all, rgba);
}
