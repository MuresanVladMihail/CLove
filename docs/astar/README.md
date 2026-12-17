# A* path search in CLove: `love.nav`

CLove finds paths with its own A*, written in portable C99 and exposed to FH as
`love.nav`. It searches a **2D grid** of cells or a **3D graph** of points joined
by directed links, in slices of a few hundred nodes a frame if you want it to,
and the editor's Navigation tool authors blocked cells and routes on a level and
previews the paths between their waypoints.

![The editor's Navigation tool: a marked wall, a solid ledge and a looping patrol](../../opt/data/editor_navigation.png?raw=true "Navigation in the editor")

Where it lives:

| | |
|---|---|
| `src/nav/nav.c`, `src/include/nav.h` | the search: grids, graphs, queries, the shared budget. No engine or FH dependency. |
| `src/fhapi/nav.c` | `love.nav` for FH: argument checks, object lifetimes, paths as FH arrays. |
| `opt/packages/editor/nav.fh`, `nav/` | the editor's Navigation tool. |
| `opt/packages/scene/scene.fh` | `scene.nav_*`: what a game reads back out of a level. |
| `tests/nav/` | the core on its own under ASan/UBSan, and a benchmark. |
| `tests/fh/test_nav_*.fh`, `test_editor_nav.fh` | the FH API, its error handling, collection, and the editor. |

## Grids and graphs

**A grid** is `w x h` cells, every one walkable with cost 1 until told otherwise.
A step into a cell costs that cell's cost. With four neighbours the heuristic is
Manhattan distance; with diagonals switched on (`newGrid(w, h, true)`) a diagonal
step costs `sqrt(2)` times the cell it enters, it may not cut past a blocked
cell (both cells beside the corner must be free), and the heuristic is octile
distance. Either is scaled by the cheapest cell on the grid, so it stays a lower
bound when some cells cost less than 1.

**A graph** is points `[x, y, z]` (or `[x, y]`, with `z = 0`) and **directed**
links `[from, to]` or `[from, to, cost]`. A two-way connection is two links, so a
one-way ramp is one; two floors that overlap on the plan only meet where a link
says so. A link without a cost costs its length. The heuristic is Euclidean
distance while every link costs at least its length; one link cheaper than its
length -- a fast lift, a teleporter -- turns it off (it would overestimate), and
the graph is searched without one. `love.nav.getHeuristic(map)` says which.

Either kind can block a cell or node, change a cost, and (graphs) close or open a
link. Every change that actually changes something moves the map's **revision**.

## Queries

A query is one search from a start to a goal. It is **resumable**:
`query:step(budget)` expands at most `budget` nodes and returns the state, so a
long search can be spread over frames. The state is one of:

| State | |
|---|---|
| `"pending"` | still searching |
| `"found"` | `getPath()` is the path, start and goal included; `getCost()` its cost |
| `"unreachable"` | no path. A blocked start or goal is unreachable without searching. |
| `"invalidated"` | the map changed (its revision moved) while the search was pending |
| `"cancelled"` | `query:cancel()` stopped it |

A start equal to its goal is found at once, with a one-node path and cost 0. A
query that has finished keeps its result when the map changes afterwards;
compare `query:getRevision()` with `map:getRevision()` to tell a stale path.

The open set is a binary heap ordered by `f`, then `h`, then node id, so equal
costs break the same way every run on every platform, and stepping a query 1
node at a time finds exactly the path, cost and expansion count that one
`step(1000000)` does. Expansion never calls into the script: the neighbours come
from the map's own arrays.

Search storage -- scores, parents, the heap -- is borrowed from the map when a
query starts and given back when it ends. A map keeps what it has been given
back, and a node's data counts only when it carries the current search's stamp,
so nothing is cleared between searches: after the first few, a stream of
queries allocates only each result's path.

## The FH API

Every function is `love_nav_*`, also reachable as `love.nav.*`, and the three
object kinds take their methods from the `love.nav` table, so
`grid:setBlocked(x, y, true)` is `love_nav_setBlocked(grid, x, y, true)`.
Indices are zero-based.

```fh
fn love_load() {
    let floor = love.nav.newGrid(64, 64);        # newGrid(w, h, true) for diagonals
    floor:setBlocked(10, 8, true);
    floor:setCellCost(11, 8, 4);                 # mud
    let walk = floor:request(2, 8, 30, 8);       # start x, y, goal x, y

    let decks = love.nav.newGraph([[0, 0, 0], [4, 0, 0], [4, 3, 1]],
                                  [[0, 1], [1, 0], [1, 2]]);   # 1 -> 2 is one way
    let climb = decks:request(0, 2);
    return { "walk": walk, "climb": climb };
}

fn love_update(dt, g) {
    love.nav.update(2000);                       # one budget for every pending query
    if (g.walk:getState() == "found") {
        let cells = g.walk:getPath();            # [[2, 8], [3, 8], ..., [30, 8]]
    }
}
```

| Function | |
|---|---|
| `newGrid(w, h [, diagonal])` | a grid, 1 to 16 777 216 cells |
| `newGraph(nodes, links)` | a graph; nodes `[x, y[, z]]`, links `[from, to[, cost]]` |
| `getWidth(grid)`, `getHeight(grid)`, `getNodeCount(map)`, `getLinkCount(graph)` | sizes |
| `getNode(graph, id)` | `[x, y, z]` |
| `setBlocked(grid, x, y, b)` / `(graph, node, b)`, `isBlocked(...)` | |
| `setCellCost(grid, x, y, cost)`, `getCellCost(grid, x, y)` | cost of stepping into a cell, `(0, 1e9]` |
| `setLinkEnabled(graph, from, to, b)`, `isLinkEnabled(graph, from, to)` | `null` if there is no such link |
| `setLinkCost(graph, from, to, cost)`, `getLinkCost(graph, from, to)` | `null` cost: back to its length |
| `getRevision(map or query)` | the map's revision, or the one the query started on |
| `getHeuristic(map or query)` | `"manhattan"`, `"octile"`, `"euclidean"` or `"zero"` |
| `request(grid, sx, sy, gx, gy)` / `(graph, start, goal)` | a query |
| `step(query, budget)` | expand up to `budget` nodes; returns the state |
| `getState`, `getPath`, `getCost`, `getExpansions`, `cancel`, `getMap` | on a query |
| `update(budget)` | spend `budget` expansions on every pending query, round robin |
| `getPendingCount()` | how many queries are pending |

`getPath()` is built into FH arrays once, the first time it is asked for, and
the same array is returned after that -- copy it before changing it. A grid path
is `[[x, y], ...]`, a graph path `[node, ...]`.

Every argument is checked. A handle of the wrong kind, a cell or node off the
map, a number that is not finite or not whole, a cost outside `(0, 1e9]`, a link
to a missing node, to itself, given twice or between two points in the same
place without a cost, a budget below 1 and a wrong argument count are script
errors that say what was wrong, catchable with `pcall`, and a refused call
changes nothing.

### Lifetime

A query keeps its map alive. The C query holds a reference on the C map, so
the collector may free the two in either order, and the query's FH object
retains the map's object, the way a sprite batch retains its image -- so
`query:getMap()` is the very grid the script made, even if the script dropped
its own reference to it. Nav objects have no `destroy()`.

### Sharing one budget

Every query a script starts joins one queue. `love.nav.update(budget)` gives
each pending query an equal share of `budget` expansions, passes on what a query
did not need to the others, and rotates the queue, so a budget smaller than the
number of queries still reaches all of them over a few frames. A query the
script stops referencing is collected and leaves the queue: nobody could read
its result. `query:step(n)` works alongside it for a search you want finished
now.

## Routes in the editor

**Inspector > Navigation > Edit navigation** puts the editor in the Navigation
tool, on the tile map's grid:

- **Block**: click marks a cell a walker may not enter, a drag marks a stroke,
  Shift clears. With **solid tiles block** on (the default), every cell that
  collides when Play runs blocks as well, except sensors.
- **Route**: click adds a waypoint to the end of the current route, a press on
  one drags it, Shift+click removes it. Routes are named, ordered, and may loop.
- The preview searches each leg -- every waypoint to the next -- on a grid made
  from the level as it is, a frame's budget at a time, and draws found paths in
  the route's colour and legs with no path as red dashed lines. The panel says
  how many legs were found, the steps, the cost and the nodes expanded.

The level saves only what was authored:

```json
"nav": { "diagonal": false, "solid": true,
         "blocked": { "20,7": true, "20,8": true },
         "routes": [ { "id": 1, "name": "Patrol", "loop": true,
                       "points": [[14, 10], [26, 10], [26, 15], [14, 15]] } ] }
```

Paths, costs and queries live on the editor session and are never written back.
A game reads the routes and the blocked cells with the scene package and
searches with its own map:

```fh
let scene = Scene("level.json");
let area = scene.nav_area();                       # [x0, y0, x1, y1], in cells
let grid = love.nav.newGrid(area[2] - area[0] + 1, area[3] - area[1] + 1,
                            scene.nav_diagonal());
let blocked = scene.nav_blocked_cells();
for (let i = 0; i < len(blocked); i++) {
    grid:setBlocked(blocked[i][0] - area[0], blocked[i][1] - area[1], true);
}
let patrol = scene.nav_route("Patrol").points;     # [[x, y], ...] in map cells
```

The area is every painted tile, marked cell and waypoint, and two cells around
them -- the same rectangle the editor previews on; `test_editor_nav` checks the
two agree, path for path.

## Performance

**Synthetic.** These time the search alone, not a frame; they say nothing about
frame rate. Apple M3 Max, Release build, the fixtures of the design note in #39:
two 8x8 decks (a 3D graph, z = 0 and 1) joined by one connector, from `(0,0,0)`
to `(7,0,1)`; a 64x64 grid with a wall down `x = 32` and one gap at the far end,
from `(0,0)` to `(63,0)`; and each with the connection closed. A batch makes its
queries, runs them to the end, checks each cost and path length and frees them;
20 warm-up batches, 500 timed. Times are microseconds per batch.

The C core (`tests/nav/bench_nav.c`):

| Fixture | Requests | Expansions per request | Median | p95 | p99 | Max |
|---|---:|---:|---:|---:|---:|---:|
| Two 8x8 decks | 1 | 91 | 1.9 | 2.0 | 7.8 | 29.2 |
| Two 8x8 decks | 12 | 91 | 22.5 | 23.1 | 26.0 | 40.7 |
| Connector closed | 1 | 64 | 1.2 | 1.2 | 1.5 | 1.6 |
| Connector closed | 12 | 64 | 14.1 | 16.0 | 18.1 | 51.0 |
| 64x64 detour | 1 | 2112 | 72.4 | 80.2 | 90.0 | 142.8 |
| 64x64 detour | 12 | 2112 | 887.9 | 980.1 | 1080.5 | 1763.0 |
| Gap closed | 1 | 2048 | 67.5 | 79.3 | 85.2 | 130.5 |
| Gap closed | 12 | 2048 | 826.2 | 874.0 | 904.3 | 934.2 |

Through FH (`request`, `step`, `getCost`, `getPath` from a script, timed with
`os_monotonic()`): within the noise of the C numbers -- 2 us for one deck
search, 68 us for one 64x64 detour, 832 us for twelve.

Twelve 64x64 detours started in the same frame cost about 0.9 ms there, on top
of everything else the frame does, and a bigger map or more actors scales that
up. Through the shared budget the work is spread over frames instead:

| Fixture | Requests | Budget per frame | Frames to finish | Worst frame (us) |
|---|---:|---:|---:|---:|
| 64x64 detour | 12 | 2000 | 13 | 77 |
| 64x64 detour | 12 | 8000 | 4 | 276 |
| Two 8x8 decks | 12 | 200 | 6 | 5 |

Every run above used one block of search storage per map, allocated once.

### The pre-implementation baseline (#39)

Before this was written, #39 measured [BigZaphod/AStar](https://github.com/BigZaphod/AStar),
a general C A* that allocates during the search, on the same fixtures, on an
Apple M4; its probe and the blob IDs it was checked against are in
[#39's version of this file](https://github.com/MuresanVladMihail/CLove/blob/d9c67e98/docs/astar/README.md).
Kept here as the baseline the implementation was measured against, not as a
like-for-like comparison: a different machine, and a different way of counting
expansions.

| Fixture | Requests | Expansions per request | Median us | p95 us | p99 us | Max us |
|---|---:|---:|---:|---:|---:|---:|
| Two 8 × 8 decks | 1 | 71 | 14 | 14 | 14 | 14 |
| Two 8 × 8 decks | 12 | 71 | 169 | 175 | 195 | 260 |
| Connector closed | 1 | 64 | 11 | 12 | 12 | 19 |
| 64 × 64 detour | 1 | 2117 | 1254 | 1291 | 1396 | 1472 |
| 64 × 64 detour | 12 | 2117 | 14998 | 15596 | 16379 | 18428 |
| Gap closed | 1 | 2048 | 1165 | 1175 | 1182 | 1199 |

The decks expand more nodes here (91 against 71) because a graph searches with
Euclidean distance, a weaker estimate than the Manhattan distance the probe used
on its 3D lattice; Euclidean is the one that stays a lower bound on a graph of
arbitrary points.

## Not here yet

- **Actor size.** A cell is free or blocked; inflating blocked cells for a
  wider walker, and headroom or slope checks on graph links, are the caller's
  for now.
- **Pursuit and replanning policy** -- when to stop chasing, when a path is
  stale enough to search again -- is game code. The pieces it needs are here:
  cancellation, revisions, the shared budget.
- **Navigation meshes** for irregular ground. A graph of points covers ramps,
  lifts and floors.
- **Lua.** `love.nav` is FH only; `src/luaapi` has no binding yet.
- **Graph editing in the editor.** The Navigation tool works on the tile grid;
  graphs are built in code.
