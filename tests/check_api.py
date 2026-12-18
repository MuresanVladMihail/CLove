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

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")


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
    tree = json.loads(Path(api.API_TREE).read_text())["love"]
    for name in names:
        dotted = api.dotted(name)
        *path, leaf = dotted.split(".")[1:]
        node = tree
        for part in path:
            node = node["areas"][part]
        assert leaf in node["functions"], dotted
        assert regex.fullmatch(dotted) and re.escape(dotted) in vim, dotted
        # The internal love_area_name spelling is not something a script can
        # call, so no editor offers or highlights it.
        assert name not in triggers and not regex.fullmatch(name), name
        assert not re.search(r"\b" + name + r"\b", vim), name
    for name in api.orbit_names():
        assert name in triggers and regex.fullmatch(name) and re.escape(name) in vim, name
    subprocess.run([sys.executable, "-B", str(ROOT / "tools/Sublime/CLove/test_clove_api.py")], check=True)

    # A catalogue generated without either set of bindings can agree with itself.
    syntax = Path(api.SYNTAX).read_text()
    for name in ("love_nav_newGrid", "love_nav_newGraph", "love_model_new",
                 "love_scene_drawBody", "love_arena_step"):
        assert name in names, name
        assert re.escape(api.dotted(name)) in syntax, name
    assert not regex.fullmatch("love.scene.bogus")


def check_messages(names):
    """No binding error message names a flat function a script cannot call."""
    literal = re.compile(r'"(?:\\.|[^"\\\n])*"')
    registration = re.compile(r'DEF_FN\(|\{\s*"love_\w+"\s*,\s*\w+\s*\}')
    flat = re.compile(r"(?<![\w.])(" + "|".join(sorted(names, key=len, reverse=True)) + r")(?!\w)")
    for path in sorted((ROOT / "src").rglob("*.[ch]")):
        if "3rdparty" in path.parts:
            continue
        for number, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
            if registration.search(line) or "dotted-convert: keep" in line:
                continue
            for text in literal.findall(line):
                hit = flat.search(text)
                assert not hit, f"{path.relative_to(ROOT)}:{number}: {hit.group(1)} in a message"


if __name__ == "__main__":
    names = sorted({n for group in api.read_api().values() for n in group})
    check_editors(names)
    check_messages(names)
    exercise(names, Path(sys.argv[1]).resolve())
    print(f"Matched {len(names)} CLove functions")
