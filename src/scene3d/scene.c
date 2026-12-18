// Scene API for FH. Box3D IDs and hull lifetimes stay entirely in C.
#include "scene.h"
#include "../3rdparty/FH/src/value.h"
#include "../include/graphics.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { STATIC, PLAYER, CARGO, ROVER, PATROL, MAX_BODIES = 384 };
enum { PHYSICS_HZ = 60, SUBSTEPS = 4, MAX_FRAME_HZ = 120, ALL_KINDS = (1 << (PATROL + 1)) - 1 };
static const float minHalfExtentM = 0.01f;
static const float groundProbeM = 0.085f;
static const float minGroundNormalY = 0.65f;
static const float gravityMps2 = -19;
static const float cargoLiftNs = 18;
static const float densityKgPerM3[] = {
    [STATIC] = 70, [PLAYER] = 70, [CARGO] = 9, [ROVER] = 140, [PATROL] = 70};

typedef struct {
    b3BodyId id;
    b3BoxHull hull; // the shape references this data until world teardown
    int kind;
    float halfHeight;
    uint64_t jumpDeadline;
} Actor;

static struct Scene {
    uint64_t revision;
    b3WorldId world;
    Actor actor[MAX_BODIES + 1];
    int count;
    bool drawing, captured, frameReady;
    Uint64 lastFrame;
    uint64_t physicsTick;
} scene;

uint64_t scene_revision(void) { return B3_IS_NON_NULL(scene.world) ? scene.revision : 0; }

void scene_close(void) {
    if (scene.captured) SDL_SetWindowRelativeMouseMode(graphics_getWindow(), false);
    if (B3_IS_NON_NULL(scene.world)) b3DestroyWorld(scene.world);
    view_free();
    scene = (struct Scene){.revision = scene.revision + 1};
}

static int spawn(int kind, b3Vec3 center, b3Vec3 half, float yaw) {
    if (scene.count == MAX_BODIES || kind < STATIC || kind > PATROL || half.x < minHalfExtentM ||
        half.y < minHalfExtentM || half.z < minHalfExtentM || (kind == PLAYER && half.x >= half.y))
        return 0;
    Actor *a = &scene.actor[++scene.count];
    a->kind = kind;
    a->halfHeight = half.y;
    b3BodyDef def = b3DefaultBodyDef();
    def.position = b3ToPos(center);
    def.rotation = b3MakeQuatFromAxisAngle((b3Vec3){0, 1, 0}, -yaw);
    def.type = kind == STATIC ? b3_staticBody : (kind == PATROL ? b3_kinematicBody : b3_dynamicBody);
    def.fixedRotation = kind == PLAYER || kind == ROVER;
    def.userData = a;
    a->id = b3CreateBody(scene.world, &def);
    b3ShapeDef s = b3DefaultShapeDef();
    s.filter.categoryBits = 1u << kind;
    s.baseMaterial.friction = def.fixedRotation ? 0.0f : .65f;
    s.density = densityKgPerM3[kind];
    if (kind == PLAYER) {
        float h = half.y - half.x;
        b3Capsule capsule = {{0, -h, 0}, {0, h, 0}, half.x};
        b3CreateCapsuleShape(a->id, &s, &capsule);
    } else {
        a->hull = b3MakeBoxHull(half.x, half.y, half.z);
        b3CreateHullShape(a->id, &s, &a->hull.base);
    }
    return scene.count;
}

static b3RayResult cast(b3Vec3 origin, b3Vec3 delta, unsigned skip) {
    b3QueryFilter filter = b3DefaultQueryFilter();
    filter.maskBits &= ~((uint64_t)skip);
    return b3World_CastRayClosest(scene.world, b3ToPos(origin), delta, filter);
}

static bool grounded(Actor *a) {
    b3Vec3 p = b3ToVec3(b3Body_GetPosition(a->id));
    b3RayResult hit = cast(p, (b3Vec3){0, -a->halfHeight - groundProbeM, 0}, 1u << a->kind);
    return hit.hit && hit.normal.y > minGroundNormalY;
}

static void drive(Actor *a, float x, float z, float jump, float yaw, float graceSeconds) {
    b3Vec3 vel = b3Body_GetLinearVelocity(a->id);
    vel.x = x;
    vel.z = z;
    // A buffered press can use the last supported tick once. A teleport clears it.
    if (graceSeconds > 0 && vel.y <= 0 && grounded(a))
        a->jumpDeadline = scene.physicsTick + (uint64_t)lroundf(graceSeconds * PHYSICS_HZ);
    bool grace = graceSeconds > 0 && a->jumpDeadline && scene.physicsTick <= a->jumpDeadline;
    if (jump > 0 && (grace || grounded(a))) {
        vel.y = jump;
        a->jumpDeadline = 0;
    }
    if (a->kind == ROVER || a->kind == PATROL)
        b3Body_SetTransform(a->id, b3Body_GetPosition(a->id),
                            b3MakeQuatFromAxisAngle((b3Vec3){0, 1, 0}, -yaw));
    b3Body_SetLinearVelocity(a->id, vel);
}

#define FN(name) static int name(struct fh_program *prog, struct fh_value *ret, struct fh_value *args, int n)
#define FAIL(...) return fh_set_error(prog, __VA_ARGS__)
#define NUM(i) ((float)fh_get_number(&args[i]))
#define V(i) ((b3Vec3){NUM(i), NUM(i + 1), NUM(i + 2)})
#define S(i) fh_get_string(&args[i])
#define CHECK(spec)                                                                                          \
    do {                                                                                                     \
        if (!B3_IS_NON_NULL(scene.world)) FAIL("Load a scene first");                                        \
        if (n != (int)strlen(spec)) FAIL("%s: wrong argument count", __func__);                              \
        for (int k = 0; k < n; k++) {                                                                        \
            if (spec[k] == 's' ? !fh_is_string(&args[k])                                                     \
                               : (!fh_is_number(&args[k]) || !isfinite(NUM(k)) ||                            \
                                  (spec[k] != 'i' && fabsf(NUM(k)) > 1000000)))                              \
                FAIL("%s: invalid argument %d", __func__, k + 1);                                            \
        }                                                                                                    \
        *ret = fh_new_null();                                                                                \
    } while (0)
// IDs stay numeric for FH. Never let a slot in a reloaded scene alias
// a handle retained by an old script.
static int64_t body_base(void) { return (int64_t)(scene.revision - 1) * MAX_BODIES; }

static Actor *actor_for(double id) {
    double index = id - body_base();
    if (index < 1 || index > scene.count || index != floor(index)) return NULL;
    return &scene.actor[(int)index];
}

#define ACTOR()                                                                                              \
    Actor *a = actor_for(fh_get_number(args));                                                               \
    if (!a) FAIL("Unknown or expired scene body")

static int numbers(struct fh_program *prog, struct fh_value *ret, const double *values, int n) {
    *ret = fh_new_array(prog);
    if (!fh_is_array(ret) || !fh_grow_array(prog, ret, n)) FAIL("Out of memory");
    for (int i = 0; i < n; i++)
        GET_VAL_ARRAY(ret)->items[i] = fh_new_number(values[i]);
    return 0;
}

bool scene_load(const char *file) {
    scene_close();
    if (!view_load(file)) return false;
    b3WorldDef def = b3DefaultWorldDef();
    def.gravity = (b3Vec3){0, gravityMps2, 0};
    def.workerCount = 1;
    scene.world = b3CreateWorld(&def);
    return B3_IS_NON_NULL(scene.world);
}

FN(load) {
    if (n != 1 || !fh_is_string(args))
        FAIL("love.scene.load expects a GLB filename");
    if (scene.drawing) FAIL("Cannot replace scene in a draw pass");
    if (!scene_load(S(0))) FAIL("Cannot load 3D assets from %s", S(0));
    *ret = fh_new_null();
    return 0;
}
FN(body) {
    CHECK("nnnnnnnn");
    if (NUM(0) != floorf(NUM(0))) FAIL("Expected an integer body kind");
    int id = spawn((int)NUM(0), V(1), V(4), NUM(7));
    if (!id) FAIL("Invalid scene body or too many bodies");
    *ret = fh_new_integer(body_base() + id);
    return 0;
}
FN(step) {
    CHECK("");
    scene.physicsTick++;
    b3World_Step(scene.world, 1.f / PHYSICS_HZ, SUBSTEPS);
    return 0;
}
FN(move) {
    enum { graceIndex = 5, withGrace };
    const char *spec = n == withGrace ? "innnnn" : "innnn";
    CHECK(spec);
    float grace = n == withGrace ? NUM(graceIndex) : 0;
    if (grace < 0 || grace > 1)
        FAIL("Expected jump grace in seconds from zero to one");
    ACTOR();
    if (a->kind == STATIC || a->kind == CARGO)
        FAIL("Expected a controllable body");
    drive(a, NUM(1), NUM(2), NUM(3), NUM(4), grace);
    return 0;
}
FN(position) {
    CHECK("i");
    ACTOR();
    b3Pos p = b3Body_GetPosition(a->id);
    return numbers(prog, ret, (double[]){p.x, p.y, p.z}, 3);
}
FN(place) {
    CHECK("innnnn");
    ACTOR();
    a->jumpDeadline = 0;
    if (NUM(5) == 0)
        b3Body_Disable(a->id);
    else {
        if (!b3Body_IsEnabled(a->id)) b3Body_Enable(a->id);
        b3Body_SetTransform(a->id, b3ToPos(V(1)), b3MakeQuatFromAxisAngle((b3Vec3){0, 1, 0}, -NUM(4)));
        b3Body_SetLinearVelocity(a->id, (b3Vec3){0});
        b3Body_SetAngularVelocity(a->id, (b3Vec3){0});
        b3Body_SetAwake(a->id, true);
    }
    return 0;
}
FN(trace) {
    CHECK("nnnnnnnn");
    if (NUM(6) < 0 || NUM(6) > ALL_KINDS || NUM(6) != floorf(NUM(6))) FAIL("Bad query mask");
    b3RayResult hit = cast(V(0), V(3), (unsigned)NUM(6));
    int64_t id = 0;
    if (hit.hit) {
        Actor *target = b3Body_GetUserData(b3Shape_GetBody(hit.shapeId));
        id = body_base() + (target - scene.actor);
        if (target->kind == CARGO && NUM(7) > 0) {
            b3Vec3 d = b3Normalize(V(3));
            b3Body_ApplyLinearImpulse(target->id, (b3Vec3){NUM(7) * d.x, cargoLiftNs, NUM(7) * d.z},
                                      hit.point, true);
        }
    }
    return numbers(prog, ret, (double[]){id, hit.hit ? hit.fraction : 1}, 2);
}
FN(capture) {
    CHECK("n");
    scene.captured = NUM(0) != 0 && !SDL_getenv("CLOVE_SCREENSHOT");
    SDL_SetWindowRelativeMouseMode(graphics_getWindow(), scene.captured);
    SDL_GetRelativeMouseState(NULL, NULL);
    return 0;
}
FN(mouse) {
    CHECK("");
    float x = 0, y = 0;
    if (scene.captured) SDL_GetRelativeMouseState(&x, &y);
    return numbers(prog, ret, (double[]){x, y}, 2);
}
FN(begin) {
    CHECK("nnnnnn");
    if (scene.drawing) FAIL("3D pass already open");
    scene.drawing = true;
    view_begin(V(0), NUM(3), NUM(4), NUM(5));
    return 0;
}
static bool sky_color(struct fh_value *value, float *out) {
    enum { hex_length = 7, byte_max = 255, radix = 16 };
    if (!fh_is_string(value))
        return false;
    const char *text = fh_get_string(value);
    if (text[0] != '#' || strlen(text) != hex_length ||
        strspn(text + 1, "0123456789ABCDEFabcdef") != hex_length - 1)
        return false;
    for (int i = 0; i < RGB_CHANNELS; ++i) {
        char hex[] = {text[1 + 2 * i], text[2 + 2 * i], 0};
        out[i] = (float)strtoul(hex, NULL, radix) / byte_max;
    }
    return true;
}

static bool sky_palette(struct fh_value *value, SceneLighting *light) {
    if (!fh_is_array(value) || fh_get_array_len(value) != SKY_COUNT)
        return false;
    for (int i = 0; i < SKY_COUNT; ++i) {
        if (!sky_color(fh_get_array_item(value, i), light->color[i]))
            return false;
    }
    return true;
}

static b3Vec3 sky_direction(float azimuth, float elevation) {
    float horizontal = cosf(elevation);
    return (b3Vec3){sinf(azimuth) * horizontal, sinf(elevation), -cosf(azimuth) * horizontal};
}

static bool twilight_profile(struct fh_value *value, SceneLighting *light) {
    enum { azimuth, elevation, radius, grain, count };
    if (!fh_is_array(value) || fh_get_array_len(value) != count)
        return false;
    float p[count];
    for (int i = 0; i < count; ++i) {
        struct fh_value *field = fh_get_array_item(value, i);
        if (!fh_is_number(field))
            return false;
        p[i] = (float)fh_get_number(field);
        if (!isfinite(p[i]))
            return false;
    }
    if (p[radius] <= 0 || p[radius] > 1 || p[grain] < 0 || p[grain] > 1)
        return false;
    light->parent = sky_direction(p[azimuth], p[elevation]);
    light->parentRadius = p[radius];
    light->grain = p[grain];
    return true;
}

FN(lighting) {
    enum { blend = 2, azimuth, elevation, radius, eclipse, argument_count };
    if (!scene.drawing || (n != argument_count && n != argument_count + 1))
        FAIL("scene.lighting expects two palettes, blend and sun parameters in an open pass");
    SceneLighting a = {0}, b;
    if (n > argument_count && !twilight_profile(args + argument_count, &a))
        FAIL("Expected twilight [azimuth, elevation, angular radius (0,1], grain [0,1]]");
    if (!sky_palette(args, &a) || !sky_palette(args + 1, &b))
        FAIL("Each palette must contain top, horizon, light and shadow as #RRGGBB");
    for (int i = blend; i < argument_count; ++i) {
        if (!fh_is_number(args + i) || !isfinite(NUM(i)))
            FAIL("Invalid lighting parameter %d", i + 1);
    }
    if (NUM(blend) < 0 || NUM(blend) > 1 || NUM(eclipse) < 0 || NUM(eclipse) > 1 ||
        NUM(radius) < 0 || NUM(radius) > 1)
        FAIL("Blend, sun radius and eclipse must be within [0,1]");
    for (int i = 0; i < SKY_COUNT; ++i)
        for (int c = 0; c < RGB_CHANNELS; ++c)
            a.color[i][c] += (b.color[i][c] - a.color[i][c]) * NUM(blend);
    a.sun = sky_direction(NUM(azimuth), NUM(elevation));
    a.radius = NUM(radius);
    a.eclipse = NUM(eclipse);
    view_lighting(&a);
    *ret = fh_new_null();
    return 0;
}

FN(draw) {
    CHECK("snnnnnnn");
    if (NUM(7) < 0 || NUM(7) > LAYER_BACKDROP || floorf(NUM(7)) != NUM(7) || NUM(6) <= 0)
        FAIL("Invalid draw layer or scale");
    b3Quat yaw = b3MakeQuatFromAxisAngle((b3Vec3){0, 1, 0}, -NUM(4));
    b3Quat pitch = b3MakeQuatFromAxisAngle((b3Vec3){1, 0, 0}, NUM(5));
    if (!view_draw(S(0), V(1), b3MulQuat(yaw, pitch), NUM(6), (int)NUM(7))) FAIL("Cannot draw mesh %s", S(0));
    return 0;
}
FN(drawBody) {
    CHECK("is");
    ACTOR();
    if (!view_draw(S(1), b3ToVec3(b3Body_GetPosition(a->id)), b3Body_GetRotation(a->id), 1, 0))
        FAIL("Cannot draw body %s", S(1));
    return 0;
}
FN(finish) {
    CHECK("");
    if (!scene.drawing) FAIL("No active 3D pass");
    view_end();
    scene.drawing = false;
    scene.frameReady = true;
    return 0;
}

void scene_pace_frame(void) {
    // A single deadline covers all passes, presentation and event delivery.
    if (!scene.frameReady)
        return;
    scene.frameReady = false;
    Uint64 now = SDL_GetTicksNS();
    Uint64 elapsed = now - scene.lastFrame;
    const Uint64 frameNs = SDL_NS_PER_SECOND / MAX_FRAME_HZ;
    // SDL sleeps for the bulk of the interval and checks the deadline near
    // the end. A single platform sleep can overshoot by an entire refresh.
    if (elapsed < frameNs)
        SDL_DelayPrecise(frameNs - elapsed);
    scene.lastFrame = SDL_GetTicksNS();
}
#define API(name) {"love_scene_" #name, name}
void scene_register(struct fh_program *prog) {
    static const struct fh_named_c_func api[] = {
        API(load),     API(body),  API(step),     API(move),  API(position),
        API(place),    API(trace), API(capture),  API(mouse), API(begin),
        API(lighting), API(draw),  API(drawBody), API(finish)};
    fh_add_c_funcs(prog, api, sizeof api / sizeof api[0]);
    model_register(prog);
    arena_register(prog);
}
