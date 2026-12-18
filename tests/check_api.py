"""Check the real 3D-enabled CLove VM against the editor catalogue."""

import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/Sublime/CLove"))
import update_api as api


def exercise(names, binary):
    code = ["fn love_load() {"]
    # Separate functions keep each literal table within the FH bytecode limit.
    helpers = []
    for start in range(0, len(names), 25):
        code.append(f"    part{start}();")
        helpers.append(f"fn part{start}() {{")
        for name in names[start : start + 25]:
            alias = api.dotted(name)
            helpers.append(f'    assert(type({alias}) == "cfunc", "{alias}");')
        helpers.append("}")
    code.extend(['    print("CLOVE_TEST_OK\\n");', "    love.event.quit();", "}", "fn main() {}"])
    with tempfile.TemporaryDirectory() as tmp:
        Path(tmp, "main.fh").write_text("\n".join(helpers + code))
        result = subprocess.run(
            [binary],
            cwd=tmp,
            stdout=subprocess.PIPE,
            text=True,
            env=dict(os.environ, CLOVE_NO_ERROR_SCREEN="1"),
            timeout=30,
            check=True,
        )
        assert "CLOVE_TEST_OK" in result.stdout


def check_editors(names):
    tools = ROOT / "src/3rdparty/FH/tools"
    extension = tools / "VSCode/extensions/gwl.fh-0.1.0"
    path = "syntaxes/fh.tmLanguage.json"
    version = json.loads((extension / "package.json").read_text())["version"]
    with ZipFile(extension / f"fh-{version}.vsix") as archive:
        for file in (path, "package.json", "extension.js", "builtins.json"):
            assert archive.read("extension/" + file) == (extension / file).read_bytes(), file
    grammar = json.loads((extension / path).read_text())
    assert "clove" not in grammar["repository"]
    for section in ("namespaces", "builtins"):
        assert {"include": "#" + section} in grammar["patterns"], section
    namespaces = grammar["repository"]["namespaces"]["patterns"]
    for builtin in ("math.sin", "io.tar.open", "json.parse"):
        assert any(re.fullmatch(entry["match"], builtin) for entry in namespaces), builtin
    extension = ROOT / "tools/VSCode/clove"
    package = json.loads((extension / "package.json").read_text())
    (injection,) = package["contributes"]["grammars"]
    assert injection["injectTo"] == [grammar["scopeName"]]
    path = Path(injection["path"])
    with ZipFile(extension / f"clove-{package['version']}.vsix") as archive:
        for file in ("package.json", str(path)):
            assert archive.read("extension/" + file) == (extension / file).read_bytes()
    injected = json.loads((extension / path).read_text())
    assert injection["scopeName"] == injected["scopeName"]
    assert injected["injectionSelector"] == "L:source.fh -comment -string"
    regex = re.compile(injected["patterns"][0]["match"])
    methods = re.compile(injected["patterns"][1]["match"])
    assert methods.search("mesh:setPosition(") and not methods.search("setPosition(")
    vim = (ROOT / "tools/vim/after/syntax/fh.vim").read_text()
    sublime = json.loads(Path(api.COMPLETIONS).read_text())
    triggers = {item["trigger"] for item in sublime["completions"]}
    expected = [api.dotted(name) for name in names] + list(api.orbit_names())
    for name in expected:
        assert name in triggers and regex.fullmatch(name), name
        assert re.escape(name) in vim, name
    # The internal love_area_name spelling is not something a script can call,
    # so no editor offers or highlights it.
    for name in names:
        assert name not in triggers and not regex.fullmatch(name), name
        assert not re.search(r"\b" + name + r"\b", vim), name
    # A catalogue generated without either set of bindings can agree with itself.
    syntax = Path(api.SYNTAX).read_text()
    for name in ("love_nav_newGrid", "love_nav_newGraph", "love_model_new",
                 "love_scene_drawBody", "love_arena_step"):
        assert name in names, name
        assert re.escape(api.dotted(name)) in syntax, name
    assert not regex.fullmatch("love.scene.bogus")


if __name__ == "__main__":
    names = sorted({n for group in api.read_api().values() for n in group})
    check_editors(names)
    exercise(names, Path(sys.argv[1]).resolve())
    print(f"Matched {len(names)} CLove functions")
