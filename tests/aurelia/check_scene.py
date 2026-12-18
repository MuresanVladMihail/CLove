"""Exercise the same scene reader and writer as Aurelia in a disposable game."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")

GAME = Path(__file__).resolve().parents[2] / "opt/examples/fh/aurelia"
TEST = r'''
include "scene_data.fh"
include "scene_text.fh"

fn refused(result, file, reason) {
    assert(!result.ok, "accepted invalid " + reason);
    assert(string_find(result.error, file) >= 0, result.error);
    assert(string_find(result.error, reason) >= 0, result.error);
}

fn badScene(layout, change, reason) {
    let doc = json_parse(layout.source);
    change(doc);
    refused(pcall(layoutFromDocument, doc, layout.prefabs, layout.source), scenePath(), reason);
}

fn testPrefabs() {
    let data = json_parse(love.filesystem.read(prefabPath()));
    let first = data.prefabs[0];
    first.model = "../outside.glb";
    refused(pcall(parsePrefabs, json_stringify(data)), prefabPath(), ".model");
    first.model = null;
    first.props.half_extents.min = -1;
    refused(pcall(parsePrefabs, json_stringify(data)), prefabPath(), ".min");
}

fn testPaths(layout) {
    let path = {"id":"sample","robot":"e_0056","points":[[-2,0,7],[-2,0,1]],
                "loop":false,"clearance_m":0.52};
    let doc = json_parse(layout.source);
    doc.paths = [path];
    let saved = sceneText(doc);
    let updated = layoutFromDocument(json_parse(saved),layout.prefabs,saved);
    assert(sceneText(updated.document)==saved);
    badScene(updated,fn(d) { d.paths[0].robot = d.entities[0].id; },"invalid robot");
    badScene(updated,fn(d) { d.paths[0].id = d.triggers[0].id; },"duplicate id");
    badScene(updated,fn(d) { d.paths[0].loop = true; },"cannot loop");
    badScene(updated,fn(d) { d.paths[0].clearance_m = 0; },"clearance_m");
    badScene(updated,fn(d) { d.paths[0].points[0][1] = 1; },"yard floor");
    badScene(updated,fn(d) { d.paths[0].points[1] = d.paths[0].points[0]; },"repeated point");
    badScene(updated,fn(d) { delete(d.paths[0].points,1); },"point count");
    badScene(updated,fn(d) {
        let copy = json_parse(json_stringify(d.paths[0]));
        copy.id = "duplicate";
        append(d.paths,copy);
    },"duplicate route");
}

fn testReorder(layout) {
    let doc = json_parse(layout.source);
    let list = doc.entities;
    let first = list[0];
    for (let i=0; i<len(list); i++) {
        if (list[i].id == layout.rover.id) {
            list[0] = list[i];
            list[i] = first;
            break;
        }
    }
    list[0].name = "Survey rover";
    list[0].position[0] = list[0].position[0] + 1;
    let saved = sceneText(doc);
    let updated = layoutFromDocument(json_parse(saved), layout.prefabs, saved);
    assert(updated.byName["Survey rover"].id == layout.rover.id);
    assert(updated.byId[layout.rover.id].position[0] == layout.car[0]+1);
    assert(updated.heading == layout.heading);
    assert(sceneText(updated.document) == saved);
}

fn love_load() {
    let layout = demoLayout();
    assert(sceneText(layout.document) == layout.source, "scene must be canonical");
    refused(pcall(parseSceneJson, "{", scenePath()), scenePath(), "json_parse");
    badScene(layout, fn(d) { d.version++; }, "version");
    badScene(layout, fn(d) { d.terrain = "../outside.glb"; }, "terrain");
    badScene(layout, fn(d) { d.extra = 1; }, "unknown field");
    badScene(layout, fn(d) { d.entities[0].id = d.entities[1].id; }, "duplicate id");
    badScene(layout, fn(d) { d.entities[0].name = d.entities[1].name; }, "ambiguous name");
    badScene(layout, fn(d) { d.entities[0].prefab = "missing"; }, "missing prefab");
    badScene(layout, fn(d) { d.entities[0].scale = [1,0,1]; }, "scale");
    badScene(layout, fn(d) { d.entities[0].position[1] = "x"; }, "position");
    badScene(layout, fn(d) { d.entities[0].rotation = [0,0,0,0]; }, "rotation");
    badScene(layout, fn(d) { d.entities[0].props.half_extents[2] = 0; }, "half_extents");
    badScene(layout, fn(d) { d.triggers[0].target = "missing"; }, "target");
    badScene(layout, fn(d) { d.triggers[0].position[0] = 1; }, "match beacon body");
    badScene(layout, fn(d) { d.triggers = []; }, "missing zone");
    testPrefabs();
    testPaths(layout);
    testReorder(layout);
    assert(sceneText(layout.document) == layout.source, "validation changed the live document");
    print("CLOVE_SCENE_OK\n");
    love.event.quit();
}
fn main() {}
'''


def main():
    binary = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        for file in ("game/world/scene_data.fh", "game/world/scene_text.fh", "icon.png", "config.fh"):
            shutil.copy(GAME / file, folder)
        shutil.copytree(GAME / "data", folder / "data")
        (folder / "main.fh").write_text(TEST)
        result = subprocess.run(
            [binary],
            cwd=folder,
            text=True,
            stdout=subprocess.PIPE,
            env=dict(
                os.environ,
                CLOVE_NO_ERROR_SCREEN="1",
                CLOVE_SCREENSHOT_FRAME="2",
                CLOVE_SCREENSHOT=str(folder / "timeout.png"),
            ),
            timeout=30,
        )
        if result.returncode or "CLOVE_SCENE_OK" not in result.stdout:
            raise SystemExit(result.stdout or "Scene test exited before completion")
    print("Aurelia scene validation, stable IDs and canonical round trip passed")


if __name__ == "__main__":
    main()
