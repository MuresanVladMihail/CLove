#include "../../native/aurelia/duel.h"
#include "../../src/3rdparty/FH/src/fh.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <string.h>

enum {
    trials = 100,
    idleTrials = 20,
    timeLimit = HZ * 90,
    maxShots = 100,
    percent = 100,
    bufferSize = 8192
};
static char combat[bufferSize], scene[bufferSize], script[bufferSize];

static void read_text(const char *file, char *out) {
    FILE *f = fopen(file, "rb");
    assert(f);
    size_t n = fread(out, 1, bufferSize, f);
    assert(n > 0 && n < bufferSize && feof(f));
    out[n] = 0;
    fclose(f);
}

static void balance(Duel *d) {
    // Design table, section 5. Keep expected results independent of combat.json.
    enum { porter = 45, bloom = 70, large = 240, chief = 90, armor = 100 };
    enum {
        nailsSmall = 5,
        nailsBloom = 13,
        nailsLarge = 45,
        nailsChief = 29,
        arcSmall = 7,
        arcBloom = 4,
        arcLarge = 12,
        arcChief = 17,
        breakerChief = 3
    };
    const Target targets[] = {{.health = porter},
                              {.health = bloom, .fungus = true},
                              {.health = large, .fungus = true},
                              {.health = chief, .shield = armor}};
    const int expected[][BREAKER + 1] = {{nailsSmall, arcSmall, 1},
                                         {nailsBloom, arcBloom, 1},
                                         {nailsLarge, arcLarge, 2},
                                         {nailsChief, arcChief, breakerChief}};
    for (size_t i = 0; i < sizeof targets / sizeof targets[0]; i++) {
        for (Weapon w = RIVETER; w <= BREAKER; w++) {
            Gun g = d->rules.guns[w];
            Target t = targets[i];
            int hits = 0;
            while (t.health > 0 && hits < maxShots) {
                hurt(&t, g, g.damage, 0);
                hits++;
            }
            assert(hits == expected[i][w]);
        }
    }
}
static void combo(Duel *d) {
    enum { chief = 90, armor = 100, comboNails = 10, nailsChief = 29 };
    Target boss = {.health = chief, .shield = armor};
    assert(hurt(&boss, d->rules.guns[ARC], d->rules.charged, 0) == BREAK_SHIELD);
    assert(boss.health == chief);
    Gun g = d->rules.guns[RIVETER];
    for (int i = 0; i < comboNails; i++)
        hurt(&boss, g, g.damage, 0);
    assert(boss.health == 0);
    assert(d->rules.charge + d->rules.switchTime + (comboNails - 1) / g.rate <
           (nailsChief - 1) / g.rate);
}
static void cadence(Duel *d) {
    const int nails = 45;
    const float seconds = 6.4f;
    restart(d, 1);
    Input press = {.fire = true, .aim = {0, 0, -1}};
    for (int i = 0; i <= ticks(seconds); i++) {
        d->eventCount = 0;
        update_gun(d, press);
        if (i < ticks(seconds))
            assert(d->fired < nails);
    }
    assert(d->fired == nails);
    restart(d, 1);
    d->gear.current = ARC;
    for (int i = 0; i < ticks(d->rules.charge); i++)
        update_gun(d, press);
    update_gun(d, (Input){0});
    assert(d->shots[0].damage == d->rules.charged && d->gear.heat == d->rules.fullCost);
    for (int i = 0; i < HZ * 2 && !d->gear.jam; i++) {
        press.fire = d->gear.cooldown == 2;
        update_gun(d, press);
    }
    assert(d->gear.jam > 0);
}
static void shield(Duel *d) {
    const float seconds = 4.5f;
    restart(d, 1);
    hurt(&d->player, d->rules.guns[ARC], d->rules.charged, ticks(d->rules.player.shieldDelay));
    for (int i = 1; i < ticks(seconds); i++)
        charge_shield(d);
    assert(!d->player.shield);
    charge_shield(d);
    assert(d->player.shield > 0);
    for (int i = 0; i < ticks(d->rules.player.shieldFill); i++)
        charge_shield(d);
    assert(d->player.shield == d->rules.player.shield && d->eventCount == 1);
}
static void wall(Duel *d) {
    const float thickness = .02f, speed = 120;
    Rules saved = d->rules;
    restart(d, 1);
    d->rules.boxCount = 1;
    d->rules.boxes[0] = (Box){{0, 0, 1}, {1, 1, thickness / 2}};
    d->porters[0].body.p = (Point){0, 0, 2};
    Gun g = d->rules.guns[RIVETER];
    assert(g.speed == speed);
    launch(d, d->player.id, RIVETER, (Point){0}, (Point){0, 0, 1}, g.damage);
    projectiles(d);
    assert(d->eventCount == 2 && d->events[1].kind == WALL && !d->hits);
    d->rules = saved;
}
static void muzzle(Duel *d) {
    const float tolerance = .001f, depth = 1, right = .25f, drop = .2f;
    const float distance = 10, thin = .01f, gap = .5f;
    Rules saved = d->rules;
    d->rules.count = 1;
    d->rules.homes[0] = (Point){0, 0, -distance};
    d->rules.boxCount = 0;
    restart(d, 1);
    Input press = {.fire = true, .aim = {0, 0, -1}, .muzzleOffset = {right, -drop, -depth}};
    update_gun(d, press);
    assert(d->events[0].kind == SHOT && d->shots[0].source == d->player.id);
    assert(length3(sub(d->events[0].p, press.muzzleOffset)) < tolerance);
    assert(length3(sub(d->shots[0].p, press.muzzleOffset)) < tolerance);
    const Point front = {0, 0, -distance + d->rules.porter.half.z};
    Point expected = unit(sub(front, press.muzzleOffset));
    assert(length3(sub(expected, unit(d->shots[0].velocity))) < tolerance);
    for (int tick = 0; tick < HZ && !d->hits; ++tick)
        projectiles(d);
    assert(d->hits == 1);

    // Low cover can occlude the barrel even when the reticle sees the target.
    for (int i = 1; i <= 2; i++) {
        restart(d, 1);
        d->rules.boxCount = 1;
        d->rules.boxes[0] = (Box){{0, -drop, -gap * i}, {1, drop - thin, thin}};
        assert(isinf(obstruction(&d->rules, press.eye, front)));
        update_gun(d, press);
        assert(d->eventCount == 2 && d->events[1].kind == WALL);
        assert(!d->shots[0].source && d->hits == 0 && d->fired == 1);
    }
    d->rules = saved;
    restart(d, 1);
}

static void mind(Duel *d) {
    restart(d, 1);
    Porter *p = d->porters;
    p->sees = true;
    p->alert = 1;
    p->token = true;
    assert(decide(d, p, false, 0) == ENGAGE);
    assert(!load_brain(d, "fn ai_decide( {"));
    assert(decide(d, p, false, 0) == ENGAGE);
    assert(load_brain(
        d, "fn ai_decide(k,s){\nif(s.sees_player){error(\"fixture\");}\nreturn \"work\";}"));
    assert(decide(d, p, false, 0) == COVER);
    assert(strstr(d->error, "line 2") && strstr(d->error, "fixture"));
    assert(load_brain(d, "fn ai_decide(k,s){return \"return\";}"));
    assert(decide(d, p, false, 0) == RETURN);
    assert(load_brain(d, script) && decide(d, p, false, 0) == ENGAGE);
}
static void memory(Duel *d) {
    Rules saved = d->rules;
    restart(d, 1);
    d->rules.count = 1;
    d->rules.boxCount = 0;
    const float distance = 18, wallZ = 23, hidden = 28, side = 4;
    Porter *p = d->porters;
    Input in = {.eye = {p->body.p.x, p->body.p.y, distance}};
    int seen = 0;
    for (; d->tick < ticks(d->rules.porter.detectSeconds); d->tick++) {
        d->eventCount = 0;
        think(d, in);
        seen |= 1 << p->intent;
    }
    assert(p->sees && (seen & (1 << SUSPICIOUS)) && (seen & (1 << ENGAGE)));
    d->rules.boxCount = 1;
    d->rules.boxes[0] = (Box){{in.eye.x, in.eye.y, wallZ}, {distance, 2, 1}};
    in.eye.z = hidden;
    in.eye.x += side;
    int finish = d->tick + ticks(d->rules.porter.searchSeconds + 1);
    for (; d->tick < finish; d->tick++) {
        d->eventCount = 0;
        think(d, in);
        seen |= 1 << p->intent;
        assert(!p->sees && p->last.z == distance && p->last.x == saved.homes[0].x);
    }
    assert((seen & (1 << SEARCH)) && (seen & (1 << RETURN)));
    d->rules = saved;
}
static Input aim(Duel *d, bool idle, unsigned seed) {
    Input in = {.player = d->rules.start, .eye = d->rules.start, .aim = {0, 0, -1}};
    const float left = -6, right = 11, eyeOffset = .68f;
    enum { speedVariants = 9, quarterSteps = 4, minimumMps = 3 };
    float speed = minimumMps + (float)(seed % speedVariants) / quarterSteps;
    if (!idle) {
        float stride = fmodf(d->rules.start.x - left + d->tick * speed / HZ, 2 * (right - left));
        in.player.x = right - fabsf(stride - (right - left));
        in.moving = true;
    }
    in.eye = in.player;
    in.eye.y += eyeOffset;
    if (idle)
        return in;
    for (int i = 0; i < d->rules.count; i++) {
        Target *target = &d->porters[i].body;
        Point delta = sub(target->p, in.eye);
        if (target->health > 0 && !isfinite(obstruction(&d->rules, in.eye, delta))) {
            in.aim = unit(delta);
            in.fire = true;
            break;
        }
    }
    return in;
}
static uint64_t fight(Duel *d, unsigned seed, bool idle) {
    const uint64_t prime = 1099511628211ULL;
    Entity old = d->porters[0].body.id;
    restart(d, seed);
    assert(!resolve(d, old) && d->alive == d->rules.count);
    uint64_t hash = 0;
    while (d->alive && d->player.health > 0 && d->tick < timeLimit) {
        advance(d, aim(d, idle, seed));
        int tokens = 0;
        for (int i = 0; i < d->rules.count; i++)
            tokens += d->porters[i].token;
        assert(tokens <= d->rules.porter.tokens && !d->overflow && !*d->error);
        for (int i = 0; i < d->eventCount; i++) {
            Event e = d->events[i];
            hash = hash * prime + e.tick;
            hash = hash * prime + e.sequence;
            hash = hash * prime + e.kind;
            hash = hash * prime + (e.source ? e.source - d->player.id + 1 : 0);
            hash = hash * prime + (e.target ? e.target - d->player.id + 1 : 0);
        }
    }
    assert(d->tick < timeLimit && (!idle || d->player.health == 0));
    return hash;
}
int main(void) {
    fh_init();
    Duel d = {0};
    read_text("opt/examples/fh/aurelia/data/combat.json", combat);
    read_text("opt/examples/fh/aurelia/data/scenes/arena.json", scene);
    read_text("opt/examples/fh/aurelia/scripts/porter.fh", script);
    assert(!rules_load(&d.rules, "{}", scene, d.error));
    assert(rules_load(&d.rules, combat, scene, d.error) && load_brain(&d, script));
    balance(&d);
    combo(&d);
    cadence(&d);
    shield(&d);
    wall(&d);
    muzzle(&d);
    mind(&d);
    memory(&d);
    puts("seed,seconds,shots,hits,accuracy_pct,death_cause");
    for (unsigned i = 0; i < trials; i++) {
        unsigned seed = d.rules.seed + i;
        uint64_t first = fight(&d, seed, i < idleTrials);
        assert(first == fight(&d, seed, i < idleTrials));
        printf("%u,%.3f,%d,%d,%.2f,%s\n", seed, (double)d.tick / HZ, d.fired, d.hits,
               d.fired ? (double)percent * d.hits / d.fired : 0,
               d.player.health > 0 ? "last_porter_riveter" : "player_porter_burst");
    }
    close_brain(&d);
    fh_deinit(NULL);
}
