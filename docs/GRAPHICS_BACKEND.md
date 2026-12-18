# CLove graphics backends: the binding spec

**Status: phase 0a.** This document, the draft header
`src/graphics/backend/backend.h` and the golden-image harness
`tests/golden/` are done. Nothing in the engine uses the interface yet. This
spec binds the phase 0b-c refactor and the three phase 1 workers (W1 Metal
core, W2 translator, W3 3D). A change to it, or to `backend.h`, goes through
the architect, and the two change together.

Base: `origin/master` 38b64791. Branches read for this design:
`origin/claude/ios-port` cd9a8d35 and `claude/hidden-window` 2257fb81
(CLOVE_HIDDEN, local only).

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
   - 5.6 Write semantics
   - 5.7 The frame: begin, end, drawable, pacing
   - 5.8 Clears
   - 5.9 Blend, colour mask, depth state, pipeline caches
   - 5.10 Shaders and uniforms
   - 5.11 Textures and samplers
   - 5.12 Lines
   - 5.13 Capabilities
   - 5.14 Quirks kept for parity
6. [The interface: 33 functions](#6-the-interface-33-functions)
7. [GL-typed public headers made opaque](#7-gl-typed-public-headers-made-opaque)
8. [ios-port's CLOVE_ES and CLOVE_IOS sites](#8-ios-ports-clove_es-and-clove_ios-sites)
9. [CLOVE_HIDDEN and screenshots](#9-clove_hidden-and-screenshots)
10. [Metal backend (W1)](#10-metal-backend-w1)
11. [Shader translator (W2)](#11-shader-translator-w2)
12. [3D (W3)](#12-3d-w3)
13. [Golden images](#13-golden-images)
14. [File ownership](#14-file-ownership)
15. [Phases, done criteria and effort](#15-phases-done-criteria-and-effort)
16. [Risks](#16-risks)
17. [The 17 corrections and where each lives](#17-the-17-corrections-and-where-each-lives)
18. [Open questions for the owner](#18-open-questions-for-the-owner)

---

## 1. Decisions already taken

The owner approved the plan. These are fixed:

1. **CLove gets its own Metal backend** behind a new C graphics-backend
   interface. It is used on macOS first and on iOS later. Not SDL_GPU, not
   sokol_gfx, not ANGLE (ANGLE stays plan B, §16).
2. **One merged GL backend**: desktop GL 3.3 core and GLES 3.0 in one folder,
   `src/graphics/backend/gl/`. It serves Linux and Windows, and it is the
   runtime fallback on Apple.
3. **Game shaders do not change.** The GLSL 3.30 `effect()` dialect is
   translated to MSL at run time with glslang and SPIRV-Cross, in
   `src/graphics/shaderxc/`.
4. **A runtime registry picks the backend**: Metal first, then GL.
   `CLOVE_GFX=gl|metal` overrides it.
5. **Folders**: `src/graphics/backend/{gl,metal}/` and `src/graphics/shaderxc/`.
6. **Order**: phase 0b-c waits until `claude/ios-port` and CLOVE_HIDDEN
   (`claude/hidden-window`) are on master. Both rewrite `graphics.c` and
   `canvas.c`.
7. **The 17 corrections** of the plan's review are part of the plan. §17
   says where each one lives here.
8. **Game code rule** (the owner's FH architecture rule, applied to C):
   parent + members + registry, no type switches. §3.

## 2. Architecture

```
src/graphics/*.c                 shared, API level: no GL, no Objective-C, no CLOVE_ES
src/graphics/backend/backend.h   the interface: handles, CLove enums, function table
src/graphics/backend/backend.c   the registry and selection
src/graphics/backend/gl/         GL 3.3 core + GLES 3.0 (GLEW / EAGL / SDL_GL), *.c
src/graphics/backend/metal/      Metal, *.m with ARC, plus MSL text
src/graphics/shaderxc/           GLSL -> SPIR-V -> MSL, and reflection (C API over C++)
src/3rdparty/{glslang,SPIRV-Cross}   pinned, unpatched; built only with Metal
```

What shared code may do:

- Call `clove_gfx->fn(...)` and read `clove_gfx_caps`.
- Use `CLOVE_IOS`, `CLOVE_MOBILE` and `CLOVE_MACOSX` for **platform**
  behaviour (window size in pixels, safe area, pacing, file paths).

What shared code must not do:

- Include `gl.h` or any GL, EAGL or Metal header.
- Use `CLOVE_ES` (it means "the GL backend is GLES": backend business).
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
  `SDL_WINDOW_METAL`, the GL attributes, the MSAA fallback). So switching
  backend needs a restart. `graphics_setMode()` creating a window later (the
  window was disabled in config) goes through `clove_gfx_start()` too.
  Everything else about the window (title, icon, position, size, fullscreen)
  stays in shared `graphics.c`.

## 4. Build options

- `option(CLOVE_GFX_GL "OpenGL / OpenGL ES backend" ON)` everywhere. Defines
  `CLOVE_GFX_GL`. CMake globs `src/graphics/backend/gl/*.c`.
- `option(CLOVE_GFX_METAL "Metal backend" <ON on APPLE, OFF elsewhere>)`.
  Defines `CLOVE_GFX_METAL`. Off on non-Apple is an error if forced on.
  `include(cmake/gfx_metal.cmake)` globs `src/graphics/backend/metal/*.m`
  (Apple only), adds `-fobjc-arc` to them, links `Metal` and `QuartzCore`,
  and pulls in `cmake/shaderxc.cmake`.
- `cmake/shaderxc.cmake` builds glslang and SPIRV-Cross as static C++17
  libraries, with `ENABLE_OPT=OFF` (otherwise glslang pulls SPIRV-Tools), no
  executables, no tests. Only when `CLOVE_GFX_METAL` is on, or with
  `-DCLOVE_SHADERXC=ON` (Linux CI builds the translator tests that way).
- At least one backend must be on.
- `CMakeLists.txt` keeps globbing only `src/graphics/*.c` for shared code; the
  backend folders are added explicitly.
- Platform detection stays `utils.h`'s: `TargetConditionals.h` splits
  `CLOVE_IOS` (with `CLOVE_ES`) from `CLOVE_MACOSX`, because `__APPLE__` is
  true on iOS too.
- macOS minimum stays 10.15; the Metal backend's minimum is macOS 10.15 and
  iOS 13 (MSL 2.2), the same as LÖVE 12 (see §18 for confirmation).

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

  Idolbreakers depends on both (`orbitkit/screen.fh:109-114`).
- **The scissor box is state of its own**, not the target's. Shared code
  stores the script's box and, on every `set_target`, re-sends it converted
  for the new target. A box set on the screen and still on when a canvas is
  bound applies to the canvas in canvas coordinates; the other way round too.
  (`scissor_canvas` golden.)
- A box partly outside the target is clipped by the backend (Metal refuses a
  scissor rectangle outside the attachment). An empty box: draws and clears
  do nothing.
- **Readback** (`read_pixels`) always returns RGBA8, rows top-down, tightly
  packed, on every backend and in every mode (window, hidden, iOS). GL reads
  and flips the screen's rows (and resolves MSAA first where `glReadPixels`
  cannot: ES, the hidden offscreen FBO); Metal reads its resolved screen
  texture and swaps BGRA to RGBA. `graphics_captureScreenshot()` and every
  test built on it keep working unchanged.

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
  `position.z = (position.z + position.w) * 0.5`.
  - For translated shaders (every shader once W2 lands, the 3D world shader
    included), shaderxc emits it with
    `SPVC_COMPILER_OPTION_FIXUP_DEPTH_CONVENTION` (SPIRV-Cross honours it in
    MSL output; settled by the review).
  - The bootstrap MSL that W1 and W3 write by hand before the translator
    exists ends every vertex function with the same expression, from one
    helper in `backend/metal/msl_common.h`. It is deleted in phase 2 (§12).
  - Nothing else converts depth: not `device_projection`, not shared code, not
    render.c, not the GL backend. LÖVE converts on the CPU instead; CLove
    does not, because the 3D world shader builds its clip position without a
    projection matrix (`render.c:58`), so a CPU-side fix would need a second
    place.
- **2D z moves off the near plane** (correction 15). The vertex footer's
  `z = 0.1` lands exactly on the near plane (-1 in GL, 0 on Metal, a float
  rounding away from being clipped), and the Simulator has no depth clamp.
  Phase 0c changes it to `CLOVE_GFX_2D_Z` = (0.1 + 100) / 2 = 50.05, the
  middle of the range. Depth testing is off in 2D and z changes no x or y
  under 2D transforms, so every golden stays identical. The constants
  `CLOVE_GFX_2D_Z_NEAR/FAR` replace ios-port's `GRAPHICS_2D_Z_NEAR/FAR`.
  ios-port's `buildWideLine` folds z into x and y on the CPU (`* 0.1f`); it
  uses the constant too.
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
- **Points** (correction 3): Metal draws a point only if the vertex function
  writes `[[point_size]]`. **Every Metal vertex function writes point size
  1.0**: translated shaders through SPIRV-Cross
  (`SPVC_COMPILER_OPTION_MSL_ENABLE_POINT_SIZE_BUILTIN` with the default-size
  option, `spirv_cross_c.h:657, :754`), bootstrap MSL explicitly. Desktop GL
  keeps `glPointSize` 1; the GLES footer writes `gl_PointSize = 1.0` (ios-port).
  Goldens: `mesh` (points mode), `shapes` (`love.geometry.points`).

### 5.6 Write semantics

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
- **Batch and mesh uploads go through the per-frame ring.** On Metal, a
  DYNAMIC or STREAM buffer's new storage is a region of the frame's ring,
  aligned to **256 bytes** (`CLOVE_GFX_RING_ALIGNMENT`). A ring region lives
  until its frame completes; a buffer whose current region belongs to an
  earlier frame is copied forward into the current frame's ring the next time
  it is drawn, so no draw ever reads a recycled region. (W1 may promote a
  buffer that stays unchanged for many frames into a dedicated `MTLBuffer`.)
  STATIC buffers get dedicated storage and rename the same way.
- The usage is a hint for where data lives; every usage has the same
  semantics. (Bitmap fonts and the Lua backend use STATIC batches that they
  rewrite; that is correct, only slower.)
- GL implements DISCARD as `glBufferData(NULL, capacity)` + `glBufferSubData`
  and KEEP as `glBufferSubData`: today's calls, so bit-exact.
- `stream_alloc(kind, size, &buffer, &offset)` returns memory for transient
  vertex or index data, valid until `end_frame`, offset aligned to 256. Shapes
  and wide lines use it.
- Goldens: `batch` (one batch refilled three times in a frame; `set()` between
  two draws), `mesh` (`setVertices` between two draws).

**Textures**: `texture_write` and `texture_mipmaps` are ordered like
`glTexSubImage2D`/`glGenerateMipmap`: draws issued before them still sample
the old texels. Today's mid-frame writes: glyphs added to a font page
(`font.c`), vector art re-rasterized at draw time (`image.c`),
`love.image.refresh()`. Goldens: `fonts` (new glyphs on an already-drawn page
in the photographed frame), `images` (SVG drawn small then large; refresh
between two draws). §10 says how Metal orders them.

**Frees** (`buffer_free`, `texture_free`, `target_free`, `shader_free`) are
deferred by the backend until no frame on the GPU uses the object. A resize of
a texture (vector art re-rasterized at another size) is a free plus a new
texture; shared code re-applies the sampler state it keeps.

### 5.7 The frame: begin, end, drawable, pacing

- Shared code calls `begin_frame()` lazily, before the first state call,
  clear, draw or write of a frame (a script may draw into canvases in
  `love_update`), and `end_frame()` once, in `graphics_swap()`. Resource
  creation is allowed outside a frame (`love_load`).
- **Metal acquires the drawable late** (correction 14): never during the
  frame. The screen is an offscreen texture of the backend's (MSAA plus
  resolve); `end_frame(CLOVE_GFX_PRESENT)` takes `nextDrawable` then, copies
  the resolved screen into it and presents. **When `nextDrawable` returns nil**
  (window occluded or minimised; it can wait up to 1 s), the backend skips the
  copy and the present and still commits the frame. W1 may resolve the
  frame's last screen pass straight into the drawable as an optimisation, as
  long as nothing is acquired earlier.
- `end_frame(CLOVE_GFX_OFFSCREEN)` (hidden runs) commits and shows nothing.
- **CPU pacing stays in shared code** (`graphics.c`): when vsync is on and
  the backend does not pace at present (`CLOVE_GFX_CAP_PRESENT_PACES` unset:
  GL on iOS, today's `ios_pace()`) or the run is hidden (today's
  `graphics_presentHidden()` wait), shared code waits one display refresh per
  frame. GL desktop and Metal with display sync set the cap.
- Metal keeps `CLOVE_GFX_FRAMES_IN_FLIGHT` (3) frames on the GPU and waits in
  `begin_frame` for a free slot.

### 5.8 Clears

- `clear(flags, rgba, depth)` is `glClear`: the bound target, **only inside
  the scissor box when one is set, only the channels the colour mask lets
  through**, at any point in the frame. Scripts call `love.graphics.clear()`
  mid-frame and into canvases; the main loop's clear at the start of a frame
  runs with whatever scissor and mask the last frame left.
- **Metal** (correction 9): a load action clears only at the **start of a
  pass** with no scissor and a full mask; every other clear is **a quad drawn
  inside the pass** (colour and/or depth, depth compare ALWAYS, the current
  mask and scissor). The 3D pass clears depth twice in the middle of the
  frame (`render.c:400` in `view_begin`, `:440` for `LAYER_TOOL`); both are
  depth-only quads, never a pass break.
- `CLOVE_GFX_CLEAR_DEPTH` on a target without depth (a canvas) is ignored.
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

  Plus the initial state (§5.14): until the first `blend()` call, the factors
  are SRC_ALPHA / ONE_MINUS_SRC_ALPHA for alpha too.
- **Metal has no dynamic blend state** (correction 5). Blend factors, colour
  mask, colour pixel format, sample count and vertex layout are part of a
  `MTLRenderPipelineState`. The Metal backend keeps **two caches**:

  | Cache | Key |
  |---|---|
  | Render pipeline states | (shader, vertex layout, blend mode, colour mask (4 bits), colour pixel format, sample count, depth pixel format) |
  | Depth-stencil states | (depth test, depth write, compare function) |

  Plus a sampler-state cache keyed by the whole `clove_gfx_sampler`.
  `shader_new` **pre-builds** the common combinations so the first draw does
  not hitch: the shader with layout 2D, every blend mode, full mask, for the
  screen (BGRA8, its samples, depth) and for canvases (RGBA8, 1 sample, no
  depth). The rest are built on first use and logged under `CLOVE_GFX_DEBUG=1`.
- `blend()`, `color_mask()` and `depth()` are cheap on both backends: they set
  CPU state; Metal resolves it at the next draw.
- Goldens: `blend_modes`, `color_mask`, `canvas` (premultiplied onto the
  screen), `initial_state`.

### 5.10 Shaders and uniforms

**Who wraps what.** Shared `shader.c` keeps the stage detection (the regexes
`vec4\s*effect\s*\(` and `vec4\s*position\s*\(`) and hands bodies to
`shader_new` with `CLOVE_GFX_SHADER_LOVE_2D`. **The backend owns the header and
footer of its dialect**: the GL backend has today's `list_shaders.h` text
(GLSL 3.30 core, GLSL ES 3.00 under `CLOVE_ES`); for Metal, shaderxc owns a
`#version 450` variant with the same `extern`, `Image` and `Texel` macros.
The 3D world shader is `CLOVE_GFX_SHADER_GLSL_330`: complete sources, no
wrapping, no built-in block.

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
  glslang's relaxed rules gather the loose uniforms into one default block;
  reflection gives each member's offset. The backend keeps a **CPU copy** per
  shader; `shader_uniform()` writes into it and marks it dirty. At the next
  draw with that shader, **only if dirty** (or if its last upload lies in a
  ring region of an earlier frame), the backend copies it into the frame's
  ring at a 256-aligned offset and binds that offset.
- On GL, `shader_uniform()` calls `glUniform*` at once (today's behaviour,
  with `glUseProgram` first); the GL program keeps the value.
- The 3D world shader's uniforms (eye, basis, lens, offset, rotation, size,
  layer, tint, lit, sky[4], sun, eclipse, parent, grain, clockTime) are all
  user uniforms.

**The Metal argument table** (shared by W1, W2, W3):

| Index | Vertex stage | Fragment stage |
|---|---|---|
| `[[buffer(0)]]` | vertex data (stage_in, from the layout) | – |
| `[[buffer(1)]]` | built-ins (`setVertexBytes`) | built-ins (`setFragmentBytes`) |
| `[[buffer(2)]]` | user block (ring offset) | user block (ring offset) |
| `[[texture(0)]]`, `[[sampler(0)]]` | – | slot 0: the draw's texture (`tex`, or `main_sampler`) |
| `[[texture(n)]]`, `[[sampler(n)]]` | – | slot n ≥ 1: the extra samplers, in alphabetical order of their names |

Translated shaders get these bindings from shaderxc (SPIRV-Cross MSL resource
bindings); bootstrap MSL declares them by hand.

**Reflection** replaces `glGetActiveUniform` and every `glGetUniformLocation`
(also in `fhapi/graphics_shader.c` and `luaapi/graphics_shader.c`). It lists
every uniform sorted by `strcmp`, names without `[0]`, with type, array length,
user-block offset (Metal) and sampler slot. Built-ins are listed with
`CLOVE_GFX_UNIFORM_BUILTIN`, so a lookup by name finds them as GL's does
today. Sampler slots: 0 for the main sampler, 1.. for the others in
alphabetical order, as `allocateTextureUnits()` assigns units today.

**Dialect gaps** (correction 11; no current shader in CLove, Idolbreakers or
StuckInTheBox has either):

- **Uniform initialisers** (`extern float k = 1.0;`): GL 3.3 starts the
  uniform at 1.0; glslang's relaxed mode drops the initialiser with a warning.
  **shaderxc pre-fills literal initialisers** (a number, a bool, or a vector
  or matrix constructor of literals) into the CPU copy of the user block, and
  **refuses anything else** with `CLOVE_GFX_SHADER_UNSUPPORTED` and a message
  naming the uniform. Corpus test cases for both.
- **`gl_FragCoord`**: its y counts from the bottom on the GL screen, from the
  canvas's top row in a GL canvas (canvases are drawn flipped), and from the
  top on Metal everywhere. Not emulated: documented in SKILLS.md when Metal
  ships, and a corpus test records it. `render.c`'s dither uses `gl_FragCoord`
  only as a seed, so its pattern differs by a mirror on the Metal screen;
  goldens compare it within tolerance.

**Bootstrap MSL only** (correction 13): W1 hand-writes the 2D default and
plain-colour shaders, W3 the 3D world shader, so Metal can be tested before
the translator lands. The Metal backend recognises the three built-in sources
byte for byte and uses the hand-written MSL for them. Phase 2 deletes that
table and the hand-written MSL: from then on every shader, built-in or the
game's, goes through shaderxc, and the 3D shader's GLSL in
`scene3d/render_shaders.h` is its only source.

### 5.11 Textures and samplers

- **Formats**: RGBA8, ALPHA8 (samples (1, 1, 1, r): today's 1-channel PNG is a
  white alpha mask), LUMINANCE_ALPHA8 (samples (r, r, r, g)). A 3-channel PNG
  is expanded to RGBA8 with alpha 255 by shared code, which samples exactly as
  GL's RGB8. A backend without swizzle expands ALPHA8 and LUMINANCE_ALPHA8 to
  RGBA8 on upload. Canvases are RGBA8. No sRGB anywhere: colours are in gamma
  space, the Metal layer is `BGRA8Unorm`, not `_sRGB`.
- **Sampler state lives on the CPU** in shared code (filter, wrap, anisotropy,
  bias) and reaches the backend through `texture_sampler()`. `getFilter` and
  `getWrap` read the CPU copy, never `glGetTexParameter`. Today's rule stays:
  setting a filter resets wrap to clamp (`gltools.c:28-29`), done by shared
  code before it calls `texture_sampler()`.
- **Mipmaps**: `texture_new(.mipmaps = true)` reserves a chain;
  `texture_mipmaps()` builds it from level 0. Shared code calls it after an
  upload when the filter has mipmaps (ios-port's fix for vector art).
- **LOD bias**: honoured with `CLOVE_GFX_CAP_LOD_BIAS` (desktop GL; Metal
  from macOS/iOS 26, `MTLSamplerDescriptor.lodBias`); ignored otherwise
  (GLES today). Known gap, §18.
- Max texture size and max anisotropy come from `caps`, never from
  `glGetIntegerv` in shared code (`image.c:43`, `font.c`'s page growth).
- Goldens: `images`.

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

### 5.14 Quirks kept for parity

Kept bit for bit until Metal is the macOS default (phase 2), then each fixed
on its own, with the goldens re-recorded (§18):

- `screen_coords` is always (0, 0) in `effect()`.
- `position()` is never called: the vertex footer ignores it.
- Shapes ignore the user's shader (the plain-colour shader); a mesh without a
  texture uses it too unless a custom shader is set.
- `love.shader.sendTexture` fills texture units in the order of the calls, not
  by name, and never resets its counter.
- **The initial blend state**: `graphics_setDefaultState()` selects ALPHA and
  then calls `glBlendFunc(SRC_ALPHA, ONE_MINUS_SRC_ALPHA)`, so alpha is
  blended with those factors too until the first `setBlendMode`/`reset`, and
  translucent drawing leaves screen alpha below 255 in screenshots. Each
  backend's `init()` reproduces it. Golden: `initial_state`.
- The background colour starts at (0, 0, 0, 0): the screen's alpha is 0 where
  nothing is drawn.

## 6. The interface: 33 functions

`src/graphics/backend/backend.h` has the exact declarations and their doc
comments; this table is the summary. All are function pointers in
`clove_gfx_backend`, in this order.

| # | Group | Signature | Semantics |
|---|---|---|---|
| 1 | Device | `bool (*init)(const clove_gfx_init_desc *desc, struct SDL_Window **window)` | Creates the window and the context/device, sets the default state (§5.14); false leaves nothing behind (§3) |
| 2 | Device | `void (*shutdown)(void)` | Waits for the GPU, frees everything (deferred frees too), destroys the context and window |
| 3 | Device | `void (*caps)(clove_gfx_caps *out)` | Names, limits, flags (§5.13) |
| 4 | Device | `void (*resize)(int width, int height, int pixel_width, int pixel_height)` | The window changed size: resize the screen (hidden FBO, Metal screen texture and drawable size) |
| 5 | Device | `void (*set_vsync)(int interval)` | 1 waits for the display at present, 0 does not |
| 6 | Frame | `void (*begin_frame)(void)` | Opens a frame (§5.7) |
| 7 | Frame | `void (*end_frame)(clove_gfx_frame_end how)` | PRESENT or OFFSCREEN; late drawable, skip on nil (§5.7) |
| 8 | Frame | `bool (*read_pixels)(clove_gfx_target *target, const clove_gfx_rect *rect, unsigned char *rgba)` | RGBA8, top-down, resolved, any time in the frame (§5.1) |
| 9 | Frame | `void (*device_projection)(const float projection[16], const clove_gfx_target *target, float out[16])` | The canvas y flip, nothing else (§5.2) |
| 10 | Buffers | `clove_gfx_buffer *(*buffer_new)(clove_gfx_buffer_kind kind, clove_gfx_usage usage, size_t size, const void *data)` | data may be NULL |
| 11 | Buffers | `void (*buffer_write)(clove_gfx_buffer *buffer, size_t offset, const void *data, size_t size, uint32_t flags)` | Rename if used this frame or in flight; KEEP or DISCARD (§5.6) |
| 12 | Buffers | `void (*buffer_free)(clove_gfx_buffer *buffer)` | Deferred |
| 13 | Buffers | `void *(*stream_alloc)(clove_gfx_buffer_kind kind, size_t size, clove_gfx_buffer **buffer, size_t *offset)` | Per-frame ring, 256-aligned (§5.6) |
| 14 | Textures | `clove_gfx_texture *(*texture_new)(const clove_gfx_texture_desc *desc)` | Format, mips, render target, optional pixels |
| 15 | Textures | `void (*texture_write)(clove_gfx_texture *texture, const clove_gfx_rect *rect, const void *pixels)` | Ordered like `glTexSubImage2D` (§5.6) |
| 16 | Textures | `void (*texture_mipmaps)(clove_gfx_texture *texture)` | Rebuild the chain from level 0 |
| 17 | Textures | `void (*texture_sampler)(clove_gfx_texture *texture, const clove_gfx_sampler *sampler)` | Filter, wrap, anisotropy, bias (§5.11) |
| 18 | Textures | `void (*texture_free)(clove_gfx_texture *texture)` | Deferred |
| 19 | Targets | `clove_gfx_target *(*target_new)(clove_gfx_texture *color, bool depth)` | A canvas, 1 sample |
| 20 | Targets | `void (*target_free)(clove_gfx_target *target)` | Deferred; does not free the texture |
| 21 | Targets | `void (*set_target)(clove_gfx_target *target)` | A canvas or `CLOVE_GFX_SCREEN`; state kept, shared code re-sends viewport and scissor |
| 22 | Targets | `void (*clear)(uint32_t flags, const float rgba[4], float depth)` | `glClear` semantics: scissor and mask; quads mid-pass on Metal (§5.8) |
| 23 | State | `void (*viewport)(const clove_gfx_rect *rect)` | Top-left origin |
| 24 | State | `void (*scissor)(const clove_gfx_rect *rect)` | Top-left origin, NULL = off, clipped (§5.1) |
| 25 | State | `void (*blend)(clove_gfx_blend mode)` | §5.9 |
| 26 | State | `void (*color_mask)(bool r, bool g, bool b, bool a)` | §5.9 |
| 27 | State | `void (*depth)(bool test, bool write, clove_gfx_compare compare)` | Ignored on a target without depth |
| 28 | Shaders | `clove_gfx_shader *(*shader_new)(const clove_gfx_shader_desc *desc, clove_gfx_reflection *reflection, clove_gfx_shader_result *result)` | Compile or translate; reflection; NULL and a log on failure |
| 29 | Shaders | `void (*shader_free)(clove_gfx_shader *shader)` | Deferred |
| 30 | Shaders | `void (*shader_use)(clove_gfx_shader *shader)` | The shader for the next draws |
| 31 | Shaders | `void (*shader_uniform)(clove_gfx_shader *shader, int index, int count, const void *data)` | CPU copy, uploaded when dirty (§5.10) |
| 32 | Shaders | `void (*shader_texture)(clove_gfx_shader *shader, int slot, clove_gfx_texture *texture)` | An extra sampler slot (1..) |
| 33 | Draw | `void (*draw)(const clove_gfx_draw *draw)` | One draw; Metal picks the cached pipeline and depth states (§5.9) |

Outside the table, in `backend.c`: `extern const clove_gfx_backend *clove_gfx;`,
`bool clove_gfx_start(const clove_gfx_init_desc *desc, struct SDL_Window **window);`
and `void clove_gfx_stop(void);`.

The header is compiled as strict C99 by `tests/gfx_backend/check.sh`
(`-std=c99 -pedantic-errors -Wall -Wextra -Werror`, every compiler found),
which also fills the table positionally (so the count and order are checked)
and pins the layouts: 33 entries, `clove_gfx_builtins` 240 bytes with
textureRect @192, size @208, colour @224, the vertex structs 32 and 36 bytes.
`tools/check.sh` runs it, so every CI job does.

**The interface is frozen at the end of phase 0c** (version 1, the
`CLOVE_GFX_INTERFACE_VERSION`). During phase 1 a worker who needs a change
asks the architect; the architect changes `backend.h`, this spec and the GL
backend together.

## 7. GL-typed public headers made opaque

Correction 16. After phase 0c no header outside `backend/gl/` mentions a GL
type or constant, and 71 sources stop including GLEW's header through
`graphics.h` and `image.h`.

| Header | GL today | After phase 0c |
|---|---|---|
| `src/include/gl.h` | GLEW / GLES / OpenGLES headers | moves to `src/graphics/backend/gl/gl.h`, private to the GL backend |
| `src/include/graphics.h` | includes `gl.h`; `drawArray`/`drawBatch` take `GLuint ibo`, `GLenum type/indexType`; `graphics_bindDefaultVao`; dead `graphics_drawArray3d` | includes `backend/backend.h`; one internal draw helper taking CLove enums; VAO and dead declarations gone. ios-port's `graphics_getDefaultFramebuffer`, `graphics_checkGLError`, `graphics_isGLDebug` move into the GL backend |
| `src/include/image.h` | `graphics_WrapMode` = `GL_CLAMP_TO_EDGE`/`GL_REPEAT`; `texID`, `vbo`, `ibo`, `GLuint vao` | wrap values are CLove's (names unchanged); `clove_gfx_texture *texture`, `clove_gfx_buffer *quad` (or one shared quad) |
| `src/include/canvas.h` | `GLuint fbo`, `rbo` (unused) | `clove_gfx_target *target` |
| `src/include/font.h` | `GLuint *textures` | `clove_gfx_texture **textures` |
| `src/include/batch.h` | `graphics_BatchUsage` = `GL_STATIC/DYNAMIC/STREAM_DRAW`; `GLuint vbo`, `vao` | usage values are CLove's (names unchanged); `clove_gfx_buffer *buffer` |
| `src/include/mesh.h` | `graphics_MeshDrawMode` = `GL_TRIANGLE_FAN/STRIP/TRIANGLES/POINTS`; `GLuint vbo`, `ibo` | modes are CLove's (names unchanged); buffers; the fan is converted on `setIndices` |
| `src/include/shader.h` | `GLenum type`, `GLint location`, `GLuint boundTexture`, the built-in locations, `GLuint program`; `send*` take `GLint`/`GLfloat`; `compileAndAttachShader*(GLenum)` | `clove_gfx_uniform_type type`, `int index`, `clove_gfx_texture *boundTexture`, `clove_gfx_shader *shader`; `send*` take `int`/`float`; the compile helpers go into the GL backend |
| `src/include/gltools.h` | `GLuint texID` | the filter types stay shared; the GL part (`gltools.c`) moves to `backend/gl/gl_texture.c`; the functions take a `graphics_Image *` or `clove_gfx_texture *` |
| `src/include/list_shaders.h` | `GLchar` arrays, `#version 330 core` | moves to `src/graphics/backend/gl/gl_shader_source.h` (the GL dialect's header and footer); the default `position()`/`effect()` bodies stay shared |
| `src/include/offscreen.h` (hidden-window) | `GLuint` | moves to `backend/gl/gl_offscreen.h`, private |

Sources that use GL types outside `src/graphics/` and change with them:
`src/fhapi/graphics_shader.c` (6 `glGetUniformLocation`, `GL_*` uniform
types), `src/luaapi/graphics_shader.c` (GL types, `texID`),
`src/fhapi/graphics_mesh.c` and `src/luaapi/graphics_mesh.c` (mesh draw modes,
names unchanged), `src/scene3d/render.c` (includes the GL backend's `gl.h`
directly until W3 moves it). `vertex.h` has no GL; `graphics_Vertex3d`
becomes `clove_gfx_vertex_3d`'s twin for render.c.

## 8. ios-port's CLOVE_ES and CLOVE_IOS sites

Correction 17's note: ios-port has about 31 `CLOVE_ES`/`CLOVE_IOS` sites in
`graphics.c` alone, mostly platform glue. Rule: **`CLOVE_ES` appears only in
`backend/gl/`**; `CLOVE_IOS`/`CLOVE_MOBILE` stay in shared code where they are
platform behaviour. Line numbers are ios-port's (cd9a8d35).

| Site (ios-port) | What it does | Goes to |
|---|---|---|
| `graphics.c:27` CoreFoundation include | for `ios_highRefreshAllowed` | shared `graphics.c` (pacing) |
| `graphics.c:40-44` `CLOVE_WINDOW_MSAA`, `CLOVE_IOS_MSAA` | samples asked for the screen | shared: fills `init_desc.msaa_samples` |
| `graphics.c:64` `nextSwapNS` | pacing state | shared pacing |
| `graphics.c:145-160` `printGLLimits`, refresh print | GL debug output | GL limits: `backend/gl/gl_debug.c`; refresh line: shared |
| `graphics.c:172` `#ifndef CLOVE_ES` around GLEW | GLEW only on desktop | `backend/gl/gl_device.c` |
| `graphics.c:189` UIKit framebuffer and resolve FBO properties | the screen is SDL's FBO on iOS | `backend/gl/gl_device.c`: the GL backend's `CLOVE_GFX_SCREEN` |
| `graphics.c:252` ES 3.0 context attributes | `SDL_GL_SetAttribute` | `backend/gl/gl_device.c` |
| `graphics.c:308-330` full screen, borderless, high density, `CLOVE_IOS_LOW_DPI` | window flags | shared: fills `init_desc.flags`; the backend applies them |
| `graphics.c:339` no `SDL_SetWindowPosition` | window | shared |
| `graphics.c:384` size in pixels before init | window | shared |
| `graphics.c:426-490` `ios_highRefreshAllowed`, `ios_refreshRate`, `ios_pace` | CPU vsync | shared pacing, used when `!CAP_PRESENT_PACES` (§5.7) |
| `graphics.c:503` skip the per-draw VAO query on ES | draw path | `backend/gl/gl_draw.c` |
| `graphics.c:584, :765, :786, :851, :882, :1060, :1080` | desktop size in pixels, setWindowSize, setMode, sizes in pixels, fullscreen, DPI, safe area | shared (`graphics.c`, window) |
| `graphics.c:728` `CLOVE_MOBILE` icon | window | shared |
| `graphics.c:1128-1144` resolve before `glReadPixels` on ES | readback | `backend/gl/gl_frame.c` `read_pixels` |
| `graphics_checkGLError`/`graphics_isGLDebug` (`CLOVE_GL_DEBUG`), their calls in `font.c`, `image.c`, `canvas.c`, `shader.c` | GL error checks | `backend/gl/gl_debug.c`; the calls move into the backend functions they guarded |
| `graphics.h` `GRAPHICS_2D_Z_NEAR/FAR` | 2D depth range | `CLOVE_GFX_2D_Z_NEAR/FAR` in `backend.h` (§5.3) |
| `canvas.c:95, :101` | z constants; canvas VAO | constants shared; the VAO is the GL backend's |
| `gltools.c:21` anisotropy via `glGetStringi` | ES extension check | `backend/gl/gl_texture.c` (`caps.flags`) |
| `gltools.c:50` level-0 size passed in on ES | ES 3.0 cannot query it | gone: the backend's texture handle knows its size |
| `gltools.c:140, :195, :199` no LOD bias on ES | sampler | `backend/gl/gl_texture.c`; `CAP_LOD_BIAS` unset on ES |
| `geometry.c:109, :242` `buildWideLine` | wide lines on ES | shared `geometry.c`, under `CAP_WIDE_LINES_AS_TRIANGLES` (§5.12) |
| `shader.c:62` int-to-float hint on an ES compile error | compile log | `backend/gl/gl_shader.c` |
| `gl.h:31` OpenGLES headers | headers | `backend/gl/gl.h` |
| `list_shaders.h:13` ES preamble, `gl_PointSize` | dialect | `backend/gl/gl_shader_source.h` |
| `error_screen.c:63, :161, :260, :299` `CLOVE_MOBILE` | error screen | shared, unchanged (no GL) |
| `utils.h` `CLOVE_IOS`/`CLOVE_ES` | platform detection | unchanged |

ios-port's other graphics changes are shared code and stay so: the
mat2-vs-vec4 choice in `fhapi/graphics_shader.c` (by the reflected type),
mipmaps rebuilt after vector re-rasterization (`texture_mipmaps`), no
per-draw re-upload of the image quad, glyph pages growing to fit big glyphs
(with `caps.max_texture_size`).

## 9. CLOVE_HIDDEN and screenshots

The hidden-window branch adds `graphics_setHidden`, `graphics_bindScreen`,
`graphics_presentHidden` and `offscreen.c`. In the backend world:

- `graphics_setHidden()` stays shared (the SDL hint
  `SDL_HINT_MAC_BACKGROUND_APP` before SDL starts, the focus answer). It sets
  `CLOVE_GFX_WINDOW_HIDDEN` in `init_desc.flags`.
- `graphics_bindScreen()` becomes `set_target(CLOVE_GFX_SCREEN)`. "The screen"
  is the backend's business: FBO 0, SDL's UIKit FBO, the hidden offscreen FBO
  (GL, `offscreen.c` moved to `backend/gl/gl_offscreen.c`), or Metal's screen
  texture.
- The GL backend treats the hidden offscreen FBO with **screen** conventions
  (scissor flipped, projection not, rows flipped on readback).
- `graphics_presentHidden()`'s `glFlush` becomes `end_frame(OFFSCREEN)`; its
  CPU wait stays in shared `graphics.c` (§5.7).
- Metal in a hidden run: the window is created hidden and no `CAMetalLayer`
  is made (or no window at all, §10); `end_frame(OFFSCREEN)` commits without
  a drawable; `read_pixels` reads the screen texture. Screenshots
  (`CLOVE_SCREENSHOT`, `CLOVE_ERROR_SCREENSHOT`) are the same bytes as in a
  window.
- The golden harness pins `CLOVE_HIDDEN=0` (§13).

## 10. Metal backend (W1)

Everything above binds W1. Additionally:

- **Files**: `src/graphics/backend/metal/*.m` (ARC) and headers; MSL as C
  string headers (`msl_common.h`, bootstrap shaders). Objective-C appears
  nowhere else.
- **Device and window**: `MTLCreateSystemDefaultDevice()`; SDL window with
  `SDL_WINDOW_METAL`; `SDL_Metal_CreateView` and `SDL_Metal_GetLayer` (vendored
  `SDL_metal.h:75, :103`). Layer: `BGRA8Unorm`, `framebufferOnly = YES` (the
  screen is our own texture, so readback never touches the drawable),
  `displaySyncEnabled` from `set_vsync`, `drawableSize` from `resize`.
- **Which GPUs**: decide by **Apple's Metal feature set tables for the
  features this backend uses** (runtime MSL compile, swizzle or CPU expansion,
  MSAA 4x, the formats above), not by SDL_GPU's Mac2 rule (correction 17).
  Where an alternative exists, use it instead of failing (swizzle → expand to
  RGBA8). Fail `init()` (→ GL) only for a missing essential.
- **The screen**: an offscreen MSAA texture (the samples asked for, 4 on
  desktop) plus a resolve texture, both `BGRA8Unorm`, and a `Depth32Float`
  depth texture. Canvases: `RGBA8Unorm`, 1 sample, no depth.
- **Command buffers** (correction 6): per frame, an **upload command buffer**
  enqueued before the render command buffer. Writes to resources the current
  frame has not used yet (a new texture's data, glyphs added to a page before
  its first draw this frame, mip builds) go there with a blit encoder and need
  no render-pass break. A write to a texture **already used this frame** ends
  the render encoder, blits in the render command buffer and resumes with load
  action LOAD (as LÖVE's `useBlitEncoder`). Buffers in shared storage are
  renamed into the ring with a CPU memcpy and need neither.
- **Pass breaks** happen on `set_target` to another target, on a texture
  write-after-use, on `read_pixels`, and at `end_frame`. Never for a clear.
- **Caches** (§5.9) and **frames in flight** (§5.7) as specified.
- **Hidden mode is windowless where possible**: no `CAMetalLayer`; either a
  hidden SDL window, as the GL path does, or no `SDL_CreateWindow` at all with
  `SDL_HINT_MAC_BACKGROUND_APP=1` set before `SDL_Init` (vendored
  `SDL_hints.h:2623-2637`) (correction 7).
- **Testing rule**: no agent runs a windowed CLove on the owner's Mac. Every
  Metal test runs with `CLOVE_HIDDEN=1` and `MTL_DEBUG_LAYER=1`.
- **First day of phase 1**: a CI probe on `macos-26` (macos-14 was retired on
  2026-11-02) that creates an `MTLDevice`, renders offscreen and reads back.
  If it works, Metal goldens run in CI (`.github/workflows/metal.yml`); if not,
  CI only compiles the Metal code and runs the translator tests, and Metal
  goldens run locally, hidden (correction 7).
- **Budget**: about 3-4k lines of Objective-C (correction 12; LÖVE's
  `metal/*.mm` is about 4,750).

## 11. Shader translator (W2)

- **API** (C, in `src/graphics/shaderxc/shaderxc.h`, written in C over
  glslang's and SPIRV-Cross's C APIs; the two libraries are C++17): translate a `clove_gfx_shader_desc` to
  MSL for macOS or iOS, plus a `clove_gfx_reflection`, the user block size,
  literal uniform initialisers, and an error log. It owns the `#version 450`
  LOVE_2D wrapper (the ABI of §5.10).
- **glslang**: Vulkan relaxed rules
  (`GLSLANG_SHADER_VULKAN_RULES_RELAXED | AUTO_MAP_BINDINGS |
  AUTO_MAP_LOCATIONS`), `glslang_shader_set_default_uniform_block_set_and_binding`
  for the user block; the built-ins as an explicit instance-less block (legal
  GLSL 3.30 too).
- **SPIRV-Cross**: MSL 2.1 (macOS 10.15 / iOS 13 accept 2.2; 2.1 is LÖVE's
  choice and enough), platform macOS or iOS,
  `SPVC_COMPILER_OPTION_FIXUP_DEPTH_CONVENTION` (§5.3), point size built-in and
  default (§5.5), resource bindings per §5.10's table. Reflection from
  SPIRV-Cross (member names, offsets, sizes).
- **Cache**: results in memory by a hash of the source; `newLibraryWithSource`
  is W1's.
- **Corpus** (`tests/shaderxc/`): the built-ins, `effects.fh`,
  `test_shader.fh`, Idolbreakers-style patterns (`Texel`, `step`, `mix`,
  `floor`, `clamp`, `length`, `extern vec2/float`, text built at run time as
  `light.fh:50-53` does), uniform arrays, every uniform type, both dialect
  gaps (§5.10), the 3D world shader. Runs on Linux CI without a window
  (`.github/workflows/shaderxc.yml`, `-DCLOVE_SHADERXC=ON`).
- **Vendoring**: glslang and SPIRV-Cross as plain sources, pinned, unpatched,
  C++17, `ENABLE_OPT=OFF`. Licences in `licenses/`: SPIRV-Cross Apache-2.0;
  glslang's `LICENSE.txt` is a mix (BSD-3, BSD-2, MIT, Apache-2.0) **and
  contains "GPL 3 with special bison exception"**: the exception permits
  redistribution, and the notice must include it (correction 17).
- **First days**: the spike from the plan's risk 1: does glslang's relaxed
  mode accept the wrapper and uniform arrays.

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
- The GLSL moves to `src/scene3d/render_shaders.h`.
- **Bit-exact on GL** (`3d_world` golden).
- The bootstrap MSL of the world shader (`backend/metal/msl_world.h`, W3's
  file inside W1's folder, §14) exists only until the translator lands
  (correction 13); it ends its vertex function with `msl_common.h`'s depth
  conversion. W3 can test it only once W1's backend draws, so W3 does the GL
  move first.
- 3D stays desktop-only (no iOS 3D), as today.

## 13. Golden images

`tests/golden/` (README there):

- 15 FH scenes, one frame each, 400 x 300, photographed at frame 4 (so every
  per-frame-in-flight buffer is being reused): `blend_modes`, `canvas`,
  `scissor_screen`, `scissor_canvas`, `clear_scissor`, `color_mask`, `fonts`,
  `batch`, `mesh`, `shapes`, `shader_hdr`, `line_widths`, `images`,
  `initial_state`, and `3d_world` (CLOVE_3D=ON).
- `run_golden.sh` builds (or takes `--clove`) and runs each scene on **Linux,
  under Xvfb, with Mesa llvmpipe**. Off Linux it re-runs itself in Docker
  (`clove-ci-u24`), so no window opens on a Mac. `CLOVE_HIDDEN=0` is pinned:
  a hidden run draws into another framebuffer, where an odd edge pixel may fall
  the other way. Comparison by `compare.c` (C; the image has no python3).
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
  `tests/gfx_metal/run_golden_metal.sh`; `run_golden.sh` itself never runs
  clove outside Linux.
- Recorded from master 38b64791 on Mesa 25.2.8 llvmpipe (LLVM 20), aarch64
  (`expected/RENDERER.txt`). The CI job runs on `ubuntu-24.04-arm` in an
  `ubuntu:24.04` container with the image's packages, so it matches. When
  Ubuntu updates Mesa, the harness prints both renderers; re-record after
  checking.
- **Re-record before phase 0b**, after ios-port and CLOVE_HIDDEN land, and
  review every changed picture. Expected changes: ios-port fixes mipmaps (the
  mipmapped checker in `images` draws black on master and grey after) and
  removes the per-draw quad upload (no pixel change). The re-recorded set is
  the baseline phase 0b-c must keep.
- Determinism: recorded once and compared twice more (plus a separate 2D-only
  build): identical, every scene, every run.

## 14. File ownership

One owner per file per phase; no file is owned twice within a phase. A worker
who needs a change in a file they do not own asks its owner. Files nobody
owns in a phase (the rest of the tree) are not edited in that phase.

**Phase 0b-c — architect** (after ios-port and CLOVE_HIDDEN are on master):

| Files |
|---|
| `src/graphics/*.c` (all shared graphics code) |
| `src/graphics/backend/backend.h`, `src/graphics/backend/backend.c` |
| `src/graphics/backend/gl/**` |
| `src/include/{graphics,image,canvas,font,batch,mesh,shader,gltools,list_shaders,gl,vertex,geometry,offscreen}.h` |
| `src/fhapi/graphics_shader.c`, `src/fhapi/graphics_mesh.c`, `src/luaapi/graphics_shader.c`, `src/luaapi/graphics_mesh.c` |
| `src/scene3d/render.c` (its include line only) |
| `src/error/error_screen.c`, `src/fh_mainactivity.c`, `src/lua_mainactivity.c` (only where they call graphics internals that change) |
| `CMakeLists.txt`, `cmake/gfx_metal.cmake` and `cmake/shaderxc.cmake` (created empty) |
| `tests/golden/**`, `tests/gfx_backend/**`, `tools/check.sh` |
| `docs/GRAPHICS_BACKEND.md`, `CLAUDE.md`, `CHANGELOG.md`, `.github/workflows/check.yml` |

**Phase 1** (in parallel; the interface is frozen):

| Owner | Files |
|---|---|
| **W1 Metal core** | `src/graphics/backend/metal/**` **except** `msl_world.h`; `cmake/gfx_metal.cmake`; `tests/gfx_metal/**` (the Metal golden runner included); `.github/workflows/metal.yml` |
| **W2 Translator** | `src/graphics/shaderxc/**`; `src/3rdparty/glslang/**`; `src/3rdparty/SPIRV-Cross/**`; `cmake/shaderxc.cmake`; `tests/shaderxc/**`; `licenses/glslang`, `licenses/SPIRV-Cross`; `.github/workflows/shaderxc.yml` |
| **W3 3D** | `src/scene3d/render.c`; `src/scene3d/render_shaders.h` (new); `src/graphics/backend/metal/msl_world.h` (new); `tests/golden/scenes/3d_*.fh`; `tests/golden/expected/3d_*.png` |
| **Architect** | everything phase 0b-c owned that is not listed above for a worker: `backend.h`, `backend.c`, `backend/gl/**`, shared graphics, `CMakeLists.txt`, this spec, the rest of `tests/golden/**`, `CHANGELOG.md`, `CLAUDE.md`, `.github/workflows/check.yml` |

W1 does not edit `tests/golden/run_golden.sh`: the Metal run is
`tests/gfx_metal/run_golden_metal.sh` (W1's), which renders the shared scenes
on macOS, hidden, and compares them with `tests/golden/compare.c` within the
tolerance. The scenes and `compare.c` stay the architect's (the `3d_*` ones
W3's).

## 15. Phases, done criteria and effort

| Phase | Who | Done when | PRs |
|---|---|---|---|
| 0a | Architect | This spec, `backend.h` draft compiling as C99, goldens recorded from master, CI job | 1 (branch `claude/gfx-backend-spec`) |
| pre-0b | Owner, then architect | The owner merges ios-port and CLOVE_HIDDEN; the architect re-records the goldens on the new master and the owner reviews the changed pictures | – |
| 0b | Architect | `backend.c` registry and GL device, frame, targets and state behind the interface; `graphics.c`/`canvas.c` through it; headers opaque (§7). Goldens bit-exact | 1 |
| 0c | Architect | Buffers, textures, shaders and draws through the interface; fan/loop conversion; CPU-side state; 2D z moved; fhapi/luaapi de-GL'd. Goldens bit-exact. **Interface frozen (v1)** | 1-2 |
| 1 | W1, W2, W3 in parallel | W1: 2D, canvases, hidden mode and screenshots on Metal with bootstrap MSL, opt-in (`CLOVE_GFX=metal`), goldens within tolerance, hidden, on a Mac or CI. W2: corpus translates with reflection, on Linux CI. W3: render.c on the interface, bit-exact on GL; bootstrap MSL | 3-4 |
| 2 | Architect | Translator in the Metal backend, bootstrap MSL deleted; user shaders and 3D on Metal; all goldens within tolerance; perf check; Metal the default on macOS with GL fallback | 2 |
| 3 | Architect | iOS on Metal **in the Simulator** (correction 12); GLES stays the fallback. Device tests listed separately, later, as IOS_PORT.md has real devices as "later, not now" | 1-2 |

**Effort** (correction 12): about **10-13 agent-weeks**, **7-9 calendar
weeks after the prerequisites** (ios-port and CLOVE_HIDDEN merged, not
counted), **3-4k lines of Objective-C**, about 9-12 PRs. The phase table
alone adds up to about 10 (2 + 3 × 2 + 1 + 1); the caches, rename semantics,
mid-pass clears and uniform blocks of the corrections are inside W1's and W2's
two weeks only if nothing surprises, hence the range.

Every phase leaves GL the default until phase 2, so master works throughout.

## 16. Risks

1. **The translator spike**: whether glslang's relaxed mode accepts the
   wrapper and uniform arrays. W2 tests it first.
2. **Pass breaks on Apple's tile GPUs**: canvas switches (Idolbreakers uses
   many) and texture writes after use. The upload command buffer
   (correction 6) removes the breaks for writes to resources not yet used in
   the frame; a perf check in phase 2.
3. **Pixel parity across backends**: MSAA, text antialiasing, lines,
   `gl_FragCoord`. Tolerance plus one side-by-side review per scene.
4. **Metal in CI** (correction 7): the old evidence was about PyTorch MPS,
   not rendering; WebGL on ANGLE-Metal worked on macos-14 runners
   (WebKit 278277). Probe `macos-26` on day 1 of phase 1 (§10). If Metal is
   not there, CI compiles the Metal code and runs the translator tests, and
   Metal goldens run locally, hidden.
5. **Windows on the owner's Mac**: the rule in §10; the golden harness never
   runs clove outside Linux.
6. **Build cost**: glslang and SPIRV-Cross are C++ and add build time and size
   on Apple builds. W2 measures it.
7. **Older Intel Macs**: GPUs without a feature the backend uses fall back to
   GL (§10). macOS 26 is the last Intel release, so any future GL removal
   lands on Apple Silicon only, where Apple's GL already runs on Metal.
8. **Mesa updates break bit-exact CI**: the expected pictures hold for the
   recorded renderer; the harness reports a change, and the set is re-recorded
   after a look.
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

## 17. The 17 corrections and where each lives

| # | Correction | Where |
|---|---|---|
| 1 | `buffer_write` renames a buffer used this frame or in flight; batch and mesh uploads through the per-frame ring, 256-byte aligned | §5.6; `backend.h` `buffer_write`, `CLOVE_GFX_RING_ALIGNMENT`; goldens `batch`, `mesh` |
| 2 | Vertex colours stay float32; values above 1.0 survive | §5.4; `backend.h` `clove_gfx_layout`, `clove_gfx_vertex_2d/3d`; golden `shader_hdr` |
| 3 | Every Metal vertex function writes the point size | §5.5, §11; `backend.h` `draw`; goldens `mesh`, `shapes` |
| 4 | The depth 0..1 conversion in exactly one place: the Metal vertex epilogue (SPIRV-Cross fix-up; the same expression in bootstrap MSL) | §5.3; `backend.h` file comment and `device_projection` |
| 5 | Pipeline-state and depth-state caches, with keys; pre-built on `shader_new` | §5.9; `backend.h` `draw`; W1 scope §10 |
| 6 | SDL_GPU's loss is the Simulator, not the copy-pass model; a per-frame upload command buffer on Metal | §10, §16 risk 2 and 11 |
| 7 | CI evidence corrected; probe macos-26 on day 1; windowless hidden Metal; `MTL_DEBUG_LAYER=1`; no windowed CLove on the owner's Mac | §10, §16 risk 4 and 5; the harness's Docker hop (§13) |
| 8 | Scissor convention per target type (screen bottom-up, canvas top-down), re-applied on target change | §5.1; `backend.h` conventions, `set_target`, `scissor`; goldens `scissor_screen`, `scissor_canvas` |
| 9 | Mid-pass depth clear as a quad; load actions only at a pass start | §5.8; `backend.h` `clear`; goldens `clear_scissor`, `3d_world` |
| 10 | Uniform layout: per-draw built-ins block (240 bytes, setVertexBytes) plus a user block uploaded only when dirty, 256-aligned | §5.10; `backend.h` `clove_gfx_builtins`, `shader_uniform`; `tests/gfx_backend` pins the layout |
| 11 | Dialect gaps: uniform initialisers (pre-fill literals, refuse the rest), `gl_FragCoord` origin (documented) | §5.10, §11; `backend.h` `CLOVE_GFX_SHADER_UNSUPPORTED` |
| 12 | Effort 10-13 agent-weeks, 7-9 calendar weeks after prerequisites, 3-4k lines of Objective-C; phase 3 gated on the Simulator only | §15 |
| 13 | Hand-written 3D MSL only to bootstrap; generated from GLSL once W2 lands | §5.10, §12, §14 (`msl_world.h`), §15 phase 2 |
| 14 | Late drawable acquisition; skip the present on nil; CPU pacing shared | §5.7; `backend.h` `end_frame` |
| 15 | 2D z moved off the near plane to the middle of the range | §5.3; `backend.h` `CLOVE_GFX_2D_Z` |
| 16 | Every GL-typed public header made opaque, listed | §7; ownership §14 |
| 17 | glslang licence (GPL-3 bison exception), `ENABLE_OPT=OFF`, C++17; LÖVE 12 unreleased; Mac1 fallback by Apple's feature tables; ANGLE details; ios-port's ~31 sites budgeted | §4, §8, §10, §11, §16 risks 10 and 12 |

## 18. Open questions for the owner

Not decided here; each has a recommendation.

1. **Minimum OS for Metal**: macOS 10.15 and iOS 13 (MSL 2.1-2.2, as LÖVE
   12). The plan recommended it; confirm. (The iOS port's iOS 16 target is
   above it either way.)
2. **GLES on iOS**: keep it as the fallback until Metal passes in the
   Simulator *and* on a device. Recommended; confirm, since devices are
   "later, not now".
3. **Quirks after parity** (§5.14): fix them one by one once Metal is the
   macOS default, each with re-recorded goldens? Recommended: yes, the
   initial blend state and `sendTexture`'s unit order first.
4. **Wide lines**: today desktop draws 1 pixel whatever the width; ios-port
   builds wide lines from triangles on ES. Unify on triangles for every
   backend? It changes the `line_widths` picture on desktop. Recommended: yes,
   after phase 2.
5. **LOD bias on Metal before macOS/iOS 26**: ignore it (as GLES does today),
   or emulate it in the translated shader? Recommended: ignore; few games set
   a mipmap sharpness.
6. **`gl_FragCoord` origin**: leave Metal's top-left origin and document it,
   or emulate GL's bottom-left on the screen? Recommended: document only.
7. **A crash found while writing the goldens (not fixed here)**:
   `love.graphics.newImage(imagedata)` takes the ImageData over and empties its
   handle, and `love.image.refresh(image, thatHandle)` then dereferences NULL
   (`fhapi/image.c` `fn_love_image_refresh`) and the engine segfaults. A
   one-line check would make it a script error. The `images` golden avoids it.
8. **Mipmaps on master**: the mipmapped image in `images` draws black on
   master; ios-port's `gltools.c` fix makes it grey. Nothing to decide unless
   ios-port is delayed, in which case the fix could land on its own first.
9. **Where the 3D world's MSL lives during phase 1**: this spec puts W3's
   bootstrap file inside W1's folder (`backend/metal/msl_world.h`) so that no
   MSL sits in shared code. Acceptable, or should it be
   `src/scene3d/render_shaders_msl.h`?
