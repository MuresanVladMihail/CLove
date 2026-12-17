"""Static checks for Station 07 scripts and authored data. Run before opening SDL."""

import json
import math
from pathlib import Path
import re
import sys

GAME = Path(__file__).resolve().parents[1] / "opt/examples/fh/aurelia"
# Keep offsets and newlines intact for diagnostics. A # inside a string is text.
NON_CODE = re.compile(r'"(?:\\.|[^"\\])*"|#[^\n]*')
NUMBER = r"(?:0[xX][\da-fA-F]+|(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)"
LITERAL = re.compile(rf"(?<![\w.]){NUMBER}(?!\w)")
TRIPLE = rf"[+-]?{NUMBER}\s*,\s*[+-]?{NUMBER}\s*,\s*[+-]?{NUMBER}"
POSITION = re.compile(
    rf"(?:\[|\b(?:vec3|setPosition|setRotation|spawn|teleport)\s*\(|"
    rf"\b(?:place|body|spawn_at)\s*\([^,]+,)\s*({TRIPLE})\s*(?=[,\]\)])"
)
# Constants in these declarations describe file validation or engine contracts.
TECHNICAL = {
    "tuning.fh": {"rover", "patrol", "physicsHz", "toolLayer", "backdropLayer", "channels", "channelMax"},
    "editor_view.fh": {"verticalLens"},
    "terrace.fh": {
        "minSeconds",
        "maxSeconds",
        "phases",
        "minFrames",
        "maxFrames",
        "fps",
        "hint",
        "eclipse",
    },
    "hud.fh": {"alphaIndex", "kmhPerMps"},
    "scene_data.fh": {"dimensions", "components", "unitTolerance", "wIndex"},
}
DECLARATION = re.compile(r"\blet\s+(\w+)\s*=\s*[+-]?\s*$")


def is_technical(file, prefix):
    declaration = DECLARATION.search(prefix)
    if not declaration:
        return False
    file = Path(file).name
    name = declaration.group(1)
    if file in ("scene_data.fh", "tuning.fh", "editor.fh") and name.startswith(("min", "max")):
        return True
    return name in TECHNICAL.get(file, ())


def script_errors(file, source):
    code = NON_CODE.sub(lambda m: " " * len(m[0]), source)
    for match in POSITION.finditer(code):
        yield code.count("\n", 0, match.start()) + 1, "literal position belongs in a scene"
    for match in LITERAL.finditer(code):
        value = match[0]
        if (int(value, 16) if value.lower().startswith("0x") else float(value)) in (0, 1, 2):
            continue
        if not is_technical(file, code[: match.start()]):
            yield code.count("\n", 0, match.start()) + 1, f"magic number {value} belongs in data"


def unique_object(items):
    result = {}
    for key, value in items:
        if key in result:
            raise ValueError(f"duplicate key {key}")
        result[key] = value
    return result


def finite_number(text):
    number = float(text)
    if not math.isfinite(number):
        raise ValueError(f"non-finite number {text}")
    return number


def document(source):
    data = json.loads(
        source,
        object_pairs_hook=unique_object,
        parse_float=finite_number,
        parse_constant=finite_number,
    )
    if not isinstance(data, dict) or type(data.get("version")) is not int or data["version"] != 1:
        raise ValueError("expected document version 1")
    return data


def errors(game):
    for path in sorted(game.rglob("*.fh")):
        name = path.relative_to(game).as_posix()
        if name in ("game/checks.fh", "config.fh", "examples/minimal.fh") or name.startswith("packages/"):
            continue
        for line, reason in script_errors(name, path.read_text()):
            yield f"{name}:{line}: {reason}"
    for path in sorted((game / "data").rglob("*.json")):
        try:
            document(path.read_text())
        except ValueError as exc:
            yield f"{path.relative_to(game)}: {exc}"


if __name__ == "__main__":
    problems = list(errors(GAME))
    if problems:
        sys.exit("\n".join(problems))
    print("Aurelia scripts and versioned JSON passed")
