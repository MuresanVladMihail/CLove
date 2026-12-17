# Sculta → Station 07

Use Sculta for new models. The authoring source is a text file. The runtime reads the resulting GLB. The existing [coast libraries](../../docs/expedition/README.md) remain available for reuse. Neither building a new Sculta part nor running the game requires Blender.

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

The raw GLB has 672 indexed triangles and a metallic material. CLove reads its base colour. The [converter](bake.py) keeps the GLB axes and metres, reconstructs face lighting, adds UVs at 16 texels/m and maps `brushed_steel` to `nickel` in the [game palette](../../opt/examples/fh/aurelia/data/palette.json). Use names from that palette directly on new parts. Keep transforms baked into vertices. The adapter targets static triangle meshes. It does not simulate metallic reflections or import a skeleton.

Give each model a unique name. For multiple named parts use Sculta's `--scene` option and select a mesh by name in FH. Run `sh art/sculta/check.sh` from the repository root to reproduce all three source exports. The normal desktop suite also converts the saved sample, checks every triangle and renders both GLBs without accessing npm.
