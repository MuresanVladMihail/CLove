"""Verify the live SDL title after the first timer sample and across all modes."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

from capture_shift import GAME

sys.path.insert(0, str(GAME.parents[3] / "tools"))
from profile_aurelia import stage

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")

TITLE = r"""
fn love_draw(g) {
    drawGame(g);
    let measured = tointeger(love.timer.getFPS());
    let title = love.window.getTitle();
    assert(string_find(title,"AURELIA")>=0 && string_find(title,"Station 07")>=0);
    if (measured<=0) {
        assert(string_find(title,"-- FPS")>=0);
        return;
    }
    assert(title==g.windowTitle+measured+" FPS");
    print("TITLE_OK ",title,"\n");
    # Change the reading between draws to catch mode-specific early returns.
    let rate = measured+1;
    love.timer.getFPS = fn() { return rate; };
    let modes = ["p","p","f8","f8","f7","f7","f9","p","p","f9"];
    for (let i=0;i<len(modes);i++) {
        love_keypressed([modes[i],0,false]);
        drawGame(g);
        assert(love.window.getTitle()==g.windowTitle+rate+" FPS",modes[i]);
        rate++;
    }
    print("TITLE_MODES_OK\n");
    love.event.quit();
}
"""


def check(binary, folder):
    stage(folder, profile=False)
    main = folder / "main.fh"
    main.write_text(main.read_text().replace("fn love_draw(", "fn drawGame(") + TITLE)
    env = dict(os.environ, CLOVE_NO_ERROR_SCREEN="1", SDL_AUDIODRIVER="dummy",
               CLOVE_SCREENSHOT_FRAME="600", CLOVE_SCREENSHOT=str(folder / "timeout.png"))
    for name in ("AURELIA_ARENA", "AURELIA_TEST", "AURELIA_TERRACE", "CLOVE_TEST_INPUT"):
        env.pop(name, None)
    run = subprocess.run([binary], cwd=folder, env=env, text=True, timeout=60,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if run.returncode or "TITLE_MODES_OK" not in run.stdout or "ERROR:" in run.stdout:
        raise SystemExit(run.stdout + "\nWindow title failed to follow the measured FPS")
    print(next(line for line in run.stdout.splitlines() if line.startswith("TITLE_OK")))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(sys.argv[1]).resolve(), Path(tmp))
