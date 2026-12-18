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
  screen). A hidden run draws into another framebuffer, where an odd pixel on a
  triangle's edge can fall the other way (see the hidden-window branch's
  `offscreen.c`).
- Output: `build/golden/out/<scene>.png`, `.log`, and `<scene>-diff.png` for a
  scene that does not match (the expected picture in grey, differences in red).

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
| `mesh` | fan, strip, triangles and points; vertex colours; new vertices between two draws |
| `shapes` | rectangles, circles, polygons (convex, concave, self-intersecting), lines, points, under transforms |
| `shader_hdr` | custom `effect()` shaders, vertex colours above 1.0 (batch, mesh, `setColor`), Idolbreakers' flash decode, externs, an extra texture, a shader into a canvas, a shape ignoring the shader |
| `line_widths` | widths 1 to 8 on every outline (1 pixel on desktop core GL) |
| `images` | 1-, 2-, 3- and 4-channel PNGs, nearest/linear, repeat, mipmaps, vector art re-rasterized mid-frame, `love.image.refresh()` between two draws |
| `initial_state` | the state a game gets when it sets none, including today's initial blend quirk (alpha blended with SRC_ALPHA until the first `setBlendMode`) and a clear colour with alpha 0 |
| `3d_world` | (`--3d`) the 3D pass: lit sky, water, world, a view model that clears depth mid-pass, 2D drawn after it |

`assets/make_assets.py` (Pillow) says how the four channel-layout PNGs were
made; `bitmapfont.png` and `vector.svg` are copies of `tests/fh/assets`.
`3d_world` uses `opt/packages/orbit/examples/3d/harbor.glb`.

## Re-recording

`--update` copies what was drawn to `expected/` and writes
`expected/RENDERER.txt`, the GL version and renderer that drew it. Re-record
only on purpose, and look at every changed picture before committing it:

- after a change that is meant to change pixels (say what changed in the commit);
- after `claude/ios-port` and `claude/hidden-window` land, before phase 0b
  starts: both change pixels (ios-port fixes mipmaps, so the mipmapped
  checker in `images` turns from black to grey);
- when Mesa changes. The pictures are bit-exact only for the renderer in
  `RENDERER.txt` (Mesa 25.2.8, llvmpipe, LLVM 20, aarch64). When the CI job's
  Ubuntu updates Mesa, the harness prints both renderers next to the failure;
  re-record in the new image after checking the differences are Mesa's.
