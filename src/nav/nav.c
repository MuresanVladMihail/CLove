/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/*
 * A* over a grid or a graph. See src/include/nav.h for the contract; this
 * file is the how.
 *
 * - A node is an int32_t: y * width + x on a grid, the point's index on a
 *   graph. Everything per node lives in flat arrays indexed by it.
 * - Search storage is a Workspace: g, parent, the open set's heap and each
 *   node's place in it. A map keeps the workspaces its finished queries gave
 *   back and hands them to the next ones, so after the first few queries a
 *   search allocates only its result. A workspace is never cleared: each
 *   search bumps a stamp, and a node's data counts only when its stamp is the
 *   current one.
 * - The open set is a binary min-heap ordered by (f, h, node), with each
 *   node's heap index kept beside it for decrease-key. Ties therefore break
 *   the same way on every run and every platform, and slicing a search into
 *   steps cannot change what it finds: a step is nothing but "stop after n
 *   pops".
 * - Expansion never calls back into a script. The neighbours of a node come
 *   from the map's own arrays.
 */

#include "../include/nav.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define NAV_SQRT2 1.41421356237309504880

/* An entry of the open set. h rides along so ties can be broken on it and a
 * decrease-key does not have to recompute it. */
typedef struct {
    double f;
    double h;
    int32_t node;
} HeapEntry;

typedef struct Workspace {
    struct Workspace *next;     /* the map's idle list */
    uint32_t stamp;
    int32_t heap_len;
    double *g;
    HeapEntry *heap;            /* at most one entry per node */
    uint32_t *seen;             /* == stamp: g/parent/slot are this search's */
    int32_t *parent;
    int32_t *slot;              /* index in heap, or -1 once closed */
} Workspace;

typedef struct {
    int32_t to;
    bool enabled;
    double cost;
    double length;              /* straight-line distance between the ends */
} GraphLink;

struct nav_Map {
    nav_Kind kind;
    int32_t refs;
    uint64_t revision;
    int32_t nodes;
    uint8_t *blocked;           /* per node, both kinds */

    Workspace *idle;
    int32_t workspaces;         /* allocated so far, idle or lent out */

    /* grid */
    int32_t width;
    int32_t height;
    bool diagonal;
    double *cost;               /* per cell: what stepping into it costs */
    double min_cost;            /* scales the heuristic so it stays a lower bound */
    bool min_dirty;             /* the cheapest cell got dearer: recount it */

    /* graph */
    double *xyz;                /* 3 per point */
    int32_t *first;             /* links of node i: first[i] .. first[i + 1] - 1 */
    GraphLink *links;
    int32_t link_count;
    int32_t cheap_links;        /* links that cost less than their length */
};

struct nav_Query {
    nav_Map *map;
    Workspace *ws;              /* only while pending */
    nav_Scheduler *scheduler;   /* only while pending */
    nav_Query *prev;
    nav_Query *next;

    int32_t start;
    int32_t goal;
    nav_State state;
    nav_Error error;
    nav_Heuristic heuristic;
    double hscale;
    double target[3];           /* the goal: x, y on a grid, x, y, z on a graph */
    uint64_t revision;
    uint64_t expansions;

    int32_t *path;
    int32_t path_len;
    double cost;
};

/* ------------------------------------------------------------------------ */
/* Names                                                                    */
/* ------------------------------------------------------------------------ */

const char *nav_errorString(nav_Error err) {
    switch (err) {
        case nav_Error_none:   return "no error";
        case nav_Error_memory: return "out of memory";
        case nav_Error_size:   return "size out of range";
        case nav_Error_range:  return "outside the map";
        case nav_Error_value:  return "not a finite, positive value in range";
        case nav_Error_link:   return "invalid link";
        case nav_Error_nolink: return "no such link";
    }
    return "unknown error";
}

const char *nav_stateName(nav_State state) {
    switch (state) {
        case nav_State_pending:     return "pending";
        case nav_State_found:       return "found";
        case nav_State_unreachable: return "unreachable";
        case nav_State_invalidated: return "invalidated";
        case nav_State_cancelled:   return "cancelled";
    }
    return "unknown";
}

const char *nav_heuristicName(nav_Heuristic h) {
    switch (h) {
        case nav_Heuristic_zero:      return "zero";
        case nav_Heuristic_manhattan: return "manhattan";
        case nav_Heuristic_octile:    return "octile";
        case nav_Heuristic_euclidean: return "euclidean";
    }
    return "unknown";
}

/* ------------------------------------------------------------------------ */
/* Maps                                                                     */
/* ------------------------------------------------------------------------ */

static bool cost_ok(double cost) {
    /* NaN fails both comparisons */
    return cost > 0.0 && cost <= NAV_MAX_COST;
}

static bool coord_ok(double c) {
    return c >= -NAV_MAX_COORD && c <= NAV_MAX_COORD;
}

static void map_free(nav_Map *map) {
    Workspace *ws = map->idle;
    while (ws) {
        Workspace *next = ws->next;
        free(ws);
        ws = next;
    }
    free(map->blocked);
    free(map->cost);
    free(map->xyz);
    free(map->first);
    free(map->links);
    free(map);
}

void nav_Map_retain(nav_Map *map) {
    if (map) map->refs++;
}

void nav_Map_release(nav_Map *map) {
    if (map && --map->refs == 0) map_free(map);
}

nav_Kind nav_Map_kind(const nav_Map *map) { return map->kind; }
uint64_t nav_Map_revision(const nav_Map *map) { return map->revision; }
int32_t nav_Map_nodeCount(const nav_Map *map) { return map->nodes; }
int32_t nav_Map_workspaceCount(const nav_Map *map) { return map->workspaces; }

static double grid_min_cost(nav_Map *grid) {
    if (grid->min_dirty) {
        double low = grid->cost[0];
        for (int32_t i = 1; i < grid->nodes; ++i)
            if (grid->cost[i] < low) low = grid->cost[i];
        grid->min_cost = low;
        grid->min_dirty = false;
    }
    return grid->min_cost;
}

nav_Heuristic nav_Map_heuristic(nav_Map *map) {
    if (map->kind == nav_Kind_grid)
        return map->diagonal ? nav_Heuristic_octile : nav_Heuristic_manhattan;
    return map->cheap_links == 0 ? nav_Heuristic_euclidean : nav_Heuristic_zero;
}

/* ---- grids ---- */

nav_Error nav_Grid_new(int32_t width, int32_t height, bool diagonal, nav_Map **out) {
    *out = NULL;
    if (width < 1 || height < 1 || (int64_t) width * height > NAV_MAX_NODES)
        return nav_Error_size;

    nav_Map *grid = calloc(1, sizeof *grid);
    if (!grid) return nav_Error_memory;
    grid->kind = nav_Kind_grid;
    grid->refs = 1;
    grid->width = width;
    grid->height = height;
    grid->diagonal = diagonal;
    grid->nodes = width * height;
    grid->min_cost = 1.0;
    grid->blocked = calloc((size_t) grid->nodes, sizeof *grid->blocked);
    grid->cost = malloc((size_t) grid->nodes * sizeof *grid->cost);
    if (!grid->blocked || !grid->cost) {
        map_free(grid);
        return nav_Error_memory;
    }
    for (int32_t i = 0; i < grid->nodes; ++i) grid->cost[i] = 1.0;
    *out = grid;
    return nav_Error_none;
}

int32_t nav_Grid_width(const nav_Map *grid) { return grid->width; }
int32_t nav_Grid_height(const nav_Map *grid) { return grid->height; }
bool nav_Grid_diagonal(const nav_Map *grid) { return grid->diagonal; }

bool nav_Grid_contains(const nav_Map *grid, int32_t x, int32_t y) {
    return grid->kind == nav_Kind_grid &&
           x >= 0 && y >= 0 && x < grid->width && y < grid->height;
}

int32_t nav_Grid_node(const nav_Map *grid, int32_t x, int32_t y) {
    return nav_Grid_contains(grid, x, y) ? y * grid->width + x : -1;
}

nav_Error nav_Grid_setBlocked(nav_Map *grid, int32_t x, int32_t y, bool blocked) {
    if (!nav_Grid_contains(grid, x, y)) return nav_Error_range;
    int32_t i = y * grid->width + x;
    if ((grid->blocked[i] != 0) != blocked) {
        grid->blocked[i] = blocked ? 1 : 0;
        grid->revision++;
    }
    return nav_Error_none;
}

nav_Error nav_Grid_isBlocked(const nav_Map *grid, int32_t x, int32_t y, bool *out) {
    if (!nav_Grid_contains(grid, x, y)) return nav_Error_range;
    *out = grid->blocked[y * grid->width + x] != 0;
    return nav_Error_none;
}

nav_Error nav_Grid_setCost(nav_Map *grid, int32_t x, int32_t y, double cost) {
    if (!nav_Grid_contains(grid, x, y)) return nav_Error_range;
    if (!cost_ok(cost)) return nav_Error_value;
    int32_t i = y * grid->width + x;
    double old = grid->cost[i];
    if (old == cost) return nav_Error_none;
    grid->cost[i] = cost;
    grid->revision++;
    if (!grid->min_dirty) {
        if (cost < grid->min_cost) grid->min_cost = cost;
        else if (old == grid->min_cost) grid->min_dirty = true;
    }
    return nav_Error_none;
}

nav_Error nav_Grid_getCost(const nav_Map *grid, int32_t x, int32_t y, double *out) {
    if (!nav_Grid_contains(grid, x, y)) return nav_Error_range;
    *out = grid->cost[y * grid->width + x];
    return nav_Error_none;
}

/* ---- graphs ---- */

typedef struct {
    int32_t from;
    int32_t index;              /* where the caller had it, for error reports */
    GraphLink link;
} PendingLink;

static int compare_links(const void *a, const void *b) {
    const PendingLink *la = a, *lb = b;
    if (la->from != lb->from) return la->from < lb->from ? -1 : 1;
    if (la->link.to != lb->link.to) return la->link.to < lb->link.to ? -1 : 1;
    return 0;
}

static double distance3(const double *a, const double *b) {
    double dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return sqrt(dx * dx + dy * dy + dz * dz);
}

nav_Error nav_Graph_new(const double *xyz, int32_t count,
                        const nav_Link *links, int32_t link_count, nav_Map **out,
                        int32_t *bad_link) {
    int32_t bad = -1;
    *out = NULL;
    if (bad_link) *bad_link = -1;
    if (count < 1 || count > NAV_MAX_NODES || link_count < 0 || link_count > NAV_MAX_LINKS)
        return nav_Error_size;
    if (link_count > 0 && !links) return nav_Error_size;
    for (int64_t i = 0; i < (int64_t) count * 3; ++i)
        if (!coord_ok(xyz[i])) return nav_Error_value;

    nav_Map *graph = calloc(1, sizeof *graph);
    if (!graph) return nav_Error_memory;
    graph->kind = nav_Kind_graph;
    graph->refs = 1;
    graph->nodes = count;
    graph->link_count = link_count;
    graph->blocked = calloc((size_t) count, sizeof *graph->blocked);
    graph->xyz = malloc((size_t) count * 3 * sizeof *graph->xyz);
    graph->first = calloc((size_t) count + 1, sizeof *graph->first);
    /* one spare, so a graph without links still has a valid pointer */
    graph->links = malloc(((size_t) link_count + 1) * sizeof *graph->links);
    PendingLink *sorted = malloc(((size_t) link_count + 1) * sizeof *sorted);
    if (!graph->blocked || !graph->xyz || !graph->first || !graph->links || !sorted) {
        free(sorted);
        map_free(graph);
        return nav_Error_memory;
    }
    memcpy(graph->xyz, xyz, (size_t) count * 3 * sizeof *xyz);

    nav_Error err = nav_Error_none;
    for (int32_t i = 0; i < link_count && !err; ++i) {
        const nav_Link *in = &links[i];
        bad = i;
        if (in->from < 0 || in->from >= count || in->to < 0 || in->to >= count ||
            in->from == in->to) {
            err = nav_Error_link;
            break;
        }
        double length = distance3(&xyz[3 * in->from], &xyz[3 * in->to]);
        double cost = in->cost;
        if (cost == NAV_COST_LENGTH) {
            cost = length;
            /* two points in the same place have no length to stand in for a cost */
            if (!cost_ok(cost)) err = nav_Error_link;
        } else if (!cost_ok(cost)) {
            err = nav_Error_value;
        }
        sorted[i].from = in->from;
        sorted[i].index = i;
        sorted[i].link.to = in->to;
        sorted[i].link.enabled = true;
        sorted[i].link.cost = cost;
        sorted[i].link.length = length;
    }
    if (!err && link_count > 1) {
        qsort(sorted, (size_t) link_count, sizeof *sorted, compare_links);
        for (int32_t i = 1; i < link_count && !err; ++i) {
            if (compare_links(&sorted[i - 1], &sorted[i]) == 0) {
                err = nav_Error_link;
                bad = sorted[i - 1].index > sorted[i].index ? sorted[i - 1].index
                                                            : sorted[i].index;
            }
        }
    }
    if (err) {
        if (bad_link && (err == nav_Error_link || err == nav_Error_value)) *bad_link = bad;
        free(sorted);
        map_free(graph);
        return err;
    }

    /* compressed rows: node i's links are first[i] .. first[i + 1] - 1 */
    for (int32_t i = 0; i < link_count; ++i) {
        graph->links[i] = sorted[i].link;
        graph->first[sorted[i].from + 1]++;
        if (sorted[i].link.cost < sorted[i].link.length) graph->cheap_links++;
    }
    for (int32_t i = 0; i < count; ++i) graph->first[i + 1] += graph->first[i];
    free(sorted);
    *out = graph;
    return nav_Error_none;
}

int32_t nav_Graph_linkCount(const nav_Map *graph) {
    return graph->kind == nav_Kind_graph ? graph->link_count : 0;
}

static bool graph_has(const nav_Map *graph, int32_t node) {
    return graph->kind == nav_Kind_graph && node >= 0 && node < graph->nodes;
}

nav_Error nav_Graph_point(const nav_Map *graph, int32_t node, double out[3]) {
    if (!graph_has(graph, node)) return nav_Error_range;
    memcpy(out, &graph->xyz[3 * node], 3 * sizeof *out);
    return nav_Error_none;
}

nav_Error nav_Graph_setBlocked(nav_Map *graph, int32_t node, bool blocked) {
    if (!graph_has(graph, node)) return nav_Error_range;
    if ((graph->blocked[node] != 0) != blocked) {
        graph->blocked[node] = blocked ? 1 : 0;
        graph->revision++;
    }
    return nav_Error_none;
}

nav_Error nav_Graph_isBlocked(const nav_Map *graph, int32_t node, bool *out) {
    if (!graph_has(graph, node)) return nav_Error_range;
    *out = graph->blocked[node] != 0;
    return nav_Error_none;
}

static nav_Error find_link(const nav_Map *graph, int32_t from, int32_t to, GraphLink **out) {
    if (!graph_has(graph, from) || !graph_has(graph, to)) return nav_Error_range;
    /* the row is sorted by `to`, so this could bisect; rows are short */
    for (int32_t i = graph->first[from]; i < graph->first[from + 1]; ++i) {
        if (graph->links[i].to == to) {
            *out = &graph->links[i];
            return nav_Error_none;
        }
    }
    return nav_Error_nolink;
}

nav_Error nav_Graph_setLinkEnabled(nav_Map *graph, int32_t from, int32_t to, bool enabled) {
    GraphLink *link;
    nav_Error err = find_link(graph, from, to, &link);
    if (err) return err;
    if (link->enabled != enabled) {
        link->enabled = enabled;
        graph->revision++;
    }
    return nav_Error_none;
}

nav_Error nav_Graph_isLinkEnabled(const nav_Map *graph, int32_t from, int32_t to, bool *out) {
    GraphLink *link;
    nav_Error err = find_link(graph, from, to, &link);
    if (err) return err;
    *out = link->enabled;
    return nav_Error_none;
}

nav_Error nav_Graph_setLinkCost(nav_Map *graph, int32_t from, int32_t to, double cost) {
    GraphLink *link;
    nav_Error err = find_link(graph, from, to, &link);
    if (err) return err;
    if (cost == NAV_COST_LENGTH) cost = link->length;
    if (!cost_ok(cost)) return nav_Error_value;
    if (link->cost == cost) return nav_Error_none;
    graph->cheap_links -= link->cost < link->length;
    link->cost = cost;
    graph->cheap_links += link->cost < link->length;
    graph->revision++;
    return nav_Error_none;
}

nav_Error nav_Graph_getLinkCost(const nav_Map *graph, int32_t from, int32_t to, double *out) {
    GraphLink *link;
    nav_Error err = find_link(graph, from, to, &link);
    if (err) return err;
    *out = link->cost;
    return nav_Error_none;
}

/* ------------------------------------------------------------------------ */
/* Search storage                                                           */
/* ------------------------------------------------------------------------ */

/* One block per workspace: the struct, then the arrays, largest alignment
 * first. NAV_MAX_NODES keeps the total far below SIZE_MAX even where size_t
 * is 32 bits. */
static Workspace *workspace_acquire(nav_Map *map) {
    Workspace *ws = map->idle;
    if (ws) {
        map->idle = ws->next;
        ws->next = NULL;
        return ws;
    }

    size_t n = (size_t) map->nodes;
    size_t head = (sizeof(Workspace) + 15) & ~(size_t) 15;
    size_t at_g = head;
    size_t at_heap = at_g + n * sizeof(double);
    size_t at_seen = at_heap + n * sizeof(HeapEntry);
    size_t at_parent = at_seen + n * sizeof(uint32_t);
    size_t at_slot = at_parent + n * sizeof(int32_t);
    size_t total = at_slot + n * sizeof(int32_t);

    char *block = calloc(1, total);
    if (!block) return NULL;
    ws = (Workspace *) (void *) block;
    ws->g = (double *) (void *) (block + at_g);
    ws->heap = (HeapEntry *) (void *) (block + at_heap);
    ws->seen = (uint32_t *) (void *) (block + at_seen);
    ws->parent = (int32_t *) (void *) (block + at_parent);
    ws->slot = (int32_t *) (void *) (block + at_slot);
    map->workspaces++;
    return ws;
}

static void workspace_return(nav_Map *map, Workspace *ws) {
    ws->heap_len = 0;
    ws->next = map->idle;
    map->idle = ws;
}

/* A fresh search on old storage: everything stamped earlier stops counting. */
static void workspace_begin(Workspace *ws, int32_t nodes) {
    ws->heap_len = 0;
    if (++ws->stamp == 0) {
        memset(ws->seen, 0, (size_t) nodes * sizeof *ws->seen);
        ws->stamp = 1;
    }
}

/* ---- the open set ---- */

static inline bool heap_before(const HeapEntry *a, const HeapEntry *b) {
    if (a->f != b->f) return a->f < b->f;
    if (a->h != b->h) return a->h < b->h;
    return a->node < b->node;
}

static void heap_up(Workspace *ws, int32_t i) {
    HeapEntry e = ws->heap[i];
    while (i > 0) {
        int32_t parent = (i - 1) / 2;
        if (!heap_before(&e, &ws->heap[parent])) break;
        ws->heap[i] = ws->heap[parent];
        ws->slot[ws->heap[i].node] = i;
        i = parent;
    }
    ws->heap[i] = e;
    ws->slot[e.node] = i;
}

static void heap_down(Workspace *ws, int32_t i) {
    HeapEntry e = ws->heap[i];
    int32_t n = ws->heap_len;
    for (;;) {
        int32_t c = 2 * i + 1;
        if (c >= n) break;
        if (c + 1 < n && heap_before(&ws->heap[c + 1], &ws->heap[c])) c++;
        if (!heap_before(&ws->heap[c], &e)) break;
        ws->heap[i] = ws->heap[c];
        ws->slot[ws->heap[i].node] = i;
        i = c;
    }
    ws->heap[i] = e;
    ws->slot[e.node] = i;
}

static void heap_push(Workspace *ws, int32_t node, double f, double h) {
    int32_t i = ws->heap_len++;
    ws->heap[i].f = f;
    ws->heap[i].h = h;
    ws->heap[i].node = node;
    heap_up(ws, i);
}

static int32_t heap_pop(Workspace *ws) {
    int32_t node = ws->heap[0].node;
    if (--ws->heap_len > 0) {
        ws->heap[0] = ws->heap[ws->heap_len];
        heap_down(ws, 0);
    }
    ws->slot[node] = -1;
    return node;
}

/* ------------------------------------------------------------------------ */
/* Queries                                                                  */
/* ------------------------------------------------------------------------ */

static double heuristic(const nav_Query *q, int32_t node) {
    const nav_Map *map = q->map;
    switch (q->heuristic) {
        case nav_Heuristic_manhattan: {
            double dx = fabs((double) (node % map->width) - q->target[0]);
            double dy = fabs((double) (node / map->width) - q->target[1]);
            return q->hscale * (dx + dy);
        }
        case nav_Heuristic_octile: {
            double dx = fabs((double) (node % map->width) - q->target[0]);
            double dy = fabs((double) (node / map->width) - q->target[1]);
            double lo = dx < dy ? dx : dy, hi = dx < dy ? dy : dx;
            return q->hscale * (hi + (NAV_SQRT2 - 1.0) * lo);
        }
        case nav_Heuristic_euclidean:
            return distance3(&map->xyz[3 * node], q->target);
        case nav_Heuristic_zero:
            break;
    }
    return 0.0;
}

/* Reaching v from u for `step`. A node seen before but closed is reopened if
 * this is cheaper: with the heuristics here that only happens through
 * floating-point rounding, but it keeps the result optimal regardless. */
static inline void relax(nav_Query *q, Workspace *ws, int32_t u, int32_t v, double step) {
    double g = ws->g[u] + step;
    if (ws->seen[v] != ws->stamp) {
        double h = heuristic(q, v);
        ws->seen[v] = ws->stamp;
        ws->g[v] = g;
        ws->parent[v] = u;
        heap_push(ws, v, g + h, h);
        return;
    }
    if (!(g < ws->g[v])) return;
    ws->g[v] = g;
    ws->parent[v] = u;
    int32_t at = ws->slot[v];
    if (at >= 0) {
        ws->heap[at].f = g + ws->heap[at].h;
        heap_up(ws, at);
    } else {
        double h = heuristic(q, v);
        heap_push(ws, v, g + h, h);
    }
}

static void expand_grid(nav_Query *q, Workspace *ws, int32_t u) {
    static const int dx[4] = {1, -1, 0, 0};
    static const int dy[4] = {0, 0, 1, -1};
    /* diagonal k cuts past orthogonals side_x[k] and side_y[k] */
    static const int ddx[4] = {1, -1, 1, -1};
    static const int ddy[4] = {1, 1, -1, -1};
    static const int side_x[4] = {0, 1, 0, 1};
    static const int side_y[4] = {2, 2, 3, 3};

    const nav_Map *map = q->map;
    int32_t w = map->width, h = map->height;
    int32_t x = u % w, y = u / w;
    bool open[4];

    for (int k = 0; k < 4; ++k) {
        int32_t nx = x + dx[k], ny = y + dy[k];
        open[k] = false;
        if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
        int32_t v = ny * w + nx;
        if (map->blocked[v]) continue;
        open[k] = true;
        relax(q, ws, u, v, map->cost[v]);
    }
    if (!map->diagonal) return;

    /* Both cells a diagonal cuts past must be walkable, or an actor would
     * clip the corner of a wall. Both being in bounds puts the diagonal in
     * bounds too. */
    for (int k = 0; k < 4; ++k) {
        if (!open[side_x[k]] || !open[side_y[k]]) continue;
        int32_t v = (y + ddy[k]) * w + (x + ddx[k]);
        if (map->blocked[v]) continue;
        relax(q, ws, u, v, NAV_SQRT2 * map->cost[v]);
    }
}

static void expand_graph(nav_Query *q, Workspace *ws, int32_t u) {
    const nav_Map *map = q->map;
    for (int32_t i = map->first[u]; i < map->first[u + 1]; ++i) {
        const GraphLink *link = &map->links[i];
        if (!link->enabled || map->blocked[link->to]) continue;
        relax(q, ws, u, link->to, link->cost);
    }
}

static void scheduler_unlink(nav_Query *q) {
    nav_Scheduler *s = q->scheduler;
    if (!s) return;
    if (q->prev) q->prev->next = q->next; else s->head = q->next;
    if (q->next) q->next->prev = q->prev; else s->tail = q->prev;
    q->prev = q->next = NULL;
    q->scheduler = NULL;
    s->count--;
}

static void scheduler_append(nav_Scheduler *s, nav_Query *q) {
    q->scheduler = s;
    q->next = NULL;
    q->prev = s->tail;
    if (s->tail) s->tail->next = q; else s->head = q;
    s->tail = q;
    s->count++;
}

/* Leaves the pending state: the storage goes back to the map and the
 * scheduler lets go. */
static void finish(nav_Query *q, nav_State state) {
    q->state = state;
    if (q->ws) {
        workspace_return(q->map, q->ws);
        q->ws = NULL;
    }
    scheduler_unlink(q);
}

static bool set_path(nav_Query *q, int32_t len) {
    q->path = malloc((size_t) len * sizeof *q->path);
    if (!q->path) return false;
    q->path_len = len;
    return true;
}

/* Walks the parents back from the goal, once, into a path of its own. */
static void found(nav_Query *q) {
    Workspace *ws = q->ws;
    int32_t len = 0;
    for (int32_t v = q->goal; v >= 0 && len <= q->map->nodes; v = ws->parent[v]) len++;
    if (len > q->map->nodes || !set_path(q, len)) {
        /* a parent cycle cannot happen; running out of memory can */
        q->error = nav_Error_memory;
        finish(q, nav_State_cancelled);
        return;
    }
    int32_t i = len;
    for (int32_t v = q->goal; v >= 0; v = ws->parent[v]) q->path[--i] = v;
    q->cost = ws->g[q->goal];
    finish(q, nav_State_found);
}

nav_Error nav_Query_new(nav_Map *map, int32_t start, int32_t goal,
                        nav_Scheduler *scheduler, nav_Query **out) {
    *out = NULL;
    if (start < 0 || start >= map->nodes || goal < 0 || goal >= map->nodes)
        return nav_Error_range;

    nav_Query *q = calloc(1, sizeof *q);
    if (!q) return nav_Error_memory;
    q->map = map;
    nav_Map_retain(map);
    q->start = start;
    q->goal = goal;
    q->revision = map->revision;
    q->cost = -1.0;
    q->heuristic = nav_Map_heuristic(map);
    q->hscale = 1.0;
    if (map->kind == nav_Kind_grid) {
        q->hscale = grid_min_cost(map);
        q->target[0] = (double) (goal % map->width);
        q->target[1] = (double) (goal / map->width);
    } else {
        memcpy(q->target, &map->xyz[3 * goal], sizeof q->target);
    }

    if (map->blocked[start] || map->blocked[goal]) {
        q->state = nav_State_unreachable;
    } else if (start == goal) {
        if (!set_path(q, 1)) {
            nav_Query_free(q);
            return nav_Error_memory;
        }
        q->path[0] = start;
        q->cost = 0.0;
        q->state = nav_State_found;
    } else {
        Workspace *ws = workspace_acquire(map);
        if (!ws) {
            nav_Query_free(q);
            return nav_Error_memory;
        }
        q->ws = ws;
        workspace_begin(ws, map->nodes);
        double h = heuristic(q, start);
        ws->seen[start] = ws->stamp;
        ws->g[start] = 0.0;
        ws->parent[start] = -1;
        heap_push(ws, start, h, h);
        q->state = nav_State_pending;
        if (scheduler) scheduler_append(scheduler, q);
    }
    *out = q;
    return nav_Error_none;
}

void nav_Query_free(nav_Query *q) {
    if (!q) return;
    if (q->ws) workspace_return(q->map, q->ws);
    scheduler_unlink(q);
    free(q->path);
    nav_Map_release(q->map);
    free(q);
}

nav_State nav_Query_state(nav_Query *q) {
    if (q->state == nav_State_pending && q->map->revision != q->revision)
        finish(q, nav_State_invalidated);
    return q->state;
}

nav_State nav_Query_step(nav_Query *q, int64_t budget, int64_t *spent) {
    int64_t done = 0;
    if (spent) *spent = 0;
    if (nav_Query_state(q) != nav_State_pending || budget < 1) return q->state;

    void (*expand)(nav_Query *, Workspace *, int32_t) =
        q->map->kind == nav_Kind_grid ? expand_grid : expand_graph;
    Workspace *ws = q->ws;

    while (done < budget && ws->heap_len > 0) {
        int32_t u = heap_pop(ws);
        done++;
        q->expansions++;
        if (u == q->goal) {
            found(q);
            break;
        }
        expand(q, ws, u);
    }
    /* an exhausted open set is reported now, not one step later */
    if (q->state == nav_State_pending && ws->heap_len == 0)
        finish(q, nav_State_unreachable);
    if (spent) *spent = done;
    return q->state;
}

bool nav_Query_cancel(nav_Query *q) {
    if (nav_Query_state(q) != nav_State_pending) return false;
    finish(q, nav_State_cancelled);
    return true;
}

nav_Map *nav_Query_map(const nav_Query *q) { return q->map; }
int32_t nav_Query_start(const nav_Query *q) { return q->start; }
int32_t nav_Query_goal(const nav_Query *q) { return q->goal; }
uint64_t nav_Query_revision(const nav_Query *q) { return q->revision; }
uint64_t nav_Query_expansions(const nav_Query *q) { return q->expansions; }
nav_Heuristic nav_Query_heuristic(const nav_Query *q) { return q->heuristic; }
nav_Error nav_Query_error(const nav_Query *q) { return q->error; }

const int32_t *nav_Query_path(const nav_Query *q, int32_t *count) {
    if (q->state != nav_State_found) {
        *count = 0;
        return NULL;
    }
    *count = q->path_len;
    return q->path;
}

double nav_Query_cost(const nav_Query *q) {
    return q->state == nav_State_found ? q->cost : -1.0;
}

/* ------------------------------------------------------------------------ */
/* A shared budget                                                          */
/* ------------------------------------------------------------------------ */

void nav_Scheduler_init(nav_Scheduler *s) {
    s->head = s->tail = NULL;
    s->count = 0;
}

int32_t nav_Scheduler_pending(const nav_Scheduler *s) { return s->count; }

int64_t nav_Scheduler_run(nav_Scheduler *s, int64_t budget) {
    int64_t spent = 0;
    /* Every turn either expands at least one node or finishes its query (an
     * empty open set, a changed map), so each pass makes progress. */
    while (spent < budget && s->head) {
        int64_t share = (budget - spent) / s->count;
        if (share < 1) share = 1;
        int32_t turns = s->count;
        for (int32_t i = 0; i < turns && s->head && spent < budget; ++i) {
            nav_Query *q = s->head;
            int64_t left = budget - spent;
            int64_t used = 0;
            nav_Query_step(q, share < left ? share : left, &used);
            spent += used;
            /* still pending: to the back of the line */
            if (q->scheduler == s) {
                scheduler_unlink(q);
                scheduler_append(s, q);
            }
        }
    }
    return spent;
}
