"""Run with python3 -B tests/script_log/check.py path/to/clove [engine-sha]."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

BINARY = Path(sys.argv[1]).resolve()
COMMIT = sys.argv[2] if len(sys.argv) > 2 else None


def run(root, script, version="1.2.3", wait=True, **switches):
    env = dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root),
               XDG_DATA_HOME=str(root), APPDATA=str(root), LOCALAPPDATA=str(root),
               CLOVE_HIDDEN="1", SDL_AUDIO_DRIVER="dummy", CLOVE_NO_ERROR_SCREEN="1")
    env.pop("CLOVE_TEST_INPUT", None)
    env.update(switches)
    (root / "config.fh").write_text('fn love_config(c) { c.organization = "CLoveTests"; '
                                    f'c.identity = "{root.name}"; c.game_version = "{version}"; }}')
    (root / "main.fh").write_text("fn main() {}\n" + script)
    if not wait:
        return subprocess.Popen([BINARY], cwd=root, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return subprocess.run([BINARY], cwd=root, env=env, text=True, capture_output=True, timeout=30)


def check_errors(root):
    for i in range(4):
        result = run(root, f'fn inner() {{ error("failure {i}"); }}\nfn love_load() {{ inner(); }}')
        assert result.returncode == 1 and f"failure {i}" in result.stderr, result
    paths = list(root.rglob("clove-error.log"))
    assert len(paths) == 1 and paths[0].parent.name == root.name, paths
    folder = paths[0].parent
    names = ["clove-error.log", "clove-error.1.log", "clove-error.2.log"]
    assert sorted(p.name for p in folder.glob("clove-error*")) == sorted(names)
    for i, name in enumerate(names):
        text = (folder / name).read_text()
        assert re.search(r"^UTC: \d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$", text, re.M)
        assert "Game: 1.2.3\n" in text and re.search(r"^System: .+", text, re.M)
        assert "Engine: " + (COMMIT or "") in text
        assert text.count("Traceback") == 1 and "in inner" in text and "in love_load" in text
        assert f"failure {3-i}" in text and "failure 0" not in text
    for callback in ("love_update(dt, state)", "love_quit()"):
        script = 'fn ' + callback + ' { error("late failure"); }'
        if callback == "love_quit()":
            script += '\nfn love_update(dt,state) { love.event.quit(); }'
        result = run(root, script)
        assert "late failure" in result.stderr and "late failure" in paths[0].read_text(), result
    result = run(root, "fn broken( {")
    assert result.returncode == 1 and "main.fh" in paths[0].read_text(), result
    print("PASS script errors, traceback, metadata, rotation, update, quit and syntax")


def check_marker(root):
    quit_game = "fn love_update(dt,state) { love.event.quit(); }"
    process = run(root, "fn love_update(dt,state) {}", wait=False)
    try:
        until = time.monotonic() + 10
        while not list(root.rglob("clove-running")) and time.monotonic() < until:
            if process.poll() is not None:
                raise RuntimeError(process.communicate())
            time.sleep(0.05)
        marker, = root.rglob("clove-running")
        report = marker.with_name("clove-error.log")
        assert run(root, quit_game).returncode == 0
        assert marker.exists() and not report.exists(), "second instance disturbed the first"
    finally:
        if process.poll() is None:
            process.kill()
        process.communicate(timeout=10)
    assert marker.exists()
    assert run(root, quit_game).returncode == 0
    assert not marker.exists() and "last run did not close normally" in report.read_text()
    report.unlink()
    cycle = """
    let seen = { "away": false, "back": false };
    fn love_visible(v) {
        let path = love.filesystem.getSaveDirectory() + "clove-running";
        if ((io_filetype(path) == "file") != v) { error("wrong marker state"); }
        if (v) { seen.back = true; } else { seen.away = true; }
    }
    fn love_update(dt,state) {
        if (seen.away && seen.back) { love.event.quit(); }
    }
    """
    result = run(root, cycle, CLOVE_TEST_INPUT="lifecycle")
    assert result.returncode == 0, result
    assert not marker.exists() and not report.exists()
    print("PASS concurrent launch, forced exit, single warning, clean quit, background and return")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="diagnostics-") as directory:
        check_errors(Path(directory).resolve())
    with tempfile.TemporaryDirectory(prefix="marker-") as directory:
        check_marker(Path(directory).resolve())
