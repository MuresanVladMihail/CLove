#include "duel.h"
#include <math.h>

static float random_unit(Duel *d) {
    // The same seed and tick stream must produce identical bursts.
    enum { shiftLeft = 13, shiftRight = 17, mix = 5 };
    d->rng ^= d->rng << shiftLeft;
    d->rng ^= d->rng >> shiftRight;
    d->rng ^= d->rng << mix;
    return (float)((double)d->rng / UINT32_MAX);
}
static float noise(const Duel *d, Input in) {
    const PorterRules *r = &d->rules.porter;
    for (int i = 0; i < d->eventCount; i++)
        if (d->events[i].kind == SHOT)
            return r->hearShot;
    if (in.scan)
        return r->hearScan;
    if (!in.moving)
        return 0;
    return in.crouch ? r->hearCrouch : in.sprint ? r->hearSprint : r->hearWalk;
}
static bool visible(const Rules *r, Porter *p, Input in, Point delta, float distance) {
    const PorterRules *ai = &r->porter;
    const float radiansPerDegree = 0.01745329252f;
    float reach = ai->vision * (in.crouch ? ai->crouchFactor : 1);
    if (distance > reach)
        return false;
    Point facing = {sinf(p->yaw), 0, cosf(p->yaw)};
    if (dot(facing, delta) < distance * cosf(ai->coneDegrees * radiansPerDegree / 2))
        return false;
    return !isfinite(obstruction(r, p->body.p, delta));
}
static void sense(Duel *d, Porter *p, Input in, float sound) {
    const PorterRules *r = &d->rules.porter;
    Point delta = sub(in.eye, p->body.p);
    float dist = length3(delta);
    p->sees = visible(&d->rules, p, in, delta, dist);
    if (p->sees) {
        p->last = in.eye;
        p->lost = 0;
        p->alert = fminf(1, p->alert + (2 - dist / r->vision) / (HZ * r->detectSeconds));
        p->aware = p->alert >= r->investigate;
        p->searching = false;
    } else {
        p->lost += 1.f / HZ;
        if (sound > 0 && dist <= sound) {
            p->last = in.eye;
            p->alert = fmaxf(r->investigate, p->alert);
            p->aware = true;
            p->lost = 0;
        }
        p->searching = p->aware;
        if (p->lost >= r->searchSeconds) {
            p->searching = p->aware = false;
            p->alert = 0;
        }
    }
}
static void move(Duel *d, int i) {
    Porter *p = &d->porters[i];
    const PorterRules *r = &d->rules.porter;
    Point goal = p->last;
    float speed = r->speed;
    if (p->intent == RETURN || p->intent == WORK || p->intent == COVER) {
        goal = d->rules.homes[i];
        if (p->intent == WORK)
            goal.x += r->patrolSpan * sinf((float)d->tick / HZ + i);
        if (p->intent == COVER)
            goal.x += r->patrolSpan;
    }
    Point delta = sub(goal, p->body.p);
    delta.y = 0;
    float dist = length3(delta);
    if (p->sees || p->aware) {
        Point look = sub(p->last, p->body.p);
        p->yaw = atan2f(look.x, look.z);
    } else
        p->yaw = 0;
    if (dist < r->arrival || p->intent == SUSPICIOUS || p->warning || p->burst)
        return;
    if (p->intent == ENGAGE && dist <= r->reach)
        return;
    if (p->intent == WORK)
        speed *= r->alertSpeed;
    Point step = scale(unit(delta), fminf(speed / HZ, dist));
    Point to = add(p->body.p, step);
    for (int j = 0; j < d->rules.boxCount; j++) {
        Box b = d->rules.boxes[j];
        b.half.x += r->half.x;
        b.half.z += r->half.z;
        if (segment(b, to, (Point){0}) == 0)
            return;
    }
    for (int j = 0; j < d->rules.count; j++)
        if (j != i && d->porters[j].body.health > 0 &&
            length3(sub(to, d->porters[j].body.p)) < 2 * r->half.x)
            return;
    p->body.p = to;
}
static void fire(Duel *d, Porter *p, Input in) {
    const PorterRules *r = &d->rules.porter;
    Point aim = sub(p->last, p->body.p);
    float accuracy = r->accuracy;
    if (dot(in.aim, aim) > 0)
        accuracy /= 2;
    if (in.moving)
        accuracy *= r->alertSpeed;
    Point side = unit((Point){aim.z, 0, -aim.x});
    float offset = p->first || random_unit(d) >= accuracy ? r->missOffset : r->aimSpread;
    aim = add(aim, scale(side, random_unit(d) * 2 < 1 ? offset : -offset));
    launch(d, p->body.id, PORTER_GUN, p->body.p, aim, d->rules.guns[PORTER_GUN].damage);
    if (--p->burst == 0) {
        p->pause = ticks(r->pause);
        p->first = false;
    } else
        p->pause = ticks(r->interval);
}
static void attack(Duel *d, Porter *p, Input in) {
    if (p->pause > 0)
        p->pause--;
    if (!p->token || p->intent != ENGAGE || !p->sees) {
        p->burst = p->warning = 0;
        return;
    }
    if (p->pause > 0)
        return;
    if (!p->burst && !p->warning) {
        p->warning = ticks(d->rules.porter.warning);
        emit(d, (Event){.kind = WARNING, .source = p->body.id, .p = p->body.p});
        return;
    }
    if (p->warning > 0 && --p->warning == 0)
        p->burst = d->rules.porter.rounds;
    if (p->burst > 0)
        fire(d, p, in);
}
void think(Duel *d, Input in) {
    const PorterRules *r = &d->rules.porter;
    int available = r->tokens;
    float sound = noise(d, in);
    int period = HZ / r->decisionHz;
    for (int i = 0; i < d->rules.count; i++) {
        Porter *p = &d->porters[i];
        if (p->body.health <= 0)
            continue;
        p->flinch = fmaxf(0, p->flinch - 1.f / HZ);
        sense(d, p, in, sound);
        p->token = available > 0 && p->sees && p->alert >= 1;
        if (p->token)
            available--;
        if (d->tick % period == i % period) {
            bool away = length3(sub(p->body.p, d->rules.homes[i])) > r->patrolSpan;
            float distance = p->aware || p->sees ? length3(sub(p->last, p->body.p)) : 0;
            p->intent = decide(d, p, away, distance);
        }
        move(d, i);
        attack(d, p, in);
    }
}
