# Orbit, CLove's copy

Orbit is a small FH game library: groups, a fixed-step clock, actions bound to keys, cameras, sprites and animation, 3D models and Box3D bodies. **Its home is [github.com/MuresanVladMihail/Orbit](https://github.com/MuresanVladMihail/Orbit).** This folder is a copy of that repository at the commit named in [SOURCE.json](SOURCE.json), kept here so that a plain clone or `git archive` of CLove still runs Aurelia, the guide and the Orbit tests.

[The reference](REFERENCE.md) · [The visual guide](index.html) · [Sunskip source](examples/2d/main.fh) · [Harbor source](examples/3d/main.fh)

[![Sunskip 2D with six stars over a bay](docs/flight.png)](examples/2d/main.fh)

[![Harbor 3D with a rover and a lighthouse](docs/harbor.png)](examples/3d/main.fh)

## Do not edit Orbit here

Every file in this folder except this one and `SOURCE.json` is the same bytes as in Orbit. Change Orbit in its own repository, then bring the new commit in from the CLove root:

```sh
# 1. put the new tag and its full commit id into opt/packages/orbit/SOURCE.json
python3 -B tools/sync_orbit.py            # copies that commit in
python3 -B tools/sync_orbit.py --check    # what CI runs on every push and pull request
tools/check.sh
```

`--from ../Orbit` uses a local clone instead of the network. The check fails on an edited, added or missing file.

## Run the examples from a CLove checkout

Use a CLove build with FH. Harbor also needs the `CLOVE_3D` build option.

```sh
CLOVE="$PWD/build/clove"
(cd opt/packages/orbit/examples/2d && "$CLOVE")
(cd opt/packages/orbit/examples/3d && "$CLOVE")
```

A game takes Orbit as [the reference](REFERENCE.md#install) describes. Aurelia reaches this folder through the `packages` link in its directory.
