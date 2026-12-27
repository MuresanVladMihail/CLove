// Instances own their transform. Only a live scene can lend them mesh data.
#include "scene.h"
#include "../3rdparty/FH/src/value.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const SceneMesh *mesh;
    uint64_t revision;
    b3Vec3 position;
    b3Quat rotation;
    float scale;
} Instance;

#define MODEL_FN(name)                                                                                       \
    static int name(struct fh_program *prog, struct fh_value *ret, struct fh_value *args, int n)

MODEL_FN(model_new) {
    if ((n != 1 && n != 2) || !fh_is_string(args) || (n == 2 && !fh_is_string(args + 1)))
        return fh_set_error(prog, "model.new expects a mesh name or GLB path and optional mesh name");
    const char *key = fh_get_string(args);
    const char *suffix = strrchr(key, '.');
    const char *file = n == 2 || (suffix && !strcmp(suffix, ".glb")) ? key : NULL;
    const char *name = n == 2 ? fh_get_string(args + 1) : (file ? NULL : key);
    if (!scene_revision() && file && !scene_load(file)) return fh_set_error(prog, "Cannot load %s", file);
    const SceneMesh *mesh = view_mesh(file, name);
    if (!mesh) return fh_set_error(prog, "Cannot resolve %s. Specify a mesh for a multi-mesh GLB.", key);
    Instance *m = calloc(1, sizeof *m);
    if (!m) return fh_set_error(prog, "Out of memory");
    m->mesh = mesh;
    m->revision = scene_revision();
    m->rotation.s = 1;
    m->scale = 1;
    *ret = fh_new_c_obj(prog, m, free, FH_SCENE_MODEL);
    if (!fh_is_c_obj(ret)) {
        free(m);
        return fh_set_error(prog, "Out of memory");
    }
    return 0;
}

static Instance *instance(struct fh_value *args, int n, int expected) {
    if (n != expected || !fh_is_c_obj_of_type(args, FH_SCENE_MODEL)) return NULL;
    Instance *m = fh_get_c_obj_value(args);
    if (m->revision != scene_revision() || !view_mesh_live(m->mesh)) return NULL;
    for (int i = 1; i < n; i++)
        if (!fh_is_number(args + i) || !isfinite((float)fh_get_number(args + i))) return NULL;
    return m;
}
#define INSTANCE(count)                                                                                      \
    Instance *m = instance(args, n, count);                                                                  \
    if (!m) return fh_set_error(prog, "%s: invalid arguments or stale model", __func__);                     \
    *ret = *args
#define NUMBER(i) ((float)fh_get_number(&args[i]))

MODEL_FN(setPosition) {
    INSTANCE(4);
    m->position = (b3Vec3){NUMBER(1), NUMBER(2), NUMBER(3)};
    return 0;
}
MODEL_FN(setRotation) {
    INSTANCE(4);
    b3Quat pitch = b3MakeQuatFromAxisAngle((b3Vec3){1, 0, 0}, NUMBER(1));
    b3Quat yaw = b3MakeQuatFromAxisAngle((b3Vec3){0, 1, 0}, -NUMBER(2));
    b3Quat roll = b3MakeQuatFromAxisAngle((b3Vec3){0, 0, 1}, NUMBER(3));
    m->rotation = b3MulQuat(b3MulQuat(yaw, pitch), roll);
    return 0;
}
MODEL_FN(setScale) {
    INSTANCE(2);
    if (NUMBER(1) <= 0) return fh_set_error(prog, "Scale must be positive");
    m->scale = NUMBER(1);
    return 0;
}
MODEL_FN(draw) {
    INSTANCE(1);
    if (!view_draw_mesh(m->mesh, m->position, m->rotation, m->scale, 0))
        return fh_set_error(prog, "Draw models between scene.begin and scene.finish");
    return 0;
}

// love.model.unload(file) -> bool. Models made from the file are stale after it.
MODEL_FN(model_unload) {
    if (n != 1 || !fh_is_string(args)) return fh_set_error(prog, "model.unload expects a GLB path");
    *ret = fh_new_bool(view_unload(fh_get_string(args)));
    return 0;
}

void model_register(struct fh_program *prog) {
    static const struct fh_named_c_func api[] = {{"love_model_new", model_new},
                                                 {"love_model_unload", model_unload},
                                                 {"love_model_setPosition", setPosition},
                                                 {"love_model_setRotation", setRotation},
                                                 {"love_model_setScale", setScale},
                                                 {"love_model_draw", draw},
                                                 {"love_graphics_drawModel", draw}};
    fh_add_c_funcs(prog, api, sizeof api / sizeof api[0]);
}
