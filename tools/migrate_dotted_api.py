#!/usr/bin/env python3
"""Rewrite CLove API calls from the removed love_area_name spelling to
love.area.name, in a game, a package or a branch being merged.

    python3 tools/migrate_dotted_api.py PATH...           # dry run: what would change
    python3 tools/migrate_dotted_api.py --apply PATH...   # rewrite the files

PATH is a file or a directory (walked; .git, build*, 3rdparty and dist are
skipped). The API names and the spelling rule come from
tools/Sublime/CLove/update_api.py (read_api(), dotted()), the rule
src/fhapi/namespace.c applies, so compound names come out as the engine
exposes them: love.ui.begin_window, love.graphics.batch.add, love.getVersion.

- Only registered API names change. A script's own love_something stays, and
  so do callbacks (fn love_load, love_update, love_draw, ...): they are not
  engine functions.
- .fh, .md, .mkd, .txt, .sh: every occurrence, including notation such as
  `love_joystick_*`, which becomes `love.joystick.*`.
- .c, .h: comments and string literals, except registration entries
  ({"love_model_new", fn}) and DEF_FN(love_x), which keep the internal name.
- A line containing "dotted-convert: keep" is left alone (a test that must
  keep the old spelling, a note about the internal names).
- CHANGELOG.md is history and is skipped.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'Sublime', 'CLove'))
import update_api as api  # noqa: E402

KEEP = 'dotted-convert: keep'
NAMESET = {n for names in api.read_api().values() for n in names}
AREAS = {n.split('_')[1] for n in NAMESET if n.count('_') >= 2}
NAME = re.compile(r'(?<![A-Za-z0-9_.$])(love_[A-Za-z]+(?:_[A-Za-z0-9_]+)?)(?![A-Za-z0-9_])')
WILD = re.compile(r'(?<![A-Za-z0-9_.$])love_([A-Za-z]+)_\*')
REGISTRATION = re.compile(r'\{\s*"love_\w+"\s*,\s*\w+\s*\}')
C_TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
TEXT_EXT = {'.fh', '.md', '.mkd', '.txt', '.sh'}
C_EXT = {'.c', '.h'}
SKIP_DIRS = {'.git', '3rdparty', 'dist', 'node_modules'}


def convert_text(text, count):
    def name(m):
        if m.group(1) not in NAMESET:
            return m.group(0)
        count[0] += 1
        return api.dotted(m.group(1))

    def wild(m):
        if m.group(1) not in AREAS:
            return m.group(0)
        count[0] += 1
        return f'love.{m.group(1)}.*'

    out = []
    for line in text.splitlines(keepends=True):
        if KEEP not in line:
            line = NAME.sub(name, WILD.sub(wild, line))
        out.append(line)
    return ''.join(out)


def convert_c(src, count):
    out, last = [], 0
    for m in C_TOKEN.finditer(src):
        out.append(src[last:m.start()])
        token = m.group(0)
        line_start = src.rfind('\n', 0, m.start()) + 1
        line_end = src.find('\n', m.end())
        line = src[line_start:line_end if line_end >= 0 else len(src)]
        if KEEP not in line and not (token.startswith('"') and REGISTRATION.search(line)):
            if not token.startswith("'"):
                token = convert_text(token, count)
        out.append(token)
        last = m.end()
    out.append(src[last:])
    return ''.join(out)


def walk(paths):
    for p in paths:
        if os.path.isfile(p):
            yield p
            continue
        for d, dirs, files in os.walk(p):
            dirs[:] = [x for x in dirs if x not in SKIP_DIRS and not x.startswith('build')]
            for f in files:
                yield os.path.join(d, f)


def main(argv):
    apply = '--apply' in argv
    paths = [a for a in argv if a != '--apply']
    if not paths:
        raise SystemExit(__doc__)
    total, changed = 0, []
    for path in walk(paths):
        ext = os.path.splitext(path)[1]
        if os.path.basename(path) == 'CHANGELOG.md' or (ext not in TEXT_EXT and ext not in C_EXT):
            continue
        try:
            src = open(path, encoding='utf-8').read()
        except (UnicodeDecodeError, OSError):
            continue
        count = [0]
        new = convert_c(src, count) if ext in C_EXT else convert_text(src, count)
        if new != src:
            total += count[0]
            changed.append((count[0], path))
            if apply:
                open(path, 'w', encoding='utf-8').write(new)
    print(f"{'rewrote' if apply else 'would rewrite'} {total} names in {len(changed)} files")
    for n, path in sorted(changed, reverse=True):
        print(f'  {n:5d}  {path}')


if __name__ == '__main__':
    main(sys.argv[1:])
