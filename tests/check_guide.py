"""Run the actual Orbit guide examples and verify the offline links."""

from html.parser import HTMLParser
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")

ORBIT = Path(__file__).resolve().parents[1] / "opt/packages/orbit"


class Guide(HTMLParser):
    def __init__(self):
        super().__init__()
        self.samples = []
        self.reading = False

    def handle_starttag(self, tag, attrs):
        if tag == "pre":
            self.samples.append("")
            self.reading = True
        for key, value in attrs:
            if key in ("href", "src") and not value.startswith("#"):
                assert (ORBIT / value).is_file(), value

    def handle_data(self, data):
        if self.reading:
            self.samples[-1] += data

    def handle_endtag(self, tag):
        if tag == "pre":
            self.reading = False


def run_example(binary, game, source):
    (game / "main.fh").write_text(source)
    image = game / "sample.png"
    env = dict(
        os.environ,
        CLOVE_NO_ERROR_SCREEN="1",
        CLOVE_SCREENSHOT=str(image),
        CLOVE_SCREENSHOT_FRAME="2",
    )
    subprocess.run([binary], cwd=game, env=env, check=True, timeout=30)
    assert image.read_bytes().startswith(b"\x89PNG\r\n\x1a\n")


def main():
    guide = Guide()
    guide.feed((ORBIT / "index.html").read_text())
    ship, harbor, start = guide.samples
    binary = Path(sys.argv[1]).resolve()
    for example, snippet, final in (
        ("2d", ship, "ship"),
        ("3d", harbor, "world"),
        (None, start, None),
    ):
        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp)
            package = game / "packages/orbit"
            package.mkdir(parents=True)
            for path in ORBIT.glob("*.fh"):
                shutil.copy(path, package)
            if example:
                for path in (ORBIT / "examples" / example).iterdir():
                    if path.suffix in (".svg", ".glb"):
                        shutil.copy(path, game)
                draw = "state.draw();"
                if example == "3d":
                    draw = "OrbitView3D(0, 3, 8).draw(state);"
                snippet = (
                    'include "packages/orbit/orbit.fh"\nfn love_load() {\n'
                    + snippet
                    + "\nreturn "
                    + final
                    + ";\n}\nfn love_draw(state) {"
                    + draw
                    + "}\nfn main() {}"
                )
            run_example(binary, game, snippet)
    print("All three Orbit guide samples rendered")


if __name__ == "__main__":
    main()
