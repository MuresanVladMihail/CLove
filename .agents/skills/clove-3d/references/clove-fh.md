# CLove desktop 3D with C and FH

Paths below start at the CLove repository root. Read its current AGENTS.md, SKILLS.md and local game README first. This snapshot uses the optional desktop 3D backend, a first-person FH controller and native Box3D. A 2D build can start normally while lacking the 3D API.

## Find the right file

| Concern | Reference in the repository |
|---|---|
| Public names, method spelling and native ownership | `src/fhapi/namespace.c`, `src/scene3d/{scene,model,arena}.c` |
| Camera basis, culling, texture filtering, projection and depth clears | `src/scene3d/render.c` |
| Combat simulation independent of the window | `native/aurelia/{duel,weapons,ballistics}.c` and `tests/aurelia/duel.c` |
| FH controller, first-person offsets, effects and drawing | `opt/examples/fh/aurelia/game/arena/`, `data/duel_view.json` relative to the game |
| Editor projection, picking and route history | `game/editor/`, `game/world/scene_data.fh`, `opt/packages/editor/history.fh` |
| Deployment parity | `tools/stage_aurelia.sh`, `tools/package_aurelia.sh`, `tools/profile_aurelia.py` |

## Sculta modelling

Use Sculta for every model and revision. Keep `.sculta` files or the source modules that generate them. Use the repository's `art/sculta/README.md` for the strict CLI invocation and the FH inspection scene. Keep the raw GLB separate from the palette conversion. Check Z-up to Y-up conversion, metres, pivots, named parts and attachments in CLove. Compare the same camera and tick before and after each change. Keep the historical Blender sources intact.

Run `sh art/sculta/check.sh` to reproduce the flange and `python3 -B art/sculta/build.py --check` to compare the production assemblies without installing them. Use `python3 -B tools/check_art.py` for the game libraries.

## Work with the actual runtime

- Use FH to orchestrate input, settings, jobs and display. Keep repeated collision queries, bounded numerical work and authoritative hit resolution in C. Measure the cost of crossing the VM boundary before redesigning bindings. Scripts reach the engine only as `love.area.name` or as a method; the flat `love_area_name` is not callable.
- Native methods use `model:setPosition(x,y,z):draw()`. FH closures such as `group.draw()` capture the receiver. An FH integer and floating-point number can print identically. Use an integer for an array index. Functions like `math_max` can return a float. Use `tointeger` only after defining how to round. The bundled formatter accepts `%g` and rejects precision syntax such as `%.2f`.
- FH includes resolve relative to the including file. Runtime asset reads use the mounted game root. The entry point can include shared packages once, followed by domain modules whose sibling includes stay relative. Package real data directories and only the used FH modules. Inspect the extracted bundle from outside the source tree.
- Validate arity before reading arguments. Reject invalid resource types, non-finite numbers, excessive sizes and stale identifiers. Keep an existing call shape working when extending an API. Check the owning interpreter's pin and tracing conventions before calling back into FH. Never keep raw stack slots across VM calls that can resize the stack. Keep changes to the interpreter in its upstream project.
- Resolve the scene library before acquiring handles to its meshes. Rebind models and bodies after replacing a scene. Preserve the editable document independently. Serialize stable IDs, units, ordered points and authored transforms. Validate, compare the previous bytes and replace atomically. Start the new process before declaring a save successful.

## Reproduce the two most deceptive defects

The CLove viewer has +Y up, camera forward along −Z at zero yaw, positive yaw toward +X and pitch in radians. Tool space bypasses the world camera. The tool layer clears depth. Draw the sky and world first, projectiles in world space, then the held tool and 2D overlay. Use the same tool pose for the visual model and muzzle offset. For the actual offset transform see `game/arena/weapon.fh` and `barrel_offset` in `src/scene3d/arena.c`.

A fastener moving at 120 m/s advances 2 m during one 60 Hz simulation tick. The first draw can already be well beyond the barrel. Compare the SHOT event with the first sweep. Trace the eye line to select a focus point, check eye-to-muzzle occlusion and sweep the actual muzzle trajectory. Suppress backwards launches at near edges. A blocked muzzle must stop the shot even when the reticle sees a target. Check hip fire, sights, crouch, recoil, yaw and the other weapon. Keep impact, ammo and damage tests independent of pixels.

The FPS in the SDL window title comes from the timer after its first sample. Verify the title with the window API because a framebuffer capture excludes window chrome. Update only on a changed reading. Include pause and alternate modes. For stalls, compare callback duration with the actual presentation interval and inspect the slowest sample before attributing it to GC.

## Verify the change

From the repository root, after building the release executable per the game README, choose relevant fixtures. A desktop GL session is needed for rendering, but nothing needs to appear on it: run every game hidden (`CLOVE_HIDDEN=1`: no window, no Dock icon, no focus taken; the scripts below default to it) with the bare `build/clove`, not one inside a `.app` bundle, which macOS gives a Dock icon. A hidden `profile_aurelia.py` times no swap in its "present" phase; `CLOVE_HIDDEN=0` shows the windows, only when the person at the computer agrees to it.

```sh
export SDL_AUDIODRIVER=dummy CLOVE_HIDDEN=1
sh tools/check_duel.sh
python3 -B tests/aurelia/check_arena.py build/clove build/review muzzle release sights return
python3 -B tests/aurelia/check_paths.py build/clove --capture build/routes
python3 -B tests/aurelia/check_title.py build/clove
python3 -B tools/profile_aurelia.py --arena --samples 1200
```

Run `tools/check.sh` for the integrated suite. `tools/check.sh --2d` covers the default engine separately. On a binding change regenerate editor support with `python3 -B tools/Sublime/CLove/update_api.py`, inspect the diff and run `python3 -B tests/check_api.py build/clove`. Use a native test for isolated geometry, an FH callback test for actual input and a saved view for appearance. Add recurring regressions to the suite used by CI. Do not edit the golden image to hide an unexplained difference.
