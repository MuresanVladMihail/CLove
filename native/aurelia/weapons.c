#include "duel.h"
#include <math.h>

static void countdown(int *timer) {
    if (*timer > 0)
        --*timer;
}

static void service(Duel *d) {
    Loadout *w = &d->gear;
    Rules *r = &d->rules;
    countdown(&w->lock);
    countdown(&w->cooldown);
    countdown(&w->delay);
    if (w->jam > 0) {
        if (--w->jam == 0)
            w->heat = 0;
    } else if (!w->delay && !w->charge) {
        w->heat = fmaxf(0, w->heat - r->coolRate / HZ);
    }
    if (w->reload && --w->reload == 0) {
        int need = r->magazine - w->ammo;
        int supply = need < w->reserve ? need : w->reserve;
        w->ammo += supply;
        w->reserve -= supply;
    }
}

static void shoot(Duel *d, Input in, bool charged) {
    Loadout *w = &d->gear;
    Rules *r = &d->rules;
    Gun gun = r->guns[w->current];
    launch(d, d->player.id, w->current, in.eye, in.aim, charged ? r->charged : gun.damage);
    w->cooldown = ticks(1 / gun.rate);
    if (w->current == RIVETER) {
        w->ammo--;
        return;
    }
    w->heat += charged ? r->fullCost : r->cost;
    w->delay = ticks(r->coolDelay);
    if (w->heat >= r->maxHeat) {
        w->heat = r->maxHeat;
        w->jam = ticks(r->jam);
        emit(d, (Event){.source = d->player.id, .kind = JAM});
    }
}
void update_gun(Duel *d, Input in) {
    Loadout *w = &d->gear;
    service(d);
    if (in.scan)
        emit(d, (Event){.source = d->player.id, .kind = SCAN, .p = in.player});
    if (in.swap) {
        w->current = w->current == ARC ? RIVETER : ARC;
        w->reload = 0;
        w->lock = ticks(d->rules.switchTime);
    }
    if (in.sprint)
        w->lock = ticks(d->rules.player.sprintLock);
    bool charging = w->current == ARC && in.fire && w->cooldown == 1;
    bool manualReload = w->current == RIVETER && in.reload;
    if (w->lock || w->reload || (w->cooldown && !charging && !manualReload)) {
        w->charge = 0;
        return;
    }
    if (w->current == RIVETER) {
        if ((in.reload || (!w->ammo && in.fire)) && w->ammo < d->rules.magazine && w->reserve) {
            w->reload = ticks(d->rules.reload);
            emit(d, (Event){.source = d->player.id, .kind = RELOAD});
        } else if (in.fire && w->ammo)
            shoot(d, in, false);
    } else if (!w->jam) {
        int full = ticks(d->rules.charge);
        if (in.fire && w->charge < full)
            w->charge++;
        if (!in.fire && w->charge) {
            shoot(d, in, w->charge >= full);
            w->charge = 0;
        }
    }
}
