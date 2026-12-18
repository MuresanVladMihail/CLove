/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* Compile-only check of the draft graphics backend interface
 * (src/graphics/backend/backend.h). tests/gfx_backend/check.sh compiles it
 * as strict C99 with every warning an error; nothing runs.
 *
 * It fills a complete function table positionally, so a function added,
 * removed or reordered in the header without this file following fails to
 * compile (-Wmissing-field-initializers, incompatible pointer types), and it
 * pins the layouts a backend's shaders and vertex descriptors depend on. */

#include "../../src/graphics/backend/backend.h"

#include <stddef.h>

/* C99 has no _Static_assert: a negative array size fails instead. */
#define CHECK(name, condition) typedef char check_##name[(condition) ? 1 : -1]

enum {
    MATRIX_FLOATS = 16,
    RGBA_FLOATS = 4,
    FUNCTIONS = 34,
    BUILTINS_BYTES = 240,
    TEXTURE_RECT_OFFSET = 192,
    SIZE_OFFSET = 208,
    COLOR_OFFSET = 224,
    VERTEX_2D_BYTES = 32,
    VERTEX_3D_BYTES = 36,
    COLOR_2D_OFFSET = 16,
    COLOR_3D_OFFSET = 20
};

CHECK(functions_counted,
      (sizeof(clove_gfx_backend) - sizeof(const char *)) == FUNCTIONS * sizeof(void (*)(void)));
CHECK(builtins_std140_size, sizeof(clove_gfx_builtins) == BUILTINS_BYTES);
CHECK(builtins_texture_rect, offsetof(clove_gfx_builtins, texture_rect) == TEXTURE_RECT_OFFSET);
CHECK(builtins_size, offsetof(clove_gfx_builtins, size) == SIZE_OFFSET);
CHECK(builtins_color, offsetof(clove_gfx_builtins, color) == COLOR_OFFSET);
CHECK(vertex_2d_size, sizeof(clove_gfx_vertex_2d) == VERTEX_2D_BYTES);
CHECK(vertex_2d_color, offsetof(clove_gfx_vertex_2d, color) == COLOR_2D_OFFSET);
CHECK(vertex_3d_size, sizeof(clove_gfx_vertex_3d) == VERTEX_3D_BYTES);
CHECK(vertex_3d_color, offsetof(clove_gfx_vertex_3d, color) == COLOR_3D_OFFSET);
CHECK(ring_alignment_power_of_two,
      (CLOVE_GFX_RING_ALIGNMENT & (CLOVE_GFX_RING_ALIGNMENT - 1)) == 0);

/* Device */
static bool init(const clove_gfx_init_desc *desc, struct SDL_Window **window) {
    (void)desc;
    *window = NULL;
    return false;
}
static void shutdown_backend(void) {}
static void caps(clove_gfx_caps *out) { (void)out; }
static void resize(int width, int height, int pixel_width, int pixel_height) {
    (void)width;
    (void)height;
    (void)pixel_width;
    (void)pixel_height;
}
static void set_vsync(int interval) { (void)interval; }

/* Frame */
static void begin_frame(void) {}
static void end_frame(clove_gfx_frame_end how) { (void)how; }
static bool read_pixels(clove_gfx_target *target, const clove_gfx_rect *rect, unsigned char *rgba) {
    (void)target;
    (void)rect;
    (void)rgba;
    return false;
}
static void device_projection(const float projection[MATRIX_FLOATS], const clove_gfx_target *target,
                              float out[MATRIX_FLOATS]) {
    (void)projection;
    (void)target;
    (void)out;
}
static void finish(void) {}

/* Buffers */
static clove_gfx_buffer *buffer_new(clove_gfx_buffer_kind kind, clove_gfx_usage usage, size_t size,
                                    const void *data) {
    (void)kind;
    (void)usage;
    (void)size;
    (void)data;
    return NULL;
}
static void buffer_write(clove_gfx_buffer *buffer, size_t offset, const void *data, size_t size,
                         uint32_t flags) {
    (void)buffer;
    (void)offset;
    (void)data;
    (void)size;
    (void)flags;
}
static void buffer_free(clove_gfx_buffer *buffer) { (void)buffer; }
static void *stream_alloc(clove_gfx_buffer_kind kind, size_t size, clove_gfx_buffer **buffer,
                          size_t *offset) {
    (void)kind;
    (void)size;
    *buffer = NULL;
    *offset = 0;
    return NULL;
}

/* Textures */
static clove_gfx_texture *texture_new(const clove_gfx_texture_desc *desc) {
    (void)desc;
    return NULL;
}
static void texture_write(clove_gfx_texture *texture, const clove_gfx_rect *rect,
                          const void *pixels) {
    (void)texture;
    (void)rect;
    (void)pixels;
}
static void texture_mipmaps(clove_gfx_texture *texture) { (void)texture; }
static void texture_sampler(clove_gfx_texture *texture, const clove_gfx_sampler *sampler) {
    (void)texture;
    (void)sampler;
}
static void texture_free(clove_gfx_texture *texture) { (void)texture; }

/* Targets */
static clove_gfx_target *target_new(clove_gfx_texture *color, bool depth) {
    (void)color;
    (void)depth;
    return NULL;
}
static void target_free(clove_gfx_target *target) { (void)target; }
static void set_target(clove_gfx_target *target) { (void)target; }
static void clear(uint32_t flags, const float rgba[RGBA_FLOATS], float depth) {
    (void)flags;
    (void)rgba;
    (void)depth;
}

/* State */
static void viewport(const clove_gfx_rect *rect) { (void)rect; }
static void scissor(const clove_gfx_rect *rect) { (void)rect; }
static void blend(clove_gfx_blend mode) { (void)mode; }
static void color_mask(bool r, bool g, bool b, bool a) {
    (void)r;
    (void)g;
    (void)b;
    (void)a;
}
static void depth(bool test, bool write, clove_gfx_compare compare) {
    (void)test;
    (void)write;
    (void)compare;
}

/* Shaders */
static clove_gfx_shader *shader_new(const clove_gfx_shader_desc *desc,
                                    clove_gfx_reflection *reflection,
                                    clove_gfx_shader_result *result) {
    (void)desc;
    (void)reflection;
    (void)result;
    return NULL;
}
static void shader_free(clove_gfx_shader *shader) { (void)shader; }
static void shader_use(clove_gfx_shader *shader) { (void)shader; }
static void shader_uniform(clove_gfx_shader *shader, int index, int first, int count,
                           const void *data) {
    (void)shader;
    (void)index;
    (void)first;
    (void)count;
    (void)data;
}
static void shader_texture(clove_gfx_shader *shader, int slot, clove_gfx_texture *texture) {
    (void)shader;
    (void)slot;
    (void)texture;
}

/* Draw */
static void draw(const clove_gfx_draw *d) { (void)d; }

/* Positional on purpose: see the comment at the top. */
const clove_gfx_backend check_backend = {"check",
                                         init,
                                         shutdown_backend,
                                         caps,
                                         resize,
                                         set_vsync,
                                         begin_frame,
                                         end_frame,
                                         read_pixels,
                                         device_projection,
                                         finish,
                                         buffer_new,
                                         buffer_write,
                                         buffer_free,
                                         stream_alloc,
                                         texture_new,
                                         texture_write,
                                         texture_mipmaps,
                                         texture_sampler,
                                         texture_free,
                                         target_new,
                                         target_free,
                                         set_target,
                                         clear,
                                         viewport,
                                         scissor,
                                         blend,
                                         color_mask,
                                         depth,
                                         shader_new,
                                         shader_free,
                                         shader_use,
                                         shader_uniform,
                                         shader_texture,
                                         draw};
