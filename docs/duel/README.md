# Station 07 • The yard

Press **F9** from the island. From spawn, head between the first two crates.
The left flank opens onto the beach. The right lane leads to the yellow lift.
Press **E** on the pad, then turn around to look down on the yard.
Open [the playable controls](../../opt/examples/fh/aurelia/README.md#play-the-duel)
or download this folder and open [index.html](index.html) offline.

| Riveter | Charged Arc |
|---|---|
| [![Beach flank](flank.png)](flank.png) | [![Arc cells and heat](arc.png)](arc.png) |
| [![Approach](spawn.png)](spawn.png) | [![Hull strike](riveter.png)](riveter.png) |
| [![Crossfire](crossfire.png)](crossfire.png) | [![Fifth hit](impact.png)](impact.png) |
| [![F scan](scan.png)](scan.png) | [![F1 perception](porter.png)](porter.png) |
| [![View from the roof](terrace.png)](terrace.png) | [![Broken shield](shield.png)](shield.png) |
| [![Defeat](defeat.png)](defeat.png) | [![Automated aiming test](victory.png)](victory.png) |

### Reproduce

These captures use scripted commands through the FH controller and Box3D.
The test works on a temporary game copy. From the repository root, build
the release binary, install Pillow and run the following.

```sh
python3 -B tests/aurelia/check_arena.py build/clove build/duel-review
python3 -B tools/profile_aurelia.py --arena --samples 1200
sh tools/check_duel.sh
```

On an Apple M4 with OpenGL 4.1 and 4× MSAA at 1920 × 1080, the release
build walked the centre lane and fired short bursts. After 60 warm-up
frames, 1,200 intervals included 600 simulation ticks. Mean throughput
was 120.0 FPS. The median was 8.334 ms (120.0 FPS), the 95th percentile
8.351 ms (119.7 FPS) and the longest 8.804 ms (113.6 FPS). No interval
reached 16.6 ms (60.2 FPS). Each parenthesis gives the reciprocal of one
interval. The frame limiter is included. The final PNG write is excluded.

The [headless results](duels.csv) cover 100 seeds replayed twice to compare
event ordering. The first 20 deliberately idle until death. The next 80
strafe at varying speeds and aim at visible targets. Accuracy in this report
is the fraction of player shots that hit, recorded as zero when no shots
were fired. These controlled scenarios measure regressions. Human playtesting
is still needed to judge difficulty, pacing and weapon feel.
