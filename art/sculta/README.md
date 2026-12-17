# Sculta → Station 07

Always use Sculta for 3D modelling, including prototypes and changes to existing models. The authoring source is a text file. The runtime reads the resulting GLB. The existing [coast libraries](../../docs/expedition/README.md) remain available for reuse. Neither building a new Sculta part nor running the game requires Blender.

## Production assemblies

`python3 -B art/sculta/build.py` from the repository root runs strict Sculta evaluation for all named parts. Each source module describes the assembly in metres. [plates.py](plates.py) emits the Sculta language in Z-up axes and reads the game palette. The GLB is Y-up. [build.py](build.py) leaves the human-readable `maintenance.sculta`, raw GLB and inspection log in `build/sculta`. The converted `maintenance.glb` replaces its game copy only after density and palette validation. Add `--check` to rebuild without installing and compare geometry with the checked-in library. The GitHub workflow runs this on every push and pull request.

- [Hauler](hauler.py) supplies the cabin, equipment bed, spare, ladder, winch and a reusable tyre. FH moves the six instances from axle offsets and observed Box3D displacement.
- [Machinery](machinery.py) supplies the tracked drive, lift mast, grapple and riveter. The five optical signals are separate meshes. The drive stays on the deck during recoil.
- [Service equipment](service.py) supplies separate fork, pallet, cartridge, socket, fault, power and contact-spark meshes. [The shift](../../docs/shift/README.md) shows the pieces working together.
- [Derelict site](derelict.py) supplies shutter damage, salt streaks, a dead console, broken services, weeds and the remains of the last shift. Structural collisions remain in the authored level.

## Flange inspection

[Model source](flange.sculta) · [Raw GLB](flange.glb) · [Orthographic views](flange.svg) · [FH inspection scene](main.fh)

![Sculta preview of the five-hole flange](flange.png)

From this directory with Node, npx and Python 3 with Pillow installed, run the following. Sculta 0.4.7 produced the reference. Its CLI runs at build time only.

```sh
npx -y --ignore-scripts sculta-3d@0.4.7 eval --strict --out flange.glb \
  --render flange.png --draw flange.svg < flange.sculta
python3 -B bake.py flange.glb ../../build/sculta/coated.glb
cp config.fh main.fh flange.glb ../../build/sculta/
(cd ../../build/sculta && SDL_AUDIODRIVER=dummy ../clove)
```

The plate measures 4 × 2 × 0.4 m. The plane through its centre intersects six closed contours. The SVG contains orthographic views. The section measurements appear in the CLI output.

![Original and game-ready meshes drawn by CLove](CLove.png)

The raw GLB has 672 indexed triangles and a metallic material. CLove reads its base colour. The [converter](bake.py) keeps the GLB axes and metres, reconstructs face lighting, adds UVs at 16 texels/m and maps `brushed_steel` to `nickel` in the [game palette](../../opt/examples/fh/aurelia/data/palette.json). Use names from that palette directly on new parts. The adapter expands each top-level node’s scale, quaternion rotation and translation before baking. The adapter targets static triangle meshes. It does not simulate metallic reflections or import a skeleton.

Give each model a unique name. For multiple named parts use Sculta's `--scene` option and select a mesh by name in FH. Run `sh art/sculta/check.sh` from the repository root to reproduce all three source exports. The normal desktop suite also converts the saved sample, checks every triangle and renders both GLBs without accessing npm.
