#include "duel.h"
#include <math.h>

float length3(Point p) { return sqrtf(dot(p, p)); }
Point unit(Point p) {
    float len = length3(p);
    return len > 0 ? scale(p, 1 / len) : (Point){0};
}
int ticks(float seconds) { return (int)lroundf(seconds * HZ); }

void restart(Duel *d, unsigned seed) {
    const Rules *r = &d->rules;
    const unsigned stride = MAX_PORTERS + 1;
    unsigned generation = d->generation + 1;
    *d = (Duel){.rules = *r, .brain = d->brain, .generation = generation, .rng = seed};
    Entity base = generation * stride;
    d->player =
        (Target){.id = base, .p = r->start, .health = r->player.health, .shield = r->player.shield};
    d->alive = r->count;
    d->gear = (Loadout){.ammo = r->magazine, .reserve = r->reserve};
    for (int i = 0; i < r->count; i++) {
        Porter *p = &d->porters[i];
        p->body = (Target){.id = base + i + 1, .p = r->homes[i], .health = r->porter.health};
        p->first = true;
    }
}

Target *resolve(Duel *d, Entity id) {
    if (!id || id < d->player.id)
        return NULL;
    unsigned slot = id - d->player.id;
    if (slot > (unsigned)d->rules.count)
        return NULL;
    Target *body = slot ? &d->porters[slot - 1].body : &d->player;
    return body->id == id && body->health > 0 ? body : NULL;
}

void emit(Duel *d, Event event) {
    if (d->eventCount >= MAX_EVENTS) {
        d->overflow = true;
        return;
    }
    event.tick = d->tick;
    event.sequence = ++d->sequence;
    d->events[d->eventCount++] = event;
}

void advance(Duel *d, Input in) {
    d->eventCount = 0;
    if (!d->alive || d->player.health <= 0)
        return;
    d->tick++;
    d->player.p = in.player;
    charge_shield(d);
    update_gun(d, in);
    think(d, in);
    projectiles(d);
}
