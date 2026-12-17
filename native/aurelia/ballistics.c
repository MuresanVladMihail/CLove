#include "duel.h"
#include <math.h>

// Clip the complete motion segment on each axis, including parallel rays.
static bool clip(float relative, float delta, float half, float *enter, float *exit) {
    if (delta == 0)
        return fabsf(relative) <= half;
    float a = (-half - relative) / delta, b = (half - relative) / delta;
    *enter = fmaxf(*enter, fminf(a, b));
    *exit = fminf(*exit, fmaxf(a, b));
    return *enter <= *exit;
}
float segment(Box box, Point origin, Point delta) {
    Point p = sub(origin, box.p);
    float enter = 0, exit = 1;
    if (!clip(p.x, delta.x, box.half.x, &enter, &exit) ||
        !clip(p.y, delta.y, box.half.y, &enter, &exit) ||
        !clip(p.z, delta.z, box.half.z, &enter, &exit))
        return INFINITY;
    return enter;
}
float obstruction(const Rules *r, Point origin, Point delta) {
    float hit = INFINITY;
    for (int i = 0; i < r->boxCount; i++)
        hit = fminf(hit, segment(r->boxes[i], origin, delta));
    return hit;
}

EventKind hurt(Target *t, Gun gun, float base, int recovery) {
    t->recovery = recovery;
    if (t->shield > 0) {
        t->shield = fmaxf(0, t->shield - base * gun.shield);
        return t->shield > 0 ? STRIKE : BREAK_SHIELD;
    }
    t->health = fmaxf(0, t->health - base * (t->fungus ? gun.fungus : gun.hull));
    return t->health > 0 ? STRIKE : KILL;
}
void charge_shield(Duel *d) {
    Target *t = &d->player;
    const Suit *r = &d->rules.player;
    if (t->shield >= r->shield || t->health <= 0)
        return;
    if (t->recovery > 0 && --t->recovery > 0)
        return;
    t->shield = fminf(r->shield, t->shield + r->shield / (r->shieldFill * HZ));
    if (t->shield >= r->shield)
        emit(d, (Event){.kind = RESTORED, .target = t->id});
}
void launch(Duel *d, Entity id, Weapon gun, Point origin, Point direction, float damage) {
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &d->shots[i];
        if (s->source)
            continue;
        *s = (Shot){.source = id,
                    .p = origin,
                    .velocity = scale(unit(direction), d->rules.guns[gun].speed),
                    .damage = damage,
                    .remaining = d->rules.range,
                    .gun = gun};
        if (id == d->player.id)
            d->fired++;
        emit(d, (Event){.kind = SHOT, .source = id, .p = origin, .gun = gun});
        return;
    }
    d->overflow = true;
}
static Target *nearest(Duel *d, Shot s, Point delta, float *hit) {
    const Rules *r = &d->rules;
    bool friendly = s.source == d->player.id;
    Target *victim = NULL;
    *hit = obstruction(r, s.p, delta);
    for (int i = 0; i < (friendly ? r->count : 1); i++) {
        Target *t = friendly ? &d->porters[i].body : &d->player;
        if (t->health <= 0)
            continue;
        Box box = {t->p, friendly ? r->porter.half : r->player.half};
        float fraction = segment(box, s.p, delta);
        if (fraction < *hit) {
            *hit = fraction;
            victim = t;
        }
    }
    return victim;
}
static void impact(Duel *d, Shot shot, Target *t, Point hit) {
    Event event = {.kind = WALL, .source = shot.source, .p = hit, .gun = shot.gun};
    if (t) {
        event.shield = t->shield > 0;
        event.target = t->id;
        event.kind =
            hurt(t, d->rules.guns[shot.gun], shot.damage, ticks(d->rules.player.shieldDelay));
        if (t == &d->player)
            d->damageTaken++;
        else {
            Porter *robot = &d->porters[t->id - d->player.id - 1];
            robot->flinch = d->rules.porter.reaction;
            robot->alert = 1;
            d->hits++;
            if (event.kind == KILL) {
                robot->intent = DOWN;
                robot->token = false;
                d->alive--;
            }
        }
    }
    emit(d, event);
}
void projectiles(Duel *d) {
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &d->shots[i];
        if (!s->source)
            continue;
        Point delta = scale(s->velocity, 1.f / HZ);
        float travelled = length3(delta);
        if (travelled > s->remaining)
            delta = scale(delta, s->remaining / travelled);
        float fraction;
        Target *t = nearest(d, *s, delta, &fraction);
        if (fraction <= 1) {
            impact(d, *s, t, add(s->p, scale(delta, fraction)));
            *s = (Shot){0};
        } else {
            s->p = add(s->p, delta);
            s->remaining -= travelled;
            if (s->remaining <= 0)
                *s = (Shot){0};
        }
    }
}
