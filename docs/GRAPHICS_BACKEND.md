# CLove graphics backends: the binding spec

**Status: phase 0a.** This document, the draft header
`src/graphics/backend/backend.h` and the golden-image harness
`tests/golden/` are done. Nothing in the engine uses the interface yet. This
spec binds the phase 0b-c refactor and the workers: W2, the shader
translator, is **done** (PR #64, §11); W1, the Metal backend, is **being
built now** by the Metal session on `claude/metal-backend`, against this
draft header (§10, §15); W3 (3D) has not started. A change to the spec, or to
`backend.h`, goes through the architect, and the two change together.

Base: `origin/master` 0f1ac85c, which has the shader translator (PR #64,
d713aa1d; §11) and CLOVE_HIDDEN (PR #65, 7abf282f; §9). Branch read for this design:
`origin/claude/ios-port` cd9a8d35.

Updated on 2026-12-18 with what the coordinator, the owner and the Metal
session agreed after the review round: the owner's decisions (§1, §18) and
the answers to the Metal session's 17 questions. They override what this
document said before.

## Contents

1. [Decisions already taken](#1-decisions-already-taken)
2. [Architecture](#2-architecture)
3. [The registry](#3-the-registry)
4. [Build options](#4-build-options)
5. [Conventions: the contract](#5-conventions-the-contract)
   - 5.1 Rectangles, scissor per target, readback
   - 5.2 Projection and the canvas y flip
   - 5.3 Depth: one conversion, 2D z off the near plane
   - 5.4 Vertex layouts
   - 5.5 Primitives, indices, points
   - 5.6 Write semantics and lifetimes
   - 5.7 The frame: begin, end, drawable, pacing, finish
   - 5.8 Clears
   - 5.9 Blend, colour mask, depth state, pipeline caches
   - 5.10 Shaders and uniforms
   - 5.11 Textures and samplers
   - 5.12 Lines
   - 5.13 Capabilities
   - 5.14 Quirks kept for parity, and deliberate changes
6. [The interface: 34 functions](#6-the-interface-34-functions)
7. [GL-typed public headers made opaque](#7-gl-typed-public-headers-made-opaque)
8. [ios-port's CLOVE_ES and CLOVE_IOS sites](#8-ios-ports-clove_es-and-clove_ios-sites)
9. [CLOVE_HIDDEN and screenshots](#9-clove_hidden-and-screenshots)
10. [Metal backend (W1, being built)](#10-metal-backend-w1-being-built)
11. [Shader translator (W2, done)](#11-shader-translator-w2-done)
12. [3D (W3)](#12-3d-w3)
13. [Golden images](#13-golden-images)
14. [File ownership](#14-file-ownership)
15. [Phases, done criteria and effort](#15-phases-done-criteria-and-effort)
16. [Risks](#16-risks)
17. [The 17 corrections and where each lives](#17-the-17-corrections-and-where-each-lives)
18. [Questions for the owner](#18-questions-for-the-owner)

---

## 1. Decisions already taken

The owner approved the plan. These are fixed:

1. **CLove gets its own Metal backend** behind a new C graphics-backend
   interface. It is used on macOS first and on iOS later. Not SDL_GPU, not
   sokol_gfx, not ANGLE (ANGLE stays plan B, §16).
2. **One merged GL backend**: desktop GL 3.3 core and GLES 3.0 in one folder,
   `src/graphics/backend/gl/`. It serves Linux and Windows, and it is the
   runtime fallback on Apple: **GL stays the fallback on macOS** (the owner,
   §18).
3. **Game shaders do not change.** The GLSL 3.30 `effect()` dialect is
   translated to MSL at run time with glslang and SPIRV-Cross, in
   `src/graphics/shaderxc/` (on master since PR #64).
4. **A runtime registry picks the backend**: Metal first, then GL.
   `CLOVE_GFX=gl|metal` overrides it. Metal is built in by default from
   phase 2 on (§4).
5. **Folders**: `src/graphics/backend/{gl,metal}/` and `src/graphics/shaderxc/`.
6. **Order** (the owner approved it, §18): phase 0b-c waits until
   `claude/ios-port` and CLOVE_HIDDEN (`claude/hidden-window`) are on master.
   Both rewrite `graphics.c` and `canvas.c`. CLOVE_HIDDEN is there (PR #65,
   7abf282f); ios-port is not yet.
7. **The 17 corrections** of the plan's review are part of the plan. §17
   says where each one lives here.
8. **Game code rule** (the owner's FH architecture rule, applied to C):
   parent + members + registry, no type switches. §3.
9. **The whole Metal backend is one file**, the owner's decision of
   2026-12-18, in his words: "mergem pe metal propriu iar daca zici ca putem
   sa stam sub 5k linii de cod atunci facem totul doar intr-un fisier" (we go
   with our own Metal, and if you say we can stay under 5k lines of code,
   then we do it all in a single file). So:
   `src/graphics/backend/metal/metal_backend.m` only, as long as it stays
   **under 5,000 lines**; **past about 4,800 the owner decides** whether to
   split or trim it (his rule, recorded with this decision). It is already
   4,461 lines (`claude/metal-backend` at ff56e359), so the earlier estimate
   of 3.0-3.8k no longer holds. `backend/metal/` holds only that file: no
   shared MSL header, no MSL of any kind, since every shader is translated
   (§5.10). Its tests (`tests/gfx_metal/`) and its build
   (`cmake/gfx_metal.cmake`) stay separate files. §2, §10, §14.
10. **Minimum OS for Metal: macOS 10.15 and iOS 13** (MSL 2.1; the owner,
    §18).
11. **GLES stays iOS's backend** until Metal passes in the iOS Simulator
    **and** on a device (the owner, §18).

## 2. Architecture

```
src/graphics/*.c                 shared, API level: no GL, no Objective-C, no CLOVE_ES
src/graphics/backend/backend.h   the interface: handles, CLove enums, function table
src/graphics/backend/backend.c   the registry and selection
src/graphics/backend/gl/gl_backend.c   GL 3.3 core + GLES 3.0 (GLEW / EAGL / SDL_GL): the whole backend, one C file
src/graphics/backend/metal/metal_backend.m   Metal: the whole backend, one Objective-C file with ARC, under 5,000 lines
src/graphics/shaderxc/           GLSL -> SPIR-V -> MSL, and reflection (C over glslang's and SPIRV-Cross's C APIs)
src/3rdparty/{glslang,SPIRV-Cross}   pinned, unpatched; built only where something links shaderxc
cmake/gfx_metal.cmake, cmake/shaderxc.cmake   the Metal backend's and the translator's builds
tests/gfx_cases/                 the backends' shared test cases (each backend runs all of them, through a profile of traits)
tests/gfx_gl/, tests/gfx_metal/  each backend's test driver (main.c: its profile), runner and iOS Simulator build
```

`backend/metal/` holds `metal_backend.m` and nothing else (§1 decision 9):
no headers, no MSL. No MSL is written by hand anywhere in CLove (§5.10).

What shared code may do:

- Call `clove_gfx->fn(...)` and read `clove_gfx_caps`.
- Use `CLOVE_IOS`, `CLOVE_MOBILE` and `CLOVE_MACOSX` for **platform**
  behaviour (window size in pixels, safe area, pacing, file paths, the app
  lifecycle).

What shared code must not do:

- Include `gl.h` or any GL, EAGL or Metal header. The one exception until
  W3 is `src/scene3d/render.c`, which draws the 3D world with raw GL (§12).
- Use `CLOVE_ES` (it means "the GL backend is GLES": backend business). The
  exceptions are `utils.h`, which defines it with the platform macros,
  `gl.h`, and `render.c` until W3. `tests/gfx_backend/check.sh` checks it,
  and that nothing includes phase 0b-c's bridge (`gl_bridge.h`, gone since
  0c-2).
- Compare a backend's name, or switch on which backend runs. A difference
  between backends is a capability in `clove_gfx_caps` or lives behind the
  table.
- Read state back from the GPU. It keeps on the CPU what it set.

## 3. The registry

The owner's rule: a parent, one implementation per member, a registry instead
of type switches.

- **Parent**: `clove_gfx_backend`, the function table in `backend.h`.
- **Members**: one `const clove_gfx_backend` per backend, defined in its own
  folder: `clove_gfx_gl` in `backend/gl/gl_backend.c`, `clove_gfx_metal` in
  `backend/metal/metal_backend.m`. Each fills every entry; there are no
  optional entries and no NULL checks in shared code.
- **Registry**: `backend.c` holds the list, in order, and is the only file that
  names the members:

  ```c
  static const clove_gfx_backend *const registry[] = {
  #ifdef CLOVE_GFX_METAL
      &clove_gfx_metal,
  #endif
  #ifdef CLOVE_GFX_GL
      &clove_gfx_gl,
  #endif
  };
  ```

  The order is the final one from the start. What keeps GL the default until
  phase 2 is the build: `CLOVE_GFX_METAL` is off by default until then (§4),
  so a build that does not ask for Metal has only GL in the list.
- **Selection** (`clove_gfx_start(desc, &window)`):
  - Walk the list in order. With `CLOVE_GFX=<name>` set, skip every member
    whose `name` differs; an unknown name is an error that lists the names.
  - Call `init()`. The first that returns true becomes `clove_gfx`.
  - `init()` returning false leaves nothing behind: no window, no device.
    Reasons to fail: no `MTLCreateSystemDefaultDevice()`, a GPU without a
    feature the Metal backend uses (§10), no GL 3.3.
  - With `CLOVE_GFX` set, there is no fallback: failing is an error, so a test
    that asks for Metal never silently runs GL.
  - The backend logs one line: which backend started and why any before it
    did not.
- **The backend owns window creation** (`SDL_WINDOW_OPENGL` vs
  `SDL_WINDOW_METAL`, the GL attributes, the MSAA fallback). `init()` that
  succeeds always gives back a window, also in a hidden run (§9): hidden
  runs keep starting SDL's video, so the engine always gets a window
  (hidden, and on Metal without a layer), and shared `graphics.c` asks it
  for sizes, DPI, the safe area and events either way. A windowless start
  (`*window` left NULL) exists only in a backend's own unit tests
  (`tests/gfx_metal`), never in the engine.
  Switching backend needs a restart. `graphics_setMode()` creating a window
  later (the window was disabled in config) goes through `clove_gfx_start()`
  too. Everything else about the window (title, icon, position, size,
  fullscreen) stays in shared `graphics.c`, and so does when it is shown:
  shared code asks for a desktop window made with `SDL_WINDOW_HIDDEN`
  (`CLOVE_GFX_WINDOW_SHOW_LATER`, in every desktop run that is not a hidden
  one; in every other way the window is a shown one, with a shown window's
  swap interval, pacing and screen) and calls `SDL_ShowWindow()` once,
  after the first frame is drawn and finished (`finish()`) and before
  `end_frame(CLOVE_GFX_PRESENT)` presents it, never with
  `CLOVE_GFX_WINDOW_HIDDEN`. A fullscreen request is pending until
  then (SDL applies it on showing): on Windows the hidden window is first
  given the full-screen size for that frame and its windowed one back before
  the show; on macOS and Linux it is shown before the first frame is drawn.
  Before that first frame it presents one cleared frame with vsync off, so
  the screen follows the size `love_load` set (GL: the swap is where Mesa
  and macOS resize the window's framebuffer; the backend's `resize` is the
  clean way to do the same).
  So on Metal the first `nextDrawable` comes after the window is shown.
  iOS and the web create their windows shown, as on master; see CLAUDE.md,
  "The window appears with the first frame".

## 4. Build options

- `option(CLOVE_GFX_GL "OpenGL / OpenGL ES backend" ON)` everywhere. Defines
  `CLOVE_GFX_GL`. CMake globs `src/graphics/backend/gl/*.c`.
- `option(CLOVE_GFX_METAL "Metal backend" OFF)` **until phase 2**, then
  `<ON on APPLE, OFF elsewhere>`. Defines `CLOVE_GFX_METAL`. On non-Apple it
  is an error if forced on. **`CMakeLists.txt` declares the option**
  (architect), once, before it includes `cmake/gfx_metal.cmake`, which only
  reads it: W1's file neither declares it nor sets its default. (W1's
  branch at ff56e359 still declares it in `gfx_metal.cmake`, ON on Apple,
  and its `metal.yml` relies on that default instead of passing
  `-DCLOVE_GFX_METAL=ON`; both are to follow this rule before that branch
  merges.)
  - `cmake/gfx_metal.cmake` is W1's, as `cmake/shaderxc.cmake` is #64's:
    phase 0b-c creates neither. Until W1's file is on master, a
    configuration with the option on stops with a message in
    `CMakeLists.txt` (architect): there are no Metal sources there yet, and
    the registry would name a missing `clove_gfx_metal`.
  - W1's `cmake/gfx_metal.cmake` builds the one file
    `src/graphics/backend/metal/metal_backend.m` (Apple only) with
    `-fobjc-arc`, links `Metal` and `QuartzCore`, and links shaderxc; it
    also builds W1's test driver from `tests/gfx_metal/`. W1's builds, W1's
    CI job (`metal.yml`) and anyone trying Metal configure with
    `-DCLOVE_GFX_METAL=ON`; such a build tries Metal first. Every other build,
    including the `macos-15` and `macos-15-intel` jobs that run
    `tools/check.sh --2d`, stays GL-only.
  - Phase 2: the architect flips the default to ON on Apple in
    `CMakeLists.txt`, in the PR that makes Metal the macOS default (§15).
- `CLOVE_SHADERXC` (`cmake/shaderxc.cmake`, on master since #64; phase 0b-c
  must not create it): glslang and SPIRV-Cross as static C++17 libraries,
  `ENABLE_OPT=OFF` (otherwise glslang pulls SPIRV-Tools), no executables, no
  tests. On for Apple by default and built only when something links it;
  `tools/check.sh` turns it on everywhere to build and run `tests/shaderxc`
  (the 7 lines #64 added there). The Metal backend links it.
- At least one backend must be on.
- `CMakeLists.txt` keeps globbing only `src/graphics/*.c` for shared code; the
  backend folders are added explicitly.
- Platform detection stays `utils.h`'s: `TargetConditionals.h` splits
  `CLOVE_IOS` (with `CLOVE_ES`) from `CLOVE_MACOSX`, because `__APPLE__` is
  true on iOS too.
- macOS minimum stays 10.15; the Metal backend's minimum is macOS 10.15 and
  iOS 13 (MSL 2.1, what shaderxc emits by default), the same as LÖVE 12:
  decided by the owner (§1 decision 10, §18).

## 5. Conventions: the contract

### 5.1 Rectangles, scissor per target, readback

- **Every rectangle crossing the interface** (`viewport`, `scissor`,
  `read_pixels`) has a **top-left origin**, in pixels of the bound target, in
  the target's rows *as they are displayed* (the screen) or *as they are
  sampled with v = 0 at the top* (a canvas).
- **The script's scissor API does not change.** `love.graphics.setScissor`
  keeps today's meaning, which differs per target (correction 8):

  | Bound target | What the script's `y` counts from | Shared code sends | GL backend passes to `glScissor` | Metal |
  |---|---|---|---|---|
  | Screen | the **bottom** of the window | `y_top = H - y - h` (H: the screen's height in its pixels) | `H - y_top - h` = the script's `y` | `y_top`, clipped |
  | Canvas | the **top** of the canvas | `y_top = y` | `y_top` (FBO row 0 is canvas row 0) | `y_top`, clipped |

  Idolbreakers depends on both (`orbitkit/screen.fh:109-114`). So do
  `error_screen.c` and microui's `ui_draw()`, which convert their top-down
  boxes to the screen's bottom-up `y` themselves (goldens `error_screen`,
  `ui_particles`).
- **The scissor box is state of its own**, not the target's. Shared code
  stores the script's box and re-sends it converted **whenever the
  conversion changes**: on every `set_target`, and after `resize()` and
  `setMode` while the screen is bound (the screen's `H` changed; GL keeps the
  box measured from the bottom today, and so must Metal). A box set on the
  screen and still on when a canvas is bound applies to the canvas in canvas
  coordinates; the other way round too. (`scissor_canvas` golden.)
- A box partly outside the target is clipped by the backend (Metal refuses a
  scissor rectangle outside the attachment). An empty box: draws and clears
  do nothing.
- **Readback** (`read_pixels`) always returns RGBA8, rows top-down, tightly
  packed, on every backend and in every mode (window, hidden, iOS), of the
  target it is given, whichever target is bound. It may be called **at any
  time after `init()`, also outside a frame**. GL reads and flips the
  screen's rows (and resolves MSAA first where `glReadPixels` cannot: ES, the
  hidden offscreen FBO); Metal reads its resolved screen texture and swaps
  BGRA to RGBA. `graphics_captureScreenshot()` reads the screen even while a
  canvas is bound (master since #65; it read the bound framebuffer before)
  and every test built on it keeps working.

### 5.2 Projection and the canvas y flip

- Shared code builds **one** 2D projection for every target, top-down:
  `ortho(0, w, h, 0, CLOVE_GFX_2D_Z_NEAR, CLOVE_GFX_2D_Z_FAR)`.
- It hands it to `device_projection(proj, target, out)` before putting it in
  the draw's built-ins.
  - **GL**: for a canvas, negate row 1 (`out[1] = -p[1]`, `out[5] = -p[5]`,
    `out[9] = -p[9]`, `out[13] = -p[13]`): exactly today's
    `ortho(0, w, 0, h)`, bit for bit (negation is exact; no general matrix
    multiply). The screen is unchanged.
  - **Metal**: unchanged for every target. Metal's framebuffer and texture
    rows both start at the top, so a canvas needs no flip.
- `device_projection` does the y flip and nothing else. The depth range is
  §5.3's.
- Lua's `set_camera_3d`/`lookAt` (deprecated backend) go through the same
  call.

### 5.3 Depth: one conversion, 2D z off the near plane

- **Above the interface, clip space is OpenGL's**: z from -w to w. Matrices
  (CMath, the 2D projection, render.c's lens) are unchanged on every backend.
- **The 0..1 conversion happens in exactly one place** (correction 4): **the
  last statement of every Metal vertex function**,
  `position.z = (position.z + position.w) * 0.5`, which shaderxc emits with
  SPIRV-Cross's `SPVC_COMPILER_OPTION_FIXUP_DEPTH_CONVENTION` (its
  `fixupClipSpace` option) for **every shader it translates**: the
  built-ins, the game's shaders, the backend's own and the 3D world shader
  alike, and since no MSL is written by hand (§5.10), there is no shader
  that could miss it. Nothing else converts depth: the CPU-side projection
  only flips a canvas's y (GL's `device_projection`, §5.2), and neither shared
  code, render.c nor the GL backend touches depth. LÖVE converts on the CPU
  instead; CLove does not, because the 3D world shader builds its clip
  position itself, without a projection matrix (`render.c:58`), so a
  CPU-side fix would need a second place.
- **2D z moves off the near plane** (correction 15), **by moving the near
  plane, not the vertices.** Every 2D vertex sits at eye z = 0.1
  (`CLOVE_GFX_2D_Z`), exactly on today's near plane (0.1): -1 in GL's clip
  space, 0 on Metal, a float rounding away from being clipped, and the
  Simulator has no depth clamp. Phase 0c keeps the vertex z and moves the
  2D projection's near plane to `CLOVE_GFX_2D_Z_NEAR` = -100 (far stays
  `CLOVE_GFX_2D_Z_FAR` = 100). 0.1 then lands at 0.001 in GL's clip space and
  0.5005 in Metal's.
  - Only the projection's z row changes, so x, y and w are bit for bit
    today's. Tried on llvmpipe with the near plane at -100: all 20 goldens
    identical, `transforms_z` included.
  - Why not the vertex z (the first version of this spec put it at 50.05,
    the middle of 0.1..100, and shaderxc on master still does): scripts
    move 2D drawing in z. FH `love.graphics.translate(x, y, z)` and
    `scale(x, y, z)` (`fhapi/graphics.c:151, :170`) feed the view matrix; Lua
    `translate` adds z = 1 by default on every call
    (`luaapi/graphics.c:167`); Lua `setCamera("2d", ..., zNear, zFar)` takes
    a script's own range and `rotate(a, x, y, z)` turns z into x and y. With
    the vertices at 50.05, `transforms_z` loses five of its seven drawings
    (tried: translate z = 60 and 99, scale z = 2 and 500, and the rotated
    one go past the far plane).
  - What changes for scripts: drawing moved to an eye z from -100 to 0.1,
    which was behind the near plane and clipped, is now drawn (a negative
    `translate` z, or a `scale` z of 0 or less). Nothing drawn today stops
    being drawn. A CHANGELOG line in phase 0c says so; §18 asks the owner.
  - The constants `CLOVE_GFX_2D_Z_NEAR/FAR` replace ios-port's
    `GRAPHICS_2D_Z_NEAR/FAR` and the literals in `graphics.c` and
    `canvas.c`; Lua's `setCamera("2d")` defaults (`luaapi/graphics.c:214-215`)
    use them too, so a Lua game that sets no range gets the default's.
    ios-port's `buildWideLine` folds z into x and y on the CPU (`* 0.1f`); it
    uses `CLOVE_GFX_2D_Z`, unchanged. shaderxc's `LOVE_2D_Z` goes from 50.05
    back to 0.1 in phase 0c (§11).
- Window-space depth is 0..1 on both (GL's default depth range), so a depth
  clear to 1.0 means "far" on both.

### 5.4 Vertex layouts

- Two layouts, fixed in the interface (correction 2):

  | Layout | Struct | Bytes | Location 0 | Location 1 | Location 2 |
  |---|---|---|---|---|---|
  | `CLOVE_GFX_LAYOUT_2D` | `clove_gfx_vertex_2d` (= `graphics_Vertex`) | 32 | float2 pos @0 | float2 uv @8 | **float4** colour @16 |
  | `CLOVE_GFX_LAYOUT_3D` | `clove_gfx_vertex_3d` (= render.c's `Vertex`) | 36 | float3 pos @0 | float2 uv @12 | **float4** colour @20 |

- **Colour is four 32-bit floats, never normalised bytes, and values above
  1.0 reach the shader unchanged.** Batch colours (`batch.setColor`, 0..1
  floats), mesh vertex colours (0..255 / 255) and `setColor` are not clamped,
  and Idolbreakers carries its hit flash in red above 1 (`r + 2n`, decoded with
  `floor(c.r * 0.5 + 0.25)`). LÖVE's own vertex formats use 8-bit colour; a
  backend copied from LÖVE would break the flash. Golden: `shader_hdr`.
- A backend builds its vertex descriptors from these two layouts and nothing
  else.

### 5.5 Primitives, indices, points

- **Primitives**: points, lines, line strip, triangles, triangle strip.
- **Shared code converts** (phase 0c):
  - a triangle fan of n vertices to the index list (0, i, i + 1), in that
    order, i = 1 .. n - 2 (shapes, `"fan"` meshes, today's default mesh mode);
  - a line loop to a line strip that repeats its first vertex (outlined
    rectangles and circles).
  Same triangles and segments, same vertex order: the goldens must stay
  identical (`shapes`, `mesh`, `line_widths`). The mesh keeps `"fan"` in its
  API; the conversion happens when its indices are set.
- **Indices** are 16- or 32-bit. The 8-bit quad indices of images and canvases
  become 16-bit. Non-indexed draws use `first` and `count`.
- **Index-buffer offsets are 4-byte aligned** (`clove_gfx_draw.index_offset`;
  Metal requires it). Shared code guarantees it; until it does, a backend
  that needs it copies misaligned indices into the ring itself.
- **Points** (correction 3): Metal draws a point only if the vertex function
  writes `[[point_size]]`. **Every Metal vertex function writes point size
  1.0**, through SPIRV-Cross
  (`SPVC_COMPILER_OPTION_MSL_ENABLE_POINT_SIZE_BUILTIN` with the default-size
  option, `spirv_cross_c.h:657, :754`; shaderxc's `pointSize` option).
  Desktop GL keeps `glPointSize` 1; the GLES footer writes
  `gl_PointSize = 1.0` (ios-port). Goldens: `mesh` (points mode), `shapes`
  (`love.geometry.points`).

### 5.6 Write semantics and lifetimes

**Buffers** (correction 1):

- `buffer_write(b, offset, data, size, flags)` has **`glBufferData` /
  `glBufferSubData` semantics as draws see them**: a draw issued before the
  write sees the old bytes, a draw issued after it the new ones, and the call
  never waits for the GPU.
- If the buffer was used by a draw **in this frame**, or by a frame **still on
  the GPU**, the backend **renames** it: new storage, and with
  `CLOVE_GFX_WRITE_KEEP` the old contents copied over first (a CPU memcpy from
  memory the GPU only reads). It never writes in place under a queued draw.
- `CLOVE_GFX_WRITE_DISCARD`: bytes outside the written range become undefined
  (a batch upload: today's `glBufferData(NULL)` orphaning plus `SubData`).
- **A buffer keeps its contents for as long as it lives**, as a GL buffer
  object does: whether it is drawn every frame, skipped for any number of
  frames, or written outside any frame (`love_load`; resource creation and
  writes are allowed there).
- **Batch and mesh uploads go through the per-frame ring.** On Metal, a
  DYNAMIC or STREAM buffer that has to be renamed gets a region of the
  **current** frame's ring, aligned to **256 bytes**
  (`CLOVE_GFX_RING_ALIGNMENT`), and lives there; a STATIC buffer gets
  dedicated storage (its own `MTLBuffer`) and renames the same way. A write
  to an idle buffer (no draw of this frame and no frame on the GPU uses its
  current storage) goes into that storage in place. `begin_frame` recycles
  a frame slot's part of the ring `CLOVE_GFX_FRAMES_IN_FLIGHT` (3) frames
  later, so a buffer still living in an older region must move before that
  region is reused or bound. **The rule** (as corrected by the Metal session: moving
  buffers out only when the ring rewinds is unsafe with 3 frames in
  flight): **draws never bind an earlier frame's ring region: at bind time
  the backend moves such a buffer first (copied forward into this frame's
  ring if it was written in the previous frame, else into dedicated
  storage, once), and the rewind moves the residents no draw touched
  since.** A buffer that stops changing costs one or two copies, not one per
  frame. (LÖVE keeps its per-frame stream buffers for data rewritten every
  frame, and persistent data in separate buffers.)
- The usage is a hint for where data lives; every usage has the same
  semantics. (Bitmap fonts and the Lua backend use STATIC batches that they
  rewrite; that is correct, only slower.)
- GL implements DISCARD as `glBufferData(NULL, capacity)` + `glBufferSubData`
  and KEEP as `glBufferSubData`: today's calls, so bit-exact.
- `stream_alloc(kind, size, &buffer, &offset)` returns memory for transient
  vertex or index data, valid until `end_frame`, offset aligned to 256. Shapes
  and wide lines use it.
- Goldens: `batch` (one batch refilled three times in a frame; `set()` between
  two draws), `mesh` (`setVertices` between two draws), `buffer_lifetime` (a
  batch and a mesh filled in `love_load` and first drawn in the photographed
  frame 4; a batch and a mesh drawn in frame 1 and next in frame 4, the same
  frame slot; a batch refilled in frame 1 and drawn only in frame 4).

**Textures**: `texture_write` and `texture_mipmaps` have **GL semantics at
any time** (mid-frame, between frames, outside any frame): they are ordered
like `glTexSubImage2D`/`glGenerateMipmap`, so draws issued before them still
sample the old texels and draws issued after them the new ones, and the call
never waits for the GPU. Today's mid-frame writes: glyphs added to a font page
(`font.c`), vector art re-rasterized at draw time (`image.c`),
`love.image.refresh()`. Goldens: `fonts` (new glyphs on an already-drawn page
in the photographed frame), `images` (SVG drawn small then large; refresh
between two draws). On Metal the backend takes **the cheapest path that
keeps that order, in this order**:

1. **direct**: no GPU work, queued or running, uses the texture: write it in
   place;
2. **a spare backing for a whole write**: the whole texture is replaced
   while it is busy: write an idle spare backing and switch to it (a rename);
3. **the upload command buffer**, committed before the frame's render
   command buffer (§10), for a region this frame has not used yet (neither
   sampled nor drawn into as a target);
4. **a pass break**, last: end the render encoder, blit, resume with load
   action LOAD.

**A pending clear counts as a write**: a clear of the texture's canvas that
has not run yet (it waits as the next pass's load action, §5.8) is earlier
work that the upload command buffer would overtake, so it rules out path 3.
`texture_mipmaps` follows the same rules on the GPU paths (3 and 4).

**New contents** (`texture_new` with `pixels == NULL`): zeros, transparent
black, on every backend. A glyph page is made that way (`font.c:71`) and the
1-texel padding around each glyph (`font.c:31`) is never written, yet
LINEAR filtering samples it at the glyph's edges; a canvas can be drawn
before anything clears it. GL leaves such a texture undefined and Mesa
happens to zero it, so the GL backend uploads zeros itself (bit-exact with
today's Mesa pictures); a new `MTLTexture` is not zeroed, so Metal clears it.
`buffer_new` with `data == NULL` stays undefined (every caller writes before
it draws).

**Size and format changes** are a free plus a new object, never a resize in
place: `love.image.refresh()` with another size or channel count (today
`glTexImage2D` on the same texture, `image.c:303`), vector art re-rasterized
at another size, a batch's `changeBufferSize` (`batch.c:80`) and the shared
quad index buffer growing (`batch.c:62`), a mesh's `setVertices`/`setIndices`
with another count (`mesh.c:34, :42`). `buffer_write` never goes past the
buffer's size. Shared code then sends the sampler state it keeps again
(§5.11). The old object's free is deferred, so draws already issued with it
stay valid.

**Frees** (`buffer_free`, `texture_free`, `target_free`, `shader_free`) are
deferred by the backend until no frame on the GPU uses the object. Shared
code never hands the backend a handle it has freed: freeing an image or
canvas texture also clears every shader slot that holds it (§5.10).

### 5.7 The frame: begin, end, drawable, pacing, finish

- Shared code calls `begin_frame()` lazily, before the first state call,
  clear, draw or write of a frame (a script may draw into canvases in
  `love_update`), and `end_frame()` once, in `graphics_swap()`. Resource
  creation and writes are allowed outside a frame (`love_load`), and so is
  `read_pixels` (§5.1).
- **The bound target persists across frames**, as a GL framebuffer binding
  does: `begin_frame()` does not rebind the screen, and a canvas still bound
  at `end_frame()` is still bound in the next frame. Shared code binds the
  screen itself where it means to (`graphics_bindScreen()`, §9).
- **Metal acquires the drawable late** (correction 14): never during the
  frame. The screen is an offscreen texture of the backend's (MSAA plus
  resolve). `end_frame(CLOVE_GFX_PRESENT)` then:
  - skips the drawable when SDL reports the window minimised or occluded,
    otherwise takes `nextDrawable`;
  - **copies the resolved screen into it with a render pass of its own**: the
    drawable texture as the only colour attachment (load action DONTCARE),
    one full-screen triangle sampling the screen texture, no blending. The
    layer is `framebufferOnly = YES`, so its textures are render targets
    only: no blit, no sampling, no `replaceRegion` may touch them (Apple,
    `CAMetalLayer.framebufferOnly`; LÖVE turns it off before it blits). The
    pass also scales when the drawable's size, which SDL sets
    (`SDL_cocoametalview.m:119-127`), differs from the screen texture's for a
    frame. Resolving the frame's last screen pass straight into the drawable
    would need the drawable when that pass begins, which late acquisition
    forbids;
  - presents with `[commandBuffer presentDrawable:]`, commits, and drops its
    reference to the drawable;
  - when there is no drawable (minimised, occluded, or `nextDrawable` gave
    nil, which can take up to 1 s), skips the copy and the present and still
    commits the frame.
- `end_frame(CLOVE_GFX_OFFSCREEN)` (hidden runs) finishes the frame and shows
  nothing: GL swaps the never-shown window with the swap interval at 0, as
  master's `graphics_presentHidden()` does (the swap is where the
  window's own framebuffer follows a resize); Metal commits.
- **CPU pacing stays in shared code** (`graphics.c`): when vsync is on and
  the backend does not pace at present (`CLOVE_GFX_CAP_PRESENT_PACES` unset:
  GL on iOS, today's `ios_pace()`) or the run is hidden (today's
  `graphics_presentHidden()` wait), shared code waits one display refresh per
  frame. GL desktop and Metal set the cap.
- Metal keeps `CLOVE_GFX_FRAMES_IN_FLIGHT` (3) frames on the GPU and waits in
  `begin_frame` for a free slot.
- **`finish()`** submits everything recorded and waits until the GPU has done
  it (`glFinish`). ios-port calls `glFinish()` itself when the app enters the
  background (`fh_mainactivity.c:194-200`, under `#ifdef CLOVE_ES`): iOS ends
  an app with GPU work in flight there, on Metal as on GL. That call becomes
  `clove_gfx->finish()`, under the same `CLOVE_ES` as master's (iOS and
  Android: phase 0 changes no behaviour; a `CLOVE_MOBILE` lifecycle rule
  would be a change for after it); nothing is drawn
  until the app is back (ios-port's `love_visible(false)`). Metal commits the
  frame's upload command buffer, then its render command buffer, waits for
  both (§10's sync rule), and records later work into a new pair.

### 5.8 Clears

- `clear(flags, rgba, depth)` is `glClear`: the bound target, at any point in
  the frame, and
  - **the whole target**, whatever `viewport()` set;
  - **only inside the scissor box** when one is set;
  - **only the channels the colour mask lets through**;
  - **no blending**: the clear colour replaces what is there;
  - **depth only while depth writes are on**: `glClear` honours
    `glDepthMask`. 2D keeps depth writes off (`graphics.c:115`), so the main
    loop's `graphics_clear()` of colour and depth clears no depth in 2D
    today, and must not on Metal; render.c turns writes on before its depth
    clears (`render.c:398-400`).
  Scripts call `love.graphics.clear()` mid-frame and into canvases; the main
  loop's clear at the start of a frame runs with whatever scissor and mask
  the last frame left (microui leaves the scissor of its last clipped region,
  `ui_particles`).
- **Metal** (correction 9): a load action clears only at the **start of a
  pass** with no scissor and a full mask (and, for depth, writes on);
  every other clear is **a quad drawn inside the pass**: over the whole
  target (its own full-target viewport), blending off, depth compare ALWAYS,
  the current colour mask, scissor and depth-write flag, writing the clear
  colour and/or depth. The 3D pass clears depth twice in the middle of the
  frame (`render.c:400` in `view_begin`, `:440` for `LAYER_TOOL`); both are
  depth-only quads, never a pass break.
- `CLOVE_GFX_CLEAR_DEPTH` on a target without depth (a canvas) is ignored.
- In short, agreed with W1: **clears have `glClear` semantics**: they ignore
  the viewport, honour the scissor and the colour mask, and a depth clear
  does nothing while depth writes are off.
- Goldens: `clear_scissor` (scissor and mask, screen and canvas), `3d_world`
  (the mid-pass depth clear).

### 5.9 Blend, colour mask, depth state, pipeline caches

- Blend factors per mode, as `graphics_setBlendMode()` sets them today:

  | Mode | RGB src | RGB dst | A src | A dst | Equation |
  |---|---|---|---|---|---|
  | ALPHA | SRC_ALPHA | ONE_MINUS_SRC_ALPHA | ONE | ONE_MINUS_SRC_ALPHA | ADD |
  | ADDITIVE | SRC_ALPHA | ONE | SRC_ALPHA | ONE | ADD |
  | SUBTRACTIVE | SRC_ALPHA | ONE | SRC_ALPHA | ONE | REVERSE_SUBTRACT |
  | MULTIPLICATIVE | DST_COLOR | ZERO | DST_COLOR | ZERO | ADD |
  | PREMULTIPLIED | ONE | ONE_MINUS_SRC_ALPHA | ONE | ONE_MINUS_SRC_ALPHA | ADD |
  | SCREEN | ONE | ONE_MINUS_SRC_COLOR | ONE | ONE_MINUS_SRC_COLOR | ADD |
  | REPLACE | ONE | ZERO | ONE | ZERO | ADD (blending stays on) |
  | *initial* (internal) | SRC_ALPHA | ONE_MINUS_SRC_ALPHA | SRC_ALPHA | ONE_MINUS_SRC_ALPHA | ADD |

  The last row is not a `clove_gfx_blend` value: it is the state `init()`
  leaves (§5.14), which lasts until the first `blend()` call. A backend keeps
  it as an eighth, internal value of its blend state.
- **Metal has no dynamic blend state** (correction 5). Blend factors, colour
  mask, colour pixel format, sample count and vertex layout are part of a
  `MTLRenderPipelineState`. The Metal backend keeps **two caches**:

  | Cache | Key |
  |---|---|
  | Render pipeline states | (shader, vertex layout, blend state (the seven modes or the initial one), colour mask (4 bits), colour pixel format, sample count, depth pixel format) |
  | Depth-stencil states | (depth test, depth write, compare function) |

  **The primitive topology is not in the pipeline key**: the pipeline leaves
  `inputPrimitiveTopology` unspecified, which is valid because every
  translated vertex function writes `[[point_size]]` (§5.5), so one pipeline
  draws points, lines and triangles alike.

  Plus a sampler-state cache keyed by the whole `clove_gfx_sampler`, and the
  clear-quad pipelines (§5.8, keyed by mask, format, samples and what they
  clear). `shader_new` **pre-builds** the common combinations so the first
  draw does not hitch: the shader with its layout (2D for `LOVE_2D`, 3D for
  `GLSL_330`), every blend state (the seven and the initial one), full
  mask, for the screen (BGRA8, its samples, depth) and for canvases (RGBA8,
  1 sample, no depth). The rest are built on first use and logged under
  `CLOVE_GFX_DEBUG=1`. Phase 2 moves the pre-build off the main thread
  (asynchronous) and adds an on-disk cache of the translated MSL and of
  Metal binary archives (§15).
- **Depth**: as in GL, a draw writes depth only while the test is on
  (`glDisable(GL_DEPTH_TEST)` also stops depth writes). On Metal,
  `depth(false, ...)` is compare ALWAYS **with writes off**, whatever
  `write` says; `clear()` honours `write` alone (§5.8).
- `blend()`, `color_mask()` and `depth()` are cheap on both backends: they set
  CPU state; Metal resolves it at the next draw.
- Goldens: `blend_modes`, `color_mask`, `canvas` (premultiplied onto the
  screen), `initial_state`, `ui_particles` (additive particles).

### 5.10 Shaders and uniforms

**Who wraps what.** Shared `shader.c` keeps the stage detection (the regexes
`vec4\s*effect\s*\(` and `vec4\s*position\s*\(`) and hands bodies to
`shader_new` with `CLOVE_GFX_SHADER_LOVE_2D`. **The backend owns the header and
footer of its dialect**: the GL backend has today's `list_shaders.h` text
(GLSL 3.30 core, GLSL ES 3.00 under `CLOVE_ES`); for Metal, shaderxc owns a
`#version 330 core` variant (the same GLSL 3.30 as GL's, not a 450 one) with
the same `extern`, `Image` and `Texel` macros and the built-ins in an
explicit block. The 3D world shader is `CLOVE_GFX_SHADER_GLSL_330`:
complete sources, no wrapping, no built-in block.

**The LOVE_2D ABI** (what both wrappers declare):

- inputs `vPos` (location 0), `vUV` (1), `vColor` (2);
- the built-ins `projection`, `view`, `model`, `textureRect`, `size`, `color`;
- the main sampler `tex`;
- `gl_Position = projection * view * model * vec4(vPos * size, CLOVE_GFX_2D_Z, 1.0)`;
- `fUV = textureRect offset + vUV * textureRect scale`, `fColor = vColor`;
- the fragment result `effect(color * fColor, tex, fUV, vec2(0.0))`.

**The uniform layout** (correction 10):

- **A per-draw built-ins block**, `clove_gfx_builtins`, laid out as std140:
  projection @0, view @64, model @128, textureRect @192 (a `vec4`: offset in
  xy, scale in zw; GLSL 3.30 keeps its `mat2`), size @208, color @224;
  **240 bytes**. Metal passes it with `setVertexBytes` and `setFragmentBytes`
  (under 4 KB, no buffer, no ring). GL sets today's loose uniforms from it,
  one `glUniform*` each, as `graphics_Shader_activate()` does: bit-exact.
- **A user block** for everything the game declares (`extern`/`uniform`):
  glslang's relaxed rules gather the loose uniforms of **both stages, linked
  as one program,** into one default block (`CloveUser`), the same in both
  stages (§11). **Its layout is std140**, glslang's packing for a SPIR-V
  uniform block (`ParseHelper.cpp:79`): a bool is a 32-bit integer
  (`GlslangToSpv.cpp:6094-6098`); every array element of a scalar or vector
  and every `mat3` column starts 16 bytes after the previous one.
  Reflection carries each member's offset, `array_stride` and
  `matrix_stride` (SPIRV-Cross `spvc_compiler_type_struct_member_array_stride`
  and `_matrix_stride`, `spirv_cross_c.h:1038-1040`, as LÖVE's
  `metal/Shader.mm:293`).
- **Uniform block sizes round up to 16 bytes**: MSL rounds a struct's size
  up to its alignment, and Metal's debug layer checks a bound length
  against it. `clove_gfx_reflection.user_block_size` is the rounded size,
  and the CPU copy and every upload have that size.
- The backend keeps a **CPU copy** of the user block per shader;
  `shader_uniform()` takes CLove's tightly packed values (a `mat3` is 9
  floats, a `vec3[4]` 12): **floats for the float types, int32 for the int
  and bool types**, as shared code's sends deliver them; the backend
  converts to the block's types itself. It **scatters** them into the copy
  along the reflected strides, then marks it dirty: Metal writes ints and
  bools along the strides itself and floats through shaderxc's
  `shaderxc_pack`, which takes the strides from the reflection. **The two
  counts differ**: `shader_uniform()`'s `count` is in **elements** (of the
  declared type: 2 for two `vec3`s), `shaderxc_pack()`'s in **scalar
  values** (6 for the same two `vec3`s). At the next draw with that shader,
  **only if dirty** (or if its last upload lies in a ring region of an
  earlier frame), the backend copies it into the frame's ring at a
  256-aligned offset and binds that offset. A user block over 64 KB is
  refused with `CLOVE_GFX_SHADER_UNSUPPORTED` (the Simulator's
  constant-buffer limit; §10).
- On GL, `shader_uniform()` calls `glUniform*` at once (today's behaviour,
  with `glUseProgram` first); the GL program keeps the value.
- The 3D world shader's uniforms (eye, basis, lens, offset, rotation, size,
  layer, tint, lit, sky[4], sun, eclipse, parent, grain, clockTime) are all
  user uniforms. It has every case the layout rule decides: `mat3 basis`,
  `vec3 sky[4]`, `bool lit` (`render.c:50-68`).

**The Metal argument table**:

| Index | Vertex stage | Fragment stage |
|---|---|---|
| `[[buffer(0)]]` | vertex data (stage_in, from the layout) | – |
| `[[buffer(1)]]` | built-ins (`setVertexBytes`) | built-ins (`setFragmentBytes`) |
| `[[buffer(2)]]` | user block (ring offset) | user block (ring offset) |
| `[[texture(0)]]`, `[[sampler(0)]]` | – | slot 0: the draw's texture (`tex`, or `main_sampler`) |
| `[[texture(n)]]`, `[[sampler(n)]]` | – | slot n ≥ 1: the extra samplers, in alphabetical order of their names |

Translated shaders get these bindings from shaderxc: it reads each block's
(set, binding) after glslang's mapping and adds an MSL resource binding to
buffer 1 or 2 **in both stages** (`spvc_compiler_msl_add_resource_binding_2`;
its `builtinBuffer`, `userBuffer` and `textureBase` options).

**Reflection** replaces `glGetActiveUniform` and every `glGetUniformLocation`
(also in `fhapi/graphics_shader.c` and `luaapi/graphics_shader.c`). It lists
the uniforms sorted by `strcmp`, names without `[0]`, with declared type,
array length, and on a backend with a user block the offset and strides; and
the sampler slot. Built-ins are listed with `CLOVE_GFX_UNIFORM_BUILTIN`, so a
lookup by name finds them as GL's does today; **a BUILTIN member's offset is
-1** (it is not in the user block: the built-ins travel in
`clove_gfx_builtins`). Sampler slots: 0 for the main sampler, 1.. for the
others in alphabetical order, as `allocateTextureUnits()` assigns units
today. **Only `LOVE_2D`'s `tex` is a BUILTIN sampler**; a `GLSL_330`
shader's main sampler (the 3D world's `atlas`) takes slot 0 but is not
BUILTIN, since that kind has no built-ins.

- **Types**: SPIRV-Cross reports a block's bool as uint (the bool became a
  32-bit integer). CLove has no uint uniforms (`graphics_shader_toLoveType`
  maps none, so no send reaches one on GL), so a translating backend reports
  uint as `BOOL` and uvecN as `BVECN`.
- **Types the enum cannot name** (on GL: uint and uvecN, samplerCube,
  sampler3D, array and shadow samplers, non-square matrices) are reflected as
  `CLOVE_GFX_UNIFORM_OTHER`: a lookup by name finds them, and every send to
  them is accepted and does nothing, as such sends do nothing today. Phase 0
  changes no script-visible outcome here.
- **Active uniforms**: GL lists what the driver keeps active (a declared but
  unused uniform is not there); glslang keeps every declared one. So a send
  that errors on a missing name (`sendMatrice`, `sendTexture`) errors on GL
  for an unused uniform and works on Metal. Accepted: Metal is the more
  permissive side. Idolbreakers sends only a float and a vec2, both used
  (`orbitkit/screen.fh:75-82, :254-258`); StuckInTheBox sends nothing.

**Sends** (`fhapi/graphics_shader.c`; the deprecated Lua binding's
`Shader:send` does nothing today, `luaapi/graphics_shader.c:263-270`, and
stays so): today they pass the script's string to `glGetUniformLocation`,
which also accepts
`"name[i]"` for element i of an array. Shared code keeps that: it splits a
trailing `[i]` off, looks the base name up in the reflection and calls
`shader_uniform(shader, index, first = i, count, data)`; an `i` past the
array is a missing name. Which sends reach which declared types is today's
GL outcome, kept by shared code from the reflected type (a refused send does
nothing, as a GL error does today):

| Send | Missing name | Reaches (anything else: ignored) |
|---|---|---|
| `sendFloat` | ignored | float, bool (`glUniform1fv`; shared code sends the bool as int32 `f != 0.0f`, what `glUniform1fv` on a bool stores) |
| `sendInteger`, `sendBool` | ignored | int, bool (`glUniform1iv`; a sampler too on GL, ignored from phase 0c) |
| `sendVector` (2, 3 or 4 numbers) | ignored | vecN and bvecN of that N (`glUniformNfv`; never an ivecN) |
| `sendMatrice` (4, 9 or 16 numbers) | script error "Cannot find extern matrice" | mat2, mat3, mat4 of that size |
| `sendTexture` | script error "Cannot find extern variable" | the next unit in call order (§5.14) |
| `send` | by the value: bool, number, image, array as above | as the typed send it picks (ios-port picks mat2 or vec4 for 4 numbers by the reflected type) |

Golden: `shader_uniforms` (every type above, `"name[i]"` elements, an ivec2
that no send reaches, a value changed between draws).

**Logs.** `love.graphics.getShaderWarnings()` returns three logs, under
"vertex shader:", "pixel shader:" and "program:", kept on success too
(`shader.c:33-55`). `clove_gfx_shader_result` carries `vertex_log`,
`fragment_log` and `program_log`, filled on success and failure. GL: each
stage's compile log, and the program log empty, as today (`shader.c` never
fills it; a link error is printed). Metal: shaderxc's per-stage warnings, and
in the program log what linking, translation and `newLibraryWithSource`
said.

**Extra textures.** `shader_texture(shader, slot, texture)` sets a slot ≥ 1.
A slot never set, or set to NULL, samples a 1x1 white texture (§5.14).
`love.shader.sendTexture` keeps no reference to the FH image
(`fhapi/graphics_shader.c:437`), so the image can be collected while a
shader still names it: freeing an image's or canvas's texture clears every
slot that holds it (shared `shader.c` keeps the live shaders in a list for
that). Today GL only sees a stale texture name; with handles a freed one
would reach the backend.

**Dialect gaps** (correction 11; no current shader in CLove, Idolbreakers or
StuckInTheBox has any of them):

- **Uniform initialisers** (`extern float k = 1.0;`): GL 3.3 starts the
  uniform at 1.0; glslang's relaxed mode drops the initialiser with a warning.
  **Decided: refused, not pre-filled.** A translating backend fails the
  shader with `CLOVE_GFX_SHADER_UNSUPPORTED` and a message naming the
  uniform, as shaderxc does for every initialiser (§11). The pre-fill of the
  corrected plan is dropped.
- **Named uniform blocks**: refused the same way (`UNSUPPORTED`, naming the
  block). The only named block a translated shader may have is the
  wrapper's own `CloveBuiltins`; the game's uniforms are loose `extern`s or
  `uniform`s, which glslang gathers into the user block.
- **`gl_FragCoord`**: its y counts from the bottom on the GL screen, from the
  canvas's top row in a GL canvas (canvases are drawn flipped), and from the
  top on Metal everywhere. **Not emulated**: documented in SKILLS.md when
  Metal ships. The translator only reports a shader that reads it
  (`usesFragCoord`); what to do about it is the backend's decision, and
  today the Metal backend does nothing (§18 keeps the question open).
  `clove_gfx_builtins.pad_` (8 bytes at offset 216) is reserved for a
  target height and a flip flag, should emulation ever be needed.
  `render.c`'s dither uses `gl_FragCoord` only as a seed, so its pattern
  differs by a mirror on the Metal screen; goldens compare it within
  tolerance.

**No hand-written MSL, anywhere.** Every shader the Metal backend runs is
GLSL translated by shaderxc: the game's, the built-ins (the 2D default and
plain-colour shaders and the 3D world shader, the same GLSL the GL backend
compiles) and the backend's own (the clear quad of §5.8, the drawable copy
of §5.7). The built-ins are **translated at start-up and cached**, not at
their first draw (shared code makes them as graphics and the 3D renderer
start; the backend makes its own in `init()`): a cold translation and
compile takes about 150 ms per shader on macOS and about 270 ms in the iOS
Simulator. The backend caches
translated MSL (and the libraries made from it) by a hash of the source,
so the same source is never translated twice in a run; phase 2 adds an
on-disk cache (§5.9). The 3D world shader's GLSL in
`scene3d/render_shaders.h` is its only source.

### 5.11 Textures and samplers

- **Formats**: RGBA8, ALPHA8 (samples (1, 1, 1, r): today's 1-channel PNG is a
  white alpha mask), LUMINANCE_ALPHA8 (samples (r, r, r, g)). A 3-channel PNG
  is expanded to RGBA8 with alpha 255 by shared code, which samples exactly as
  GL's RGB8. A backend without swizzle expands ALPHA8 and LUMINANCE_ALPHA8 to
  RGBA8 on upload. Canvases are RGBA8. No sRGB anywhere: colours are in gamma
  space, the Metal layer is `BGRA8Unorm`, not `_sRGB`.
- **A new texture's sampler state is GL's defaults for what CLove leaves
  unset**: LINEAR/LINEAR (every creation site sets these at once), no mips,
  **REPEAT/REPEAT**, no anisotropy, bias 0. Canvases (`canvas.c:41-46`, the
  same on master, ios-port and hidden-window) and a font's first glyph page
  (`font.c:73-74`) set only the filters and sample with GL's default REPEAT;
  canvases have no wrap API. The goldens depend on it: in `shader_hdr` the
  canvas drawn at 1.5x shows REPEAT's bleed on its right and bottom edges
  (pixels (189, 250) and (100, 289) are 27,27,28 and 29,29,29 over a
  background of 32,32,32). Images set CLAMP themselves (below).
- **Sampler state lives on the CPU** in shared code (filter, wrap, anisotropy,
  bias), starts as above, and reaches the backend through `texture_sampler()`.
  `getFilter` and `getWrap` read the CPU copy, never `glGetTexParameter`.
  Today's rules stay, done by shared code before it calls `texture_sampler()`:
  - setting a filter resets wrap to CLAMP (`gltools.c:28-29`): an image
    (which `refresh` gives the default filter and CLAMP, `image.c:305-306`),
    a font page after the first (`font.c:83`) and every page after
    `Font_setFilter`;
  - `love.image.refresh()` resets filter and wrap to the defaults
    (LINEAR/LINEAR, no mips, anisotropy 1; CLAMP).
- **What `getFilter` returns** is what GL reports today, derived on the CPU
  (`gltools.c:135-190`): min and mag as set; mip as set, except on an image
  the backend could not make a texture for (0 x 0, past the largest texture),
  which has no level 0 and reads back mip NONE, as master's "no level 0 yet"
  fallback (`gltools.c:44-47`) made it; LOD bias 0 when mip is NONE or `CAP_LOD_BIAS` is unset
  (ES reports 0 today), else the bias last set; anisotropy clamped to
  [1, `caps.max_anisotropy`], 1 without `CAP_ANISOTROPY`.
- **Mipmaps, GL's rule**: any texture can get a mip chain at any time.
  `texture_mipmaps()` builds the chain from level 0. On a texture created
  without room for one (`desc.mipmaps = false`), the backend first makes
  room **behind the same handle**: Metal creates a new `MTLTexture` with
  every level, copies level 0 into it on the GPU (ordered like
  `texture_write`), generates the levels and frees the old one (deferred);
  the handle, its sampler state and any target drawing into it stay valid.
  `desc.mipmaps = true` only saves that step. Shared code calls
  `texture_mipmaps()`:
  - after every `texture_sampler()` whose mip is not NONE (master rebuilds the
    chain on every such `setFilter`, `gltools.c:86`; `images` sets a mip
    filter right after `newImage`, `images.fh:35`);
  - after every write of level 0 while the CPU copy's mip is not NONE
    (ios-port's fix for re-rasterized vector art; also a glyph page after new
    glyphs, which master leaves stale).
  So a mip filter never samples levels that were not built.
- **LOD bias**: honoured with `CLOVE_GFX_CAP_LOD_BIAS` (desktop GL; Metal
  from macOS/iOS 26, `MTLSamplerDescriptor.lodBias`); ignored otherwise
  (GLES today). Known gap, §18.
- Max texture size and max anisotropy come from `caps`, never from
  `glGetIntegerv` in shared code (`image.c:43`, `font.c`'s page growth).
- **Sampling the bound canvas** (a feedback loop: a draw into a canvas that
  samples that canvas's own texture, in slot 0 or an extra slot): GL leaves
  the result undefined. The Metal backend binds the 1x1 white texture in
  that slot instead and logs it once.
- Goldens: `images`. Mip sampling, anisotropy and a non-zero bias are not
  covered yet: master's mipmapped image draws black, which a separate PR is
  fixing (§13, §18 item 8).

### 5.12 Lines

- Desktop core GL draws only 1-pixel lines: Mesa refuses `glLineWidth` above
  1 in a forward-compatible context, macOS reports a range of 1..1. The
  `line_widths` golden records that.
- The draw carries `line_width`; the GL backend calls `glLineWidth` around
  line draws as `geometry.c` does today.
- `CLOVE_GFX_CAP_WIDE_LINES_AS_TRIANGLES`: shared `geometry.c` builds lines
  wider than 1 from triangles (ios-port's `buildWideLine`, moved out of
  `#ifdef CLOVE_ES`). Set by GL on ES and by Metal on iOS (so iOS looks the
  same on both); not by desktop GL or Metal on macOS, which draw 1 pixel like
  today's desktop. Unifying on triangles everywhere changes pixels: §18.

### 5.13 Capabilities

`clove_gfx_caps` carries names and versions for logs (shared code prints them
where it prints `glGetString` today), limits (max texture size, texture slots,
anisotropy, the screen's actual samples) and flags:

| Flag | GL desktop | GL ES (iOS) | Metal macOS | Metal iOS |
|---|---|---|---|---|
| `WIDE_LINES_AS_TRIANGLES` | – | ✓ | – | ✓ |
| `PRESENT_PACES` | ✓ | – | ✓ | ✓ |
| `LOD_BIAS` | ✓ | – | macOS 26+ | iOS 26+ |
| `ANISOTROPY` | if the extension is there | if the extension is there | ✓ | ✓ |

`max_texture_slots` (at most `CLOVE_GFX_MAX_TEXTURE_SLOTS`, 16, Metal's
sampler limit per stage) is what `love.graphics.getMaxTextureUnits()` reports
from phase 0c on, and `sendTexture`'s limit. Today both use
`GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS` (`shader.c:361`,
`fhapi/graphics_shader.c:434, :447`), a larger number: a script-visible
change (§5.14).

`PRESENT_PACES` is never set in a hidden run (`CLOVE_GFX_WINDOW_HIDDEN`), on
any backend: a hidden GL run swaps with interval 0 and a hidden Metal run
presents nothing, so shared code paces both (§5.7). `screen_samples` is 1 for
a single-sampled screen, never 0 (GL: `max(1, GL_SAMPLES)`).

`set_vsync(0)` on Metal for iOS does nothing: `displaySyncEnabled` exists only
on macOS (Apple's page lists macOS and Mac Catalyst), and presenting on iOS GL
waits for the display too.

### 5.14 Quirks kept for parity, and deliberate changes

Kept bit for bit until Metal is the macOS default (phase 2), then each fixed
on its own, with the goldens re-recorded (§18):

- `screen_coords` is always (0, 0) in `effect()`.
- `position()` is never called: the vertex footer ignores it.
- Shapes ignore the user's shader (the plain-colour shader); a mesh without a
  texture uses it too unless a custom shader is set.
- `love.shader.sendTexture` fills texture units in the order of the calls, not
  by name, and never resets its counter (golden `shader_uniforms`: its second
  shader sends `beta` before `alpha` and draws them swapped).
- **The initial blend state**: `graphics_setDefaultState()` selects ALPHA and
  then calls `glBlendFunc(SRC_ALPHA, ONE_MINUS_SRC_ALPHA)`, so alpha is
  blended with those factors too until the first `setBlendMode`/`reset`, and
  translucent drawing leaves screen alpha below 255 in screenshots. Each
  backend's `init()` reproduces it (§5.9's eighth state). Golden:
  `initial_state`.
- The background colour starts at (0, 0, 0, 0): the screen's alpha is 0 where
  nothing is drawn.
- **Making a canvas binds the screen**: master's `graphics_Canvas_new()`
  ends with `graphics_bindScreen()` (`canvas.c:61`), without the viewport, so
  a canvas made while another is bound redirects the next draws to the
  screen. `target_new()` leaves the binding alone; shared `canvas.c` calls
  `set_target(CLOVE_GFX_SCREEN)` after it and sends no viewport, for parity.
  Dropped in phase 2.

GL calls that change in phase 0b and draw no pixel differently
(`tests/golden/call_stream.sh` shows each; all 25 goldens stay bit-exact):

- `init()` asks for the caps (§5.13): `GL_MAX_TEXTURE_SIZE`,
  `GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS`, the extension count, anisotropy,
  `GL_SAMPLES`, `GL_ALIASED_LINE_WIDTH_RANGE`, `GL_CONTEXT_FLAGS`. Master
  queried the window's framebuffer binding on desktop too; the backend
  knows it is 0 there and asks only on iOS.
- `init()` makes the 1x1 white texture (above, "A draw without a
  texture"), unbinds it so unit 0 holds nothing as on master, and
  `shutdown()` deletes it, so every later GL texture name is one higher
  than master's; a `glGet` of a texture binding (render.c's save and
  restore) reads the higher name.
- A screenshot is the screen's size as shared code last told the backend,
  or the window's where SDL kept the window smaller; master read the window's
  size, or an offscreen screen's. They differ only for an offscreen screen
  in a window SDL kept smaller than asked.
- `CLOVE_GL_DEBUG`: `texture_new` and `buffer_new` take the GL errors pending before them,
  so one left by raw GL is reported there, and the GL limits line comes
  before the modules start.
- The default state (the initial blend quirk, the enables, the pixel
  stores) is sent inside `init()`, before the modules make their shaders
  and quads, instead of after them, and `init()` ends with the screen
  bound. No module's start-up changes that state, so the first frame finds
  the same.
- A canvas is made texture first, then its framebuffer (master: the
  framebuffer first), from zeros instead of a `NULL` upload, with the
  unpack alignment set before the upload (a texture past 4 MiB in bands
  of rows); `target_new()` binds back what was bound before shared code
  binds the screen (one bind more). Freed, its framebuffer goes before its
  texture, and the bound one leaves the screen bound instead of framebuffer
  0. That is the same where the window's own framebuffer is the screen; in
  a hidden offscreen run (every hidden run on Windows) and on iOS 0 is not
  the screen, and master's next draws went where no screenshot saw them.
- The clear colour goes with each clear (`clear()` sends `glClearColor`
  every time) instead of when the background colour is set; every
  `glClear` gets the colour it got on master, GL's initial (0, 0, 0, 0)
  included.
- The scissor is sent again, as the same GL box, after a target change
  and after a resize (Metal needs it per pass; on GL it is the same
  `glScissor` again). A box with a negative size is not sent: GL refused
  it with `GL_INVALID_VALUE` and kept the old one, which is what happens.

And in phase 0c-1 (textures and buffers), with the goldens still bit-exact:

- No texture state is read back from GL: filters, wraps, level 0's size,
  the largest anisotropy and texture size are kept on the CPU or taken
  from `caps()`. What `getFilter()`/`getWrap()` return is what master's
  `glGetTexParameter` calls returned (`tests/fh/test_image_filter_wrap`).
- A new texture sets only the swizzle its format needs (none for RGBA8);
  an image of three channels is uploaded as RGBA8 with an opaque alpha,
  which samples as RGB8 did. One `texture_sampler()` sends a filter or a
  wrap; with a mip filter `texture_mipmaps()` follows it (master built the
  chain before setting the filters: the same texels).
- An image refreshed with data of its size and channels is written in
  place (`glTexSubImage2D`); data of another size or channels, and a vector
  image re-rasterized at a new scale, makes a new texture with a new GL name
  (master re-specified the same texture), made before the old one is freed,
  so a failure keeps the old one. A shader sent the image follows it: its
  texture unit holds the image's shared name record
  (`graphics_TextureRef`), which a new texture updates and a freed image
  zeroes (`tests/fh/test_shader_texture_refresh`).
- `getFilter()`/`getWrap()` bind nothing: master's readback bound the
  texture on unit 0, so a textureless mesh drawn with a custom shader right
  after one sampled that texture (the white texture of the deliberate
  changes below ends that in phase 0c-2).
- A NaN anisotropy leaves the anisotropy as it was: master passed it to GL,
  where it depended on the driver (Mesa stored its largest).

And in phase 0c-2 (shaders and draws), the goldens again bit-exact:

- Every draw is the backend's `draw()`: it binds its one vertex array and
  points the attributes at the draw's buffer itself, so the per-object
  vertex arrays (images', batches', the shapes') and the
  `GL_VERTEX_ARRAY_BINDING` query before each draw are gone.
- No fans and no loops reach GL: a filled circle or rectangle and a fan
  mesh are triangle lists (0, i, i + 1), an outline a strip that repeats
  its first vertex. The image quad's indices are 16-bit (master's were
  bytes). Parity review round 1 measured each pixel-identical.
- A draw's textures are bound by the backend at the draw: unit 0 the
  draw's texture, the white one for a shape; the extra samplers' units in
  slot order.
- `glLineWidth` is set around line draws only (master set it around every
  shape).
- The 2D projection's z row uses -100..100 (§5.3); x and y are untouched.
- A shader is made in the backend's order and a failed one is deleted
  whole; shared code no longer sweeps `glGetError` (the backend checks
  after its own calls under `CLOVE_GL_DEBUG`).

- **Web (`CLOVE_WEB`, WebGL 2): untested, not a gate.** Master's web branch
  of `image.c` uploaded one- and two-channel images as LUMINANCE and
  LUMINANCE_ALPHA; the backend's ALPHA8 and LUMINANCE_ALPHA8 are R8 and RG8
  with swizzles, which WebGL 2 lacks, so the GL backend sets none there and
  such images sample their raw channels. It compiles; whether the web stays
  a target is the owner's to decide.
- A glyph page starts from zeros, an empty glyph uploads nothing, and a
  page with a mip filter builds its chain again before the next draw after
  new glyphs (below).
- Images and canvases draw one shared quad (one vertex array, two static
  buffers) instead of a vertex array and two buffers each. A batch or mesh
  buffer of another size is a new buffer (master re-specified the same
  one), and the batch's vertex array is pointed at it again.

Changed deliberately in phase 0c (each in the CHANGELOG; none is in a golden,
because each depends on what GL happens to have bound or on undefined
behaviour):

- **A draw without a texture** (`draw.texture == NULL`) samples a 1x1 white
  texture. Today a textureless mesh drawn with a custom shader samples
  whatever texture unit 0 last had (`mesh.c:57-61`), which uploads change too
  (`glBindTexture` on the active unit).
- **An extra sampler never sent, or cleared**, samples 1x1 white. Today GL
  samples whatever that unit last had, from any shader (`shader.c:331`
  skips a 0 texture).
- **`sendTexture` past the shader's last extra sampler** is ignored. Today the
  never-reset counter writes past `textureUnits` (`fhapi/graphics_shader.c:437`,
  a heap overflow) until it reaches the unit limit, and then errors.
- **`getMaxTextureUnits()`** reports `caps.max_texture_slots` (§5.13).
- **2D drawing at an eye z from -100 to 0.1** is drawn instead of clipped
  (§5.3).
- **Sends to a sampler through `sendInteger`/`sendBool`** are ignored (GL
  accepts `glUniform1i` on a sampler, which re-points a unit).
- **A struct array's members keep their names in the reflection**
  (`lights[0].c`, `lights[0].k`): only a trailing `[0]` is cut. Today
  `shader.c:199` cuts the first `[0]` wherever it is, so both members are
  listed as `lights`.
- **`love.image.getFilter()` returns the anisotropy** as its third item:
  master grew the array to two items and wrote the third past its end, so
  a script read `null` there.
- **`love.image.setWrap()` with an unknown mode is a script error**: master
  sent an uninitialised value to GL.
- **A glyph page's mipmaps are rebuilt after new glyphs** (§5.11). Today they
  stay as they were when the page was made, so a font drawn with a mip filter
  samples stale levels for the new glyphs.

## 6. The interface: 34 functions

`src/graphics/backend/backend.h` has the exact declarations and their doc
comments; this table is the summary. All are function pointers in
`clove_gfx_backend`, in this order.

| # | Group | Signature | Semantics |
|---|---|---|---|
| 1 | Device | `bool (*init)(const clove_gfx_init_desc *desc, struct SDL_Window **window)` | Creates the window (always one, hidden or not; windowless only in a backend's unit tests) and the context/device, sets the default state (§5.14); false leaves nothing behind (§3). `CLOVE_GFX_WINDOW_SHOW_LATER`: the window is made hidden and shared code shows it with the first frame, never the backend; mutually exclusive with `CLOVE_GFX_WINDOW_HIDDEN` |
| 2 | Device | `void (*shutdown)(void)` | Waits for the GPU, runs the deferred frees, destroys the backend's own objects, the context and the window; the game's objects stay, and one freed after shutdown is destroyed at once, never twice |
| 3 | Device | `void (*caps)(clove_gfx_caps *out)` | Names, limits, flags (§5.13) |
| 4 | Device | `void (*resize)(int width, int height, int pixel_width, int pixel_height)` | The window changed size: resize the screen (hidden FBO, Metal screen texture and drawable size); shared code re-sends viewport and scissor |
| 5 | Device | `void (*set_vsync)(int interval)` | 1 waits for the display at present, 0 does not (ignored on iOS Metal) |
| 6 | Frame | `void (*begin_frame)(void)` | Opens a frame; does not rebind the screen (§5.7) |
| 7 | Frame | `void (*end_frame)(clove_gfx_frame_end how)` | PRESENT or OFFSCREEN; late drawable, copied by a render pass, skipped when there is none (§5.7) |
| 8 | Frame | `bool (*read_pixels)(clove_gfx_target *target, const clove_gfx_rect *rect, unsigned char *rgba)` | RGBA8, top-down, resolved, any target, any time after `init()`, also outside a frame (§5.1) |
| 9 | Frame | `void (*device_projection)(const float projection[16], const clove_gfx_target *target, float out[16])` | The canvas y flip, nothing else (§5.2) |
| 10 | Frame | `void (*finish)(void)` | Submit everything and wait: the iOS app going to the background (§5.7) |
| 11 | Buffers | `clove_gfx_buffer *(*buffer_new)(clove_gfx_buffer_kind kind, clove_gfx_usage usage, size_t size, const void *data)` | data may be NULL |
| 12 | Buffers | `void (*buffer_write)(clove_gfx_buffer *buffer, size_t offset, const void *data, size_t size, uint32_t flags)` | Rename if used this frame or in flight; KEEP or DISCARD; contents kept for the buffer's life (§5.6) |
| 13 | Buffers | `void (*buffer_free)(clove_gfx_buffer *buffer)` | Deferred |
| 14 | Buffers | `void *(*stream_alloc)(clove_gfx_buffer_kind kind, size_t size, clove_gfx_buffer **buffer, size_t *offset)` | Per-frame ring, 256-aligned (§5.6) |
| 15 | Textures | `clove_gfx_texture *(*texture_new)(const clove_gfx_texture_desc *desc)` | Format, mips hint, render target, pixels or zeros; sampler starts REPEAT (§5.11) |
| 16 | Textures | `void (*texture_write)(clove_gfx_texture *texture, const clove_gfx_rect *rect, const void *pixels)` | Ordered like `glTexSubImage2D` (§5.6) |
| 17 | Textures | `void (*texture_mipmaps)(clove_gfx_texture *texture)` | Build the chain from level 0, making room first if needed (§5.11) |
| 18 | Textures | `void (*texture_sampler)(clove_gfx_texture *texture, const clove_gfx_sampler *sampler)` | Filter, wrap, anisotropy, bias (§5.11) |
| 19 | Textures | `void (*texture_free)(clove_gfx_texture *texture)` | Deferred |
| 20 | Targets | `clove_gfx_target *(*target_new)(clove_gfx_texture *color, bool depth)` | A canvas, 1 sample |
| 21 | Targets | `void (*target_free)(clove_gfx_target *target)` | Deferred; does not free the texture |
| 22 | Targets | `void (*set_target)(clove_gfx_target *target)` | A canvas or `CLOVE_GFX_SCREEN`; persists across frames; state kept, shared code re-sends viewport and scissor |
| 23 | Targets | `void (*clear)(uint32_t flags, const float rgba[4], float depth)` | `glClear` semantics: whole target, scissor, mask, no blending, depth only with writes on; quads mid-pass on Metal (§5.8) |
| 24 | State | `void (*viewport)(const clove_gfx_rect *rect)` | Top-left origin |
| 25 | State | `void (*scissor)(const clove_gfx_rect *rect)` | Top-left origin, NULL = off, clipped (§5.1) |
| 26 | State | `void (*blend)(clove_gfx_blend mode)` | §5.9 |
| 27 | State | `void (*color_mask)(bool r, bool g, bool b, bool a)` | §5.9 |
| 28 | State | `void (*depth)(bool test, bool write, clove_gfx_compare compare)` | Ignored on a target without depth; no depth writes with the test off (§5.9) |
| 29 | Shaders | `clove_gfx_shader *(*shader_new)(const clove_gfx_shader_desc *desc, clove_gfx_reflection *reflection, clove_gfx_shader_result *result)` | Compile or translate (initialisers and named blocks refused); reflection; three logs, on success too (§5.10) |
| 30 | Shaders | `void (*shader_free)(clove_gfx_shader *shader)` | Deferred |
| 31 | Shaders | `void (*shader_use)(clove_gfx_shader *shader)` | The shader for the next draws |
| 32 | Shaders | `void (*shader_uniform)(clove_gfx_shader *shader, int index, int first, int count, const void *data)` | `count` elements from element `first`; floats, or int32 for ints and bools; CPU copy along the strides, uploaded when dirty (§5.10) |
| 33 | Shaders | `void (*shader_texture)(clove_gfx_shader *shader, int slot, clove_gfx_texture *texture)` | An extra sampler slot (1..); NULL or unset samples white |
| 34 | Draw | `void (*draw)(const clove_gfx_draw *draw)` | One draw; Metal picks the cached pipeline (no topology in its key) and depth states (§5.9) |

Outside the table, in `backend.c`: `extern const clove_gfx_backend *clove_gfx;`,
`bool clove_gfx_start(const clove_gfx_init_desc *desc, struct SDL_Window **window);`
and `void clove_gfx_stop(void);`. The Metal backend also exports
`int64_t clove_gfx_metal_stat(const char *name)`, its counters (passes,
breaks, texture-write paths, buffer moves, pipelines built), **for tests
only**: it is not part of the function table and not declared in
`backend.h`, and shared code never calls it (§10).

`tests/gfx_backend/check.sh` compiles the header with every warning an error,
compile only, with every compiler it finds: as strict C99 through
`header_c99.c` (`-std=c99 -pedantic-errors -Wall -Wextra -Werror`), which also
fills the table positionally (so the count and order are checked) and pins
the layouts (34 entries, `clove_gfx_builtins` 240 bytes with textureRect @192,
size @208, colour @224, the vertex structs 32 and 36 bytes); as C++11, the
header alone; and as Objective-C with ARC (clang; `-fobjc-runtime=macosx`
off macOS), as the Metal backend's `metal_backend.m` includes it.
`tools/check.sh` runs it, so every CI job does.

**The interface is frozen at the end of phase 0c** (version 1, the
`CLOVE_GFX_INTERFACE_VERSION`). W1 is already building against this draft
(§15); until the freeze, and during phase 1, a worker who needs a change
asks the architect, and the architect changes `backend.h`, this spec and the
GL backend together.

## 7. GL-typed public headers made opaque

Correction 16. After phase 0c no header outside `backend/gl/` mentions a GL
type or constant, and 71 sources stop including GLEW's header through
`graphics.h` and `image.h`.

| Header | GL today | After phase 0c |
|---|---|---|
| `src/include/gl.h` | GLEW / GLES / OpenGLES headers | private to the GL backend, which includes its own GL headers in `gl_backend.c`; `src/include/gl.h` stays only for `src/scene3d/render.c` until W3 moves render.c onto the interface, then goes |
| `src/include/graphics.h` | includes `gl.h`; `drawArray`/`drawBatch` take `GLuint ibo`, `GLenum type/indexType`; `graphics_bindDefaultVao`; dead `graphics_drawArray3d` | includes `backend/backend.h`; one internal draw helper taking CLove enums; VAO and dead declarations gone. ios-port's `graphics_getDefaultFramebuffer`, `graphics_checkGLError`, `graphics_isGLDebug` move into the GL backend |
| `src/include/image.h` | `graphics_WrapMode` = `GL_CLAMP_TO_EDGE`/`GL_REPEAT`; `texID`, `vbo`, `ibo`, `GLuint vao` | wrap values are CLove's (names unchanged); `clove_gfx_texture *texture`, `clove_gfx_buffer *quad` (or one shared quad); the CPU copy of filter and wrap (§5.11) |
| `src/include/canvas.h` | `GLuint fbo`, `rbo` (unused) | `clove_gfx_target *target` |
| `src/include/font.h` | `GLuint *textures` | `clove_gfx_texture **textures`, and each page's CPU filter and wrap |
| `src/include/batch.h` | `graphics_BatchUsage` = `GL_STATIC/DYNAMIC/STREAM_DRAW`; `GLuint vbo`, `vao` | usage values are CLove's (names unchanged); `clove_gfx_buffer *buffer` |
| `src/include/mesh.h` | `graphics_MeshDrawMode` = `GL_TRIANGLE_FAN/STRIP/TRIANGLES/POINTS`; `GLuint vbo`, `ibo` | modes are CLove's (names unchanged); buffers; the fan is converted on `setIndices` |
| `src/include/shader.h` | `GLenum type`, `GLint location`, `GLuint boundTexture`, the built-in locations, `GLuint program`; `send*` take `GLint`/`GLfloat`; `compileAndAttachShader*(GLenum)` | `clove_gfx_uniform_type type`, `int index`, `clove_gfx_texture *boundTexture` (cleared when that texture is freed, §5.10), `clove_gfx_shader *shader`; `send*` take `int`/`float` and an element offset; the compile helpers go into the GL backend |
| `src/include/gltools.h` | `GLuint texID` | the filter types stay shared; the GL part is section 7 of `backend/gl/gl_backend.c`; `gltools.c` keeps the CPU copies of what master's `glGetTexParameter` calls returned and sends them with `texture_sampler()` (phase 0c-1) |
| `src/include/list_shaders.h` | `GLchar` arrays, `#version 330 core` | the GL dialect's header and footer (and the ES preamble) move into section 9 of `src/graphics/backend/gl/gl_backend.c`, the one-file GL backend; the default bodies went with them; the header is gone since phase 0c-2 |
| `src/include/offscreen.h` (CLOVE_HIDDEN, #65) | `GLuint` | gone in phase 0b: the offscreen screen and its probe are section 4 of `backend/gl/gl_backend.c` |

Sources that use GL types outside `src/graphics/` and change with them:
`src/fhapi/graphics_shader.c` (6 `glGetUniformLocation`, `GL_*` uniform
types), `src/luaapi/graphics_shader.c` (GL types, `texID`),
`src/fhapi/graphics_mesh.c` and `src/luaapi/graphics_mesh.c` (mesh draw modes,
names unchanged), `src/scene3d/render.c` (includes the GL backend's `gl.h`
directly until W3 moves it), `src/fh_mainactivity.c` (ios-port's `glFinish`,
§8). `vertex.h` has no GL; `graphics_Vertex3d` becomes `clove_gfx_vertex_3d`'s
twin for render.c.

## 8. ios-port's CLOVE_ES and CLOVE_IOS sites

Correction 17's note: ios-port has about 31 `CLOVE_ES`/`CLOVE_IOS` sites in
`graphics.c` alone, mostly platform glue. Rule: **`CLOVE_ES` appears only in
`backend/gl/`**, and in `utils.h`, which defines it; `CLOVE_IOS`/`CLOVE_MOBILE`
stay in shared code where they are platform behaviour. Line numbers are
ios-port's (cd9a8d35).

| Site (ios-port) | What it does | Goes to |
|---|---|---|
| `graphics.c:27` CoreFoundation include | for `ios_highRefreshAllowed` | shared `graphics.c` (pacing) |
| `graphics.c:40-44` `CLOVE_WINDOW_MSAA`, `CLOVE_IOS_MSAA` | samples asked for the screen | shared: fills `init_desc.msaa_samples`; the backend clamps to what the device takes (Metal: never 2 in the Simulator, §10) |
| `graphics.c:64` `nextSwapNS` | pacing state | shared pacing |
| `graphics.c:145-160` `printGLLimits`, refresh print | GL debug output | GL limits: `backend/gl/gl_backend.c` (section 3); refresh line: shared |
| `graphics.c:172` `#ifndef CLOVE_ES` around GLEW | GLEW only on desktop | `backend/gl/gl_backend.c` (section 3) |
| `graphics.c:189` UIKit framebuffer and resolve FBO properties | the screen is SDL's FBO on iOS | `backend/gl/gl_backend.c` (section 4): the GL backend's `CLOVE_GFX_SCREEN` |
| `graphics.c:252` ES 3.0 context attributes | `SDL_GL_SetAttribute` | `backend/gl/gl_backend.c` (section 3) |
| `graphics.c:308-330` full screen, borderless, high density, `CLOVE_IOS_LOW_DPI` | window flags | shared: fills `init_desc.flags`; the backend applies them |
| `graphics.c:339` no `SDL_SetWindowPosition` | window | shared |
| `graphics.c:384` size in pixels before init | window | shared |
| `graphics.c:426-490` `ios_highRefreshAllowed`, `ios_refreshRate`, `ios_pace` | CPU vsync | shared pacing, used when `!CAP_PRESENT_PACES` (§5.7) |
| `graphics.c:503` skip the per-draw VAO query on ES | draw path | gone: the backend binds its own vertex array at every draw (section 9) |
| `graphics.c:584, :765, :786, :851, :882, :1060, :1080` | desktop size in pixels, setWindowSize, setMode, sizes in pixels, fullscreen, DPI, safe area | shared (`graphics.c`, window) |
| `graphics.c:728` `CLOVE_MOBILE` icon | window | shared |
| `graphics.c:1128-1144` resolve before `glReadPixels` on ES | readback | `backend/gl/gl_backend.c` (section 5) `read_pixels` |
| `graphics_checkGLError`/`graphics_isGLDebug` (`CLOVE_GL_DEBUG`), their calls in `font.c`, `image.c`, `canvas.c`, `shader.c` | GL error checks | `backend/gl/gl_backend.c` (`gl_check`, after its own calls); shared code's sweep is gone since phase 0c-2 |
| `graphics.h` `GRAPHICS_2D_Z_NEAR/FAR` | 2D depth range | `CLOVE_GFX_2D_Z_NEAR/FAR` in `backend.h`, near now -100 (§5.3) |
| `canvas.c:95, :101` | z constants; canvas VAO | constants shared; the VAO is the GL backend's |
| `gltools.c:21` anisotropy via `glGetStringi` | ES extension check | `backend/gl/gl_backend.c` (section 3, `caps.flags`) |
| `gltools.c:50` level-0 size passed in on ES | ES 3.0 cannot query it | gone: the backend's texture handle knows its size |
| `gltools.c:140, :195, :199` no LOD bias on ES | sampler | `backend/gl/gl_backend.c` (section 7); `CAP_LOD_BIAS` unset on ES |
| `geometry.c:109, :242` `buildWideLine` | wide lines on ES | shared `geometry.c`, under `CAP_WIDE_LINES_AS_TRIANGLES` (§5.12) |
| `shader.c:62` int-to-float hint on an ES compile error | compile log | `backend/gl/gl_backend.c` (section 9) |
| `gl.h:31` OpenGLES headers | headers | `backend/gl/gl.h` |
| `list_shaders.h:13` ES preamble, `gl_PointSize` | dialect | `backend/gl/gl_shader_source.h` |
| `fh_mainactivity.c:194-200` `glFinish()` under `#ifdef CLOVE_ES` when the app enters the background | drain the GPU before iOS takes it | shared `fh_mainactivity.c`: `clove_gfx->finish()` under `CLOVE_ES`, as master's (§5.7); no GL there |
| `error_screen.c:63, :161, :260, :299` `CLOVE_MOBILE` | error screen | shared, unchanged (no GL) |
| `utils.h` `CLOVE_IOS`/`CLOVE_ES` | platform detection | unchanged |

ios-port's other graphics changes are shared code and stay so: the
mat2-vs-vec4 choice in `fhapi/graphics_shader.c` (by the reflected type),
mipmaps rebuilt after vector re-rasterization (`texture_mipmaps`), no
per-draw re-upload of the image quad, glyph pages growing to fit big glyphs
(with `caps.max_texture_size`).

## 9. CLOVE_HIDDEN and screenshots

CLOVE_HIDDEN (`claude/hidden-window`, on master since PR #65, 7abf282f)
added `graphics_setHidden(hidden, offscreen)`, `graphics_bindScreen`,
`graphics_presentHidden` and `offscreen.c`. A hidden run always has a window
(hidden runs keep starting SDL's video; §3), created with
`SDL_WINDOW_HIDDEN` and never shown, with `SDL_HINT_MAC_BACKGROUND_APP`
set before SDL starts. It draws into the window's own framebuffer when that
keeps what is drawn (checked at start by clearing it to two colours and
reading them back: macOS and Mesa keep it), and otherwise, always on Windows
and with `CLOVE_HIDDEN=offscreen`, into an offscreen FBO as deep in samples
as the window's. In the backend world:

- `graphics_setHidden()` stays shared (the SDL hints before SDL starts, the
  focus answer). It sets `CLOVE_GFX_WINDOW_HIDDEN` in `init_desc.flags`, and
  `CLOVE_GFX_WINDOW_OFFSCREEN` for `CLOVE_HIDDEN=offscreen`.
- `graphics_bindScreen()` becomes `set_target(CLOVE_GFX_SCREEN)`. "The screen"
  is the backend's business: FBO 0 (also a hidden window's own), SDL's UIKit
  FBO, the hidden offscreen FBO (GL: `offscreen.c` and the probe that picks
  it are section 4 of `backend/gl/gl_backend.c` since phase 0b), or Metal's
  screen texture.
- The GL backend treats the hidden offscreen FBO with **screen** conventions
  (scissor flipped, projection not, rows flipped on readback).
- `graphics_presentHidden()`'s swap with the interval at 0 becomes
  `end_frame(OFFSCREEN)`; its CPU wait stays in shared `graphics.c` (§5.7).
- **Metal in a hidden run**: a hidden SDL window with `SDL_WINDOW_METAL`
  (and `SDL_WINDOW_HIDDEN`), but no `SDL_Metal_CreateView` and no
  `CAMetalLayer`: the same shape as the GL path, so `init()` always returns a
  window and shared code (sizes, DPI, safe area, events, focus) needs no
  hidden case. `end_frame(OFFSCREEN)` commits without a drawable;
  `read_pixels` reads the screen texture. Screenshots (`CLOVE_SCREENSHOT`,
  `CLOVE_ERROR_SCREENSHOT`) are the same bytes as in a window.
- `graphics_captureScreenshot()` reads the screen whatever canvas is bound
  (master since #65): `read_pixels(CLOVE_GFX_SCREEN, ...)`.
- The golden harness pins `CLOVE_HIDDEN=0` (§13).

## 10. Metal backend (W1, being built)

W1 is the Metal session, building the backend now on `claude/metal-backend`
against this draft header (§15). Everything above binds it. Additionally:

- **One file** (the owner's decision, §1 decision 9):
  `src/graphics/backend/metal/metal_backend.m`, Objective-C with ARC, the
  only file in `backend/metal/`, kept **under 5,000 lines** (4,461 at
  ff56e359). No headers of its own (no shared MSL header) and no MSL at all:
  shaderxc translates every shader, the built-ins and the backend's own
  included (§5.10). Objective-C appears nowhere else in the engine. Its
  tests are `tests/gfx_metal/` and its build `cmake/gfx_metal.cmake`,
  separate files. Past about 4,800 lines the owner decides whether to split
  or trim it (§1 decision 9).
- **Translation and caches**: `shader_new` translates with shaderxc and
  compiles with `newLibraryWithSource`; translated MSL and the libraries are
  cached by a hash of the source. A shader is translated and compiled when
  it is made (`shader_new`), never at its first draw, and the built-ins are
  made **early, at start-up**: the backend's own in `init()`, the others
  when shared code makes them as graphics (and the 3D renderer) start. A
  cold one costs about 150 ms on macOS and about 270 ms in the iOS
  Simulator. Phase 2 adds an on-disk cache and an asynchronous pipeline
  pre-build (§5.9, §15).
- **Autorelease pools**: CLove's frame runs from plain C with no enclosing
  pool, and `[queue commandBuffer]`, `[layer nextDrawable]` and pass
  descriptors are autoreleased, so without a pool drawables are never
  released and `nextDrawable` stalls (Apple's Metal Best Practices Guide,
  "Drawables"). **Every function in `clove_gfx_metal` wraps its body in
  `@autoreleasepool`**, as LÖVE does for every graphics entry point
  (`metal/Graphics.mm:309, 433, 553, 578, 841, 1710`).
- **Device and window**: `MTLCreateSystemDefaultDevice()`; SDL window with
  `SDL_WINDOW_METAL`; `SDL_Metal_CreateView` and `SDL_Metal_GetLayer` (vendored
  `SDL_metal.h:75, :103`), except in a hidden run (§9). Layer: `BGRA8Unorm`,
  `framebufferOnly = YES` (the screen is our own texture; the drawable is
  only ever a render-pass attachment, §5.7), `displaySyncEnabled` from
  `set_vsync` (macOS only), `drawableSize` from `resize`.
- **Which GPUs**: decide by **Apple's Metal feature set tables for the
  features this backend uses** (runtime MSL compile, swizzle or CPU expansion,
  MSAA 4x, the formats above), not by SDL_GPU's Mac2 rule (correction 17).
  Where an alternative exists, use it instead of failing (swizzle → expand to
  RGBA8). Fail `init()` (→ GL) only for a missing essential.
- **The screen**: an offscreen MSAA texture (the samples asked for, 4 on
  desktop) plus a resolve texture, both `BGRA8Unorm`, and a `Depth32Float`
  depth texture; the MSAA and depth textures in **private** storage.
  Canvases: `RGBA8Unorm`, 1 sample, no depth.
- **Samples**: `init()` clamps the screen's sample count to one the device
  accepts (`supportsTextureSampleCount:`), never 2 in the iOS Simulator
  (Apple's "Developing Metal apps that run in Simulator"; ios-port's
  `CLOVE_IOS_MSAA` accepts any count from 0 to 16), and reports it in
  `caps.screen_samples`.
- **Simulator limits** (same page), all inside the rules above: constant
  buffers of at most 64 KB (a bigger user block is refused, §5.10) and at
  most 14 per pipeline (CLove binds 2); constant-buffer offsets aligned to
  256 (`CLOVE_GFX_RING_ALIGNMENT`; iOS devices need 4); depth, stencil and
  MSAA textures in private storage; no sample count of 2.
- **Command buffers** (correction 6): per frame, an **upload command buffer**
  enqueued before the render command buffer. A texture write takes the
  cheapest of §5.6's four paths that keeps GL's order: in place when nothing
  on the GPU uses the texture; an idle spare backing for a whole write to a
  busy texture; the upload command buffer, with a blit encoder and no
  render-pass break, for a region this frame has not used, that is neither
  sampled nor drawn into as a target (a new texture's data, glyphs added
  to a page before its first draw this frame, mip builds and the
  re-allocation behind `texture_mipmaps`, §5.11), unless a clear of that
  canvas is still pending; and only last, for a region **already used this
  frame**, a pass break: end the render encoder, blit in the render command
  buffer and resume with load action LOAD (as LÖVE's `useBlitEncoder`).
  Buffer writes need neither command buffer: they rename into the ring or
  dedicated storage with a memcpy (§5.6).
- **The sync rule**: a command buffer runs only after every command buffer
  enqueued ahead of it in the same queue has started (Apple,
  `MTLCommandBuffer.commit`), and `enqueue` reserves that place. So the
  upload command buffer is always committed before its render command
  buffer (`end_frame` too), and **every point that waits for the GPU**
  (`read_pixels`, `finish`, `shutdown`) **commits the open upload command
  buffer first, then the render command buffer, then waits**; afterwards it
  opens a new pair, the new upload command buffer enqueued before the new
  render one, and later writes go to the new upload buffer. Waiting on the
  render command buffer while its upload buffer is enqueued but not
  committed never returns (a hung screenshot).
- **Pass breaks** happen on `set_target` to another target, on a texture
  write-after-use, on `read_pixels`, at `finish` and at `end_frame`. Never for
  a clear.
- **MSAA across pass breaks**: the frame comes back to the screen many times
  (Idolbreakers switches between canvases and the screen often). Every
  screen pass that is not the last one stores its MSAA colour (and depth
  while 3D is in use) with `MTLStoreActionStore`; only the frame's last
  screen pass, and a pass ended by `read_pixels` or `finish`, uses
  `StoreAndMultisampleResolve`. A resolve-only store would discard the
  samples, and the next screen pass, loading them, would lose what was drawn
  (LÖVE stores at intermediate breaks, `metal/Graphics.mm:742-767`, and
  resolves at the end, `:694`).
- **Caches** (§5.9) and **frames in flight** (§5.7) as specified.
- **Hidden mode** (correction 7): a hidden window, no `CAMetalLayer`, decided
  in §9. Nothing is ever shown and nothing takes the focus.
- **Testing rule**: no agent runs a windowed CLove on the owner's Mac. Every
  Metal test runs with `CLOVE_HIDDEN=1` (or windowless, in
  `tests/gfx_metal`) and `MTL_DEBUG_LAYER=1`. **Never Metal shader
  validation in the iOS Simulator.**
- **Where Metal runs: in CI.** GitHub's `macos-15`, `macos-26` and
  `macos-15-intel` runners render Metal offscreen, so the Metal goldens can
  run in CI (W1's `.github/workflows/metal.yml`). The day-1 probe this
  section asked for is answered, and the owner need not be asked about
  Metal runs on the Mac (§18 item 9).
- **`tests/gfx_cases/spike/`** (moved from `tests/gfx_metal/spike/` when the
  cases became shared, #71): the spike's scene is expressed as `static
  const` data tables, which the native gate accepts as they are.
- **`clove_gfx_metal_stat(name)`**: exported for tests only (passes, breaks,
  texture-write paths, buffer moves, pipelines built). Documented as
  test-only in `metal_backend.m`; not part of the function table, not in
  `backend.h`, never called by shared code (§6).
- **Budget**: one file under 5,000 lines, the owner deciding past about
  4,800 (§1 decision 9). It is 4,461 lines at ff56e359, above the earlier
  estimate of 3.0-3.8k (correction 12 said 3-4k lines; LÖVE's `metal/*.mm`
  is about 4,750).

## 11. Shader translator (W2, done)

W2 is **done**: the Metal session wrote the translator, and it is on master
as `src/graphics/shaderxc/` (d713aa1d, PR #64), with its build
`cmake/shaderxc.cmake` and the 7 lines in `tools/check.sh` that turn it on
and build and run `tests/shaderxc`. It was written against an earlier copy
of this spec. What it does, checked in the code:

- **API** (C, `shaderxc.h`, over glslang's and SPIRV-Cross's C APIs; the two
  libraries are C++17): `shaderxc_translateLove` (LOVE-style bodies, wrapped
  in its `#version 330 core` variant of `list_shaders.h` with the built-ins
  in the explicit std140 block `CloveBuiltins`, 240 bytes) and
  `shaderxc_translate` (complete GLSL 3.30 pairs: the 3D world shader). The
  result: MSL per stage,
  SPIR-V, the built-in and user block sizes, uniforms sorted by name (offset,
  size, base type, components, columns, array size, array and matrix
  strides, the built-in flag), samplers by slot, `usesFragCoord`, and the
  warnings of a successful compile. `shaderxc_pack` writes send values into
  a CPU copy of a block along the strides it takes from the reflection; its
  `count` is in scalar values (floats), not in elements as
  `shader_uniform()`'s is (§5.10).
- **glslang**: Vulkan relaxed rules with `AUTO_MAP_BINDINGS |
  AUTO_MAP_LOCATIONS`; the default uniform block named `CloveUser` at set 0,
  binding 0 (`glslang_shader_set_default_uniform_block_set_and_binding`);
  **both stages added to one program, linked, then
  `glslang_program_map_io`**, then SPIR-V per stage
  (`shaderxc.c:204-260`). Linking merges the two stages' default blocks into
  one with the same offsets in both (glslang `mergeGlobalUniformBlocks`); two
  stages compiled apart would each get their own offsets.
- **SPIRV-Cross**: MSL 2.1 for macOS or iOS; the depth fix-up
  (`FIXUP_DEPTH_CONVENTION`, which the Metal backend sets for every shader,
  §5.3), a y flip and `[[point_size]]` as options; each block mapped to its
  `[[buffer(n)]]` in both stages and each sampler to its slot (§5.10's
  table).
- **Refusals** (`SHADERXC_UNSUPPORTED`, naming what it refuses): a uniform
  with an initialiser (every one: decided, §5.10) and any named uniform
  block other than `CloveBuiltins` (the user block, `CloveUser`, is the one
  glslang makes from the loose uniforms).
- **`usesFragCoord`**: reported, nothing more. Whether to flip is the
  backend's decision (§5.10).
- **Tests**: `tests/shaderxc` (the built-ins, `effects.fh`'s shaders, every
  shape `love.shader.send` takes, uniforms in both stages, a uniform array
  through `shaderxc_pack`, a 3D-style pair with `atlas`, text built at run
  time, iOS output, four refusals). On a Mac with a Metal device it also
  compiles every result with `newLibraryWithSource`
  (`tests/shaderxc/metal_compile.m`), and reports when there is none.
  `tools/check.sh` builds and runs it on every OS, so the macOS CI jobs
  compile the MSL: their runners have a Metal device (§10).
- **Licences**: `licenses/glslang` (in full, with its GPL-3-with-Bison-
  exception text) and `licenses/SPIRV-Cross` (correction 17).

What is left, and who does it:

- **Phase 0c**: `LOVE_2D_Z` from 50.05 to `CLOVE_GFX_2D_Z` (0.1), taking
  the constants from `backend.h` (§5.3). shaderxc is W1's now (§14), so the
  architect asks W1 for it, in time for phase 0c.
- **Phase 0c (architect)**: a test that runs every corpus shader through
  both the GL backend (under Xvfb, in Docker) and shaderxc and compares the
  reflections: names, types (uint read as bool), array lengths, sampler
  slots, and which names GL drops as inactive (§5.10). On Linux, no window.
- **W1**: turning a `shaderxc_Result` into `clove_gfx_reflection` (uint →
  BOOL, the strides, offset -1 for BUILTIN members, the user block size
  rounded up to 16), the MSL and library cache, the built-ins translated at
  start-up, the 64 KB refusal, and every Metal compile running under
  `MTL_DEBUG_LAYER=1` in the Metal goldens (never shader validation in the
  Simulator, §10).

## 12. 3D (W3)

- **Until W3 moves it** (phase 0b-c and early phase 1), render.c keeps its raw
  GL and its own `glGet*` save and restore. So the phase 0 GL backend filters
  no redundant GL calls and caches no GL state of its own: what render.c puts
  back is what the backend expects. If the GL backend ever caches, it must
  first expose an invalidate call that render.c makes after `view_end`.
- `src/scene3d/render.c` moves onto the interface: textures, the one static
  VBO per library (`CLOVE_GFX_LAYOUT_3D`, non-indexed draws), `depth(true,
  true, LEQUAL)`, `clear(CLOVE_GFX_CLEAR_DEPTH, ..., 1.0)` at `view_begin` and
  for `LAYER_TOOL`, the world shader as `CLOVE_GFX_SHADER_GLSL_330` with
  `main_sampler = "atlas"`, uniforms through reflection. Its `glGet*` save and
  restore goes: shared code's CPU state is restored instead.
- The GLSL moves to `src/scene3d/render_shaders.h`, its only source; on
  Metal it goes through shaderxc like every other shader, with the depth
  fix-up that makes its self-built `gl_Position` right (§5.3), and it is
  created at start-up with the other built-ins, not at the first 3D draw
  (§5.10). There is no hand-written MSL version of it and no hand-off of
  one between W1 and W3.
- **Bit-exact on GL** (`3d_world` golden). On Metal, `3d_world` within
  tolerance once W1's backend draws (phase 1's end, or phase 2).
- **W3 is the first user of several GL-backend paths**: `depth()`,
  `clear(DEPTH)`, the `GLSL_330` kind, `LAYOUT_3D`, non-indexed draws and
  `main_sampler`. render.c stays on raw GL through phase 0b-c, so no golden
  reaches them before W3. So **phase 0c adds `tests/gfx_backend/gl_paths`**
  (architect): a depth-tested, non-indexed `LAYOUT_3D` draw through a
  `GLSL_330` shader with `main_sampler = "atlas"` and a user `mat3`, `vec3[4]`
  and `bool`, a mid-pass `clear(DEPTH)`, then `read_pixels`, compared with
  expected bytes, under Xvfb in Docker like the goldens. And the backend/gl
  files stay the architect's in phase 1: W3's bug reports against them are
  answered within a working day.
- 3D runs on iOS too since #79 (OpenGL ES 3.0): render.c's shaders get
  `#version 300 es` and highp in both stages under `CLOVE_ES`. Until W3
  render.c keeps that rewrite of its own. At W3 the GL backend's ES path
  compiles a `GLSL_330` shader the same way (the version line rewritten,
  the highp preamble in both stages) instead of refusing it as
  `UNSUPPORTED` (`backend.h`'s shader result), and the shared cases'
  `GLSL_330` cases then run on ES too.

## 13. Golden images

`tests/golden/` (README there):

- 25 FH scenes, one frame each, 400 x 300, photographed at frame 4 (so every
  per-frame-in-flight buffer is being reused): `blend_modes`, `canvas`,
  `scissor_screen`, `scissor_canvas`, `clear_scissor`, `color_mask`, `fonts`,
  `batch`, `buffer_lifetime`, `mesh`, `shapes`, `shader_hdr`,
  `shader_uniforms`, `line_widths`, `images`, `initial_state`,
  `transforms_z`, `ui_particles`, `error_screen`, `mip_filters`,
  `canvas_at_end`, `load_canvas`, `canvas_new_binds_screen`,
  `scissor_negative`, and `3d_world` (CLOVE_3D=ON).
- `run_golden.sh` builds (or takes `--clove`) and runs each scene on **Linux,
  under Xvfb, with Mesa llvmpipe**. Off Linux it re-runs itself in Docker
  (`clove-ci-u24`), so no window opens on a Mac. `CLOVE_HIDDEN=0` is pinned:
  the expected pictures were drawn in a window, and a hidden run may draw
  into another framebuffer, where an odd edge pixel may fall the other way.
  Comparison by `compare.c` (C; the image has no python3). An `error_*`
  scene is photographed by the error screen itself (`CLOVE_ERROR_SCREENSHOT`,
  without `CLOVE_NO_ERROR_SCREEN`), and its engine's error exit is expected.
- **Bit-exact mode** (default): phase 0b-c must keep every picture
  identical. A golden that changes during phase 0 is a bug until shown
  otherwise. If a conversion turns out not to be bit-exact on llvmpipe (not
  expected: the same triangles in the same order), the architect shows the
  difference images to the owner before re-recording anything.
- **Tolerance mode** (`--tolerance C:P`) for Metal. W1 proposes the numbers
  from the first Metal runs (MSAA patterns, text antialiasing and lines
  differ), the architect fixes them in this section, and every scene also gets
  a side-by-side review once. The Metal run (macOS, `CLOVE_HIDDEN=1`,
  `CLOVE_GFX=metal`, `MTL_DEBUG_LAYER=1`) is W1's
  `tests/gfx_metal/run_golden_metal.sh`, and it can run in CI: the
  `macos-15`, `macos-26` and `macos-15-intel` runners render Metal offscreen
  (§10). `run_golden.sh` itself never runs clove outside Linux.
- **Exit status**: 0 all matched, 1 a scene failed, 2 a setup error, 3 a scene
  failed **and** the renderer differs from `expected/RENDERER.txt`. The CI
  job turns 3 into a warning, with the pictures and differences kept as an
  artifact, so a Mesa update in `ubuntu:24.04` does not turn unrelated PRs
  red; the set is then re-recorded after a look.
- Recorded on Mesa 25.2.8 llvmpipe (LLVM 20), aarch64
  (`expected/RENDERER.txt`): the first 15 from master 38b64791, the other 5
  on 04bb54c2 (no engine change for Linux in between: the first 15 are still
  identical there); `error_screen` again on 0f1ac85c (below). The CI job
  runs on `ubuntu-24.04-arm` in an `ubuntu:24.04` container with the image's
  packages, so it matches.
- **Unchanged by CLOVE_HIDDEN** (master 7abf282f, PR #65): all 20 identical,
  twice with `--3d` and once in a 2D-only build. Nothing to re-record: the
  harness pins `CLOVE_HIDDEN=0`, so the scenes still draw in a window (to
  FBO 0, which `graphics_bindScreen()` binds as before), and the change #65
  makes to what a windowed run photographs, `captureScreenshot()` reading
  the screen while a canvas is bound, is in no scene yet (below).
- **`error_screen` re-recorded on 0f1ac85c** (PR #63, the FH re-sync): FH
  now reports an error at the failing instruction's own place
  (`fh_get_addr_src_loc()`, FH #34; it took the instruction before's), so
  the scene's message reads `main.fh:21:9` (the `error(` call) instead of
  `main.fh:21:15` (its string argument), and the shorter line wraps
  differently. The other 19 are identical, twice with `--3d` and once
  2D-only, before and after.
- **Added before phase 0b** (recorded on 2b20bfaa; the 20 earlier pictures
  unchanged, so no re-record was needed after #70 and #71):
  - `mip_filters`: a checker squeezed 8:1 drawn with linear mips at LOD
    bias 0 and 1.5, 16x anisotropic, and with nearest mips;
  - `canvas_at_end`: `love_draw` ends with a canvas bound. The screenshot
    reads the screen (since #65), and the next frame's engine clear clears
    the bound canvas;
  - `load_canvas`: drawing in `love_load`, before the first frame (the lazy
    `begin_frame()` of §5.7 must cover it);
  - `canvas_new_binds_screen`: §5.14's kept quirk, a canvas made while
    another is bound;
  - `scissor_negative`: a box of negative size keeps the previous one
    (backend.h `scissor`).
- **Not covered, on purpose**: the deliberate changes of §5.14 depend on
  what GL happens to have bound, or on undefined behaviour: no golden.
- **The baseline phase 0b-c must keep**: the 25 pictures on 2b20bfaa. The
  mipmap fix (#67) re-recorded `images` (its checker went from black to
  grey); ios-port (#70) and the GL backend (#71) changed no picture, so the
  planned pre-0b re-record was not needed.
- Determinism: the first 15 recorded once and compared twice more (plus a
  separate 2D-only build); the next 5 recorded once, then compared in a
  fresh build in another folder; then the whole set twice more with
  `--3d`. The 5 added before phase 0b: recorded once each, then the whole
  set compared once 2D-only and twice with `--3d`. Identical, every scene,
  every run.

## 14. File ownership

One owner per file per phase; no file is owned twice within a phase. A worker
who needs a change in a file they do not own asks its owner. Files nobody
owns in a phase (the rest of the tree) are not edited in that phase.

**W1 — the Metal session, to phase 2** (on master since #80; it worked
alongside the architect's pre-0b and phase 0b-c):

| Files |
|---|
| `src/graphics/backend/metal/metal_backend.m`, the only file in `backend/metal/` (§1 decision 9) |
| `cmake/gfx_metal.cmake` |
| `tests/gfx_metal/**` (the spike and the Metal golden runner included) |
| `.github/workflows/metal.yml` |
| `src/graphics/shaderxc/**`, `cmake/shaderxc.cmake`, `tests/shaderxc/**`: W1 wrote them (W2, #64) and is their only user; the architect asks W1 for phase 0c's changes there (the 2D z, `backend.h`'s constants; §11) |

Lines W1 needs in an architect-owned file (the include of
`cmake/gfx_metal.cmake` in `CMakeLists.txt`, a step in `tools/check.sh` or
`check.yml`, the spike directory's exemption in `tools/check_native.py`'s
`owned()` should it be needed (§10), its lines in `CHANGELOG.md` and
`CLAUDE.md`) go through the architect, by the rule above: W1 asks, the
architect edits.

**Phase 0b-c — architect** (after ios-port and CLOVE_HIDDEN are on master):

| Files |
|---|
| `src/graphics/*.c` (all shared graphics code) |
| `src/graphics/backend/backend.h`, `src/graphics/backend/backend.c` |
| `src/graphics/backend/gl/**` |
| `src/include/{graphics,image,canvas,font,batch,mesh,shader,gltools,gl,vertex,geometry}.h` (`list_shaders.h`, `offscreen.h` and `backend/gl/gl_bridge.h` are gone) |
| `src/fhapi/graphics_shader.c`, `src/fhapi/graphics_mesh.c`, `src/luaapi/graphics_shader.c`, `src/luaapi/graphics_mesh.c`, `src/luaapi/graphics.c` (the camera defaults) |
| `src/scene3d/render.c` (its include lines only) |
| `src/error/error_screen.c`, `src/ui/ui.c`, `src/fh_mainactivity.c`, `src/lua_mainactivity.c` (only where they call graphics internals that change) |
| `CMakeLists.txt` (the Metal guard of §4 included; it creates neither `cmake/gfx_metal.cmake` nor `cmake/shaderxc.cmake`) |
| `tests/golden/**`, `tests/gfx_backend/**`, `tools/check.sh`, `tools/check_native.py` |
| `docs/GRAPHICS_BACKEND.md`, `CLAUDE.md`, `CHANGELOG.md`, `.github/workflows/check.yml` |

**Phase 1** (in parallel; the interface is frozen):

| Owner | Files |
|---|---|
| **W1 Metal** (the Metal session) | as above, unchanged |
| **W3 3D** | `src/scene3d/render.c`; `src/scene3d/render_shaders.h` (new); `tests/golden/scenes/3d_*.fh`; `tests/golden/expected/3d_*.png` |
| **Architect** | everything phase 0b-c owned that is not listed above for a worker: `backend.h`, `backend.c`, `backend/gl/**`, shared graphics, `CMakeLists.txt`, this spec, the rest of `tests/golden/**`, `tests/gfx_backend/**`, `tools/check_native.py`, `CHANGELOG.md`, `CLAUDE.md`, `.github/workflows/check.yml` |

W1 does not edit `tests/golden/run_golden.sh`: the Metal run is
`tests/gfx_metal/run_golden_metal.sh` (W1's), which renders the shared scenes
on macOS, hidden, and compares them with `tests/golden/compare.c` within the
tolerance. The scenes and `compare.c` stay the architect's (the `3d_*` ones
W3's).

## 15. Phases, done criteria and effort

| Phase | Who | Done when | PRs |
|---|---|---|---|
| 0a | Architect | This spec, `backend.h` draft compiling as C99, C++11 and Objective-C, goldens recorded, CI job | 1 (branch `claude/gfx-backend-spec`) |
| W2 | The Metal session | The translator, on master before 0b (PR #64) | **done** |
| W1, early | The Metal session, on `claude/metal-backend` | **Under way.** Started before phase 0b, in parallel with pre-0b and phase 0b-c: `metal_backend.m` and `tests/gfx_metal` against this draft `backend.h`, tested through the backend's own test driver (windowless or hidden; CI's macOS runners can run Metal, §10). Interface changes go through the architect until the freeze (§6). Its done criterion is phase 1's | (phase 1's) |
| pre-0b | Owner, then architect | CLOVE_HIDDEN is merged (PR #65). The owner merges ios-port and the separate PR fixing the mipmaps and the `love.image.refresh` crash (§18 items 7 and 8); the architect re-records the goldens on the new master, adds the deferred cases (§13), and the owner reviews the changed pictures | – |
| 0b | Architect | `backend.c` registry and GL device, frame, targets and state behind the interface; `graphics.c`/`canvas.c` through it; headers opaque (§7). Goldens bit-exact | 1 |
| 0c | Architect | Buffers, textures, shaders and draws through the interface; fan/loop conversion; CPU-side state; the 2D near plane moved; fhapi/luaapi de-GL'd; `finish()` in `fh_mainactivity.c`; shaderxc's 2D z (asked of W1, §11); the reflection comparison test (§11); `tests/gfx_backend/gl_paths` (§12); `CLOVE_GFX_METAL` still off by default, guarded in `CMakeLists.txt` until W1's `gfx_metal.cmake` is on master (§4). Goldens bit-exact. **Interface frozen (v1)** | 1-2 |
| 1 | W1 (already under way), W3, in parallel | **W1**: every 2D scene (`blend_modes`, `canvas`, `scissor_screen`, `scissor_canvas`, `clear_scissor`, `color_mask`, `fonts`, `batch`, `buffer_lifetime`, `mesh`, `shapes`, `shader_hdr`, `shader_uniforms`, `line_widths`, `images`, `initial_state`, `transforms_z`, `ui_particles`, `error_screen`, `mip_filters`, `canvas_at_end`, `load_canvas`, `canvas_new_binds_screen`, `scissor_negative`: 24, the translated custom shaders and colours above 1.0 of `shader_hdr` included) within tolerance on Metal, built with `-DCLOVE_GFX_METAL=ON`, run with `CLOVE_GFX=metal`, `CLOVE_HIDDEN=1`, `MTL_DEBUG_LAYER=1`, in CI on the macOS runners (§10); GL still the default. **W3**: render.c on the interface, bit-exact on GL | 2-3 |
| 2 | Architect (with W1 and W3) | `3d_world` within tolerance on Metal; all goldens within tolerance; perf check; W1's asynchronous pipeline pre-build and on-disk cache of the translated MSL and of Metal binary archives (§5.9); `CLOVE_GFX_METAL` on by default on Apple (`CMakeLists.txt`), so Metal is the macOS default with GL fallback; the `macos-15` jobs then start on Metal | 1-2 |
| 3 | Architect | iOS on Metal **in the Simulator** (correction 12). GLES stays iOS's backend until Metal also passes on a device (the owner's decision, §1); device tests listed separately, later, as IOS_PORT.md has real devices as "later, not now" | 1-2 |

**Effort** (correction 12, updated): about **10-13 agent-weeks** in all, of
which W2's two are spent (PR #64): **about 8-11 left**. **7-9 calendar weeks
after the prerequisites** (ios-port merged, not counted; CLOVE_HIDDEN is in)
assumed W1 starting after phase 0c; W1 running now, in parallel with pre-0b
and phase 0b-c, can only shorten that. **The Metal backend: one file under
5,000 lines**, the owner deciding past about 4,800 (§1 decision 9); it is
already 4,461 lines at ff56e359. About 9-12 PRs, #64 among them. The phase
table alone adds up to about 10 (2 + 3 × 2 + 1 + 1); the caches, rename
semantics, mid-pass clears and uniform blocks of the corrections fit in W1's
weeks only if nothing surprises, hence the range.

GL stays the default until phase 2, by the build option of §4, so master
works throughout.

## 16. Risks

1. **The translator spike** (relaxed mode, the wrapper, uniform arrays):
   resolved by PR #64; its tests cover arrays and both stages.
2. **Pass breaks on Apple's tile GPUs**: canvas switches (Idolbreakers uses
   many) and texture writes after use. The upload command buffer
   (correction 6) removes the breaks for writes to resources not yet used in
   the frame; MSAA stored, not resolved, at intermediate breaks (§10); a perf
   check in phase 2.
3. **Pixel parity across backends**: MSAA, text antialiasing, lines,
   `gl_FragCoord`. Tolerance plus one side-by-side review per scene.
4. **Metal in CI** (correction 7): the old evidence was about PyTorch MPS,
   not rendering. **Resolved**: the `macos-15`, `macos-26` and
   `macos-15-intel` runners render Metal offscreen, so the Metal goldens can
   run in CI (§10).
5. **Windows on the owner's Mac**: the rule in §10; the golden harness never
   runs clove outside Linux.
6. **Build cost**: glslang and SPIRV-Cross are C++ and add build time and size
   on Apple builds (measured in PR #64's work).
7. **Older Intel Macs**: GPUs without a feature the backend uses fall back to
   GL (§10). macOS 26 is the last Intel release, so any future GL removal
   lands on Apple Silicon only, where Apple's GL already runs on Metal.
8. **Mesa updates break bit-exact CI**: the expected pictures hold for the
   recorded renderer; the harness exits 3 and CI warns (§13), and the set is
   re-recorded after a look.
9. **Recorded on arm64**: CI runs the golden job on arm64. An x86-64 run may
   differ by a few pixels (llvmpipe's code generation, FMA); do not compare
   across architectures bit-exactly.
10. **Plan B**: ANGLE (GLES on Metal), if Apple announces a GL removal before
    Metal is ready. Its builds are third-party only (kivy/angle-builder: about
    3.6 MB compressed for macOS arm64, also iOS device and Simulator builds;
    last release 2025-06-26), and iOS needs custom EGL glue (correction 17).
11. **SDL_GPU**: it loses because it does not run in the iOS Simulator
    (`SDL_gpu.h:267`; SDL issue #16930, open, milestone 3.6.0) and needs Mac2
    or A9 GPUs, **not** because of its copy-pass model: two command buffers
    per frame (`SDL_gpu.h:3159-3164`) avoid both a frame recorder and per-draw
    breaks (correction 6). Re-evaluate if #16930 ships in SDL 3.6.
12. **LÖVE 12 is unreleased** (`changes.txt`: "Released: N/A"). A strong
    precedent, including its Simulator code paths, not a stable release
    (correction 17).
13. **iOS MSAA bandwidth**: on iOS's tile GPUs, storing the MSAA screen at
    every intermediate pass break and resolving it at the end (§10) costs
    memory bandwidth. A later optimisation, not part of any phase here.
14. **Metal 4**: a Metal 4 command queue would need explicit barriers where
    the backend now relies on Metal's own ordering (the upload command
    buffer, texture writes, the ring). Nothing in this spec uses one.

## 17. The 17 corrections and where each lives

| # | Correction | Where |
|---|---|---|
| 1 | `buffer_write` renames a buffer used this frame or in flight; batch and mesh uploads through the per-frame ring, 256-byte aligned; contents kept for the buffer's life, and no draw binds an earlier frame's region (the bind-time rule, as the Metal session corrected it) | §5.6; `backend.h` `buffer_write`, `begin_frame`, `CLOVE_GFX_RING_ALIGNMENT`; goldens `batch`, `mesh`, `buffer_lifetime` |
| 2 | Vertex colours stay float32; values above 1.0 survive | §5.4; `backend.h` `clove_gfx_layout`, `clove_gfx_vertex_2d/3d`; golden `shader_hdr` |
| 3 | Every Metal vertex function writes the point size | §5.5, §11; `backend.h` `draw`; goldens `mesh`, `shapes` |
| 4 | The depth 0..1 conversion in exactly one place: the Metal vertex epilogue (SPIRV-Cross fix-up, in every translated shader) | §5.3; `backend.h` file comment and `device_projection` |
| 5 | Pipeline-state and depth-state caches, with keys (the initial blend state an eighth value); pre-built on `shader_new` | §5.9; `backend.h` `clove_gfx_blend`, `draw`; W1 scope §10 |
| 6 | SDL_GPU's loss is the Simulator, not the copy-pass model; a per-frame upload command buffer on Metal, committed before the render one at every wait | §10, §16 risk 2 and 11 |
| 7 | CI evidence corrected (CI's macOS runners do render Metal); hidden Metal without a layer; `MTL_DEBUG_LAYER=1`; no windowed CLove on the owner's Mac | §9, §10, §16 risk 4 and 5; the harness's Docker hop (§13) |
| 8 | Scissor convention per target type (screen bottom-up, canvas top-down), re-applied on target change and resize | §5.1; `backend.h` conventions, `set_target`, `resize`, `scissor`; goldens `scissor_screen`, `scissor_canvas` |
| 9 | Mid-pass depth clear as a quad; load actions only at a pass start | §5.8; `backend.h` `clear`; goldens `clear_scissor`, `3d_world` |
| 10 | Uniform layout: per-draw built-ins block (240 bytes, setVertexBytes) plus a std140 user block, both stages linked, uploaded only when dirty, 256-aligned | §5.10, §11; `backend.h` `clove_gfx_builtins`, `clove_gfx_uniform` strides, `shader_uniform`; `tests/gfx_backend` pins the layout; golden `shader_uniforms` |
| 11 | Dialect gaps: uniform initialisers (refused), named blocks (refused), `gl_FragCoord` origin (documented, not emulated) | §5.10, §11, §18; `backend.h` `CLOVE_GFX_SHADER_UNSUPPORTED` |
| 12 | Effort 10-13 agent-weeks, 7-9 calendar weeks after prerequisites, 3-4k lines of Objective-C (now: one file under 5,000 lines, §1 decision 9); phase 3 gated on the Simulator only (GLES stays iOS's backend until Metal also passes on a device, §1 decision 11) | §15 |
| 13 | Hand-written MSL as a stopgap until the translator lands | superseded: the translator landed first, and no MSL is written by hand anywhere, the built-ins included (§5.10, §11) |
| 14 | Late drawable acquisition; skip the present on nil; CPU pacing shared | §5.7, §10; `backend.h` `end_frame` |
| 15 | 2D z off the near plane | §5.3: the near plane moves to -100, the vertices stay at 0.1; `backend.h` `CLOVE_GFX_2D_Z*`; golden `transforms_z` |
| 16 | Every GL-typed public header made opaque, listed | §7; ownership §14 |
| 17 | glslang licence (GPL-3 bison exception), `ENABLE_OPT=OFF`, C++17; LÖVE 12 unreleased; Mac1 fallback by Apple's feature tables; ANGLE details; ios-port's ~31 sites budgeted | §4, §8, §10, §11, §16 risks 10 and 12 |

## 18. Questions for the owner

The numbers are the ones this section has always used, so references to "§18
item n" stay valid; items 14 and 15 are new. Open questions are at the end.

**Decided by the owner** (approved with the recommendation, 2026-12-18):

- **1. Minimum OS for Metal**: macOS 10.15 and iOS 13 (MSL 2.1, as LÖVE 12).
  The iOS port's iOS 16 target is above it either way. §1 decision 10, §4.
- **2. GLES on iOS**: GLES stays iOS's backend until Metal passes in the
  Simulator *and* on a device (devices are "later, not now"). §1 decision
  11, §15 phase 3.
- **14. GL on macOS**: GL stays the runtime fallback on macOS once Metal is the
  default. §1 decision 2, §3.
- **15. The order**: CLOVE_HIDDEN and ios-port land before phase 0b-c. §1
  decision 6. CLOVE_HIDDEN has (PR #65); ios-port has not yet.

**Settled by what the coordinator, the owner and the Metal session agreed**
(no longer asked):

- **9. Metal runs on the Mac if CI has no Metal**: not needed. CI has Metal:
  the `macos-15`, `macos-26` and `macos-15-intel` runners render it
  offscreen (§10).
- **10. Uniform initialisers** (correction 11): refused, with
  `CLOVE_GFX_SHADER_UNSUPPORTED` and a message naming the uniform, not
  pre-filled (§5.10, §11).

**Being fixed in a separate PR**, not in this work:

- **7. A crash found while writing the goldens**:
  `love.graphics.newImage(imagedata)` takes the ImageData over and empties
  its handle, and `love.image.refresh(image, thatHandle)` then dereferences
  NULL (`fhapi/image.c` `fn_love_image_refresh`) and the engine segfaults.
  A one-line check would make it a script error. The `images` golden
  avoids it.
- **8. Mipmaps on master** (also open, below): the mipmapped image in
  `images` draws black on master. The same separate PR fixes it,
  independently of ios-port's own `gltools.c` fix.

**Open** (not decided here; each has a recommendation):

- **3. Quirks after parity** (§5.14): fix them one by one once Metal is the
  macOS default, each with re-recorded goldens? Recommended: yes, the
  initial blend state and `sendTexture`'s unit order first.
- **4. Wide lines**: today desktop draws 1 pixel whatever the width; ios-port
  builds wide lines from triangles on ES. Unify on triangles for every
  backend? It changes the `line_widths` picture on desktop. Recommended: yes,
  after phase 2.
- **5. LOD bias on Metal before macOS/iOS 26**: ignore it (as GLES does today),
  or emulate it in the translated shader? Recommended: ignore; few games set
  a mipmap sharpness.
- **6. `gl_FragCoord` origin**: leave Metal's top-left origin and document it,
  or emulate GL's bottom-left on the screen? Recommended: document only.
  Until the owner says otherwise it is not emulated; the translator reports
  `usesFragCoord`, the flip would be the backend's, and
  `clove_gfx_builtins.pad_` is kept free for it (§5.10).
- **8. Mipmaps on master**: open until the separate PR above lands (or
  ios-port's fix, whichever is first) and the re-recorded `images` golden
  shows the mipmapped checker grey (§13).
- **11. 2D drawing behind the old near plane** (§5.3): from phase 0c, drawing
  moved to an eye z from -100 to 0.1 (a negative `translate` z, a `scale` z
  of 0 or less) is drawn instead of clipped. Nothing drawn today
  disappears. Recommended: accept, with a CHANGELOG line.
- **12. Script-visible values**: `getMaxTextureUnits()` reports at most 16
  (Metal's sampler limit) instead of GL's combined unit count, and the
  other deliberate changes of §5.14. Recommended: accept.
- **13. The `sendTexture` overflow** (§5.14): today a script that calls
  `sendTexture` more often than its shader has extra samplers writes past
  an array. Phase 0c ignores such calls; fixing the call-order quirk
  itself (sending by name) waits for question 3. Recommended: also fix it
  on master now, on its own.
