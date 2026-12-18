#include "duel.h"
#include "cJSON.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static const float numericLimit = 10000;
static const float minTime = 0.001f;

static bool scalar(const cJSON *item, float *out, float min, float max) {
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble) || item->valuedouble < min ||
        item->valuedouble > max)
        return false;
    *out = (float)item->valuedouble;
    return true;
}
static bool number(const cJSON *group, const char *name, float *out) {
    return scalar(cJSON_GetObjectItemCaseSensitive(group, name), out, minTime, numericLimit);
}
static bool whole(const cJSON *group, const char *name, int *out) {
    float n;
    if (!number(group, name, &n) || n != floorf(n))
        return false;
    *out = (int)n;
    return true;
}
static bool vector(const cJSON *v, Point *p, bool size) {
    enum { axes = 3 };
    float min = size ? minTime : -numericLimit;
    return cJSON_IsArray(v) && cJSON_GetArraySize(v) == axes &&
           scalar(cJSON_GetArrayItem(v, 0), &p->x, min, numericLimit) &&
           scalar(cJSON_GetArrayItem(v, 1), &p->y, min, numericLimit) &&
           scalar(cJSON_GetArrayItem(v, 2), &p->z, min, numericLimit);
}
static bool layout(Rules *r, const cJSON *s) {
    const cJSON *homes = cJSON_GetObjectItemCaseSensitive(s, "porters");
    const cJSON *boxes = cJSON_GetObjectItemCaseSensitive(s, "boxes");
    int seed;
    if (!whole(s, "seed", &seed) ||
        !vector(cJSON_GetObjectItemCaseSensitive(s, "start"), &r->start, false) ||
        !cJSON_IsArray(homes) || !cJSON_IsArray(boxes))
        return false;
    r->seed = (unsigned)seed;
    r->count = cJSON_GetArraySize(homes);
    r->boxCount = cJSON_GetArraySize(boxes);
    if (r->count < 1 || r->count > MAX_PORTERS || r->boxCount < 1 || r->boxCount > MAX_BOXES)
        return false;
    for (int i = 0; i < r->count; i++)
        if (!vector(cJSON_GetArrayItem(homes, i), &r->homes[i], false))
            return false;
    for (int i = 0; i < r->boxCount; i++) {
        cJSON *b = cJSON_GetArrayItem(boxes, i);
        if (!vector(cJSON_GetObjectItemCaseSensitive(b, "p"), &r->boxes[i].p, false) ||
            !vector(cJSON_GetObjectItemCaseSensitive(b, "half"), &r->boxes[i].half, true))
            return false;
    }
    return true;
}

#define FIELD(obj, key) number(group, #key, &(obj)->key)
#define INTEGER(obj, key) whole(group, #key, &(obj)->key)
static bool suit(Suit *s, const cJSON *group) {
    return FIELD(s, health) && FIELD(s, shield) && FIELD(s, shieldDelay) && FIELD(s, shieldFill) &&
           FIELD(s, sprintLock) &&
           vector(cJSON_GetObjectItemCaseSensitive(group, "half"), &s->half, true);
}
static bool gun(Gun *g, const cJSON *group) {
    return FIELD(g, damage) && FIELD(g, shield) && FIELD(g, hull) && FIELD(g, fungus) &&
           FIELD(g, rate);
}
static bool weapons(Rules *r, const cJSON *root) {
    const cJSON *group = cJSON_GetObjectItemCaseSensitive(root, "riveter");
    Gun *g = &r->guns[RIVETER];
    if (!gun(g, group) || !FIELD(g, speed) || !FIELD(g, kick) || !INTEGER(r, magazine) ||
        !INTEGER(r, reserve) || !FIELD(r, reload))
        return false;
    group = cJSON_GetObjectItemCaseSensitive(root, "arc");
    g = &r->guns[ARC];
    return gun(g, group) && FIELD(g, speed) && FIELD(g, kick) && FIELD(r, charged) &&
           FIELD(r, charge) && FIELD(r, cost) && FIELD(r, fullCost) && FIELD(r, maxHeat) &&
           FIELD(r, coolRate) && FIELD(r, coolDelay) && FIELD(r, jam) &&
           gun(&r->guns[BREAKER], cJSON_GetObjectItemCaseSensitive(root, "breaker"));
}
static bool porters(Rules *r, const cJSON *group) {
    Gun *g = &r->guns[PORTER_GUN];
    g->hull = g->shield = g->fungus = 1;
    PorterRules *p = &r->porter;
    const float fullCircle = 360;
    return FIELD(g, damage) && number(group, "boltSpeed", &g->speed) &&
           vector(cJSON_GetObjectItemCaseSensitive(group, "half"), &p->half, true) &&
           FIELD(p, health) && FIELD(p, speed) && FIELD(p, interval) && FIELD(p, pause) &&
           FIELD(p, warning) && FIELD(p, accuracy) && FIELD(p, vision) && FIELD(p, coneDegrees) &&
           FIELD(p, crouchFactor) && FIELD(p, investigate) && FIELD(p, detectSeconds) &&
           FIELD(p, searchSeconds) && FIELD(p, hearShot) && FIELD(p, hearScan) &&
           FIELD(p, hearWalk) && FIELD(p, hearSprint) && FIELD(p, hearCrouch) &&
           FIELD(p, missOffset) && FIELD(p, arrival) && FIELD(p, alertSpeed) && FIELD(p, reach) &&
           FIELD(p, patrolSpan) && FIELD(p, reaction) && FIELD(p, aimSpread) &&
           INTEGER(p, rounds) && INTEGER(p, tokens) && INTEGER(p, decisionHz) &&
           p->decisionHz <= HZ && HZ % p->decisionHz == 0 && p->tokens <= MAX_PORTERS &&
           p->accuracy <= 1 && p->investigate <= 1 && p->coneDegrees <= fullCircle &&
           p->crouchFactor <= 1;
}
bool rules_load(Rules *r, const char *combat, const char *scene, char *error) {
    cJSON *root = cJSON_ParseWithOpts(combat, NULL, true);
    cJSON *s = cJSON_ParseWithOpts(scene, NULL, true);
    const cJSON *group = cJSON_GetObjectItemCaseSensitive(root, "effects");
    const char *why = NULL;
    int version;
    *r = (Rules){0};
    if (!whole(s, "version", &version) || version != 1 || !layout(r, s))
        why = "scenes/arena.json version, start, porters or boxes";
    else if (!whole(root, "version", &version) || version != 1)
        why = "combat.json version";
    else if (!suit(&r->player, cJSON_GetObjectItemCaseSensitive(root, "player")))
        why = "combat.json player";
    else if (!weapons(r, root))
        why = "combat.json riveter, arc or breaker";
    else if (!porters(r, cJSON_GetObjectItemCaseSensitive(root, "porter")))
        why = "combat.json porter";
    else if (!FIELD(r, range) || !FIELD(r, switchTime))
        why = "combat.json effects";
    cJSON_Delete(root);
    cJSON_Delete(s);
    if (why)
        snprintf(error, MESSAGE_SIZE, "Invalid data/%s", why);
    return !why;
}
