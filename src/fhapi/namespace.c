// Expose the C callbacks as love.graphics.draw and image:draw. The binding
// tables register them under internal flat names, which are taken out of FH's
// function table once love.* is built, so love.area.name is the one spelling a
// script can use. No script wrappers, per-frame string creation or second
// hand-maintained function catalogue.
#include "../3rdparty/FH/src/program.h"
#include "../include/physics.h"
#include "love.h"
#include "audio.h"
#include "graphics_batch.h"
#include "graphics_bitmapfont.h"
#include "graphics_canvas.h"
#include "graphics_font.h"
#include "graphics_mesh.h"
#include "graphics_particlesystem.h"
#include "graphics_quad.h"
#include "graphics_shader.h"
#include "image.h"
#include "nav.h"
#include "physics.h"
#include "tween.h"
#include "ui.h"
#ifdef CLOVE_3D
#include "../scene3d/scene.h"
#endif
#include <string.h>

// The backing registry is a GC root that scripts cannot rebind by replacing
// love.image, etc. A native resource retains its prototype for its lifetime.
static const char registry_name[] = "$clove.methods";
enum { JOINT_METHOD_BASE = 100 };
static const char *joint_modules[] = {
    [physics_JointType_distance] = "distancejoint",
    [physics_JointType_revolute] = "revolutejoint",
    [physics_JointType_prismatic] = "prismaticjoint",
    [physics_JointType_mouse] = "mousejoint",
    [physics_JointType_weld] = "weldjoint",
    [physics_JointType_wheel] = "wheeljoint",
    [physics_JointType_motor] = "motorjoint",
    [physics_JointType_friction] = "frictionjoint",
    [physics_JointType_rope] = "ropejoint"
};

static struct fh_map *methods_for(struct fh_program *prog, int type, void *ptr) {
    if (type < 0) return NULL; // FH files, timers and other built-ins
    if (type == FH_PHYSICS_JOINT && ptr)
        type = JOINT_METHOD_BASE + ((physics_Joint *)ptr)->type;
    struct fh_value *registry = fh_get_global_var(prog, registry_name);
    struct fh_value key = fh_new_integer(type), value;
    if (!registry || fh_get_map_value(registry, &key, &value) < 0) return NULL;
    return GET_VAL_MAP(&value);
}

static struct fh_value module(struct fh_program *prog, struct fh_value parent, const char *name) {
    struct fh_value key = fh_new_string(prog, name), child;
    if (!fh_is_map(&parent) || !fh_is_string(&key)) return fh_new_null();
    if (fh_get_map_value(&parent, &key, &child) < 0) {
        child = fh_new_map(prog);
        if (!fh_is_map(&child) || fh_add_map_entry(prog, &parent, &key, &child) < 0)
            return fh_new_null();
    }
    return child;
}

static int expose(struct fh_program *prog, struct fh_value root, const struct named_c_func *entry) {
    const char *name = entry->name + strlen("love_");
    const char *sep = strchr(name, '_');
    struct fh_value target = root;
    if (sep) {
        char area[64];
        size_t len = sep - name;
        if (len >= sizeof area) return fh_set_error(prog, "API module name too long");
        memcpy(area, name, len);
        area[len] = '\0';
        target = module(prog, root, area);
        name = sep + 1;
        // Keep compound UI names such as begin_window intact.
        if (strcmp(area, "graphics") == 0 && strncmp(name, "batch_", 6) == 0) {
            target = module(prog, target, "batch");
            name += 6;
        }
    }
    if (!fh_is_map(&target)) return fh_set_error(prog, "Invalid namespace for %s", entry->name);
    struct fh_value key = fh_new_string(prog, name), fn = fh_new_c_func(entry->func);
    return fh_add_map_entry(prog, &target, &key, &fn);
}

static int register_methods(struct fh_program *prog, struct fh_value registry, int type,
                            struct fh_value methods) {
    if (!fh_is_map(&methods)) return fh_set_error(prog, "Missing method table");
    struct fh_value key = fh_new_integer(type);
    return fh_add_map_entry(prog, &registry, &key, &methods);
}

int fh_namespace_register(struct fh_program *prog) {
    struct fh_value root = fh_new_map(prog), registry = fh_new_map(prog);
    if (!fh_is_map(&root) || !fh_is_map(&registry) ||
        fh_add_global_var(prog, "love", &root) < 0 ||
        fh_add_global_var(prog, registry_name, &registry) < 0)
        return fh_set_error(prog, "Cannot allocate CLove namespaces");

    static const char api_prefix[] = "love_";
    stack_foreach(struct named_c_func, *, entry, &prog->c_funcs) {
        if (strncmp(entry->name, api_prefix, sizeof api_prefix - 1) != 0)
            continue;
        if (expose(prog, root, entry) < 0)
            return -1;
        // Only love.area.name reaches it from now on: a script that writes
        // the flat name gets "unknown variable or function".
        map_remove(&prog->c_funcs_map, entry->name);
    }

    static const struct { int type; const char *area; bool drawable; } objects[] = {
        {FH_AUDIO_STATIC_SOURCE_TYPE, "audio"}, {FH_AUDIO_STREAM_SOURCE_TYPE, "audio"},
        {FH_GRAPHICS_BATCH, "batch", true}, {FH_GRAPHICS_CANVAS, "canvas", true},
        {FH_GRAPHICS_MESH, "mesh", true}, {FH_GRAPHICS_PARTICLE, "particleSystem", true},
        {FH_IMAGE_TYPE, "image", true}, {FH_IMAGE_DATA_TYPE, "image"},
        {FH_BITMAP_FONT_TYPE, "font"}, {FH_FONT_TYPE, "font"},
        {FH_GRAPHICS_QUAD, "quad"}, {FH_GRAPHICS_SHADER, "shader"},
        {FH_UI_TYPE, "ui"}, {FH_TWEEN_TYPE, "tween"},
        {FH_PHYSICS_WORLD, "world"}, {FH_PHYSICS_BODY, "body"},
        {FH_PHYSICS_SHAPE, "shape"}, {FH_PHYSICS_FIXTURE, "fixture"},
        {FH_PHYSICS_CONTACT, "contact"}, {FH_PHYSICS_JOINT, "joint"},
        {FH_NAV_GRID, "nav"}, {FH_NAV_GRAPH, "nav"}, {FH_NAV_QUERY, "nav"},
#ifdef CLOVE_3D
        {FH_SCENE_MODEL, "model"},
#endif
    };
    struct fh_value graphics = module(prog, root, "graphics");
    struct fh_value draw_key = fh_new_string(prog, "draw"), draw;
    if (!fh_is_map(&graphics) || fh_get_map_value(&graphics, &draw_key, &draw) < 0)
        return fh_set_error(prog, "Missing graphics.draw");
    for (int i = 0; i < ARRAY_SIZE(objects); ++i) {
        struct fh_value parent = objects[i].type == FH_GRAPHICS_BATCH ? graphics : root;
        struct fh_value methods = module(prog, parent, objects[i].area);
        if (register_methods(prog, registry, objects[i].type, methods) < 0) return -1;
        if (objects[i].drawable && fh_add_map_entry(prog, &methods, &draw_key, &draw) < 0)
            return -1;
    }
    struct fh_value joint = module(prog, root, "joint");
    for (int i = 0; i < ARRAY_SIZE(joint_modules); ++i) {
        struct fh_value methods = module(prog, root, joint_modules[i]);
        if (register_methods(prog, registry, JOINT_METHOD_BASE + i, methods) < 0) return -1;
        GET_VAL_MAP(&methods)->proto = GET_VAL_MAP(&joint);
    }
    prog->c_obj_methods = methods_for;
    return 0;
}
