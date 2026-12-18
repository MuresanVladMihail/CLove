"""Exercise the actual editor callbacks on a copy, including restart and stale writes."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")

GAME = Path(__file__).resolve().parents[2] / "opt/examples/fh/aurelia"
SCENE = "data/scenes/nivel_01.json"

CHECKS = r"""
fn pressEditorKey(key) {
    love_keypressed([key,0,false]);
}

fn testEditorNavigation(g) {
    let ed = g.edit;
    let c = ed.camera;
    let x = c.x;
    let z = c.z;
    let input = g.input;
    g.input = OrbitInput(fn(key) { return key=="w"; })
        .bind("forward","w").bind("back","s").bind("left","a").bind("right","d")
        .bind("boost","lshift");
    normal_update(1.0/g.rules.hz,g);
    assert(c.z < z && g.clock==0, "camera moves while physics remains paused");
    g.input = input;
    c.x = x;
    c.z = z;
    let id = ed.selected;
    love_mousepressed([20,1,"l"]);
    assert(ed.selected==id && ed.drag==null, "header consumed click");
    love_mousepressed([400,300,"r"]);
    assert(ed.looking);
    editorBlur(g);
    assert(!ed.looking && !ed.dirty);
    let robot = g.bots[0].start;
    editorMove(g,robot[0],robot[2]);
    assert(!ed.dirty && len(ed.undo)==0, "refuse overlaps before recording history");
    editorMove(g,1000,1000);
    assert(!ed.dirty && len(ed.undo)==0, "refuse dropping objects into the ocean");
}

fn testHistory(g) {
    let ed = g.edit;
    let original = love.filesystem.read(scenePath());
    let keys = ["right","down","left","up"];
    for (let i=0; i<100; i++) {
        let key = keys[i%4];
        if (i==99) { key = "left"; }
        pressEditorKey(key);
    }
    assert(len(ed.undo)==100 && ed.dirty);
    pressEditorKey("f6");
    assert(!ed.dirty && love.filesystem.read(scenePath())!=original);
    for (let i=0; i<100; i++) { pressEditorKey("z"); }
    assert(len(ed.undo)==0 && len(ed.redo)==100 && ed.dirty);
    pressEditorKey("f6");
    assert(love.filesystem.read(scenePath())==original, "100 undos must restore exact bytes");
    pressEditorKey("y");
    assert(ed.dirty && len(ed.undo)==1);
    pressEditorKey("z");
    assert(!ed.dirty && len(ed.undo)==0);
}

fn testDrag(g) {
    let ed = g.edit;
    let p = g.layout.car;
    let x = p[0];
    let screen = editorProject(ed.camera,p[0],p[1],p[2]);
    ed.selected = null;
    love_mousepressed([screen[0],screen[1],"l"]);
    assert(ed.selected == g.layout.rover.id, "screen ray did not hit rover");
    editorDrag(g,screen[0]+12,screen[1]);
    editorDrag(g,screen[0]+24,screen[1]);
    love_mousereleased([screen[0]+30,screen[1],"l"]);
    assert(len(ed.undo)==1 && len(ed.redo)==0 && ed.dirty);
    assert(g.layout.car[0] > x && math_abs(love.scene.position(g.car)[0]-p[0])<0.0001);
    assert(love_quit(), "unsaved work must veto window close");
    pressEditorKey("z");
    assert(g.layout.car[0]==x && !ed.dirty);
}

fn testPlay(g) {
    let ed = g.edit;
    let x = g.layout.car[0];
    pressEditorKey("right");
    let movedX = x + ed.settings.nudgeM;
    pressEditorKey("f8");
    assert(!ed.active && ed.dirty);
    assert(math_abs(love.scene.position(g.car)[0]-movedX)<0.0001);
    advance(g,30,0,0);
    pressEditorKey("f7");
    assert(g.terrace != null);
    pressEditorKey("escape");
    assert(g.terrace == null && ed.quitPrompt, "Terrace must reveal the unsaved work prompt");
    assert(ed.active && ed.dirty, "Escape should return to unsaved work");
    assert(g.layout.car[0]==movedX);
    let roles = ["beacon","patrol"];
    for (let r=0; r<len(roles); r++) {
        let list = ed.doc_data.entities;
        for (let i=0; i<len(list); i++) {
            if (list[i].prefab != roles[r]) { continue; }
            ed.selected = list[i].id;
            pressEditorKey("right");
            break;
        }
    }
    ed.selected = g.layout.rover.id;
    pressEditorKey("f6");
    assert(!ed.dirty && !love_quit());
}

fn testExternalChange(g) {
    let source = love.filesystem.read(scenePath());
    let external = source + "\n";
    assert(love.filesystem.saveDocument(scenePath(),source,external));
    pressEditorKey("left");
    pressEditorKey("f6");
    assert(g.edit.dirty && love.filesystem.read(scenePath())==external);
    assert(string_find(g.edit.message, "changed on disk")>=0);
}

fn love_update(dt,g) {
    if (g.tested) { return; }
    g.tested = true;
    pressEditorKey("f8");
    assert(g.edit.active && !g.edit.dirty);
    if (os_getenv("CLOVE_EDITOR_PHASE") == "restart") {
        assert(sceneText(g.edit.doc_data)==love.filesystem.read(scenePath()));
        assert(math_abs(love.scene.position(g.car)[0]-g.layout.car[0])<0.0001);
        testExternalChange(g);
    } else {
        testEditorNavigation(g);
        testHistory(g);
        testDrag(g);
        testPlay(g);
    }
    print("CLOVE_EDITOR_OK\n");
}
"""


def run(binary, folder, phase):
    env = dict(
        os.environ,
        CLOVE_NO_ERROR_SCREEN="1",
        CLOVE_EDITOR_PHASE=phase,
        CLOVE_SCREENSHOT_FRAME="3",
        CLOVE_SCREENSHOT=str(folder / (phase + ".png")),
    )
    result = subprocess.run(
        [binary], cwd=folder, env=env, text=True, stdout=subprocess.PIPE, timeout=45
    )
    if result.returncode or "CLOVE_EDITOR_OK" not in result.stdout:
        raise SystemExit(result.stdout + f"\nEditor {phase} checks failed")


def main():
    binary = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        subprocess.run(["sh", GAME.parents[3] / "tools/stage_aurelia.sh", GAME, folder], check=True)
        main_file = folder / "main.fh"
        main_file.write_text(
            main_file.read_text().replace("fn love_update(", "fn normal_update(") + CHECKS
        )
        path = folder / SCENE
        before = json.loads(path.read_text())
        run(binary, folder, "edit")
        after = json.loads(path.read_text())
        changed = []
        step = json.loads((folder / "data/editor.json").read_text())["nudgeM"]
        for item, edited in zip(before["entities"], after["entities"]):
            if item != edited:
                item["position"][0] += step
                changed.append(item["prefab"])
        assert sorted(changed) == ["beacon", "patrol", "rover"], changed
        assert before == after, "only the three intended coordinates may change"
        run(binary, folder, "restart")
        assert after == json.loads(path.read_text())
        print("Aurelia picking, drag, 100 undos, playtest, restart and stale saves passed")


if __name__ == "__main__":
    main()
