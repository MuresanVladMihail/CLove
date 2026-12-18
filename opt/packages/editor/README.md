# editor — the 2D editor, as something a game can switch on

```
include "packages/editor/editor.fh"
```

The editor is not a program; it is a thing a program turns on. Press a key in
your game, move a platform, press it again, and the game is already running the
new level. The level being edited and the level being played are the same
document in the same process — no file to save in between, no reload, no second
window.

`opt/examples/fh/game` is that, in about 200 lines. `opt/examples/fh/editor` is
the same editor hosted by a program that does nothing else.

## Lifecycle

| Call | What it does |
| --- | --- |
| `editor_new(opts)` | The editor state. `opts` may carry `"scene"` (the level to open, overriding what `editor.json` remembers), `"standalone"` (true when the editor *is* the program, so Esc quits it; embedded, Esc only switches it off), `"active"` (whether it starts switched on), `"levels"`, `"defaults"` and `"snap_cells"` — see [Hosting it in a game folder](#hosting-it-in-a-game-folder). |
| `editor_update(ed, dt)` | A no-op while it is switched off. |
| `editor_draw(ed)` | Likewise. Call it *last*, so the panels sit over your game rather than under it. |
| `editor_toggle(ed)` / `editor_set_active(ed, on)` | Switching off hands the mouse back and stops the simulation if Play was running — the game underneath is about to want both. |
| `editor_active(ed)` | Whether it is on. |

## What a host reads

| Call | Returns |
| --- | --- |
| `editor_revision(ed)` | A number that moves on every edit, undo, redo and load, and on nothing else. Watch it to know the level changed under you; it deliberately does not move for a camera pan or a selection, so a game does not rebuild its world because someone scrolled. |
| `editor_document(ed)` | The live document. Hand it straight to `Scene()` from `packages/scene` — it takes a parsed map as readily as a path, so nothing goes through a file. |
| `editor_scene_path(ed)` | The level currently open, by its bare file name. With a `"levels"` folder that is a name *inside* the folder (`arena.json`), not a path to open. |
| `editor_scene_file(ed)` | The same level as a path from the game directory (`data/levels/arena.json`), which is what `Scene()` or `io_open()` take. Without a levels folder the two are the same. |

When to rebuild is the host's call. The game example does it on the way out of
the editor, which is what "edit the map, then see the change" means; a host
that wanted the change to land mid-edit would rebuild whenever the revision
moves instead.

## Input

CLove hands the input callbacks no state map, so the package parks each event
until the next `editor_update()` picks it up — and the *host* forwards them,
because FH has one global namespace and a game needs those names for itself:

```
fn love_mousepressed(m)  { editor_mousepressed(m); }
fn love_mousereleased(m) { editor_mousereleased(m); }
fn love_wheelmoved(y)    { editor_wheelmoved(y); }
fn love_quit()           { return editor_quit(); }

fn love_keypressed(k) {
    if (k[0] == "f1" && !k[2]) { editor_toggle(HOST.game.ed); return 0; }
    editor_keypressed(k);
}
```

where `HOST` is the one global map the game parks its state in, since these
callbacks are handed none.

Forward every event, whether the editor is on or not. While it is switched off
the package drops what it is sent, and switching it on starts from an empty
queue — so the keys and clicks the game was playing with (WASD, `E` to
interact, `R`, a click on an enemy) never reach the editor's one-letter tool
keys or paint a tile when F1 opens it.

`love_quit()` returning true aborts the quit, which is how the unsaved-changes
prompt catches the window's close button. Forward it or that prompt never
appears.

## Hosting it in a game folder

A game's folder holds more than levels, and a top-down game is not a
platformer. Three options say so once, in `editor_new()`:

```
editor_new({ "levels": "data/levels",
             "defaults": { "gravity": [0, 0], "cell": [16, 16] },
             "snap_cells": true });
```

| Option | What it does |
| --- | --- |
| `"levels"` | A folder, relative to the game directory (or absolute), that holds the levels and `editor.json`. It is created when missing. The Scene menu lists, makes (New, Save as), renames and deletes only in there; a level is still named by its bare file name, and the folder is added only where the file is opened. `"scene"` names a file in that folder. |
| `"defaults"` | What a new level starts as — `gravity`, `meter` and the tile map's `cell` ([w, h]), any of them — and what **Level > Reset** puts back. Anything missing or malformed keeps the editor's own (gravity `[0, 900]`, metre 30, 32 px cells). |
| `"snap_cells"` | Starts **Snap to tile cells** on (until `editor.json` says otherwise). |

A folder that cannot be made — the name is taken by a file, the parent is
read-only — is logged in the console and the levels go in the game directory
instead. A save that cannot be written (a folder gone read-only, a full disk)
is logged too, and the level stays marked unsaved; neither ends the game. Read
a level back with `Scene(editor_scene_file(ed))`, which adds the folder.

Without `"levels"` the levels sit in the game directory as before. Either way
the menu lists only JSON files that are scene documents — a map with a
`version` and the editor's fields — so a game's `settings.json` or
`highscore.json` is never offered as a level, nor for Delete. A name typed into
New, Save as or Rename is a file name, never a path: nothing the dialogs accept
reaches outside the levels folder.

**Settings > Snap to tile cells** makes the tile map's cell the grid: it is
drawn at the cell, and placing a shape, dragging, the gizmo's move and resize,
polygon points and **Brush -> new entity** all round to it — each axis on its
own, so a 16x24 cell snaps 16 across and 24 down. A shape placed with it on is
a whole number of cells. It is remembered in `editor.json`. Off, Snap rounds to
the grid step as it always has.

## Globals

FH compiles every global initializer of a program into one function whose
constant pool holds 255 values, names included — and that pool is shared by the
packages and the game. The editor's only globals are `EDITOR_INPUT` and a few
maps of numbers (`EDITOR_UI`, `EDITOR_IDS`, `EDITOR_DOC`, `EDITOR_TILES`,
`EDITOR_BROWSER`); everything else is a function. A game that includes the
editor and the scene package still has room for more than 100 globals of its
own, which `tests/fh/test_editor_headroom.fh` checks. Keep new code that way: a
tunable goes into its module's map, a lone value or a literal table becomes a
function.

## Tools and keys

What a press on the scene does is the current **tool**'s business. Each tool is
its own constructor built on `EditorTool` (`tools/tool.fh`) — `press`, `drag`,
`release`, `keypressed`, `cursor`, `draw` — in a file of its own under `tools/`,
and `tools.fh` registers them; `viewport_input()` hands the gesture to
`editor_tool(ed)` without asking which one it is holding. The toolbar draws a
button for each toolbar tool and the Primitives menu an entry for each placement
tool, both from the registry. A new tool is a new file and one `add()`.

| Key | Tool | What a press does |
| --- | --- | --- |
| `V` | Select | Pick, move, resize and rotate; Shift adds; a band from empty space. |
| `T` | Tiles | Paint the map with the current mode. `T` again hides the palette. |
| `N` | Nav | Block cells or lay route waypoints (the Navigation modes). |
| — | Rect, Circle | Drop a shape, snapped (both are one `PlaceTool` fed a spec). |
| — | Polygon | Lay collision points; Return closes, Escape drops. |
| — | Marker | Drop a named point with no body, one snap step (one cell) across — a spawn, a grave, a lever's spot. See [Markers and regions](#markers-and-regions). |
| — | Region | Drag out a named area with no body, corners snapped (to the cells with Snap to tile cells on); a click drops a default-sized one. |

With **Tiles** up: `B` Brush, `R` Rect, `G` Fill (the three are a small
`TileMode` family, `tools/tile_mode*.fh`), `E` flips the erase switch, `[` and
`]` step to the layer behind or in front, `I` picks the tile under the pointer
(see [Picking from the map](#picking-from-the-map)). Keys go to a text box instead while
one is being typed into, and `F` frames the scene while the pointer is over it.
From a script, `editor_select_tool(ed, "tile")` picks a tool and `ed.tool` is
the current one's id.

## Markers and regions

Most of what a level places is data, not a body: a spawn point, a grave that
spawns, a pedestal, an arena trigger, a foothold. So an entity has a **kind**:

| Kind | What it is | Placed with |
| --- | --- | --- |
| **Body** | A Box2D body with a fixture — everything the editor placed before kinds. | Rect, Circle, Polygon |
| **Marker** | A point with a name, drawn as a pin of a fixed size on screen. Its box (one snap step a side, so one cell on the tile grid) is only there to pick it by; its point is the box's middle. | Primitives > Marker |
| **Region** | A rectangle with a name, drawn as a translucent fill and an outline so the floor under it still shows. | Primitives > Region, dragged out over the area it covers |

Neither a marker nor a region gets a body in Play, and the inspector shows them
only the sections they have — identity, groups, properties, links, transform,
appearance: no collision, body, filter or joints. Neither rotates either: the
gizmo has no rotate knob for them and the Transform section no Angle, because
the scene package reads a region axis-aligned (`regions_at()`), so a turned one
would be drawn one way and read another. **Is:** under Identity switches an
entity's kind, so a box that was standing in for a trigger becomes the region
it is — squared up, if it was turned. The hierarchy tags markers and regions.

The kinds are a family (`kinds/kind.fh` and one file per kind, `kinds.fh`
registers them). The document is version 3; a version 2 level loads with every
entity a body. A game reads them back with `scene.markers()`,
`scene.regions()`, `scene.regions_at()` and `scene.point()`, and builds bodies
from `scene.bodies()`.

## Copy and paste

`Ctrl+C` copies the selection — its entities, and the joints whose two ends are
both in it. `Ctrl+V` pastes it with the group's top-left corner on the snapped
cursor while the pointer is over the scene, or one grid step from where it was
copied otherwise. `Ctrl+X` copies and then opens the usual Delete confirmation:
a keystroke never takes something out of a level without asking.

The clipboard lives on the editor, not in the level, so it outlasts a switch of
level: keep a `prefabs` level of doors, spawners and rooms, and paste from it.
A paste is one undo step. Every pasted entity and joint gets a fresh id, and
links and joints between pasted things are pointed at the copies. A link to
something that was not copied is kept only when pasting back into the level it
came from and the thing is still there — in another level that id would be a
different entity, or none.

A pasted entity whose name the level already has is called `<name> copy`, then
`<name> copy 2` and so on, and one the editor named (`Marker 2`, its kind and
id) takes its new id (`Marker 7`) — so three pasted spawners are three names
`scene.find()` can tell apart. A door pasted into a level without one is still
`Door`.

**Duplicate** (`Ctrl+D`) is a paste one grid step across that leaves the
clipboard alone, so a duplicated door leads to the duplicated exit and the
hinge between them is duplicated too. From a script: `doc_copy(ed)`,
`doc_paste(ed, x, y)`, `doc_duplicate(ed)`.

## Tiles

A map is painted, not placed. **Inspector > Tilemap** adds a spritesheet and
says how big one tile of it is — plus the margin around the sheet and the
spacing between two tiles, for one that came out of a packer. The **Tiles**
button opens that sheet as a palette over the viewport. Click a tile there, or
*drag a block* of them, and it becomes the brush; pressing Tiles again puts the
palette away. It narrows with the viewport and gives up when there is no room
left for it.

Three ways to lay tiles down, chosen in the Tilemap section:

| Mode | What a click does |
| --- | --- |
| **Brush** | Stamps the brush where you click, and drags a stroke — the cells between two mouse positions are filled in, so a fast drag leaves no gaps. |
| **Rect** | Drag out a rectangle; the cells land when the button comes up, with a block brush tiled across it. |
| **Fill** | Replaces the run of identical tiles you clicked on. It never spreads into empty space — a map is unbounded, and filling the sky would be filling forever; use Rect for that. |

**erase** turns whichever of them into its opposite, and holding `Shift` does
the same for one click: a key is the quick way for a cell and the wrong way for
a hundred.

### Picking from the map

The tile you want is often already under the cursor, and the house or tree
cluster built once is wanted five more times. With the Tiles tool up:

* **Alt+click** (Option on a Mac), or `I` with the pointer over the scene, takes
  the topmost visible tile under the pointer as the brush, makes its layer the
  current one, and shows its sheet in the palette. Empty space changes nothing.
* **Alt+drag** copies a rectangle of the current layer as the brush: a pattern
  that may mix sheets and have holes. Stamped, it lays the pattern and leaves
  whatever is under a hole alone; Rect tiles it across the rectangle; Fill lays
  its first tile; erasing with it takes only the cells it covers. A sheet
  removed afterwards reads as holes.

The brush is a small family (`brush/brush.fh`, with `SheetBrush` for a block of
the palette and `MapBrush` for copied cells) that painting reads through
`cell()`, `covers()`, `first()`, `w` and `h`. A host or a test can still set
`ed.brush = [sheet id, column, row]` (or `[.., cols, rows]`); it becomes a
`SheetBrush` the first time it is read.

Layers are drawn back to front, the way the hierarchy's z-order works for
entities. A cell collides when **either** its layer or its tile says so:

* **`solid` on a layer** — everything painted in it collides. A ground layer.
* **`solid` on a tile** — that tile collides wherever it is painted, in any
  layer. `Shift`+click it on the sheet, or use the checkbox under the sheet's
  settings; a marked tile carries a blue corner in the palette. This is the
  stone block in a layer of grass that is not solid, and it is a toggle —
  clicking again takes it off.

Any tile can carry a **name**, solid or not — what it means to the game:
quicksand, a pit, a gate. Pick it and type in the Name box under the sheet's
settings; a named tile carries an amber corner in the palette (a solid one a
blue corner). A game reads names with `scene.tile_name_at()` and
`scene.cells_named()`. Switching a tile's solid flag off keeps its name and
its collision settings; the entry is dropped from the file only when the tile
is neither solid nor named and collides as the defaults would.

A solid tile also says *what* it collides as: **friction**, **bounce**,
**sensor** and the collision **filter** (the same layer/hits bit fields an
entity's fixture has). A tile that is not solid itself still collides wherever
it is painted into a solid layer, and then it collides as its settings say —
so the fields stay on show, under "In a solid layer it collides as:", for any
tile that has settings at all. A sensor there is a gap in the wall that Play,
the navigation preview and `scene.cell_is_solid()` all let walkers through.
Its name is then also what a
contact callback is handed when something hits it, since a merged run has no
entity behind it. An entity's user data is its id, a number; a tile's is that
string, so a game can tell ice from lava. Cells only merge into one shape when
they collide *alike*, so a patch of ice keeps its own friction instead of
taking the floor's.

Play then merges every colliding cell into static bodies, a row of touching
cells at a time. Switch **Show fixtures** on and the merged rectangles are
outlined in the viewport, so what will collide is visible before you press
Play.

A **sensor** — a tile marked so, or an entity with **Sensor** ticked under Body
— is built as a Box2D sensor: a trigger, water, the bottom of a pit. It lets
everything through and, in Box2D 3, raises no contact either, so it leaves no
contact mark while Play runs.

**Brush -> selected sprite** gives whatever is selected the brush's tile as its
artwork: the same sheet, cropped to that one tile. A crate and the ground it
sits on can come out of the same file.

**Brush -> new entity** goes further: a dynamic body one cell big, in the
middle of the view, wearing that tile. A cell can never be dynamic — the solid
ones become static shapes when Play starts, and a merged shape has nowhere to
keep a body — so anything meant to be pushed around is an entity that happens
to wear the same tile.

The document grows two fields for all this:

```json
"tilesets": [ { "id": 1, "name": "terrain.png", "path": "art/terrain.png",
                "tile_w": 32, "tile_h": 32, "margin": 0, "spacing": 0,
                "tiles": { "0,3": { "solid": true, "friction": 0.05,
                                    "restitution": 0, "sensor": false,
                                    "category": 1, "mask": 65535, "group": 0,
                                    "name": "ice" } } } ],
"tilemap":  { "tile_w": 32, "tile_h": 32,
              "layers": [ { "id": 1, "name": "Ground", "visible": true,
                            "solid": true, "cells": { "3,-1": [1, 4, 2] } } ] }
```

A cell is `[tileset id, column, row]` — where the tile *is in the sheet*, not
an index into it, so cropping the sheet or swapping it for one a tile wider
does not repaint the level behind your back. What a tile *is* lives on the
sheet rather than in every cell that uses it: stone is stone in every level,
and only the tiles somebody has said something about are in the file at all.

Layers can be renamed, reordered (`Down` / `Up`, back to front), hidden and
cleared. The map is drawn through one sprite batch per (layer, sheet), rebuilt
when the document settles — while a stroke is being painted the visible cells
are drawn one at a time instead, because rebuilding a ten-thousand-cell batch
per painted cell would cost more than it saves.

Reading it back from a game is `opt/packages/scene`; `opt/examples/fh/game`
draws a map and collides with it in about sixty lines.

## Navigation

**Inspector > Navigation > Edit navigation** is the Navigation tool. It works
on the tile map's grid:

| Mode | What a click does |
| --- | --- |
| **Block** | Marks the cell a walker may not enter; a drag marks every cell it crosses; Shift clears. |
| **Route** | Adds a waypoint to the end of the current route; a press on a waypoint drags it; Shift+click removes it. |

**solid tiles block** (on by default) makes every cell that collides when Play
runs blocked as well, except sensors; **diagonal moves** lets a walker move
diagonally, never past the corner of a blocked cell. Routes are named, can loop
back to their first waypoint, and are listed, added, deleted, cleared and renamed
in the panel.

While the tool is up the viewport shows the area the search grid covers, the
blocked cells, each route's waypoints and the A* path (`love.nav`) of every
leg, searched on the level as it is a frame's budget at a time; a leg with no
path is a red dashed line. Each overlay has a checkbox under **Show**, and
**with other tools too** keeps them up while you paint or select.

The document grows one field, and only what was authored goes in it:

```json
"nav": { "diagonal": false, "solid": true, "blocked": { "20,7": true },
         "routes": [ { "id": 1, "name": "Patrol", "loop": true,
                       "points": [[14, 10], [26, 10], [26, 15]] } ] }
```

The paths, their costs and the searches live on the editor session and are
never saved; `opt/packages/scene` reads the routes back and works out the same
grid (`scene.nav_area()`, `scene.nav_blocked_cells()`). The code is `nav.fh`
plus one file per mode and overlay under `nav/`, each built on a parent
(`NavMode`, `NavOverlay`) and found through a registry.

## Layout

The panel metrics are fixed; the window is not. The screen size and the
viewport are recomputed each frame from the actual window, so the editor fits
whatever it is hosted in — a game's window is not going to be 1280x760 because
the editor would like it to be. microui applies a window's rect only the first
time it sees it, so panels do not move if the window is resized *while running*;
size the window before the first frame.

## Files it writes

In the levels folder — the game directory, next to `main.fh`, unless the host
gave it a `"levels"` folder: every scene document is a level, and `editor.json`
is the editor's own settings — grid step, snapping, what the viewport draws, and
which level to reopen. None of that belongs in a level file, which is why it is
not in one.
