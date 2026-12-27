#pragma once
#include "../3rdparty/FH/src/fh.h"
#include <box3d/box3d.h>

enum { LAYER_WORLD, LAYER_SKY, LAYER_WATER, LAYER_TOOL, LAYER_BACKDROP };
enum { FH_SCENE_MODEL = 20, FH_ARENA = 21 };
void scene_register(struct fh_program *prog);
void scene_close(void);
void scene_pace_frame(void);

// A scene owns the primary GLB and any additional model libraries.
typedef struct SceneMesh SceneMesh;
const SceneMesh *view_mesh(const char *file, const char *name);
// Frees the GPU memory of an additional library. Its meshes are not live after
// that; asking for the file again loads it again.
bool view_unload(const char *file);
bool view_mesh_live(const SceneMesh *mesh);
bool view_draw_mesh(const SceneMesh *mesh, b3Vec3 position, b3Quat rotation, float scale, int layer);
void model_register(struct fh_program *prog);
void arena_register(struct fh_program *prog);
uint64_t scene_revision(void);
bool scene_load(const char *path);
bool view_load(const char *file);
void view_free(void);
enum { SKY_TOP, SKY_HORIZON, SKY_LIGHT, SKY_SHADOW, SKY_COUNT, RGB_CHANNELS = 3 };
typedef struct {
    float color[SKY_COUNT][RGB_CHANNELS];
    b3Vec3 sun;
    float radius, eclipse;
    b3Vec3 parent;
    float parentRadius, grain;
} SceneLighting;

void view_lighting(const SceneLighting *light);
void view_begin(b3Vec3 eye, float yaw, float pitch, float time);
bool view_draw(const char *name, b3Vec3 position, b3Quat rotation, float scale, int layer);
void view_end(void);
