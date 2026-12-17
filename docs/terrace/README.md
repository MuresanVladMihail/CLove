# Station 07 · Terrace review

Open [index.html](index.html) locally to drag the divider across each pair.
In the game, press F7 during play, Tab to compare and 1–4 to change the light.
The arrows fade between adjacent phases over 24 seconds. F7 resumes play.

The same fixed camera and light apply to both sides. The left column uses
the original island assets. The right uses a separate terrace library.
Select any image for the 1920 × 1080 capture.

| Light | Original | Terrace study |
|---|---|---|
| 0 · Day | [![Original by day](before-0.png)](before-0.png) | [![Daylight over the beach](after-0.png)](after-0.png) |
| 1 · Sunset | [![Original at sunset](before-1.png)](before-1.png) | [![Sunset over the beach](after-1.png)](after-1.png) |
| 2 · Dusk | [![Original at dusk](before-2.png)](before-2.png) | [![Dusk over the beach](after-2.png)](after-2.png) |
| 3 · Eclipse | [![Original during the eclipse](before-3.png)](before-3.png) | [![The eclipse over the empty beach](after-3.png)](after-3.png) |

## Frame intervals on Apple M4

Release build, OpenGL 4.1, 4× MSAA, 1920 × 1080, VSync off, 120 Hz cap.
Each run skips 60 warm-up intervals and records 600 intervals between
updates. Ambient animation runs while the game simulation is suspended.
These results apply to the fixed terrace view only.

| Beacons | Median (ms) | p95 (ms) | Longest (ms) | ≥ 16.6 ms |
|---|---:|---:|---:|---:|
| 0 | 8.340 | 8.753 | 12.662 | 0/600 |
| 1 | 8.332 | 8.679 | 9.468 | 0/600 |
| 2 | 8.324 | 8.721 | 12.891 | 0/600 |
| 3 | 8.338 | 9.655 | 13.751 | 0/600 |

Two intervals exceeded the budget in the first measurement. The table shows
the repeat run after switching the frame limiter to SDL_DelayPrecise.
Use the [release build instructions](../../opt/examples/fh/aurelia/README.md)
and Pillow, then run these commands from the repository root.

```sh
node tests/aurelia/check_gallery.js
python3 tools/check_art.py
for phase in 0 1 2 3; do
    python3 tools/profile_aurelia.py --terrace "$phase" "build/terrace-$phase.png"
done
```

GitHub Actions runs the gallery control test with Node.js. The desktop
test suite renders all eight frames again and compares them with this
directory at reduced resolution to tolerate GPU differences. Use a
separate output directory when running `tests/aurelia/check_terrace.py`.

## Scene editor check

Press F8. Move three objects with the mouse or arrow keys, save with F6,
quit with Esc and reopen the same game. Check each position in F8.
The app and the source checkout keep separate scene files.

![The rover selected in the editor](editor.png)
