# A* for CLove and FH

**Design and standalone measurement only.** The API below is a proposal for a follow-up implementation. No dependency, engine symbol or game behaviour changes in this review. Station 07's editor and work orders are in [CLove #28](https://github.com/MuresanVladMihail/CLove/pull/28). They can ship independently.

## Who owns what

- CLove owns the search in portable C, graph storage, the open set and the lifetime of each query. Keep this available in a 2D build. Avoid callbacks into the VM while expanding neighbours. A physics ray can check a segment but cannot plan the route.
- The FH host validates inputs, copies graph data, exposes opaque resources with finalizers and converts completed paths. Keep vendored FH untouched. FH game scripts decide where an actor goes, when to stop and which work order to resume.
- For a 2D tile map, start with four neighbours, positive unit costs and Manhattan distance. Expand blocked cells for the actor footprint. Adding diagonal motion later requires clearance on both sides of a corner and a compatible heuristic.
- For walkers in 3D, store XYZ nodes and explicit directed links. Two corridors that overlap on a floor plan only connect through a real ramp, lift or stair. Use Euclidean distance when link costs are at least the geometric distance, otherwise fall back to a safe lower bound such as zero. Check width, headroom, slope and lift availability. A flyer can use a separate graph. Avoid searching a dense volume for walkers.

## Proposed FH surface

```fh
let floor = love.nav.newGrid(64,64);
floor:setBlocked([10,8],true);
let walk = floor:request([2,8],[30,8]);

let decks = love.nav.newGraph([[0,0,0],[4,0,0],[4,3,0]],[[0,1],[1,0],[1,2],[2,1]]);
let climb = decks:request(0,2);
let state = climb:step(expansionBudget);
if (state=="found") { let nodes = climb:path(); }
```

Indices are zero-based. Return a path including both endpoints, as cell pairs or graph IDs. Use one node for a valid start equal to the goal. Distinguish pending, found, unreachable, invalidated and cancelled. A blocked endpoint is unreachable. Reject malformed coordinates, non-finite numbers, invalid links, overflow, unknown handles and nonpositive budgets. A query keeps its graph alive across garbage collection. Expose cancellation, graph revision and the number of expanded nodes. Copy results only once upon completion.

## Station 07 integration order

1. **Service robots** follow the ordered points authored in F8 and saved in scene JSON by stable robot ID. Keep pickup, delivery, reverse and tool alignment precise. Brake for a person crossing. A later optional detour around persistent freight must rejoin the next safe segment and respect the swept volume of a loaded pallet. Never write temporary search results back to the editor.
2. **Enemy pursuit is a later milestone.** Evaluate live separation before queuing, before each slice and before applying a result. If squared world distance exceeds the configured stop radius squared, cancel the pending query, release the pursuit path and return control to the idle or patrol state. Discard delayed results by request ID. Reacquire within a smaller radius to avoid repeated starts on the boundary. Keep distances, cadence and budgets in tuning data. Do not start a search every render frame.
3. **Replan selectively.** Reuse the path while the target remains in the same relevant region and the route stays clear. Invalidate affected routes for closed doors or a disconnected lift. Keep local avoidance and narrow-lane reservations separate from search. Consider a shared route for a herd with different clearance profiles for young and adult animals.

## Performance and correctness gates

Start with reusable search storage and a deterministic priority queue. Break ties by score, remaining estimate and stable node ID. Bound total work across agents each simulation step and split large searches across steps. A per-query limit alone still allows a burst of many searches. Budget allocation and clearing costs too. Compare a 10 Hz decision loop with 60 Hz movement. Measure before fixing a default.

- Compare costs with a Dijkstra oracle on small generated maps. Cover disconnected floors, ramps in one direction, closed doors, an occupied lift, an invalidated query, competing carriers, blocked goals and cancellation during pursuit. Check that slicing preserves cost and ordering, including after reuse.
- Exercise the native layer under address and undefined behaviour sanitizers. In FH force collection during a pending query and test bad arguments, result ownership, aliases and both 2D and 3D builds. Update SKILLS.md and generated editor support with the new names. Run regressions in GitHub Actions on every change.
- Profile identical scenes with 1, 12 and 20 actors. Report expansions, allocations, queue delay, search time, whole-frame p95/p99 and worst frame. The 16.6 ms frame target corresponds to 60.2 FPS. Show the selected path, clearance and reason for stopping in the debug view. Keep synthetic timings out of frame-rate claims.

## Standalone baseline on Apple M4

[BigZaphod/AStar](https://github.com/BigZaphod/AStar) supports arbitrary neighbours in C. Its [implementation](https://github.com/BigZaphod/AStar/blob/master/AStar.c) allocates during search. Evaluate resumable work and storage reuse before selecting a backend. [Recast and Detour](https://github.com/recastnavigation/recastnavigation) provide navigation meshes for irregular surfaces but introduce C++ into the build. Prefer a C implementation for this project. Pin and review any dependency and retain its licence.

The table reports elapsed microseconds per sequential batch of identical searches including verification and disposal. Each row uses 20 warm-up batches and 500 measured batches. The two decks have one connector. The grid wall has one gap at the far end. Closing either connection makes the goal unreachable.

| Fixture | Requests | Expansions per request | Median µs | p95 µs | p99 µs | Max µs |
|---|---:|---:|---:|---:|---:|---:|
| Two 8 × 8 decks | 1 | 71 | 14 | 14 | 14 | 14 |
| Two 8 × 8 decks | 12 | 71 | 169 | 175 | 195 | 260 |
| Connector closed | 1 | 64 | 11 | 12 | 12 | 19 |
| 64 × 64 detour | 1 | 2117 | 1254 | 1291 | 1396 | 1472 |
| 64 × 64 detour | 12 | 2117 | 14998 | 15596 | 16379 | 18428 |
| Gap closed | 1 | 2048 | 1165 | 1175 | 1182 | 1199 |

The larger grid has 32 times as many nodes as the decks. These numbers cannot rank 2D against 3D. Twelve large requests take nearly a full frame at p95 before physics, rendering, FH or avoidance. That is why the proposed scheduler shares a budget across all actors.

## Reproduce the baseline

Copy the listing into `probe.c` in a scratch directory with the upstream `AStar.c` and `AStar.h`. Check the Git blob IDs before comparing. The benchmark uses a monotonic clock and requires assertions enabled.

```sh
test "$(git hash-object AStar.c)" = 63e19035e7db37ac22c22e5575b4caf9259e309f
test "$(git hash-object AStar.h)" = cb42ae7d2f05fda5849221d2ae4ba13debc42e0c
clang -std=c17 -O3 probe.c AStar.c -o trial
./trial
```

<details>
<summary>Standalone C probe</summary>

```c
#include "AStar.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

typedef struct {
    int x, y, z, pad;
} Node;
typedef struct {
    int side, layers, blocked;
    size_t visits;
} Map;
static Node read_node(void *data) {
    Node n;
    memcpy(&n, data, sizeof n);
    return n;
}
static void edges(ASNeighborList to, void *ptr, void *ctx) {
    Map *m = ctx;
    m->visits++;
    Node n = read_node(ptr);
    const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
    for (int i = 0; i < 4; i++) {
        Node next = {n.x + dx[i], n.y + dy[i], n.z, 0};
        if (next.x < 0 || next.y < 0 || next.x >= m->side || next.y >= m->side)
            continue;
        if (m->layers == 1 && next.x == m->side / 2 && (m->blocked || next.y != m->side - 1))
            continue;
        ASNeighborListAdd(to, &next, 1);
    }
    if (m->layers == 2 && !m->blocked && n.x == m->side / 2 && n.y == m->side - 1) {
        n.z = 1 - n.z;
        ASNeighborListAdd(to, &n, 1);
    }
}
static float estimate(void *av, void *bv, void *ctx) {
    Node a = read_node(av), b = read_node(bv);
    return abs(a.x - b.x) + abs(a.y - b.y) + abs(a.z - b.z);
}
static int compare(const void *av, const void *bv) {
    double a = *(const double *)av, b = *(const double *)bv;
    return (a > b) - (a < b);
}
static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1000.;
}
static void run(Map map, int agents) {
    enum { SAMPLES = 500 };
    double us[SAMPLES];
    const ASPathNodeSource source = {
        .nodeSize = sizeof(Node), .nodeNeighbors = edges, .pathCostHeuristic = estimate};
    Node a = {0, 0, 0, 0}, b = {map.side - 1, 0, map.layers - 1, 0};
    int cost = 3 * (map.side - 1) + map.layers - 1;
    for (int i = -20; i < SAMPLES; i++) {
        map.visits = 0;
        double start = now();
        for (int j = 0; j < agents; j++) {
            ASPath p = ASPathCreate(&source, &map, &a, &b);
            if (map.blocked)
                assert(!p);
            else {
                assert(p);
                assert(ASPathGetCost(p) == cost);
                assert(ASPathGetCount(p) == (size_t)cost + 1);
            }
            ASPathDestroy(p);
        }
        if (i >= 0)
            us[i] = now() - start;
    }
    qsort(us, SAMPLES, sizeof *us, compare);
    printf("%dx%dx%d closed=%d agents=%d expanded=%zu median=%.2f us p95=%.2f us p99=%.2f us "
           "max=%.2f us\n",
           map.side, map.side, map.layers, map.blocked, agents, map.visits / agents, us[249],
           us[474], us[494], us[499]);
}
int main(void) {
    run((Map){8, 2, 0, 0}, 1);
    run((Map){8, 2, 0, 0}, 12);
    run((Map){8, 2, 1, 0}, 1);
    run((Map){64, 1, 0, 0}, 1);
    run((Map){64, 1, 0, 0}, 12);
    run((Map){64, 1, 1, 0}, 1);
    return 0;
}
```

</details>
