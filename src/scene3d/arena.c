// The VM owns one duel handle. Only snapshots cross back into the game.
#include "scene.h"
#include "duel.h"
#include "../3rdparty/FH/src/value.h"
#include <math.h>
#include <stdlib.h>

typedef struct fh_value Value;
typedef struct fh_program VM;
#define BIND(name) static int name(VM *prog, Value *ret, Value *args, int n)
#define HANDLE(count)                                                                              \
    if (n != (count) || !fh_is_c_obj_of_type(args, FH_ARENA))                                      \
        return fh_set_error(prog, "%s: invalid arena or arity", __func__);                         \
    Duel *d = fh_get_c_obj_value(args)

static void destroy(void *ptr) {
    close_brain(ptr);
    free(ptr);
}
BIND(create_duel) {
    enum { combat, scene, script, arity };
    if (n != arity || !fh_is_string(args + combat) || !fh_is_string(args + scene) ||
        !fh_is_string(args + script))
        return fh_set_error(prog, "arena.new expects combat JSON, scene JSON and FH source");
    Duel *d = calloc(1, sizeof *d);
    if (!d)
        return fh_set_error(prog, "Out of memory");
    if (!rules_load(&d->rules, fh_get_string(args + combat), fh_get_string(args + scene),
                    d->error) ||
        !load_brain(d, fh_get_string(args + script))) {
        int status = fh_set_error(prog, "%s", d->error);
        destroy(d);
        return status;
    }
    restart(d, d->rules.seed);
    *ret = fh_new_c_obj(prog, d, destroy, FH_ARENA);
    if (!fh_is_c_obj(ret)) {
        destroy(d);
        return fh_set_error(prog, "Out of memory");
    }
    return 0;
}
BIND(reset_duel) {
    HANDLE(1);
    restart(d, d->rules.seed);
    *ret = fh_new_bool(true);
    return 0;
}
BIND(reload_brain) {
    HANDLE(2);
    if (!fh_is_string(args + 1))
        return fh_set_error(prog, "Expected FH source");
    *ret = fh_new_bool(load_brain(d, fh_get_string(args + 1)));
    return 0;
}
#define NUM(i) ((float)fh_get_number(args + (i)))
#define FLAG(i) fh_get_bool(args + (i))
enum TickArgument {
    handle,
    x,
    y,
    z,
    eyeY,
    yaw,
    pitch,
    fire,
    sprint,
    crouch,
    reload,
    swap,
    moving,
    scan,
    rightM,
    upM,
    forwardM,
    arity
};

// Use the same right, up and forward axes as view_begin. An older client
// can omit all three local offsets and keep its centre-line behaviour.
static Point barrel_offset(Value *args, Point aim) {
    float c = cosf(NUM(yaw)), s = sinf(NUM(yaw)), t = sinf(NUM(pitch));
    Point right = {c, 0, s}, up = {-s * t, cosf(NUM(pitch)), c * t};
    Point plane = add(scale(right, NUM(rightM)), scale(up, NUM(upM)));
    return add(plane, scale(aim, NUM(forwardM)));
}
BIND(tick_duel) {
    HANDLE(n == rightM ? rightM : arity);
    for (int i = x; i <= pitch; i++) {
        if (!fh_is_number(args + i) || !isfinite(NUM(i)))
            return fh_set_error(prog, "Invalid coordinate %d", i);
    }
    for (int i = fire; i < rightM; i++)
        if (!fh_is_bool(args + i))
            return fh_set_error(prog, "Invalid control %d", i);
    float c = cosf(NUM(pitch));
    Input in = {.player = {NUM(x), NUM(y), NUM(z)},
                .eye = {NUM(x), NUM(eyeY), NUM(z)},
                .aim = {sinf(NUM(yaw)) * c, sinf(NUM(pitch)), -cosf(NUM(yaw)) * c},
                .fire = FLAG(fire),
                .sprint = FLAG(sprint),
                .crouch = FLAG(crouch),
                .reload = FLAG(reload),
                .swap = FLAG(swap),
                .moving = FLAG(moving),
                .scan = FLAG(scan)};
    if (n == arity) {
        for (int i = rightM; i < arity; i++)
            if (!fh_is_number(args + i) || !isfinite(NUM(i)))
                return fh_set_error(prog, "Invalid muzzle coordinate %d", i);
        in.muzzleOffset = barrel_offset(args, in.aim);
        if (NUM(forwardM) <= 0 || !(length3(in.muzzleOffset) <= d->rules.range))
            return fh_set_error(prog, "Invalid muzzle depth or reach");
    }
    advance(d, in);
    if (d->overflow)
        return fh_set_error(prog, "Arena event or shot limit reached");
    *ret = fh_new_integer(d->tick);
    return 0;
}

static bool field(VM *vm, Value *map, const char *name, Value value) {
    Value key = fh_new_string(vm, name);
    return fh_is_string(&key) && !fh_is_null(&value) &&
           fh_add_map_entry(vm, map, &key, &value) >= 0;
}
#define ADD(key, value)                                                                            \
    if (!field(vm, out, key, value))                                                               \
    return false
#define F(key, value) ADD(key, fh_new_number(value))
#define I(key, value) ADD(key, fh_new_integer(value))
#define B(key, value) ADD(key, fh_new_bool(value))
#define S(key, value) ADD(key, fh_new_string(vm, value))
static bool coords(VM *vm, Value *out, Point p) {
    F("x", p.x);
    F("y", p.y);
    F("z", p.z);
    return true;
}
static bool bot(VM *vm, Value *out, const Porter *p) {
    I("id", p->body.id);
    S("state", intent_name(p->intent));
    F("life", p->body.health);
    F("yaw", -p->yaw);
    F("alert", p->alert);
    F("flinch", p->flinch);
    I("warning", p->warning);
    B("token", p->token);
    B("sees", p->sees);
    B("aware", p->aware);
    F("goalX", p->last.x);
    F("goalZ", p->last.z);
    return coords(vm, out, p->body.p);
}
static bool shot(VM *vm, Value *out, const Shot *s) {
    I("source", s->source);
    I("age", s->age);
    B("arc", s->gun == ARC);
    F("yaw", atan2f(s->velocity.x, -s->velocity.z));
    F("pitch", atan2f(s->velocity.y, hypotf(s->velocity.x, s->velocity.z)));
    return coords(vm, out, s->p);
}
static bool event(VM *vm, Value *out, const Event *e) {
    static const char *names[] = {"shot",    "hit",      "break",  "kill", "wall",
                                  "warning", "restored", "reload", "scan", "jam"};
    S("kind", names[e->kind]);
    I("seq", e->sequence);
    I("tick", e->tick);
    I("source", e->source);
    I("target", e->target);
    B("arc", e->gun == ARC);
    B("shield", e->shield);
    return coords(vm, out, e->p);
}
static Value *record(VM *vm, Value *list) {
    Value *slot = fh_grow_array(vm, list, 1);
    if (!slot)
        return NULL;
    *slot = fh_new_map(vm);
    return fh_is_map(slot) ? slot : NULL;
}
static bool lists(VM *vm, Value *out, Duel *d) {
    Value bots = fh_new_array(vm), events = fh_new_array(vm), shots = fh_new_array(vm);
    if (!fh_is_array(&bots) || !fh_is_array(&events) || !fh_is_array(&shots))
        return false;
    for (int i = 0; i < d->rules.count; i++) {
        Value *item = record(vm, &bots);
        if (!item || !bot(vm, item, d->porters + i))
            return false;
    }
    for (int i = 0; i < d->eventCount; i++) {
        Value *item = record(vm, &events);
        if (!item || !event(vm, item, d->events + i))
            return false;
    }
    for (int i = 0; i < MAX_SHOTS; i++) {
        if (!d->shots[i].source)
            continue;
        Value *item = record(vm, &shots);
        if (!item || !shot(vm, item, d->shots + i))
            return false;
    }
    ADD("bots", bots);
    ADD("events", events);
    ADD("shots", shots);
    return true;
}
static bool snapshot(VM *vm, Value *out, Duel *d) {
    Loadout *w = &d->gear;
    I("id", d->player.id);
    I("tick", d->tick);
    I("alive", d->alive);
    F("hp", d->player.health);
    F("shield", d->player.shield);
    I("ammo", w->ammo);
    I("reserve", w->reserve);
    I("charge", w->charge);
    F("heat", w->heat);
    I("jam", w->jam);
    I("lock", w->lock);
    I("reload", w->reload);
    B("arc", w->current == ARC);
    S("error", d->error);
    I("hits", d->hits);
    I("fired", d->fired);
    return lists(vm, out, d);
}
BIND(read_duel) {
    HANDLE(1);
    *ret = fh_new_map(prog);
    if (!fh_is_map(ret) || !snapshot(prog, ret, d))
        return fh_set_error(prog, "Cannot allocate duel state");
    return 0;
}
void arena_register(VM *prog) {
    static const struct fh_named_c_func api[] = {{"love_arena_new", create_duel},
                                                 {"love_arena_restart", reset_duel},
                                                 {"love_arena_reload", reload_brain},
                                                 {"love_arena_step", tick_duel},
                                                 {"love_arena_state", read_duel}};
    fh_add_c_funcs(prog, api, sizeof api / sizeof api[0]);
}
