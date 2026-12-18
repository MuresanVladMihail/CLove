/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/*
 * love.nav: A* path search for FH, on top of src/nav/nav.c.
 *
 * Three kinds of object, all with methods through the love.nav table
 * (src/fhapi/namespace.c), so grid:setBlocked(x, y, true) is
 * love_nav_setBlocked(grid, x, y, true):
 *
 *   grid   love_nav_newGrid(w, h [, diagonal])  cells (x, y), zero-based
 *   graph  love_nav_newGraph(nodes, links)      points and directed links
 *   query  map:request(...)                     one search, stepped
 *
 * Lifetime. A query holds its map twice over: the C query has a reference on
 * the C map (so the order in which the collector frees the two never
 * matters), and the query's FH object retains the map's FH object (so the
 * script gets the same grid back from query:getMap(), and the grid it built
 * is not collected while a search on it is pending).
 *
 * Nothing here calls back into the script: a search reads the map's own
 * arrays. A finished query's path is turned into FH arrays once, the first
 * time it is asked for, and the same array is handed out after that.
 */

#include "nav.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../3rdparty/FH/src/program.h"
#include "../3rdparty/FH/src/value.h"
#include "../include/nav.h"

/* Every query a script starts joins this, so love_nav_update(budget) can
 * share one budget between all of them. A query leaves it when it finishes,
 * is cancelled or is collected. */
static nav_Scheduler scheduler;

/* The five state names, made once and kept in a global the collector marks,
 * so step() and getState() -- called every frame -- allocate nothing. */
static const char *const StateNames = "$clove.nav.states";

enum { SLOT_MAP, SLOT_PATH, SLOT_COUNT };

/* ------------------------------------------------------------------------ */
/* Objects                                                                  */
/* ------------------------------------------------------------------------ */

static void map_gc(void *ptr) { nav_Map_release(ptr); }
static void query_gc(void *ptr) { nav_Query_free(ptr); }

static bool is_map(struct fh_value *v) {
    return fh_is_c_obj_of_type(v, FH_NAV_GRID) || fh_is_c_obj_of_type(v, FH_NAV_GRAPH);
}

static const char *kind_of(struct fh_program *prog, struct fh_value *v) {
    if (fh_is_c_obj_of_type(v, FH_NAV_GRID)) return "a nav grid";
    if (fh_is_c_obj_of_type(v, FH_NAV_GRAPH)) return "a nav graph";
    if (fh_is_c_obj_of_type(v, FH_NAV_QUERY)) return "a nav query";
    return fh_type_to_str(prog, v->type);
}

static int usage(struct fh_program *prog, const char *fn, const char *shape, int n_args) {
    return fh_set_error(prog, "%s: expected %s, got %d argument%s", fn, shape, n_args,
                        n_args == 1 ? "" : "s");
}

static nav_Map *arg_map(struct fh_program *prog, const char *fn, struct fh_value *v) {
    if (is_map(v)) return fh_get_c_obj_value(v);
    fh_set_error(prog, "%s: expected a nav grid or graph as argument 1, got %s", fn, kind_of(prog, v));
    return NULL;
}

static nav_Map *arg_grid(struct fh_program *prog, const char *fn, struct fh_value *v) {
    if (fh_is_c_obj_of_type(v, FH_NAV_GRID)) return fh_get_c_obj_value(v);
    fh_set_error(prog, "%s: expected a nav grid as argument 1, got %s", fn, kind_of(prog, v));
    return NULL;
}

static nav_Map *arg_graph(struct fh_program *prog, const char *fn, struct fh_value *v) {
    if (fh_is_c_obj_of_type(v, FH_NAV_GRAPH)) return fh_get_c_obj_value(v);
    fh_set_error(prog, "%s: expected a nav graph as argument 1, got %s", fn, kind_of(prog, v));
    return NULL;
}

static nav_Query *arg_query(struct fh_program *prog, const char *fn, struct fh_value *v) {
    if (fh_is_c_obj_of_type(v, FH_NAV_QUERY)) return fh_get_c_obj_value(v);
    fh_set_error(prog, "%s: expected a nav query as argument 1, got %s", fn, kind_of(prog, v));
    return NULL;
}

/* ------------------------------------------------------------------------ */
/* Arguments                                                                */
/* ------------------------------------------------------------------------ */

/* A whole number: 3 and 3.0 both are, 3.5, NaN and the infinities are not.
 * The range is the caller's to check, so it can say what the range is. */
static int arg_whole(struct fh_program *prog, const char *fn, struct fh_value *v,
                     const char *what, int64_t *out) {
    if (fh_is_integer(v)) {
        *out = fh_get_integer(v);
        return 0;
    }
    if (!fh_is_float(v))
        return fh_set_error(prog, "%s: %s must be a number, got %s", fn, what, kind_of(prog, v));
    double d = fh_get_float(v);
    if (!isfinite(d) || d != floor(d))
        return fh_set_error(prog, "%s: %s must be a whole number, got %g", fn, what, d);
    /* far past any cell, node or budget, and short of int64's edge */
    if (d < -9.0e15 || d > 9.0e15)
        return fh_set_error(prog, "%s: %s is out of range, got %g", fn, what, d);
    *out = (int64_t) d;
    return 0;
}

static int arg_bool(struct fh_program *prog, const char *fn, struct fh_value *v,
                    const char *what, bool *out) {
    if (!fh_is_bool(v))
        return fh_set_error(prog, "%s: %s must be true or false, got %s", fn, what, kind_of(prog, v));
    *out = fh_get_bool(v);
    return 0;
}

static int arg_cost(struct fh_program *prog, const char *fn, struct fh_value *v,
                    const char *what, double *out) {
    if (!fh_is_number(v))
        return fh_set_error(prog, "%s: %s must be a number, got %s", fn, what, kind_of(prog, v));
    double d = fh_get_number(v);
    if (!(d > 0.0 && d <= NAV_MAX_COST))
        return fh_set_error(prog, "%s: %s must be a finite number above 0 and at most %g, got %g",
                            fn, what, NAV_MAX_COST, d);
    *out = d;
    return 0;
}

static int arg_budget(struct fh_program *prog, const char *fn, struct fh_value *v, int64_t *out) {
    if (arg_whole(prog, fn, v, "the budget", out) < 0) return -1;
    if (*out < 1)
        return fh_set_error(prog, "%s: the budget is how many nodes to expand and must be at "
                                  "least 1, got %lld", fn, (long long) *out);
    return 0;
}

/* args[at], args[at + 1] as a cell of `grid`. `what` names it in errors. */
static int arg_cell(struct fh_program *prog, const char *fn, const nav_Map *grid,
                    struct fh_value *args, int at, const char *what, int32_t *node) {
    int64_t x, y;
    if (arg_whole(prog, fn, &args[at], "x", &x) < 0 ||
        arg_whole(prog, fn, &args[at + 1], "y", &y) < 0)
        return -1;
    int32_t w = nav_Grid_width(grid), h = nav_Grid_height(grid);
    if (x < 0 || y < 0 || x >= w || y >= h)
        return fh_set_error(prog, "%s: %s (%lld, %lld) is outside the %dx%d grid", fn, what,
                            (long long) x, (long long) y, (int) w, (int) h);
    *node = (int32_t) (y * w + x);
    return 0;
}

static int arg_node(struct fh_program *prog, const char *fn, const nav_Map *graph,
                    struct fh_value *v, const char *what, int32_t *node) {
    int64_t id;
    if (arg_whole(prog, fn, v, what, &id) < 0) return -1;
    int32_t n = nav_Map_nodeCount(graph);
    if (id < 0 || id >= n)
        return fh_set_error(prog, "%s: %s %lld is not in the graph, whose nodes are 0 to %d",
                            fn, what, (long long) id, (int) n - 1);
    *node = (int32_t) id;
    return 0;
}

static int no_link(struct fh_program *prog, const char *fn, int32_t from, int32_t to) {
    return fh_set_error(prog, "%s: there is no link from node %d to node %d", fn, (int) from, (int) to);
}

/* ------------------------------------------------------------------------ */
/* Results                                                                  */
/* ------------------------------------------------------------------------ */

static struct fh_value state_value(struct fh_program *prog, nav_State state) {
    struct fh_value *names = fh_get_global_var(prog, StateNames);
    if (!names || !fh_is_array(names) || fh_get_array_len(names) != 5) {
        struct fh_value made = fh_new_array(prog);
        if (!fh_is_array(&made)) return fh_new_null();
        struct fh_value *items = fh_grow_array(prog, &made, 5);
        if (!items) return fh_new_null();
        /* the array is a C root until this call returns, so the strings made
         * after it are safe as soon as they are stored in it */
        for (int i = 0; i < 5; ++i) items[i] = fh_new_string(prog, nav_stateName((nav_State) i));
        if (fh_add_global_var(prog, StateNames, &made) < 0) return items[state];
        names = fh_get_global_var(prog, StateNames);
        if (!names) return items[state];
    }
    return *fh_get_array_item(names, (uint32_t) state);
}

/* What a query's FH object keeps alive: [map, path]. NULL only if the slots
 * were never attached, which request() makes sure cannot be seen. */
static struct fh_value *query_slot(struct fh_value *query, uint32_t index) {
    struct fh_value *slots = &fh_get_c_obj(query)->retained;
    if (!fh_is_array(slots)) return NULL;
    return fh_get_array_item(slots, index);
}

/* The path as FH values: [[x, y], ...] for a grid, [node, ...] for a graph.
 * Built the first time it is asked for and kept on the query after that. */
static int path_value(struct fh_program *prog, struct fh_value *query, nav_Query *q,
                      struct fh_value *ret) {
    struct fh_value *cached = query_slot(query, SLOT_PATH);
    if (cached && !fh_is_null(cached)) {
        *ret = *cached;
        return 0;
    }

    int32_t count;
    const int32_t *path = nav_Query_path(q, &count);
    if (!path) {
        *ret = fh_new_null();
        return 0;
    }

    struct fh_value out = fh_new_array(prog);
    if (!fh_is_array(&out)) return -1;
    struct fh_value *items = fh_grow_array(prog, &out, (uint32_t) count);
    if (!items) return -1;

    const nav_Map *map = nav_Query_map(q);
    if (nav_Map_kind(map) == nav_Kind_grid) {
        int32_t w = nav_Grid_width(map);
        for (int32_t i = 0; i < count; ++i) {
            struct fh_value cell = fh_new_array(prog);
            if (!fh_is_array(&cell)) return -1;
            struct fh_value *xy = fh_grow_array(prog, &cell, 2);
            if (!xy) return -1;
            xy[0] = fh_new_integer(path[i] % w);
            xy[1] = fh_new_integer(path[i] / w);
            /* `items` stays valid: only `cell`'s storage was allocated */
            items[i] = cell;
        }
    } else {
        for (int32_t i = 0; i < count; ++i) items[i] = fh_new_integer(path[i]);
    }

    struct fh_value *slot = query_slot(query, SLOT_PATH);
    if (slot) *slot = out;
    *ret = out;
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Making maps                                                              */
/* ------------------------------------------------------------------------ */

static int wrap_map(struct fh_program *prog, struct fh_value *ret, nav_Map *map, int type) {
    *ret = fh_new_c_obj(prog, map, map_gc, type);
    if (fh_is_null(ret)) {
        nav_Map_release(map);
        return fh_set_error(prog, "out of memory");
    }
    return 0;
}

static int fn_love_nav_newGrid(struct fh_program *prog, struct fh_value *ret,
                               struct fh_value *args, int n_args) {
    const char *fn = "love_nav_newGrid()";
    if (n_args < 2 || n_args > 3) return usage(prog, fn, "(width, height [, diagonal])", n_args);

    int64_t w, h;
    bool diagonal = false;
    if (arg_whole(prog, fn, &args[0], "the width", &w) < 0 ||
        arg_whole(prog, fn, &args[1], "the height", &h) < 0)
        return -1;
    if (n_args == 3 && arg_bool(prog, fn, &args[2], "diagonal", &diagonal) < 0) return -1;
    if (w < 1 || h < 1 || w > NAV_MAX_NODES || h > NAV_MAX_NODES || w * h > NAV_MAX_NODES)
        return fh_set_error(prog, "%s: a grid is at least 1x1 and at most %d cells, not %lldx%lld",
                            fn, NAV_MAX_NODES, (long long) w, (long long) h);

    nav_Map *grid;
    nav_Error err = nav_Grid_new((int32_t) w, (int32_t) h, diagonal, &grid);
    if (err) return fh_set_error(prog, "%s: %s", fn, nav_errorString(err));
    return wrap_map(prog, ret, grid, FH_NAV_GRID);
}

static int read_points(struct fh_program *prog, const char *fn, struct fh_value *v,
                       double **xyz, int32_t *count) {
    if (!fh_is_array(v))
        return fh_set_error(prog, "%s: the nodes must be an array of [x, y, z] points, got %s",
                            fn, kind_of(prog, v));
    struct fh_array *nodes = GET_VAL_ARRAY(v);
    if (nodes->len < 1 || nodes->len > NAV_MAX_NODES)
        return fh_set_error(prog, "%s: a graph has 1 to %d nodes, got %u", fn, NAV_MAX_NODES,
                            (unsigned) nodes->len);

    double *out = malloc((size_t) nodes->len * 3 * sizeof *out);
    if (!out) return fh_set_error(prog, "out of memory");
    for (uint32_t i = 0; i < nodes->len; ++i) {
        struct fh_array *p = GET_VAL_ARRAY(&nodes->items[i]);
        if (!p || p->len < 2 || p->len > 3) {
            free(out);
            return fh_set_error(prog, "%s: node %u must be [x, y] or [x, y, z]", fn, (unsigned) i);
        }
        for (uint32_t k = 0; k < 3; ++k) {
            double c = 0.0;
            if (k < p->len) {
                if (!fh_is_number(&p->items[k])) {
                    free(out);
                    return fh_set_error(prog, "%s: node %u has a %s where a coordinate should be",
                                        fn, (unsigned) i, kind_of(prog, &p->items[k]));
                }
                c = fh_get_number(&p->items[k]);
            }
            if (!(c >= -NAV_MAX_COORD && c <= NAV_MAX_COORD)) {
                free(out);
                return fh_set_error(prog, "%s: node %u: a coordinate must be a finite number "
                                          "from %g to %g, got %g", fn, (unsigned) i,
                                    -NAV_MAX_COORD, NAV_MAX_COORD, c);
            }
            out[3 * i + k] = c;
        }
    }
    *xyz = out;
    *count = (int32_t) nodes->len;
    return 0;
}

static int read_links(struct fh_program *prog, const char *fn, struct fh_value *v,
                      int32_t nodes, nav_Link **links, int32_t *count) {
    if (!fh_is_array(v))
        return fh_set_error(prog, "%s: the links must be an array of [from, to] or "
                                  "[from, to, cost], got %s", fn, kind_of(prog, v));
    struct fh_array *in = GET_VAL_ARRAY(v);
    if (in->len > NAV_MAX_LINKS)
        return fh_set_error(prog, "%s: a graph has at most %d links, got %u", fn, NAV_MAX_LINKS,
                            (unsigned) in->len);

    nav_Link *out = malloc(((size_t) in->len + 1) * sizeof *out);
    if (!out) return fh_set_error(prog, "out of memory");
    char what[64];
    for (uint32_t i = 0; i < in->len; ++i) {
        struct fh_array *l = GET_VAL_ARRAY(&in->items[i]);
        if (!l || l->len < 2 || l->len > 3) {
            free(out);
            return fh_set_error(prog, "%s: link %u must be [from, to] or [from, to, cost]",
                                fn, (unsigned) i);
        }
        int64_t ends[2];
        for (int k = 0; k < 2; ++k) {
            snprintf(what, sizeof what, "link %u's %s", (unsigned) i, k ? "to" : "from");
            if (arg_whole(prog, fn, &l->items[k], what, &ends[k]) < 0) {
                free(out);
                return -1;
            }
            if (ends[k] < 0 || ends[k] >= nodes) {
                free(out);
                return fh_set_error(prog, "%s: link %u goes %s node %lld, which is not in the "
                                          "graph (its nodes are 0 to %d)", fn, (unsigned) i,
                                    k ? "to" : "from", (long long) ends[k], (int) nodes - 1);
            }
        }
        if (ends[0] == ends[1]) {
            free(out);
            return fh_set_error(prog, "%s: link %u joins node %lld to itself", fn, (unsigned) i,
                                (long long) ends[0]);
        }
        out[i].from = (int32_t) ends[0];
        out[i].to = (int32_t) ends[1];
        out[i].cost = NAV_COST_LENGTH;
        if (l->len == 3 && !fh_is_null(&l->items[2])) {
            snprintf(what, sizeof what, "link %u's cost", (unsigned) i);
            if (arg_cost(prog, fn, &l->items[2], what, &out[i].cost) < 0) {
                free(out);
                return -1;
            }
        }
    }
    *links = out;
    *count = (int32_t) in->len;
    return 0;
}

static int fn_love_nav_newGraph(struct fh_program *prog, struct fh_value *ret,
                                struct fh_value *args, int n_args) {
    const char *fn = "love_nav_newGraph()";
    if (n_args != 2) return usage(prog, fn, "(nodes, links)", n_args);

    double *xyz;
    int32_t count;
    if (read_points(prog, fn, &args[0], &xyz, &count) < 0) return -1;
    nav_Link *links;
    int32_t link_count;
    if (read_links(prog, fn, &args[1], count, &links, &link_count) < 0) {
        free(xyz);
        return -1;
    }

    nav_Map *graph;
    int32_t bad = -1;
    nav_Error err = nav_Graph_new(xyz, count, links, link_count, &graph, &bad);
    if (err == nav_Error_link && bad >= 0) {
        /* everything else about a link was checked above: what is left is a
         * link with nothing to measure, or one given twice */
        const nav_Link *l = &links[bad];
        const double *a = &xyz[3 * l->from], *b = &xyz[3 * l->to];
        if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2])
            fh_set_error(prog, "%s: link %d joins two nodes at the same place, so its cost "
                               "cannot be its length; give it one", fn, (int) bad);
        else
            fh_set_error(prog, "%s: link %d repeats a link from node %d to node %d", fn,
                         (int) bad, (int) l->from, (int) l->to);
    } else if (err) {
        fh_set_error(prog, "%s: %s", fn, nav_errorString(err));
    }
    free(xyz);
    free(links);
    if (err) return -1;
    return wrap_map(prog, ret, graph, FH_NAV_GRAPH);
}

/* ------------------------------------------------------------------------ */
/* Reading and changing maps                                                */
/* ------------------------------------------------------------------------ */

static int fn_love_nav_getWidth(struct fh_program *prog, struct fh_value *ret,
                                struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getWidth()";
    if (n_args != 1) return usage(prog, fn, "(grid)", n_args);
    nav_Map *grid = arg_grid(prog, fn, &args[0]);
    if (!grid) return -1;
    *ret = fh_new_integer(nav_Grid_width(grid));
    return 0;
}

static int fn_love_nav_getHeight(struct fh_program *prog, struct fh_value *ret,
                                 struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getHeight()";
    if (n_args != 1) return usage(prog, fn, "(grid)", n_args);
    nav_Map *grid = arg_grid(prog, fn, &args[0]);
    if (!grid) return -1;
    *ret = fh_new_integer(nav_Grid_height(grid));
    return 0;
}

static int fn_love_nav_getNodeCount(struct fh_program *prog, struct fh_value *ret,
                                    struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getNodeCount()";
    if (n_args != 1) return usage(prog, fn, "(grid or graph)", n_args);
    nav_Map *map = arg_map(prog, fn, &args[0]);
    if (!map) return -1;
    *ret = fh_new_integer(nav_Map_nodeCount(map));
    return 0;
}

static int fn_love_nav_getLinkCount(struct fh_program *prog, struct fh_value *ret,
                                    struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getLinkCount()";
    if (n_args != 1) return usage(prog, fn, "(graph)", n_args);
    nav_Map *graph = arg_graph(prog, fn, &args[0]);
    if (!graph) return -1;
    *ret = fh_new_integer(nav_Graph_linkCount(graph));
    return 0;
}

static int fn_love_nav_getNode(struct fh_program *prog, struct fh_value *ret,
                               struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getNode()";
    if (n_args != 2) return usage(prog, fn, "(graph, node)", n_args);
    nav_Map *graph = arg_graph(prog, fn, &args[0]);
    int32_t node;
    if (!graph || arg_node(prog, fn, graph, &args[1], "node", &node) < 0) return -1;
    double p[3];
    nav_Graph_point(graph, node, p);
    struct fh_value out = fh_new_array(prog);
    if (!fh_is_array(&out)) return -1;
    struct fh_value *items = fh_grow_array(prog, &out, 3);
    if (!items) return -1;
    for (int k = 0; k < 3; ++k) items[k] = fh_new_float(p[k]);
    *ret = out;
    return 0;
}

static int fn_love_nav_getRevision(struct fh_program *prog, struct fh_value *ret,
                                   struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getRevision()";
    if (n_args != 1) return usage(prog, fn, "(grid, graph or query)", n_args);
    if (fh_is_c_obj_of_type(&args[0], FH_NAV_QUERY)) {
        *ret = fh_new_integer((int64_t) nav_Query_revision(fh_get_c_obj_value(&args[0])));
        return 0;
    }
    nav_Map *map = arg_map(prog, fn, &args[0]);
    if (!map) return -1;
    *ret = fh_new_integer((int64_t) nav_Map_revision(map));
    return 0;
}

static int fn_love_nav_getHeuristic(struct fh_program *prog, struct fh_value *ret,
                                    struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getHeuristic()";
    if (n_args != 1) return usage(prog, fn, "(grid, graph or query)", n_args);
    nav_Heuristic h;
    if (fh_is_c_obj_of_type(&args[0], FH_NAV_QUERY)) {
        h = nav_Query_heuristic(fh_get_c_obj_value(&args[0]));
    } else {
        nav_Map *map = arg_map(prog, fn, &args[0]);
        if (!map) return -1;
        h = nav_Map_heuristic(map);
    }
    *ret = fh_new_string(prog, nav_heuristicName(h));
    return 0;
}

static int fn_love_nav_setBlocked(struct fh_program *prog, struct fh_value *ret,
                                  struct fh_value *args, int n_args) {
    const char *fn = "love_nav_setBlocked()";
    const char *shape = "(grid, x, y, blocked) or (graph, node, blocked)";
    if (n_args < 1) return usage(prog, fn, shape, n_args);
    nav_Map *map = arg_map(prog, fn, &args[0]);
    if (!map) return -1;

    int32_t node;
    bool blocked;
    if (nav_Map_kind(map) == nav_Kind_grid) {
        if (n_args != 4) return usage(prog, fn, shape, n_args);
        if (arg_cell(prog, fn, map, args, 1, "cell", &node) < 0 ||
            arg_bool(prog, fn, &args[3], "blocked", &blocked) < 0)
            return -1;
        int32_t w = nav_Grid_width(map);
        nav_Grid_setBlocked(map, node % w, node / w, blocked);
    } else {
        if (n_args != 3) return usage(prog, fn, shape, n_args);
        if (arg_node(prog, fn, map, &args[1], "node", &node) < 0 ||
            arg_bool(prog, fn, &args[2], "blocked", &blocked) < 0)
            return -1;
        nav_Graph_setBlocked(map, node, blocked);
    }
    *ret = fh_new_null();
    return 0;
}

static int fn_love_nav_isBlocked(struct fh_program *prog, struct fh_value *ret,
                                 struct fh_value *args, int n_args) {
    const char *fn = "love_nav_isBlocked()";
    const char *shape = "(grid, x, y) or (graph, node)";
    if (n_args < 1) return usage(prog, fn, shape, n_args);
    nav_Map *map = arg_map(prog, fn, &args[0]);
    if (!map) return -1;

    int32_t node;
    bool blocked;
    if (nav_Map_kind(map) == nav_Kind_grid) {
        if (n_args != 3) return usage(prog, fn, shape, n_args);
        if (arg_cell(prog, fn, map, args, 1, "cell", &node) < 0) return -1;
        int32_t w = nav_Grid_width(map);
        nav_Grid_isBlocked(map, node % w, node / w, &blocked);
    } else {
        if (n_args != 2) return usage(prog, fn, shape, n_args);
        if (arg_node(prog, fn, map, &args[1], "node", &node) < 0) return -1;
        nav_Graph_isBlocked(map, node, &blocked);
    }
    *ret = fh_new_bool(blocked);
    return 0;
}

static int fn_love_nav_setCellCost(struct fh_program *prog, struct fh_value *ret,
                                   struct fh_value *args, int n_args) {
    const char *fn = "love_nav_setCellCost()";
    if (n_args != 4) return usage(prog, fn, "(grid, x, y, cost)", n_args);
    nav_Map *grid = arg_grid(prog, fn, &args[0]);
    int32_t node;
    double cost;
    if (!grid || arg_cell(prog, fn, grid, args, 1, "cell", &node) < 0 ||
        arg_cost(prog, fn, &args[3], "the cost", &cost) < 0)
        return -1;
    int32_t w = nav_Grid_width(grid);
    nav_Grid_setCost(grid, node % w, node / w, cost);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_nav_getCellCost(struct fh_program *prog, struct fh_value *ret,
                                   struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getCellCost()";
    if (n_args != 3) return usage(prog, fn, "(grid, x, y)", n_args);
    nav_Map *grid = arg_grid(prog, fn, &args[0]);
    int32_t node;
    if (!grid || arg_cell(prog, fn, grid, args, 1, "cell", &node) < 0) return -1;
    double cost;
    int32_t w = nav_Grid_width(grid);
    nav_Grid_getCost(grid, node % w, node / w, &cost);
    *ret = fh_new_float(cost);
    return 0;
}

static int link_ends(struct fh_program *prog, const char *fn, struct fh_value *args,
                     nav_Map **graph, int32_t *from, int32_t *to) {
    *graph = arg_graph(prog, fn, &args[0]);
    if (!*graph || arg_node(prog, fn, *graph, &args[1], "from node", from) < 0 ||
        arg_node(prog, fn, *graph, &args[2], "to node", to) < 0)
        return -1;
    return 0;
}

static int fn_love_nav_setLinkEnabled(struct fh_program *prog, struct fh_value *ret,
                                      struct fh_value *args, int n_args) {
    const char *fn = "love_nav_setLinkEnabled()";
    if (n_args != 4) return usage(prog, fn, "(graph, from, to, enabled)", n_args);
    nav_Map *graph;
    int32_t from, to;
    bool enabled;
    if (link_ends(prog, fn, args, &graph, &from, &to) < 0 ||
        arg_bool(prog, fn, &args[3], "enabled", &enabled) < 0)
        return -1;
    if (nav_Graph_setLinkEnabled(graph, from, to, enabled)) return no_link(prog, fn, from, to);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_nav_isLinkEnabled(struct fh_program *prog, struct fh_value *ret,
                                     struct fh_value *args, int n_args) {
    const char *fn = "love_nav_isLinkEnabled()";
    if (n_args != 3) return usage(prog, fn, "(graph, from, to)", n_args);
    nav_Map *graph;
    int32_t from, to;
    if (link_ends(prog, fn, args, &graph, &from, &to) < 0) return -1;
    bool enabled;
    /* no such link: null, so this doubles as "is there a link" */
    *ret = nav_Graph_isLinkEnabled(graph, from, to, &enabled) ? fh_new_null() : fh_new_bool(enabled);
    return 0;
}

static int fn_love_nav_setLinkCost(struct fh_program *prog, struct fh_value *ret,
                                   struct fh_value *args, int n_args) {
    const char *fn = "love_nav_setLinkCost()";
    if (n_args != 4) return usage(prog, fn, "(graph, from, to, cost)", n_args);
    nav_Map *graph;
    int32_t from, to;
    double cost = NAV_COST_LENGTH;
    if (link_ends(prog, fn, args, &graph, &from, &to) < 0) return -1;
    /* null puts it back to costing its length */
    if (!fh_is_null(&args[3]) && arg_cost(prog, fn, &args[3], "the cost", &cost) < 0) return -1;
    if (nav_Graph_setLinkCost(graph, from, to, cost)) return no_link(prog, fn, from, to);
    *ret = fh_new_null();
    return 0;
}

static int fn_love_nav_getLinkCost(struct fh_program *prog, struct fh_value *ret,
                                   struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getLinkCost()";
    if (n_args != 3) return usage(prog, fn, "(graph, from, to)", n_args);
    nav_Map *graph;
    int32_t from, to;
    if (link_ends(prog, fn, args, &graph, &from, &to) < 0) return -1;
    double cost;
    *ret = nav_Graph_getLinkCost(graph, from, to, &cost) ? fh_new_null() : fh_new_float(cost);
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Queries                                                                  */
/* ------------------------------------------------------------------------ */

static int fn_love_nav_request(struct fh_program *prog, struct fh_value *ret,
                               struct fh_value *args, int n_args) {
    const char *fn = "love_nav_request()";
    const char *shape = "(grid, startX, startY, goalX, goalY) or (graph, start, goal)";
    if (n_args < 1) return usage(prog, fn, shape, n_args);
    nav_Map *map = arg_map(prog, fn, &args[0]);
    if (!map) return -1;

    int32_t start, goal;
    if (nav_Map_kind(map) == nav_Kind_grid) {
        if (n_args != 5) return usage(prog, fn, shape, n_args);
        if (arg_cell(prog, fn, map, args, 1, "the start", &start) < 0 ||
            arg_cell(prog, fn, map, args, 3, "the goal", &goal) < 0)
            return -1;
    } else {
        if (n_args != 3) return usage(prog, fn, shape, n_args);
        if (arg_node(prog, fn, map, &args[1], "the start node", &start) < 0 ||
            arg_node(prog, fn, map, &args[2], "the goal node", &goal) < 0)
            return -1;
    }

    nav_Query *q;
    nav_Error err = nav_Query_new(map, start, goal, &scheduler, &q);
    if (err) return fh_set_error(prog, "%s: %s", fn, nav_errorString(err));

    /* [map, path]: what the query's FH object keeps alive. The array is a C
     * root until this returns; nothing is allocated after the query's object
     * is made, so neither can be collected before they are linked. */
    struct fh_value slots = fh_new_array(prog);
    struct fh_value *items = fh_is_array(&slots) ? fh_grow_array(prog, &slots, SLOT_COUNT) : NULL;
    if (!items) {
        nav_Query_free(q);
        return -1;
    }
    items[SLOT_MAP] = args[0];

    *ret = fh_new_c_obj(prog, q, query_gc, FH_NAV_QUERY);
    if (fh_is_null(ret)) {
        nav_Query_free(q);
        return fh_set_error(prog, "out of memory");
    }
    fh_get_c_obj(ret)->retained = slots;
    return 0;
}

static int fn_love_nav_step(struct fh_program *prog, struct fh_value *ret,
                            struct fh_value *args, int n_args) {
    const char *fn = "love_nav_step()";
    if (n_args != 2) return usage(prog, fn, "(query, budget)", n_args);
    nav_Query *q = arg_query(prog, fn, &args[0]);
    int64_t budget;
    if (!q || arg_budget(prog, fn, &args[1], &budget) < 0) return -1;
    nav_State state = nav_Query_step(q, budget, NULL);
    if (nav_Query_error(q)) return fh_set_error(prog, "%s: out of memory", fn);
    *ret = state_value(prog, state);
    return 0;
}

static int fn_love_nav_getState(struct fh_program *prog, struct fh_value *ret,
                                struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getState()";
    if (n_args != 1) return usage(prog, fn, "(query)", n_args);
    nav_Query *q = arg_query(prog, fn, &args[0]);
    if (!q) return -1;
    *ret = state_value(prog, nav_Query_state(q));
    return 0;
}

static int fn_love_nav_getPath(struct fh_program *prog, struct fh_value *ret,
                               struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getPath()";
    if (n_args != 1) return usage(prog, fn, "(query)", n_args);
    nav_Query *q = arg_query(prog, fn, &args[0]);
    if (!q) return -1;
    return path_value(prog, &args[0], q, ret);
}

static int fn_love_nav_getCost(struct fh_program *prog, struct fh_value *ret,
                               struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getCost()";
    if (n_args != 1) return usage(prog, fn, "(query)", n_args);
    nav_Query *q = arg_query(prog, fn, &args[0]);
    if (!q) return -1;
    double cost = nav_Query_cost(q);
    *ret = cost < 0 ? fh_new_null() : fh_new_float(cost);
    return 0;
}

static int fn_love_nav_getExpansions(struct fh_program *prog, struct fh_value *ret,
                                     struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getExpansions()";
    if (n_args != 1) return usage(prog, fn, "(query)", n_args);
    nav_Query *q = arg_query(prog, fn, &args[0]);
    if (!q) return -1;
    *ret = fh_new_integer((int64_t) nav_Query_expansions(q));
    return 0;
}

static int fn_love_nav_cancel(struct fh_program *prog, struct fh_value *ret,
                              struct fh_value *args, int n_args) {
    const char *fn = "love_nav_cancel()";
    if (n_args != 1) return usage(prog, fn, "(query)", n_args);
    nav_Query *q = arg_query(prog, fn, &args[0]);
    if (!q) return -1;
    *ret = fh_new_bool(nav_Query_cancel(q));
    return 0;
}

static int fn_love_nav_getMap(struct fh_program *prog, struct fh_value *ret,
                              struct fh_value *args, int n_args) {
    const char *fn = "love_nav_getMap()";
    if (n_args != 1) return usage(prog, fn, "(query)", n_args);
    if (!arg_query(prog, fn, &args[0])) return -1;
    struct fh_value *map = query_slot(&args[0], SLOT_MAP);
    *ret = map ? *map : fh_new_null();
    return 0;
}

/* ------------------------------------------------------------------------ */
/* The shared budget                                                        */
/* ------------------------------------------------------------------------ */

static int fn_love_nav_update(struct fh_program *prog, struct fh_value *ret,
                              struct fh_value *args, int n_args) {
    const char *fn = "love_nav_update()";
    if (n_args != 1) return usage(prog, fn, "(budget)", n_args);
    int64_t budget;
    if (arg_budget(prog, fn, &args[0], &budget) < 0) return -1;
    *ret = fh_new_integer(nav_Scheduler_run(&scheduler, budget));
    return 0;
}

static int fn_love_nav_getPendingCount(struct fh_program *prog, struct fh_value *ret,
                                       struct fh_value *args, int n_args) {
    (void) args;
    const char *fn = "love_nav_getPendingCount()";
    if (n_args != 0) return usage(prog, fn, "no arguments", n_args);
    *ret = fh_new_integer(nav_Scheduler_pending(&scheduler));
    return 0;
}

#define DEF_FN(name) { #name, fn_##name }
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_nav_newGrid),
    DEF_FN(love_nav_newGraph),
    /* maps */
    DEF_FN(love_nav_getWidth),
    DEF_FN(love_nav_getHeight),
    DEF_FN(love_nav_getNodeCount),
    DEF_FN(love_nav_getLinkCount),
    DEF_FN(love_nav_getNode),
    DEF_FN(love_nav_getRevision),
    DEF_FN(love_nav_getHeuristic),
    DEF_FN(love_nav_setBlocked),
    DEF_FN(love_nav_isBlocked),
    DEF_FN(love_nav_setCellCost),
    DEF_FN(love_nav_getCellCost),
    DEF_FN(love_nav_setLinkEnabled),
    DEF_FN(love_nav_isLinkEnabled),
    DEF_FN(love_nav_setLinkCost),
    DEF_FN(love_nav_getLinkCost),
    /* queries */
    DEF_FN(love_nav_request),
    DEF_FN(love_nav_step),
    DEF_FN(love_nav_getState),
    DEF_FN(love_nav_getPath),
    DEF_FN(love_nav_getCost),
    DEF_FN(love_nav_getExpansions),
    DEF_FN(love_nav_cancel),
    DEF_FN(love_nav_getMap),
    /* the shared budget */
    DEF_FN(love_nav_update),
    DEF_FN(love_nav_getPendingCount),
};

void fh_nav_register(struct fh_program *prog) {
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs) / sizeof(c_funcs[0]));
}
