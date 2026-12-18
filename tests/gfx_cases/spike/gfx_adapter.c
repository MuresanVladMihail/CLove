/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* The spikes' gfx.h implemented over the backend.h table, so that the spike
 * scene (scene.c) renders through the backend under test exactly as it rendered
 * through every spike. What each call maps to:
 *
 *   gfx_init / gfx_shutdown   nothing: the harness owns init and shutdown;
 *                             gfx_adapter_bind() hands over the gfx_test,
 *                             whose plain and image shaders draw shapes and
 *                             images without a user shader.
 *   gfx_texture_new           texture_new(RGBA8, pixels), then
 *                             texture_sampler(linear ? LINEAR : NEAREST, CLAMP)
 *   gfx_canvas_new            texture_new(render_target) + target_new(no depth);
 *                             sampler LINEAR with REPEAT (canvas.c's GL default)
 *   gfx_texture_write         texture_write(rect)
 *   gfx_shader_new            shader_new(LOVE_2D, NULL, body), reflection kept
 *   gfx_shader_send           the name looked up in the reflection (bsearch
 *                             by strcmp), shader_uniform(index, 1, values)
 *   gfx_shader_send_texture   the sampler's slot from the reflection,
 *                             shader_texture(slot, texture)
 *   gfx_begin_frame/end_frame begin_frame / end_frame(OFFSCREEN)
 *   gfx_set_canvas            set_target + viewport + scissor re-sent, as
 *                             shared code does (docs 5.1)
 *   gfx_clear                 clear(COLOR, rgba, 1)
 *   gfx_set_scissor           scissor(top-left rect): the scene already
 *                             speaks top-left for both targets
 *   gfx_set_blend             blend(): ALPHA, ADDITIVE, MULTIPLICATIVE,
 *                             REPLACE, PREMULTIPLIED
 *   gfx_set_shader            remembered; NULL = the default image shader
 *   gfx_draw                  stream_alloc the vertices (and indices, as
 *                             U32), shader_use(tex ? user or image : plain),
 *                             draw. The scene passes GL's projections: for a
 *                             canvas, ortho(0, w, 0, h); shared code gives
 *                             every target the top-down one (docs 5.2), which
 *                             is that matrix with row 1 negated -- negated
 *                             back here, then device_projection(). The
 *                             scene's texture_rect is a mat2 (offset column,
 *                             scale column): the same four floats as the vec4.
 *   gfx_read_screen           read_pixels(SCREEN, 480x320)
 */
#include "gfx.h"
#include "../harness.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void gfx_adapter_bind(gfx_test *t);

struct gfx_texture {
    clove_gfx_texture *texture;
    clove_gfx_target *target; /* a canvas's; NULL for an image */
    int w;
    int h;
};

struct gfx_shader {
    clove_gfx_shader *shader;
    clove_gfx_reflection reflection;
};

/* A 4x4 matrix's rows and columns; row 1 holds y. */
enum { MAT_SIDE = 4, MAT_ROW_Y = 1 };

static struct {
    gfx_test *test;
    gfx_shader *user;    /* gfx_set_shader's, or NULL */
    gfx_texture *canvas; /* the bound canvas, or NULL for the screen */
    bool scissor_on;
    clove_gfx_rect scissor;
} adapter;

void gfx_adapter_bind(gfx_test *t) {
    memset(&adapter, 0, sizeof adapter);
    adapter.test = t;
}

static const clove_gfx_backend *gfx(void) { return adapter.test->gfx; }

const char *gfx_name(void) { return gt_backend_in_use->name; }

int gfx_init(void *platform_view, int width, int height) {
    (void)platform_view;
    (void)width;
    (void)height;
    return adapter.test ? 0 : -1;
}

void gfx_shutdown(void) {}

/* ---- textures --------------------------------------------------------------- */

static gfx_texture *texture_make(int w, int h, const uint8_t *rgba, bool canvas,
                                 const clove_gfx_sampler *sampler) {
    clove_gfx_texture_desc desc = {w, h, CLOVE_GFX_FORMAT_RGBA8, false, canvas, rgba};
    gfx_texture *t = calloc(1, sizeof *t);
    if (!t) {
        return NULL;
    }
    t->w = w;
    t->h = h;
    t->texture = gfx()->texture_new(&desc);
    t->target = t->texture && canvas ? gfx()->target_new(t->texture, false) : NULL;
    if (!t->texture || (canvas && !t->target)) {
        gfx_texture_free(t);
        return NULL;
    }
    gfx()->texture_sampler(t->texture, sampler);
    return t;
}

gfx_texture *gfx_texture_new(int w, int h, const uint8_t *rgba, int linear) {
    clove_gfx_filter filter = linear ? CLOVE_GFX_FILTER_LINEAR : CLOVE_GFX_FILTER_NEAREST;
    clove_gfx_sampler sampler = {
        filter, filter, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_CLAMP, CLOVE_GFX_WRAP_CLAMP, 1.0f, 0};
    return texture_make(w, h, rgba, false, &sampler);
}

/* canvas.c sets only the filter, so GL's default wrap (REPEAT) applies. */
gfx_texture *gfx_canvas_new(int w, int h) {
    clove_gfx_sampler sampler = {CLOVE_GFX_FILTER_LINEAR,
                                 CLOVE_GFX_FILTER_LINEAR,
                                 CLOVE_GFX_MIP_NONE,
                                 CLOVE_GFX_WRAP_REPEAT,
                                 CLOVE_GFX_WRAP_REPEAT,
                                 1.0f,
                                 0};
    return texture_make(w, h, NULL, true, &sampler);
}

void gfx_texture_write(gfx_texture *t, int x, int y, int w, int h, const uint8_t *rgba) {
    clove_gfx_rect rect = {x, y, w, h};
    if (t && rgba) {
        gfx()->texture_write(t->texture, &rect, rgba);
    }
}

void gfx_texture_free(gfx_texture *t) {
    if (!t) {
        return;
    }
    if (adapter.canvas == t) {
        gfx_set_canvas(NULL);
    }
    gfx()->target_free(t->target);
    gfx()->texture_free(t->texture);
    free(t);
}

/* ---- shaders ------------------------------------------------------------------- */

gfx_shader *gfx_shader_new(const char *effect_body, char *err, size_t errlen) {
    clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_LOVE_2D, NULL, effect_body, NULL};
    clove_gfx_shader_result result = {CLOVE_GFX_SHADER_OK, NULL, NULL, NULL};
    gfx_shader *s = calloc(1, sizeof *s);
    if (s) {
        s->shader = gfx()->shader_new(&desc, &s->reflection, &result);
    }
    if (err && errlen > 0) {
        snprintf(err, errlen, "%s", gt_result_log(&result, (s ? "" : "out of memory")));
    }
    gt_result_free(&result);
    if (s && !s->shader) {
        free(s);
        s = NULL;
    }
    return s;
}

static int uniform_compare(const void *key, const void *member) {
    return strcmp((const char *)key, ((const clove_gfx_uniform *)member)->name);
}

static const clove_gfx_uniform *uniform_find(const gfx_shader *s, const char *name) {
    if (!s || !name || !s->reflection.uniforms) {
        return NULL;
    }
    return bsearch(name, s->reflection.uniforms, (size_t)s->reflection.count,
                   sizeof(clove_gfx_uniform), uniform_compare);
}

int gfx_shader_send(gfx_shader *s, const char *name, const float *v, int nfloats) {
    const clove_gfx_uniform *u = uniform_find(s, name);
    if (!u || !v || nfloats < 1) {
        return -1;
    }
    gfx()->shader_uniform(s->shader, (int)(u - s->reflection.uniforms), 0, 1, v);
    return 0;
}

int gfx_shader_send_texture(gfx_shader *s, const char *name, gfx_texture *t) {
    const clove_gfx_uniform *u = uniform_find(s, name);
    if (!u || u->slot < 1) {
        return -1;
    }
    gfx()->shader_texture(s->shader, u->slot, t ? t->texture : NULL);
    return 0;
}

void gfx_shader_free(gfx_shader *s) {
    if (!s) {
        return;
    }
    if (adapter.user == s) {
        adapter.user = NULL;
    }
    gfx()->shader_free(s->shader);
    free(s);
}

/* ---- frame and state ------------------------------------------------------------ */

/* Binds the canvas (or the screen) as shared code does: target, viewport,
 * the scissor re-sent. */
static void bind(gfx_texture *canvas) {
    clove_gfx_rect all = {0, 0, canvas ? canvas->w : GFX_W, canvas ? canvas->h : GFX_H};
    adapter.canvas = canvas;
    gfx()->set_target(canvas ? canvas->target : CLOVE_GFX_SCREEN);
    gfx()->viewport(&all);
    gfx()->scissor(adapter.scissor_on ? &adapter.scissor : NULL);
}

void gfx_begin_frame(void) {
    gfx()->begin_frame();
    bind(adapter.canvas);
}

void gfx_set_canvas(gfx_texture *canvas) { bind(canvas); }

void gfx_clear(float r, float g, float b, float a) {
    const float rgba[GT_RGBA] = {r, g, b, a};
    gfx()->clear(CLOVE_GFX_CLEAR_COLOR, rgba, 1.0f);
}

void gfx_set_scissor(const int *rect) {
    enum { X, Y, W, H };
    adapter.scissor_on = rect != NULL;
    if (rect) {
        adapter.scissor = (clove_gfx_rect){rect[X], rect[Y], rect[W], rect[H]};
    }
    gfx()->scissor(rect ? &adapter.scissor : NULL);
}

void gfx_set_blend(gfx_blend mode) {
    static const clove_gfx_blend modes[] = {
        [GFX_BLEND_ALPHA] = CLOVE_GFX_BLEND_ALPHA,
        [GFX_BLEND_ADDITIVE] = CLOVE_GFX_BLEND_ADDITIVE,
        [GFX_BLEND_MULTIPLY] = CLOVE_GFX_BLEND_MULTIPLICATIVE,
        [GFX_BLEND_REPLACE] = CLOVE_GFX_BLEND_REPLACE,
        [GFX_BLEND_PREMULTIPLIED] = CLOVE_GFX_BLEND_PREMULTIPLIED,
    };
    gfx()->blend(modes[mode]);
}

void gfx_set_shader(gfx_shader *s) { adapter.user = s; }

/* ---- draw -------------------------------------------------------------------------- */

/* The scene's built-ins as the backend takes them: the canvas projection made
 * top-down (row 1 negated back), then device_projection(). */
static void builtins(const gfx_builtins *u, clove_gfx_builtins *b) {
    float projection[GT_MAT4];
    memcpy(projection, u->projection, sizeof projection);
    for (int col = 0; adapter.canvas && col < MAT_SIDE; col++) {
        projection[col * MAT_SIDE + MAT_ROW_Y] = -projection[col * MAT_SIDE + MAT_ROW_Y];
    }
    memset(b, 0, sizeof *b);
    gfx()->device_projection(projection, adapter.canvas ? adapter.canvas->target : NULL,
                             b->projection);
    memcpy(b->view, u->view, sizeof b->view);
    memcpy(b->model, u->model, sizeof b->model);
    memcpy(b->texture_rect, u->texture_rect, sizeof b->texture_rect);
    memcpy(b->size, u->size, sizeof b->size);
    memcpy(b->color, u->color, sizeof b->color);
}

/* Copies bytes into this frame's stream memory; false when there is none. */
static bool stream(clove_gfx_buffer_kind kind, const void *data, size_t bytes,
                   clove_gfx_buffer **buffer, size_t *offset) {
    void *memory = gfx()->stream_alloc(kind, bytes, buffer, offset);
    if (memory) {
        memcpy(memory, data, bytes);
    }
    return memory != NULL;
}

void gfx_draw(gfx_prim prim, const gfx_vertex *v, int nv, const uint32_t *idx, int ni,
              gfx_texture *tex, const gfx_builtins *u) {
    static const clove_gfx_primitive primitives[] = {
        [GFX_TRIANGLES] = CLOVE_GFX_TRIANGLES,
        [GFX_TRIANGLE_STRIP] = CLOVE_GFX_TRIANGLE_STRIP,
        [GFX_LINE_STRIP] = CLOVE_GFX_LINE_STRIP,
        [GFX_POINTS] = CLOVE_GFX_POINTS,
    };
    clove_gfx_draw draw = {0};
    clove_gfx_builtins b;
    bool indexed = idx && ni > 0;
    if (!v || nv <= 0 || !u ||
        !stream(CLOVE_GFX_BUFFER_VERTEX, v, sizeof *v * (size_t)nv, &draw.vertex_buffer,
                &draw.vertex_offset) ||
        (indexed && !stream(CLOVE_GFX_BUFFER_INDEX, idx, sizeof *idx * (size_t)ni,
                            &draw.index_buffer, &draw.index_offset))) {
        return;
    }
    builtins(u, &b);
    draw.primitive = primitives[prim];
    draw.layout = CLOVE_GFX_LAYOUT_2D;
    draw.index_type = indexed ? CLOVE_GFX_INDEX_U32 : CLOVE_GFX_INDEX_NONE;
    draw.count = (uint32_t)(indexed ? ni : nv);
    draw.texture = tex ? tex->texture : NULL;
    draw.builtins = &b;
    draw.line_width = 1.0f;
    gfx()->shader_use(!tex           ? adapter.test->plain
                      : adapter.user ? adapter.user->shader
                                     : adapter.test->image);
    gfx()->draw(&draw);
}

void gfx_end_frame(void) { gfx()->end_frame(CLOVE_GFX_OFFSCREEN); }

int gfx_read_screen(uint8_t *rgba_topdown) {
    clove_gfx_rect all = {0, 0, GFX_W, GFX_H};
    return rgba_topdown && gfx()->read_pixels(CLOVE_GFX_SCREEN, &all, rgba_topdown) ? 0 : -1;
}
