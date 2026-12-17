/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "graphics_mesh.h"

#include "graphics_args.h"
#include "image.h"
#include "../include/mesh.h"

enum { POSITION_UV_COMPONENTS = 4, MAX_VERTEX_COMPONENTS = 8 };

static float colorChannel(struct fh_array *vertex, int channel) {
    return (float)fh_optnumber(vertex->items, vertex->len, POSITION_UV_COMPONENTS + channel, 255) / 255.0f;
}

static bool readVertex(struct fh_value *value, graphics_Vertex *out) {
    if (!fh_is_array(value))
        return false;
    struct fh_array *vertex = GET_VAL_ARRAY(value);
    if (vertex->len < POSITION_UV_COMPONENTS || vertex->len > MAX_VERTEX_COMPONENTS)
        return false;
    for (uint32_t i = 0; i < vertex->len; i++) {
        if (i >= POSITION_UV_COMPONENTS && fh_is_null(&vertex->items[i]))
            continue;
        if (!graphics_isFloat(&vertex->items[i]))
            return false;
    }

    out->pos.x = (float)fh_get_number(&vertex->items[0]);
    out->pos.y = (float)fh_get_number(&vertex->items[1]);
    out->uv.x = (float)fh_get_number(&vertex->items[2]);
    out->uv.y = (float)fh_get_number(&vertex->items[3]);
    out->color.x = colorChannel(vertex, 0);
    out->color.y = colorChannel(vertex, 1);
    out->color.z = colorChannel(vertex, 2);
    out->color.w = colorChannel(vertex, 3);
    return true;
}

static int readVertices(struct fh_program *prog, struct fh_array *input, graphics_Vertex **out) {
    if (!input->len || input->len > INT_MAX || (size_t)input->len > PTRDIFF_MAX / sizeof(**out))
        return fh_set_error(prog, "Invalid mesh vertex count");
    graphics_Vertex *vertices = malloc(input->len * sizeof(*vertices));
    if (!vertices)
        return fh_set_error(prog, "out of memory");
    for (uint32_t i = 0; i < input->len; i++) {
        if (!readVertex(&input->items[i], &vertices[i])) {
            free(vertices);
            return fh_set_error(prog, "Expected [x, y, u, v] with optional RGBA at vertex %u", i);
        }
    }
    *out = vertices;
    return 0;
}

static int readIndices(struct fh_program *prog, struct fh_array *input, int vertexCount, unsigned int **out) {
    if (input->len > INT_MAX || (size_t)input->len > PTRDIFF_MAX / sizeof(**out))
        return fh_set_error(prog, "Invalid mesh index count");
    unsigned int *indices = input->len ? malloc(input->len * sizeof(*indices)) : NULL;
    if (input->len && !indices)
        return fh_set_error(prog, "out of memory");
    for (uint32_t i = 0; i < input->len; i++) {
        if (!graphics_isIntegerInRange(&input->items[i], 0, vertexCount - 1)) {
            free(indices);
            return fh_set_error(prog, "Expected an integer mesh index in [0, %d] at %u", vertexCount - 1, i);
        }
        indices[i] = (unsigned int)fh_get_number(&input->items[i]);
    }
    *out = indices;
    return 0;
}

static void mesh_gc(void *data) {
    graphics_Mesh_free(data);
    free(data);
}

static int fn_love_graphics_newMesh(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 2 || !fh_is_array(&args[0]) || !fh_is_array(&args[1]))
        return fh_set_error(prog, "Expected an array of vertices and an array of indices");
    if (n_args > 2 && !fh_is_null(&args[2]) && !fh_is_string(&args[2]))
        return fh_set_error(prog, "Expected a mesh draw mode string");

    const char *name = fh_optstring(args, n_args, 2, "fan");
    graphics_MeshDrawMode mode;
    if (strcmp(name, "fan") == 0)
        mode = graphics_MeshDrawMode_fan;
    else if (strcmp(name, "strip") == 0)
        mode = graphics_MeshDrawMode_strip;
    else if (strcmp(name, "triangles") == 0)
        mode = graphics_MeshDrawMode_triangles;
    else if (strcmp(name, "points") == 0)
        mode = graphics_MeshDrawMode_points;
    else
        return fh_set_error(prog, "Unknown mesh draw mode '%s'", name);

    struct fh_array *positions = GET_VAL_ARRAY(&args[0]);
    struct fh_array *order = GET_VAL_ARRAY(&args[1]);
    graphics_Vertex *vertices;
    unsigned int *indices;
    int status = readVertices(prog, positions, &vertices);
    if (status)
        return status;
    status = readIndices(prog, order, (int)positions->len, &indices);
    if (status) {
        free(vertices);
        return status;
    }

    graphics_Mesh *mesh = malloc(sizeof(*mesh));
    if (mesh)
        graphics_Mesh_new(mesh, (int)positions->len, vertices, (int)order->len, indices, mode);
    free(vertices);
    free(indices);
    if (!mesh)
        return fh_set_error(prog, "out of memory");

    *ret = fh_new_c_obj(prog, mesh, mesh_gc, FH_GRAPHICS_MESH);
    if (fh_is_null(ret)) {
        mesh_gc(mesh);
        return fh_set_error(prog, "out of memory");
    }
    return 0;
}

static int fn_love_mesh_setTexture(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2 || !fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_MESH))
        return fh_set_error(prog, "Expected a mesh and a texture");
    if (!fh_is_c_obj_of_type(&args[1], FH_IMAGE_TYPE) && !fh_is_null(&args[1]))
        return fh_set_error(prog, "Expected image or null");

    fh_image_t *image = fh_is_null(&args[1]) ? NULL : fh_get_c_obj_value(&args[1]);
    graphics_Mesh_setTexture(fh_get_c_obj_value(&args[0]), image ? image->img : NULL);
    fh_get_c_obj(&args[0])->retained = args[1];
    *ret = fh_new_null();
    return 0;
}

static int fn_love_mesh_setVertices(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2 || !fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_MESH) || !fh_is_array(&args[1]))
        return fh_set_error(prog, "Expected mesh and array of vertices");

    graphics_Mesh *mesh = fh_get_c_obj_value(&args[0]);
    struct fh_array *input = GET_VAL_ARRAY(&args[1]);
    if (mesh->indexCount && mesh->maxIndex >= input->len)
        return fh_set_error(prog, "Existing mesh indices exceed the new vertex count");
    graphics_Vertex *vertices;
    int status = readVertices(prog, input, &vertices);
    if (status)
        return status;
    graphics_Mesh_setVertices(mesh, vertices, (int)input->len);
    free(vertices);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_mesh_setIndices(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2 || !fh_is_c_obj_of_type(&args[0], FH_GRAPHICS_MESH) || !fh_is_array(&args[1]))
        return fh_set_error(prog, "Expected mesh and array of indices");

    graphics_Mesh *mesh = fh_get_c_obj_value(&args[0]);
    struct fh_array *input = GET_VAL_ARRAY(&args[1]);
    unsigned int *indices;
    int status = readIndices(prog, input, mesh->vertexCount, &indices);
    if (status)
        return status;
    graphics_Mesh_setIndices(mesh, indices, (int)input->len);
    free(indices);
    *ret = fh_new_null();
    return 0;
}

#define DEF_FN(name) { #name, fn_##name }
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_graphics_newMesh),
    DEF_FN(love_mesh_setVertices),
    DEF_FN(love_mesh_setIndices),
    DEF_FN(love_mesh_setTexture),
};

void fh_graphics_mesh_register(struct fh_program *prog) {
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs)/sizeof(c_funcs[0]));
}
