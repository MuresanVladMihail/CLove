/*
 * Synthetic timings for the A* core on the fixtures of the design note in
 * CLove PR #39: two 8x8 decks joined by one connector (a 3D graph), and a
 * 64x64 grid split by a wall with one gap at the far end -- each with 1 and
 * with 12 identical requests per batch, and with the connection closed.
 *
 *   cc -std=c99 -O2 src/nav/nav.c tests/nav/bench_nav.c -lm -o build/nav_bench
 *   build/nav_bench
 *
 * A batch creates its queries, runs them to the end, checks each result and
 * frees it; 20 batches warm up and 500 are timed, as in #39. These are
 * micro-benchmarks of the search alone, not frame times.
 */
#define _POSIX_C_SOURCE 199309L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include "../../src/include/nav.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { WARMUP = 20, SAMPLES = 500 };

/* macOS rounds CLOCK_MONOTONIC to microseconds; its raw uptime clock does not. */
#if defined(__APPLE__) && defined(CLOCK_UPTIME_RAW)
#define BENCH_CLOCK CLOCK_UPTIME_RAW
#else
#define BENCH_CLOCK CLOCK_MONOTONIC
#endif

static double now_us(void) {
    struct timespec t;
    clock_gettime(BENCH_CLOCK, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

static int compare(const void *a, const void *b) {
    double x = *(const double *) a, y = *(const double *) b;
    return (x > y) - (x < y);
}

static void fail(const char *what) {
    fprintf(stderr, "bench: %s\n", what);
    exit(1);
}

/* Two decks of 8x8 points, z = 0 and z = 1, four-neighbour links both ways,
 * and one connector between (4, 7) on each. */
static nav_Map *decks(bool closed) {
    enum { SIDE = 8, N = SIDE * SIDE * 2 };
    static double xyz[N * 3];
    static nav_Link links[N * 4 + 2];
    int count = 0;
    for (int z = 0; z < 2; ++z)
        for (int y = 0; y < SIDE; ++y)
            for (int x = 0; x < SIDE; ++x) {
                int id = z * SIDE * SIDE + y * SIDE + x;
                xyz[3 * id] = x;
                xyz[3 * id + 1] = y;
                xyz[3 * id + 2] = z;
                if (x + 1 < SIDE) {
                    links[count++] = (nav_Link) {id, id + 1, NAV_COST_LENGTH};
                    links[count++] = (nav_Link) {id + 1, id, NAV_COST_LENGTH};
                }
                if (y + 1 < SIDE) {
                    links[count++] = (nav_Link) {id, id + SIDE, NAV_COST_LENGTH};
                    links[count++] = (nav_Link) {id + SIDE, id, NAV_COST_LENGTH};
                }
            }
    int a = 7 * SIDE + 4, b = SIDE * SIDE + a;
    links[count++] = (nav_Link) {a, b, NAV_COST_LENGTH};
    links[count++] = (nav_Link) {b, a, NAV_COST_LENGTH};
    nav_Map *map;
    if (nav_Graph_new(xyz, N, links, count, &map, NULL)) fail("decks");
    if (closed) {
        nav_Graph_setLinkEnabled(map, a, b, false);
        nav_Graph_setLinkEnabled(map, b, a, false);
    }
    return map;
}

/* 64x64, a wall down x = 32 with one gap at y = 63. */
static nav_Map *walled(bool closed) {
    nav_Map *map;
    if (nav_Grid_new(64, 64, false, &map)) fail("grid");
    for (int y = 0; y < 64; ++y)
        if (y != 63 || closed) nav_Grid_setBlocked(map, 32, y, true);
    return map;
}

typedef struct {
    const char *name;
    nav_Map *map;
    int32_t start, goal;
    double cost;          /* < 0: unreachable */
} Fixture;

static void run(const Fixture *f, int requests) {
    double us[SAMPLES];
    uint64_t expanded = 0;
    nav_Query **q = malloc((size_t) requests * sizeof *q);
    for (int i = -WARMUP; i < SAMPLES; ++i) {
        expanded = 0;
        double t0 = now_us();
        for (int r = 0; r < requests; ++r) {
            if (nav_Query_new(f->map, f->start, f->goal, NULL, &q[r])) fail("query");
            nav_State st = nav_Query_step(q[r], INT64_MAX, NULL);
            int32_t n;
            nav_Query_path(q[r], &n);
            if (f->cost < 0) {
                if (st != nav_State_unreachable) fail("expected unreachable");
            } else if (st != nav_State_found || nav_Query_cost(q[r]) != f->cost ||
                       n != (int32_t) f->cost + 1) {
                fail("wrong path");
            }
            expanded += nav_Query_expansions(q[r]);
            nav_Query_free(q[r]);
        }
        if (i >= 0) us[i] = now_us() - t0;
    }
    free(q);
    qsort(us, SAMPLES, sizeof *us, compare);
    printf("| %-17s | %2d | %5llu | %8.1f | %8.1f | %8.1f | %8.1f | %d |\n",
           f->name, requests, (unsigned long long) (expanded / (uint64_t) requests),
           us[SAMPLES / 2], us[SAMPLES * 95 / 100 - 1], us[SAMPLES * 99 / 100 - 1], us[SAMPLES - 1],
           nav_Map_workspaceCount(f->map));
}

/* The same 12 requests started together and run through one scheduler with a
 * fixed number of expansions per frame. */
static void shared(const Fixture *f, int requests, int64_t budget) {
    nav_Scheduler s;
    nav_Scheduler_init(&s);
    nav_Query **q = malloc((size_t) requests * sizeof *q);
    for (int r = 0; r < requests; ++r)
        if (nav_Query_new(f->map, f->start, f->goal, &s, &q[r])) fail("query");
    int frames = 0;
    double worst = 0;
    while (nav_Scheduler_pending(&s) > 0) {
        double t0 = now_us();
        nav_Scheduler_run(&s, budget);
        double t = now_us() - t0;
        if (t > worst) worst = t;
        frames++;
    }
    for (int r = 0; r < requests; ++r) nav_Query_free(q[r]);
    free(q);
    printf("| %-17s | %2d | %6lld | %6d | %8.1f |\n", f->name, requests, (long long) budget,
           frames, worst);
}

int main(void) {
    nav_Map *open_decks = decks(false), *shut_decks = decks(true);
    nav_Map *open_grid = walled(false), *shut_grid = walled(true);
    Fixture fixtures[] = {
        {"Two 8x8 decks", open_decks, 0, 64 + 7, 22},
        {"Connector closed", shut_decks, 0, 64 + 7, -1},
        {"64x64 detour", open_grid, 0, 63, 189},
        {"Gap closed", shut_grid, 0, 63, -1},
    };
    printf("| Fixture | Requests | Expansions per request | Median us | p95 us | p99 us | Max us | Workspaces |\n");
    printf("|---|---:|---:|---:|---:|---:|---:|---:|\n");
    run(&fixtures[0], 1);
    run(&fixtures[0], 12);
    run(&fixtures[1], 1);
    run(&fixtures[1], 12);
    run(&fixtures[2], 1);
    run(&fixtures[2], 12);
    run(&fixtures[3], 1);
    run(&fixtures[3], 12);

    printf("\nShared budget (nav_Scheduler_run once per frame):\n\n");
    printf("| Fixture | Requests | Budget per frame | Frames | Worst frame us |\n");
    printf("|---|---:|---:|---:|---:|\n");
    shared(&fixtures[2], 12, 2000);
    shared(&fixtures[2], 12, 8000);
    shared(&fixtures[0], 12, 200);

    nav_Map_release(open_decks);
    nav_Map_release(shut_decks);
    nav_Map_release(open_grid);
    nav_Map_release(shut_grid);
    return 0;
}
