/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* Resource cases (area B: Metal's sections 5-6, GL's sections 6-7): buffers
 * and the ring, stream_alloc, texture writes in GL order, formats, mipmaps,
 * samplers and deferred frees. Every case checks the pixels, and where the
 * backend has counters those of the path it means to take (writes.*,
 * buffer_renames, ...). */
#include "harness.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- shared helpers --------------------------------------------------------- */

/* Vertices of a quad drawn as a triangle strip. */
enum { QUAD = 4 };
static const float UNIT[QUAD][2] = {{0, 0}, {1.0f, 0}, {0, 1.0f}, {1.0f, 1.0f}};

/* The model matrix's translation, and textureRect's scale. */
enum { MODEL_TX = 12, MODEL_TY = 13, RECT_SCALE_U = 2 };

/* Room for one check's text; the alpha channel. */
enum { LINE = 128, ALPHA_INDEX = 3 };

static const float BLACK[GT_RGBA] = {0, 0, 0, 1.0f};
static const float WHITE[GT_RGBA] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float RED[GT_RGBA] = {1.0f, 0, 0, 1.0f};
static const float GREEN[GT_RGBA] = {0, 1.0f, 0, 1.0f};
static const float BLUE[GT_RGBA] = {0, 0, 1.0f, 1.0f};
static const float YELLOW[GT_RGBA] = {1.0f, 1.0f, 0, 1.0f};
static const float MAGENTA[GT_RGBA] = {1.0f, 0, 1.0f, 1.0f};

static const unsigned char TEXEL_BLACK[GT_RGBA] = {0, 0, 0, 255};
static const unsigned char TEXEL_WHITE[GT_RGBA] = {255, 255, 255, 255};
static const unsigned char TEXEL_RED[GT_RGBA] = {255, 0, 0, 255};
static const unsigned char TEXEL_BLUE[GT_RGBA] = {0, 0, 255, 255};

/* The quad (x, y, w, h) with uv 0..1 and one colour. */
static void quad(clove_gfx_vertex_2d v[QUAD], float x, float y, float w, float h,
                 const float rgba[GT_RGBA]) {
    for (int i = 0; i < QUAD; i++) {
        v[i].pos[0] = x + UNIT[i][0] * w;
        v[i].pos[1] = y + UNIT[i][1] * h;
        v[i].uv[0] = UNIT[i][0];
        v[i].uv[1] = UNIT[i][1];
        memcpy(v[i].color, rgba, sizeof v[i].color);
    }
}

/* Begins a frame with `target` bound (w x h) and cleared to black. */
static void frame_begin(gfx_test *t, clove_gfx_target *target, int w, int h) {
    t->gfx->begin_frame();
    gt_bind(t, target, w, h);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, BLACK, 1.0f);
}

/* Ends the frame offscreen and reads all of the screen. */
static bool frame_read(gfx_test *t) {
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    return gt_read(t, CLOVE_GFX_SCREEN, t->width, t->height);
}

/* Built-ins for the bound target, the model moved by (x, y), the unit quad
 * scaled by (w, h) and the uv's u scaled by su. */
static void builtins(const gfx_test *t, clove_gfx_builtins *b, float x, float y, float w, float h,
                     float su) {
    gt_builtins(t, b);
    b->model[MODEL_TX] = x;
    b->model[MODEL_TY] = y;
    b->size[0] = w;
    b->size[1] = h;
    b->texture_rect[RECT_SCALE_U] = su;
}

/* One strip of QUAD vertices from (buffer, offset) with `shader`. */
static void draw(gfx_test *t, clove_gfx_shader *shader, clove_gfx_buffer *buffer, size_t offset,
                 clove_gfx_texture *texture, const clove_gfx_builtins *b) {
    clove_gfx_draw d = {0};
    d.primitive = CLOVE_GFX_TRIANGLE_STRIP;
    d.layout = CLOVE_GFX_LAYOUT_2D;
    d.vertex_buffer = buffer;
    d.vertex_offset = offset;
    d.index_type = CLOVE_GFX_INDEX_NONE;
    d.count = QUAD;
    d.texture = texture;
    d.builtins = b;
    d.line_width = 1.0f;
    t->gfx->shader_use(shader);
    t->gfx->draw(&d);
}

/* Draws the quad held by `buffer` at `offset` with t->plain, moved by (x, y). */
static void draw_buffer(gfx_test *t, clove_gfx_buffer *buffer, size_t offset, float x, float y) {
    clove_gfx_builtins b;
    builtins(t, &b, x, y, 1.0f, 1.0f, 1.0f);
    draw(t, t->plain, buffer, offset, NULL, &b);
}

/* Draws `texture` over (x, y, w, h) with t->image, the uv's u scaled by su. */
static void draw_texture(gfx_test *t, clove_gfx_texture *texture, float x, float y, float w,
                         float h, float su) {
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_buffer *buffer = NULL;
    size_t offset = 0;
    clove_gfx_builtins b;
    void *memory = t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, sizeof v, &buffer, &offset);
    if (!gt_check(t, memory != NULL, "stream_alloc for a textured quad")) {
        return;
    }
    quad(v, 0, 0, 1.0f, 1.0f, WHITE);
    memcpy(memory, v, sizeof v);
    builtins(t, &b, x, y, w, h, su);
    draw(t, t->image, buffer, offset, texture, &b);
}

/* Probes (x, y) of the last read against a float colour. */
static bool probe(gfx_test *t, int x, int y, const float rgba[GT_RGBA], const char *what) {
    unsigned char bytes[GT_RGBA];
    gt_bytes(rgba, bytes);
    return gt_expect(t, x, y, bytes, GT_EXACT, what);
}

/* A counter must equal `want`. */
static bool counter(gfx_test *t, const char *name, int64_t want) {
    char line[LINE];
    int64_t got = gt_stat(name);
    snprintf(line, sizeof line, "%s = %lld (want %lld)", name, (long long)got, (long long)want);
    return gt_check_counter(t, got == want, line);
}

/* A texture of w x h in `format` from `pixels` (NULL: zeros). */
static clove_gfx_texture *texture(gfx_test *t, int w, int h, clove_gfx_format format,
                                  const void *pixels, bool mipmaps) {
    clove_gfx_texture_desc desc = {w, h, format, mipmaps, false, pixels};
    clove_gfx_texture *made = t->gfx->texture_new(&desc);
    gt_check(t, made != NULL, "texture_new");
    return made;
}

/* A canvas of side x side: its colour texture (filled from rgba, or zeros)
 * and target. */
static clove_gfx_target *canvas(gfx_test *t, int side, const void *rgba,
                                clove_gfx_texture **color) {
    clove_gfx_texture_desc desc = {side, side, CLOVE_GFX_FORMAT_RGBA8, false, true, rgba};
    *color = t->gfx->texture_new(&desc);
    clove_gfx_target *target = *color ? t->gfx->target_new(*color, false) : NULL;
    gt_check(t, target != NULL, "a canvas");
    return target;
}

/* Sets a texture's sampler: filter (min and mag), mip filter, wrap. */
static void sampler(gfx_test *t, clove_gfx_texture *texture, clove_gfx_filter filter,
                    clove_gfx_mip_filter mip, clove_gfx_wrap wrap) {
    clove_gfx_sampler s = {filter, filter, mip, wrap, wrap, 1.0f, 0};
    t->gfx->texture_sampler(texture, &s);
}

/* ---- buffers ------------------------------------------------------------------ */

/* One buffer of `usage` written three times in a frame, a draw after each:
 * red in place, green with DISCARD (renamed), then only the colours blue with
 * KEEP (renamed once; the positions survive). */
static void rename_run(gfx_test *t, clove_gfx_usage usage) {
    enum { SIDE = 80, STEP = 100, MID = 40 };
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_buffer *b = t->gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, usage, sizeof v, NULL);
    if (!gt_check(t, b != NULL, "buffer_new")) {
        return;
    }
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    quad(v, 0, 0, SIDE, SIDE, RED);
    t->gfx->buffer_write(b, 0, v, sizeof v, CLOVE_GFX_WRITE_KEEP);
    draw_buffer(t, b, 0, 0, 0);
    quad(v, 0, 0, SIDE, SIDE, GREEN);
    t->gfx->buffer_write(b, 0, v, sizeof v, CLOVE_GFX_WRITE_DISCARD);
    draw_buffer(t, b, 0, STEP, 0);
    for (size_t i = 0; i < QUAD; i++) {
        size_t at = i * sizeof v[0] + offsetof(clove_gfx_vertex_2d, color);
        t->gfx->buffer_write(b, at, BLUE, sizeof v[0].color, CLOVE_GFX_WRITE_KEEP);
    }
    draw_buffer(t, b, 0, STEP * 2, 0);
    t->gfx->buffer_free(b);
    frame_read(t);
    probe(t, MID, MID, RED, "the first draw keeps the first data");
    probe(t, STEP + MID, MID, GREEN, "the second draw keeps the second data");
    probe(t, STEP * 2 + MID, MID, BLUE, "the third draw: new colours, kept positions");
    counter(t, "last.buffer_renames", 2);
}

static bool test_buffer_rename(gfx_test *t) {
    if (!gt_shaders(t)) {
        return false;
    }
    rename_run(t, CLOVE_GFX_USAGE_DYNAMIC);
    gt_png(t, "dynamic");
    rename_run(t, CLOVE_GFX_USAGE_STATIC);
    gt_png(t, "static");
    rename_run(t, CLOVE_GFX_USAGE_STREAM);
    return true;
}

/* ring_reuse: six frames, each read back. X is renamed into the ring in
 * frame 1 and drawn every frame; Z likewise but drawn again only in frame 5
 * (evacuated at frame 4's rewind of frame 1's slot); Y is rewritten every
 * frame; a stream quad every frame. */
enum { REUSE_FRAMES = 6, REUSE_SIDE = 60, REUSE_STEP = 100, REUSE_MID = 30, REUSE_Z_FRAME = 5 };

typedef struct {
    clove_gfx_buffer *x;
    clove_gfx_buffer *y;
    clove_gfx_buffer *z;
} reuse_buffers;

static const float *reuse_colour(int frame) {
    static const float *const COLOURS[] = {RED, GREEN, BLUE, YELLOW, MAGENTA, WHITE};
    return COLOURS[frame % REUSE_FRAMES];
}

/* Draws `b` (dedicated, idle), then rewrites it with `rgba`: busy, so it is
 * renamed into this frame's ring. */
static void reuse_into_ring(gfx_test *t, clove_gfx_buffer *b, const float rgba[GT_RGBA]) {
    clove_gfx_vertex_2d v[QUAD];
    draw_buffer(t, b, 0, 0, 0);
    quad(v, 0, 0, REUSE_SIDE, REUSE_SIDE, rgba);
    t->gfx->buffer_write(b, 0, v, sizeof v, CLOVE_GFX_WRITE_DISCARD);
}

static void reuse_frame(gfx_test *t, const reuse_buffers *r, int frame) {
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_buffer *stream = NULL;
    size_t offset = 0;
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    if (frame == 1) {
        reuse_into_ring(t, r->x, MAGENTA);
        reuse_into_ring(t, r->z, YELLOW);
    }
    draw_buffer(t, r->x, 0, 0, REUSE_STEP);
    quad(v, 0, 0, REUSE_SIDE, REUSE_SIDE, reuse_colour(frame));
    t->gfx->buffer_write(r->y, 0, v, sizeof v, CLOVE_GFX_WRITE_KEEP);
    draw_buffer(t, r->y, 0, REUSE_STEP, REUSE_STEP);
    void *memory = t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, sizeof v, &stream, &offset);
    if (gt_check(t, memory != NULL, "stream_alloc")) {
        memcpy(memory, v, sizeof v);
        draw_buffer(t, stream, offset, REUSE_STEP * 2, REUSE_STEP);
    }
    if (frame == REUSE_Z_FRAME) {
        draw_buffer(t, r->z, 0, REUSE_STEP * GT_RGBA, REUSE_STEP);
    }
    frame_read(t);
}

static void reuse_probe(gfx_test *t, int frame, int64_t *evacuations) {
    enum { Y = REUSE_STEP + REUSE_MID, AFTER_RING_FILLS = 3 };
    probe(t, REUSE_MID, Y, MAGENTA, "X keeps frame 1's data");
    probe(t, REUSE_STEP + REUSE_MID, Y, reuse_colour(frame), "Y shows this frame's data");
    probe(t, REUSE_STEP * 2 + REUSE_MID, Y, reuse_colour(frame), "the stream quad, this frame's");
    if (frame == REUSE_Z_FRAME) {
        probe(t, REUSE_STEP * GT_RGBA + REUSE_MID, Y, YELLOW, "Z, evacuated, keeps frame 1's");
    }
    if (frame > AFTER_RING_FILLS) {
        counter(t, "last.ring_grows", 0);
    }
    *evacuations += gt_stat("last.buffer_evacuations");
}

static bool test_ring_reuse(gfx_test *t) {
    enum { REWIND_FRAME = 4, MOVES = 3 };
    clove_gfx_vertex_2d v[QUAD];
    reuse_buffers r;
    int64_t evacuations = 0;
    if (!gt_shaders(t)) {
        return false;
    }
    quad(v, 0, 0, REUSE_SIDE, REUSE_SIDE, BLACK);
    r.x = t->gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_USAGE_DYNAMIC, sizeof v, v);
    r.y = t->gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_USAGE_DYNAMIC, sizeof v, v);
    r.z = t->gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_USAGE_DYNAMIC, sizeof v, v);
    if (!gt_check(t, r.x && r.y && r.z, "three buffers")) {
        return false;
    }
    for (int frame = 1; frame <= REUSE_FRAMES; frame++) {
        reuse_frame(t, &r, frame);
        reuse_probe(t, frame, &evacuations);
        if (frame == REWIND_FRAME) {
            gt_check_counter(t, gt_stat("last.buffer_evacuations") >= 1,
                             "frame 4's rewind evacuates Z");
        }
    }
    gt_png(t, NULL);
    gt_check_counter(t, evacuations >= MOVES, "X moved twice (forward, dedicated), Z evacuated");
    t->gfx->buffer_free(r.x);
    t->gfx->buffer_free(r.y);
    t->gfx->buffer_free(r.z);
    return true;
}

/* buffer_across_frames: a buffer renamed into frame F's ring region and
 * drawn, not rewritten, in F+1 and F+2; F+3 and later fill the start of the
 * ring with yellow quads, which reuses F's slot while F+1 and F+2 may still
 * be on the GPU. Every frame runs a slow shader over a canvas, then draws the
 * buffer into the same pass at a spot of its own; read once at the end. Had
 * F+1 or F+2 bound F's region (the bug this guards), their quads could be
 * yellow -- on an immediate-mode GPU. Apple's tile-based GPUs fetch a pass's
 * vertices soon after commit, before the fill, so there the counters are
 * what fails: F+1 must copy the buffer forward, F+2 move it to its own. */
enum { ACROSS_FRAMES = 6, ACROSS_SIDE = 32, ACROSS_STEP = 40, ACROSS_HEAVY = 1024 };
enum { ACROSS_FILL = 1 << 18, ACROSS_FIRST_FILL = 3, ACROSS_SLOW_TOP = 64 };

static const char SLOW_EFFECT[] =
    "vec4 effect(vec4 color, Image image, vec2 texture_coords, vec2 screen_cords ) {\n"
    "  float a = texture_coords.x;\n"
    "  for (int i = 0; i < 3000; i++) { a = sin(a * 1.0001 + texture_coords.y); }\n"
    "  return vec4(a, a, a, 1.0);\n"
    "}\n";

typedef struct {
    clove_gfx_buffer *b;
    clove_gfx_shader *slow;
    clove_gfx_texture *color;
    clove_gfx_target *target;
    int64_t evacuations[ACROSS_FRAMES];
} across;

static bool across_make(gfx_test *t, across *a) {
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_LOVE_2D, NULL, SLOW_EFFECT, NULL};
    clove_gfx_reflection reflection;
    memset(a, 0, sizeof *a);
    quad(v, 0, 0, ACROSS_SIDE, ACROSS_SIDE, BLACK);
    a->b = t->gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_USAGE_DYNAMIC, sizeof v, v);
    a->slow = t->gfx->shader_new(&desc, &reflection, NULL);
    a->target = canvas(t, ACROSS_HEAVY, NULL, &a->color);
    return gt_check(t, a->b && a->slow && a->target, "a buffer, a slow shader, a canvas");
}

/* Overwrites the start of this frame's ring with yellow quads. */
static void across_fill(gfx_test *t) {
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_buffer *buffer = NULL;
    size_t offset = 0;
    unsigned char *memory =
        t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, ACROSS_FILL, &buffer, &offset);
    if (!gt_check(t, memory != NULL, "stream_alloc of the fill")) {
        return;
    }
    quad(v, 0, 0, ACROSS_SIDE, ACROSS_SIDE, YELLOW);
    for (size_t at = 0; at + sizeof v <= ACROSS_FILL; at += sizeof v) {
        memcpy(memory + at, v, sizeof v);
    }
}

static void across_frame(gfx_test *t, across *a, int frame) {
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_builtins b;
    t->gfx->begin_frame();
    if (frame >= ACROSS_FIRST_FILL) {
        across_fill(t);
    }
    gt_bind(t, a->target, ACROSS_HEAVY, ACROSS_HEAVY);
    builtins(t, &b, 0, ACROSS_SLOW_TOP, ACROSS_HEAVY, ACROSS_HEAVY - ACROSS_SLOW_TOP, 1.0f);
    quad(v, 0, 0, 1.0f, 1.0f, WHITE);
    clove_gfx_buffer *unit = NULL;
    size_t offset = 0;
    void *memory = t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, sizeof v, &unit, &offset);
    if (gt_check(t, memory != NULL, "stream_alloc of the slow quad")) {
        /* Only a ring has frames in flight for the slow shader to hold
         * back. Without one (GL) the quad takes the image shader: the iOS
         * Simulator's GL ES rasterizes in software, where 3000 sin() a
         * pixel over this canvas takes minutes a frame. */
        memcpy(memory, v, sizeof v);
        draw(t, gt_has(GT_TRAIT_RING) ? a->slow : t->image, unit, offset, NULL, &b);
    }
    if (frame == 0) {
        draw_buffer(t, a->b, 0, 0, ACROSS_SLOW_TOP);
        quad(v, 0, 0, ACROSS_SIDE, ACROSS_SIDE, MAGENTA);
        t->gfx->buffer_write(a->b, 0, v, sizeof v, CLOVE_GFX_WRITE_DISCARD);
    }
    draw_buffer(t, a->b, 0, (float)(frame * ACROSS_STEP), 0);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    a->evacuations[frame] = gt_stat("last.buffer_evacuations");
}

static bool test_buffer_across_frames(gfx_test *t) {
    enum { MID = ACROSS_SIDE / 2 };
    char what[LINE];
    across a;
    if (!gt_shaders(t) || !across_make(t, &a)) {
        return false;
    }
    for (int frame = 0; frame < ACROSS_FRAMES; frame++) {
        across_frame(t, &a, frame);
    }
    gt_read(t, a.target, ACROSS_HEAVY, ACROSS_HEAVY);
    for (int frame = 0; frame < ACROSS_FRAMES; frame++) {
        snprintf(what, sizeof what, "frame F+%d draws the buffer's own data", frame);
        probe(t, frame * ACROSS_STEP + MID, MID, MAGENTA, what);
    }
    gt_check_counter(t, a.evacuations[1] == 1, "F+1 copies the buffer forward (1 evacuation)");
    gt_check_counter(t, a.evacuations[2] == 1,
                     "F+2 moves it into dedicated storage (1 evacuation)");
    t->gfx->target_free(a.target);
    t->gfx->texture_free(a.color);
    t->gfx->shader_free(a.slow);
    t->gfx->buffer_free(a.b);
    return true;
}

/* stream_alloc: aligned offsets, many odd sizes, one bigger than a chunk,
 * NULL outside a frame. */
enum { STREAM_COUNT = 100, STREAM_BASE = 129, STREAM_ODD = 37, STREAM_CELL = 16 };
enum { STREAM_COLUMNS = 25, STREAM_BIG = 3 << 20, STREAM_BIG_Y = 200, STREAM_CHUNK_SHIFT = 20 };

static bool stream_cells(gfx_test *t) {
    bool aligned = true;
    for (int i = 0; i < STREAM_COUNT; i++) {
        clove_gfx_vertex_2d v[QUAD];
        clove_gfx_buffer *buffer = NULL;
        size_t offset = 1;
        size_t size = STREAM_BASE + (size_t)i * STREAM_ODD;
        void *memory = t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, size, &buffer, &offset);
        if (!gt_check(t, memory != NULL, "stream_alloc of an odd size")) {
            return false;
        }
        aligned = aligned && offset % CLOVE_GFX_RING_ALIGNMENT == 0;
        float x = (float)(i % STREAM_COLUMNS * STREAM_CELL);
        float y = (float)(i / STREAM_COLUMNS * STREAM_CELL);
        quad(v, x, y, STREAM_CELL / 2, STREAM_CELL / 2, i % 2 ? GREEN : RED);
        memcpy(memory, v, sizeof v);
        draw_buffer(t, buffer, offset, 0, 0);
    }
    return gt_check(t, aligned, "every offset is a multiple of CLOVE_GFX_RING_ALIGNMENT");
}

/* One allocation bigger than the first chunk, its quad at its far end. */
static void stream_big(gfx_test *t) {
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_buffer *buffer = NULL;
    size_t offset = 1;
    unsigned char *memory =
        t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, STREAM_BIG, &buffer, &offset);
    if (!gt_check(t, memory != NULL, "a 3 MiB stream_alloc")) {
        return;
    }
    gt_check(t, offset % CLOVE_GFX_RING_ALIGNMENT == 0, "its offset is aligned");
    gt_check_counter(t, gt_stat("ring_grows") >= 1, "it grew the ring");
    quad(v, 0, STREAM_BIG_Y, STREAM_CELL, STREAM_CELL, BLUE);
    memcpy(memory + STREAM_BIG - sizeof v, v, sizeof v);
    draw_buffer(t, buffer, offset + STREAM_BIG - sizeof v, 0, 0);
}

/* Sizes doubling past the first chunk until the ring refuses one (all its
 * chunks made): the free room left must still serve a small allocation. */
static void stream_refused(gfx_test *t) {
    enum { TRIES = 12, Y = 240 };
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_buffer *buffer = NULL;
    size_t offset = 0;
    size_t size = ((size_t)1 << STREAM_CHUNK_SHIFT) + CLOVE_GFX_RING_ALIGNMENT;
    bool refused = false;
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    for (int i = 0; i < TRIES && !refused; i++, size *= 2) {
        refused = !t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, size, &buffer, &offset);
    }
    gt_check(t, refused, "the ring refuses once its chunks are all made");
    void *memory = t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, sizeof v, &buffer, &offset);
    if (gt_check(t, memory != NULL, "a small allocation still fits after the refusal")) {
        quad(v, 0, Y, STREAM_CELL, STREAM_CELL, GREEN);
        memcpy(memory, v, sizeof v);
        draw_buffer(t, buffer, offset, 0, 0);
    }
    frame_read(t);
    probe(t, STREAM_CELL / 2, Y + STREAM_CELL / 2, GREEN, "and draws");
}

static bool test_stream_alloc(gfx_test *t) {
    enum { LAST = STREAM_COUNT - 1, QUARTER = STREAM_CELL / GT_RGBA };
    clove_gfx_buffer *buffer = NULL;
    size_t offset = 0;
    if (!gt_shaders(t)) {
        return false;
    }
    gt_check(t, !t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, STREAM_BASE, &buffer, &offset),
             "NULL before the first frame");
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    stream_cells(t);
    stream_big(t);
    frame_read(t);
    gt_png(t, NULL);
    probe(t, QUARTER, QUARTER, RED, "cell 0");
    probe(t, STREAM_CELL + QUARTER, QUARTER, GREEN, "cell 1");
    probe(t, LAST % STREAM_COLUMNS * STREAM_CELL + QUARTER,
          LAST / STREAM_COLUMNS * STREAM_CELL + QUARTER, GREEN, "cell 99");
    probe(t, QUARTER, STREAM_BIG_Y + QUARTER, BLUE, "the end of the 3 MiB allocation");
    gt_check(t, !t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, STREAM_BASE, &buffer, &offset),
             "NULL after end_frame");
    stream_refused(t);
    return true;
}

/* ---- texture writes ------------------------------------------------------------ */

enum { TEX = 4, TEX_DRAWN = 40, TEX_STEP = 100, TEX_IN = 5, TEX_OUT = 35, CORNER = 2 };

/* side x side texels of one colour. */
static void fill(unsigned char *pixels, int count, const unsigned char rgba[GT_RGBA]) {
    for (int i = 0; i < count; i++) {
        memcpy(pixels + (size_t)i * GT_RGBA, rgba, GT_RGBA);
    }
}

/* INSTREAM: a write into texels an earlier draw of this frame sampled. */
static void write_instream(gfx_test *t) {
    unsigned char blue[TEX * TEX * GT_RGBA];
    unsigned char white[CORNER * CORNER * GT_RGBA];
    const clove_gfx_rect corner = {0, 0, CORNER, CORNER};
    fill(blue, TEX * TEX, TEXEL_BLUE);
    fill(white, CORNER * CORNER, TEXEL_WHITE);
    clove_gfx_texture *tex = texture(t, TEX, TEX, CLOVE_GFX_FORMAT_RGBA8, blue, false);
    sampler(t, tex, CLOVE_GFX_FILTER_NEAREST, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_CLAMP);
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    draw_texture(t, tex, 0, 0, TEX_DRAWN, TEX_DRAWN, 1.0f);
    t->gfx->texture_write(tex, &corner, white);
    draw_texture(t, tex, TEX_STEP, 0, TEX_DRAWN, TEX_DRAWN, 1.0f);
    t->gfx->texture_free(tex);
    frame_read(t);
    gt_png(t, "instream");
    probe(t, TEX_IN, TEX_IN, BLUE, "the draw before the write: old texels");
    probe(t, TEX_STEP + TEX_IN, TEX_IN, WHITE, "the draw after it: the new corner");
    probe(t, TEX_STEP + TEX_OUT, TEX_OUT, BLUE, "the draw after it: the rest kept");
    counter(t, "last.writes.direct", 1);
    counter(t, "last.writes.instream", 1);
    counter(t, "last.breaks", 1);
}

/* RENAME: whole rewrites of a texture a draw of this frame used, twice. */
static void write_rename(gfx_test *t) {
    unsigned char texels[TEX * TEX * GT_RGBA];
    fill(texels, TEX * TEX, TEXEL_RED);
    clove_gfx_texture *tex = texture(t, TEX, TEX, CLOVE_GFX_FORMAT_RGBA8, texels, false);
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    draw_texture(t, tex, 0, 0, TEX_DRAWN, TEX_DRAWN, 1.0f);
    fill(texels, TEX * TEX, TEXEL_WHITE);
    t->gfx->texture_write(tex, NULL, texels);
    draw_texture(t, tex, TEX_STEP, 0, TEX_DRAWN, TEX_DRAWN, 1.0f);
    fill(texels, TEX * TEX, TEXEL_BLUE);
    t->gfx->texture_write(tex, NULL, texels);
    draw_texture(t, tex, TEX_STEP * 2, 0, TEX_DRAWN, TEX_DRAWN, 1.0f);
    t->gfx->texture_free(tex);
    frame_read(t);
    gt_png(t, "rename");
    probe(t, TEX_IN, TEX_IN, RED, "first draw: the first texels");
    probe(t, TEX_STEP + TEX_IN, TEX_IN, WHITE, "second draw: the second texels");
    probe(t, TEX_STEP * 2 + TEX_IN, TEX_IN, BLUE, "third draw: the third texels");
    counter(t, "last.writes.rename", 2);
    counter(t, "last.writes.instream", 0);
    counter(t, "last.breaks", 0);
}

/* UPLOAD: a canvas's texture (never written by the CPU) filled outside a
 * frame, then written in a frame before any use: no break. */
static void write_upload(gfx_test *t) {
    enum { SIDE = 8 };
    unsigned char blue[SIDE * SIDE * GT_RGBA];
    unsigned char white[CORNER * CORNER * GT_RGBA];
    const clove_gfx_rect corner = {0, 0, CORNER, CORNER};
    clove_gfx_texture *color = NULL;
    fill(blue, SIDE * SIDE, TEXEL_BLUE);
    fill(white, CORNER * CORNER, TEXEL_WHITE);
    clove_gfx_target *target = canvas(t, SIDE, blue, &color);
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->texture_write(color, &corner, white);
    sampler(t, color, CLOVE_GFX_FILTER_NEAREST, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_CLAMP);
    draw_texture(t, color, 0, 0, TEX_DRAWN, TEX_DRAWN, 1.0f);
    t->gfx->target_free(target);
    t->gfx->texture_free(color);
    frame_read(t);
    probe(t, 1, 1, WHITE, "the uploaded corner");
    probe(t, TEX_OUT, TEX_OUT, BLUE, "the texels uploaded outside the frame");
    counter(t, "last.writes.upload", 2);
    counter(t, "last.breaks", 0);
}

/* A write into a canvas right after its clear (still a pending load
 * action): it goes in-stream after the clear. */
static void write_after_clear(gfx_test *t) {
    enum { SIDE = 8, FAR = SIDE - 1 };
    unsigned char white[CORNER * CORNER * GT_RGBA];
    const clove_gfx_rect corner = {0, 0, CORNER, CORNER};
    clove_gfx_texture *color = NULL;
    fill(white, CORNER * CORNER, TEXEL_WHITE);
    clove_gfx_target *target = canvas(t, SIDE, NULL, &color);
    t->gfx->begin_frame();
    gt_bind(t, target, SIDE, SIDE);
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, RED, 1.0f);
    t->gfx->texture_write(color, &corner, white);
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    counter(t, "last.writes.instream", 1);
    gt_read(t, target, SIDE, SIDE);
    probe(t, 0, 0, WHITE, "the write lands after the clear");
    probe(t, FAR, FAR, RED, "the clear around it");
    t->gfx->target_free(target);
    t->gfx->texture_free(color);
}

static bool test_texture_write_after_use(gfx_test *t) {
    if (!gt_shaders(t)) {
        return false;
    }
    write_instream(t);
    write_rename(t);
    write_upload(t);
    write_after_clear(t);
    return true;
}

/* ---- formats, mipmaps, samplers ------------------------------------------------ */

enum { FMT_W = 2, FMT_DRAWN_W = 20, FMT_DRAWN_H = 10, FMT_STEP = 20, FMT_LEFT = 5, FMT_RIGHT = 15 };

/* Draws an ALPHA8 and a LUMINANCE_ALPHA8 texture at row `row`. */
static void formats_draw(gfx_test *t, clove_gfx_texture *alpha, clove_gfx_texture *la, int row) {
    float y = (float)(row * FMT_STEP * 2);
    draw_texture(t, alpha, 0, y, FMT_DRAWN_W, FMT_DRAWN_H, 1.0f);
    draw_texture(t, la, 0, y + FMT_STEP, FMT_DRAWN_W, FMT_DRAWN_H, 1.0f);
}

static void formats_probe(gfx_test *t, int row, const unsigned char want[FMT_W * 2][GT_RGBA]) {
    int y = row * FMT_STEP * 2 + FMT_LEFT;
    gt_expect(t, FMT_LEFT, y, want[0], GT_EXACT, "ALPHA8 texel 0");
    gt_expect(t, FMT_RIGHT, y, want[1], GT_EXACT, "ALPHA8 texel 1");
    gt_expect(t, FMT_LEFT, y + FMT_STEP, want[2], GT_EXACT, "LUMINANCE_ALPHA8 texel 0");
    gt_expect(t, FMT_RIGHT, y + FMT_STEP, want[FMT_W + 1], GT_EXACT, "LUMINANCE_ALPHA8 texel 1");
}

static bool test_texture_formats(gfx_test *t) {
    static const unsigned char A8[FMT_W] = {0, 128};
    static const unsigned char LA8[FMT_W * 2] = {64, 255, 200, 128};
    static const unsigned char A8_NEW[FMT_W] = {255, 64};
    static const unsigned char LA8_NEW[FMT_W * 2] = {10, 20, 30, 40};
    static const unsigned char WANT[FMT_W * 2][GT_RGBA] = {
        {255, 255, 255, 0}, {255, 255, 255, 128}, {64, 64, 64, 255}, {200, 200, 200, 128}};
    static const unsigned char WANT_NEW[FMT_W * 2][GT_RGBA] = {
        {255, 255, 255, 255}, {255, 255, 255, 64}, {10, 10, 10, 20}, {30, 30, 30, 40}};
    if (!gt_shaders(t)) {
        return false;
    }
    clove_gfx_texture *alpha = texture(t, FMT_W, 1, CLOVE_GFX_FORMAT_ALPHA8, A8, false);
    clove_gfx_texture *la = texture(t, FMT_W, 1, CLOVE_GFX_FORMAT_LUMINANCE_ALPHA8, LA8, false);
    sampler(t, alpha, CLOVE_GFX_FILTER_NEAREST, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_CLAMP);
    sampler(t, la, CLOVE_GFX_FILTER_NEAREST, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_CLAMP);
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->blend(CLOVE_GFX_BLEND_REPLACE);
    formats_draw(t, alpha, la, 0);
    t->gfx->texture_write(alpha, NULL, A8_NEW);
    t->gfx->texture_write(la, NULL, LA8_NEW);
    formats_draw(t, alpha, la, 1);
    frame_read(t);
    gt_png(t, NULL);
    formats_probe(t, 0, WANT);
    formats_probe(t, 1, WANT_NEW);
    t->gfx->texture_free(alpha);
    t->gfx->texture_free(la);
    return true;
}

/* mipmaps: a 64x64 checker of single texels drawn at 4x4. */
enum { MIP_SIDE = 64, MIP_DRAWN = 4, MIP_STEP = 10, MIP_GREY = 128, MIP_TOLERANCE = 2 };

static clove_gfx_texture *mip_checker(gfx_test *t, bool chain) {
    static unsigned char texels[MIP_SIDE * MIP_SIDE * GT_RGBA];
    for (int y = 0; y < MIP_SIDE; y++) {
        for (int x = 0; x < MIP_SIDE; x++) {
            memcpy(texels + ((size_t)y * MIP_SIDE + (size_t)x) * GT_RGBA,
                   (x + y) % 2 ? TEXEL_WHITE : TEXEL_BLACK, GT_RGBA);
        }
    }
    return texture(t, MIP_SIDE, MIP_SIDE, CLOVE_GFX_FORMAT_RGBA8, texels, chain);
}

/* Draws the checker three times: with mips (grey), without (black or white),
 * and after a white rewrite + texture_mipmaps in the same frame (white). */
static void mip_frame(gfx_test *t, clove_gfx_texture *tex) {
    static unsigned char white[MIP_SIDE * MIP_SIDE * GT_RGBA];
    fill(white, MIP_SIDE * MIP_SIDE, TEXEL_WHITE);
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->texture_mipmaps(tex);
    sampler(t, tex, CLOVE_GFX_FILTER_LINEAR, CLOVE_GFX_MIP_LINEAR, CLOVE_GFX_WRAP_CLAMP);
    draw_texture(t, tex, 0, 0, MIP_DRAWN, MIP_DRAWN, 1.0f);
    sampler(t, tex, CLOVE_GFX_FILTER_NEAREST, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_CLAMP);
    draw_texture(t, tex, MIP_STEP, 0, MIP_DRAWN, MIP_DRAWN, 1.0f);
    sampler(t, tex, CLOVE_GFX_FILTER_LINEAR, CLOVE_GFX_MIP_LINEAR, CLOVE_GFX_WRAP_CLAMP);
    t->gfx->texture_write(tex, NULL, white);
    t->gfx->texture_mipmaps(tex);
    draw_texture(t, tex, MIP_STEP * 2, 0, MIP_DRAWN, MIP_DRAWN, 1.0f);
    frame_read(t);
}

/* ALPHA8 and LUMINANCE_ALPHA8 checkers with a chain (a swizzled texture
 * may not be a render target: this aborted once), and an RGBA8 one made
 * without a chain that texture_mipmaps gives one, as glGenerateMipmap does.
 * Each drawn at 4x4 with REPLACE: the averages. */
static void mip_formats(gfx_test *t) {
    enum { LA = 2, ROW = 10 };
    static unsigned char a8[MIP_SIDE * MIP_SIDE];
    static unsigned char la8[MIP_SIDE * MIP_SIDE * LA];
    static const unsigned char WANT[][GT_RGBA] = {{255, 255, 255, MIP_GREY},
                                                  {MIP_GREY, MIP_GREY, MIP_GREY, 255},
                                                  {MIP_GREY, MIP_GREY, MIP_GREY, 255}};
    for (int i = 0; i < MIP_SIDE * MIP_SIDE; i++) {
        unsigned char on = (i % MIP_SIDE + i / MIP_SIDE) % 2 ? TEXEL_WHITE[0] : 0;
        a8[i] = on;
        la8[i * LA] = on;
        la8[i * LA + 1] = TEXEL_WHITE[ALPHA_INDEX];
    }
    clove_gfx_texture *tex[] = {
        texture(t, MIP_SIDE, MIP_SIDE, CLOVE_GFX_FORMAT_ALPHA8, a8, true),
        texture(t, MIP_SIDE, MIP_SIDE, CLOVE_GFX_FORMAT_LUMINANCE_ALPHA8, la8, true),
        mip_checker(t, false)};
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->blend(CLOVE_GFX_BLEND_REPLACE);
    for (int i = 0; i < (int)(sizeof tex / sizeof tex[0]); i++) {
        t->gfx->texture_mipmaps(tex[i]);
        sampler(t, tex[i], CLOVE_GFX_FILTER_LINEAR, CLOVE_GFX_MIP_LINEAR, CLOVE_GFX_WRAP_CLAMP);
        draw_texture(t, tex[i], (float)(i * MIP_STEP), ROW, MIP_DRAWN, MIP_DRAWN, 1.0f);
    }
    frame_read(t);
    for (int i = 0; i < (int)(sizeof tex / sizeof tex[0]); i++) {
        gt_expect(t, i * MIP_STEP + 1, ROW + 1, WANT[i], MIP_TOLERANCE, "a mipmapped average");
        t->gfx->texture_free(tex[i]);
    }
    counter(t, "last.writes.upload", GT_RGBA); /* three builds and one new chain */
}

static bool test_mipmaps(gfx_test *t) {
    static const unsigned char GREY[GT_RGBA] = {MIP_GREY, MIP_GREY, MIP_GREY, 255};
    if (!gt_shaders(t)) {
        return false;
    }
    clove_gfx_texture *tex = mip_checker(t, true);
    if (!tex) {
        return false;
    }
    mip_frame(t, tex);
    gt_png(t, NULL);
    gt_expect(t, 1, 1, GREY, MIP_TOLERANCE, "with mips: the average, grey");
    const unsigned char *p = t->pixels + ((size_t)1 * (size_t)t->pixels_w + MIP_STEP + 1) * GT_RGBA;
    gt_check(t, p[0] < MIP_GREY / 2 || p[0] > MIP_GREY + MIP_GREY / 2, "without mips: not grey");
    gt_expect(t, MIP_STEP * 2 + 1, 1, TEXEL_WHITE, GT_EXACT, "after the rewrite: white");
    counter(t, "last.writes.direct", 1);
    counter(t, "last.writes.upload", 1);
    counter(t, "last.writes.instream", 2);
    t->gfx->texture_free(tex);
    mip_formats(t);
    return true;
}

/* samplers: a 2x1 {black, white} texture drawn 8 and 16 pixels wide. */
enum { SMP_W = 8, SMP_H = 4, SMP_STEP = 10, SMP_RAMP_LO = 96, SMP_RAMP_HI = 159 };
enum { SMP_TOLERANCE = 3, SMP_WRAPPED = 9, SMP_HALF = SMP_W / 2 };

static void samplers_frame(gfx_test *t, clove_gfx_texture *tex) {
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    sampler(t, tex, CLOVE_GFX_FILTER_NEAREST, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_CLAMP);
    draw_texture(t, tex, 0, 0, SMP_W, SMP_H, 1.0f);
    sampler(t, tex, CLOVE_GFX_FILTER_LINEAR, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_CLAMP);
    draw_texture(t, tex, 0, SMP_STEP, SMP_W, SMP_H, 1.0f);
    sampler(t, tex, CLOVE_GFX_FILTER_NEAREST, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_REPEAT);
    draw_texture(t, tex, 0, SMP_STEP * 2, SMP_W * 2, SMP_H, 2.0f);
    sampler(t, tex, CLOVE_GFX_FILTER_NEAREST, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_CLAMP);
    draw_texture(t, tex, 0, SMP_STEP * GT_RGBA, SMP_W * 2, SMP_H, 2.0f);
    frame_read(t);
}

/* Two textures given an equal sampler share one MTLSamplerState. */
/* A lod bias without mipmaps (as gltools.c) and a NaN or infinite
 * anisotropy (clamped to 1) normalise away: no new sampler state. */
static void samplers_normalised(gfx_test *t, clove_gfx_texture *a) {
    static const float BIAS = 2.0f;
    clove_gfx_sampler s = {CLOVE_GFX_FILTER_LINEAR,
                           CLOVE_GFX_FILTER_LINEAR,
                           CLOVE_GFX_MIP_NONE,
                           CLOVE_GFX_WRAP_CLAMP,
                           CLOVE_GFX_WRAP_CLAMP,
                           1.0f,
                           0};
    t->gfx->texture_sampler(a, &s); /* the default: cached since init */
    int64_t before = gt_stat("samplers");
    s.lod_bias = BIAS;
    t->gfx->texture_sampler(a, &s);
    s.lod_bias = 0;
    s.max_anisotropy = strtof("nan", NULL);
    t->gfx->texture_sampler(a, &s);
    s.max_anisotropy = strtof("inf", NULL);
    t->gfx->texture_sampler(a, &s);
    t->gfx->texture_sampler(NULL, &s); /* both ignored (logged), as GL does */
    t->gfx->texture_sampler(a, NULL);
    gt_check_counter(t, gt_stat("samplers") == before,
                     "bias without mips, NaN and infinite anisotropy share the default state");
}

static void samplers_shared(gfx_test *t, clove_gfx_texture *a, clove_gfx_texture *b) {
    enum { ANISOTROPY = 4 };
    clove_gfx_sampler s = {CLOVE_GFX_FILTER_LINEAR,
                           CLOVE_GFX_FILTER_NEAREST,
                           CLOVE_GFX_MIP_NEAREST,
                           CLOVE_GFX_WRAP_REPEAT,
                           CLOVE_GFX_WRAP_CLAMP,
                           ANISOTROPY,
                           0};
    int64_t before = gt_stat("samplers");
    t->gfx->texture_sampler(a, &s);
    t->gfx->texture_sampler(b, &s);
    t->gfx->texture_sampler(a, &s);
    gt_check_counter(t, gt_stat("samplers") == before + 1,
                     "an equal sampler on two textures is built once");
    samplers_normalised(t, a);
}

static bool test_samplers(gfx_test *t) {
    static const unsigned char TEXELS[2 * GT_RGBA] = {0, 0, 0, 255, 255, 255, 255, 255};
    static const unsigned char RAMP_LO[GT_RGBA] = {SMP_RAMP_LO, SMP_RAMP_LO, SMP_RAMP_LO, 255};
    static const unsigned char RAMP_HI[GT_RGBA] = {SMP_RAMP_HI, SMP_RAMP_HI, SMP_RAMP_HI, 255};
    if (!gt_shaders(t)) {
        return false;
    }
    clove_gfx_texture *tex = texture(t, 2, 1, CLOVE_GFX_FORMAT_RGBA8, TEXELS, false);
    clove_gfx_texture *other = texture(t, 2, 1, CLOVE_GFX_FORMAT_RGBA8, TEXELS, false);
    samplers_frame(t, tex);
    gt_png(t, NULL);
    gt_expect(t, SMP_HALF - 1, 1, TEXEL_BLACK, GT_EXACT, "NEAREST: black up to the edge");
    gt_expect(t, SMP_HALF, 1, TEXEL_WHITE, GT_EXACT, "NEAREST: white after it");
    gt_expect(t, SMP_HALF - 1, SMP_STEP + 1, RAMP_LO, SMP_TOLERANCE, "LINEAR: a ramp (3/8)");
    gt_expect(t, SMP_HALF, SMP_STEP + 1, RAMP_HI, SMP_TOLERANCE, "LINEAR: a ramp (5/8)");
    gt_expect(t, SMP_WRAPPED, SMP_STEP * 2 + 1, TEXEL_BLACK, GT_EXACT, "REPEAT: black again");
    gt_expect(t, SMP_WRAPPED, SMP_STEP * GT_RGBA + 1, TEXEL_WHITE, GT_EXACT, "CLAMP: white");
    samplers_shared(t, tex, other);
    t->gfx->texture_free(tex);
    t->gfx->texture_free(other);
    return true;
}

/* ---- new contents -------------------------------------------------------------- */

/* texture_new with pixels NULL: zeros on every backend (backend.h, spec 5.6). */
enum { ZERO_CANVASES = 8, ZERO_SIDE = 128, ZERO_FRAMES = 4 };
enum { ZERO_TEX = 4, ZERO_DRAWN = 10, ZERO_STEP = 20, ZERO_MID = 5 };

/* Bytes of the last read that are not 0. */
static size_t nonzero_bytes(const gfx_test *t) {
    size_t count = 0;
    for (size_t i = 0; i < (size_t)t->pixels_w * (size_t)t->pixels_h * GT_RGBA; i++) {
        count += t->pixels[i] != 0;
    }
    return count;
}

/* Canvases cleared to magenta and freed, the frees run over a few frames:
 * memory a new canvas may be given. */
static void zeros_dirty(gfx_test *t) {
    clove_gfx_texture *color[ZERO_CANVASES];
    clove_gfx_target *target[ZERO_CANVASES];
    t->gfx->begin_frame();
    for (int i = 0; i < ZERO_CANVASES; i++) {
        target[i] = canvas(t, ZERO_SIDE, NULL, &color[i]);
        gt_bind(t, target[i], ZERO_SIDE, ZERO_SIDE);
        t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, MAGENTA, 1.0f);
    }
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    for (int i = 0; i < ZERO_CANVASES; i++) {
        t->gfx->target_free(target[i]);
        t->gfx->texture_free(color[i]);
    }
    for (int i = 0; i < ZERO_FRAMES; i++) {
        t->gfx->begin_frame();
        t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    }
    t->gfx->finish();
}

/* New canvases made with pixels NULL, half outside a frame and half in one,
 * read back with nothing drawn: zeros, never a freed canvas's magenta. */
static void zeros_canvases(gfx_test *t) {
    clove_gfx_texture *color[ZERO_CANVASES];
    clove_gfx_target *target[ZERO_CANVASES];
    size_t dirty = 0;
    char line[LINE];
    zeros_dirty(t);
    for (int i = 0; i < ZERO_CANVASES; i++) {
        if (i == ZERO_CANVASES / 2) {
            t->gfx->begin_frame();
        }
        target[i] = canvas(t, ZERO_SIDE, NULL, &color[i]);
    }
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    for (int i = 0; i < ZERO_CANVASES; i++) {
        if (target[i] && gt_read(t, target[i], ZERO_SIDE, ZERO_SIDE)) {
            dirty += nonzero_bytes(t);
        }
        t->gfx->target_free(target[i]);
        t->gfx->texture_free(color[i]);
    }
    snprintf(line, sizeof line, "new canvases read zeros (%zu bytes are not)", dirty);
    gt_check(t, dirty == 0, line);
}

/* RGBA8, ALPHA8 and LUMINANCE_ALPHA8 images and a canvas made in the frame,
 * all with pixels NULL, drawn with REPLACE: (0, 0, 0, 0), but ALPHA8 gives
 * (255, 255, 255, 0), what GL's swizzled R8 of zeros samples. */
static void zeros_drawn(gfx_test *t) {
    static const clove_gfx_format FORMATS[] = {CLOVE_GFX_FORMAT_RGBA8, CLOVE_GFX_FORMAT_ALPHA8,
                                               CLOVE_GFX_FORMAT_LUMINANCE_ALPHA8};
    static const unsigned char WANT[][GT_RGBA] = {
        {0, 0, 0, 0}, {255, 255, 255, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}};
    enum { IMAGES = sizeof FORMATS / sizeof FORMATS[0] };
    clove_gfx_texture *tex[IMAGES + 1];
    for (int i = 0; i < IMAGES; i++) {
        tex[i] = texture(t, ZERO_TEX, ZERO_TEX, FORMATS[i], NULL, false);
    }
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    clove_gfx_target *target = canvas(t, ZERO_TEX, NULL, &tex[IMAGES]);
    t->gfx->blend(CLOVE_GFX_BLEND_REPLACE);
    for (int i = 0; i <= IMAGES; i++) {
        draw_texture(t, tex[i], (float)(i * ZERO_STEP), 0, ZERO_DRAWN, ZERO_DRAWN, 1.0f);
    }
    frame_read(t);
    gt_png(t, NULL);
    for (int i = 0; i <= IMAGES; i++) {
        gt_expect(t, i * ZERO_STEP + ZERO_MID, ZERO_MID, WANT[i], GT_EXACT,
                  "a new texture's zeros");
    }
    t->gfx->target_free(target);
    for (int i = 0; i <= IMAGES; i++) {
        t->gfx->texture_free(tex[i]);
    }
}

static bool test_texture_new_zeros(gfx_test *t) {
    if (!gt_shaders(t)) {
        return false;
    }
    zeros_canvases(t);
    zeros_drawn(t);
    return true;
}

/* ---- a canvas's mip chain ------------------------------------------------------ */

/* 64x64 in 8x8 blocks, each black but its centre 2x2 white: every texel of
 * the 16x16 and 8x8 levels is 1/16 white. Drawn at 8x8, level 0 alone gives
 * the white centres. */
enum { CMIP_SIDE = 64, CMIP_BLOCK = 8, CMIP_LO = 3, CMIP_HI = 4, CMIP_DRAWN = 8 };
enum { CMIP_GREY = 16, CMIP_TOLERANCE = 3, CMIP_STEP = 20, CMIP_MARK = 2 };

static void cmip_pattern(unsigned char *texels) {
    for (int y = 0; y < CMIP_SIDE; y++) {
        for (int x = 0; x < CMIP_SIDE; x++) {
            bool lit = (x % CMIP_BLOCK == CMIP_LO || x % CMIP_BLOCK == CMIP_HI) &&
                       (y % CMIP_BLOCK == CMIP_LO || y % CMIP_BLOCK == CMIP_HI);
            memcpy(texels + ((size_t)y * CMIP_SIDE + (size_t)x) * GT_RGBA,
                   lit ? TEXEL_WHITE : TEXEL_BLACK, GT_RGBA);
        }
    }
}

/* As shared code does: a mip filter, then texture_mipmaps(). */
static void cmip_chain(gfx_test *t, clove_gfx_texture *tex) {
    sampler(t, tex, CLOVE_GFX_FILTER_LINEAR, CLOVE_GFX_MIP_LINEAR, CLOVE_GFX_WRAP_CLAMP);
    t->gfx->texture_mipmaps(tex);
}

/* The pattern drawn into the bound canvas, its chain built with the pass
 * open, then a red mark drawn into it: the mark lands in level 0 after the
 * chain was built. */
static void cmip_drawn_in(gfx_test *t, clove_gfx_texture *image, clove_gfx_target *target,
                          clove_gfx_texture *color) {
    frame_begin(t, target, CMIP_SIDE, CMIP_SIDE);
    t->gfx->blend(CLOVE_GFX_BLEND_REPLACE);
    sampler(t, image, CLOVE_GFX_FILTER_NEAREST, CLOVE_GFX_MIP_NONE, CLOVE_GFX_WRAP_CLAMP);
    draw_texture(t, image, 0, 0, CMIP_SIDE, CMIP_SIDE, 1.0f);
    cmip_chain(t, color);
    gt_rect(t, 0, 0, CMIP_MARK, CMIP_MARK, RED);
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
}

/* The image and both canvases drawn at 1/8 with MIP_LINEAR: the image gives
 * the mip average, and each canvas what the image gives. */
static void cmip_frame(gfx_test *t, clove_gfx_texture *const drawn[], int count) {
    static const unsigned char GREY[GT_RGBA] = {CMIP_GREY, CMIP_GREY, CMIP_GREY, 255};
    unsigned char image[GT_RGBA];
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->blend(CLOVE_GFX_BLEND_REPLACE);
    for (int i = 0; i < count; i++) {
        draw_texture(t, drawn[i], (float)(i * CMIP_STEP), 0, CMIP_DRAWN, CMIP_DRAWN, 1.0f);
    }
    frame_read(t);
    gt_png(t, NULL);
    gt_expect(t, 1, 1, GREY, CMIP_TOLERANCE, "the image at 1/8: the mip average");
    memcpy(image, t->pixels + ((size_t)t->pixels_w + 1) * GT_RGBA, GT_RGBA);
    for (int i = 1; i < count; i++) {
        gt_expect(t, i * CMIP_STEP + 1, 1, image, CMIP_TOLERANCE, "a canvas at 1/8: as the image");
    }
}

/* Level 0 of each canvas after its new chain: the pattern kept, and on the
 * last one the mark drawn after the chain. */
static void cmip_level0(gfx_test *t, clove_gfx_target *const target[], int count) {
    for (int i = 0; i < count; i++) {
        if (gt_read(t, target[i], CMIP_SIDE, CMIP_SIDE)) {
            gt_expect(t, CMIP_HI, CMIP_LO, TEXEL_WHITE, GT_EXACT, "level 0 kept: a white centre");
            gt_expect(t, CMIP_BLOCK, CMIP_BLOCK, TEXEL_BLACK, GT_EXACT, "level 0 kept: black");
        }
    }
    gt_png(t, "level0");
    gt_expect(t, 1, 1, TEXEL_RED, GT_EXACT, "a draw after the chain lands in the canvas");
}

/* A canvas made without mipmaps gets a chain from texture_mipmaps(), as an
 * image does: one filled from pixels (its chain built outside a frame), one
 * drawn into while bound (built mid-pass), both drawn at 1/8. */
static bool test_canvas_mipmaps(gfx_test *t) {
    static unsigned char texels[CMIP_SIDE * CMIP_SIDE * GT_RGBA];
    clove_gfx_texture *tex[] = {NULL, NULL, NULL}; /* the image, then the canvases */
    clove_gfx_target *target[2];
    if (!gt_shaders(t)) {
        return false;
    }
    cmip_pattern(texels);
    tex[0] = texture(t, CMIP_SIDE, CMIP_SIDE, CLOVE_GFX_FORMAT_RGBA8, texels, false);
    target[0] = canvas(t, CMIP_SIDE, texels, &tex[1]);
    target[1] = canvas(t, CMIP_SIDE, NULL, &tex[2]);
    if (tex[0] && target[0] && target[1]) {
        cmip_chain(t, tex[1]);
        cmip_drawn_in(t, tex[0], target[1], tex[2]);
        cmip_chain(t, tex[0]);
        cmip_frame(t, tex, (int)(sizeof tex / sizeof tex[0]));
        cmip_level0(t, target, (int)(sizeof target / sizeof target[0]));
    }
    for (int i = 0; i < 2; i++) {
        t->gfx->target_free(target[i]);
    }
    for (int i = 0; i < (int)(sizeof tex / sizeof tex[0]); i++) {
        t->gfx->texture_free(tex[i]);
    }
    return true;
}

/* ---- deferred frees ---------------------------------------------------------- */

static const char SLOT_EFFECT[] =
    "extern Image other;\n"
    "vec4 effect(vec4 color, Image image, vec2 texture_coords, vec2 screen_cords ) {\n"
    "  return Texel(other, texture_coords);\n"
    "}\n";

enum { FREE_SIDE = 16, FREE_DRAWN = 40, FREE_STEP = 50, FREE_MID = 20 };

/* Draws with a new texture, buffer, canvas and shader, and frees all four
 * before end_frame. */
static void free_in_frame(gfx_test *t) {
    unsigned char red[FREE_SIDE * FREE_SIDE * GT_RGBA];
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_texture *color = NULL;
    clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_LOVE_2D, NULL, NULL, NULL};
    clove_gfx_reflection reflection;
    fill(red, FREE_SIDE * FREE_SIDE, TEXEL_RED);
    quad(v, 0, 0, FREE_SIDE, FREE_SIDE, WHITE);
    clove_gfx_texture *tex = texture(t, FREE_SIDE, FREE_SIDE, CLOVE_GFX_FORMAT_RGBA8, red, false);
    clove_gfx_buffer *buffer =
        t->gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_USAGE_STATIC, sizeof v, v);
    clove_gfx_target *target = canvas(t, FREE_SIDE, NULL, &color);
    clove_gfx_shader *shader = t->gfx->shader_new(&desc, &reflection, NULL);
    gt_check(t, buffer && shader, "a buffer and a shader");
    frame_begin(t, target, FREE_SIDE, FREE_SIDE);
    clove_gfx_builtins b;
    builtins(t, &b, 0, 0, 1.0f, 1.0f, 1.0f);
    draw(t, shader, buffer, 0, tex, &b);
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    draw_texture(t, color, 0, 0, FREE_DRAWN, FREE_DRAWN, 1.0f);
    t->gfx->texture_free(tex);
    t->gfx->buffer_free(buffer);
    t->gfx->target_free(target);
    t->gfx->texture_free(color);
    t->gfx->shader_free(shader);
    gt_check_counter(t, gt_stat("deferred_pending") >= 1, "frees wait for the GPU");
    frame_read(t);
    probe(t, FREE_MID, FREE_MID, RED, "the frame drawn with what it freed");
}

/* A shader's extra slot samples a texture that is then freed: white. */
static void free_slot_texture(gfx_test *t) {
    unsigned char blue[FREE_SIDE * FREE_SIDE * GT_RGBA];
    clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_LOVE_2D, NULL, SLOT_EFFECT, NULL};
    clove_gfx_reflection reflection;
    fill(blue, FREE_SIDE * FREE_SIDE, TEXEL_BLUE);
    clove_gfx_texture *tex = texture(t, FREE_SIDE, FREE_SIDE, CLOVE_GFX_FORMAT_RGBA8, blue, false);
    clove_gfx_shader_result result = {CLOVE_GFX_SHADER_OK, NULL, NULL, NULL};
    clove_gfx_shader *shader = t->gfx->shader_new(&desc, &reflection, &result);
    if (!gt_check(t, shader != NULL, "a shader with an extra sampler")) {
        printf("  shader_new: %s\n", gt_result_log(&result, "(no log)"));
        gt_result_free(&result);
        return;
    }
    gt_result_free(&result);
    t->gfx->shader_texture(shader, 1, tex);
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    clove_gfx_shader *image = t->image;
    t->image = shader;
    draw_texture(t, NULL, 0, 0, FREE_DRAWN, FREE_DRAWN, 1.0f);
    t->gfx->texture_free(tex);
    draw_texture(t, NULL, FREE_STEP, 0, FREE_DRAWN, FREE_DRAWN, 1.0f);
    t->image = image;
    frame_read(t);
    probe(t, FREE_MID, FREE_MID, BLUE, "the slot's texture before its free");
    /* An unset extra slot samples the 1x1 white texture (docs 5.14). */
    gt_expect(t, FREE_STEP + FREE_MID, FREE_MID, TEXEL_WHITE, GT_EXACT,
              "after the free the slot samples white, as an unset slot");
    t->gfx->shader_free(shader);
}

/* target_free of the bound canvas binds the screen. */
static void free_bound_canvas(gfx_test *t) {
    clove_gfx_texture *color = NULL;
    clove_gfx_target *target = canvas(t, FREE_SIDE, NULL, &color);
    frame_begin(t, target, FREE_SIDE, FREE_SIDE);
    t->gfx->target_free(target);
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    gt_rect(t, 0, FREE_STEP, FREE_DRAWN, FREE_DRAWN, GREEN);
    t->gfx->texture_free(color);
    frame_read(t);
    probe(t, FREE_MID, FREE_STEP + FREE_MID, GREEN, "draws after it reach the screen");
}

static bool test_deferred_free(gfx_test *t) {
    if (!gt_shaders(t)) {
        return false;
    }
    free_in_frame(t);
    free_slot_texture(t);
    free_bound_canvas(t);
    t->gfx->begin_frame();
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    frame_begin(t, CLOVE_GFX_SCREEN, t->width, t->height);
    counter(t, "deferred_pending", 0);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    return true;
}

/* ---- ownership at shutdown ------------------------------------------------ */

/* The game's objects for free_after_shutdown: drawn with in one frame. */
typedef struct {
    clove_gfx_buffer *buffer;
    clove_gfx_texture *texture;
    clove_gfx_texture *color[2];
    clove_gfx_target *target[2];
    clove_gfx_shader *shader;
} owned;

static bool owned_make(gfx_test *t, owned *o) {
    unsigned char red[FREE_SIDE * FREE_SIDE * GT_RGBA];
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_LOVE_2D, NULL, NULL, NULL};
    clove_gfx_reflection reflection;
    fill(red, FREE_SIDE * FREE_SIDE, TEXEL_RED);
    quad(v, 0, 0, FREE_SIDE, FREE_SIDE, WHITE);
    o->buffer = t->gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_USAGE_DYNAMIC, sizeof v, v);
    o->texture = texture(t, FREE_SIDE, FREE_SIDE, CLOVE_GFX_FORMAT_RGBA8, red, false);
    o->target[0] = canvas(t, FREE_SIDE, NULL, &o->color[0]);
    o->target[1] = canvas(t, FREE_SIDE, NULL, &o->color[1]);
    o->shader = t->gfx->shader_new(&desc, &reflection, NULL);
    return gt_check(t, o->buffer && o->texture && o->target[1] && o->shader, "the objects");
}

/* Each canvas gets a draw of the buffer with the texture. */
static void owned_draw(gfx_test *t, const owned *o) {
    clove_gfx_builtins b;
    t->gfx->begin_frame();
    for (int i = 0; i < 2; i++) {
        gt_bind(t, o->target[i], FREE_SIDE, FREE_SIDE);
        builtins(t, &b, 0, 0, 1.0f, 1.0f, 1.0f);
        draw(t, o->shader, o->buffer, 0, o->texture, &b);
    }
    gt_bind(t, CLOVE_GFX_SCREEN, t->width, t->height);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
}

/* Section 1's ownership rule: shutdown leaves the game's objects alone and
 * a free after it destroys at once, never twice; a colour freed while its
 * canvas lived goes with the shutdown. */
static bool test_free_after_shutdown(gfx_test *t) {
    clove_gfx_init_desc desc = {"gfx_test", GT_WIDTH, GT_HEIGHT, gt_hidden_flags(), 0, 0};
    struct SDL_Window *window = NULL;
    owned o;
    if (!owned_make(t, &o)) {
        return false;
    }
    owned_draw(t, &o);
    t->gfx->texture_free(o.color[1]); /* waits for its canvas */
    t->gfx->shutdown();
    t->gfx->shader_free(o.shader);
    t->gfx->buffer_free(o.buffer);
    t->gfx->texture_free(o.texture);
    t->gfx->target_free(o.target[0]);
    t->gfx->texture_free(o.color[0]);
    t->gfx->target_free(o.target[1]);
    if (!gt_check(t, t->gfx->init(&desc, &window), "init again after the frees")) {
        return false;
    }
    t->gfx->begin_frame();
    counter(t, "deferred_pending", 0);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    return true;
}

/* Objects of an earlier init() (the ownership rule, GL's epochs): after a
 * shutdown and a new init(), a draw with them, set_target() of their canvas
 * and a write into their buffer are refused; their frees destroy at once. */
static void across_inits_use(gfx_test *t, const owned *o, clove_gfx_target *fresh) {
    enum { MID = FREE_SIDE / 2 };
    clove_gfx_vertex_2d v[QUAD];
    clove_gfx_builtins b;
    frame_begin(t, fresh, FREE_SIDE, FREE_SIDE);
    builtins(t, &b, 0, 0, 1.0f, 1.0f, 1.0f);
    draw(t, o->shader, o->buffer, 0, o->texture, &b); /* the old red texture: refused */
    quad(v, 0, 0, FREE_SIDE, FREE_SIDE, WHITE);
    t->gfx->buffer_write(o->buffer, 0, v, sizeof v, 0);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, fresh, FREE_SIDE, FREE_SIDE)) {
        probe(t, MID, MID, BLACK, "a draw with an earlier init()'s objects is refused");
    }
    t->gfx->begin_frame();
    t->gfx->set_target(o->target[0]); /* refused: the new canvas stays bound */
    t->gfx->clear(CLOVE_GFX_CLEAR_COLOR, RED, 1.0f);
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    if (gt_read(t, fresh, FREE_SIDE, FREE_SIDE)) {
        probe(t, MID, MID, RED, "set_target of an earlier init()'s canvas is refused");
    }
}

static bool test_objects_across_inits(gfx_test *t) {
    clove_gfx_init_desc desc = {"gfx_test", GT_WIDTH, GT_HEIGHT, gt_hidden_flags(), 0, 0};
    struct SDL_Window *window = NULL;
    clove_gfx_texture *color = NULL;
    owned o;
    if (!owned_make(t, &o)) {
        return false;
    }
    owned_draw(t, &o);
    t->gfx->shutdown();
    if (!gt_check(t, t->gfx->init(&desc, &window), "init again")) {
        return false;
    }
    clove_gfx_target *fresh = canvas(t, FREE_SIDE, NULL, &color);
    if (gt_check(t, fresh != NULL, "a canvas of the new init()")) {
        across_inits_use(t, &o, fresh);
    }
    t->gfx->shader_free(o.shader);
    t->gfx->buffer_free(o.buffer);
    t->gfx->texture_free(o.texture);
    for (int i = 0; i < 2; i++) {
        t->gfx->target_free(o.target[i]);
        t->gfx->texture_free(o.color[i]);
    }
    t->gfx->target_free(fresh);
    t->gfx->texture_free(color);
    t->gfx->begin_frame();
    counter(t, "deferred_pending", 0); /* the reads waited; the old objects went at once */
    t->gfx->end_frame(CLOVE_GFX_OFFSCREEN);
    return true;
}

const gt_case gt_cases_resources[] = {
    {"buffer_rename", "B", 0, test_buffer_rename, 0},
    {"ring_reuse", "B", 0, test_ring_reuse, GT_TRAIT_RING},
    {"buffer_across_frames", "B", 0, test_buffer_across_frames, 0},
    {"stream_alloc", "B", 0, test_stream_alloc, 0},
    {"texture_write_after_use", "B", 0, test_texture_write_after_use, 0},
    {"texture_formats", "B", 0, test_texture_formats, 0},
    {"texture_new_zeros", "B", 0, test_texture_new_zeros, 0},
    {"mipmaps", "B", 0, test_mipmaps, 0},
    {"canvas_mipmaps", "B", 0, test_canvas_mipmaps, 0},
    {"samplers", "B", 0, test_samplers, 0},
    {"deferred_free", "B", 0, test_deferred_free, 0},
    {"free_after_shutdown", "B", 0, test_free_after_shutdown, 0},
    {"objects_across_inits", "B", 0, test_objects_across_inits, 0},
};
const int gt_cases_resources_count =
    (int)(sizeof gt_cases_resources / sizeof gt_cases_resources[0]);
