/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* The spikes' gfx.h implemented over the backend.h table, so that the spike
 * scene (scene.c, unchanged) renders through clove_gfx_metal exactly as it
 * rendered through every spike. Worker A fills it in. What each call maps to:
 *
 *   gfx_init / gfx_shutdown   nothing: the harness owns init and shutdown;
 *                             gfx_adapter_bind() hands over the gfx_test.
 *   gfx_texture_new           texture_new(RGBA8, pixels), then
 *                             texture_sampler(linear ? LINEAR : NEAREST, CLAMP)
 *   gfx_canvas_new            texture_new(render_target) + target_new(no depth);
 *                             sampler LINEAR with REPEAT (canvas.c's GL default)
 *   gfx_texture_write         texture_write(rect)
 *   gfx_shader_new            shader_new(LOVE_2D, NULL, body), reflection kept
 *   gfx_shader_send           look the name up in the reflection (bsearch by
 *                             strcmp), shader_uniform(index, 1, values)
 *   gfx_shader_send_texture   the sampler's slot from the reflection,
 *                             shader_texture(slot, texture)
 *   gfx_begin_frame/end_frame begin_frame / end_frame(OFFSCREEN)
 *   gfx_set_canvas            set_target + viewport + scissor re-sent, as
 *                             shared code does (docs 5.1)
 *   gfx_clear                 clear(COLOR, rgba, 1)
 *   gfx_set_scissor           scissor(top-left rect) -- the scene already
 *                             speaks top-left for both targets
 *   gfx_set_blend             blend(): ALPHA, ADDITIVE, MULTIPLICATIVE,
 *                             REPLACE, PREMULTIPLIED
 *   gfx_set_shader            remembered; NULL = the default image shader
 *   gfx_draw                  stream_alloc the vertices (and indices, as
 *                             U32), shader_use(tex ? user or image : plain),
 *                             draw. The scene passes GL's projections: for a
 *                             canvas, ortho(0, w, 0, h); shared code gives
 *                             every target the top-down one (docs 5.2), which
 *                             is that matrix with row 1 negated -- negate it
 *                             back here, then device_projection(). The
 *                             scene's texture_rect is a mat2 (offset column,
 *                             scale column): the same four floats as the vec4.
 *   gfx_read_screen           read_pixels(SCREEN, 480x320)
 */
#include "gfx.h"
#include "../harness.h"

#include <stdlib.h>

static gfx_test *adapter_test;

void gfx_adapter_bind(gfx_test *t);
void gfx_adapter_bind(gfx_test *t) { adapter_test = t; }

static void todo(const char *what) {
    if (adapter_test && !adapter_test->todo) {
        gt_todo(adapter_test, what);
    }
}

const char *gfx_name(void) { return "metal"; }

int gfx_init(void *platform_view, int width, int height) {
    (void)platform_view;
    (void)width;
    (void)height;
    return adapter_test ? 0 : -1;
}

void gfx_shutdown(void) {}

gfx_texture *gfx_texture_new(int w, int h, const uint8_t *rgba, int linear) {
    (void)w;
    (void)h;
    (void)rgba;
    (void)linear;
    todo("spike adapter: gfx_texture_new");
    return NULL;
}

void gfx_texture_write(gfx_texture *t, int x, int y, int w, int h, const uint8_t *rgba) {
    (void)t;
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)rgba;
}

void gfx_texture_free(gfx_texture *t) { (void)t; }

gfx_texture *gfx_canvas_new(int w, int h) {
    (void)w;
    (void)h;
    todo("spike adapter: gfx_canvas_new");
    return NULL;
}

gfx_shader *gfx_shader_new(const char *effect_body, char *err, size_t errlen) {
    (void)effect_body;
    if (err && errlen > 0) {
        err[0] = '\0';
    }
    todo("spike adapter: gfx_shader_new");
    return NULL;
}

int gfx_shader_send(gfx_shader *s, const char *name, const float *v, int nfloats) {
    (void)s;
    (void)name;
    (void)v;
    (void)nfloats;
    return -1;
}

int gfx_shader_send_texture(gfx_shader *s, const char *name, gfx_texture *t) {
    (void)s;
    (void)name;
    (void)t;
    return -1;
}

void gfx_shader_free(gfx_shader *s) { (void)s; }

void gfx_begin_frame(void) {}
void gfx_set_canvas(gfx_texture *canvas) { (void)canvas; }

void gfx_clear(float r, float g, float b, float a) {
    (void)r;
    (void)g;
    (void)b;
    (void)a;
}

void gfx_set_scissor(const int *rect) { (void)rect; }
void gfx_set_blend(gfx_blend mode) { (void)mode; }
void gfx_set_shader(gfx_shader *s) { (void)s; }

void gfx_draw(gfx_prim prim, const gfx_vertex *v, int nv, const uint32_t *idx, int ni,
              gfx_texture *tex, const gfx_builtins *u) {
    (void)prim;
    (void)v;
    (void)nv;
    (void)idx;
    (void)ni;
    (void)tex;
    (void)u;
}

void gfx_end_frame(void) {}

int gfx_read_screen(uint8_t *rgba_topdown) {
    (void)rgba_topdown;
    return -1;
}
