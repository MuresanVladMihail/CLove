/*
 * The A* core (src/nav/nav.c) on its own, without the engine or FH, so it can
 * run under AddressSanitizer and UndefinedBehaviorSanitizer:
 *
 *   sh tests/nav/run.sh            # CC=clang or CC=gcc-14 to choose
 *
 * Every search result is checked against a Dijkstra written here from the
 * public accessors alone (not from the search's own neighbour code), on
 * generated grids and graphs, and every path is walked back to make sure it
 * is a real path with the cost the query reports.
 */
#include "../../src/include/nav.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...)                                                    \
    do {                                                                    \
        checks++;                                                           \
        if (!(cond)) {                                                      \
            failures++;                                                     \
            fprintf(stderr, "%s:%d: check failed: %s -- ", __FILE__, __LINE__, #cond); \
            fprintf(stderr, __VA_ARGS__);                                   \
            fputc('\n', stderr);                                            \
        }                                                                   \
    } while (0)

static bool close_to(double a, double b) {
    return fabs(a - b) <= 1e-9 * (1.0 + fabs(a) + fabs(b));
}

/* A small deterministic generator, so a failure reproduces anywhere. */
static uint32_t rng_state = 12345u;
static uint32_t rng(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}
static int rng_below(int n) { return (int) (rng() % (uint32_t) n); }

/* ------------------------------------------------------------------------ */
/* The oracle: Dijkstra over an explicit edge list                           */
/* ------------------------------------------------------------------------ */

typedef struct {
    int32_t to;
    double cost;
} Edge;

typedef struct {
    int32_t nodes;
    int32_t *first;     /* nodes + 1 */
    Edge *edges;
    int32_t edge_count;
} EdgeList;

static void edges_free(EdgeList *e) {
    free(e->first);
    free(e->edges);
}

/* The grid's moves, worked out from its public accessors. */
static EdgeList grid_edges(const nav_Map *grid) {
    int32_t w = nav_Grid_width(grid), h = nav_Grid_height(grid);
    bool diag = nav_Grid_diagonal(grid);
    EdgeList out;
    out.nodes = w * h;
    out.first = calloc((size_t) out.nodes + 1, sizeof *out.first);
    out.edges = malloc((size_t) out.nodes * 8 * sizeof *out.edges);
    out.edge_count = 0;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            int32_t u = y * w + x;
            out.first[u] = out.edge_count;
            bool blocked;
            nav_Grid_isBlocked(grid, x, y, &blocked);
            if (blocked) continue;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (dx == 0 && dy == 0) continue;
                    bool is_diag = dx != 0 && dy != 0;
                    if (is_diag && !diag) continue;
                    int32_t nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                    bool b;
                    nav_Grid_isBlocked(grid, nx, ny, &b);
                    if (b) continue;
                    if (is_diag) {
                        bool b1, b2;
                        nav_Grid_isBlocked(grid, nx, y, &b1);
                        nav_Grid_isBlocked(grid, x, ny, &b2);
                        if (b1 || b2) continue;
                    }
                    double c;
                    nav_Grid_getCost(grid, nx, ny, &c);
                    out.edges[out.edge_count].to = ny * w + nx;
                    out.edges[out.edge_count].cost = is_diag ? sqrt(2.0) * c : c;
                    out.edge_count++;
                }
            }
        }
    }
    out.first[out.nodes] = out.edge_count;
    return out;
}

/* Plain O(n^2) Dijkstra: slow, and too simple to be wrong. */
static double dijkstra(const EdgeList *e, int32_t start, int32_t goal) {
    double *dist = malloc((size_t) e->nodes * sizeof *dist);
    bool *done = calloc((size_t) e->nodes, sizeof *done);
    for (int32_t i = 0; i < e->nodes; ++i) dist[i] = INFINITY;
    dist[start] = 0.0;
    for (;;) {
        int32_t u = -1;
        for (int32_t i = 0; i < e->nodes; ++i)
            if (!done[i] && dist[i] < INFINITY && (u < 0 || dist[i] < dist[u])) u = i;
        if (u < 0 || u == goal) break;
        done[u] = true;
        for (int32_t k = e->first[u]; k < e->first[u + 1]; ++k) {
            double d = dist[u] + e->edges[k].cost;
            if (d < dist[e->edges[k].to]) dist[e->edges[k].to] = d;
        }
    }
    double result = dist[goal];
    free(dist);
    free(done);
    return result;
}

/* The path is a chain of real moves from start to goal whose costs add up to
 * what the query reported. */
static bool path_is_valid(const EdgeList *e, nav_Query *q) {
    int32_t n;
    const int32_t *path = nav_Query_path(q, &n);
    if (n < 1 || path[0] != nav_Query_start(q) || path[n - 1] != nav_Query_goal(q)) return false;
    double total = 0.0;
    for (int32_t i = 1; i < n; ++i) {
        bool linked = false;
        for (int32_t k = e->first[path[i - 1]]; k < e->first[path[i - 1] + 1]; ++k) {
            if (e->edges[k].to == path[i]) {
                total += e->edges[k].cost;
                linked = true;
                break;
            }
        }
        if (!linked) return false;
    }
    return close_to(total, nav_Query_cost(q));
}

static nav_Query *run_query(nav_Map *map, int32_t start, int32_t goal, int64_t slice) {
    nav_Query *q = NULL;
    nav_Error err = nav_Query_new(map, start, goal, NULL, &q);
    if (err) return NULL;
    while (nav_Query_step(q, slice, NULL) == nav_State_pending) {}
    return q;
}

static bool same_path(nav_Query *a, nav_Query *b) {
    int32_t na, nb;
    const int32_t *pa = nav_Query_path(a, &na);
    const int32_t *pb = nav_Query_path(b, &nb);
    if (na != nb) return false;
    for (int32_t i = 0; i < na; ++i)
        if (pa[i] != pb[i]) return false;
    return nav_Query_cost(a) == nav_Query_cost(b) &&
           nav_Query_expansions(a) == nav_Query_expansions(b);
}

/* ------------------------------------------------------------------------ */
/* Grids against the oracle                                                 */
/* ------------------------------------------------------------------------ */

static nav_Map *random_grid(int32_t w, int32_t h, bool diagonal, int blocked_pct, bool costs) {
    nav_Map *grid;
    if (nav_Grid_new(w, h, diagonal, &grid)) return NULL;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            if (rng_below(100) < blocked_pct) nav_Grid_setBlocked(grid, x, y, true);
            /* halves and whole numbers from 0.5 to 5, so the heuristic has
             * to scale down below 1 to stay a lower bound */
            if (costs) nav_Grid_setCost(grid, x, y, 0.5 * (1 + rng_below(10)));
        }
    }
    return grid;
}

static void test_grid_oracle(void) {
    int compared = 0, reachable = 0;
    for (int round = 0; round < 240; ++round) {
        int32_t w = 2 + rng_below(14), h = 2 + rng_below(14);
        bool diagonal = round % 3 == 0;
        bool costs = round % 2 == 0;
        nav_Map *grid = random_grid(w, h, diagonal, rng_below(40), costs);
        EdgeList e = grid_edges(grid);

        for (int k = 0; k < 6; ++k) {
            int32_t start = rng_below(w * h), goal = rng_below(w * h);
            double want = dijkstra(&e, start, goal);
            bool sb, gb;
            nav_Grid_isBlocked(grid, start % w, start / w, &sb);
            nav_Grid_isBlocked(grid, goal % w, goal / w, &gb);
            if (sb || gb) want = INFINITY;

            nav_Query *q = run_query(grid, start, goal, 1 + rng_below(7));
            CHECK(q != NULL, "query");
            nav_State st = nav_Query_state(q);
            if (want == INFINITY) {
                CHECK(st == nav_State_unreachable, "round %d: %d -> %d should be unreachable, got %s",
                      round, start, goal, nav_stateName(st));
            } else {
                reachable++;
                CHECK(st == nav_State_found, "round %d: %d -> %d should be found", round, start, goal);
                CHECK(close_to(nav_Query_cost(q), want), "round %d: cost %.12g, Dijkstra %.12g",
                      round, nav_Query_cost(q), want);
                CHECK(path_is_valid(&e, q), "round %d: the path is not a real path of that cost", round);
            }
            compared++;
            nav_Query_free(q);
        }
        edges_free(&e);
        nav_Map_release(grid);
    }
    CHECK(reachable > 300, "only %d of %d generated queries were reachable", reachable, compared);
    printf("grid oracle: %d queries, %d reachable\n", compared, reachable);
}

/* ------------------------------------------------------------------------ */
/* Graphs                                                                   */
/* ------------------------------------------------------------------------ */

static EdgeList graph_edges(const nav_Map *graph, const nav_Link *links, int32_t count) {
    EdgeList out;
    out.nodes = nav_Map_nodeCount(graph);
    out.first = calloc((size_t) out.nodes + 1, sizeof *out.first);
    out.edges = malloc(((size_t) count + 1) * sizeof *out.edges);
    out.edge_count = 0;
    for (int32_t u = 0; u < out.nodes; ++u) {
        out.first[u] = out.edge_count;
        bool ub;
        nav_Graph_isBlocked(graph, u, &ub);
        for (int32_t i = 0; i < count; ++i) {
            if (links[i].from != u || ub) continue;
            bool on, vb;
            double c;
            nav_Graph_isLinkEnabled(graph, u, links[i].to, &on);
            nav_Graph_isBlocked(graph, links[i].to, &vb);
            nav_Graph_getLinkCost(graph, u, links[i].to, &c);
            if (!on || vb) continue;
            out.edges[out.edge_count].to = links[i].to;
            out.edges[out.edge_count].cost = c;
            out.edge_count++;
        }
    }
    out.first[out.nodes] = out.edge_count;
    return out;
}

static void test_graph_oracle(void) {
    int compared = 0;
    for (int round = 0; round < 160; ++round) {
        int32_t n = 2 + rng_below(40);
        double *xyz = malloc((size_t) n * 3 * sizeof *xyz);
        for (int32_t i = 0; i < n * 3; ++i) xyz[i] = rng_below(2000) / 100.0;
        /* make every point distinct so a default-length link has a length */
        for (int32_t i = 0; i < n; ++i) xyz[3 * i + 2] = i * 0.25;

        int32_t cap = n * 4, count = 0;
        nav_Link *links = malloc((size_t) cap * sizeof *links);
        for (int32_t k = 0; k < cap; ++k) {
            int32_t a = rng_below(n), b = rng_below(n);
            bool dup = a == b;
            for (int32_t j = 0; j < count && !dup; ++j)
                dup = links[j].from == a && links[j].to == b;
            if (dup) continue;
            links[count].from = a;
            links[count].to = b;
            /* round 0 mod 4: some links cheaper than their length */
            links[count].cost = NAV_COST_LENGTH;
            if (round % 4 == 0 && rng_below(4) == 0) links[count].cost = 0.25 + rng_below(4);
            else if (rng_below(3) == 0) links[count].cost = 30.0 + rng_below(20);
            count++;
        }
        nav_Map *graph;
        nav_Error err = nav_Graph_new(xyz, n, links, count, &graph, NULL);
        CHECK(err == nav_Error_none, "graph: %s", nav_errorString(err));
        if (err) { free(xyz); free(links); continue; }
        if (round % 5 == 1) nav_Graph_setBlocked(graph, rng_below(n), true);
        if (round % 5 == 2 && count > 0)
            nav_Graph_setLinkEnabled(graph, links[0].from, links[0].to, false);

        EdgeList e = graph_edges(graph, links, count);
        for (int k = 0; k < 5; ++k) {
            int32_t start = rng_below(n), goal = rng_below(n);
            bool sb, gb;
            nav_Graph_isBlocked(graph, start, &sb);
            nav_Graph_isBlocked(graph, goal, &gb);
            double want = (sb || gb) ? INFINITY : dijkstra(&e, start, goal);
            nav_Query *q = run_query(graph, start, goal, 1 + rng_below(5));
            if (want == INFINITY) {
                CHECK(nav_Query_state(q) == nav_State_unreachable, "graph round %d unreachable", round);
            } else {
                CHECK(nav_Query_state(q) == nav_State_found, "graph round %d found", round);
                CHECK(close_to(nav_Query_cost(q), want), "graph round %d: cost %.12g, Dijkstra %.12g (%s)",
                      round, nav_Query_cost(q), want, nav_heuristicName(nav_Query_heuristic(q)));
                CHECK(path_is_valid(&e, q), "graph round %d: bad path", round);
            }
            compared++;
            nav_Query_free(q);
        }
        edges_free(&e);
        nav_Map_release(graph);
        free(xyz);
        free(links);
    }
    printf("graph oracle: %d queries\n", compared);
}

/* Two floors that overlap on the plan but only meet through a one-way ramp. */
static void test_ramp_and_floors(void) {
    /* floor 0: 0-1-2 at z 0, floor 1: 3-4-5 at z 3, right above them */
    double xyz[] = {0, 0, 0,  4, 0, 0,  8, 0, 0,
                    0, 0, 3,  4, 0, 3,  8, 0, 3};
    nav_Link links[] = {
        {0, 1, NAV_COST_LENGTH}, {1, 0, NAV_COST_LENGTH},
        {1, 2, NAV_COST_LENGTH}, {2, 1, NAV_COST_LENGTH},
        {3, 4, NAV_COST_LENGTH}, {4, 3, NAV_COST_LENGTH},
        {4, 5, NAV_COST_LENGTH}, {5, 4, NAV_COST_LENGTH},
        {2, 5, NAV_COST_LENGTH},            /* the ramp only goes up */
    };
    nav_Map *g;
    CHECK(nav_Graph_new(xyz, 6, links, 9, &g, NULL) == nav_Error_none, "ramp graph");
    CHECK(nav_Map_heuristic(g) == nav_Heuristic_euclidean, "links at their length keep Euclidean");

    nav_Query *up = run_query(g, 0, 3, 100);
    CHECK(nav_Query_state(up) == nav_State_found, "up the ramp");
    CHECK(close_to(nav_Query_cost(up), 4 + 4 + 3 + 4 + 4), "up costs the walk plus the ramp: %g",
          nav_Query_cost(up));
    int32_t n;
    const int32_t *p = nav_Query_path(up, &n);
    CHECK(n == 6 && p[0] == 0 && p[2] == 2 && p[3] == 5 && p[5] == 3, "and goes through the ramp");

    nav_Query *down = run_query(g, 3, 0, 100);
    CHECK(nav_Query_state(down) == nav_State_unreachable,
          "nothing leads down: overlapping floors do not connect by themselves");

    /* a link cheaper than its length turns the heuristic off rather than
     * letting it overestimate */
    nav_Query *before = run_query(g, 0, 5, 100);
    CHECK(close_to(nav_Query_cost(before), 4 + 4 + 3), "before the lift");
    CHECK(nav_Graph_setLinkCost(g, 2, 5, 0.5) == nav_Error_none, "a fast lift");
    CHECK(nav_Map_heuristic(g) == nav_Heuristic_zero, "a cheap link falls back to zero");
    nav_Query *lift = run_query(g, 0, 5, 100);
    CHECK(close_to(nav_Query_cost(lift), 8.5), "the lift is used: %g", nav_Query_cost(lift));
    CHECK(nav_Query_heuristic(lift) == nav_Heuristic_zero, "and the query searched without a heuristic");
    CHECK(nav_Graph_setLinkCost(g, 2, 5, NAV_COST_LENGTH) == nav_Error_none, "back to its length");
    CHECK(nav_Map_heuristic(g) == nav_Heuristic_euclidean, "and Euclidean again");

    /* disconnected floors */
    nav_Graph_setLinkEnabled(g, 2, 5, false);
    nav_Query *cut = run_query(g, 0, 5, 100);
    CHECK(nav_Query_state(cut) == nav_State_unreachable, "a closed ramp disconnects the floors");

    nav_Query_free(up);
    nav_Query_free(down);
    nav_Query_free(before);
    nav_Query_free(lift);
    nav_Query_free(cut);
    nav_Map_release(g);
}

/* ------------------------------------------------------------------------ */
/* States, slicing, storage, invalidation, cancellation, the scheduler     */
/* ------------------------------------------------------------------------ */

static void test_endpoints(void) {
    nav_Map *grid;
    nav_Grid_new(5, 5, false, &grid);

    nav_Query *same = run_query(grid, 12, 12, 1);
    int32_t n;
    const int32_t *p = nav_Query_path(same, &n);
    CHECK(nav_Query_state(same) == nav_State_found && n == 1 && p[0] == 12, "start == goal is one node");
    CHECK(nav_Query_cost(same) == 0.0 && nav_Query_expansions(same) == 0, "costing nothing");

    nav_Grid_setBlocked(grid, 4, 4, true);
    nav_Query *to_wall = run_query(grid, 0, 24, 1);
    CHECK(nav_Query_state(to_wall) == nav_State_unreachable, "a blocked goal is unreachable");
    nav_Query *from_wall = run_query(grid, 24, 0, 1);
    CHECK(nav_Query_state(from_wall) == nav_State_unreachable, "and so is a blocked start");
    nav_Query *self_wall = run_query(grid, 24, 24, 1);
    CHECK(nav_Query_state(self_wall) == nav_State_unreachable, "even when it is the goal too");

    /* walled in: the goal is free but nothing leads there */
    nav_Grid_setBlocked(grid, 4, 3, true);
    nav_Grid_setBlocked(grid, 3, 4, true);
    nav_Grid_setBlocked(grid, 4, 4, false);
    nav_Query *boxed = run_query(grid, 0, 24, 3);
    CHECK(nav_Query_state(boxed) == nav_State_unreachable, "an enclosed goal is unreachable");
    CHECK(nav_Query_expansions(boxed) == 22, "after expanding everything reachable: %llu",
          (unsigned long long) nav_Query_expansions(boxed));

    nav_Query *bad;
    CHECK(nav_Query_new(grid, -1, 0, NULL, &bad) == nav_Error_range, "a node below the map");
    CHECK(nav_Query_new(grid, 0, 25, NULL, &bad) == nav_Error_range, "a node past it");
    CHECK(nav_Grid_node(grid, 5, 0) == -1 && nav_Grid_node(grid, 0, -1) == -1, "cells off the grid");

    nav_Query_free(same);
    nav_Query_free(to_wall);
    nav_Query_free(from_wall);
    nav_Query_free(self_wall);
    nav_Query_free(boxed);
    nav_Map_release(grid);
}

static void test_slices_and_reuse(void) {
    rng_state = 777u;
    nav_Map *grid = random_grid(40, 30, false, 25, true);
    nav_Map *diag = random_grid(40, 30, true, 25, true);
    nav_Map *maps[2] = {grid, diag};
    for (int m = 0; m < 2; ++m) {
        nav_Map *map = maps[m];
        for (int k = 0; k < 30; ++k) {
            int32_t s = rng_below(1200), g = rng_below(1200);
            nav_Query *whole = run_query(map, s, g, INT64_MAX);
            int64_t slice = 1 + k % 9;
            nav_Query *sliced = run_query(map, s, g, slice);
            CHECK(nav_Query_state(whole) == nav_Query_state(sliced), "same outcome in slices");
            CHECK(same_path(whole, sliced), "slices of %lld find the same path, cost and expansions",
                  (long long) slice);
            nav_Query_free(whole);
            nav_Query_free(sliced);
        }
        /* one after another, the queries share one block of storage */
        CHECK(nav_Map_workspaceCount(map) == 1, "storage reused, %d blocks", nav_Map_workspaceCount(map));
    }

    /* two at once need two, and a third after they finish needs neither */
    nav_Grid_setBlocked(grid, 0, 0, false);
    nav_Grid_setBlocked(grid, 39, 29, false);
    nav_Query *a, *b;
    nav_Query_new(grid, 0, 1199, NULL, &a);
    nav_Query_new(grid, 1199, 0, NULL, &b);
    nav_Query_step(a, 5, NULL);
    nav_Query_step(b, 5, NULL);
    CHECK(nav_Map_workspaceCount(grid) == 2, "two pending queries hold two blocks");
    while (nav_Query_step(a, 64, NULL) == nav_State_pending) {}
    while (nav_Query_step(b, 64, NULL) == nav_State_pending) {}
    nav_Query *c = run_query(grid, 5, 900, 1);
    CHECK(nav_Map_workspaceCount(grid) == 2, "and the next query reuses one of them");
    nav_Query_free(a);
    nav_Query_free(b);
    nav_Query_free(c);
    nav_Map_release(grid);
    nav_Map_release(diag);
}

static void test_corners(void) {
    /* . #     a diagonal from (0,0) to (1,1) would cut the corner of (1,0)
     * . .                                                                 */
    nav_Map *grid;
    nav_Grid_new(2, 2, true, &grid);
    nav_Grid_setBlocked(grid, 1, 0, true);
    nav_Query *q = run_query(grid, 0, 3, 10);
    int32_t n;
    nav_Query_path(q, &n);
    CHECK(n == 3 && close_to(nav_Query_cost(q), 2.0), "goes round the corner, not across it");
    nav_Query_free(q);
    nav_Grid_setBlocked(grid, 1, 0, false);
    q = run_query(grid, 0, 3, 10);
    nav_Query_path(q, &n);
    CHECK(n == 2 && close_to(nav_Query_cost(q), sqrt(2.0)), "and across when it is clear");
    CHECK(nav_Query_heuristic(q) == nav_Heuristic_octile, "with the octile heuristic");
    nav_Query_free(q);
    nav_Map_release(grid);
}

static void test_invalidate_cancel(void) {
    nav_Map *grid;
    nav_Grid_new(30, 30, false, &grid);
    nav_Query *q;
    nav_Query_new(grid, 0, 899, NULL, &q);
    CHECK(nav_Query_step(q, 10, NULL) == nav_State_pending, "still going");
    uint64_t r = nav_Map_revision(grid);
    nav_Grid_setBlocked(grid, 15, 15, false);   /* already free: not a change */
    CHECK(nav_Map_revision(grid) == r, "a no-op leaves the revision alone");
    CHECK(nav_Query_state(q) == nav_State_pending, "and the query running");
    nav_Grid_setCost(grid, 15, 15, 2.0);
    CHECK(nav_Map_revision(grid) == r + 1, "a real change moves it");
    CHECK(nav_Query_state(q) == nav_State_invalidated, "and invalidates the pending query");
    int64_t spent = -1;
    CHECK(nav_Query_step(q, 10, &spent) == nav_State_invalidated && spent == 0, "which then does no work");
    CHECK(!nav_Query_cancel(q), "and cannot be cancelled any more");
    CHECK(nav_Query_cost(q) < 0, "nor has a cost");
    nav_Query_free(q);

    nav_Query_new(grid, 0, 899, NULL, &q);
    nav_Query_step(q, 10, NULL);
    CHECK(nav_Query_cancel(q), "cancelling a pending query");
    CHECK(nav_Query_state(q) == nav_State_cancelled, "leaves it cancelled");
    CHECK(nav_Query_step(q, 10, NULL) == nav_State_cancelled, "for good");
    nav_Query_free(q);

    /* a finished query keeps its result when the map moves on */
    nav_Query *done = run_query(grid, 0, 31, 100);
    nav_Grid_setBlocked(grid, 1, 0, true);
    CHECK(nav_Query_state(done) == nav_State_found, "a found path stays found");
    CHECK(nav_Query_revision(done) != nav_Map_revision(grid), "but says which revision it was for");
    nav_Query_free(done);

    /* a query keeps its map alive */
    nav_Query_new(grid, 0, 899, NULL, &q);
    nav_Map_release(grid);
    while (nav_Query_step(q, 50, NULL) == nav_State_pending) {}
    CHECK(nav_Query_state(q) == nav_State_found, "the map outlives the script's reference");
    nav_Query_free(q);
}

static void test_scheduler(void) {
    rng_state = 4242u;
    nav_Map *grid = random_grid(48, 48, false, 20, false);
    nav_Scheduler s;
    nav_Scheduler_init(&s);
    enum { N = 12 };
    nav_Query *shared[N], *alone[N];
    for (int i = 0; i < N; ++i) {
        int32_t a = rng_below(48 * 48), b = rng_below(48 * 48);
        nav_Query_new(grid, a, b, &s, &shared[i]);
        alone[i] = run_query(grid, a, b, INT64_MAX);
    }
    int frames = 0;
    int64_t total = 0;
    while (nav_Scheduler_pending(&s) > 0 && frames < 100000) {
        int64_t spent = nav_Scheduler_run(&s, 37);
        CHECK(spent <= 37, "a frame never spends more than its budget: %lld", (long long) spent);
        total += spent;
        frames++;
    }
    CHECK(nav_Scheduler_pending(&s) == 0, "everything finishes");
    uint64_t expanded = 0;
    for (int i = 0; i < N; ++i) {
        CHECK(nav_Query_state(shared[i]) == nav_Query_state(alone[i]), "query %d, same outcome", i);
        CHECK(same_path(shared[i], alone[i]), "query %d, same path under the shared budget", i);
        expanded += nav_Query_expansions(shared[i]);
    }
    CHECK((uint64_t) total == expanded, "the budget spent is the expansions done");

    /* round robin: with a budget of one a frame, every query moves */
    nav_Grid_setBlocked(grid, 0, 0, false);
    for (int i = 0; i < 3; ++i) nav_Grid_setBlocked(grid, 47 - i, 47, false);
    nav_Query *q[3];
    for (int i = 0; i < 3; ++i) nav_Query_new(grid, 0, 48 * 48 - 1 - i, &s, &q[i]);
    for (int i = 0; i < 3; ++i) nav_Scheduler_run(&s, 1);
    for (int i = 0; i < 3; ++i) CHECK(nav_Query_expansions(q[i]) == 1, "query %d had its turn", i);
    /* freeing or cancelling one takes it out of the line */
    nav_Query_cancel(q[1]);
    nav_Query_free(q[2]);
    CHECK(nav_Scheduler_pending(&s) == 1, "one left");
    while (nav_Scheduler_pending(&s) > 0) nav_Scheduler_run(&s, 100);
    nav_Query_free(q[0]);
    nav_Query_free(q[1]);
    for (int i = 0; i < N; ++i) {
        nav_Query_free(shared[i]);
        nav_Query_free(alone[i]);
    }
    nav_Map_release(grid);
}

static void test_bad_input(void) {
    nav_Map *m = NULL;
    CHECK(nav_Grid_new(0, 5, false, &m) == nav_Error_size && !m, "a zero-wide grid");
    CHECK(nav_Grid_new(5, -1, false, &m) == nav_Error_size, "a negative height");
    CHECK(nav_Grid_new(65536, 65536, false, &m) == nav_Error_size, "more cells than an int32 holds");
    CHECK(nav_Grid_new(4097, 4096, false, &m) == nav_Error_size, "more than NAV_MAX_NODES");

    nav_Grid_new(3, 3, false, &m);
    CHECK(nav_Grid_setCost(m, 0, 0, NAN) == nav_Error_value, "NaN cost");
    CHECK(nav_Grid_setCost(m, 0, 0, INFINITY) == nav_Error_value, "infinite cost");
    CHECK(nav_Grid_setCost(m, 0, 0, 0.0) == nav_Error_value, "zero cost");
    CHECK(nav_Grid_setCost(m, 0, 0, -1.0) == nav_Error_value, "negative cost");
    CHECK(nav_Grid_setCost(m, 0, 0, 2e9) == nav_Error_value, "a cost past NAV_MAX_COST");
    CHECK(nav_Grid_setCost(m, 3, 0, 1.0) == nav_Error_range, "a cell past the edge");
    CHECK(nav_Grid_setBlocked(m, 0, 3, true) == nav_Error_range, "and below it");
    bool b;
    CHECK(nav_Grid_isBlocked(m, -1, 0, &b) == nav_Error_range, "and left of it");
    CHECK(nav_Map_revision(m) == 0, "nothing rejected moved the revision");
    nav_Map_release(m);

    double xyz[] = {0, 0, 0, 1, 0, 0, 1, 0, 0};
    nav_Link self[] = {{0, 0, 1.0}};
    nav_Link out_of_range[] = {{0, 3, 1.0}};
    nav_Link dup[] = {{0, 1, 1.0}, {0, 1, 2.0}};
    nav_Link same_place[] = {{1, 2, NAV_COST_LENGTH}};
    nav_Link nan_cost[] = {{0, 1, NAN}};
    nav_Link zero_cost[] = {{0, 1, 0.0}};
    CHECK(nav_Graph_new(xyz, 3, self, 1, &m, NULL) == nav_Error_link, "a self loop");
    CHECK(nav_Graph_new(xyz, 3, out_of_range, 1, &m, NULL) == nav_Error_link, "a link to no node");
    int32_t which = -2;
    CHECK(nav_Graph_new(xyz, 3, dup, 2, &m, &which) == nav_Error_link && which == 1,
          "the same link twice, reported at the second: %d", which);
    CHECK(nav_Graph_new(xyz, 3, self, 1, &m, &which) == nav_Error_link && which == 0,
          "a bad link is named");
    CHECK(nav_Graph_new(xyz, 3, same_place, 1, &m, NULL) == nav_Error_link, "a link with no length");
    CHECK(nav_Graph_new(xyz, 3, nan_cost, 1, &m, NULL) == nav_Error_value, "a NaN link cost");
    CHECK(nav_Graph_new(xyz, 3, zero_cost, 1, &m, NULL) == nav_Error_value, "a zero link cost");
    CHECK(nav_Graph_new(xyz, 0, NULL, 0, &m, NULL) == nav_Error_size, "no nodes");
    double far[] = {0, 0, 2e8};
    CHECK(nav_Graph_new(far, 1, NULL, 0, &m, NULL) == nav_Error_value, "a point past NAV_MAX_COORD");
    double nan_point[] = {0, NAN, 0};
    CHECK(nav_Graph_new(nan_point, 1, NULL, 0, &m, NULL) == nav_Error_value, "a NaN point");

    nav_Link fine[] = {{0, 1, 1.0}};
    CHECK(nav_Graph_new(xyz, 3, fine, 1, &m, NULL) == nav_Error_none, "a good graph");
    CHECK(nav_Graph_setLinkEnabled(m, 1, 0, false) == nav_Error_nolink, "links are directed");
    CHECK(nav_Graph_setLinkCost(m, 0, 1, -2.0) == nav_Error_value, "a bad new cost");
    CHECK(nav_Graph_setBlocked(m, 3, true) == nav_Error_range, "a node past the end");
    double p[3];
    CHECK(nav_Graph_point(m, 2, p) == nav_Error_none && p[0] == 1.0, "a point reads back");
    nav_Map_release(m);
}

int main(void) {
    test_endpoints();
    test_corners();
    test_grid_oracle();
    test_graph_oracle();
    test_ramp_and_floors();
    test_slices_and_reuse();
    test_invalidate_cancel();
    test_scheduler();
    test_bad_input();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
