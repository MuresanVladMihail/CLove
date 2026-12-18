# CLove, FH and Aurelia

Read this working tree, including local changes. The upstream default branch may lag.
Read [SKILLS.md](SKILLS.md) for FH syntax and [docs/PROGRES.md](docs/PROGRES.md) for
the active milestone. Treat [the production brief](BRIEF_AURELIA_V3.md) and
[CONTRACTS.md](docs/CONTRACTS.md) as the scope and technical agreement for Station 07.
The architecture owner resolves contract changes before implementation.

For real-time 3D work, use the [shared 3D skill](.agents/skills/clove-3d/SKILL.md).
It covers C and FH in this engine and includes a portable C# example for other projects.

## Current gates

- Aurelia starts with sound enabled. Set listener gain before opening sources. Use `SDL_AUDIODRIVER=dummy` for automated tests only.
- Station 07 development is paused at Vlad's request. Resume feature work only when he requests it. Wave 1 is playable. The three-object restart test for Wave 0 was accepted. Wave 2 still awaits his ten-minute F9 playtest.
- Keep the current demo playable. Preserve English in the demo. Capture a real frame for every meaningful 3D change, including primitive rendering.
- Vlad approved [the storm and slim visor](docs/storm/README.md) across the playable game. Use [the current captures and performance report](docs/expedition/README.md). Preserve saturated twilight, the planetary shadow, worn industrial machinery and the unsettling stillness of a settlement abandoned during a shift. Keep the historical studies in art/coast and the V0-07 view on F7 → Tab. Report frame times with their FPS equivalents and include outliers. See [the industrial low-poly direction](BRIEF_AURELIA_V3.md#direcția-artistică).
- Always use [Sculta](art/sculta/README.md) to create or revise any 3D model, including prototypes. Keep the .sculta source, inspect GLB/PNG/SVG with strict evaluation and capture the resulting model in CLove. Build the 6×6 hauler, tracked forklift, Porter, and derelict site details with `python3 -B art/sculta/build.py`. Keep existing Blender sources as archives. Do not start Blender unless Vlad requests it.
- [Ilinca](BRIEF_AURELIA_V3.md#ilinca-în-cască) is the local helmet AI and Sava's only live conversation partner. Sava is silent. The player responds through gaze and action. Preserve the warehouse silence across checkpoint reloads. All in-game text and dialogue is in English.
- After Vlad edits the layout, keep existing placements unchanged unless asked. Protect all local work. No reset, clean or stash deletion. Push or merge only as explicitly authorised. The handoff is on `codex/aurelia-wrap-up`. Keep the reference tag local.
- Use the existing stack. CLove and Box3D use C. FH owns orchestration. Orbit is the shared package. It is edited in [its own repository](https://github.com/MuresanVladMihail/Orbit); `opt/packages/orbit` is a copy at a pinned commit, checked by `tools/sync_orbit.py --check`. Keep the 2D editor working. Review [the reuse plan](docs/EDITOR.md) before touching editor code.

## Engineering rules for engine, VM, packages and games

1. Look for an existing implementation first. Keep each file about one responsibility. Prefer composition, short functions and explicit dependencies. Review functions over 40 lines and modules over 400. Exclude generated data and unchanged vendor code from mechanical rewriting.
2. Name meaningful values with units. Use literal 0, 1, 2 and clear mathematical identities directly. Author placements in `data/scenes/nivel_01.json` and live settings in `data/tuning.json`. Follow the [data guide](opt/examples/fh/aurelia/data/README.md) for units and constraints. Keep fixture coordinates inside tests.
3. Validate external data once. Use C enums internally. Check argument count, types, finite ranges, resource lifetime and errors. Report actionable file and field names. Keep object creation and destruction paired.
4. Keep simulation independent of windows and rendering. Pass state into functions. Avoid additional singleton state. Keep hot loops allocation-light. Profile rather than assuming an API spelling is faster.
5. Native resources that hold FH values must trace them for GC. Keep C roots alive across nested callbacks. Never keep raw VM stack addresses across calls that can resize it. Document pin ownership and test forced collection.
6. Write comments for reasoning and ownership. Remove dead code. Avoid parallel APIs for the same operation, speculative abstractions, placeholder behaviour, untracked TODOs and broad reformatting of existing code.
7. Make failures reproducible. Repair a defect where it originates, add an observable regression test and run it in GitHub Actions. Never suppress tests to get a green build. Every reported result must state what ran and what remains unverified.

Always pair full frame times with the equivalent FPS (1000 / milliseconds), including percentiles and isolated spikes. Identify a reciprocal of a single interval separately from mean throughput. Report partial CPU/GPU timings as stage costs.

## Verification

Run `tools/check.sh` from the repository root with CMake 3.22+ and a desktop GL display.
It uses a dedicated test executable. On a developer's computer, run every game with
`CLOVE_HIDDEN=1` (and `SDL_AUDIO_DRIVER=dummy`) so nothing appears on screen; the check
scripts do it by default (`CLOVE_HIDDEN=0` to watch; see CLAUDE.md, "Hidden runs"). The
regular shipping build is documented in [the game README](opt/examples/fh/aurelia/README.md).
Run `python3 tools/profile_aurelia.py` against the regular release build for a 1080p baseline;
it runs hidden too, so its "present" phase times no swap, and `CLOVE_HIDDEN=0` profiles in a
1080p window on screen, only when the person at the computer agrees to it. A screenshot is not an input test.
When an API changes, run `python3 -B tools/Sublime/CLove/update_api.py`, check generated
diffs and test the API names with `python3 -B tests/check_api.py build/clove`.
Use Python 3.9+ with Pillow, clang-format and clang-tidy 18. The check script
runs negative probes, validates game data, and checks changed native lines
against the PR target (integrated master 4d6b14f locally). The original
3D prototype in src/main.c and src/scene3d keeps its pre-migration baseline
19bc98b. Keep vendored FH identical to master. Generate CLove support in
tools/ only. After a squash merge, supply the reviewed base via
CLOVE_CHECK_BASE if either commit is unavailable.
Keep git history available in CI. A stale base is an error. When editing
these gates, keep the injected rejection tests in tests/aurelia/ active.

## Delegation after approval

Maximum two active collaborators, each on a dedicated branch and worktree from a
committed reference. The project limit follows the [Codex configuration reference](https://learn.chatgpt.com/docs/config-file/config-reference).
Agent definitions live in `.codex/agents/`. Use the ticket's exact paths as the
write boundary. No overlapping ownership. Return changes, tests, limitations and
remaining work. A separate read-only reviewer checks every pair before integration.
The architect integrates one branch at a time, rebuilds, runs the checks, plays the
result, records a small working commit and updates PROGRES.md.

| Role | Ownership |
|---|---|
| Arhitect | Contracts, build, main loop, integration |
| Punte | FH host, events, data loading, saves and reload |
| Luptă | Player, interactions, vehicle and game combat simulation |
| Minte | Perception, navigation, squads, herd and AI scripts |
| Lume | Scene content, prefabs, mission and dialogue |
| Atelier | Scene schema, validation and in-game editing |
| Interfață | Menus, HUD, input settings, accessibility and subtitles |
| Imagine | Render pass, sky, lighting, assets and animation |
| Sunet | Effects, voice priority, music and mix |
| Verificare | Tests, deterministic replay, profiling and reports |
| Revizor | Read-only review, no edits |

Follow section 15 of the brief. Vlad asked for solo work after Wave 0.
The roles above describe responsibilities if he requests delegation again.
Wave 1 requires his ten-minute arena review. Wave 4 requires his headphone
review of the sorting hall and Ilinca's absence and return.
