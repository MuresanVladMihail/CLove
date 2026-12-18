/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "graphics_geometry.h"
#include "graphics_args.h"
#include "../include/geometry.h"

static bool readFillMode(struct fh_value *value, bool *filled) {
    if (!fh_is_string(value))
        return false;
    const char *name = fh_get_string(value);
    *filled = strcmp(name, "fill") == 0;
    return *filled || strcmp(name, "line") == 0;
}

static int readShapeArgs(struct fh_program *prog, struct fh_value *args, int count, bool *filled) {
    if (count < 4 || !readFillMode(&args[0], filled))
        return fh_set_error(prog, "Expected 'line' or 'fill', x, y and a size");
    for (int i = 1; i < count && i < 10; i++) {
        if (i >= 4 && fh_is_null(&args[i]))
            continue;
        if (!graphics_isFloat(&args[i]))
            return fh_set_error(prog, "Expected a finite number at argument %d", i + 1);
    }
    return 0;
}

static int fn_love_geometry_circle(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    bool filled;
    int status = readShapeArgs(prog, args, n_args, &filled);
    if (status)
        return status;
    if (n_args > 4 && !fh_is_null(&args[4]) && !graphics_isIntegerInRange(&args[4], 3, UINT16_MAX))
        return fh_set_error(prog, "Expected an integer circle segment count between 3 and %u", (unsigned)UINT16_MAX);

    float x = (float)fh_get_number(&args[1]);
    float y = (float)fh_get_number(&args[2]);
    float radius = (float)fh_get_number(&args[3]);
    if (radius < 0)
        return fh_set_error(prog, "Expected a non-negative radius");
    uint32_t segments = (uint32_t)fh_optnumber(args, n_args, 4, 12);
    float rotation = (float)fh_optnumber(args, n_args, 5, 0);
    float sx = (float)fh_optnumber(args, n_args, 6, 1);
    float sy = (float)fh_optnumber(args, n_args, 7, sx);
    float ox = (float)fh_optnumber(args, n_args, 8, 0);
    float oy = (float)fh_optnumber(args, n_args, 9, ox);

    if (filled)
        graphics_geometry_fillCircle(x, y, radius, segments, rotation, sx, sy, ox, oy);
    else
        graphics_geometry_lineCircle(x, y, radius, segments, rotation, sx, sy, ox, oy);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_geometry_rectangle(struct fh_program *prog,
                                      struct fh_value *ret, struct fh_value *args, int n_args) {
    bool filled;
    int status = readShapeArgs(prog, args, n_args, &filled);
    if (status)
        return status;
    float x = (float)fh_get_number(&args[1]);
    float y = (float)fh_get_number(&args[2]);
    float w = (float)fh_get_number(&args[3]);
    float h = (float)fh_optnumber(args, n_args, 4, w);
    float rotation = (float)fh_optnumber(args, n_args, 5, 0);
    float sx = (float)fh_optnumber(args, n_args, 6, 1);
    float sy = (float)fh_optnumber(args, n_args, 7, sx);
    float ox = (float)fh_optnumber(args, n_args, 8, 0);
    float oy = (float)fh_optnumber(args, n_args, 9, ox);

    graphics_geometry_rectangle(filled, x, y, w, h, rotation, sx, sy, ox, oy);
    *ret = fh_new_null();
    return 0;
}

typedef enum { POINTS, LINE, POLYGON_LINE, POLYGON_FILL } PathMode;

static int drawPath(struct fh_program *prog, struct fh_value *ret, struct fh_value *input, PathMode mode) {
    if (!fh_is_array(input))
        return fh_set_error(prog, "Expected a flat array of x, y pairs");
    struct fh_array *path = GET_VAL_ARRAY(input);
    uint32_t count = path->len / 2;
    uint32_t minimum = mode == POINTS ? 1 : mode == POLYGON_FILL ? 3 : 2;
    if (path->len % 2 || count < minimum || count > INT_MAX / 3)
        return fh_set_error(prog, "Expected at least %u complete x, y pairs", minimum);

    float *vertices = calloc(path->len, sizeof(*vertices));
    if (!vertices)
        return fh_set_error(prog, "out of memory");
    for (uint32_t i = 0; i < path->len; i++) {
        if (!graphics_isFloat(&path->items[i])) {
            free(vertices);
            return fh_set_error(prog, "Expected a finite coordinate at index %u", i);
        }
        vertices[i] = (float)fh_get_number(&path->items[i]);
    }

    if (mode == POINTS)
        graphics_geometry_points(vertices, count);
    else if (mode == LINE)
        graphics_geometry_line(vertices, count);
    else
        graphics_geometry_polygon(mode == POLYGON_FILL, vertices, count);
    free(vertices);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_geometry_points(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.geometry.points(): expected one coordinate array");
    return drawPath(prog, ret, &args[0], POINTS);
}

static int fn_love_geometry_line(struct fh_program *prog,
                                 struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.geometry.line(): expected one coordinate array");
    return drawPath(prog, ret, &args[0], LINE);
}

static int fn_love_geometry_polygon(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    bool filled;
    if (n_args < 2 || !readFillMode(&args[0], &filled))
        return fh_set_error(
            prog, "love.geometry.polygon(): expected 'fill' or 'line' and a coordinate array");
    return drawPath(prog, ret, &args[1], filled ? POLYGON_FILL : POLYGON_LINE);
}

static int fn_love_geometry_setLineWidth(struct fh_program *prog,
                                         struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1 || !graphics_isFloat(&args[0]) || (float)fh_get_number(&args[0]) <= 0)
        return fh_set_error(prog, "Expected a positive line width");
    graphics_geometry_setLineWidth((float)fh_get_number(&args[0]));
    *ret = fh_new_null();
    return 0;
}

static int fn_love_geometry_getLineWidth(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    *ret = fh_new_number(graphics_geometry_getLineWidth());
    return 0;
}

#define DEF_FN(name) { #name, fn_##name }
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_geometry_circle),
    DEF_FN(love_geometry_rectangle),
    DEF_FN(love_geometry_points),
    DEF_FN(love_geometry_line),
    DEF_FN(love_geometry_polygon),
    DEF_FN(love_geometry_setLineWidth),
    DEF_FN(love_geometry_getLineWidth),
};

void fh_graphics_geometry_register(struct fh_program *prog) {
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs)/sizeof(c_funcs[0]));
}
