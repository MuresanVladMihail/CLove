"""Normalises `apitrace dump` output for tests/golden/call_stream.sh.

Reads the dump on stdin, writes it on stdout with:
- GL object names numbered in the order they are made, per kind (texture
  T1, T2, ...; buffer B1; framebuffer F1; renderbuffer R1; vertex array V1;
  program P1; shader S1), so a backend that makes one more texture first
  does not shift every name after it;
- pointers and window-system handles dropped (0x... becomes 0x?);
- apitrace's "// process.name" line dropped (it is the binary's path).

Everything else is kept as apitrace prints it.
"""

import re
import sys

# glGenX(n = k, xs = &5) or xs = {5, 6}: the kind and the argument's name.
GENERATORS = {
    "glGenTextures": "T",
    "glGenBuffers": "B",
    "glGenFramebuffers": "F",
    "glGenRenderbuffers": "R",
    "glGenVertexArrays": "V",
}
# glCreateProgram() = 4, glCreateShader(type = ...) = 5.
CREATORS = {"glCreateProgram": "P", "glCreateShader": "S"}
# Arguments that name an object of a kind.
ARGUMENTS = {
    "texture": "T",
    "textures": "T",
    "buffer": "B",
    "buffers": "B",
    "framebuffer": "F",
    "framebuffers": "F",
    "renderbuffer": "R",
    "renderbuffers": "R",
    "array": "V",
    "arrays": "V",
    "program": "P",
    "shader": "S",
}

NAMES = {}
COUNTS = {}


def name(kind, number):
    if number == "0":
        return "0"
    key = (kind, number)
    if key not in NAMES:
        COUNTS[kind] = COUNTS.get(kind, 0) + 1
        NAMES[key] = "%s%d" % (kind, COUNTS[kind])
    return NAMES[key]


def made(kind, numbers):
    """A generator's or creator's names: fresh ones, even if reused."""
    for number in numbers:
        NAMES.pop((kind, number), None)
        name(kind, number)


ARGUMENT = re.compile(r"\b(\w+) = (&?)(\{[0-9, ]*\}|[0-9]+)")


def rename(match):
    argument, ampersand, value = match.group(1), match.group(2), match.group(3)
    kind = ARGUMENTS.get(argument)
    if not kind:
        return match.group(0)
    numbers = re.findall(r"[0-9]+", value)
    renamed = [name(kind, number) for number in numbers]
    if value.startswith("{"):
        return "%s = %s{%s}" % (argument, ampersand, ", ".join(renamed))
    return "%s = %s%s" % (argument, ampersand, renamed[0])


def normalise(line):
    call = line.split("(", 1)[0]
    if call in GENERATORS:
        made(GENERATORS[call], re.findall(r"[0-9]+", line.split("=", 2)[-1]))
    created = re.search(r"\) = ([0-9]+)$", line)
    if call in CREATORS and created:
        made(CREATORS[call], [created.group(1)])
        line = line[: created.start(1)] + NAMES[(CREATORS[call], created.group(1))]
    line = ARGUMENT.sub(rename, line)
    return re.sub(r"0x[0-9a-fA-F]+", "0x?", line)


def main():
    for line in sys.stdin:
        if line.startswith("// process.name"):
            continue
        sys.stdout.write(normalise(line.rstrip("\n")) + "\n")


if __name__ == "__main__":
    main()
