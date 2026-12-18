"""Exercise the actual F5 callback against disposable copies of the game data."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")

GAME = Path(__file__).resolve().parents[2] / "opt/examples/fh/aurelia"

# Never write from the game checkout. In the copy we can test real file errors
# as well as schema validation, all within one running simulation.
CHECKS = r"""
fn writeCandidate(text) {
    let file = io_open("data/tuning.json", "w");
    io_write(file, text);
    io_close(file);
}

fn rejected(g, text, field) {
    let rules = g.rules;
    let ui = g.ui;
    if (text != null) { writeCandidate(text); }
    love_keypressed(["f5",0,false]);
    assert(g.rules == rules && g.ui == ui, "Bad edit replaced active values");
    assert(string_find(g.tuningStatus.text, "data/tuning.json") >= 0, "Missing filename");
    assert(string_find(g.tuningStatus.text, field) >= 0, field);
}

fn love_update(dt, g) {
    if (g.tested) { return; }
    g.tested = true;
    let file = io_open("data/tuning.json", "r");
    let original = io_read(file);
    io_close(file);
    let data = json_parse(original);
    let speed = data.rules.walkMps;
    advance(g, 30, 0, 0);
    let start = love.scene.position(g.player);
    let clock = g.clock;
    let timer = g.timer;
    g.online = 1;
    g.stations[0].lit = true;
    data.rules.walkMps = speed*0.5;
    writeCandidate(json_stringify(data));
    love_keypressed(["f5",0,false]);
    assert(g.rules.walkMps == speed*0.5 && g.timer == timer && g.clock == clock);
    advance(g, 6, 1, 0);
    let distanceM = distance(start, love.scene.position(g.player));
    assert(math_abs(distanceM-g.rules.walkMps*(g.clock-clock)) < 0.001, "Live walking speed");

    let variants = [-1, 0, "fast", true, null];
    for (let i=0; i<len(variants); i++) {
        data.rules.walkMps = variants[i];
        rejected(g, json_stringify(data), "rules.walkMps");
    }
    data = json_parse(original);
    data.rules.service.skidHalfHeightM = data.rules.service.skidHalfHeightM*2;
    rejected(g, json_stringify(data), "rules.service.skidHalfHeightM");
    data = json_parse(original);
    data.rules.service.dockMps = data.rules.service.travelMps+1;
    rejected(g, json_stringify(data), "rules.service.dockMps");
    data = json_parse(original);
    data.rules.hz++;
    rejected(g, json_stringify(data), "rules.hz");
    data = json_parse(original);
    data.version++;
    rejected(g, json_stringify(data), "version");
    data = json_parse(original);
    delete(data.rules, "scanRangeM");
    rejected(g, json_stringify(data), "rules.scanRangeM");
    data = json_parse(original);
    data.ui.radar.ticks = 17;
    rejected(g, json_stringify(data), "ui.radar.ticks");
    data = json_parse(original);
    data.ui.radar.segments = 5000;
    rejected(g, json_stringify(data), "ui.radar.segments");
    data = json_parse(original);
    data.ui.radar.reach = data.ui.radar.radius+1;
    rejected(g, json_stringify(data), "ui.radar.reach");
    data = json_parse(original);
    data.ui.ink[1] = 256;
    rejected(g, json_stringify(data), "ui.ink");
    data = json_parse(original);
    data.rig.typo = 1;
    rejected(g, json_stringify(data), "rig.typo");
    rejected(g, "{", "json_parse");
    rejected(g, original + " junk", "json_parse");
    io_rename("data/tuning.json", "data/malformed.json");
    rejected(g, null, "Could not open file");
    data = json_parse(original);
    data.ui.fontPx++;
    data.rules.maxCatchUp++;
    let font = g.font;
    writeCandidate(json_stringify(data));
    love_keypressed(["f5",0,false]);
    assert(g.font != font && g.timer != timer, "Refresh changed font and clock settings");
    assert(g.rules.walkMps == speed, "Recovery after failed reads");
    assert(g.online == 1 && g.stations[0].lit, "Keep mission progress");
    print("AURELIA_TUNING_OK\n");
}
"""


def main():
    binary = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        game = Path(tmp) / "game"
        subprocess.run(["sh", GAME.parents[3] / "tools/stage_aurelia.sh", GAME, game], check=True)
        source = game / "main.fh"
        text = source.read_text().replace("fn love_update(", "fn normal_update(")
        source.write_text(text + CHECKS)
        env = dict(
            os.environ,
            CLOVE_NO_ERROR_SCREEN="1",
            CLOVE_SCREENSHOT_FRAME="3",
            CLOVE_SCREENSHOT=str(game / "test.png"),
        )
        run = subprocess.run(
            [binary], cwd=game, env=env, text=True, stdout=subprocess.PIPE, timeout=30
        )
        if run.returncode or "AURELIA_TUNING_OK" not in run.stdout:
            raise SystemExit(run.stdout + "\nFailed F5 tuning checks")
        print("Aurelia F5, movement, data validation and recovery passed")


if __name__ == "__main__":
    main()
