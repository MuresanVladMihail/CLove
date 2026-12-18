# scene — read a scene the CLove 2D editor saved

`Scene()` is the read side of the document the editor (`opt/packages/editor`) writes.
Game code asks it for entities by id, by name or by group instead of reaching
into the JSON, so a change to the document layout stays inside this package.

```fh
include "../../packages/scene/scene.fh"

fn love_load() {
    let scene = Scene("levels/forest.json");

    let player  = scene.find("Player");
    let pickups = scene.in_group("pickups");

    love.physics.setMeter(scene.meter());
    let world = love.physics.newWorld(scene.gravity()[0], scene.gravity()[1]);
}
```

`include` is textual, so the path is relative to the file doing the including,
and each file should be included exactly once.

## Constructor

`Scene(source)` — `source` is a path to a `.json` file the editor saved, or a
document map you already parsed. Documents up to version 3 are understood. It raises on a missing file, on something
that is not a scene document, and on a document written by a newer editor: a
level that will not load is a bug, not a state every caller should poll for.

## Looking entities up

| Call | Returns |
| --- | --- |
| `all()` / `count()` | Every entity, in document order / how many there are. |
| `get(id)` | The entity with that stable id, or `null`. |
| `find(name)` / `find_all(name)` | First match, or every match. Names are not unique; ids are. |
| `in_group(group)` | Everything tagged with that group, in document order. |
| `group_names()` | Every group used anywhere in the scene, without duplicates. |
| `filter(predicate)` | Everything the predicate accepts. |

## Bodies, markers and regions

Every entity has a **kind** (document version 3): a `"body"` is a Box2D body —
a wall, a crate; a `"marker"` is a point — a spawn, a grave, a lever's spot; a
`"region"` is a rectangle — a trigger, a foothold, a camera bound. Only bodies
collide. An entity from a version 2 or older document is a body.

| Call | Returns |
| --- | --- |
| `kind(e)` | `"body"`, `"marker"` or `"region"`. |
| `bodies()` | Every body, in document order: what to build a Box2D world from. |
| `markers(group)` / `regions(group)` | Every marker or region in `group`, or all of them for `null`. |
| `point(e)` | Where a marker is: the middle of its box (one cell's centre on the tile grid). |
| `regions_at(x, y)` | Every region covering that world point, topmost first. |

```
let spawn = scene.point(scene.markers("spawn")[0]);
for (let i = 0; i < len(scene.markers("grave")); i++) { ...a spawner... }
if (len(scene.regions_at(px, py)) > 0) { ...the player is in a trigger... }
```

A world builder iterates `bodies()`, never `all()`: `opt/examples/fh/game`
does.

## Reading one entity

`id`, `name`, `is_visible`, `position`, `angle`, `center`, `size`, `rect`,
`color`, `fixture`, `filter_data`, `body_type`, `sprite_path`, `groups`,
`has_group`, `props`, `prop`, `has_prop`, `links`, `link`.

`filter_data(e)` is `[category, mask, group]` — what the thing is, what it is willing
to touch, and the group override — ready for `love.fixture.setFilterData()`. A
level written before the filter existed reads as Box2D's own default.

`sprite_path()` returns a path or `null`, and `sprite_quad()` the rectangle of
that image the entity actually draws — `[x, y, w, h]` when its artwork is one
tile of a spritesheet, `null` when it is the whole file. The editor stores
nothing else about a sprite. `love.graphics.newImage()` loads `.svg` and `.png`
through the same call, and `love.image.isVector()` tells them apart afterwards;
a crop becomes drawable with `love.graphics.newQuad(x, y, w, h, image width,
image height)`, passed to `love.graphics.draw()` before the position.

`position()` is the document's top-left corner; Box2D wants `center()`.

## Properties

`props(e)` is the free-form map the level author filled in for that entity —
whatever the editor has no field for. `prop(e, key, fallback)` reads one with
a default, which is what a level authored before the property existed needs.

Values keep the type they were authored with: `true`/`false` come back as
bools, anything that parses as a number as a number, everything else as text.
So `scene.prop(e, "speed", 60) * dt` works with nothing to convert.

```
let enemies = scene.in_group("enemies");
for (let i = 0; i < len(enemies); i++) {
    let e = enemies[i];
    spawn_enemy(scene.center(e),
                scene.prop(e, "speed", 60),
                scene.prop(e, "patrol_radius", 120));
}
```

Groups say *what* a thing is, properties say *with what parameters*. Between
them the behaviour stays in game code and the level stays data — which is why
there is no scripting attached to an entity.

## Links

`link(e, name)` follows a named reference to another entity and hands back the
*entity*, not the id — an id the caller has to look up itself is a chore with a
bug in it. `links(e)` is the raw map.

```
let door = scene.find("Door");
let exit = scene.link(door, "exit");        # the entity it leads to
let level = scene.prop(door, "level", "");  # or a level name, as a property
```

A property's value is data; a link's value is another entity. They are kept
apart because the editor drops a link whose target is deleted, so a dangling
one should not appear in a file it wrote — `link()` still answers `null` for a
name that is not set.

## Joints

`joints()` is every joint in the level; `joints_of(e)` those touching one
entity. A joint holds two entities together and belongs to neither, so it lives
at the top level and names its ends by id:

```
{ "id": 5, "type": "distance", "a": 2, "b": 3,
  "anchor": [300, 200], "collide": false }
```

`"distance"` is a rigid link, `"revolute"` a hinge. Build them *after* the
bodies — both ends have to exist first. A level written before joints existed
reads as having none.

## The tile map

A level's ground is often painted rather than placed: the document carries the
spritesheets it was painted from and the cells painted out of them.

| Call | Returns |
| --- | --- |
| `tilemap()` | The raw map: cell size and layers. |
| `tile_size()` | `[width, height]` of one cell, in world units. |
| `tilesets()` / `tileset(id)` | The sheets, and one by id. |
| `tile_source(ts, tx, ty)` | Where that tile sits in its sheet, `[x, y, w, h]`. |
| `tile_layers()` / `tile_layer(name)` | The layers, back first, and one by name. |
| `tile_cells(layer)` | Every painted cell as `[column, row, sheet id, tile column, tile row]`. |
| `tile_count(layer)` | How many cells it holds. |
| `tile_at(layer, cx, cy)` | What is painted in one cell, or `null`. |
| `tile_cell_at(x, y)` / `tile_rect(cx, cy)` | World point → cell, and cell → the rectangle it covers. |
| `tile_bounds()` | `[min_x, min_y, max_x, max_y]` over every cell, or `null`. |
| `tile_props(ts, tx, ty)` | What one tile of a sheet is, or `null` when nobody has said. |
| `tile_is_solid(ts, tx, ty)` | Does that tile collide wherever it is painted? |
| `tile_physics(cell)` | What a cell collides as, with every field filled in. |
| `tile_cell_is_solid(layer, cell)` | Does this cell collide — because of its layer or its tile? |
| `solid_tile_rects()` | All of that collision, merged. |
| `cell_is_solid(cx, cy)` | Does anything in this cell stop a mover, in any layer? Sensors do not. |
| `solid_at(x, y)` | The same for a world point. |
| `tile_name_at(cx, cy)` | The name of the topmost named tile in the cell, or `null`. |
| `cells_named(name)` | Every cell whose `tile_name_at()` is `name`, as `[[cx, cy], ...]`. |

### One cell at a time

A game that does its own tile collision — an AABB against the grid, a top-down
mover — or its own tile rules asks about one cell rather than building bodies:

```
if (scene.solid_at(next_x, feet_y)) { ... stop ... }
if (scene.tile_name_at(cx, cy) == "quicksand") { speed = speed * 0.4; }
let pits = scene.cells_named("pit");       # [[cx, cy], ...], once each
```

`cell_is_solid()` looks at every layer, hidden or not, the way Play and
navigation do: a cell stops a mover when a layer holds a tile there that
collides (its layer is solid, or the tile is) and is **not a sensor** — a
sensor reports a touch and lets it through. That is exactly what
`nav_is_blocked()` and the editor's path preview count as a wall (apart from
the cells marked blocked by hand), so a game's walker and the preview agree.

A tile can carry a **name without being solid**: quicksand, a pit, a gate a
game opens and shuts. `tile_name_at()` reads the front-most layer that holds a
named tile, so a bridge painted over water reads `"bridge"`, and
`cells_named("water")` leaves that cell out.

A cell names a **column and a row in the sheet**, not an index into it: an
index has to be read back through the sheet's column count, which is a property
of the image file rather than of the level — crop the sheet or swap it for one
a tile wider and every index means a different picture.

```
let size = scene.tile_size();
let cells = scene.tile_cells(scene.tile_layers()[0]);

# one batch per (layer, sheet), built once: the cells only change when the
# editor changes them, and a screenful drawn one at a time is a screenful of
# draw calls every frame for a picture that did not move
let batch = love.graphics.newSpriteBatch(sheet_image, len(cells));
for (let i = 0; i < len(cells); i++) {
    let c = cells[i];
    let ts = scene.tileset(c[2]);
    let src = scene.tile_source(ts, c[3], c[4]);
    love.graphics.batch.add(batch, quad_for(src),
        c[0] * size[0], c[1] * size[1], 0,
        size[0] / ts.tile_w, size[1] / ts.tile_h);
}
# ...and then, every frame:
love.graphics.draw(batch, 0, 0);
```

A batch cannot grow past the size it was made with, so count the cells that use
that sheet before making it.

A cell collides when its **layer** is marked solid (a ground layer, whatever is
painted in it) or when the **tile** it holds is (`tile_is_solid()` — stone is
stone in every level it lands in). Both are authored in the editor, and
`tile_cell_is_solid()` is the two questions asked as one.

A solid tile also carries what it collides *as* — `tile_props()` / the
filled-in `tile_physics()` — and any tile, solid or not, can carry a `name`
(an entry with `"solid": false` is a named tile that does not collide):

```
{ "solid": true, "friction": 0.05, "restitution": 0, "sensor": false,
  "category": 1, "mask": 65535, "group": 0, "name": "ice" }
```

`solid_tile_rects()` hands back one entry per merged run, in world units, ready
for `love.physics.newRectangleShape()` on a static body:

```
{ "x": 0, "y": 320, "w": 160, "h": 32,
  "friction": 0.4, "restitution": 0, "sensor": false,
  "category": 1, "mask": 65535, "group": 0, "name": "" }
```

```
let run = runs[i];
let body = love.physics.newBody(world, run.x + run.w * 0.5, run.y + run.h * 0.5, "static");
# a sensor is decided when the fixture is made -- Box2D 3 cannot switch one on later
let fixture = love.physics.newFixture(body,
    love.physics.newRectangleShape(run.w, run.h), 1, run.sensor);
love.fixture.setFriction(fixture, run.friction);
love.fixture.setRestitution(fixture, run.restitution);
love.fixture.setFilterData(fixture, run.category, run.mask, run.group);
if (len(run.name) > 0) { love.fixture.setUserData(fixture, run.name); }
```

Each row of touching cells is merged into one rectangle — but only across cells
that collide *alike*, or a patch of ice would quietly take the friction of the
stone beside it. That is one shape per run rather than one per tile: Box2D
would otherwise spend its time on contacts between neighbours that can never
move, and a moving box catches on the seam between two of them.

`name` is what to put in the fixture's user data. A merged run has no entity
behind it, so a contact callback would otherwise learn only that it hit the
map; with a name it can tell ice from lava. An entity's user data is its id, a
number — a tile's is a string. `opt/examples/fh/game` builds exactly this.

A level written before tile maps existed (document version 1) reads as a map
with no sheets and no cells rather than as an error.

Tiles are static geometry: the merged rectangles have nowhere to keep a body of
their own. Anything that has to move is an entity — the editor's
**Brush -> new entity** makes one wearing a tile, and `sprite_quad()` is how it
comes back.

## Navigation

What the editor's Navigation tool authored: cells a walker may not enter and
routes -- ordered waypoints -- on the tile map's grid. The paths between the
waypoints are not in the file; a game searches them with `love.nav` on the map
as it is when it runs.

| Call | Returns |
| --- | --- |
| `nav_routes()` | Every route: `{ "id", "name", "loop", "points": [[x, y], ...] }`, in cells. |
| `nav_route(name)` | One by name, or `null`. |
| `nav_area()` | `[x0, y0, x1, y1]` in cells, inclusive: every painted tile, marked cell and waypoint and two cells around them -- the rectangle the editor previews on. `null` for an empty map. |
| `nav_blocked_cells()` | `[[x, y], ...]`: the marked cells and, while the level's `solid` switch is on (the default), every cell that collides except sensors. |
| `nav_is_blocked(x, y)` | Whether one cell is. |
| `nav_diagonal()` | Whether the level allows diagonal moves. |
| `nav()` | The whole field, defaults filled in. |

The grid the editor previewed, built game-side:

```
let area = scene.nav_area();
let grid = love.nav.newGrid(area[2] - area[0] + 1, area[3] - area[1] + 1,
                            scene.nav_diagonal());
let blocked = scene.nav_blocked_cells();
for (let i = 0; i < len(blocked); i++) {
    grid:setBlocked(blocked[i][0] - area[0], blocked[i][1] - area[1], true);
}
let p = scene.nav_route("Patrol").points;
let q = grid:request(p[0][0] - area[0], p[0][1] - area[1],
                     p[1][0] - area[0], p[1][1] - area[1]);
```

A level from before navigation reads as no blocked cells and no routes.

## Spatial queries

| Call | Returns |
| --- | --- |
| `at_point(x, y)` | Everything covering that point, topmost first. |
| `in_rect(x, y, w, h)` | Everything overlapping that rectangle. |
| `nearest(x, y)` | The entity whose centre is closest. |
| `bounds()` | `[min_x, min_y, max_x, max_y]` over the scene, or `null` when empty. |

These test the fixture box as the editor lays it out, axis-aligned and
ignoring rotation. They are for picking a spawn point or finding what is
nearby; use the physics world for anything exact.

## The document

`raw()`, `version()`, `meter()`, `gravity()`.

`meter()` is the pixels-per-metre the level was authored at. Pass it to
`love.physics.setMeter()` before building a world, or every distance is off by
that ratio.

## Scope

Reading only. The package makes no engine calls, so it runs headless and is
cheap to test — see `tests/fh/test_scene_package.fh`. Turning a scene into
live images and bodies stays in the caller, and there is deliberately no way
to attach behaviour to an entity: groups, names and properties are the whole
vocabulary.

When you do build a Box2D world from a scene, put the entity's `id` in the
body's and the fixture's user data. A collision callback is handed fixtures
and nothing else, so that id is the only way back from a contact to the thing
in the level that caused it — `opt/packages/editor/world.fh` does the same
for the editor's Play mode.
