/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

/*
 * nav -- A* path search over a 2D grid or a 3D graph of linked points.
 *
 * Plain C99 with no engine or scripting dependency: src/fhapi/nav.c puts the
 * FH API on top, and tests/nav/test_nav.c drives it directly under ASan and
 * UBSan.
 *
 * A map (a grid or a graph) owns the walkable data. A query is one search from
 * a start to a goal on a map; it holds a reference to the map, so the map lives
 * as long as any query on it. A query is resumable: nav_Query_step(q, budget)
 * expands at most `budget` nodes and returns, so a large search can be spread
 * over many frames. Search storage (scores, parents, the open set) is borrowed
 * from a per-map pool when a query starts and handed back when it ends, so a
 * steady stream of queries allocates nothing but each result's path.
 *
 * Results are deterministic: the open set is a binary heap ordered by f, then
 * h, then node id, so equal-cost ties break the same way every run, and a
 * search sliced into steps of any size finds exactly the path a one-shot
 * search does.
 *
 * Every mutation that changes a map moves its revision. A pending query whose
 * map has moved since it started is invalidated rather than finished on data
 * that changed under it; a finished query keeps its result and its revision,
 * so a caller can tell a stale path by comparing revisions.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Limits. Nodes are addressed with int32_t and costs are doubles; with at most
 * NAV_MAX_NODES nodes and every cost at most NAV_MAX_COST, no path cost can
 * come anywhere near overflowing a double. */
#define NAV_MAX_NODES   (1 << 24)   /* cells of a grid, or points of a graph */
#define NAV_MAX_LINKS   (1 << 26)   /* directed links of a graph */
#define NAV_MAX_COST    1e9         /* per cell or per link */
#define NAV_MAX_COORD   1e8         /* |x|, |y|, |z| of a graph point, so that
                                       a link's length stays below NAV_MAX_COST */

/* A link whose cost is NAV_COST_LENGTH costs the straight-line distance
 * between its two points. */
#define NAV_COST_LENGTH (-1.0)

typedef enum {
    nav_Kind_grid,
    nav_Kind_graph
} nav_Kind;

typedef enum {
    nav_State_pending,
    nav_State_found,
    nav_State_unreachable,
    nav_State_invalidated,  /* the map changed while the search was running */
    nav_State_cancelled
} nav_State;

/* What the open set is ordered by besides g: a lower bound on the cost still
 * to go. Fixed for the lifetime of a query, from the map as it was when the
 * query started. */
typedef enum {
    nav_Heuristic_zero,       /* a graph with a link cheaper than its length */
    nav_Heuristic_manhattan,  /* a 4-neighbour grid */
    nav_Heuristic_octile,     /* a grid with diagonal moves */
    nav_Heuristic_euclidean   /* a graph whose links all cost their length or more */
} nav_Heuristic;

typedef enum {
    nav_Error_none = 0,
    nav_Error_memory,   /* an allocation failed */
    nav_Error_size,     /* a dimension or count is zero, negative or too big */
    nav_Error_range,    /* a cell or node is outside the map */
    nav_Error_value,    /* a cost or coordinate is NaN, infinite, <= 0 or too big */
    nav_Error_link,     /* a link with a bad end, a self loop, a duplicate or no length */
    nav_Error_nolink    /* there is no link between those two nodes */
} nav_Error;

typedef struct nav_Map nav_Map;
typedef struct nav_Query nav_Query;

/* One directed link of a graph. cost > 0, or NAV_COST_LENGTH. */
typedef struct {
    int32_t from;
    int32_t to;
    double cost;
} nav_Link;

/* Pending queries that share one work budget. Zero-initialise it (or call
 * nav_Scheduler_init) and hand it to nav_Query_new(); a query leaves it by
 * itself when it finishes, is cancelled or is freed. */
typedef struct nav_Scheduler {
    nav_Query *head;
    nav_Query *tail;
    int32_t count;
} nav_Scheduler;

const char *nav_errorString(nav_Error err);
const char *nav_stateName(nav_State state);
const char *nav_heuristicName(nav_Heuristic h);

/* ---- maps ---------------------------------------------------------------- */

/* A width x height grid, every cell walkable with cost 1. With `diagonal`,
 * a cell also reaches its four diagonal neighbours, at sqrt(2) times the cost
 * of the cell entered, but only when both cells it would cut past are
 * walkable. The map starts with one reference. */
nav_Error nav_Grid_new(int32_t width, int32_t height, bool diagonal, nav_Map **out);

/* `count` points, xyz[3 * i .. 3 * i + 2], and `link_count` directed links.
 * A two-way connection is two links. The map starts with one reference.
 * When the error is about one link and bad_link is not NULL, *bad_link is its
 * index (for a duplicate, the later of the two). */
nav_Error nav_Graph_new(const double *xyz, int32_t count,
                        const nav_Link *links, int32_t link_count, nav_Map **out,
                        int32_t *bad_link);

void nav_Map_retain(nav_Map *map);
void nav_Map_release(nav_Map *map);

nav_Kind nav_Map_kind(const nav_Map *map);
uint64_t nav_Map_revision(const nav_Map *map);
int32_t nav_Map_nodeCount(const nav_Map *map);
/* The heuristic a query started now would use. */
nav_Heuristic nav_Map_heuristic(nav_Map *map);
/* Search storage blocks this map has allocated so far, idle or in use. */
int32_t nav_Map_workspaceCount(const nav_Map *map);

/* ---- grids --------------------------------------------------------------- */

int32_t nav_Grid_width(const nav_Map *grid);
int32_t nav_Grid_height(const nav_Map *grid);
bool nav_Grid_diagonal(const nav_Map *grid);
/* The node id of cell (x, y): y * width + x. */
int32_t nav_Grid_node(const nav_Map *grid, int32_t x, int32_t y);
bool nav_Grid_contains(const nav_Map *grid, int32_t x, int32_t y);

nav_Error nav_Grid_setBlocked(nav_Map *grid, int32_t x, int32_t y, bool blocked);
nav_Error nav_Grid_isBlocked(const nav_Map *grid, int32_t x, int32_t y, bool *out);
/* What it costs to step into the cell. */
nav_Error nav_Grid_setCost(nav_Map *grid, int32_t x, int32_t y, double cost);
nav_Error nav_Grid_getCost(const nav_Map *grid, int32_t x, int32_t y, double *out);

/* ---- graphs -------------------------------------------------------------- */

int32_t nav_Graph_linkCount(const nav_Map *graph);
nav_Error nav_Graph_point(const nav_Map *graph, int32_t node, double out[3]);

nav_Error nav_Graph_setBlocked(nav_Map *graph, int32_t node, bool blocked);
nav_Error nav_Graph_isBlocked(const nav_Map *graph, int32_t node, bool *out);

/* The link from -> to; nav_Error_nolink when there is none. */
nav_Error nav_Graph_setLinkEnabled(nav_Map *graph, int32_t from, int32_t to, bool enabled);
nav_Error nav_Graph_isLinkEnabled(const nav_Map *graph, int32_t from, int32_t to, bool *out);
/* NAV_COST_LENGTH puts the link back to costing its length. */
nav_Error nav_Graph_setLinkCost(nav_Map *graph, int32_t from, int32_t to, double cost);
nav_Error nav_Graph_getLinkCost(const nav_Map *graph, int32_t from, int32_t to, double *out);

/* ---- queries ------------------------------------------------------------- */

/* A search from node `start` to node `goal` (for a grid, nav_Grid_node()).
 * It may be decided on the spot: start == goal is found with a one-node path,
 * and a blocked start or goal is unreachable. Otherwise it is pending until
 * stepped. With a scheduler, a pending query joins it. */
nav_Error nav_Query_new(nav_Map *map, int32_t start, int32_t goal,
                        nav_Scheduler *scheduler, nav_Query **out);
void nav_Query_free(nav_Query *query);

/* Expands at most `budget` nodes and answers the state it was left in. A
 * budget below 1 does no work. Answers how many nodes it expanded in *spent
 * when spent is not NULL. */
nav_State nav_Query_step(nav_Query *query, int64_t budget, int64_t *spent);
/* The state, noticing a map that changed under a pending query. */
nav_State nav_Query_state(nav_Query *query);
/* Stops a pending query; false when it was not pending. */
bool nav_Query_cancel(nav_Query *query);

nav_Map *nav_Query_map(const nav_Query *query);
int32_t nav_Query_start(const nav_Query *query);
int32_t nav_Query_goal(const nav_Query *query);
/* The map's revision when the query started. */
uint64_t nav_Query_revision(const nav_Query *query);
uint64_t nav_Query_expansions(const nav_Query *query);
nav_Heuristic nav_Query_heuristic(const nav_Query *query);
/* Once found: the path's node ids, start and goal included, and its cost.
 * Before that (or if it never is), a count of 0 and a cost of -1. */
const int32_t *nav_Query_path(const nav_Query *query, int32_t *count);
double nav_Query_cost(const nav_Query *query);
/* nav_Error_memory when the query was cancelled because its result could not
 * be allocated; nav_Error_none otherwise. */
nav_Error nav_Query_error(const nav_Query *query);

/* ---- a shared budget ----------------------------------------------------- */

void nav_Scheduler_init(nav_Scheduler *scheduler);
/* Spends up to `budget` expansions on the pending queries, round robin: each
 * gets an equal share, and what one does not need goes to the rest. The
 * queue rotates, so a budget smaller than the number of queries still
 * reaches all of them over successive calls. Answers what it spent. */
int64_t nav_Scheduler_run(nav_Scheduler *scheduler, int64_t budget);
int32_t nav_Scheduler_pending(const nav_Scheduler *scheduler);
