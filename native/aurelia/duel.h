#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum {
    HZ = 60,
    MAX_PORTERS = 6,
    MAX_BOXES = 32,
    MAX_SHOTS = 64,
    MAX_EVENTS = 128,
    MESSAGE_SIZE = 384
};
typedef struct {
    float x, y, z;
} Point;
typedef struct {
    Point p, half;
} Box;
typedef enum { RIVETER, ARC, BREAKER, PORTER_GUN } Weapon;
typedef enum { WORK, SUSPICIOUS, INVESTIGATE, ENGAGE, COVER, SEARCH, RETURN, DOWN } Intent;
typedef enum {
    SHOT,
    STRIKE,
    BREAK_SHIELD,
    KILL,
    WALL,
    WARNING,
    RESTORED,
    RELOAD,
    SCAN,
    JAM
} EventKind;
typedef uint32_t Entity;
typedef struct {
    float damage, shield, hull, fungus, rate, speed, kick;
} Gun;
typedef struct {
    float health, shield, shieldDelay, shieldFill, sprintLock;
    Point half;
} Suit;
typedef struct {
    float health, speed, interval, pause, warning, accuracy, vision, coneDegrees, crouchFactor,
        investigate, detectSeconds, searchSeconds, hearShot, hearScan, hearWalk, hearSprint,
        hearCrouch, missOffset, arrival, alertSpeed, reach, patrolSpan, reaction, aimSpread;
    Point half;
    int rounds, tokens, decisionHz;
} PorterRules;
typedef struct {
    Suit player;
    Gun guns[PORTER_GUN + 1];
    PorterRules porter;
    int magazine, reserve;
    float reload, charged, charge, cost, fullCost, maxHeat, coolRate, coolDelay, jam, range,
        switchTime;
    Point start, homes[MAX_PORTERS];
    Box boxes[MAX_BOXES];
    int count, boxCount;
    unsigned seed;
} Rules;
typedef struct {
    Point p;
    float health, shield;
    int recovery;
    bool fungus;
    Entity id;
} Target;
typedef struct {
    Target body;
    Intent intent;
    Point last;
    float yaw, alert, lost, flinch;
    bool sees, token, first, aware, searching;
    int burst, warning, pause;
} Porter;
typedef struct {
    Point p, velocity;
    Entity source;
    Weapon gun;
    float damage, remaining;
    int age;
} Shot;
typedef struct {
    int tick, sequence;
    EventKind kind;
    Entity source, target;
    Point p;
    Weapon gun;
    bool shield;
} Event;
typedef struct {
    Point player, eye, aim, muzzleOffset;
    bool fire, sprint, crouch, reload, swap, moving, scan;
} Input;
typedef struct {
    int ammo, reserve, cooldown, reload, jam, delay, lock, charge;
    float heat;
    Weapon current;
    bool held;
} Loadout;
typedef struct {
    Rules rules;
    Target player;
    Porter porters[MAX_PORTERS];
    Shot shots[MAX_SHOTS];
    Loadout gear;
    Event events[MAX_EVENTS];
    int tick, sequence, eventCount, alive, fired, hits, damageTaken;
    unsigned rng, generation;
    bool overflow;
    struct fh_program *brain;
    char error[MESSAGE_SIZE];
} Duel;

static inline Point add(Point a, Point b) { return (Point){a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline Point sub(Point a, Point b) { return (Point){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline Point scale(Point a, float s) { return (Point){a.x * s, a.y * s, a.z * s}; }
static inline float dot(Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length3(Point p);
Point unit(Point p);
int ticks(float seconds);
bool rules_load(Rules *r, const char *combat, const char *scene, char *error);
bool load_brain(Duel *d, const char *source);
void close_brain(Duel *d);
Intent decide(Duel *d, Porter *bot, bool away, float distance);
const char *intent_name(Intent state);
void restart(Duel *d, unsigned seed);
Target *resolve(Duel *d, Entity id);
void emit(Duel *d, Event event);
void advance(Duel *d, Input in);
float segment(Box box, Point origin, Point delta);
float obstruction(const Rules *r, Point origin, Point delta);
EventKind hurt(Target *target, Gun weapon, float base, int recovery);
void charge_shield(Duel *d);
void update_gun(Duel *d, Input in);
void launch(Duel *d, Entity id, Weapon gun, Point origin, Point direction, float damage);
void player_shot(Duel *d, Input in, Weapon gun, float damage);
void projectiles(Duel *d);
void think(Duel *d, Input in);
