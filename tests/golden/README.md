# Golden images

Pictures of what CLove draws, and a harness that redraws them and compares.
They exist so that the graphics backend refactor (`docs/GRAPHICS_BACKEND.md`)
can prove that moving the OpenGL code behind an interface changed no pixel,
and later so that the Metal backend can show how close it comes.

```sh
tests/golden/run_golden.sh          # the 2D scenes, bit-exact
tests/golden/run_golden.sh --3d     # and the 3D one (builds with -DCLOVE_3D=ON)
```

## How it runs

- **Always on Linux, under Xvfb, with Mesa's llvmpipe.** On a Mac (or with
  `GOLDEN_DOCKER=1`) the script runs itself inside Docker, in the CI image
  `clove-ci-u24:latest` (`GOLDEN_IMAGE` to pick another), so no window opens
  on the machine. It never starts `clove` outside Linux.
- It builds its own engine into `build/golden/{2d,3d}` (or takes `--clove`),
  and compiles `compare.c`, a small C tool, to compare pictures: the image has
  no python3.
- Each scene runs on its own: a folder with the scene as `main.fh`, the shared
  `golden.fh` and `config.fh` (a 400 x 300 window) and `assets/`;
  `CLOVE_SCREENSHOT` writes frame 4 (`--frame`) and the engine quits. Frame 4,
  not 1, so that every buffer a backend keeps per frame in flight (3 on Metal)
  is being reused when the picture is taken.
- `CLOVE_HIDDEN=0` on purpose: the pictures are drawn in a window (on Xvfb's
  screen). A hidden run may draw into another framebuffer, where an odd pixel
  on a triangle's edge can fall the other way (see the screen, section 4 of
  `src/graphics/backend/gl/gl_backend.c`; on master since PR #65).
- An `error_*` scene raises a script error in the photographed frame. The
  error screen photographs itself (`CLOVE_ERROR_SCREENSHOT`; the harness
  leaves `CLOVE_NO_ERROR_SCREEN` unset for it) and the engine then exits with
  an error, which is expected. `golden.fh` learns the frame from
  `CLOVE_GOLDEN_FRAME`.
- Output: `build/golden/out/<scene>.png`, `.log`, and `<scene>-diff.png` for a
  scene that does not match (the expected picture in grey, differences in red).
- Exit status: 0 every scene matched, 1 a scene failed, 2 a usage or setup
  error, 3 a scene failed and the renderer is not the one in
  `expected/RENDERER.txt` (a Mesa update: look, then re-record). The CI job
  warns on 3 instead of failing.

## Modes

- **Bit-exact** (the default, `--tolerance 0:0`): every channel of every pixel
  equal. This is what phase 0 of the backend work must keep.
- **Tolerance** (`--tolerance C:P`): a pixel differs when a channel is more than
  `C` apart; the scene passes when at most `P` percent of pixels differ. For a
  Metal run, which draws the same scene through another API. The numbers for
  it are W1's to propose (docs/GRAPHICS_BACKEND.md, "Golden images").

## The scenes

| Scene | Covers |
|---|---|
| `blend_modes` | all seven blend modes, on shapes and images, over two backgrounds |
| `canvas` | drawing into canvases, a canvas into a canvas, canvases drawn plain, scaled, through a quad and premultiplied; nothing flipped |
| `scissor_screen` | the screen scissor (y from the bottom), under a transform, partly off the window, empty |
| `scissor_canvas` | the canvas scissor (y from the top), and a box carried across `setCanvas()` both ways |
| `clear_scissor` | `love.graphics.clear()` under a scissor and a colour mask, on the screen and in a canvas |
| `color_mask` | the colour mask on drawing, and an alpha-only mask punching holes in a canvas |
| `fonts` | TrueType at two sizes, `printf` wrapping and alignment, rotated and scaled text, a bitmap font, glyphs added to an already-used page mid-frame |
| `batch` | a sprite batch emptied and refilled three times in one frame; `set()` between two draws of a batch |
| `buffer_lifetime` | a batch and a mesh filled in `love_load` and first drawn in the photographed frame; a batch and a mesh drawn three frames earlier (the same frame-in-flight slot) and not in between; a batch refilled three frames earlier and drawn only now |
| `mesh` | fan, strip, triangles and points; vertex colours; new vertices between two draws |
| `shapes` | rectangles, circles, polygons (convex, concave, self-intersecting), lines, points, under transforms |
| `shader_hdr` | custom `effect()` shaders, vertex colours above 1.0 (batch, mesh, `setColor`), Idolbreakers' flash decode, externs, an extra texture, a shader into a canvas, a shape ignoring the shader, a canvas's REPEAT wrap bleeding at its edges when drawn scaled |
| `shader_uniforms` | every uniform type as a colour patch (float, int, bool, vec2-4, mat2-4, float and vec3 arrays set through `"name[i]"`, bvec2, and an ivec2 no send reaches), a uniform changed between draws, two extra samplers in alphabetical unit order, and `sendTexture`'s call-order quirk |
| `line_widths` | widths 1 to 8 on every outline (1 pixel on desktop core GL) |
| `images` | 1-, 2-, 3- and 4-channel PNGs, nearest/linear, repeat, mipmaps, vector art re-rasterized mid-frame, `love.image.refresh()` between two draws |
| `initial_state` | the state a game gets when it sets none, including today's initial blend quirk (alpha blended with SRC_ALPHA until the first `setBlendMode`) and a clear colour with alpha 0 |
| `transforms_z` | `translate(x, y, z)` and `scale(x, y, z)` moving 2D drawing in depth: kept inside 0.1..100, gone past the far plane |
| `ui_particles` | microui (`love.ui`): its scissor conversion, nearest-filtered atlas and font; a particle system (a stream batch refilled on every draw), plain and additive |
| `error_screen` | the error screen after a script error in the photographed frame, with a canvas, a scissor and a colour still set |
| `mip_filters` | a checker squeezed 8:1 with linear mips at LOD bias 0 and 1.5, 16x anisotropy, and nearest mips |
| `canvas_at_end` | `love_draw` returning with a canvas bound: the screenshot reads the screen, and the next frame's engine clear clears the bound canvas |
| `load_canvas` | shapes, lines, an image and text drawn into a canvas in `love_load`, before the first frame, then only shown |
| `canvas_new_binds_screen` | a canvas made while another is bound sends the next draws to the screen, through the bound canvas's viewport and unflipped projection (kept for parity, docs §5.14) |
| `scissor_negative` | a scissor box of negative size: GL refuses it, the box before stays and the test is on, also after the scissor was off |
| `3d_world` | (`--3d`) the 3D pass: lit sky, water, world, a view model that clears depth mid-pass, 2D drawn after it |

Mip sampling is covered since #67 made mipmapped images draw their colours
(`images` re-recorded then: the mipmapped checker turned from black to grey).
Before phase 0b five scenes were added, recorded on master 2b20bfaa, the 20
earlier pictures untouched:
- `mip_filters`: the LOD bias and anisotropy;
- `canvas_at_end`: reading the screen while a canvas is bound, since PR #65;
- `load_canvas`, `canvas_new_binds_screen` and `scissor_negative`: paths that
  moving the GL code behind the backend interface could change without any
  earlier scene noticing.

`assets/make_assets.py` (Pillow) says how the four channel-layout PNGs were
made; `bitmapfont.png` and `vector.svg` are copies of `tests/fh/assets`.
`3d_world` uses `opt/packages/orbit/examples/3d/harbor.glb`.

## The GL call stream (phase 0b-c's local gate)

The pictures show that moving the GL code behind the backend interface
changed no pixel. `call_stream.sh` shows what GL was told. It runs every
scene under `apitrace trace` exactly as `run_golden.sh` runs it, once with
each of two clove builds, normalises the dumps (`call_stream_normalise.py`:
object names numbered in the order they are made, pointers dropped), and
diffs them scene by scene. A state left differently, which a later scene or
a game would expose, shows there. Each difference must be one of
docs/GRAPHICS_BACKEND.md §5.14's deliberate changes, and each phase 0b-c PR
says which. It is not a CI job: after phase 0 the stream is meant to change.

```sh
# master's clove, built once in a worktree of master:
(cd ../clove-master && tests/golden/run_golden.sh)            # build/golden/2d/clove
tests/golden/run_golden.sh                                    # this branch's
docker run --rm --init -v "$PWD:/w" -v "$PWD/../clove-master:/base" -w /w clove-ci-u24:latest sh -c '
    apt-get update -qq && apt-get install -y -qq --no-install-recommends apitrace python3 &&
    xvfb-run -a -s "-screen 0 1280x1024x24" sh tests/golden/call_stream.sh \
        /base/build/golden/2d/clove build/golden/2d/clove'
```

`--3d` traces `3d_world` too (with the 3D builds), `--only NAME` one scene.
The diffs go to `build/golden/call-stream/<scene>.diff`.

## Re-recording

`--update` copies what was drawn to `expected/` and writes
`expected/RENDERER.txt`, the GL version and renderer that drew it. Re-record
only on purpose, and look at every changed picture before committing it:

- after a change that is meant to change pixels (say what changed in the commit);
- not before phase 0b: `claude/ios-port` (#70) and the GL backend (#71)
  changed no picture, and the five scenes above were added instead. (The
  mipmap fix, #67, re-recorded `images`; `claude/hidden-window`, #65, changed
  no picture: the harness pins `CLOVE_HIDDEN=0`);
- when Mesa changes. The pictures are bit-exact only for the renderer in
  `RENDERER.txt` (Mesa 25.2.8, llvmpipe, LLVM 20, aarch64). When the CI job's
  Ubuntu updates Mesa, the harness prints both renderers next to the failure;
  re-record in the new image after checking the differences are Mesa's.
