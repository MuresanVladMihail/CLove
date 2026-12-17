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
Each of the two consecutive runs skips 60 warm-up intervals per light and
records 1,200 intervals between updates. Ambient animation runs while the game simulation is suspended.
These results apply to the fixed terrace view only. Each cell shows the frame
time in milliseconds and the equivalent FPS in parentheses for both runs.
FPS here is 1,000 divided by the interval in ms, rounded to one decimal.

| Beacons | Median A / B (ms and FPS) | p95 A / B (ms and FPS) | Longest A / B (ms and FPS) | ≥ 16.6 ms (60.2 FPS) |
|---|---:|---:|---:|---:|
| 0 | 8.334 (120.0) / 8.334 (120.0) | 8.352 (119.7) / 8.347 (119.8) | 8.382 (119.3) / 8.419 (118.8) | 0/2400 |
| 1 | 8.334 (120.0) / 8.334 (120.0) | 8.344 (119.8) / 8.344 (119.8) | 8.360 (119.6) / 8.363 (119.6) | 0/2400 |
| 2 | 8.334 (120.0) / 8.334 (120.0) | 8.346 (119.8) / 8.350 (119.8) | 11.255 (88.8) / 8.450 (118.3) | 0/2400 |
| 3 | 8.334 (120.0) / 8.334 (120.0) | 8.350 (119.8) / 8.348 (119.8) | 8.423 (118.7) / 8.375 (119.4) | 0/2400 |

The original sunset spike measured 32.180 ms (31.1 FPS), with 473 µs between update and
draw. A 7,200-interval control run also stayed within budget, so the exact cause
remains unconfirmed. Pacing now includes SDL event handling and audio. The
profiler reports rendering, presentation, events, audio and waiting separately
for the first interval and every miss. The final PNG write follows the last
measured update. Both new runs used this instrumentation.

Use the [release build instructions](../../opt/examples/fh/aurelia/README.md)
and Pillow, then run these commands from the repository root.

```sh
node tests/aurelia/check_gallery.js
python3 tools/check_art.py
for phase in 0 1 2 3; do
    python3 tools/profile_aurelia.py --samples 1200 --terrace "$phase" "build/terrace-$phase.png"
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
